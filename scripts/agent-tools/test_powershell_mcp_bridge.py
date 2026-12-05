"""Owned bridge regression checks: no shell, MCP service or model is started."""
import sys,time,types,unittest
from pathlib import Path
from unittest.mock import patch
sys.path.insert(0,str(Path(__file__).resolve().parent))
import powershell_mcp_bridge as bridge

class BridgeTests(unittest.TestCase):
    def setUp(self):
        bridge.history.clear()
        self.clock=[0.0];self.calls=[]
        self.scenario={'rc':0,'stdout':'successful output','stderr':'','timeout':False}
        outer=self
        class Process:
            def __init__(self,*args,**kwargs):
                self.returncode=None;self.timeouts=[];outer.calls.append(self)
                assert kwargs['stdin']==bridge.subprocess.DEVNULL
                assert '-NonInteractive' in args[0]
            def communicate(self,timeout=None):
                assert timeout is not None
                self.timeouts.append(timeout)
                if outer.scenario['timeout'] and len(self.timeouts)==1:
                    raise bridge.subprocess.TimeoutExpired('synthetic probe',timeout)
                self.returncode=outer.scenario['rc']
                return outer.scenario['stdout'],outer.scenario['stderr']
            def poll(self):return self.returncode
            def kill(self):self.returncode=-9
        self.patches=[patch.object(bridge,'time',types.SimpleNamespace(monotonic=lambda:self.clock[0])),patch.object(bridge,'_command_job',lambda p:None),patch.object(bridge.subprocess,'Popen',Process)]
        for item in self.patches:item.start()
    def tearDown(self):
        for item in reversed(self.patches):item.stop()
        bridge.history.clear()
    def attempt_failure(self,command='failing command'):
        self.scenario.update(rc=1,stdout='',stderr='synthetic failure')
        with self.assertRaises(bridge.ToolError):bridge.execute_command(command)
    def test_four_successes_remain_allowed(self):
        for _ in range(4):self.assertEqual(bridge.execute_command('same command'),'successful output')
        self.assertEqual(len(self.calls),4)
    def test_three_actual_failures_are_signalled(self):
        for _ in range(3):self.attempt_failure()
        self.assertEqual(len(self.calls),3)
    def test_fourth_failure_is_blocked_before_execution(self):
        for _ in range(3):self.attempt_failure()
        with self.assertRaises(bridge.ToolError):bridge.execute_command('failing command')
        self.assertEqual(len(self.calls),3)
    def test_actual_failure_cooldown_expires(self):
        for _ in range(3):self.attempt_failure()
        self.clock[0]=301;self.attempt_failure()
        self.assertEqual(len(self.calls),4)
        self.assertEqual(bridge.history['failing command'][0],1)
    def test_success_clears_failure_streak(self):
        self.attempt_failure();self.scenario.update(rc=0,stdout='successful output',stderr='')
        self.assertEqual(bridge.execute_command('failing command'),'successful output')
        self.assertNotIn('failing command',bridge.history)
    def test_zero_exit_powershell_error_is_not_success(self):
        self.scenario.update(rc=0,stdout='',stderr="Sum: The term 'Sum' is not recognized as a name of a cmdlet")
        with self.assertRaises(bridge.ToolError):bridge.execute_command('synthetic invalid expression')
    def test_successful_stdout_may_contain_error_class_names(self):
        self.scenario.update(rc=0,stdout='source contains RuntimeException and ParserError',stderr='')
        self.assertEqual(bridge.execute_command('synthetic successful log read'),'source contains RuntimeException and ParserError')
    def test_timeout_cleanup_waits_are_bounded(self):
        self.scenario.update(timeout=True)
        started=time.monotonic()
        with self.assertRaises(bridge.ToolError):bridge.execute_command('synthetic timeout')
        self.assertEqual(self.calls[-1].timeouts,[24,2])
        self.assertLess(time.monotonic()-started,1)

if __name__=='__main__':unittest.main()
