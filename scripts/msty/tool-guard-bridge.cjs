/* Original integration code. Runs in Msty's Node main process, outside app.asar. */
'use strict';
const fs = require('node:fs');
const path = require('node:path');
const cp = require('node:child_process');
const crypto = require('node:crypto');
const POWERSHELL_CONTRACT = 'PowerShell invocation contract: Every invocation runs in a fresh, stateless process. Include all required file loads and variable definitions in each command; variables and functions from earlier calls do not persist. Treat error output as a failed computation, never as data. Inspect and correct an error before retrying; do not repeat an unchanged failed command. The native execute_command timeout is 24 seconds; commands must finish within that bound. Avoid interactive commands and background child processes that keep inherited standard output or error open. Do not wrap PowerShell in another shell unless necessary. If a child process is needed, redirect its output and wait within the bound.';

function decorateTools(serverId, tools) {
  if (!Array.isArray(tools)) return tools;
  return tools.map(tool => {
    if (!tool || tool.name !== 'execute_command') return tool;
    if (String(serverId).toLowerCase() !== 'powershell-mcp' && !/\bWindows PowerShell\b/i.test(tool.description || '')) return tool;
    const description = typeof tool.description === 'string' ? tool.description : '';
    if (description.includes(POWERSHELL_CONTRACT)) return tool;
    // Only this description changes; retain names, schemas and all other metadata.
    return { ...tool, description: description.trimEnd() + '\n\n' + POWERSHELL_CONTRACT };
  });
}

function shortText(value, limit = 500) {
  return String(value || '').replace(/\s+/g, ' ').trim().slice(0, limit);
}
function toolNotice(label, functionName, reason, guidance) {
  const error = shortText(reason || 'The tool call could not be verified', 300).replace(/[.\s]+$/, '');
  let lesson = shortText(guidance)
    .replace(/^Host verification:\s*FAILURE\s*\([^)]*\)\.\s*/i, '')
    .replace(/^Host guard:\s*(?:INVALID tool call\.|BLOCKED[^.]*\.)\s*/i, '');
  if (lesson.startsWith(error)) lesson = lesson.slice(error.length).replace(/^[.\s]+/, '');
  lesson = lesson.replace(/\s*No (?:new )?tool execution occurred\.?\s*$/i, '').trim();
  if (!lesson) lesson = 'Check the actual error and change the arguments, scope, or tool before retrying.';
  return '[Tool ' + label + ': ' + shortText(functionName || 'unknown', 120) + '] Error: ' + error + '. Lesson: ' + lesson;
}

class GuardSession {
  constructor(config, sessionId) {
    const tmp = path.join(config.stateDirectory, 'tmp');
    fs.mkdirSync(tmp, { recursive: true });
    this.pending = null;
    this.buffer = '';
    this.failure = null;
    this.tail = Promise.resolve();
    this.child = cp.spawn(config.python, [
      '-B', '-u', config.guardScript, '--state-dir', config.stateDirectory,
      '--session-id', sessionId
    ], {
      windowsHide: true,
      stdio: ['pipe', 'pipe', 'pipe'],
      env: { ...process.env, TEMP: tmp, TMP: tmp, PYTHONDONTWRITEBYTECODE: '1' }
    });
    this.stderr = '';
    this.child.stderr.on('data', part => { this.stderr = (this.stderr + part).slice(-4096); });
    this.child.stdout.setEncoding('utf8');
    this.child.stdout.on('data', part => {
      this.buffer += part;
      if (Buffer.byteLength(this.buffer) > 4 * 1024 * 1024) return this.fail(Error('Guard response exceeded 4 MiB'));
      let newline;
      while ((newline = this.buffer.indexOf('\n')) >= 0) {
        const line = this.buffer.slice(0, newline).trim();
        this.buffer = this.buffer.slice(newline + 1);
        if (!line) continue;
        if (!this.pending) return this.fail(Error('Unexpected guard response'));
        const pending = this.pending;
        this.pending = null;
        clearTimeout(pending.timer);
        try { pending.resolve(JSON.parse(line)); }
        catch { this.fail(Error('Guard returned invalid JSON')); pending.reject(this.failure); }
      }
    });
    this.child.on('error', err => this.fail(err));
    this.child.on('exit', (code, signal) => this.fail(Error('Guard stopped (' + (signal || code) + '). ' + this.stderr)));
  }
  fail(error) {
    if (!this.failure) this.failure = error;
    if (this.pending) {
      clearTimeout(this.pending.timer);
      this.pending.reject(this.failure);
      this.pending = null;
    }
    this.child.kill();
  }
  event(event) {
    const run = this.tail.then(() => {
      if (this.failure) throw this.failure;
      return new Promise((resolve, reject) => {
        const timer = setTimeout(() => this.fail(Error('Guard response timed out')), 30000);
        this.pending = { resolve, reject, timer };
        this.child.stdin.write(JSON.stringify(event) + '\n', err => { if (err) this.fail(err); });
      });
    });
    this.tail = run.catch(() => {});
    return run;
  }
  close() { this.child.stdin.end(); this.child.kill(); }
}

function createBridge(config) {
  for (const field of ['python', 'guardScript', 'stateDirectory']) {
    if (!config || typeof config[field] !== 'string' || !path.isAbsolute(config[field])) throw Error('Invalid tool guard configuration: ' + field);
  }
  const sessions = new Map();
  function getSession(nativeId) {
    if (typeof nativeId !== 'string' || !nativeId) throw Error('Tool guard requires the native tool session ID');
    // Msty can recreate MCP sessions. This durable namespace intentionally spans native sessions/chats.
    const sessionId = config.namespace || 'msty-native-tools-v1';
    if (!sessions.has(sessionId)) sessions.set(sessionId, new GuardSession(config, sessionId));
    return sessions.get(sessionId);
  }
  return {
    async invoke({ sessionId, toolId, functionName, toolArgs, tool, call }) {
      if (typeof call !== 'function') throw Error(toolNotice('Rejected', functionName, 'Missing native tool invocation', 'Prepare the native tool connection again.'));
      if (!tool || tool.name !== functionName || !tool.inputSchema) throw Error(toolNotice('Rejected', functionName, 'The exact advertised MCP schema is unavailable', 'Prepare the tools again before invoking this function.'));
      const session = getSession(sessionId);
      // MCP tool names are server scoped. The qualified name is trace metadata only.
      const name = JSON.stringify([toolId, functionName]);
      const registration = await session.event({ event: 'register', tools: [{ ...tool, name }] });
      if (registration.ok !== true) throw Error(toolNotice('Rejected', functionName, registration.error || 'The advertised schema could not be registered', 'Correct the advertised tool schema before retrying.'));
      // Native useTool does not receive the model's call ID. This UUID identifies this host invocation.
      const id = crypto.randomUUID();
      const prepared = await session.event({ event: 'prepare', call: {
        id, type: 'function', function: { name, arguments: JSON.stringify(toolArgs) }
      } });
      if (prepared.allowed !== true) {
        const blocked = prepared.reason === 'identical_failed_call';
        let reason = prepared.error || prepared.reason || 'Schema or call identity validation failed';
        if (blocked) reason = 'The identical call already failed ' + (prepared.failed_attempts || 3) + ' times';
        else if (prepared.reason === 'invalid_call' && prepared.guidance) reason = shortText(prepared.guidance).replace(/^Host guard:\s*INVALID tool call\.\s*/i, '').replace(/\.\s*No tool execution occurred\.?$/i, '');
        throw Error(toolNotice(blocked ? 'Blocked' : 'Rejected', functionName, reason, prepared.guidance));
      }
      let result;
      try { result = await call(); }
      catch (error) {
        try { await session.event({ event: 'result', call_id: id, result: { isError: true, error: error instanceof Error ? error.message : String(error) } }); }
        catch (guardError) { console.warn('[RDNA2 tool guard] Failed to record native exception:', guardError.message); }
        throw error;
      }
      try {
        const verdict = await session.event({ event: 'result', call_id: id, result });
        if (verdict.ok !== true) throw Error(verdict.error || 'Guard rejected result record');
        if (verdict.status === 'failure') {
          // The trace above has the unmodified response. Only an error receives an extra host lesson.
          if (result && typeof result === 'object' && Array.isArray(result.content)) {
            return { ...result, content: [...result.content, { type: 'text', text: toolNotice('Failed', functionName, verdict.reason || verdict.kind, verdict.guidance) }] };
          }
        }
      } catch (error) {
        // Execution has already happened. Preserve the raw MCP result; do not turn a completed action into a retry.
        console.warn('[RDNA2 tool guard] Result recording failed; original MCP result preserved:', error.message);
      }
      return result;
    },
    close() { for (const session of sessions.values()) session.close(); sessions.clear(); }
  };
}

let defaultBridge;
function invoke(args) {
  if (!defaultBridge) {
    const config = JSON.parse(fs.readFileSync(path.join(__dirname, 'tool-guard-config.json'), 'utf8').replace(/^\uFEFF/, ''));
    defaultBridge = createBridge(config);
    process.once('exit', () => defaultBridge.close());
  }
  return defaultBridge.invoke(args);
}
module.exports = { invoke, createBridge, decorateTools, POWERSHELL_CONTRACT };
