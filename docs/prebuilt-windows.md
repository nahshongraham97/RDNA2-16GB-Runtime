# Prebuilt Windows HIP preview

Download the ZIP and `SHA256SUMS.txt` from [Releases](https://github.com/nahshongraham97/RDNA2-16GB-Runtime/releases). This standalone package contains the previously qualified Windows x64 **gfx1030** HIP server/CLI, matching native libraries, required TheRock HIP/BLAS dependencies and library data, six preset definitions, a PowerShell launcher and an independently authored browser chat interface.

No compilation, Python installation or separate ROCm SDK is needed. Install the [Microsoft Visual C++ x64 runtime](https://aka.ms/vs/17/release/vc_redist.x64.exe) if it is absent. Microsoft system DLLs are not copied into the ZIP. An AMD driver capable of running the included HIP runtime is required. The measured host was an RX 6800 XT; other gfx1030 cards are candidates for testing, not qualified performance claims. This is not a gfx1031/gfx1032, RDNA 3 or RDNA 4 universal build.

## Start

1. Verify the ZIP's SHA-256 with `Get-FileHash -Algorithm SHA256`, comparing against the release checksum file.
2. Extract the whole ZIP to an SSD folder on `D:`. This native cache version requires the installation, selected model/projector and cache identity paths on D:. Keep `.kpack` beside `bin`; do not copy only the EXE.
3. Double-click `Start-RDNA2.cmd`, choose a preset and locate its exact GGUF file. Vision presets also need their named matching Q8 projector. GLM needs a compatible external OpenAI-tools Jinja adapter. Weights, projectors and that external adapter are not distributed.
4. Wait for readiness. The launcher opens a local browser chat interface with streaming, Stop, system instructions and image input for the vision presets. Keep the launcher open and use its stop/menu control to change models. It remembers your selected files locally.
5. To use another client, follow [app integration](app-integration.md); copy the printed API base URL and exact model ID.

The six presets preserve the original GGUF weight quantization and their individual K/V cache choices, with 750,000 requested context, full GPU layer offload, eight CPU/batch threads, one slot and 32,768 maximum output. An allocated context of this size does not establish coherent inference on a fully populated 750k-token prompt. The observed prompts occupied about 28k–36k tokens.

## Resource supervision

The launcher uses an owned Windows job with eight logical processors, BelowNormal priority and eight native CPU/batch/OpenMP threads. It samples physical system RAM and GPU allocations in system RAM, stops its own job above the 6 GiB allowance (6.44 decimal GB), and uses an early reserve to aim to keep 2 GiB globally free (2.15 decimal GB). These are supervised thresholds, not a guarantee against instantaneous spikes or memory consumed by unrelated apps. Unrelated processes are not killed. Native manual starts and other applications managing the process bypass this guard.

## Included features and boundaries

- The browser interface is new MIT-licensed client code. It does not contain Msty application assets or implement Msty personas, Skills Studio or MCP execution.
- External tool-capable clients can send Chat Completions tool schemas to the native API and execute returned calls themselves. The client owns tool authorization, execution and continuation.
- **Automatic SSD save/restore is enabled for all six presets.** Before starting the selected model, the launcher generates a local identity policy from its GGUF/projector, native modules, preset and scoped environment. The owned cache defaults to `D:\Codex\cache\rdna2\<installation-id>`. Nothing is imported from Msty. Setup/history boundaries and matching token prefixes are derived inside the native server for ordinary OpenAI Chat Completions requests, so compatible apps need no custom cache fields. The first eligible request creates a snapshot; later requests/processes automatically restore matching prefixes when resource admission permits.
- Published cache timing charts were measured through ordinary API requests from the earlier private integration using the same native binaries. Its twelve accepted cache probes cover save/restore for all six presets. Those results are reused; the new portable policy/launcher wiring was not rerun because the user requested no additional checks. They do not establish tool-workload passes in every external client.
- The UI opens after readiness; on first use the selected model must load. This ZIP is not a Msty installer or application patch.

## Provenance

The release reuses qualified prebuilt artifacts rather than claiming a new unified build of the packaging commit. The four key native modules match the hashes recorded with the published observations. Production native changes correspond to source commit `4ab9ad24796c005d1084deacce53517699c8edaa`, based on BeeLlama v0.5.1 commit `6e10ebe3a87e712911b7c9e0f9f36d7abd2a3552`. Later packaging commits add the launcher, documentation and release manifests.

`package-manifest.json` records paths, sizes and SHA-256 hashes; `runtime-copy-manifest.json` identifies copied native components. Component licenses and notices accompany the binary package. See [build provenance](build-windows-hip.md) for the mixed build history and clean-build limitations. The package is unsigned; checksums verify download integrity, not an independent publisher signature.

Msty's proprietary app files, private databases/configuration, private persona/skill/tool contents, credentials, model weights, projectors and SSD cache payloads are excluded.
