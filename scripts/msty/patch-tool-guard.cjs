/* Original integration code only. No Msty archive or app bundle is distributed. */
'use strict';
const fs = require('node:fs');
const path = require('node:path');
const crypto = require('node:crypto');
const cp = require('node:child_process');
const asarTools = require('./patch-chat-id.cjs');
const CHUNK = 1024 * 1024, MAX_SCRIPT = 16 * CHUNK, MAX_HEADER = 64 * CHUNK;
const ENTRY = 'dist-electron/main/index.js';
const MARKER = '/* RDNA2_TOOL_GUARD_V1 */';
const CATALOG_MARKER = '/* RDNA2_TOOL_CATALOG_V1 */';
const CATALOG_ANCHOR = 'const { tools } = await server.client.listTools();';
// Supported native useTool seam, deliberately exact in identifiers and call options.
const CALL_PATTERN = /return await (client\.callTool\(\{\s*name: functionName,\s*arguments: toolArgs\s*\}, void 0, \{\s*timeout: TOOL_USE_TIMEOUT_MS\s*\}\));/g;

function read(fd, size, position) {
  const body = Buffer.alloc(size); let done = 0;
  while (done < size) { const n = fs.readSync(fd, body, done, size - done, position + done); if (!n) throw Error('Truncated ASAR'); done += n; }
  return body;
}
function copy(fd, out, position, remaining) {
  const buffer = Buffer.alloc(CHUNK);
  while (remaining) { const n = fs.readSync(fd, buffer, 0, Math.min(CHUNK, remaining), position); if (!n) throw Error('Truncated ASAR payload'); fs.writeSync(out, buffer, 0, n); position += n; remaining -= n; }
}
function digest(fd, position, remaining, blockSize = 0) {
  if (blockSize && (!Number.isSafeInteger(blockSize) || blockSize < 1 || blockSize > MAX_HEADER)) throw Error('Unsupported integrity block size');
  const whole = crypto.createHash('sha256'), blocks = [], buffer = Buffer.alloc(CHUNK);
  let block = crypto.createHash('sha256'), used = 0;
  while (remaining) {
    const take = Math.min(CHUNK, remaining, blockSize ? blockSize - used : remaining), n = fs.readSync(fd, buffer, 0, take, position);
    if (n !== take) throw Error('Truncated ASAR payload');
    const part = buffer.subarray(0, n); whole.update(part);
    if (blockSize) { block.update(part); used += n; }
    position += n; remaining -= n;
    if (blockSize && used === blockSize) { blocks.push(block.digest('hex')); block = crypto.createHash('sha256'); used = 0; }
  }
  if (blockSize && (used || !blocks.length)) blocks.push(block.digest('hex'));
  return { hash: whole.digest('hex'), blocks };
}
function catalogHook(bridgePath) {
  return CATALOG_MARKER + 'const { tools: _rdna2NativeTools } = await server.client.listTools();const tools = require(' + JSON.stringify(bridgePath) + ').decorateTools(server.toolId,_rdna2NativeTools);';
}
function patchSource(source, bridgePath) {
  if (!path.isAbsolute(bridgePath)) throw Error('Bridge path must be absolute');
  let changed = false;
  if (source.includes(MARKER)) {
    const expected = 'require(' + JSON.stringify(bridgePath) + ').invoke(';
    if (source.split(MARKER).length !== 2 || !source.includes(expected)) throw Error('Existing tool guard uses a different bridge; restore its backup before changing the data directory');
  } else {
    const matches = [...source.matchAll(CALL_PATTERN)];
    if (matches.length !== 1 || !source.includes('async useTool(args)') || !source.includes('const { toolId, functionName, sessionId, toolArgs } = args;') || !source.includes('this.runQueuedToolCall(queueKey, async () => {')) throw Error('Unsupported Msty build: unique native MCP invocation seam not found; app unchanged');
    const original = matches[0][1];
    const replacement = MARKER + 'return await require(' + JSON.stringify(bridgePath) + ').invoke({sessionId,toolId,functionName,toolArgs,tool:sessionData.catalog?.tools?.find(tool=>tool.name===functionName),call:()=>'+original+'});';
    source = source.replace(matches[0][0], replacement);
    changed = true;
  }
  if (source.includes(CATALOG_MARKER)) {
    if (source.split(CATALOG_MARKER).length !== 2 || !source.includes(catalogHook(bridgePath))) throw Error('Existing catalogue hook is ambiguous or uses a different bridge; app unchanged');
  } else {
    if (source.split(CATALOG_ANCHOR).length !== 2 || source.includes('_rdna2NativeTools')) throw Error('Unsupported Msty build: unique native MCP catalogue seam not found; app unchanged');
    source = source.replace(CATALOG_ANCHOR, catalogHook(bridgePath));
    changed = true;
  }
  return { alreadyPatched: !changed, source };
}
function prepare(source, output, bridgePath) {
  if (path.resolve(source) === path.resolve(output)) throw Error('Candidate must differ from the installed archive');
  const old = asarTools.archive(source), fd = fs.openSync(source, 'r');
  try {
    const list = asarTools.entries(old.header), item = list.find(([name]) => name === ENTRY);
    if (!item || item[1].unpacked || item[1].offset === undefined || item[1].size > MAX_SCRIPT) throw Error('Unsupported Msty main entry; app unchanged');
    const entry = item[1], text = read(fd, entry.size, old.base + Number(entry.offset)).toString('utf8');
    const patched = patchSource(text, bridgePath), sourceSha256 = asarTools.sha(source);
    if (patched.alreadyPatched) return { alreadyPatched: true, entry: ENTRY, sourceSha256 };
    const body = Buffer.from(patched.source), header = structuredClone(old.header), changed = asarTools.entries(header).find(([name]) => name === ENTRY)[1];
    const blockSize = entry.integrity?.blockSize || 4 * CHUNK;
    if (!Number.isSafeInteger(blockSize) || blockSize < 1 || blockSize > MAX_HEADER) throw Error('Unsupported integrity block size');
    const blocks = []; for (let i = 0; i < body.length; i += blockSize) blocks.push(crypto.createHash('sha256').update(body.subarray(i, i + blockSize)).digest('hex'));
    changed.size = body.length;
    changed.integrity = { algorithm: 'SHA256', hash: crypto.createHash('sha256').update(body).digest('hex'), blockSize, blocks };
    const boundary = Number(entry.offset) + entry.size, delta = body.length - entry.size;
    for (const [name, e] of asarTools.entries(header)) if (name !== ENTRY && !e.unpacked && e.offset !== undefined && Number(e.offset) >= boundary) e.offset = String(Number(e.offset) + delta);
    const out = fs.openSync(output, 'wx');
    try { fs.writeSync(out, asarTools.encode(header)); copy(fd, out, old.base, Number(entry.offset)); fs.writeSync(out, body); copy(fd, out, old.base + boundary, old.size - old.base - boundary); fs.fsyncSync(out); }
    finally { fs.closeSync(out); }
    const newer = asarTools.archive(output), inventory = new Map(asarTools.entries(newer.header)), check = fs.openSync(output, 'r');
    let unchangedPackedFiles = 0;
    try {
      if (inventory.size !== list.length) throw Error('Archive inventory changed');
      for (const [name, e] of list) {
        const other = inventory.get(name); if (!other) throw Error('Archive inventory changed');
        if (e.unpacked || e.offset === undefined) { if (JSON.stringify(e) !== JSON.stringify(other)) throw Error('Unpacked metadata changed'); continue; }
        const got = digest(check, newer.base + Number(other.offset), other.size, other.integrity?.blockSize || 0);
        if (name === ENTRY) { if (got.hash !== changed.integrity.hash || JSON.stringify(got.blocks) !== JSON.stringify(blocks)) throw Error('Patched integrity mismatch'); }
        else {
          const original = digest(fd, old.base + Number(e.offset), e.size, e.integrity?.blockSize || 0);
          const beforeMetadata = { ...e }, afterMetadata = { ...other }; delete beforeMetadata.offset; delete afterMetadata.offset;
          if (JSON.stringify(beforeMetadata) !== JSON.stringify(afterMetadata) || got.hash !== original.hash) throw Error('Unrelated app file changed');
          if (e.integrity && (e.integrity.algorithm !== 'SHA256' || e.integrity.hash !== original.hash || JSON.stringify(e.integrity.blocks) !== JSON.stringify(original.blocks))) throw Error('Unrelated integrity mismatch');
          unchangedPackedFiles++;
        }
      }
    } finally { fs.closeSync(check); }
    return { alreadyPatched: false, entry: ENTRY, sourceSha256, outputSha256: asarTools.sha(output), unchangedPackedFiles };
  } finally { fs.closeSync(fd); }
}
function assertClosed(appExe) {
  if (process.platform !== 'win32') throw Error('This installer supports Windows only');
  const script = "$ErrorActionPreference='Stop';$x=@(Get-CimInstance Win32_Process|Where-Object{$_.ExecutablePath -eq '" + appExe.replace(/'/g, "''") + "' -and $_.ProcessId -ne " + process.pid + "});if($x.Count){exit 9}";
  try { cp.execFileSync('powershell.exe', ['-NoProfile', '-NonInteractive', '-Command', script], { windowsHide: true, stdio: 'pipe' }); }
  catch (e) { throw Error(e.status === 9 ? 'Close Msty Studio completely and rerun. No process was stopped.' : 'Could not verify that Msty is closed; app unchanged'); }
}
function install(appExe, bridgePath, verifyClosed = assertClosed) {
  if (!fs.existsSync(bridgePath)) throw Error('Configured tool guard bridge is missing');
  const asar = path.join(path.dirname(appExe), 'resources', 'app.asar'), stamp = new Date().toISOString().replace(/[^0-9]/g, '');
  const candidate = asar + '.rdna2-tool-guard-' + stamp + '.tmp';
  verifyClosed(appExe);
  try {
    const result = prepare(asar, candidate, bridgePath); if (result.alreadyPatched) return result;
    verifyClosed(appExe);
    if (asarTools.sha(asar) !== result.sourceSha256) throw Error('App changed during preparation; cancelled');
    const backup = asar + '.before-rdna2-tool-guard-' + stamp;
    fs.copyFileSync(asar, backup, fs.constants.COPYFILE_EXCL);
    if (asarTools.sha(backup) !== result.sourceSha256 || asarTools.sha(asar) !== result.sourceSha256) throw Error('Backup/source verification failed; app unchanged');
    fs.renameSync(candidate, asar);
    if (asarTools.sha(asar) !== result.outputSha256) throw Error('Installed archive hash mismatch; restore verified backup');
    return { ...result, installed: true, backup, scope: 'native MCP invocation guard only; no full conversation capture' };
  } finally { if (fs.existsSync(candidate)) fs.unlinkSync(candidate); }
}
if (require.main === module) {
  try {
    const arg = name => process.argv[process.argv.indexOf(name) + 1];
    if (!process.argv.includes('--app-exe') || !process.argv.includes('--bridge')) throw Error('Supply --app-exe and --bridge absolute paths');
    console.log(JSON.stringify(install(path.resolve(arg('--app-exe')), path.resolve(arg('--bridge'))), null, 2));
  } catch (error) { console.error(error.message); process.exitCode = 1; }
}
module.exports = { patchSource, prepare, install, ENTRY, MARKER, CATALOG_MARKER, CATALOG_ANCHOR, catalogHook };
