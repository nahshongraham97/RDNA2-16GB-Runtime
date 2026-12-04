# Prebuilt Windows HIP preview

**For compatible 16 GB RDNA 2 GPUs; benchmarked on the RX 6800 XT.** The current Windows HIP package targets `gfx1030`, shared by the RX 6800, RX 6800 XT, RX 6900 XT and RX 6950 XT. Those cards are the intended audience, rather than hardware that becomes compatible only after a benchmark is published.

Download the ZIP and `SHA256SUMS.txt` from [the v0.1.7 Windows HIP preview](https://github.com/nahshongraham97/RDNA2-16GB-Runtime/releases/tag/v0.1.7-windows-hip-preview). The package contains the Windows x64 **gfx1030** server/CLI, matching native libraries, TheRock HIP/BLAS dependencies, six presets, a PowerShell launcher and an independently authored chat interface. This version rebuilds the core and server implementation for bounded streaming SSD state I/O and workspace admission. HIP/common modules remain unchanged. No new model benchmark or full 12 GB snapshot stress test is claimed.

No compilation, Python installation or separate ROCm SDK is needed. Install the [Microsoft Visual C++ x64 runtime](https://aka.ms/vs/17/release/vc_redist.x64.exe) if it is absent. Microsoft system DLLs are not copied into the ZIP. An AMD driver capable of running the included HIP runtime is required. Published speeds and resource measurements belong to the RX 6800 XT benchmark host; performance on other compatible cards can differ. Other GPU architectures, including gfx1031/gfx1032, RDNA 3 and RDNA 4, need their matching runtime/kernel/library package and supported cache paths.

## Start

1. Verify the ZIP's SHA-256 with `Get-FileHash -Algorithm SHA256`, comparing against the release checksum file.
2. Extract the whole ZIP to a folder on any Windows drive; an SSD is recommended for cache I/O. Models and projectors may also be on any Windows drive. Keep `.kpack` beside `bin`; do not copy only the EXE. Writable user data and cache are created beside the installation automatically, with a per-user LocalAppData fallback if needed.
3. Double-click `Start-RDNA2.cmd`, choose a preset and locate its exact GGUF file. Vision presets also need their named matching Q8 projector. GLM needs a compatible external OpenAI-tools Jinja adapter. Weights, projectors and that external adapter are not distributed.
4. Wait for readiness. The launcher opens a local browser chat interface with streaming, Stop, system instructions and image input for the vision presets. Keep the launcher open and use its stop/menu control to change models. It remembers your selected files locally.
5. To use another client, follow [app integration](app-integration.md); copy the printed API base URL and exact model ID.

The six presets preserve the original GGUF weight quantization and their individual K/V cache choices, with 750,000 requested context, full GPU layer offload, eight CPU/batch threads, one slot and 32,768 maximum output. An allocated context of this size does not establish coherent inference on a fully populated 750k-token prompt. The observed prompts occupied about 28kâ€“36k tokens.

## Resource supervision

The launcher uses an owned Windows job with eight logical processors, BelowNormal priority and eight native CPU/batch/OpenMP threads. The owned system-RAM allowance is the existing **6 GiB** (6144 MiB; 6.44 GB). It samples process resident RAM plus GPU allocations in system RAM and uses an early threshold to preserve at least **2 GiB** (2.15 GB) globally free. These are supervised limits, not a guarantee against every instantaneous spike or unrelated application. Native manual starts and other applications managing the process bypass this launcher guard.

## Included features and boundaries

- The browser interface is new MIT-licensed client code. It does not contain Msty application assets or implement Msty personas, Skills Studio or MCP execution.
- External tool-capable clients can send Chat Completions tool schemas to the native API and execute returned calls themselves. The client owns tool authorization, execution and continuation.
- **Snapshot capacity:** 12 GB per serialized KV-state file, with 8 MiB transfer chunks and separate bounded metadata/staging costs, within the 34.36 GB steady owned-cache budget. RAM, context and GPU workspace safeguards remain enforced. Full 12 GB snapshots have not been stress-tested. [Details](ssd-streaming.md).
- **Automatic SSD save/restore is enabled for all six presets.** Before starting the selected model, the launcher generates a local identity policy from its GGUF/projector, native modules, preset and scoped environment. Cache storage is selected automatically inside writable user data beside the installation, with a per-user LocalAppData fallback when needed. There is no fixed-drive requirement or manual cache setup. Nothing is imported from Msty. Setup/history boundaries and matching token prefixes are derived inside the native server for ordinary OpenAI Chat Completions requests, so compatible apps need no custom cache fields. The first eligible request creates a snapshot; later requests/processes automatically restore matching prefixes when resource admission permits.
- Published timing charts are the earlier private integration's twelve accepted ordinary-API cache probes. They remain historical evidence, rather than new v0.1.4 inference results or full-size snapshot qualification. These observations do not establish tool-workload passes in every external client.
- The UI opens after readiness; on first use the selected model must load. This ZIP is not a Msty installer or application patch.

## Provenance

The release combines qualified prebuilt dependencies with rebuilt core/server DLLs for bounded streaming SSD state I/O. HIP and common DLL identities remain unchanged. The qualified production base was source commit `4ab9ad24796c005d1084deacce53517699c8edaa`, based on BeeLlama v0.5.1 commit `6e10ebe3a87e712911b7c9e0f9f36d7abd2a3552`. Historical v0.1.2/v0.1.3 receipts retain their original scope; the current package manifest identifies the new DLLs. **Their changed identities require a one-time fresh prefix-cache build.** No new model benchmarks or full 12 GB snapshot stress test were run. See [build provenance](build-windows-hip.md) and [long-prompt behavior](ssd-streaming.md).

`package-manifest.json` records paths, sizes and SHA-256 hashes; `runtime-copy-manifest.json` identifies copied native components. Component licenses and notices accompany the binary package. See [build provenance](build-windows-hip.md) for the mixed build history and clean-build limitations. The package is unsigned; checksums verify download integrity, not an independent publisher signature.

Msty's proprietary app files, private databases/configuration, private persona/skill/tool contents, credentials, model weights, projectors and SSD cache payloads are excluded.

The v0.1.7 server selection fix was confirmed through the actual GLM Msty UI lifecycle: a follow-up after title generation restored 36,619 of 36,630 input tokens and prefilled 11 new tokens. See [exact observations](ui-lifecycle-validation.md) for timer definitions and qualification limits. The model presets remain unchanged.
