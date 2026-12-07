/* Extend the installed Msty local-model selection hook without shipping Msty code. */
'use strict';
const fs = require('node:fs');
const path = require('node:path');
const os = require('node:os');
const crypto = require('node:crypto');
const cp = require('node:child_process');
const asarTools = require('./patch-chat-id.cjs');

const CHUNK = 1024 * 1024;
const MAIN_ENTRY = 'dist-electron/main/index.js';
const RENDERER_ENTRY = '.output/public/_nuxt/CRwkvIPa.js';
const FACTORY = 'function createMstyLocalModelReadiness(deps) {';
const QUALIFIED = '  const qualified = new Set([';
const GATE = 'if (!args || typeof args.modelId !== "string" || !qualified.has(args.modelId)) {';
const MODELS_MAX_GATE = '    if (String(deps.modelsMax()) !== "1") throw new Error("Model selection requires single-model GPU residency");\n';
const RESIDENCY_GATE = '        if (others.length) throw new Error("Multiple loaded models violate the residency limit");\n';
const SNAPSHOT_READER = 'function createMstyLocalChatSnapshotReader(deps) {';
const SNAPSHOT_QUALIFIED = '  const qualified = new Set([';
const SNAPSHOT_GATE = '    if (!args || typeof args.modelId !== "string" || !qualified.has(args.modelId)) return { scope: false };';
const SNAPSHOT_MARKER = 'RDNA2_GENERIC_REGISTERED_LOCAL_SETUP_SCOPE';
const PRESET_SOURCE_PATH_RE = /const profilePath = "[A-Za-z]:\\\\[^\"]*\\\\profiles\.json";/;
const PRESET_LEGACY_TARGET_PATH_RE = /const profilePath = "[A-Za-z]:\\\\[^\"]*\\\\auto-ssd-cache\\\\model-presets\.json";/;
const PRESET_STATUS_GATE = 'if (!profile || profile.status !== "validated_fast_full_tool" || !installedIds.has(profile.model_id)) continue;';
const PRESET_MARKER = 'RDNA2_AUTO_MODEL_SETTINGS_FROM_POLICY';
const PRESET_DYNAMIC_SOURCE = [
  '    const appData = process.env.APPDATA;',
  '    if (!appData) return new Map();',
  '    const locatorPath = path__namespace.join(appData, "MstyStudio", "rdna2-runtime.json");',
  '    let locator;',
  '    try {',
  '      locator = JSON.parse((await fs__namespace$1.promises.readFile(locatorPath, "utf-8")).replace(/^\\uFEFF/, ""));',
  '    } catch (error) {',
  '      if (error && error.code === "ENOENT") return new Map();',
  '      throw error;',
  '    }',
  '    const policyPath = locator && locator.policyPath;',
  '    if (typeof policyPath !== "string" || !path__namespace.isAbsolute(policyPath) || path__namespace.basename(policyPath).toLowerCase() !== "policy.json") {',
  '      throw new Error("RDNA2 runtime policy locator is invalid");',
  '    }',
  '    const profilePath = path__namespace.join(path__namespace.dirname(policyPath), "model-presets.json");'
].join('\n');
const PRESET_TARGET_BLOCK = '    // ' + PRESET_MARKER + ': load model settings from the selected package policy.\n' + PRESET_DYNAMIC_SOURCE;
const SERVICE_START_MARKER = 'RDNA2_MSTY_SERVICE_START_SINGLEFLIGHT';
const SERVICE_START_ANCHOR = '  async installAndStartLlamaCppService(args) {\n    const storedVariant = this.store.get(LLAMACPP_SERVICE_VARIANT_KEY);';
const SERVICE_HEALTH_ANCHOR = '    const shouldForceInstall = args?.forceInstall || shouldReinstallForVariantChange;\n';

function count(text, needle) { return text.split(needle).length - 1; }
function digest(fd, at, size, blockSize = 0) {
  const whole = crypto.createHash('sha256'), blocks = [];
  const buffer = Buffer.alloc(CHUNK); let used = 0, block = blockSize ? crypto.createHash('sha256') : null;
  while (size > 0) {
    const take = Math.min(size, buffer.length, blockSize ? blockSize - used : size);
    const n = fs.readSync(fd, buffer, 0, take, at);
    if (n !== take) throw new Error('Truncated ASAR payload');
    const part = buffer.subarray(0, n); whole.update(part);
    if (block) { block.update(part); used += n; if (used === blockSize) { blocks.push(block.digest('hex')); block = crypto.createHash('sha256'); used = 0; } }
    at += n; size -= n;
  }
  if (blockSize && (used || !blocks.length)) blocks.push(block.digest('hex'));
  return { hash: whole.digest('hex'), blocks };
}
function copy(fd, out, at, size) {
  const buffer = Buffer.alloc(CHUNK);
  while (size > 0) {
    const n = fs.readSync(fd, buffer, 0, Math.min(size, buffer.length), at);
    if (!n) throw new Error('Truncated source ASAR');
    fs.writeSync(out, buffer, 0, n); at += n; size -= n;
  }
}
function readEntry(fd, archive, entry) {
  const out = Buffer.alloc(entry.size); let done = 0, at = archive.base + Number(entry.offset);
  while (done < out.length) { const n = fs.readSync(fd, out, done, out.length - done, at + done); if (!n) throw new Error('Truncated JavaScript entry'); done += n; }
  return out.toString('utf8');
}

function patchSource(source) {
  let output = source, changed = false;
  if (!output.includes('RDNA2_GENERIC_MODEL_SELECTION_AUTOLOAD')) {
    const factoryStart = output.indexOf(FACTORY);
    const factoryEnd = output.indexOf('\n\n\nconst mstyLocalModelReadiness', factoryStart);
    if (factoryStart < 0 || factoryEnd <= factoryStart) {
      throw new Error('Unsupported Msty build: the managed model-selection hook did not match; app unchanged');
    }
    let factory = output.slice(factoryStart, factoryEnd);
    if (count(factory, QUALIFIED) !== 1 || count(factory, GATE) !== 1 ||
        count(factory, MODELS_MAX_GATE) !== 1 || count(factory, RESIDENCY_GATE) !== 1) {
      throw new Error('Unsupported Msty build: the managed model-selection gates did not match; app unchanged');
    }
    const start = factory.indexOf(QUALIFIED);
    const end = factory.indexOf('  ]);', start);
    if (end < 0) throw new Error('Unsupported Msty qualified-model block; app unchanged');
    const after = end + '  ]);\n'.length;
    factory = factory.slice(0, start) +
      '  // RDNA2_GENERIC_MODEL_SELECTION_AUTOLOAD: trust the managed-local provider lookup below, not a frozen model allowlist.\n' +
      factory.slice(after);
    factory = factory.replace(GATE,
      'if (!args || typeof args.modelId !== "string" || args.modelId.length === 0 || args.modelId.length > 1024) {');
    factory = factory.replace('Only the seven qualified local models can be prepared',
      'A registered managed local model is required');
    factory = factory.replace(MODELS_MAX_GATE, '');
    factory = factory.replace(RESIDENCY_GATE, '');
    output = output.slice(0, factoryStart) + factory + output.slice(factoryEnd);
    changed = true;
  }
  if (!output.includes(SNAPSHOT_MARKER)) {
    const readerStart = output.indexOf(SNAPSHOT_READER);
    const readerEnd = output.indexOf('function registerMstyLocalChatSetupIPC', readerStart);
    if (readerStart < 0 || readerEnd <= readerStart) {
      throw new Error('Unsupported Msty build: the local chat setup reader did not match; app unchanged');
    }
    let reader = output.slice(readerStart, readerEnd);
    if (count(reader, SNAPSHOT_QUALIFIED) !== 1 || count(reader, SNAPSHOT_GATE) !== 1) {
      throw new Error('Unsupported Msty build: the setup reader model allowlist did not match; app unchanged');
    }
    const allowlistStart = reader.indexOf(SNAPSHOT_QUALIFIED);
    const allowlistEnd = reader.indexOf('  const parseMemories', allowlistStart);
    if (allowlistEnd < 0) throw new Error('Unsupported Msty setup reader allowlist boundary; app unchanged');
    reader = reader.slice(0, allowlistStart) +
      '  // ' + SNAPSHOT_MARKER + ': setup applies to any uniquely registered local llama.cpp model.\n' +
      reader.slice(allowlistEnd);
    reader = reader.replace(SNAPSHOT_GATE,
      '    if (!args || typeof args.modelId !== "string" || args.modelId.length === 0 || args.modelId.length > 1024) return { scope: false };');
    output = output.slice(0, readerStart) + reader + output.slice(readerEnd);
    changed = true;
  }
  if (output.includes(PRESET_MARKER)) {
    const legacyPresetPaths = output.match(new RegExp(PRESET_LEGACY_TARGET_PATH_RE.source, 'g')) || [];
    if (legacyPresetPaths.length === 1) {
      output = output.replace(PRESET_LEGACY_TARGET_PATH_RE, PRESET_DYNAMIC_SOURCE);
      changed = true;
    } else if (count(output, 'const profilePath = path__namespace.join(path__namespace.dirname(policyPath), "model-presets.json");') !== 1) {
      throw new Error('Unsupported Msty build: existing automatic per-model preset source is unknown; app unchanged');
    }
  } else {
    const originalPresetPaths = output.match(new RegExp(PRESET_SOURCE_PATH_RE.source, 'g')) || [];
    if (originalPresetPaths.length !== 1 || count(output, PRESET_STATUS_GATE) !== 1) {
      throw new Error('Unsupported Msty build: automatic per-model preset source did not match; app unchanged');
    }
    output = output.replace(PRESET_SOURCE_PATH_RE, PRESET_TARGET_BLOCK);
    output = output.replace(PRESET_STATUS_GATE,
      'if (!profile || !installedIds.has(profile.model_id)) continue;');
    changed = true;
  }
  if (!output.includes(SERVICE_START_MARKER)) {
    if (count(output, SERVICE_START_ANCHOR) !== 1 || count(output, SERVICE_HEALTH_ANCHOR) !== 1) {
      throw new Error('Unsupported Msty build: LLaMA.cpp service startup method did not match; app unchanged');
    }
    output = output.replace(SERVICE_START_ANCHOR,
      '  async installAndStartLlamaCppService(args) {\n' +
      '    // ' + SERVICE_START_MARKER + ': autorun and explicit start share one startup operation.\n' +
      '    if (this._rdna2InstallStartPromise != null) return this._rdna2InstallStartPromise;\n' +
      '    this._rdna2InstallStartPromise = this.installAndStartLlamaCppServiceOnce(args);\n' +
      '    try { return await this._rdna2InstallStartPromise; } finally { this._rdna2InstallStartPromise = void 0; }\n' +
      '  }\n' +
      '  async installAndStartLlamaCppServiceOnce(args) {\n' +
      '    const storedVariant = this.store.get(LLAMACPP_SERVICE_VARIANT_KEY);');
    output = output.replace(SERVICE_HEALTH_ANCHOR,
      SERVICE_HEALTH_ANCHOR +
      '    if (!shouldForceInstall && await this.hasHealthyManagedEndpoint(this.store.get(LLAMACPP_SERVICE_STORE_KEY))) {\n' +
      '      this.llamacppLog.info("LLaMA.cpp Service already healthy; leaving it running");\n' +
      '      return { status: 200, message: "LLaMA.cpp Service already running" };\n' +
      '    }\n');
    changed = true;
  }
  return { source: output, alreadyPatched: !changed };
}

function patchRendererSource(source) {
  const marker = 'RDNA2_AUTOLOAD_ON_RESTORED_MODEL_SELECTION';
  if (source.includes(marker)) return { source, alreadyPatched: true };
  const anchor = 'return A=_(O),m.value=O,await d(P),S.ok({modelInfo:h.value.modelInfo,';
  if (count(source, anchor) !== 1) throw new Error('Unsupported Msty build: chat-restore model hook did not match; app unchanged');
  const replacement = 'return A=_(O),m.value=O,await d(P),h.value.descriptiveProviderId==="llamacpp"&&h.value.modelInfo?.id&&(_mstyPrepareSelection(h.value.modelInfo,_mstySelectionSerial),"RDNA2_AUTOLOAD_ON_RESTORED_MODEL_SELECTION"),S.ok({modelInfo:h.value.modelInfo,';
  return { source: source.replace(anchor, replacement), alreadyPatched: false };
}

function prepare(sourcePath, outputPath) {
  if (path.resolve(sourcePath) === path.resolve(outputPath)) throw new Error('Candidate output must differ from source');
  const old = asarTools.archive(sourcePath), fd = fs.openSync(sourcePath, 'r');
  try {
    const packed = asarTools.entries(old.header);
    const mods = [];
    for (const [name, transform] of [[MAIN_ENTRY, patchSource], [RENDERER_ENTRY, patchRendererSource]]) {
      const found = packed.filter(([n, e]) => n === name && !e.unpacked && e.offset !== undefined);
      if (found.length !== 1) throw new Error('Unsupported Msty build: required app entry is missing or ambiguous: ' + name);
      const entry = found[0][1], result = transform(readEntry(fd, old, entry));
      if (!result.alreadyPatched) mods.push({ name, entry, body: Buffer.from(result.source, 'utf8') });
    }
    if (!mods.length) return { alreadyPatched: true, entries: [MAIN_ENTRY, RENDERER_ENTRY] };
    mods.sort((a, b) => Number(a.entry.offset) - Number(b.entry.offset));
    const header = structuredClone(old.header), list = asarTools.entries(header), modByName = new Map(mods.map(x => [x.name, x]));
    for (const [name, changed] of list) {
      const original = packed.find(([n]) => n === name)?.[1];
      if (!original || original.offset === undefined || original.unpacked) continue;
      const originalOffset = Number(original.offset);
      const before = mods.reduce((n, mod) => n + (Number(mod.entry.offset) + mod.entry.size <= originalOffset ? mod.body.length - mod.entry.size : 0), 0);
      changed.offset = String(originalOffset + before);
      const mod = modByName.get(name);
      if (mod) {
        const blockSize = original.integrity?.blockSize || 4 * 1024 * 1024;
        changed.size = mod.body.length;
        const blocks = [];
        for (let i = 0; i < mod.body.length; i += blockSize) blocks.push(crypto.createHash('sha256').update(mod.body.subarray(i, i + blockSize)).digest('hex'));
        changed.integrity = { algorithm: 'SHA256', hash: crypto.createHash('sha256').update(mod.body).digest('hex'), blockSize, blocks };
        mod.integrity = changed.integrity;
      }
    }
    const out = fs.openSync(outputPath, 'wx');
    try {
      fs.writeSync(out, asarTools.encode(header));
      let cursor = 0;
      for (const mod of mods) {
        const at = Number(mod.entry.offset), boundary = at + mod.entry.size;
        copy(fd, out, old.base + cursor, at - cursor); fs.writeSync(out, mod.body); cursor = boundary;
      }
      copy(fd, out, old.base + cursor, old.size - old.base - cursor); fs.fsyncSync(out);
    }
    finally { fs.closeSync(out); }
    const newer = asarTools.archive(outputPath), newerEntries = new Map(asarTools.entries(newer.header)), check = fs.openSync(outputPath, 'r');
    const changedNames = new Set(mods.map(x => x.name));
    try {
      for (const [n, e] of asarTools.entries(old.header)) {
        const other = newerEntries.get(n); if (!other) throw new Error('ASAR inventory changed');
        if (e.offset === undefined || e.unpacked) { if (JSON.stringify(e) !== JSON.stringify(other)) throw new Error('Unpacked metadata changed'); continue; }
        const got = digest(check, newer.base + Number(other.offset), other.size, other.integrity?.blockSize || 0);
        if (changedNames.has(n)) {
          const mod = modByName.get(n);
          if (got.hash !== mod.integrity.hash || JSON.stringify(got.blocks) !== JSON.stringify(mod.integrity.blocks)) throw new Error('Patched integrity mismatch');
        } else {
          const original = digest(fd, old.base + Number(e.offset), e.size, e.integrity?.blockSize || 0);
          if (got.hash !== original.hash) throw new Error('Unrelated packed ASAR entry changed');
          if (e.integrity && (e.integrity.algorithm !== 'SHA256' || JSON.stringify(other.integrity) !== JSON.stringify(e.integrity))) throw new Error('Unrelated ASAR integrity metadata changed');
        }
      }
      if (newerEntries.size !== asarTools.entries(old.header).length) throw new Error('ASAR inventory changed');
    } finally { fs.closeSync(check); }
    return { alreadyPatched: false, entries: mods.map(x => x.name), sourceSha256: asarTools.sha(sourcePath), outputSha256: asarTools.sha(outputPath), unrelatedEntriesVerified: newerEntries.size - mods.length };
  } finally { fs.closeSync(fd); }
}

function assertClosed(appExe) {
  const literal = appExe.replace(/'/g, "''");
  const command = "$ErrorActionPreference='Stop'; $x=@(Get-CimInstance Win32_Process | Where-Object { $_.ExecutablePath -eq '" + literal + "' }); if($x.Count){ exit 9 }";
  try { cp.execFileSync('powershell.exe', ['-NoProfile', '-NonInteractive', '-Command', command], { windowsHide: true, stdio: 'pipe' }); }
  catch (error) { throw new Error(error.status === 9 ? 'Close Msty Studio completely, then rerun setup. No process was stopped.' : 'Could not verify that Msty is closed; app unchanged'); }
}
function install(appExe) {
  const asar = path.join(path.dirname(appExe), 'resources', 'app.asar'); assertClosed(appExe);
  const stamp = new Date().toISOString().replace(/[^0-9]/g, '');
  const tempRoot = process.env.RDNA2_MSTY_PATCH_TEMP || os.tmpdir();
  fs.mkdirSync(tempRoot, { recursive: true });
  const temp = path.join(tempRoot, 'msty-autoload-' + stamp + '.asar');
  let result;
  try {
    result = prepare(asar, temp); if (result.alreadyPatched) return result;
    assertClosed(appExe);
    if (asarTools.sha(asar) !== result.sourceSha256) throw new Error('Msty archive changed during preparation; app unchanged');
    const backup = asar + '.before-rdna2-selection-autoload-' + stamp;
    fs.copyFileSync(asar, backup, fs.constants.COPYFILE_EXCL);
    if (asarTools.sha(backup) !== result.sourceSha256) throw new Error('Verified backup failed; app unchanged');
    fs.renameSync(temp, asar);
    if (asarTools.sha(asar) !== result.outputSha256) throw new Error('Installed archive hash mismatch; restore the verified backup');
    return { ...result, installed: true, backup, scope: 'generic managed-local model auto-load on explicit selection and chat restore; SSD policy remains runtime managed' };
  } finally { if (fs.existsSync(temp)) fs.unlinkSync(temp); }
}

if (require.main === module) {
  try { const at = process.argv.indexOf('--app-exe'); const app = at >= 0 ? process.argv[at + 1] : ''; if (!app || !fs.existsSync(app)) throw new Error('Supply --app-exe with the installed MstyStudio.exe path'); console.log(JSON.stringify(install(path.resolve(app)), null, 2)); }
  catch (error) { console.error(error.message); process.exitCode = 1; }
}
module.exports = { patchSource, patchRendererSource, prepare, install };
