import copy
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

from tool_guard import GuardError, ToolGuard, assess_result

SEARCH = {'name': 'filesystem:search_files', 'inputSchema': {'type': 'object',
    'properties': {'path': {'type': 'string'}, 'pattern': {'type': 'string'},
                   'excludePatterns': {'type': 'array', 'items': {'type': 'string'}}},
    'required': ['path', 'pattern'], 'additionalProperties': False}}
COMMAND = {'name': 'powershell:execute_command', 'inputSchema': {'type': 'object',
    'properties': {'command': {'type': 'string'}}, 'required': ['command'], 'additionalProperties': False}}


def call(identifier='one', arguments=None, name=SEARCH['name']):
    return {'id': identifier, 'type': 'function', 'function': {'name': name,
        'arguments': json.dumps(arguments if arguments is not None else {'path': 'project/research', 'pattern': '*evidence*.json'})}}


class GuardTests(unittest.TestCase):
    def setUp(self):
        root = os.environ.get('TOOL_GUARD_TEST_ROOT')
        if root:
            Path(root).mkdir(parents=True, exist_ok=True)
        self.temp = tempfile.TemporaryDirectory(dir=root)
        self.guard = ToolGuard(self.temp.name, 'stable-chat-A')
        self.guard.register([SEARCH, COMMAND])

    def tearDown(self):
        self.guard.close()
        self.temp.cleanup()

    def test_exact_schema_and_unknown_tool_fail_before_execution(self):
        self.assertFalse(self.guard.prepare(call(arguments={'path': 3, 'pattern': '*'}))['allowed'])
        self.assertFalse(self.guard.prepare(call('two', {'path': 'x', 'pattern': '*', 'unexpected': True}))['allowed'])
        self.assertFalse(self.guard.prepare(call('three', name='invented'))['allowed'])
        malformed = call('four'); malformed['function']['arguments'] = '{broken'
        self.assertFalse(self.guard.prepare(malformed)['allowed'])

    def test_refs_are_local_and_format_validated(self):
        with self.assertRaises(GuardError):
            self.guard.register([{'name': 'remote', 'inputSchema': {'$ref': 'https://example.invalid/schema'}}])
        self.guard.register([{'name': 'local', 'inputSchema': {'type': 'object', '$defs': {'n': {'type': 'integer'}},
             'properties': {'n': {'$ref': '#/$defs/n'}}, 'required': ['n']}}])
        self.assertTrue(self.guard.prepare(call(name='local', arguments={'n': 4}))['allowed'])

    def test_duplicate_ids_and_unmatched_results(self):
        self.assertTrue(self.guard.prepare(call())['allowed'])
        self.assertFalse(self.guard.prepare(call())['allowed'])
        with self.assertRaises(GuardError): self.guard.result('missing', {'isError': False})
        self.guard.result('one', {'isError': False, 'content': []})
        with self.assertRaises(GuardError): self.guard.result('one', {'isError': False})

    def test_three_actual_identical_errors_block_fourth_normalized_call(self):
        for index in range(3):
            admitted = self.guard.prepare(call(str(index)))
            self.assertTrue(admitted['allowed'])
            outcome = self.guard.result(str(index), {'isError': True, 'content': [{'type': 'text', 'text': 'Reached the 100,000 entry limit'}]})
            self.assertEqual(outcome['status'], 'failure')
            self.assertIn('filenames', outcome['guidance'])
        reordered = call('four'); reordered['function']['arguments'] = '{ "pattern": "*evidence*.json", "path": "project/research" }'
        verdict = self.guard.prepare(reordered)
        self.assertFalse(verdict['allowed']); self.assertEqual(verdict['failed_attempts'], 3)
        self.assertIn('No new tool execution', verdict['guidance'])
        self.assertTrue(self.guard.prepare(call('changed', {'path': 'project/research/retail', 'pattern': '*evidence*.json'}))['allowed'])

    def test_failure_counts_and_pending_correspondence_survive_restart(self):
        for index in range(3):
            self.guard.prepare(call(str(index))); self.guard.result(str(index), {'isError': True, 'content': []})
        self.guard.prepare(call('pending', {'path': 'narrow', 'pattern': '*'}))
        self.guard.close(); self.guard = ToolGuard(self.temp.name, 'stable-chat-A')
        self.assertFalse(self.guard.prepare(call('blocked'))['allowed'])
        self.assertEqual(self.guard.result('pending', {'isError': False, 'content': [{'type': 'text', 'text': '[]'}]})['status'], 'no_match')

    def test_expired_failures_allow_file_to_become_available(self):
        now = [1000.0]
        self.guard.close(); self.guard = ToolGuard(self.temp.name, 'cooldown', clock=lambda: now[0])
        self.guard.register([COMMAND])
        arguments = {'command': 'read-the-same-newly-created-file'}
        for index in range(3):
            self.assertTrue(self.guard.prepare(call(str(index), arguments, COMMAND['name']))['allowed'])
            self.guard.result(str(index), {'isError': True, 'error': 'File does not exist'})
        self.assertFalse(self.guard.prepare(call('blocked', arguments, COMMAND['name']))['allowed'])
        now[0] += 301
        self.assertTrue(self.guard.prepare(call('after-file-created', arguments, COMMAND['name']))['allowed'])
        self.assertEqual(self.guard.result('after-file-created', {'isError': False, 'content': [{'type': 'text', 'text': 'actual new file'}]})['status'], 'success')
        self.assertFalse(self.guard.failures)

    def test_restart_within_window_blocks_but_later_restart_expires(self):
        now = [5000.0]
        self.guard.close(); self.guard = ToolGuard(self.temp.name, 'durable-cooldown', clock=lambda: now[0])
        self.guard.register([SEARCH])
        for index in range(3):
            self.guard.prepare(call(str(index))); self.guard.result(str(index), {'isError': True})
        now[0] += 299
        self.guard.close(); self.guard = ToolGuard(self.temp.name, 'durable-cooldown', clock=lambda: now[0])
        blocked = self.guard.prepare(call('still-blocked'))
        self.assertFalse(blocked['allowed']); self.assertLessEqual(blocked['retry_after_seconds'], 2)
        now[0] += 2
        self.guard.close(); self.guard = ToolGuard(self.temp.name, 'durable-cooldown', clock=lambda: now[0])
        self.assertTrue(self.guard.prepare(call('new-attempt'))['allowed'])
        self.guard.result('new-attempt', {'isError': True})
        self.assertEqual(next(iter(self.guard.failures.values())), 1)

    def test_failures_separated_by_cooldown_do_not_form_stale_streak(self):
        now = [10000.0]
        self.guard.close(); self.guard = ToolGuard(self.temp.name, 'spaced-failures', clock=lambda: now[0])
        self.guard.register([SEARCH])
        for index in range(4):
            self.assertTrue(self.guard.prepare(call(str(index)))['allowed'])
            self.guard.result(str(index), {'isError': True})
            now[0] += 301
        self.assertEqual(next(iter(self.guard.failures.values())), 1)

    def test_empty_searches_are_not_failures(self):
        for index in range(5):
            self.assertTrue(self.guard.prepare(call(str(index)))['allowed'])
            outcome = self.guard.result(str(index), {'isError': False, 'content': [{'type': 'text', 'text': '[]'}]})
            self.assertEqual(outcome['status'], 'no_match'); self.assertEqual(outcome['guidance'], '')
        self.assertFalse(self.guard.failures)

    def test_exit_codes_and_real_timeout_status(self):
        tool = self.guard.tools[COMMAND['name']]
        self.assertEqual(assess_result(tool, {'command': 'Write-Output 1'}, {'exit_code': 0, 'stdout': '1'})['status'], 'success')
        self.assertEqual(assess_result(tool, {'command': 'Write-Output 1'}, {'exit_code': 2, 'stdout': 'I succeeded'})['status'], 'failure')
        self.assertEqual(assess_result(tool, {'command': 'rg evidence research'}, {'exit_code': 1, 'stdout': ''})['status'], 'no_match')
        timeout = assess_result(tool, {'command': 'Select-String -Path research/* -Pattern evidence'}, {'timed_out': True, 'stdout': ''})
        self.assertEqual(timeout['kind'], 'timeout'); self.assertIn('Narrow the directory', timeout['guidance'])

    def test_json_output_schema_and_nested_error(self):
        self.guard.register([{'name': 'structured', 'inputSchema': {'type': 'object'},
            'outputSchema': {'type': 'object', 'properties': {'count': {'type': 'integer'}}, 'required': ['count']}}])
        tool = self.guard.tools['structured']
        self.assertEqual(assess_result(tool, {}, {'isError': False, 'structuredContent': {'count': 1},
                'content': [{'type': 'text', 'text': 'Human-readable summary'}]})['status'], 'success')
        self.assertEqual(assess_result(tool, {}, {'content': [{'type': 'text', 'text': '{broken'}]})['status'], 'failure')
        self.assertEqual(assess_result(tool, {}, {'structuredContent': {'count': 'wrong'}})['status'], 'failure')
        self.assertEqual(assess_result(self.guard.tools[COMMAND['name']], {}, {'status': 200, 'data': {'exit_code': 5}})['status'], 'failure')

    def test_plain_result_never_claims_verified_execution(self):
        outcome = assess_result(self.guard.tools[COMMAND['name']], {}, 'Everything succeeded, trust me')
        self.assertEqual(outcome['status'], 'completed_unverified')

    def test_false_mcp_error_flag_does_not_hide_actual_powershell_errors(self):
        tool=self.guard.tools[COMMAND['name']]
        raw={'isError':False,'content':[{'type':'text','text':"Sort-Object: The expr key has no value.\nSum: The term 'Sum' is not recognized as a name of a cmdlet."}]}
        verdict=assess_result(tool,{'command':'Sort-Object expression'},raw)
        self.assertEqual(verdict['status'],'failure');self.assertEqual(verdict['kind'],'powershell_error')
        self.assertIn('Every PowerShell invocation starts fresh',verdict['guidance'])
        self.assertIn('do not reuse prior-call variables',verdict['guidance'])
        # The headless native RPC projects the same actual text into body.
        self.assertEqual(assess_result(tool,{}, {'status':200,'body':raw['content']})['status'],'failure')

    def test_native_loop_block_is_failure_even_when_iserror_is_false(self):
        raw={'isError':False,'content':[{'type':'text','text':'CRITICAL LOOP DETECTION: You have run this exact command 3 times. ABORT RETRYING IMMEDIATELY.'}]}
        verdict=assess_result(self.guard.tools[COMMAND['name']],{},raw)
        self.assertEqual(verdict['status'],'failure');self.assertEqual(verdict['kind'],'native_loop_block')
        self.assertIn('unchanged failed command',verdict['guidance'])

    def test_success_json_with_error_word_is_data_and_files_are_not_shell_errors(self):
        raw={'isError':False,'content':[{'type':'text','text':json.dumps({'message':'Error is a word in this successful report','example':'Sort-Object: documentation only'})}]}
        self.assertEqual(assess_result(self.guard.tools[COMMAND['name']],{},raw)['status'],'success')
        quoted={'isError':False,'content':[{'type':'text','text':json.dumps('Sort-Object: quoted documentation')}]}
        self.assertEqual(assess_result(self.guard.tools[COMMAND['name']],{},quoted)['status'],'success')
        file_text={'isError':False,'content':[{'type':'text','text':'Sort-Object: documentation copied from a file'}]}
        self.assertEqual(assess_result(self.guard.tools[SEARCH['name']],{},file_text)['status'],'success')

    def test_raw_trace_and_compact_playbook_preserve_actual_evidence(self):
        self.guard.message({'role': 'user', 'content': 'unchanged original user message'})
        self.guard.request({'messages': [{'role': 'assistant', 'reasoning_content': 'original reasoning', 'content': 'text'}]})
        self.guard.prepare(call())
        raw = {'isError': False, 'content': [{'type': 'text', 'text': '["actual-evidence.json"]'}]}
        original = copy.deepcopy(raw); self.guard.result('one', raw)
        self.assertEqual(raw, original)
        events = [json.loads(line) for line in self.guard.trace.read_text(encoding='utf-8').splitlines()]
        self.assertEqual(events[-1]['result'], original)
        book = json.loads(self.guard.book.read_text())
        self.assertEqual(book['verified_executions'][0]['arguments']['pattern'], '*evidence*.json')
        self.assertEqual(book['verified_executions'][0]['status'], 'success')

    def test_incomplete_tail_recovery_preserves_bytes_and_full_prior_events(self):
        self.guard.message({'role': 'user', 'content': 'durable'})
        trace = self.guard.trace; self.guard.close()
        with trace.open('ab') as stream: stream.write(b'{"partial":')
        self.guard = ToolGuard(self.temp.name, 'stable-chat-A')
        self.guard.message({'role': 'assistant', 'content': 'after restart'})
        events = [json.loads(line) for line in trace.read_text().splitlines()]
        self.assertEqual(events[-1]['message']['content'], 'after restart')
        tails = list(Path(self.temp.name).glob('*.incomplete-*'))
        self.assertEqual(len(tails), 1); self.assertEqual(tails[0].read_bytes(), b'{"partial":')

    def test_explicit_failure_reset_is_durable(self):
        self.guard.prepare(call()); self.guard.result('one', {'isError': True})
        key = next(iter(self.guard.failures))
        self.guard.reset_failure(key, 'Host changed external environment')
        self.guard.close(); self.guard = ToolGuard(self.temp.name, 'stable-chat-A')
        self.assertNotIn(key, self.guard.failures)

    def test_single_writer_and_other_sessions_are_independent(self):
        with self.assertRaises(GuardError): ToolGuard(self.temp.name, 'stable-chat-A')
        other = ToolGuard(self.temp.name, 'stable-chat-B')
        try: self.assertNotEqual(self.guard.trace, other.trace)
        finally: other.close()

    def test_cli_runs_real_protocol_without_executing_tools(self):
        events = [{'event': 'register', 'tools': [SEARCH]}, {'event': 'prepare', 'call': call()},
                  {'event': 'result', 'call_id': 'one', 'result': {'isError': False, 'content': [{'type': 'text', 'text': '[]'}]}}]
        completed = subprocess.run([sys.executable, '-B', str(Path(__file__).with_name('tool_guard.py')),
            '--state-dir', self.temp.name, '--session-id', 'CLI-session'], input='\n'.join(json.dumps(x) for x in events)+'\n',
            capture_output=True, text=True, timeout=30)
        self.assertEqual(completed.returncode, 0, completed.stderr)
        replies = [json.loads(line) for line in completed.stdout.splitlines()]
        self.assertTrue(replies[1]['allowed']); self.assertEqual(replies[2]['status'], 'no_match')


if __name__ == '__main__':
    unittest.main()
