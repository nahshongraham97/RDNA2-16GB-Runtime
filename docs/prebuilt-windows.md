# Prebuilt Windows HIP preview

## Per-model SSD allowance — v0.1.8

The current release has an **80 GB per-model allowance** and an **80 GB per-file ceiling** (each 80,000,000,000 bytes). There is **no aggregate quota shared between models**. Saved setup, history and checkpoint generations for one model count toward that model's allowance; another model does not consume its quota. Model identity and actual token-prefix checks still isolate restore compatibility.

These limits are ceilings, not physical reservations. Admission also preserves **20 GB of free SSD space**. Six 80 GB allowances total 480 GB, so a host with about 297 GB currently free cannot promise that all six can simultaneously fill their allowances. A save can be refused when physical space is insufficient even if that model has unused quota. Existing cache data is not cleaned up or moved as part of this configuration change.

Streaming uses transfers of at most **8 MiB** and budgets up to **192 MiB** for bounded snapshot I/O workspace. An 80 GB file does not require an 80 GB RAM buffer, add model context or guarantee an 80 GB snapshot. The current launcher source allows up to **10 GB decimal** across runtime-owned processes, preserves a **2,048 MiB** free-RAM floor and stops new model loads at **2,304 MiB** available. Snapshot admission separately requires 704 MiB free before an operation and 512 MiB after a write. These are shared limits, not memory reservations. Eight CPU threads and the model presets remain unchanged. No 80 GB snapshot stress test is claimed.

The older 32 GiB (34.36 GB) directory budget and 12 GB file ceiling below are historical. The installed per-model implementation passed all six rolling-cache sequences and all 30 recorded responses. The separate complex-workflow results and limitations are documented under task adherence; cache success does not establish general agent accuracy.



## v0.1.8 package

[Download the v0.1.8 Windows HIP ZIP and checksum](https://github.com/nahshongraham97/RDNA2-16GB-Runtime/releases/tag/v0.1.8-windows-hip-preview). Extract it completely, then double-click **Start-RDNA2.cmd**.

The v0.1.8 source/package updates the HIP attention and server implementation for symmetric Q4 and stable per-conversation working snapshots. The four 9B presets use q4_0/q4_0, Qwen2.5 uses KVarN4/4, and GLM's numeric preset is unchanged. For Huihui/PINQWEN, the launcher automatically derives a reasoning-preserving sidecar from the user's own GGUF template; no model template is bundled. **Start-RDNA2.cmd** remains the native entry point. [New measurements and exact provenance](q4-and-rolling-cache.md).

The native ZIP also includes independently authored optional Msty integration utilities under `scripts/msty`, with their own installer/readme; it contains no Msty application archive or private configuration. Those utilities are separate from the native launcher and do not reproduce the private persona/skills installation used in the benchmarks. Runtime/model/template identity changes can require a one-time fresh prefix build; the package never bypasses compatibility checks to reinterpret an old cache.

The v0.1.7 description below is retained as historical package provenance. Its statements that HIP was unchanged and no new inference tests were run belong to that earlier artifact, not to the new Q4/rolling measurements. A release tag/checksum must identify the final validated v0.1.8 archive before downloading it.


**For compatible 16 GB RDNA 2 GPUs; benchmarked on the RX 6800 XT.** The current Windows HIP package targets `gfx1030`, shared by the RX 6800, RX 6800 XT, RX 6900 XT and RX 6950 XT. Those cards are the intended audience, rather than hardware that becomes compatible only after a benchmark is published.

Historical package provenance: [v0.1.7 Windows HIP preview](https://github.com/nahshongraham97/RDNA2-16GB-Runtime/releases/tag/v0.1.7-windows-hip-preview) contained the Windows x64 **gfx1030** server/CLI, matching native libraries, TheRock HIP/BLAS dependencies, six presets, a PowerShell launcher and an independently authored chat interface. That release retained its prior HIP/common modules and did not add model benchmarks or a full 12 GB snapshot stress test. Those statements describe v0.1.7 only; use the v0.1.8 download above for the current HIP/server and 80 GB per-model update.

No compilation, Python installation or separate ROCm SDK is needed. Install the [Microsoft Visual C++ x64 runtime](https://aka.ms/vs/17/release/vc_redist.x64.exe) if it is absent. Microsoft system DLLs are not copied into the ZIP. An AMD driver capable of running the included HIP runtime is required. Published speeds and resource measurements belong to the RX 6800 XT benchmark host; performance on other compatible cards can differ. Other GPU architectures, including gfx1031/gfx1032, RDNA 3 and RDNA 4, need their matching runtime/kernel/library package and supported cache paths.

## Start

1. Verify the ZIP's SHA-256 with `Get-FileHash -Algorithm SHA256`, comparing against the release checksum file.
2. Extract the whole ZIP to a folder on any Windows drive; an SSD is recommended for cache I/O. Models and projectors may also be on any Windows drive. Keep `.kpack` beside `bin`; do not copy only the EXE. Writable user data and cache are created beside the installation automatically, with a per-user LocalAppData fallback if needed.
3. Double-click `Start-RDNA2.cmd`, choose a preset and locate its exact GGUF file. Vision presets also need their named matching Q8 projector. GLM needs a compatible external OpenAI-tools Jinja adapter. Weights, projectors and that external adapter are not distributed.
4. Wait for readiness. The launcher opens a local browser chat interface with streaming, Stop, system instructions and image input for the vision presets. Keep the launcher open and use its stop/menu control to change models. It remembers your selected files locally.
5. To use another client, follow [app integration](app-integration.md); copy the printed API base URL and exact model ID.

The six presets preserve the original GGUF weight quantization and their individual K/V cache choices, with 750,000 requested context, full GPU layer offload, eight CPU/batch threads, one slot and 32,768 maximum output. An allocated context of this size does not establish coherent inference on a fully populated 750k-token prompt. The observed prompts occupied about 28kâ€“36k tokens.

## Resource supervision

The launcher uses an owned Windows job with eight logical processors, BelowNormal priority and eight native CPU/batch/OpenMP threads. The current launcher source caps runtime-owned system RAM at **10,000,000,000 bytes (10 GB decimal)**. It samples process resident RAM plus GPU allocations in system RAM, preserves a **2,048 MiB** global free-RAM floor and stops new model loads at **2,304 MiB** available. These are shared, supervised limits rather than RAM reserved in advance; sampled monitoring cannot prevent every instantaneous spike or unrelated application from consuming memory. Native manual starts and other applications managing the process bypass this launcher guard.

## Included features and boundaries

- The browser interface is new MIT-licensed client code. It does not contain Msty application assets or implement Msty personas, Skills Studio or MCP execution.
- External tool-capable clients can send Chat Completions tool schemas to the native API and execute returned calls themselves. The client owns tool authorization, execution and continuation.
- **Snapshot capacity:** 80 GB per serialized KV-state file and 80 GB aggregate independently for each model, with no shared quota. Bounded 8 MiB transfers and metadata/staging costs remain, and publication preserves 20 GB physically free on the SSD. These are ceilings, not reservations. RAM, context and GPU workspace safeguards remain enforced; no 80 GB snapshot stress test is claimed. [Details](ssd-streaming.md).
- **Automatic SSD save/restore is enabled for all six presets.** Before starting the selected model, the launcher generates a local identity policy from its GGUF/projector, native modules, preset and scoped environment. Cache storage is selected automatically inside writable user data beside the installation, with a per-user LocalAppData fallback when needed. There is no fixed-drive requirement or manual cache setup. Nothing is imported from Msty. Setup/history boundaries and matching token prefixes are derived inside the native server for ordinary OpenAI Chat Completions requests, so compatible apps need no custom cache fields. The first eligible request creates a snapshot; later requests/processes automatically restore matching prefixes when resource admission permits.
- Current timing charts record all six bounded v0.1.8 cache sequences and 30 responses. The earlier private integration's twelve accepted ordinary-API cases remain historical evidence. Neither set establishes fully populated context quality, every offered tool, or every external client.
- The UI opens after readiness; on first use the selected model must load. This ZIP is not a Msty installer or application patch.

## Provenance

The v0.1.8 release combines qualified prebuilt dependencies, the bounded-streaming core, the current server implementation and the updated Q4-capable HIP backend. Common-module identity is retained. The earlier qualified production base was source commit `4ab9ad24796c005d1084deacce53517699c8edaa`, based on BeeLlama v0.5.1 commit `6e10ebe3a87e712911b7c9e0f9f36d7abd2a3552`. Historical receipts retain their original scope; the current package manifest identifies the exact DLLs and source commit. A changed runtime/model/template identity can require a one-time prefix rebuild. The current six-sequence/30-response cache validation is reported separately from earlier observations and failed complex-task qualification; no 80 GB stress test is claimed. See [build provenance](build-windows-hip.md) and [long-prompt behavior](ssd-streaming.md).

`package-manifest.json` records paths, sizes and SHA-256 hashes; `runtime-copy-manifest.json` identifies copied native components. Component licenses and notices accompany the binary package. See [build provenance](build-windows-hip.md) for the mixed build history and clean-build limitations. The package is unsigned; checksums verify download integrity, not an independent publisher signature.

Msty's proprietary app files, private databases/configuration, private persona/skill/tool contents, credentials, model weights, projectors and SSD cache payloads are excluded.

The v0.1.7 server selection fix was confirmed through the actual GLM Msty UI lifecycle: a follow-up after title generation restored 36,619 of 36,630 input tokens and prefilled 11 new tokens. See [exact observations](ui-lifecycle-validation.md) for timer definitions and qualification limits. The model presets remain unchanged.
