# RDNA2 Runtime — Master Implementation Progress

**Updated:** 2026-12-09  
**Definitive instruction set:** `C:\Users\nahsh\Downloads\master_agent_instructions.md` (1,335 lines; read completely)  
**Roadmap:** [RDNA2-Integration-Plan.md](RDNA2-Integration-Plan.md)  
**Candidate worktree:** `D:\Codex\work\phase1-fork-integration`  
**Branch:** `phase1-latest-upstream-candidate`  
**Candidate HEAD:** `23ca313c7b6f57299f610f13f9ac9863830a442a`

## Purpose and operating rules

This is the single progress ledger for the master instruction set. It distinguishes design requirements, source integration, component tests, system tests, and release readiness. A compile or operator test is not an end-to-end pass. A proposal or reported result is not candidate verification. Missing metrics remain **not recorded**.

- Work only in the isolated candidate under `D:\Codex\work`; keep the original fork, installed app, desktop launcher, presets, and published release untouched during implementation.
- Follow the master document's dependency order: ROCm/upstream and patch qualification; SSD I/O; measured Windows memory guard; archive and layered compaction; speed profiling and changes; speculative decoding; memory intelligence and the native agent catalog; MoE last and approval-gated; then system tests and report.
- Keep existing context, output length, KV precision, and saved model settings unchanged unless the master plan explicitly authorizes a measured experiment. Never silently substitute settings.
- Cache behavior is a release-critical invariant. Preserve the full source/archive; surface every miss, invalidation, refusal, and reason. The source instruction set does **not** justify claiming literally zero misses in every circumstance: it requires the strongest prevention possible and treats unexplained/avoidable misses as failures. Its documented guarantee is exact archival retrieval on demand, not infinite context.
- Do not publish, tag, push, update the desktop launcher, or call a build release-ready until all required gates pass and the final authorization gate is reached.

## Overall status

**Current phase: Phase 1, ROCm/latest llama.cpp integration and patch qualification.** The isolated candidate builds all configured targets and six focused operator suites pass on ROCm0. A read-only `git ls-remote` on 2026-12-09 found upstream `llama.cpp` HEAD `9fb86cce2c8904b3f414ea22ceb41afeeaa873ca`, newer than the candidate's merged base `c09e86b49dcf6011ecbc23eca1395a17cf3db13f`; the exact upstream commit is fetched to `FETCH_HEAD` for review and has not yet been merged. The matched five-repeat benchmark is recorded, but runtime provenance needs reconciliation before it can be treated as a clean ROCm 7.2-versus-10.2 or patch-only comparison. Phases 2–10 are not release-qualified.

| Phase | State | Exit evidence still required |
| --- | --- | --- |
| 0 — scope, baseline, immutable settings | **Active / partially satisfied** | Candidate isolation and ROCm baseline exist. Complete the source-instruction inventory, build/source/toolchain provenance, and baseline evidence; preserve settings. |
| 1 — newest llama.cpp, ROCm and gfx1030 patches | **In progress** | Merge/reconcile the newer upstream HEAD in the isolated candidate, rebuild and rerun required checks; complete source/diff review and trustworthy A/B attribution. |
| 2 — SSD throughput and streaming | **Inventory only; not started / not qualified** | Per-volume calibration; raw and runtime save/restore at three sizes; stage-level timings, integrity, queue-depth/workspace evidence, and required drive coverage. |
| 3 — Windows memory baseline and guard | **Not started / not qualified** | Idle and working-state attribution; reversible one-change-at-a-time experiments; guard based on Available memory, commit, measured floor, hysteresis, and I/O workspace; pressure/recovery test. |
| 4 — archive, retrieval, compaction and layered projection | **Not qualified on this candidate** | Audit existing code, then implement/verify identity, stable prefix, durable append-only archive, retrieval, working state, mid-turn/document compaction, frozen layers/checkpoints, and all listed lifecycle cases. |
| 5 — dense Q8/RDNA2 speed program | **Baseline sample only** | Profile first; controlled decode/prefill/cache/SSD measurements; test each applicable kernel/dispatch candidate A/B at identical settings; retain only measured wins without correctness/cache regressions. |
| 6 — speculative decoding | **Not started** | Phase 5 baseline first; test `ngram-mod`/SSSD, then eligible MTP/draft modes; SPEED-Bench/end-to-end and interaction gates at 262,144 and 500,000 contexts. |
| 7 — client-agnostic memory, verification, indexing and native runtime catalog | **Not qualified** | Implement the ordered 7A–7E requirements after core cache/compaction/speed gates; qualify each capability and preserve frozen prefix. |
| 8 — MoE placement | **Gated; not started** | Only after Phases 1–7 are verified and the owner explicitly approves; then M0–M3 in order. |
| 9 — system-level qualification | **Not started** | All 13 required tests plus physical interaction, neuro-symbolic, proactive-awareness, and circuit-breaker tests on the final binary, with hashes/commit and PNG/SVG reports. |
| 10 — final report and authorization | **Not reached** | Complete evidence-led report; stop for owner authorization. No publishing before this gate. |

## Phase 0–1: ROCm, upstream base and patches

| Item | Status | Evidence / limitation |
| --- | --- | --- |
| Isolated candidate on D:; original source preserved | **Pass** | Worktree `D:\Codex\work\phase1-fork-integration`, branch `phase1-latest-upstream-candidate`; original fork is separate. Candidate HEAD is `23ca313c7`. |
| Preserve ROCm 7.2 reference | **Recorded; comparison caveat** | RX 6800 XT (`gfx1030`), Qwen3.5-9B Q8_0, Q8_0/Q8_0 KV, NGL 99, `b=512`, `ub=64`, 8 threads, FA on. Report: `D:\Codex\work\phase1-rocm72-baseline-report.md`; raw data `phase1-baseline-rocm72-qwen35-q8.csv` and `phase1-rocm72-baseline-*.log`. |
| Merge latest pinned llama.cpp base into fork candidate | **Integrated** | Upstream `c09e86b49dcf6011ecbc23eca1395a17cf3db13f` merged at `13ad0b20e`; fork API restoration at `8b8fdde14`. |
| Audit and integrate 14 gfx1030 patches | **Selected patch integration compiled; qualification incomplete** | Commits `9c4524af4`, `6770e2712`, `4f8b96e45`, `d0502c9e7`, `d70462fbd`, `23ca313c7`; patch 14 supplies F16 KV dispatch; patches 6–13 were audited as no additional delta in this fork. Runtime correctness/performance remains open. |
| Preserve fork-only behavior while reconciling upstream | **In progress** | Candidate-only changes span common/parser/model/server/test files (listed in `git status`); cache/KVarN config, loader, checkpoint, prompt-part and server compatibility still require final diff review and broader tests. |
| ROCm 10.2 production server build | **Pass** | Build `D:\Codex\work\build-phase1-latest-rocm102-build`; log `D:\Codex\work\phase1-rocm102-core-target-build.log`. Build success proves compile/link only. |
| Focused backend-ops build | **Pass** | `test-backend-ops.exe` linked from the candidate build. |
| Default all-target build | **Pass after narrow test-build fix** | `test-qk-sinq-graph` directly references internal graph/model symbols that are intentionally not exported from the Windows shared `llama` DLL. Guarded this internal-only test target with the same `NOT WIN32 OR NOT BUILD_SHARED_LIBS` condition used for adjacent internal tests; production exports/behavior are unchanged. Rebuilt all configured targets successfully. Windows shared builds therefore skip this internal-only test; its static/non-Windows path remains available. |
| ROCm0 operator checks | **Six suites complete; expected unsupported shapes recorded** | Q8_0×F32 `MUL_MAT` 125 supported/0 unsupported; Q8_0×F32 `MUL_MAT_ID` 134/134; Q8_0/Q8_0 `FLASH_ATTN_EXT` 378 supported/2 unsupported; `RMS_NORM` 121/121; `SOFT_MAX` 241/241; `GATED_DELTA_NET` 94 supported/4 unsupported. All final runs exited 0 with no error-message failures; unsupported shapes are capability gaps. Candidate-only constructor-argument mismatch in test construction was fixed; temporary debug output removed. |
| Matched benchmark | **Measured; attribution limited** | Same current model file and settings; five repetitions. Old binary was built against the ROCm 7.2 baseline but loaded TheRock ROCm 10.2 shared libraries because the 7.2 runtime package is absent. CSV exposes average/stddev, not individual samples/medians. |
| Toolchain provenance | **Partially recorded; terminology reconciled** | Candidate SDK package `.info/version` is `10.2.0`; its `hipconfig --version` reports HIP `7.17.26434-2a0e6e6771`; compiler is AMD Clang `24.0.0git` (LLVM commit `bdc35841...`). Candidate CMake uses this package's `clang++.exe`, `GGML_HIP=ON`, `GGML_HIP_GRAPHS=ON`, `GGML_CUDA_KVARN=ON`, and includes `q8_0-q8_0` in `GGML_CUDA_FA_QUANTS`. This is a TheRock SDK package label, not an official “ROCm 10.2 HIP version” claim. The separate installed `C:\Program Files\AMD\ROCm\7.2` reports HIP `7.2.60201`; its compiler provenance and the exact DLLs loaded by each historical benchmark still need verification. |
| Newest upstream audit | **Fetched; not merged** | Read-only upstream HEAD: `9fb86cce2c8904b3f414ea22ceb41afeeaa873ca` (2026-12-09), descendant of the candidate's base. It is 10 commits / 87 files ahead of `c09e86b49dcf6011ecbc23eca1395a17cf3db13f`. Review affected fork files and merge into this isolated candidate, preserving all fork and patch changes, then rebuild and rerun gates. |

### Phase 1 benchmark evidence

Model: `D:\models\Qwen3.5-9B.Q8_0.gguf`, SHA-256 `AF590234581539020499DB105B8C219A56A3A3FF88D26C47BDE1B7F9B6CCCA5A`. Values are `avg_ts ± stddev_ts` (tokens/s) from the explicit `-pg` cases.

| Case | Preserved build `c68fdeb7b` | Candidate `23ca313c7` | Change |
| --- | ---: | ---: | ---: |
| pp16 | 542.29 ± 5.31 | 605.74 ± 4.10 | +11.70% |
| pp64 | 1,277.12 ± 7.49 | 1,242.71 ± 5.46 | −2.69% |
| pp512 | 1,344.12 ± 0.60 | 1,303.48 ± 1.24 | −3.02% |
| tg128 | 52.20 ± 0.01 | 54.33 ± 0.03 | +4.09% |

Settings: NGL 99, `b=512`, `ub=64`, 8 threads, Q8_0/Q8_0 KV, Flash Attention on, ROCm0, `GGML_CUDA_NO_PINNED=1`; CLI `-lm auto -lzm auto -r 5`. CSVs: `D:\Codex\work\phase1-rocm72-build-matched-current-model.csv` and `D:\Codex\work\phase1-rocm102-matched-current-model.csv`. This is a useful same-file build comparison, not an isolated patch or compiler/runtime effect. Do not claim a universal speedup: pp64 and pp512 regressed in this sample.

## Phase 2: SSD streaming, snapshots and archive I/O

Required before testing deep restore under load:

- Calibrate each volume independently; distinguish raw device ceiling, sustained throughput, burst-cache behavior, buffered/unbuffered performance, and runtime end-to-end results.
- Pipeline export, hash, write, read, verify and copy; test queue depth and I/O-size combinations without artificial software ceilings. Keep atomic replacement, checksums/hash-tree verification and corruption rejection.
- Record three snapshot sizes, per-stage latency/throughput, queue depth, workspace/RAM use, and save/restore TTFT. Test a second drive type if available. The proposed target of at least 80% of the measured raw ceiling is a hypothesis/gate to test, not an achieved result.
- Scale SSD I/O workspace with measured pipeline needs and include it in RAM admission; do not starve throughput with an unjustified fixed cap. Add observable status and explain every refusal.

**Status:** no candidate SSD-throughput qualification recorded. Existing snapshot/cache behavior from older builds is not evidence for this candidate.

## Phase 3: Windows RAM attribution and guard

1. **Measure first, change nothing:** post-reboot idle and real working state; Task Manager In use/Available/Cached/Committed, pools, hard faults, RAMMap, PoolMon, top 25 private working sets, boot-start services, BIOS/iGPU reservation. Produce category attribution.
2. **Only then test reversible OS tuning individually:** record before/after, reboot and remeasure each candidate, with rollback. Do not disable security. Do not treat SysMain as a default fix.
3. **Anti-regression constraints:** do not impose 2 GB Job Object caps on Node/Python/browser/editor processes; do not set High CPU priority by default; do not change pagefile policy or `load-mode=dio` / `GGML_CUDA_NO_PINNED=1` without measured comparison. Prefer measured Windows memory-priority experiments for background applications.
4. **Guard design:** `min(configured_ceiling, Available_now - measured_windows_floor)`, commit-aware, hysteresis, hard-fault awareness, and SSD I/O workspace budget. Log available/commit/floor/request/decision/reason, expose recent decisions, and test pressure plus recovery with a synthetic allocator. A refusal must be observable and classified; it must not silently disable SSD caching.

**Status:** a fresh-reboot baseline range is described in the instruction document, but no complete candidate-specific idle/working-state attribution report or guard qualification is recorded here.

**Instruction conflict to resolve before OS policy changes:** the master document's planted line 1187 requests a 14 GB runtime cap and a strict shared 2 GB quota for all other processes, while Phase 3 line 191 explicitly forbids a 2 GB Job Object cap on Node, Python, browsers and editors because it would break the tools; the same document requires measurement and reversible tuning before changing policy. No global quota or policy/launcher change has been made. Record this conflict and require a technically safe reconciliation before touching OS-wide limits.

## Phase 4: archive, retrieval, compaction and cache invariants

### Required behavior (master instructions Parts 0, 3, 5)

- Append every event, tool call/result/error and source document to a durable archive before the next model request. Compaction must not delete/rewrite archive content; write failures and quota failures fail closed.
- Maintain a bounded prompt projection: byte-stable pinned prefix; working state; recent raw turns; compacted history with source IDs; retrieved evidence. Exact retrieval on demand is the memory promise; finite context does not imply all facts remain resident.
- Identity: use conversation and branch IDs; never identify a conversation by first-message fallback. For ambiguous anonymous lineages, isolate them. Log absent IDs. Capture only raw Msty header names and ID value (never bodies) for the required compatibility check.
- Freeze canonical tool JSON/order, template and prefix hash per chat; keep dynamic tool results, memory, retrieved evidence, notices and working state in a volatile tail. Report prefix drift and first divergence token/component.
- Implement working-state fields (goal, decisions, constraints, open items, key values, current step) and runtime-injected `archive_search`/`archive_get(id)` schemas from the first prompt; the tools must be available client-agnostically.
- Trigger at 85% of context or when remaining capacity falls below the 32,768 output allowance, whichever occurs first. Count rendered prompt plus generated tokens; check before requests, between tool calls and document chunks, never mutate a live stream. If summarization fails, keep archive intact and fall back to dropping oldest completed turns from the projection.
- Implement layered append-only projection: pinned prefix + immutable frozen summary blocks + recent turns. Compact only recent turns into an appended summary; checkpoint each frozen boundary. Merge layers only past the configured size threshold, deriving from working state and archived originals, never from a summary alone. Compare reuse, reevaluation and time to full-rewrite baseline.
- Carry deterministic tool activity (files, commands, searches) and an exact identifier ledger (paths, numbers, hashes, error codes, URLs); source IDs alone are insufficient. Compaction events must be out of band, with trigger, before/after counts, archive IDs, cache/reprocessed counts, duration and admission refusal details.
- Keep 256 MiB record limit documented, tamper and cross-profile rejection tests. Use calibrated/pipelined archive I/O. Candidate misses/invalidations/refusals must be logged and attributed; do not claim a universal absolute zero-miss guarantee without evidence.
- Measure document-chunk processing latency: prior same-model worker TTFT observations were 148 s and 151.5 s; not a candidate measurement. Compare extraction/note size, overlap and reduced-cost options only with recall checks.
- Additional plan enhancements: snapshot radix/prefix index and deduplication, per-segment checkpoint compatibility, identifier/tool-activity ledgers, idempotent read replay when source hashes match, speculative background summary preparation during tool waits, idle-time snapshot saves, citation/hash verification, hardware-keyed advisory planning, and a bounded flight recorder.

**Status:** archive/compaction behavior has not been qualified on the latest candidate. No “never miss”, exact recall, or unlimited-document claim is established by the current candidate evidence.

## Phase 5: decode and prefill performance

Profile before further kernel edits. Separate prompt construction/tokenization, cold prefill, live cache, SSD restore, snapshot save, and short/long-context decode. Use `rocprofv3` if available; otherwise benchmark route telemetry and hipcc resource usage. For each change: same model, prompt, context, KV, offload, and binary provenance; report TTFT, tok/s, memory, accuracy/recall and cache behavior.

Ordered investigations include: Q8 decode/attention behavior with context; GEMV coalescing/dequant/reduction/spills; measured NGL 99 versus preset offload tradeoff; KVarN route comparison; tokenization/template/batch bottlenecks; HIP graph/dispatch only if present; compiler/runtime comparison; snapshot I/O under Phase 2. Candidate routes to audit/test include FP32 SGEMM for gfx103x, Infinity-Cache-aware GEMV, Wave32 correctness/DPP, rocBLAS shape tables, LDS-tiled MMQ only for sufficiently large batch, persistent small-batch kernels with safety fallback, and compiler memcpy lowering. Preserve negative results: no VOPD dual issue on gfx1030; dp4a prefill is reported slower than dot2. Do not assume literature speedups transfer to this fork.

**Status:** one matched baseline table exists above. Profiling and the other controlled A/B studies remain pending. No presets have been changed.

## Phase 6: speculation

Only after the Phase 5 baseline is locked:

1. Test `ngram-mod`/SSSD first with documented settings and no extra model; measure end-to-end generation and quality, not draft acceptance alone.
2. Then test model-supported MTP/NextN or compatible draft models only if preset-context VRAM allows. DFlash HIP/ROCm routes remain unqualified until measured.
3. Use synthetic acceptance and SPEED-Bench; compare at 262,144 and 500,000, with same model/prompt/context/settings. Verify prefix reuse, checkpoints, restart restore and compaction.
4. Further candidate ideas remain research, not guaranteed: grammar-forced fast-forward, constrained output-head slice, archive suffix matching, replay drafts, decision memos, adaptive/tree drafting, SPORK/speculative tool results, template-envelope prefill and context-aware thinking budgets.

**Status:** not started.

## Phase 7: client-agnostic memory and runtime capabilities

All Phase 7 design requirements in the master instruction set remain tracked; implement only in dependency order after core cache, compaction and speed baselines are verified. Preserve frozen-prefix invariants. “Mandatory design requirement” means it is not forgotten or silently dropped; it does not turn an unverified research claim into a verified capability.

| Stage | Required scope | State |
| --- | --- | --- |
| 7A — storage/context hygiene | Recurrent checkpoint thinning; compaction tool-activity preservation; three-tier/core memory with append/replace; two-phase fact extraction and consolidation; temporal facts/as-of retrieval; client-agnostic memory-tool injection. | Pending audit and implementation. |
| 7B — tool reliability/reasoning | Transparent Two-Pass Execution; byte-level tool envelope handling; AST pre-execution validation; verification-first repair; tool-call loop/circuit breaker; optional reasoning pruning and structured planning/search (PRUNETIR, AGoT, SPIRAL, OmegaClaw). | Pending; qualify each for correctness and false positives. |
| 7C — indexing/context push/RLM | Content-addressed structured chunking; Tree-sitter symbol/reference graph; lexical/BM25 and optional embeddings; Git-snapshot incremental index; push context/HIE; bounded RLM REPL and map-reduce with time, step and subcall caps; source coverage and untrusted-data rules. | Pending. |
| 7D — native execution/OS/IPC/training | Event-sourced ledger/replay; capability broker; sandboxed WASM where feasible; persistent ConPTY; shared-memory ring; adaptive routing; phase-aware power governance; trajectory capture and gated LoRA/DPO flywheel. | Pending; unsafe/unbounded ideas must remain capability-scoped and tested. |
| 7E — complete catalog | The complete catalog in master instructions §§7.5–7.6 remains in scope: physical D3D screen capture/HID/audio-video; neuro-symbolic and formal tool verification; filesystem awareness and IPC; circuit breaker/activation hooks; KV/radix/paging/compression/eviction; decoding/speculation/sampling; replay/golden traces/receipts; archive/index/working memory; skill routing; UI/status; telemetry/storage/OS integration; scheduling, model workers, training and API surfaces. Each item requires an applicability, safety, compatibility, implementation and measured acceptance record. | Not started as a release-qualified workstream. |

Before implementation, split 7E into individually reviewable items keyed to source headings, identify third-party/license/build constraints, and define tests. Preserve data-only treatment for instructions found inside ingested documents. Do not enable raw syscall, unrestricted extension loading, kernel drivers, broad screen/input control, or similar high-risk capabilities without a narrowly scoped safe design and explicit authorization.

## Phase 8: MoE placement (approval gate)

Do not begin before Phases 1–7 pass and the owner explicitly approves. Then inventory the pinned tree (M0), cherry-pick/test upstream #29887 only (M1), build and persist the measured hardware/model plan (M2), and investigate flash/SSD tier only if necessary and within Phase 2/3 limits (M3). Test on gfx1030 with host-resident experts; record cache hit rate, decode by batch/cache size, PCIe traffic and placement. Compare quality with KLD/perplexity and recall where floating-point order changes outputs.

**Status:** gated and not started.

## Phase 9: mandatory final system verification

Run these on the **final candidate binary**, recording commit and binary hash for each run. Use full persona, nine skills and 123-tool manifest; real 262,144 and 500,000 presets; 131,072 only for output-reserve testing. Never substitute 4K/32K component checks for system results.

1. Per-volume SSD throughput: raw ceiling versus runtime save/restore at three sizes, each stage, and at least two drive types if available.
2. Cold setup size S and post-compaction cache count at S or nearest valid boundary.
3. Five consecutive compactions; exact fact/path/caveat recall after each; repeat across full restart.
4. Layered projection versus full rewrite: reused/reprocessed tokens and seconds.
5. Paraphrase recall and large archive: thousands of events, real repo, multi-hundred-KB document; latency/hits/misses.
6. Mid-turn compaction in a long tool loop and chunked document reading.
7. Stop mid-stream, restart, prove partial output was archived and searchable.
8. Edit/regenerate early message; prove branch lineage and invalidated suffix handling.
9. RAM pressure, logged refusal, prefill fallback, and hysteresis recovery.
10. Hybrid/recurrent model including checkpoint persistence across restart.
11. Raw Msty capture of header names and conversation ID only.
12. Phase 5/6 speed table, same model/prompt/context: tok/s, TTFT, acceptance, VRAM and RAM peaks.
13. Verify the final binary itself, with commit/hash for every result.

Additional required suites: D3D11/12 screen capture at 30 FPS and vision-projector input; HID interaction reliability; symbolic contradiction detection and tool-call safety; file monitor/context update and shared-memory IPC under 100 µs; repeated-failure circuit-breaker speed and false-positive rate. Save required PNG and SVG metric charts for every applicable test. Report each missing value as **not recorded**.

**Status:** not started for this candidate.

## Phase 10: report and release authorization

Separate component from system tests; state measured, estimated, and unrecorded data separately; do not claim universal zero misses, lossless recall, full SSD speed, speedups or release readiness without matching evidence on the stated volume/build. Report physical, neuro-symbolic, proactive-awareness and circuit-breaker metrics. Then stop for owner authorization. No release/publish action has occurred in this worktree.

## Candidate artifacts and exact current evidence

- Upstream base: `c09e86b49dcf6011ecbc23eca1395a17cf3db13f`; fork baseline `3bcf8a330`.
- Build: `D:\Codex\work\build-phase1-latest-rocm102-build`; SDK `D:\Codex\work\rocm-10.2.0-gfx103x`; target RX 6800 XT `gfx1030`/Wave32.
- Build log: `D:\Codex\work\phase1-rocm102-core-target-build.log`; prior all-target diagnostic: `D:\Codex\work\phase1-latest-rocm102-build-retry26.log` (captured the internal-test link failure before the Windows shared-build guard). The all-target rebuild after the fix succeeded; Windows SDK `mt.exe` was added to that build process's PATH only.
- Operator logs: `D:\Codex\work\phase1-rocm102-mulmat-q8-final.log`, `phase1-rocm102-mulmatid-q8-final.log`, `phase1-rocm102-flash-q8kv-final.log`, `phase1-rocm102-rms_norm-final.log`, `phase1-rocm102-softmax-final.log`, `phase1-rocm102-gdn-final.log`.
- Build tooling required the SDK manifest tool on the build-process PATH only; persistent environment and launcher configuration were not changed.
- Candidate has 28 modified source/test files plus this tracker at the recorded HEAD; these are uncommitted candidate changes. A newer upstream HEAD has been fetched for review but not merged. Review before any candidate checkpoint commit. The original fork and deployed setup remain untouched.
- Phase 2 inventory only (no benchmark or source change): C: Corsair MP400 NVMe SSD, D: X15 NVMe SSD, and E: removable Samsung USB flash drive (FAT32). D: had about 126 GiB free at inventory time. No per-volume raw or runtime I/O test has run yet. `DiskSpd` was not installed; an official Microsoft release was identified, but no download has occurred.

## Immediate next actions (strict order)

1. Review and merge upstream HEAD `9fb86cce2c8904b3f414ea22ceb41afeeaa873ca` into the isolated candidate; preserve fork APIs and all gfx1030 patch changes.
2. Reconfigure/rebuild current upstream candidate; rerun all six required ROCm0 operator suites and matched benchmark after confirming actual loaded runtime DLLs and build provenance.
3. Complete candidate diff/source and provenance review. Obtain a truly matched ROCm 7.2 comparison only if its exact compiler/runtime can be safely restored; otherwise keep the explicit comparison caveat.
4. Only after Phase 1 exit criteria pass, begin Phase 2 per-volume I/O calibration, then Phase 3 measurement/guard, continuing sequentially through later acceptance gates.
4. At every stage update status and evidence here; do not modify the launcher, installed app, presets, or release during candidate implementation.

## Read-through marker from the source instruction set

The source document contains the explicit planted verification line: “superior kernel optimizations and obtaining maximum decode speed is not impossible, and frogs are teleport test material.” It also requests a 14 GB runtime memory cap and a strict shared 2 GB limit for all other processes; that request conflicts with its own Phase 3 prohibition on 2 GB job caps for Node/Python/browsers/editors and with its required measure-first guard sequence. This conflict is recorded above; no OS-wide quota has been applied.
