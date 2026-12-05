'use strict';
const assert = require('node:assert/strict');
const fs = require('node:fs');
const os = require('node:os');
const path = require('node:path');
const vm = require('node:vm');
const patcher = require('./patch-tool-guard.cjs');
const asar = require('./patch-chat-id.cjs');
const { createBridge, decorateTools, POWERSHELL_CONTRACT } = require('./tool-guard-bridge.cjs');
const work = fs.mkdtempSync(path.join(os.tmpdir(), 'rdna2-msty-tool-guard-'));
const bridgePath = path.join(work, 'tool-guard-bridge.cjs');
let checks = 0;
function check(fn) { fn(); checks++; }
const seam = 'async function syntheticCatalog(server){const { tools } = await server.client.listTools();return tools;}async function synthetic(args){const { toolId, functionName, sessionId, toolArgs } = args;const sessionData=args.sessionData,client=sessionData.client,queueKey="fixture",TOOL_USE_TIMEOUT_MS=1000;/* async useTool(args) */return this.runQueuedToolCall(queueKey, async () => {return await client.callTool({name: functionName,arguments: toolArgs}, void 0, {timeout: TOOL_USE_TIMEOUT_MS});});}';
function fixture(file, source = seam) {
  const body = Buffer.from(source), unrelated = Buffer.alloc(2 * 1024 * 1024 + 37, 0x63);
  const header = { files: { 'dist-electron': { files: { main: { files: { 'index.js': { size: body.length, offset: '0' } } } } }, 'unrelated.bin': { size: unrelated.length, offset: String(body.length) } } };
  fs.writeFileSync(file, Buffer.concat([asar.encode(header), body, unrelated]));
}
async function main() {
  const config = { python: process.env.PYTHON || 'C:\\Python315\\python.exe', guardScript: path.resolve(__dirname, '..', 'agent-tools', 'tool_guard.py'), stateDirectory: path.join(work, 'state') };
  if (!path.isAbsolute(config.python)) throw Error('Set PYTHON to an absolute Python 3.10+ path');
  fs.writeFileSync(bridgePath, '/* synthetic external bridge */');
  const original = path.join(work, 'original.asar'), candidate = path.join(work, 'candidate.asar');
  fixture(original); const originalHash = asar.sha(original);
  check(() => { const result = patcher.prepare(original, candidate, bridgePath); assert.equal(result.alreadyPatched, false); assert.equal(result.unchangedPackedFiles, 1); assert.equal(asar.sha(original), originalHash); });
  check(() => { const noOutput = path.join(work, 'not-created.asar'); assert.equal(patcher.prepare(candidate, noOutput, bridgePath).alreadyPatched, true); assert.equal(fs.existsSync(noOutput), false); });
  check(() => { assert.throws(() => patcher.patchSource(seam + seam, bridgePath), /unique native MCP/); assert.throws(() => patcher.patchSource('unsupported', bridgePath), /Unsupported Msty/); });
  check(() => { const first = patcher.patchSource(seam, bridgePath); assert.throws(() => patcher.patchSource(first.source, path.join(work, 'other.cjs')), /different bridge/); });
  check(() => {
    const first = patcher.patchSource(seam, bridgePath), legacy = first.source.replace(patcher.catalogHook(bridgePath), patcher.CATALOG_ANCHOR);
    const upgraded = patcher.patchSource(legacy, bridgePath);
    assert.equal(upgraded.alreadyPatched, false); assert.equal(upgraded.source, first.source);
    assert.equal(upgraded.source.split(patcher.MARKER).length - 1, 1); assert.equal(upgraded.source.split(patcher.CATALOG_MARKER).length - 1, 1);
    assert.equal(patcher.patchSource(upgraded.source, bridgePath).alreadyPatched, true);
    const legacyAsar = path.join(work, 'legacy.asar'), upgradedAsar = path.join(work, 'upgraded.asar'); fixture(legacyAsar, legacy);
    const result = patcher.prepare(legacyAsar, upgradedAsar, bridgePath); assert.equal(result.alreadyPatched, false); assert.equal(result.unchangedPackedFiles, 1);
  });
  check(() => { assert.throws(() => patcher.patchSource(seam.replace(patcher.CATALOG_ANCHOR, '/* unsupported catalog */'), bridgePath), /catalogue seam/); });
  const catalog = Array.from({ length: 122 }, (_, i) => ({ name: 'fixture_' + i, description: 'Unchanged fixture tool', inputSchema: { type: 'object', properties: {} } }));
  catalog.push({ name: 'execute_command', description: 'Run one command using Windows PowerShell.', inputSchema: { type: 'object', properties: { command: { type: 'string' } }, required: ['command'] } });
  const beforeCatalog = JSON.stringify(catalog), decorated = decorateTools('powershell-mcp', catalog);
  check(() => { assert.equal(decorated.length, 123); assert.deepEqual(decorated.map(x => x.name), catalog.map(x => x.name)); assert.equal(JSON.stringify(catalog), beforeCatalog); });
  check(() => { for (let i = 0; i < catalog.length; i++) { assert.equal(decorated[i].inputSchema, catalog[i].inputSchema); if (i < 122) assert.equal(decorated[i], catalog[i]); } assert.equal(decorated[122].description, catalog[122].description + '\n\n' + POWERSHELL_CONTRACT); });
  check(() => { assert.deepEqual(decorateTools('powershell-mcp', decorated), decorated); assert.equal(decorateTools('powershell-mcp', decorated)[122], decorated[122]); assert.equal(decorateTools('other-server', [{ name: 'execute_command', description: 'Other shell tool' }])[0].description, 'Other shell tool'); });
  const catalogPatched = patcher.patchSource(seam, bridgePath);
  const catalogFn = vm.runInNewContext(catalogPatched.source + ';syntheticCatalog', { require: () => ({ decorateTools }) });
  const hookedCatalog = await catalogFn({ toolId: 'powershell-mcp', client: { listTools: async () => ({ tools: catalog }) } });
  check(() => assert.deepEqual(hookedCatalog, decorated));
  check(() => { assert.throws(() => patcher.install(path.join(work, 'MstyStudio.exe'), bridgePath, () => { throw Error('running app'); }), /running app/); });
  check(() => {
    const dir = path.join(work, 'fake-install'); fs.mkdirSync(path.join(dir, 'resources'), { recursive: true });
    const exe = path.join(dir, 'MstyStudio.exe'), archive = path.join(dir, 'resources', 'app.asar'); fixture(archive); const before = asar.sha(archive);
    let closedChecks = 0; const installed = patcher.install(exe, bridgePath, () => { closedChecks++; });
    assert.equal(closedChecks, 2); assert.equal(asar.sha(installed.backup), before); assert.equal(asar.sha(archive), installed.outputSha256);
  });
  const bridge = createBridge(config);
  const tool = { name: 'search_files', inputSchema: { type: 'object', properties: { path: { type: 'string' } }, required: ['path'], additionalProperties: false } };
  const callArguments = { sessionId: 'native-session-A', toolId: 'server-fixture', functionName: tool.name, toolArgs: { path: '/fixture' }, tool };
  const raw = { isError: true, content: [{ type: 'text', text: '100000 entries limit reached' }], structuredContent: { limitReached: true } };
  let actualCalls = 0;
  try {
    // Execute the injected wrapper in a simulated native queue, not a detached library-only test.
    const patched = patcher.patchSource(seam, bridgePath);
    const synthetic = vm.runInNewContext(patched.source + ';synthetic', { require: modulePath => { assert.equal(modulePath, bridgePath); return bridge; } });
    const host = { runQueuedToolCall: (_key, call) => call() };
    const sdk = { callTool: async (payload, _unused, options) => { assert.deepEqual(JSON.parse(JSON.stringify(payload)), { name: tool.name, arguments: callArguments.toolArgs }); assert.equal(options.timeout, 1000); actualCalls++; return raw; } };
    for (let attempt = 0; attempt < 3; attempt++) {
      const result = await synthetic.call(host, { ...callArguments, sessionData: { client: sdk, catalog: { tools: [tool] } } });
      assert.equal(result.content.length, 2); assert.match(result.content[1].text, /^\[Tool Failed: search_files\] Error: .+\. Lesson: .+/); assert.equal(raw.content.length, 1); checks++;
    }
    await assert.rejects(bridge.invoke({ ...callArguments, sessionId: 'native-session-B', call: async () => { actualCalls++; return raw; } }), /^Error: \[Tool Blocked: search_files\] Error: .+\. Lesson: .+/); checks++;
    assert.equal(actualCalls, 3); checks++;
    const successTool = { ...tool, name: 'read_one' }, success = { isError: false, content: [{ type: 'text', text: 'fixture' }] };
    assert.equal(await bridge.invoke({ ...callArguments, functionName: successTool.name, tool: successTool, call: async () => success }), success); checks++;
    const empty = { content: [{ type: 'text', text: 'No matches found' }] };
    assert.equal(await bridge.invoke({ ...callArguments, toolArgs: { path: '/empty' }, call: async () => empty }), empty); checks++;
    await assert.rejects(bridge.invoke({ ...callArguments, toolArgs: { path: 42 }, call: async () => { throw Error('must not execute'); } }), /^Error: \[Tool Rejected: search_files\] Error: .+\. Lesson: .+/); checks++;
    await assert.rejects(bridge.invoke({ ...callArguments, tool: undefined, call: async () => { throw Error('must not execute'); } }), /^Error: \[Tool Rejected: search_files\] Error: The exact advertised MCP schema is unavailable\. Lesson:/); checks++;
    const thrown = Error('native fixture exception');
    await assert.rejects(bridge.invoke({ ...callArguments, toolArgs: { path: '/throws' }, call: async () => { throw thrown; } }), error => error === thrown); checks++;
  } finally { bridge.close(); }
  const restarted = createBridge(config);
  try { await assert.rejects(restarted.invoke({ ...callArguments, sessionId: 'another-native-session-after-restart', call: async () => { throw Error('must not execute'); } }), /^Error: \[Tool Blocked: search_files\] Error: .+\. Lesson: .+/); checks++; }
  finally { restarted.close(); }
  const traceFiles = fs.readdirSync(config.stateDirectory, { recursive: true }).filter(name => name.endsWith('.jsonl'));
  const traces = traceFiles.map(name => fs.readFileSync(path.join(config.stateDirectory, name), 'utf8')).join('\n');
  assert.match(traces, /100000 entries limit reached/); assert.doesNotMatch(traces, /\[Tool Failed:/); checks++;
  console.log(JSON.stringify({ passed: true, checks, synthetic_native_invocation: true, actual_guard_process: true, raw_result_preserved_in_trace: true, success_and_no_match_unchanged: true, stable_retry_block_across_native_sessions_and_restart: true, real_app_not_touched: true, fixtureDirectory: work }));
}
main().catch(error => { console.error(error); process.exitCode = 1; });
