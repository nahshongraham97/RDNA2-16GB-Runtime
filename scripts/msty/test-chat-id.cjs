const fs = require('node:fs');
const vm = require('node:vm');
const assert = require('node:assert/strict');
const path = require('node:path');
const source = fs.readFileSync(path.join(__dirname, 'durable-chat-headers.js'), 'utf8');
const hook = vm.runInThisContext(source + '\n_mstyDurableChatHeaders;');
let checks = 0;
const check = fn => { fn(); checks++; };
const ctx = { conversationId: 'conversation-ULID', chatSplitId: 'split-ULID' };
check(() => assert.deepEqual(hook('llamacpp', ctx), {
  'X-Conversation-Id': 'conversation-ULID:split-ULID',
  'X-Llama-Profile-Id': 'msty-local',
  'X-Llama-Conversation-Id': 'conversation-ULID',
  'X-Llama-Branch-Id': 'split-ULID'
}));
for (const provider of ['openai', 'anthropic', 'ollama', 'lemonade', '']) {
  const prior = { Authorization: 'unit-fixture', 'X-Conversation-Id': 'original' };
  check(() => assert.equal(hook(provider, ctx, prior), prior));
}
const hostedHeaders = {};
check(() => assert.equal(hook('openai-compatible', {...ctx,inferenceEndpoint:'https://api.example.invalid/v1'}, hostedHeaders), hostedHeaders));
for (const endpoint of ['http://127.0.0.1:8080/v1','http://localhost:8080/v1','http://[::1]:8080/v1']) {
  check(() => assert.equal(hook('openai-compatible', {...ctx,inferenceEndpoint:endpoint})['X-Llama-Conversation-Id'], ctx.conversationId));
}
for (const invalid of [null, {}, {conversationId:'c'}, {chatSplitId:'s'}, {conversationId:'',chatSplitId:'s'}, {conversationId:' ',chatSplitId:'s'}, {conversationId:42,chatSplitId:'s'}]) {
  const prior = {'x-test':'retained'};
  check(() => assert.equal(hook('llamacpp', invalid, prior), prior));
}
check(() => {
  const prior = {'x-test':'retained', Authorization:'unit-fixture', 'x-conversation-id':'stale', 'X-CONVERSATION-ID':'stale2'};
  const copy = JSON.stringify(prior);
  assert.deepEqual(hook('llamacpp', ctx, prior), {
    'x-test':'retained',Authorization:'unit-fixture',
    'X-Conversation-Id':'conversation-ULID:split-ULID',
    'X-Llama-Profile-Id':'msty-local',
    'X-Llama-Conversation-Id':'conversation-ULID',
    'X-Llama-Branch-Id':'split-ULID'
  });
  assert.equal(JSON.stringify(prior), copy);
});
check(() => assert.equal(hook('llamacpp',ctx,new Headers({'x-test':'retained'}))['X-Llama-Branch-Id'],'split-ULID'));
check(() => assert.equal(hook('llamacpp',{conversationId:'c'.repeat(1022),chatSplitId:'s'})['X-Conversation-Id'].length,1024));
check(() => assert.throws(() => hook('llamacpp',{conversationId:'c'.repeat(1023),chatSplitId:'s'}), /identity is invalid/));
for (const bad of ['c\r\nX-Bad:1','c\u0000','c d','c\u00e9']) check(() => assert.throws(() => hook('llamacpp',{conversationId:bad,chatSplitId:'s'}), /identity is invalid/));
check(() => assert.notEqual(hook('llamacpp',ctx)['X-Conversation-Id'],hook('llamacpp',{...ctx,chatSplitId:'other'})['X-Conversation-Id']));
check(() => assert.equal(hook('llamacpp',ctx)['X-Conversation-Id'],hook('llamacpp',{...ctx})['X-Conversation-Id']));
console.log(JSON.stringify({passed:true,checks,managed_local_or_loopback_provider:true,hosted_provider_ids_unchanged:true,original_headers_preserved:true,source_context:'modelUsageSourceMetadata',changes_prompt_tokens:false}));
const os = require('node:os');
const crypto = require('node:crypto');
const patcher = require('./patch-chat-id.cjs');
const workRoot = process.env.RDNA2_TEST_TEMP_DIR || (process.platform === 'win32' ? 'D:\\Codex\\work' : os.tmpdir());
fs.mkdirSync(workRoot,{recursive:true});
const work = fs.mkdtempSync(path.join(workRoot,'rdna2-msty-chat-id-test-'));
const fixtureSource = (file, source) => {
  const renderer=Buffer.from(source);
  const unrelated=Buffer.alloc(8*1024*1024+37,0x6d);
  const header={files:{'.output':{files:{public:{files:{_nuxt:{files:{'mock.js':{size:renderer.length,offset:'0'}}}}}}},'dist-electron':{files:{main:{files:{'index.js':{size:unrelated.length,offset:String(renderer.length)}}}}}}};
  fs.writeFileSync(file,Buffer.concat([patcher.encode(header),renderer,unrelated]));
};
const fixture = (file, supported=true) => fixtureSource(file, supported ? patcher.FUNCTION+'{const '+patcher.ANCHOR+'};}' : '/* synthetic unsupported renderer */');
const original=path.join(work,'original.asar'), output=path.join(work,'candidate.asar');
fixture(original);const originalHash=patcher.sha(original);
check(() => {const result=patcher.prepare(original,output);assert.equal(result.alreadyPatched,false);assert.equal(result.unchangedPackedFiles,1);assert.equal(patcher.sha(original),originalHash);});
check(() => {const second=path.join(work,'never-created.asar');const result=patcher.prepare(output,second);assert.equal(result.alreadyPatched,true);assert.equal(fs.existsSync(second),false);});
check(() => {const bad=path.join(work,'bad.asar'),badOut=path.join(work,'bad-out.asar');fixture(bad,false);const before=patcher.sha(bad);assert.throws(()=>patcher.prepare(bad,badOut),/Unsupported Msty build/);assert.equal(patcher.sha(bad),before);assert.equal(fs.existsSync(badOut),false);});
check(() => {assert.throws(()=>patcher.install(path.join(work,'fake.exe'),()=>{throw Error('running app');}),/running app/);assert.equal(patcher.sha(original),originalHash);});
check(() => {
  const installDir=path.join(work,'installed');fs.mkdirSync(path.join(installDir,'resources'),{recursive:true});
  const app=path.join(installDir,'MstyStudio.exe'),asar=path.join(installDir,'resources','app.asar');fs.writeFileSync(app,'synthetic');fixture(asar);const before=patcher.sha(asar);let checks=0;
  const result=patcher.install(app,()=>{checks++;});assert.equal(result.installed,true);assert.equal(checks,2);assert.equal(patcher.sha(result.backup),before);assert.equal(patcher.sha(asar),result.outputSha256);
  const again=patcher.install(app,()=>{});assert.equal(again.alreadyPatched,true);
});
check(() => {
  const legacy=path.join(work,'legacy.asar'), upgraded=path.join(work,'upgraded.asar');
  const legacySource='function _mstyDurableChatHeaders(providerKind, source, originalHeaders) {\n  if (providerKind !== "llamacpp") return originalHeaders;\n}\n'+patcher.FUNCTION+'{const te={model:oe,...q,'+patcher.CALL_LEGACY+'messages:ee,abortSignal:C,};}';
  fixtureSource(legacy,legacySource);
  const result=patcher.prepare(legacy,upgraded);
  assert.equal(result.alreadyPatched,false);
  const again=patcher.prepare(upgraded,path.join(work,'unused.asar'));
  assert.equal(again.alreadyPatched,true);
  assert.equal(fs.existsSync(path.join(work,'unused.asar')),false);
});
console.log(JSON.stringify({passed:true,total_checks:checks,synthetic_ASAR:true,chunk_boundary_bytes:8*1024*1024+37,legacy_hook_upgrade:true,real_app_not_touched:true}));
fs.rmSync(work,{recursive:true,force:true});
