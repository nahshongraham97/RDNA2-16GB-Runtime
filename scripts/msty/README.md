# Msty durable chat identity integration

## Combined optional setup

Close Msty and double-click **Setup-Msty.cmd** at the release root, or choose **M** in Start-RDNA2. This discovers/selects one app and installs durable chat identity, the native MCP guard, and managed local-model auto-load using that path. A persistent writable data directory is selected automatically, without a required drive letter; `scripts/msty/Setup-Msty.ps1` also accepts `-AppPath`, `-DataDirectory` and `-PythonPath`. It never starts or terminates Msty. Each component retains its verified app backup. If a component fails, setup reports which steps completed rather than claiming complete installation.

Python 3.10+ is required only for the optional guard; base native inference does not require Python. This utility installs native request/tool hooks for supported Msty builds, not a Msty plugin or the private benchmark persona/skills/runtime configuration. See [guard details](TOOL-GUARD.md). The separate component installers below remain available.


Close Msty Studio, then double-click **Enable-Msty-Chat-Cache.cmd**. The launcher discovers registered/common installations or opens a file picker. It requires no drive letter, user name, model path, or Python installation. It uses installed Node.js when available, otherwise Msty's Electron Node mode. Builds that disable that mode require Node.js.

The combined **Setup-Msty.cmd** also configures the selected runtime archive directory and installs the durable identity patch. For the local llama.cpp provider, the patch preserves the existing composite `X-Conversation-Id` header and sends separate `X-Llama-Profile-Id`, `X-Llama-Conversation-Id`, and `X-Llama-Branch-Id` headers from Msty's saved chat and split IDs. It adds no prompt tokens and preserves unrelated headers. The runtime uses these IDs for the append-only chat archive, branch-safe retrieval, and automatic 85% context compaction. It restores the longest compatible cached prefix and evaluates changed text normally; rewritten text is never claimed to require zero processing.

The managed-local model auto-load hook starts the configured local LLaMA.cpp service when a registered local model is selected, asks the native scheduler to load it, and waits for readiness. It validates that the model belongs to the configured loopback LLaMA.cpp provider; it does not use a frozen allowlist of previously qualified model names. SSD compatibility and model settings remain controlled by the runtime policy and model presets. A model with no existing snapshot still needs its initial prompt processed before a reusable snapshot can exist.

**Scope:** setup installs the chat identity hook, optional native tool guard, and managed model-selection auto-load integration; it does not install Msty's proprietary app, the private persona/skills integration, models, projectors, or private tool configuration. The selected runtime writes the archive under the configured persistent `memory-archive` directory (default profile quota 20 GB; 20 GB physical free-space reserve). Per-chat compaction requires the matching archive-enabled runtime build. Normal prefix matching and cache compatibility checks still apply. Existing chats with the same first message have distinct IDs.

The patcher refuses to run while that Msty installation is open. It never terminates a process. A supported request-builder anchor must be unique; unsupported app versions fail without replacement. The archive is streamed in 1 MiB buffers, metadata is capped at 64 MiB, and any inspected renderer script is capped at 16 MiB. All unrelated packed files are hash-verified before installation. A verified `app.asar.before-rdna2-chat-id-<timestamp>` backup remains next to the original archive. Re-running an already patched build leaves it unchanged.

To undo, close Msty and restore that backup as `resources\app.asar`. An app update can replace this hook; rerun the launcher afterward. This utility does not disable app updates or modify the executable/signature. App builds that enforce archive integrity beyond ASAR block hashes may reject modifications; keep the verified backup.

No Msty archive, proprietary JavaScript bundle, persona, prompt, tool configuration, or cache payload is distributed here. The test fixture is synthetic.

Run unit checks with `node scripts/msty/test-chat-id.cjs` from the repository root. Unit tests verify archive handling and header behavior; they do not constitute a live Msty integration benchmark.
