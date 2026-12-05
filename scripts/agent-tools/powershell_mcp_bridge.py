#!/usr/bin/env python3
import os
import re
import time
import threading
import shutil
import subprocess
import sys

# Locate PowerShell 7 (pwsh.exe)
PWSH_CANDIDATES = [
    shutil.which("pwsh.exe"),
    shutil.which("pwsh"),
    os.path.expandvars(r"%LOCALAPPDATA%\Microsoft\WindowsApps\pwsh.exe"),
    r"C:\Program Files\PowerShell\7\pwsh.exe",
    r"C:\Program Files (x86)\PowerShell\7\pwsh.exe",
]
PWSH_EXE = next((p for p in PWSH_CANDIDATES if p and os.path.exists(p)), "pwsh.exe")

# Support both MCP SDK 1.x (FastMCP) and 2.x (MCPServer)
try:
    from mcp.server.fastmcp import FastMCP
    mcp = FastMCP("PowerShell-PythonBridge")
except (ImportError, ModuleNotFoundError):
    from mcp.server.mcpserver import MCPServer
    mcp = MCPServer("PowerShell-PythonBridge")

try:
    from mcp.server.fastmcp.exceptions import ToolError
except ImportError:
    class ToolError(RuntimeError):
        pass

history = {}
_history_lock = threading.Lock()
FAILURE_COOLDOWN = 300

def _check_failure_limit(command):
    now = time.monotonic()
    with _history_lock:
        item = history.get(command)
        if item and now - item[1] >= FAILURE_COOLDOWN:
            del history[command]
            item = None
        if item and item[0] >= 3:
            raise ToolError("This exact command failed three times. Stop repeating it, correct the cause, or wait for the 300-second failure cooldown.")

def _record_failure(command, message):
    now = time.monotonic()
    with _history_lock:
        item = history.get(command)
        count = item[0] if item and now - item[1] < FAILURE_COOLDOWN else 0
        history[command] = (count + 1, now)
    raise ToolError(message)

def _record_success(command):
    with _history_lock:
        history.pop(command, None)

_PS_ERROR = re.compile(r"CategoryInfo\s*:|FullyQualifiedErrorId\s*:|\b(?:ParserError|CommandNotFoundException|ParameterBindingException|RuntimeException|MethodInvocationException)\b|is not recognized as (?:a|the) name of a (?:cmdlet|function)", re.I)


def _command_job(process):
    """Attach only this newly created command to its own unnamed Windows job."""
    if os.name != "nt":
        return None
    import ctypes
    from ctypes import wintypes
    kernel = ctypes.WinDLL("kernel32", use_last_error=True)
    kernel.CreateJobObjectW.argtypes = [wintypes.LPVOID, wintypes.LPCWSTR]
    kernel.CreateJobObjectW.restype = wintypes.HANDLE
    kernel.AssignProcessToJobObject.argtypes = [wintypes.HANDLE, wintypes.HANDLE]
    kernel.AssignProcessToJobObject.restype = wintypes.BOOL
    kernel.TerminateJobObject.argtypes = [wintypes.HANDLE, wintypes.UINT]
    kernel.TerminateJobObject.restype = wintypes.BOOL
    kernel.CloseHandle.argtypes = [wintypes.HANDLE]
    kernel.CloseHandle.restype = wintypes.BOOL
    job = kernel.CreateJobObjectW(None, None)
    if not job:
        raise OSError(ctypes.get_last_error(), "Cannot create private command job")
    if not kernel.AssignProcessToJobObject(job, wintypes.HANDLE(int(process._handle))):
        error = ctypes.get_last_error()
        kernel.CloseHandle(job)
        raise OSError(error, "Cannot isolate the new command process")
    return kernel, job


def _stop_command(process, job):
    # An unnamed job contains only the command we just created and its future
    # descendants. No shared service, existing PID or external job is adopted.
    if job is not None:
        kernel, handle = job
        kernel.TerminateJobObject(handle, 1)
    if process.poll() is None:
        process.kill()
    try:
        process.communicate(timeout=2)
    except subprocess.TimeoutExpired:
        # Never perform an unbounded communicate/wait/pipe close here. Reader
        # threads are daemon threads in Windows Popen; they must not hold RPC.
        pass


@mcp.tool()
def execute_command(command: str) -> str:
    """Run one command using Windows PowerShell. Use PowerShell syntax, not Bash.

    For arithmetic use a PowerShell expression such as (43 * 19) + 2.
    Quote executable arguments using PowerShell quoting. Commands run without
    interactive input. Returns standard output and errors; execution times out
    after 24 seconds. Each call starts a fresh session: variables/functions do
    not persist. Do not start interactive input or long-lived child processes;
    inherited output handles can keep the call waiting until its timeout.
    Correct the reported cause rather than retrying an unchanged failing call.
    """
    k = command.strip()
    _check_failure_limit(k)
    process = None
    job = None
    try:
        process = subprocess.Popen(
            [PWSH_EXE, "-NoLogo", "-NoProfile", "-NonInteractive", "-Command", command],
            stdin=subprocess.DEVNULL,
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
            text=True,
            creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0),
        )
        job = _command_job(process)
        stdout, stderr = process.communicate(timeout=24)
        output = (stdout + "\n" + stderr).strip() if (stdout or stderr) else "Command executed successfully."
        # Successful source/log reads can legitimately print error-class names.
        # Inspect the actual error stream; stdout remains ordinary user data.
        plain_stderr = re.sub(r"\x1b\[[0-?]*[ -/]*[@-~]", "", stderr or "")
        if process.returncode != 0:
            _record_failure(k, "PowerShell exited with code " + str(process.returncode) + ": " + output)
        if _PS_ERROR.search(plain_stderr):
            _record_failure(k, "PowerShell reported an error: " + output)
        _record_success(k)
        return output
    except subprocess.TimeoutExpired:
        if process is not None:
            _stop_command(process, job)
        _record_failure(k, "This command timed out at 24 seconds. Do not repeat it unchanged; narrow the scope or remove interactive/background child-process work.")
    except OSError as error:
        if process is not None:
            _stop_command(process, job)
        _record_failure(k, "Unable to start an isolated PowerShell command: " + str(error))
    finally:
        if job is not None:
            # No KILL_ON_JOB_CLOSE flag: successful user-launched background
            # processes retain their normal lifetime. Timeout explicitly kills.
            kernel, handle = job
            kernel.CloseHandle(handle)


if __name__ == "__main__":
    mcp.run(transport="stdio")
