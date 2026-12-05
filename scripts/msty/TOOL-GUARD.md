# Optional native MCP tool guard

Close Msty Studio, then double-click **Enable-Msty-Tool-Guard.cmd**. This separate opt-in installer requires Python 3.10 or newer. It creates a private Python environment and installs the dependency listed in `scripts/agent-tools/requirements.txt`. It uses Node.js when present, otherwise Msty's Electron Node mode; builds disabling that mode need Node.js. The installer discovers Msty or opens an executable picker. It does not launch Msty, stop a process, or run an MCP tool.

Data defaults to `user-data\tool-guard` inside the extracted package, independent of Msty's installation folder and drive letter. Extract the package into a writable folder. The installer uses prebuilt Python dependency wheels and never starts a source build. To choose another writable folder or installation:

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File scripts/msty/Enable-Msty-Tool-Guard.ps1 -AppPath 'E:\Apps\MstyStudio\MstyStudio.exe' -DataDirectory 'E:\Msty-Tool-Guard'
```

The supported native `ToolsService.useTool` call is intercepted immediately before the app invokes its MCP SDK client. The hook registers the exact native tool's advertised input/output schema, validates arguments, blocks a fourth identical call after three actual failures, and records the raw result before Msty projects its content. The block expires 300 seconds after the last actual failure; restarting within that cooldown retains it, while a later retry can discover a newly created file or recovered service. The raw trace and lessons remain indefinitely. It does not change tool arguments or advertise an extra model tool. Success and empty-search responses are returned intact. An error may receive one additional text block containing the host guard's concise lesson; the original response remains in the durable trace. Native exceptions retain their original error.

The installer also adds a usage hint to the native PowerShell `execute_command` description: every call starts fresh, so it must include its own file reads and variable setup; errors are not report data and unchanged failed commands should not be repeated. It does not change tool names, argument/output schemas or tool count. The added description changes a small part of the rendered setup; the SSD cache reuses matching earlier tokens and evaluates the changed suffix normally.

The native call site exposes its MCP session ID, server/tool ID, function name, arguments and catalogue. It does not expose the model's tool-call ID or full conversation. The guard assigns a UUID to each host invocation, qualifies tool names by server ID, and uses a stable `msty-native-tools-v1` namespace spanning this installation's chats and app restarts. The trace is a **tool trace**, not a complete UI transcript. An HTTP model-provider URL or the chat-identity header hook alone does not install this interception in Msty or another client.

If the guard or exact tool schema is unavailable, a new call is rejected before execution. If result recording fails after a tool has already executed, its original response is returned and the app log reports the trace failure, avoiding an artificial retry of an action that already happened. No command is automatically rewritten.

Only one reviewed native invocation seam is supported. Unsupported or ambiguous builds fail without replacing `app.asar`. The patch streams the archive in 1 MiB chunks, bounds metadata/script reads, verifies every unrelated packed file and keeps a hash-verified `resources\app.asar.before-rdna2-tool-guard-<timestamp>` backup. No proprietary bundle, persona or tool configuration is distributed. The optional chat-identity patch is separate and can coexist with this main-process hook.

To undo, close Msty and restore the tool-guard backup as `resources\app.asar`. Keep the external data folder while the patch is enabled: the main process loads its bridge from that absolute path. Changing that folder requires restoring the backup and reinstalling. An app update may replace the hook; rerun the installer for a supported build. Builds enforcing extra archive integrity may refuse patched archives; restore the backup if needed.

Validation: `node scripts/msty/test-tool-guard.cjs` exercises a synthetic native seam, synthetic ASARs and a host guard process. This is not a live Msty end-to-end test.
