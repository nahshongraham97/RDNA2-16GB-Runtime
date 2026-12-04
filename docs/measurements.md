# Measurement methods and scope

## Host and software provenance

- GPU: AMD Radeon RX 6800 XT, gfx1030 / RDNA2, conventional 16 GB VRAM label.
- CPU: AMD Ryzen 7 7800X3D, eight physical cores / 16 logical processors; eight logical processors allowed for the measured application/runtime/tool processes.
- System RAM: conventional 16 GB label. Windows NT 10.0.26300.0, build 26300. GPU driver version was not recorded in this public artifact.
- Caller: Msty Studio 3.0.1 (product version 3.0.1.0; file version 3.0.1), private native client integration. Client code/bundles and private inputs are not distributed.
- Native base commit: `6e10ebe3a87e712911b7c9e0f9f36d7abd2a3552`, plus local patches represented by the publication's source receipt.
- Measured current HIP DLL SHA-256: `f0f99740f37fb732be6ff19ab7f030536adb30c6000240046eac51dd8fc5f717`.
- Measured current server implementation DLL SHA-256: `3d56e1e665c23ebab75d836dd6204ef06df3113d96a8ae9c6f533283ccb34ae2`.

These binary identities describe the measured setup. No claim is made that a release-CI-only commit, a clean upstream checkout, another driver or another host produces the same timing. Earlier tools-only data is a separate historical baseline; one initial-build request in its raw count table is explicitly historical, not a same-build speed comparison.

## Inputs and commands

Exact model filenames and weight/K/V quantization are listed in the [observations JSON](../benchmarks/rx6800xt/observations.json). The common native settings and per-model overrides are documented in [presets](presets.md); [build instructions](build-windows-hip.md) describe the native source configuration. Paths in those examples are portable placeholders, not the original machine's directories.

The accepted cache requests used an actual system message plus a fresh user message, 123 function definitions, `parallel_tool_calls:false`, `tool_choice:auto`, `cache_prompt:true`, maximum output 32,768 and the recorded sampler values. Image-capable cases attached an image; text models did not. Each model was unloaded before the fresh restore. The complete static setup was restored before the changed user request.

The private system message consisted of an enabled persona, enabled-skill discovery metadata/loading instructions and the normal configured tools. Persona text/identities/hashes, skill identities/bodies/hashes, raw requests, schema definitions, API credentials and original paths are intentionally absent from this export. Accordingly these are **honest observations, not a bit-for-bit reproducible public prompt benchmark**. The supplied independent [cache](../prompts/cache-probe-template.txt) and [workflow](../prompts/workflow-template.txt) templates preserve test intent with synthetic placeholders. They are not the private measured prefix and must not be used to claim matching throughput.

## Modes and validation

| Mode | Evidence |
|---|---|
| Fresh enabled-cache miss | Six requests with zero cached tokens. SSD capture remains enabled and incurs its own work. |
| Fresh SSD restore | Six accepted requests from fresh model state. Actual cache source was SSD and cached tokens equalled the complete current setup boundary. |
| Fresh SSD disabled | **Not measured for the current complete setup.** No disabled-control numbers are inferred from initial misses. |

Each accepted request checked the current fresh response nonce; vision cases also checked the current image code. Actual formatted templates contained the complete system prefix. Public per-request counts obey total prompt = cached + newly processed prompt, and generated = reasoning + visible output. Prefix/tool/private identities were checked locally but are not published.

Two supplemental restores omitted or confused the requested nonce despite structural SSD restore and current-image recognition. They remain separate records with `response_adherence_verified:false`; they are not erased, counted as accepted responses, or used to assert stale cached state. A provisional run before the internal tool schema matched native SDK serialization is excluded from current observations.

## Resource and timing interpretation

All displayed memory uses decimal GB. Dedicated VRAM is the sum of valid Windows GPU model-process dedicated-memory counters, sampled about once per second. It does not include unrelated desktop applications' allocations. CPU and system RAM are matched to the same accepted request window, excluding earlier loading/selection. CPU averages are time weighted and normalized across the host's 16 logical processors; sample coverage is included. System RAM conservatively sums owned resident memory and GPU allocations in system RAM, which can overlap physical accounting. Private committed memory is not presented as resident RAM.

Request wall time includes the actual cache/probe request. Prompt-processing and token-generation rates come from native timed counters and count only newly evaluated prompt/output work, not cached tokens as if they were recomputed. Initial captures, fresh restores and multi-turn tool workflows are separate stages. Sampling can miss short peaks; no power, total-GPU-utilization or fully-populated-context claim is made.

## Earlier tools-only accuracy baseline

The earlier baseline used 122 native schemas without the active persona/skills system prefix. Each of six accepted cases completed four real dependent calls—two filesystem reads, arithmetic execution and page retrieval—followed by a checked final answer: 24 actual calls and 30 assistant requests. Four models also returned checked image information. No extra calls or repetition cancellation were observed in these accepted cases. This is one accepted challenge per model, not a general accuracy percentage. **The full workload was not rerun under the corrected complete setup.**

[Sanitized task checks](../benchmarks/rx6800xt/task-accuracy.json) · [Tools-only workflow CSV](../benchmarks/rx6800xt/tools-baseline.csv) · [41 earlier request token rows](../benchmarks/rx6800xt/prompt-token-details.csv)

## Public evidence IDs

Every observation has a stable, model/phase-based friendly evidence ID. The maintainer retains the private artifact mapping outside the distributed tree. Public IDs preserve correspondence between tables without exposing host paths, private prompts or credentials.
