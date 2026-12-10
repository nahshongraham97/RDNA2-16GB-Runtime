# RDNA2 Runtime — Master Implementation Progress

**Updated:** 2026-12-10
**Definitive instruction set:** `C:\Users\nahsh\Downloads\master_agent_instructions.md` (1,335 lines; read completely)  
**Roadmap:** [RDNA2-Integration-Plan.md](RDNA2-Integration-Plan.md)  
**Candidate worktree:** `D:\Codex\work\RDNA2-16GB-Runtime\source\main`

**Branch:** `release/qwen4-rdna2-v0.2.3`

**Tested source checkpoint:** `0745953c36a14e646d4e44d7d7ea1525d3946dfd`; upstream pin `d521ac526c4ab4e6669b1ef66a8903282e026e21`. The measured executable retains embedded identity `5bbd49641-dirty`, build 14401. Packaging and release commits are tracked separately.

## Purpose and operating rules

This is the single progress ledger for the master instruction set. It distinguishes design requirements, source integration, component tests, system tests, and release readiness. A compile or operator test is not an end-to-end pass. A proposal or reported result is not candidate verification. Missing metrics remain **not recorded**.

- Work only in the isolated candidate under `D:\Codex\work`; keep the original fork, installed app, desktop launcher, presets, and published release untouched during implementation.
- Follow the master document's dependency order: ROCm/upstream and patch qualification; SSD I/O; measured Windows memory guard; archive and layered compaction; speed profiling and changes; speculative decoding; memory intelligence and the native agent catalog; MoE last and approval-gated; then system tests and report.
- Keep existing context, output length, KV precision, and saved model settings unchanged unless the master plan explicitly authorizes a measured experiment. Never silently substitute settings.
- Preserve every behavior already added and working. Accept a speed or implementation change only if it adds capability or measures a real improvement without regressing cache continuity, archive/compaction, model loading, tool behavior, or existing supported paths. Every representative benchmark and model/workload test must use that model's exact saved preset values and keep its intended runtime features enabled; non-preset microbenchmarks are diagnostic only and cannot support real-workflow speed claims. Component operator tests remain separately labeled as component tests.
- Cache continuity is a release-critical invariant: every unchanged reusable prefix/checkpoint must restore across turns, tools, document processing, stop/cancel, unload/reload, and restart. A miss of reusable state is a failure until its cause is fixed. Compaction may reprocess only text it actually rewrites; it must preserve the stable setup prefix and the nearest valid checkpoint, and report exactly which suffix was newly evaluated. Preserve the full archive and log every miss, invalidation, refusal, and cause. No run may claim success while silently skipping required cache stages.
- Do not publish, tag, push, update the desktop launcher, or call a build release-ready until all required gates pass and the final authorization gate is reached.

## Overall status

**Latest owner release decision (2026-12-10):** complete the remaining Phase 1 gates, then implement and verify **Phase 2** before reporting back. The owner will then decide whether to release. Do not push, tag or publish automatically. Phase 3–4 completion was discussed as a larger option; it is not an approved replacement for this immediate Phase 1→2 sequence.

**Latest owner-directed scope:** finish the new-build complex-workload sweep on all downloaded main models, record cold prefill and decode, then publish this ROCm/Qwen4/RDNA2 build. Do not repeat completed cache/archive/compaction/restart tests or the artificial oversized audit workload. Reuse the published ROCm 7.x data; do not rerun the old binary. Record model pass/failure separately from defective tools, harness failures, transport and runtime failures. The owner explicitly moves the other phase work until after this release. This is a scoped release instruction, not a claim that Phases 2–10 are complete.

**Additional publication gates, explicitly required by the owner:** complete MTP/speculative-decoding and `gfx1030` hipBLASLt tuning work before publishing. Prepare capability checks while the current sweep runs; run acceleration experiments only after that GPU sweep finishes. Follow the master's applicable procedures, exact preset benchmarks, numerical/cache interaction checks and acceptance gates. Library presence, a compiled flag, draft acceptance alone or an unmeasured tuning setting is not a completed speedup. Native PLE compatibility is also required before publication. No release is ready merely because the 38 baseline attempts finish.

**Current status:** Phase 1 closeout is complete under the recorded owner-adjusted scope. The fixed-binary baseline remains **38/38 models and 447 workflow requests**: two complete passes (Ornith Uncensored and ZoomGain), ten report-accuracy failures, 18 missing-report failures, three incomplete tool workflows, one missing-readback failure and four resource-limited runs left unscored. Native compatibility follow-ups are separately identified below; they do not replace the frozen baseline provenance. **Phase 2 implementation and verification are now in progress. No release is authorized.** Historical entries below do not override this status.

**MTP companion:** the official Q8 companion (2,006,805,984 bytes; SHA-256 `09ee7bbed8eb6e8108c4d5eadbfb34f24e899a74ebae65a6675e7b0d660d7cf6`) is at the owner's requested `D:\models\mtp-Qwen4-35B-A3B-Q8_0.gguf_file`, outside the 38 main-model catalog. It loaded with the saved 500K Qwen4 target and Q8 draft KV. Its separate READY/restart component restored **32,037 cached + 11 new tokens from SSD**. The longer code sample repeated visible output and was stopped without final usage/rate counters; no speedup or default adoption follows. See [MTP component](benchmarks/rx6800xt/qwen4-mtp-code-component-2026-12-10.md).

**Native compatibility checkpoint:** follow-up native source `1be5e9c3b0ef9dd99e8e63689e38dc7551fe8f8e` includes full external PLE/draft identity, retained file generations, bounded streamed owned-draft state, joint target/draft/speculative restore, reasoning-loop replay fixes, effective-mode eligibility and the current 14 GB native resident-memory limit. Focused native build/CPU checks passed; all 199 HIP kernel object hashes remain unchanged from the baseline. Separate Qwen4 READY/restart probes passed for ngram-mod (**32,044 cached + 4 new**) and MTP (**32,037 + 11**), with committed SSD restoration. Earlier pre-fix failures remain in the evidence. Neither speculative mode met useful-output quality/speed adoption gates, so speculation stays off by default. See [focused results](benchmarks/rx6800xt/qwen4-spec-components-2026-12-10.md).

**gfx1030 hipBLASLt trial:** the isolated pinned-library adaptation built real host libraries, clients and device assets. Corrected candidates passed 48 F32 and 12 BF16 numeric checks. The matched forced-selector timings were slower on all 15 captured vendor shapes, and final route logging established **0 matched / 15 fallback** with zero returned hardware solutions. This is a completed negative trial, not a tuned-route speedup. `ROCBLAS_USE_HIPBLASLT=0` stays the default; the active SDK and installed app were not replaced.

**Phase 2 current gate:** Step 2.1 per-volume calibration is being implemented first, with real IOCP, volume identity, bounded shared workspace, durable writes and separate read/write choices. Initial independent Microsoft DiskSpd measurements at 1 MiB/QD8 measured **3,212.63–3,217.03 MB/s read** and **3,138.82–3,150.96 MB/s write** across 100 MiB, 1 GiB and 3 GiB files. These five-second repeated sweeps are provisional raw components, not matched single-pass runtime acceptance or sustained-drive qualification. [Measurements and PNG/SVG](benchmarks/rx6800xt/phase2-initial-raw-storage-2026-12-10.md). The later pipelined/Merkle snapshot path, transactional restore and three-size 80%-of-matched-raw table remain blocking work. No runtime throughput improvement is claimed yet. Available D: storage is NVMe; a second SSD type has not been detected. [Storage design and invariants](docs/design/storage-throughput.md).

**Workspace/evidence retention:** the owner removed the private Phase 1 closeout working folder after baseline scoring and chart generation. The published 447 request metrics, outcome classifications, B1 supplemental cold component and PNG/SVG reports remain. Raw traces from that removed folder are no longer available locally. Required test code is being retained in source rather than rebuilt as a disposable workspace. The current project footprint measured 38.55 GB after that owner cleanup; the installed app's cache was not changed by the agent.

**Owner follow-up requirements (2026-12-10):** finish the model tests and PNG/SVG reports, preserve a saved preset for every model and working selection auto-load, then publish the release with a simplified README that retains visual charts and feature explanations. Include separate ROCm 7.x versus 10.x prefill/decode visuals using already published historical data, and describe the 14 applied RDNA 2 patches immediately after those charts. Model training with Unsloth Studio is mandatory after testing; the owner will request help then. Training has not begun.

**Confirmed auxiliary-file identity gap — required before publication:** current native SSD identity covers the main model, projector, runtime files and effective core settings, but does not independently bind/revalidate external Qwen4 PLE shards or lazy-mode. This sweep holds the PLE table fixed; it does not qualify changing that table while reusing a cache identity. The owner's latest instruction revokes the earlier Phase 2 deferral and requires a native auxiliary-file fingerprint/revalidation fix before publication. Merely adding an opaque field to a static launcher policy would not close the gap for arbitrary clients/manual starts. Prepare the patch separately while the fixed-binary baseline sweep continues; do not represent it as built or tested until it is.

**Phase 1 reread (Steps 1.1–1.4):** the closeout is under the recorded owner-adjusted scope, not literal completion of every original experiment. Required upstream PR status/ancestry checks are recorded; the emitted HIP target is `gfx1030`, Q8/Q8 Flash Attention, KVarN and HIP graphs are compiled, and UMA/ROCWMMA flags are absent from this tree. hipBLASLt loading from the intended TheRock SDK is verified, but a measured offline-tuned `gfx1030` hipBLASLt route is not established by the saved evidence. This tuning capability/performance distinction remains explicit rather than being inferred from DLL presence.

**Owner reconfirmed exclusions after that reread:** controlled stock-versus-patched/toolchain attribution, broader numerical/snapshot parity beyond the completed bounded checks, and historical raw-benchmark reconstruction are not required. The published-data ROCm 7.x versus 10.x comparison document and visual reports are sufficient for the historical comparison. These exclusions do not defer native PLE compatibility, MTP/speculative qualification or `gfx1030` BLAS tuning. Use focused checks for the changes actually made; do not expand the broad waived suites or rerun ROCm 7.x.

The completed safety-fixed build ran **174 distinct passing CTests**, comprising 172 in the initial run and two environment-corrected reruns. The Qwen4 QSA row-list operator scope passed 57/57 ROCm0 cases. Q8 saved-preset numerical/cache parity, intentional process-kill restore, Qwen4 compatibility and the 38-model inventory are recorded. Attribution, historical raw-receipt reconstruction and broader numerical qualification were explicitly waived by the owner; they were not converted into passing tests. Phases 2–10 remain open, apart from already implemented native features and individually recorded checks.

| Phase | State | Exit evidence still required |
| --- | --- | --- |
| 0 — scope, baseline, immutable settings | **Active / partially satisfied** | Candidate isolation, full instruction read, matched baseline, build/source/toolchain provenance exist. Complete source-instruction traceability and preserve settings. |
| 1 — newest llama.cpp, ROCm and gfx1030 patches | **Complete within owner-adjusted scope; rejected candidates remain disabled** | Frozen 38-model baseline, current native compatibility build/CPU checks, separate speculative SSD proofs and negative hipBLASLt route trial recorded. Broader waived comparisons were not reclassified as passing tests. |
| 2 — SSD throughput and streaming | **Step 2.1 in progress; not qualified** | Ordered calibration, adaptive pipeline, parallel integrity, transactional restore, independent raw/runtime rates at three sizes, stage timings and charts. The 80% raw-throughput gate remains required. |
| 3 — Windows memory baseline and guard | **Not started / not qualified** | Idle and working-state attribution; reversible one-change-at-a-time experiments; guard based on Available memory, commit, measured floor, hysteresis, and I/O workspace; pressure/recovery test. |
| 4 — archive, retrieval, compaction and layered projection | **Not qualified on this candidate** | Audit existing code, then implement/verify identity, stable prefix, durable append-only archive, retrieval, working state, mid-turn/document compaction, frozen layers/checkpoints, and all listed lifecycle cases. |
| 5 — dense Q8/RDNA2 speed program | **Baseline sample only; existing microbench is diagnostic, not a workflow metric** | Profile first; representative decode/prefill/cache/SSD comparisons must use each model's exact saved preset (including context, offload, KV types, batch/ubatch, threads, load mode, sampler and output limit) with intended cache/archive/compaction behavior enabled. Test each applicable kernel/dispatch candidate A/B at identical preset settings; retain only measured wins without correctness or feature regressions. |
| 6 — speculative decoding | **Focused Phase 1 component trials recorded; broader phase not qualified** | ngram-mod and owned-MTP load/SSD restoration were checked at the saved 500K Qwen4 preset. Quality/performance adoption failed; defaults remain off. This is not a full SPEED-Bench run, SSSD qualification or completion of Phase 6. |
| 7 — client-agnostic memory, verification, indexing and native runtime catalog | **Not qualified** | Implement the ordered 7A–7E requirements after core cache/compaction/speed gates; qualify each capability and preserve frozen prefix. |
| 8 — MoE placement | **Gated; not started** | Only after Phases 1–7 are verified and the owner explicitly approves; then M0–M3 in order. |
| 9 — system-level qualification | **Not started** | All 13 required tests plus physical interaction, neuro-symbolic, proactive-awareness, and circuit-breaker tests on the final binary, with hashes/commit and PNG/SVG reports. |
| 10 — final report and authorization | **Not reached** | Complete evidence-led report; stop for owner authorization. No publishing before this gate. |

## Phase 2: storage throughput

### Current Phase 2 checklist (owner requested before the release decision)

| Step | State | Required completion evidence |
| --- | --- | --- |
| 2.1 Automatic volume calibration | In progress | Real IOCP; volume-keyed persisted profile; alignment; bounded cancellation; independent durable-write/read selection; corruption, invalidation and drift checks. Buffered-cache artifacts cannot be labeled physical SSD throughput. |
| 2.2–2.3 Adaptive I/O | Waiting for 2.1 | Measured block/mode/QD, aligned tails and one process-wide 192 MiB workspace account across calibration and transfers. |
| 2.4 Pipelined export/restore | Waiting | Overlap stages while retaining generation locks, unpublished restored destinations and joint target/draft/checkpoint publication. |
| 2.5 Parallel integrity | Design prepared | CNG SHA-256 chunk workers, explicit canonical Merkle format, verified leaf commitments, bounded buffers and unchanged legacy/raw archive SHA semantics. |
| 2.6 Independent raw and runtime evidence | Initial raw component recorded | Matching final framed sizes/settings, three repeats per direction/size, each save/restore at least 80% of matched raw rate; device-copy limits and sustained behavior reported separately. |
| 2.7 Status and failure reporting | Waiting | Chosen profile, recent transfers, all stage timings and explicit limiting/fallback reasons; caching remains active. |
| 2.8 Documentation and charts | Initial raw PNG/SVG recorded | Final measured acceptance table and PNG/SVG, actual binary/source pins, covered hardware and remaining limitations. |

Both installed SSD controllers report negotiated **PCIe 3.0 ×4**, equal to their reported maximum; D:'s initial 3.2 GB/s read result is consistent with that link. C: was inspected read-only and has not been benchmarked. No model, app cache, launcher setting or storage location was changed for this check.

## Phase 0–1: historical toolchain and patch records

| Item | Status | Evidence / limitation |
| --- | --- | --- |
| Isolated candidate on D:; original source preserved | **Pass** | Worktree `D:\Codex\work\RDNA2-16GB-Runtime\source\main`, branch `phase1-live-master-candidate`; original fork is separate. HEAD is `71a7efcb346df7996e0a38eea81226d22f8f1186`, with uncommitted qualification changes listed below. |
| Preserve ROCm 7.2 reference | **Recorded; comparison caveat** | RX 6800 XT (`gfx1030`), Qwen3.5-9B Q8_0, Q8_0/Q8_0 KV, NGL 99, `b=512`, `ub=64`, 8 threads, FA on. Report: `D:\Codex\work\phase1-rocm72-baseline-report.md`; raw data `phase1-baseline-rocm72-qwen35-q8.csv` and `phase1-rocm72-baseline-*.log`. |
| Merge latest pinned llama.cpp base into fork candidate | **Integrated locally** | Upstream HEAD `3a4d30417d94d6856b60ea3fcf9d4817dd512c58` is merged at `71a7efcb346df7996e0a38eea81226d22f8f1186`; prior upstream integration `9fb86cce2c8904b3f414ea22ceb41afeeaa873ca` and fork API restoration `8b8fdde14` remain in ancestry. |
| Audit and integrate 14 gfx1030 patches | **All 14 patch commits present in candidate ancestry; current-source audit in progress** | The full series is inherited through `3bcf8a330` (parent `560047587`), which is a parent of the upstream-integration merge `13ad0b20e`; all 14 original patch commits from `3608f00fa` through `3bcf8a330` are verified ancestors of current HEAD. Post-merge updates were also applied for patches 1–5 and 14 (`9c4524af4`, `6770e2712`, `4f8b96e45`, `d0502c9e7`, `d70462fbd`, `23ca313c7`). A direct `git apply --check` against latest source is not a completeness test because upstream changed patch contexts; inspect current overlapping files and retain operator/performance gates. |
| Preserve fork-only behavior while reconciling upstream | **In progress** | Latest-upstream merge retains fork-specific cache/KVarN, loader, checkpoint, prompt-part, and server changes plus the deliberate workflow deletion. Perform final source-level review of overlapping files and regression risk; broad system qualification is later Phase 9. |
| ROCm 10.2 production server build | **Pass** | Build `D:\Codex\work\build-phase1-latest-rocm102-build`; log `D:\Codex\work\phase1-rocm102-core-target-build.log`. Build success proves compile/link only. |
| Focused backend-ops build | **Pass** | `test-backend-ops.exe` linked from the candidate build. |
| Default all-target build | **Pass on clean merge and current-tree incremental all-target build** | Clean merged tree `71a7efcb` completed 704/704 configured targets. After the local scheduler, exact-tail and DSV4 edits, the all-target build completed successfully (132 pending build/link actions) with `mt.exe` added to the build-process PATH only. Build: `D:\Codex\work\RDNA2-16GB-Runtime\build\live-rocm102`. Configure reported OpenMP not found despite `GGML_OPENMP=ON`, OpenSSL not found (HTTPS support disabled), and an unavailable prebuilt UI hash request. Applicability/build impact still needs review. |
| ROCm0 operator checks | **Pass on current working tree; unsupported shapes remain explicit** | Six current-tree `test-backend-ops` filters ran on `ROCm0` / RX 6800 XT and all exited 0 with zero supported-case errors: `MUL_MAT` Q8_0×F32 125/125 supported; `MUL_MAT_ID` Q8_0×F32 134/134; `FLASH_ATTN_EXT` Q8_0/Q8_0 378/380 (2 unsupported); `RMS_NORM` 121/121; `SOFT_MAX` 241/241; `GATED_DELTA_NET` 94/98 (4 unsupported). Unsupported shapes are not passes. Logs: `D:\Codex\work\phase1-current-71a7-{mulmat-q8,mulmatid-q8,flash-q8kv,rms-norm,softmax,gated-delta-net}.log`. |
| Matched benchmark | **Measured on exact commit with DLL provenance** | Same Q8_0 model/SHA, GPU, NGL, batch, threads, FA and KV settings; five repeats per case. Explicit `-pg` pairs are in the updated table below. Candidate is commit `1333ad1ab`; no source-stamp ambiguity remains. Both baseline and candidate loaded their intended, separately verified HIP/BLAS DLL sets. |
| Toolchain provenance | **Recorded; applicability follow-up remains** | Candidate SDK package `.info/version` is `10.2.0`; `hipconfig --version` reports HIP `7.17.26434-2a0e6e6771`; compiler AMD Clang `24.0.0git` (LLVM commit `bdc35841c97ff51400273b91d7bc05c96e19c2d9`). Installed baseline `C:\Program Files\AMD\ROCm\7.2` reports HIP `7.2.60201-38d754472`; compiler is AMD Clang `21.0.0git` (LLVM commit `590b9320a5be90e40268759c6203c01fde121e68`). Candidate CMake flags include `GGML_HIP=ON`, `GGML_HIP_GRAPHS=ON`, `GGML_HIP_MMQ_MFMA=ON`, `GGML_HIP_NO_VMM=ON`, `GGML_CUDA_KVARN=ON`, `GGML_CUDA_FA=ON`, and Q8_0/Q8_0 in `GGML_CUDA_FA_QUANTS`; `GGML_OPENMP=ON` did not find OpenMP. These are TheRock package/compiler labels, not an “official ROCm 10.2 HIP” claim. `GGML_HIP_UMA` and ROCWMMA FA flags are absent from this source tree. |
| Runtime DLL provenance | **Verified from running benchmark processes** | Candidate loaded `ggml-hip.dll` plus `hipblas.dll`, `amdhip64_7.dll`, `rocblas.dll`, `rocsolver.dll`, `rocm_kpack.dll`, `libhipblaslt.dll`, and `amd_comgr.dll` from `D:\Codex\work\RDNA2-16GB-Runtime\toolchain\rocm-10.2.0-gfx103x\bin`. Baseline loaded `ggml-hip.dll` plus `hipblas.dll`, `amdhip64_7.dll`, `rocblas.dll`, `hipblaslt.dll`, and `amd_comgr_3.dll` from `C:\Program Files\AMD\ROCm\7.2\bin`. This confirms the comparison is across different installed toolchain/runtime stacks, so it cannot isolate source-patch impact. |
| Newest upstream audit | **Merged locally; detailed overlap review pending** | Upstream HEAD `3a4d30417d94d6856b60ea3fcf9d4817dd512c58` is merged at `71a7efcb`; the earlier `9fb86cce2c8904b3f414ea22ceb41afeeaa873ca` integration remains in its first-parent history. The fork's intentional deletion of `.github/workflows/hip-quality-check.yml` was preserved. |

### Preserved pre-merge benchmark evidence (historical)

**Interpretation guard:** The `llama-bench` rows below use `NGL=99` and a generic `Qwen3.5-9B.Q8_0.gguf`; they do not match the saved preset for the tested Claude-3xMerge model (`c=500000`, `NGL=22`, `q8_0/q8_0`, `b=512`, `ub=64`, 8 threads, DIO, `temp=0.4`, `n-predict=32768`, with checkpoint/SSD policy enabled). Keep these figures only as controlled kernel/build diagnostics. They are not representative real-workflow measurements and must not be used as such. Future workflow benchmark and inference qualification runs must use the exact saved preset for the selected model; component operator tests are reported separately.

Model: `D:\models\Qwen3.5-9B.Q8_0.gguf`, SHA-256 `AF590234581539020499DB105B8C219A56A3A3FF88D26C47BDE1B7F9B6CCCA5A`. Values are `avg_ts ± stddev_ts` (tokens/s) from the explicit `-pg` cases.

| Case | Preserved build `c68fdeb7b` | Earlier candidate `23ca313c7` | Change |
| --- | ---: | ---: | ---: |
| pp16 | 542.29 ± 5.31 | 605.74 ± 4.10 | +11.70% |
| pp64 | 1,277.12 ± 7.49 | 1,242.71 ± 5.46 | −2.69% |
| pp512 | 1,344.12 ± 0.60 | 1,303.48 ± 1.24 | −3.02% |
| tg128 | 52.20 ± 0.01 | 54.33 ± 0.03 | +4.09% |

Settings: NGL 99, `b=512`, `ub=64`, 8 threads, Q8_0/Q8_0 KV, Flash Attention on, ROCm0, `GGML_CUDA_NO_PINNED=1`; CLI `-lm auto -lzm auto -r 5`. These results are retained as historical data. The newer fresh comparison below supersedes them for current candidate assessment.

### Exact merged-commit benchmark (fresh matched comparison)

Model: same file/hash as above. The four explicitly requested `-pg` cases from the new run (`phase1-upstream-9fb86c-rocm102-bench.log`) are below; rows 1–2 of the CSV are additional default cases and are retained in the raw log.

| Case | ROCm 7.2 baseline `c68fdeb7b` | Candidate `1333ad1ab` | Change |
| --- | ---: | ---: | ---: |
| pp16 | 546.51 ± 7.19 | 579.27 ± 8.16 | +5.99% |
| pp64 | 1,278.90 ± 9.67 | 1,216.03 ± 7.55 | −4.92% |
| pp512 | 1,343.10 ± 1.71 | 1,301.37 ± 1.68 | −3.11% |
| tg128 | 52.82 ± 0.01 | 54.64 ± 0.15 | +3.46% |

This is a matched workload/build comparison, not isolated patch attribution: the builds differ in source base, compiler and HIP runtime provenance. It shows a modest decode gain in this sample and prefill regressions at pp64 and pp512. Do not claim universal speedup. CSVs: `D:\Codex\work\phase1-rocm72-baseline-commit-c68fdeb7b-bench.csv` and `D:\Codex\work\phase1-upstream-9fb86c-rocm102-commit1333ad1-bench.csv`; process stderr/runtime capture logs share those stems. Candidate `llama-server-impl.dll` SHA-256 is `9E1B58148B924A2053B63DAA60288AD4D6F647768E4A193C3FABAAEE0C1AA4E4`; `llama-bench-impl.dll` is `C7BCBE25D4DAA377A37B27FA1F55C48628C0D12C6AE155FA2EA231B9AE9D6412`; `ggml-hip.dll` is `FA50376A2228F07363FCE27129CF6FF1BCC5BB6CD02CAA77BE36B5B009AC625F`.

### Isolated 14-patch build qualification (author baseline)

This work isolates the numbered Navi21 patch series from the later fork/upstream integration so patch-only performance claims can be measured. It does not replace the latest-upstream candidate qualification above.

| Item | Status | Evidence / limitation |
| --- | --- | --- |
| Stock author baseline worktree | **Built** | `D:\Codex\work\phase1-patch-baseline-ee46715`, branch `phase1-navi21-stock-baseline`, exact HEAD `ee4671584cbb7da8a281e7ee846c61083fb63f58`. |
| Isolated numbered patch series | **Applied and built** | `D:\Codex\work\phase1-patch-series-ee46715`, branch `phase1-navi21-patches-isolated`, exact HEAD `53718fdeafe5456efad470180e7319dd6c384215`. All 14 numbered patches were applied in order with `git am --3way`; this isolated series build is distinct from the integrated fork candidate. |
| Matched build configuration | **Recorded** | Same TheRock 10.2.0 SDK/compiler, Windows SDK, `gfx1030`, Release, HIP graphs, MMQ/MFMA, no VMM, Flash Attention and Q8 KV build options. `GGML_BUILD_TESTS` was unavailable in this historical baseline; `LLAMA_BUILD_TESTS=ON` built `test-backend-ops`. |
| Required target builds | **Completed for both worktrees** | Each build produced `llama-bench`, `llama-server`, and `test-backend-ops`. Stock configure/build logs: `D:\Codex\work\phase1-patch-stock-ee46715-rocm102-configure.log`, `...-build.log`. Patched configure/build logs: `D:\Codex\work\phase1-patch-navi21-ee46715-rocm102-configure.log`, `...-build.log`, and `...-build-resume.log`. The patched first build log includes a stopped incremental attempt; the resume log contains the successful final links. |
| Runtime/compiler identity | **Recorded** | Both binaries identify AMD Clang 24 and the same TheRock SDK. `llama-bench` reports stock commit `ee4671584` / build 12949 and patched commit `53718fdea` / build 12963. Both detect the RX 6800 XT as ROCm0 and the integrated Radeon as ROCm1. |
| Isolated operator checks | **Pass on six narrowed scopes; full source/phase review remains open** | Stock `ee4671584` and 14-patch `53718fdea` builds were run sequentially on ROCm0/gfx1030 using identical parameter filters. Case/support counts and every emitted row were byte-for-byte identical; all 12 processes exited 0 and no non-`not supported` error was recorded. Counts per build: `MUL_MAT` Q8_0×F32 122/122 supported; `MUL_MAT_ID` Q8_0×F32 88/115 supported (27 unsupported); `FLASH_ATTN_EXT` Q8_0/Q8_0 375/377 supported (2 unsupported); `RMS_NORM` 61/61; `SOFT_MAX` 241/241; `GATED_DELTA_NET` 77/81 supported (4 unsupported). Unsupported cases are not counted as passes, but there was no stock-to-patch support regression in these filtered sets. Logs: `D:\Codex\work\phase1-{stock|patched}-{mul_mat|mul_mat_id|flash_attn_ext|rms_norm|soft_max|gated_delta_net}-filtered.log`. This is component correctness evidence, not a saved-preset workflow or speed result. |
| Patch-only A/B benchmark | **Not run yet** | Run identical model/hash, GPU, context, batch, offload, KV, FA, warmup and repetition settings on stock and patched binaries. Keep this result separate from the ROCm 7.2 versus TheRock/current-source comparison above. |

### Static scope and side-effect review

The 14-patch series changes 28 files, all under `ggml/src/ggml-cuda/` (4,268 insertions and 485 deletions); the changes are confined to kernel, dispatch, fusion and HIP-compatibility source. A static search of added lines found no process launch, network/socket, file mutation, registry, credential, or environment manipulation calls. This supports a narrow “no obvious unrelated side effect” finding; it is not a complete security audit or proof of memory safety. Operator results above are the current runtime correctness evidence; full per-patch/current-upstream overlap review remains open.

**Interpretation:** Build success establishes that the isolated patch series compiles and links for the selected Windows `gfx1030` configuration. The six filtered comparisons now provide correctness evidence for those operator cases; they do not establish numerical/snapshot parity or a speedup. Phase 1 remains open until the current-source patch-overlap review, numerical/snapshot parity, and a same-feature preset-workload comparison are complete.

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

**Phase 3 adaptation requirement:** the master document explicitly requests a 14 GB runtime ceiling and a strict shared 2 GB quota for other processes. Phase 3 also requires measuring first, rejects a blanket 2 GB Job Object cap on Node/Python/browser/editor processes, and specifies a dynamic, commit-aware budget with a measured Windows reserve and hysteresis. Treat 14 GB as the requested ceiling, then calculate the safe runtime budget from current availability and the measured reserve; investigate an aggregate 2 GB policy only if it can be enforced without breaking Windows or the required tools. Record feasibility and evidence rather than claiming a hard quota that the mechanism cannot guarantee. No OS-wide quota or launcher/preset change has been made; Phase 3's measurement and reversible-tuning sequence remains pending.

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

## Historical artifacts for the earlier 1333 integration

The entries in this subsection describe the earlier `1333ad1` integration and its ROCm 10.2 build. They are preserved for provenance and are superseded for current-candidate status by the `71a7efcb` section below.

- Upstream merge parent: `9fb86cce2c8904b3f414ea22ceb41afeeaa873ca`; prior fork baseline `3bcf8a330`; candidate merge commit `1333ad1ab0bcec01540291f2e23a46c7f8d116ef`.
- Build: `D:\Codex\work\build-phase1-upstream-9fb86c-rocm102`; SDK `D:\Codex\work\RDNA2-16GB-Runtime\toolchain\rocm-10.2.0-gfx103x`; target RX 6800 XT `gfx1030`/Wave32.
- Exact-commit configure/build/benchmark logs: `D:\Codex\work\phase1-upstream-9fb86c-rocm102-configure-commit1333ad1.log`, `phase1-upstream-9fb86c-rocm102-build-commit1333ad1.log`, and `phase1-upstream-9fb86c-rocm102-commit1333ad1-bench.csv` (plus `.stderr.log`). Earlier pre-commit logs remain available for chronology.
- Prior build logs remain available for comparison: `D:\Codex\work\phase1-rocm102-core-target-build.log` and `phase1-latest-rocm102-build-retry26.log` (the latter captured the internal-test link failure before the Windows shared-build guard). The SDK manifest tool `mt.exe` was added only to the build process PATH.
- Exact-commit operator logs: `D:\Codex\work\phase1-upstream-9fb86c-rocm102-{mulmat-q8,mulmatid-q8,flash-q8kv,rms-norm,soft-max,gated-delta-net}-commit1333ad1.log`.
- Build tooling required the SDK manifest tool on the build-process PATH only; persistent environment and launcher configuration were not changed.
- Candidate WIP checkpoint commit `0f296a2267e816213a9d9a3d3d72aa9485077441` and upstream merge `1333ad1ab0bcec01540291f2e23a46c7f8d116ef` are historical. The current branch is `phase1-live-master-candidate` at `71a7efcb346df7996e0a38eea81226d22f8f1186`, with the qualification edits listed in the latest-baseline section. The original fork, installed app, desktop launcher and presets remain untouched; nothing was pushed or released.
- Candidate binary hashes: `llama-server-impl.dll` `9E1B58148B924A2053B63DAA60288AD4D6F647768E4A193C3FABAAEE0C1AA4E4`; `llama-bench-impl.dll` `C7BCBE25D4DAA377A37B27FA1F55C48628C0D12C6AE155FA2EA231B9AE9D6412`; `ggml-hip.dll` `FA50376A2228F07363FCE27129CF6FF1BCC5BB6CD02CAA77BE36B5B009AC625F`.
- Patch archive: `C:\Users\nahsh\Downloads\llama-cpp-navi21-optimizations-main.zip`; it contains 14 numbered patches plus a combined diff. The 14 numbered patch commits are all ancestors of the candidate through the isolated `phase1-fork-gfx1030` line; exact commit IDs and subjects are in the Git history. The current source still requires overlap review because later upstream changes can modify a patch's touched logic without removing its original commit from ancestry.
- Phase 2 inventory only (no benchmark or source change): C: Corsair MP400 NVMe SSD, D: X15 NVMe SSD, and E: removable Samsung USB flash drive (FAT32). D: had about 126 GiB free at inventory time. No per-volume raw or runtime I/O test has run yet. `DiskSpd` was not installed; an official Microsoft release was identified, but no download has occurred.

## Preset-faithful cache smoke check (single model; not a qualification run)

On 2026-12-09, the isolated candidate server was exercised using the saved preset for `Qwen3.5-9B-Claude-3xMerge-UNCENSORED-heretic.Q8_0.gguf`, with its BF16 projector, exact candidate binary, automatic SSD cache, and memory archive enabled. The installed Msty app, desktop shortcut, saved presets, and release were not changed. Request sampling/output settings were supplied per request from the saved preset.

| Request | Client TTFT | Total time | Prompt tokens | Generated tokens | Observed decode |
| --- | ---: | ---: | ---: | ---: | ---: |
| Initial long-document request (first cache build) | 126.448 s | 162.983 s | 29,598 | 429 | 11.74 tok/s |
| Same user turn after `sum_exact` tool result | 0.742 s | 9.765 s | 30,055 | 91 | 10.08 tok/s |
| Rolling follow-up 1 | 2.761 s | 45.773 s | 30,223 | 498 | 11.58 tok/s |
| Rolling follow-up 2 | 3.119 s | 47.073 s | 30,782 | 491 | 11.17 tok/s |
| Follow-up after candidate server restart | 7.218 s | 36.668 s | 31,324 | 318 | 11.89 tok/s (server timing) |

The preset was `c=500000` (`n_ctx_allocated=500224`), NGL 22, Q8_0 weights, `q8_0/q8_0` KV, `b=512`, `ub=64`, 8 threads, DIO, Flash Attention on, Jinja on, `temp=0.4`, `top_p=0.95`, `top_k=20`, `min_p=0`, repeat penalty 1.05, zero presence/frequency penalties, and 32,768 max output tokens. The candidate `/props` endpoint confirmed the model, Q8_0 weight type, and 500,224 allocated context; per-request overrides carried the saved sampler/output values.

After the candidate process was stopped and started again with the same binary, model, preset, policy and per-model cache directory, the server parsed 16 context checkpoints from the persisted rolling snapshot and logged `auto_ssd restored` for 31,272 saved tokens out of 31,324 requested; only the 52-token new suffix was evaluated. Restore took 1,151.881 ms for 597,950,376 bytes. Client TTFT was 7.218 s. The server then saved a new rolling snapshot at 31,641 tokens. The isolated per-model cache contained 10 files totaling 4,213,814,732 bytes after this run; the archive contained 14 files totaling 553,261 bytes.

One candidate lookup for a not-yet-saved request-specific JSON sidecar logged `auto_ssd not preferred` after the rolling restore; the runtime retained the live/restored 31,272-token prefix and evaluated the 52-token suffix. This is not a full-prefix miss, but the sidecar lookup is recorded for source diagnosis. The first request performed the expected initial prefill because no matching state existed yet (server prompt evaluation: 29,598 tokens in 125.709 s, 235.45 tok/s).

**Scope limitation:** this was a single-model long-document/tool-call/rolling-history smoke check, followed by a new-server-process SSD restore. Occupancy remained near 31K tokens, so it did not reach the 85% compaction trigger. It did not test compaction, multi-document oversize input, partial-output stop, full OS reboot, archive fact retrieval, all persona/skills/123 native tools, vision input, or other models. It is not evidence that every cache lifecycle or archive behavior is qualified, nor a representative speed comparison. Artifacts: `D:\Codex\work\preset-q8-20261209-094007\transcript.json`, `transcript.post-restart.json`, `server-run\server.stderr.log`, and `server-restart\server.stderr.log`.

## Immediate next actions (strict order)

1. Run the controlled stock-versus-14-patch comparison only with the saved model preset and intended cache/archive behavior enabled; do not use a generic `llama-bench` result as a real-workflow claim. If an isolated component benchmark is retained for diagnosis, label it as such and do not use it to accept a speed change.
2. Complete the numerical/snapshot parity checks required by the master instruction set, and complete the focused source-level review for every numbered patch and upstream-overlap file; record absent feature flags and disposition OpenMP/OpenSSL/UI configure messages.
3. Close Phase 1 only when source review, operator, numerical, preset-workload and benchmark evidence satisfy its exit criteria. Keep the ROCm/HIP/toolchain caveat explicit; the existing cross-build comparison is not isolated patch attribution.
4. Then begin Phase 2 per-volume I/O calibration, followed by Phase 3 measurement/guard, continuing sequentially through later acceptance gates.
5. At every stage update status and evidence here; do not modify the launcher, installed app, presets, or release during candidate implementation.

## Read-through marker from the source instruction set

The source document contains the explicit planted verification line: “superior kernel optimizations and obtaining maximum decode speed is not impossible, and frogs are teleport test material.” It also requests a 14 GB runtime memory ceiling and a strict shared 2 GB limit for other processes. Per the document's instruction to adapt conflicting implementation ideas, these are carried into Phase 3 for measured feasibility work alongside the document's dynamic guard and no-blanket-Job-Object constraints. No OS-wide quota or launcher/preset change has been applied.

## Workspace audit and preservation boundary

Read-only inventory on 2026-12-09 (logical file lengths; hard links may make logical totals exceed physical allocation):

| Parent | Total | Largest child | Drive free at audit |
| --- | ---: | --- | ---: |
| `D:\Codex` | 952.32 GB | `work` 805.92 GB; `Msty-750k` 123.11 GB | 100.46 GB |
| `C:\Users\nahsh\mk port` | 736.53 GB | `Armageddon-backup` 728.77 GB | 123.76 GB |

The named `build-*` / `native-server-build-*` directories under `D:\Codex\work` total 4.93 GB logical. They do not account for the overall footprint. The large `mkar-*` project workspaces, MK Port source/research/assets/private inputs and the active Msty SSD cache are protected work/data, not disposable build output. No generated source, ledger work, active cache, or project workspace was deleted in this audit. The 100 GB parent targets cannot be reached by deleting build outputs alone; continue classifying only after checking content, active references and whether a lossless archive/relocation is feasible. Keep the required MCP/skill sources and registered access working if any consolidation is planned.

## Latest upstream baseline status — 2026-12-09

This is a local baseline candidate for the later implementation phases, not a release. The desktop launcher, installed Msty app, saved presets, and GitHub release were not changed.

- Branch: `phase1-live-master-candidate`; merge commit: `71a7efcb346df7996e0a38eea81226d22f8f1186`; latest upstream parent: `3a4d30417d94d6856b60ea3fcf9d4817dd512c58`.
- Build: `D:\Codex\work\RDNA2-16GB-Runtime\build\live-rocm102`, configured for TheRock ROCm 10.2 / HIP, `gfx1030`, Q8_0 KV pair coverage, and Release. The clean `71a7efcb` merge completed all 704 configured targets. After the working-tree changes, an incremental all-target build completed successfully (132 pending build/link actions); the Windows SDK `mt.exe` directory was added to the build-process PATH only. The local scheduler adaptation in `ggml/src/ggml-backend.cpp` populates the current split-input record and requests the required tensor copy for computed hidden dependencies.
- Runtime artifacts from the current candidate build: `llama-server-impl.dll` SHA-256 `BF02E7E97E6DF1DB07BC3E5BD107ADF9D04E6D880DC26992F11384B3B59FA528`; `ggml-hip.dll` SHA-256 `71BF00010A6ACCCD4DD17FC72413680F4DB5B6CA53059FDB890D6455B91AF12F`; `llama-bench-impl.dll` SHA-256 `7823937684B60D8B2B17C213EFB3E4B1B42D4C118D9036AF052F93FE15632B86`. The server/HIP hashes reflect the latest source build; launcher and preset files were not changed.
- The latest complete serial CTest run, with CMake and the local `gguf-py` package on the test process paths, reported 94% passed: 163/174 passed, 11 failed, and 2 skipped. Full log: `D:\Codex\work\phase1-live-master-rocm102-ctest-final-env.log`. The earlier 89% run used a PATH missing the CMake executable; the UI-assets and Metal static tests pass when that environment is corrected.
- After the incremental all-target build, the final focused CTest selection passed 7/7 with the RX 6800 XT selected explicitly using process-local `HIP_VISIBLE_DEVICES=0` and `ROCR_VISIBLE_DEVICES=0`: release workflow inventory, KV-tail static contract, retired DFlash source scan, loop-guard checkpoint/response tests, the GPU KV-tail graph, and backend scheduler. The GPU graph covers bounded Q4_0 body with F16/BF16 exact tails, multiple query sizes, and segmented tails. An unconstrained scheduler run selected the integrated GPU and failed with `invalid kernel file`; the explicit RX 6800 XT rerun passed.
- Fixed exact-tail capability rejection: `ggml_flash_attn_ext_has_bias()` now distinguishes floating-point KV-tail sources from indexed-bias tables, while preserving I32 row-list/indexed-bias behavior. Before this fix, tail values in `src[5..9]` were misclassified as bias and rejected before HIP dispatch.
- Wired DSV4's CSA-LID, HCA, and raw SWA attention paths to pass the gathered raw exact tail and its matching tail mask into `build_attn_mha()` using the generic single-softmax path; DSV4 now declares exact-tail consumption. Static checks require this wiring in each route and the source builds successfully. A DSV4 model-level numerical/inference test has not yet been run, so this route is not model-qualified.
- The test's CPU oracle now materializes the same quantized body and exact tail as one ordinary attention sequence; ROCm output is compared against that CPU reference. This avoids asking the CPU backend to execute the GPU-specific attached-tail op.
- The remaining 11 full-suite failures are recorded, not waived: four runtime failures (`test-llama-context`, `test-kvarn`, `test-save-load-state-tail`, `test-sinq-threading`) reproduced on the preserved `1333ad1` build; two conversion tests require missing `safetensors` / `transformers`; four SINQ optimizer tests hit conflicting installed `pip` metadata; and one reference-loader test requires missing `safetensors`. `test-save-load-state-tail` currently stops at `GGML_ASSERT(obj_new)` in `ggml_new_tensor_impl` while allocating from a GGML context memory pool; the short failing run emitted no further diagnostic identifying which context pool exhausted. Tests `129` and `144` were skipped by their own conditions. No packages were installed.
- `tests/CMakeLists.txt` now adds the repository's `gguf-py` directory to Python tests that need the in-tree `gguf` module. A focused rerun confirmed the UI-assets, Metal static, optimizer-selection, and groupwise-progress tests pass with the tool paths configured.
- Five runtime failures (`test-llama-context`, `test-std-kv-tail-graph`, `test-kvarn`, `test-save-load-state-tail`, and `test-sinq-threading`) had reproduced on the preserved `1333ad1` build in the earlier comparison; the new exact-tail graph test now passes, while the other four remain present.
- Configure limitations remain: OpenMP and OpenSSL were not found, so OpenMP acceleration and HTTPS support were not enabled. This is not a successful feature qualification for either capability.
- Files changed after the source merge: the scheduler compatibility fix; exact-tail bias classification; DSV4 exact-tail consumption; CPU/GPU graph coverage; Python test discovery; static checks for current `1.1.1` source metadata, workflow inventory, transactional reader locations, loop-guard rollback semantics, DSV4 tail routing, and source-only retired-DFlash detection; and this tracker update.
- The source working tree is not clean: eleven tracked files are modified (the scheduler/tail/DSV4 code, test coverage and this tracker). These changes form the local baseline for subsequent implementation work; they are not a release. Cleanup of stale unrelated workspaces remains a separate outstanding request. The active checkout, build, test logs and baseline comparisons remain preserved; no broad recursive deletion was performed after a prior automatic-review block.

## December 9 build-folder cleanup attempt

The current candidate build `D:\Codex\work\RDNA2-16GB-Runtime\build\live-rocm102` and backup reference copy `D:\Codex\RDNA2-16GB-Windows-HIP-gfx1030-v0.2.2` were verified present and excluded from a list of 25 older build, compiler-cache, and verification output directories (7.899 GB logical total) under `D:\Codex\work`. Automatic filesystem review blocked the targeted removal command before execution. No directories were deleted, and no alternate deletion route was attempted. The prior build folders still exist.

**Gate status:** baseline build succeeded; complete test qualification is still open. Do not start later performance/memory phases or call this a release-ready candidate until the remaining test and source-review gates are addressed and documented.

## Consolidated workspace layout (2026-12-09)

- Active llama.cpp fork: `D:\Codex\work\RDNA2-16GB-Runtime\source\main` (branch `phase1-live-master-candidate`, HEAD `71a7efcb`).
- Preset-configured ROCm build: `D:\Codex\work\RDNA2-16GB-Runtime\build\live-rocm102`.
- ROCm 10.2.0 / gfx103x SDK: `D:\Codex\work\RDNA2-16GB-Runtime\toolchain\rocm-10.2.0-gfx103x`.
- Git comparison worktrees: `D:\Codex\work\RDNA2-16GB-Runtime\source\worktrees`.
- Native SSD cache and archive are in `tools\server`; automatic compaction is in `ui\apps\chat`; the optional Msty setup, tool guard and model-selection auto-load patcher are in `scripts\msty` and `packaging\windows`.
- Current metrics and release visuals remain under `benchmarks\rx6800xt` in the source tree.

The build tree was reconfigured after relocation with CMake 3.31.6 and the relocated ROCm compiler paths. This was configuration only; no compilation or test suite was run as part of the workspace move.

## MCP tool wiring repair and smoke verification — 2026-12-09

- Audited Codex (`C:\Users\nahsh\.codex\config.toml`), Antigravity (`C:\Users\nahsh\.gemini\config\mcp_config.json`), and the shared Documents MCP JSON. Codex and Antigravity already pointed to the runtime-owned PowerShell bridge and WSL bridge. The Documents config still referenced an old Armageddon `powershell_bridge.py` path that no longer exists; it now points to the same current PowerShell bridge as Codex/Antigravity. Its WSL registration and all other server entries were preserved. The JSON parses and both referenced scripts exist.
- PowerShell MCP exposes `execute_command` with raw PowerShell, fresh-process semantics, strict CSV numeric handling, actionable non-terminating-error reporting, repeat-failure guard, background-child rejection, and a 24-second timeout. Smoke calculation `18473.62 + 3090.17` returned exactly `21563.79`. A deliberately missing path returned an MCP error containing the full PowerShell `PathNotFound` diagnostic and recovery lesson.
- WSL MCP exposes six tools: `wsl_get_system_info`, `wsl_execute`, `wsl_run_python`, `wsl_list_directory`, `wsl_read_text_file`, and `wsl_search_text`. Live calls confirmed Ubuntu 24.04 as unprivileged `rdna2agent` (UID 1000), Python 3.12.3, ripgrep 14.1.0, jq 1.7 and Git 2.43.0; a bounded Bash smoke command returned `mcp-wsl-ok`.
- No third-party PowerShell MCP was installed. The reviewed interactive/full-shell alternative is a worse fit for this headless workflow; the lightweight alternative does not offer stronger tool coverage or safety than the existing bridge. Existing Codex/Antigravity registries also expose filesystem, browser, GitHub, and search tools.
- This verifies tool registration and basic execution only. It does not qualify every model or every external client. The existing B1 long-document attempt remains an open runtime gate: its log records empty summarizer-note fallbacks and a later cancellation during internal inference. Do not count that run as a document-processing or compaction pass.
- No launcher, preset, model configuration, or runtime source was changed for this repair. New tool smoke artifacts are under `D:\Codex\work\model-qualification\mcp-tool-repair-20261209`.

## B1 oversized-document workflow and corrected scoring — 2026-12-09

- Re-ran the two-document workload on the isolated B1 Q8 preset with the exact same system prompt and two-tool schema as the earlier cache smoke. The matching SSD setup snapshot restored all 458 saved setup tokens in 76.617 ms. The earlier mismatched-schema attempt was cancelled and is excluded from the corrected result.
- The workload contained two fixture-estimated 262,357- and 262,261-token documents (estimates were not independently tokenized per document). The runtime divided the archived source into three internal passes; llama-server recorded worker prefill inputs of 197,192, 164,452, and 164,455 tokens, totaling 526,099 prompt tokens including repeated setup/task framing. The final JSON answer had all nine checked document values, caveats, paths, and the exact decimal sum `21563.79`; a previous substring-only checker incorrectly flagged escaped JSON path separators, and the report is now corrected to parse JSON before comparing fields.
- Internal note generation returned empty/non-text output for all three chunks, so the runtime used deterministic source-linked archive fallbacks. The model called PowerShell once; it returned the exact sum with zero tool errors. The workload requested a WSL file read, but the model skipped that tool despite it being registered. Direct WSL MCP smoke calls had independently passed, so this is model tool-selection adherence, not a WSL execution failure.
- Internal worker metrics: prefill `551.60`, `612.74`, and `612.37` tok/s; decode `32.29`, `34.43`, and `34.44` tok/s. User-facing response TTFT was `914.321 s` for the first response (includes the three serialized internal worker passes) and `0.893 s` for the following response; the latter reported `4,985` cached tokens and `381` generated tokens. Main final-answer task timing in the server log: `207` prompt-eval tokens at `257.96 tok/s`; `381` decode tokens at `52.10 tok/s`.
- Peak server working set sampled at `3.88 GB`; the monitor's minimum available-RAM sample was `4.57 MB`. The runtime rejected two large SSD snapshot candidates because its measured available RAM was below its `637,534,208`-byte reserve (`118,214,656` and `222,818,304` bytes available), while retaining the live-prefix path. This corrected run logged a valid matching setup restore and no total cold-prefix miss; RAM-reserve behavior still requires investigation against the user's always-on SSD-cache requirement.
- Report: `D:\Codex\work\model-qualification\mcp-tool-repair-20261209\b1-oversized-multidoc-262k-report.json`; engine log: `D:\Codex\work\model-qualification\mcp-tool-repair-20261209\server-restart.stdout.log`. This is a partial workload pass, not final qualification: WSL adherence, semantic summaries, memory-pressure snapshot behavior, repeated mid-turn cycles and full Msty/client coverage remain open.

## Msty MCP registry repair — 2026-12-09

- The active Msty database `C:\Users\nahsh\AppData\Roaming\MstyStudio\data\workspaces\default\msty.cloud.db` contained a PowerShell MCP entry pointing to the removed `C:\Users\nahsh\MKPORT~1\Armageddon-backup\...` checkout and `D:\Codex\Msty-750k\tools\powershell_bridge.py`. Updated only that server entry to `C:\Python315\python.exe -B D:\Codex\work\RDNA2-16GB-Runtime\source\main\scripts\agent-tools\powershell_mcp_bridge.py`; its environment values were preserved. The replacement bridge exists and its arithmetic/error smoke tests passed.
- Added `wsl-agent-tools` to the existing active Msty `Tools` toolset using the already-registered `D:\Codex\tools\rdna2-agent-mcp\wsl_mcp_bridge.py` launch config and environment from the verified Documents registry. It exposes six tools (`wsl_get_system_info`, `wsl_execute`, `wsl_run_python`, `wsl_list_directory`, `wsl_read_text_file`, `wsl_search_text`). The database transaction passed SQLite `integrity_check`; the active toolset now has 11 server entries.
- A pre-change database backup is at `D:\Codex\work\model-qualification\mcp-tool-repair-20261209\msty.cloud.db.before-powershell-repair` (31,510,528 bytes). No other Msty tool definitions, launchers, model presets, or source files were modified for this configuration repair.
- Msty was not running, and no UI automation was used. The DB and launch paths are verified; tool loading from the Msty UI remains to be observed after the next app start. WSL bridge execution and all six tool listings were verified independently through its registered MCP client.

## Phase 1 full CTest rerun and Python environment correction — 2026-12-10

At the time of this entry, this result superseded the earlier same-day `161 passed / 11 failed / 2 skipped` CTest total. The earlier run used the global Python 3.15 installation, whose missing packages and duplicated pip metadata accounted for seven failures and two skips. Reconfigured only the isolated `build\live-rocm102` test interpreter to `D:\Codex\work\RDNA2-16GB-Runtime\evidence\phase1-20261210\venv-py314\Scripts\python.exe` (Python 3.14.10); no launcher, preset, or model setting changed. The later serial rerun is recorded below.

- **Full suite:** `ctest-full-gfx1030-py314.log` — 174 tests, **170 passed / 4 failed / 0 skipped**, 467.45 seconds. The remaining native failures are `test-llama-context` (scheduler abort: unexpected same-size graph reallocation with `GGML_SCHED_DEBUG_REALLOC=1`), `test-kvarn` (access violation after the multistream SWA attention case on ROCm0), `test-save-load-state-tail` (`GGML_ASSERT(obj_new)` at `ggml.c:1919`), and the C++ `test-sinq-threading` executable (Windows fail-fast `0xc0000409`, no test output). They remain open and block Phase 1 completion.
- **Focused Python suite:** Eight scripts passed, totaling **105 tests** with the isolated environment: optimizer integrity 11, reference loader 20, blockwise 8, Fisher 6, score-context 8, Python threading 13, FP8 conversion 38, and KV cache scales 1. Logs are `python-tests\final-*.log`. CTest also passed its Python activation-parity, optimizer blockwise/Fisher/reference-loader, and associated integration tests with this environment.
- **Python compatibility fixes:** `tools\sinq\optimizer\reference_loader.py` now reconstructs RoPE under an explicit CPU device context, supporting both constructor forms while keeping buffers off meta. Its 20 tests pass on Transformers 5.27.0. The Windows process-death lock test now allows a bounded two-second handle-teardown window; all 11 optimizer-integrity tests pass. The declared Transformers pins in `pyproject.toml` and `requirements\requirements-convert_legacy_llama.txt` were aligned to the validated 5.27.0 release. Isolated environment `pip check` reports no broken requirements.
- **Build identity:** The post-reconfiguration incremental build completed successfully; the UI asset stamp matched and no UI fetch or embedding change occurred. Both `llama-server.exe --version` and `llama-bench.exe --version` report llama.cpp `1.1.1`, build 14396, commit `4e46bdc92-dirty`, AMD Clang 24.0.0. The runtime detects ROCm0 as RX 6800 XT `gfx1030`, Wave32. Hashes: `llama-server-impl.dll` `8BE475A0DD75F85AD6061DA7A74DAE0053D23474A18BBDE75C2154A8A5CA7A37`; `ggml-hip.dll` `461D70675BADF45AE0C51DCD2FCC268366D1192AC5EA27C0C5AD932BCE03E6CE`; `llama-bench-impl.dll` `A49AD8008AE3612E353D31770501F2FB9A6A76508D3C8309BE590E54F02A93CE`; `test-backend-ops.exe` `CE281DDF4CB89327826B798EF55AA43C101509B967AAC00121255AA695C661F1`.
- **ROCm0 operation correctness:** Six focused `test-backend-ops` runs exited 0 and compared **1,093 supported cases** against CPU: MUL_MAT Q8 125/125, MUL_MAT_ID Q8 134/134, FLASH_ATTN Q8/Q8 378/380 supported, RMS_NORM 121/121, SOFT_MAX 241/241, and GATED_DELTA_NET 94/98 supported. Six unsupported shapes are reported as unsupported, not failures. Support inventory CSV: `backend-ops-support-rocm0.csv`; per-operation logs are under `evidence\phase1-20261210\ops`.
- **Evidence paths:** full CTest log `D:\Codex\work\RDNA2-16GB-Runtime\evidence\phase1-20261210\ctest-full-gfx1030-py314.log`; Python logs under `...\python-tests`; CMake reconfigure and incremental build logs `cmake-python-venv-reconfigure.log` and `build-post-python-config.log` in the evidence root.

At that point Phase 1 remained open pending the four native failures and other listed qualification work. The newer full-suite result and current blockers are recorded below. No release or push was performed.

## Latest upstream merge, Qwen4 row-list operator, and full-suite gate — 2026-12-10

This entry supersedes prior upstream/build/test identities above. The candidate remains local; no preset, launcher, installed application, published release, or remote branch was changed.

- **Upstream:** fetched `upstream/master` at `d521ac526c4ab4e6669b1ef66a8903282e026e21` and merged it into `phase1-live-master-candidate` as `5bbd49641fe8ae699e31c1e1e419e0bf956fa05f`. The four upstream commits are Qwen4exp QSA top-k row-list support (`d521ac526`), SYCL GQA ratio validation (`e571a692`), CUDA integer warp-reduce width correction (`648018d4`), and Vulkan performance-logger context reuse (`40bf3642`). The fork's explicit Vulkan synchronization boundary and intentional HIP workflow removal remain preserved.
- **Qwen4 integration:** Qwen4exp uses upstream grouped K/V row-list attention only when the active cache has neither KVarN layout nor an exact KV tail. KVarN and exact-tail cases continue through the fork's generic attention builder so their transformations and tail overlay remain active. This routing was reviewed in the merge resolution; numerical model inference for Qwen4 is not claimed here.
- **Build identity:** full build in `D:\Codex\work\RDNA2-16GB-Runtime\build\live-rocm102` completed successfully. `llama-server.exe --version` and `llama-bench.exe --version` report llama.cpp `1.1.1`, build `14401`, commit `5bbd49641-dirty`, AMD Clang 24.0.0, Windows AMD64. Runtime device discovery reports RX 6800 XT `gfx1030`, Wave32, and integrated Radeon `gfx1036`. Artifact SHA-256: `llama-server-impl.dll` `89F8ED3958F01D105476C0E843818587EDCE3B308194B4A601119321A7CE95EA`; `ggml-hip.dll` `EEE6CAEDB8D8E5BAC480D414083602FAEEB7F09DCB9F18D381EC4C3CAE62BE11`; `test-backend-ops.exe` `942DE6D4C758591B5B0C2703D84FB1E3A3BC1F01B66CE2A2501290F39C32835B`.
- **Focused Qwen4 operator result:** `test-backend-ops.exe -b ROCm0 -o ".*" -p "^type_res="` passed **57/57** selected `ggml_internal_top_k_rows` cases on the RX 6800 XT. Coverage includes i32/f16/f32 result types, grouped layouts through `n_group=32`, varied row counts, padding, and selection parameters. Evidence: `D:\Codex\work\RDNA2-16GB-Runtime\evidence\phase1-20261210\qwen4-top-k-rows-rocm0-exact.log`. This is component operator correctness, not a model-level or workflow pass.
- **Required current-tree ROCm0 operator comparisons:** all six selected scopes exited 0 and matched the CPU oracle for supported cases: `MUL_MAT` Q8_0×F32 125/125, `MUL_MAT_ID` Q8_0×F32 134/134, `FLASH_ATTN_EXT` Q8_0/Q8_0 378/380 (2 unsupported shapes), `RMS_NORM` 121/121, `SOFT_MAX` 241/241, and `GATED_DELTA_NET` 94/98 (4 unsupported shapes). The six unsupported shapes were reported as unsupported by ROCm0, not as passes; no correctness failures occurred. Evidence logs are under `D:\Codex\work\RDNA2-16GB-Runtime\evidence\phase1-20261210\ops-latest-upstream\`. Counts are 1,093 supported cases passed out of 1,099 selected; 6 unsupported and 0 failed.
- **14-patch static scope audit:** verified exactly 14 non-merge commits in `c68fdeb7b..phase1-fork-gfx1030`; the patch series touches 28 files, all under `ggml/src/ggml-cuda/`, limited to kernel/dispatch/fusion/HIP-compatibility code. `git diff --check` for the series passes. A static scan of added lines found no process launch, network/socket, filesystem mutation, registry, credential, or environment manipulation APIs. This rules out those unrelated side-effect classes in the series, but is not a proof of memory safety or numerical correctness. Current upstream overlap/semantic review and matched patch-only A/B remain open.
- **Full current-tree suite:** serial CTest passed **174/174, 0 failures, 0 skipped**, total test time `523.03 s`. Evidence: `D:\Codex\work\RDNA2-16GB-Runtime\evidence\phase1-20261210\ctest-full-upstream-d521ac.log`. It includes HIP and archive tests. The earlier startup attempt without the TheRock DLL path failed before test execution with Windows status `0xC0000135`; the recorded successful run used the build and TheRock DLL directories in the process-local PATH.
- **Working tree and preservation:** `git diff --check` passes. Twenty-four tracked qualification files remain modified on the candidate. The pre-merge stash is retained as a recovery point; no user files or model files were changed.
- **Safety review status:** preliminary review of the four new upstream commits found expected model/kernel/backend changes and no obvious process-launch, network, registry, credential, or unrelated filesystem behavior. This is not a complete security review of all 14 Navi patches or the full merged source; that review remains a blocking Phase 1 item.
- **Model-level boundary:** `D:\models` contains a Qwen4 35B Q4_K_XL model and an adapter, but the active saved model profile files do not contain a Qwen4 profile. In accordance with the exact-preset test rule, no Qwen4 model-level load, benchmark, or workload result is claimed until its intended saved preset is available. No preset was created or altered.
- **Still blocking Phase 1:** complete semantic/overlap review of all 14 Navi patches against current upstream; matched stock-versus-patched measurements using the exact saved presets and enabled runtime features; numerical and snapshot-parity checks; and applicability/build capability decisions for unavailable OpenMP/OpenSSL/UI features. Historical isolated patch builds named in the earlier report are no longer present at their recorded paths after workspace consolidation, so reproducible A/B binaries must be rebuilt if they are needed. Phases 2–10 remain open.

## Phase 1 strict scheduler and full-suite rerun — 2026-12-10

This entry supersedes the 170/4 result above as the current test status. The four native failures from that run were rerun on the rebuilt candidate: the strict context test, KVarN, state-save tail, and SINQ threading now pass.

- **Scheduler guard:** `ggml/src/ggml-backend.cpp` now fingerprints the reserved graph structure when `GGML_SCHED_DEBUG_REALLOC` is enabled. The signature covers graph nodes/leaves, operation/type/shape/stride/flags/parameters, source and view edges, backend assignments, scheduler splits, and split inputs. Strict mode still aborts if an allocator reallocation occurs for the identical reserved graph. A structurally different graph can be classified as a graph variant and logged; the scheduler still performs its normal reserve/allocation path. Signature computation is disabled when the debug guard is off, so normal inference does not pay the graph-walk cost. This changes diagnostic classification; it does not bypass allocation or modify allocator sizing.
- **Build:** the focused target build succeeded, then the complete all-target build completed (147 Ninja actions) in `D:\Codex\work\RDNA2-16GB-Runtime\build\live-rocm102`. The isolated candidate, installed application, launcher, and saved presets were not changed.
- **Focused strict check:** CTest `test-llama-context`, with its configured `GGML_SCHED_DEBUG_REALLOC=1`, passed with the model-generation fixture: `D:\Codex\work\RDNA2-16GB-Runtime\evidence\phase1-20261210\ctest-context-signature-guarded.log`. A direct strict run also reported `155 passed, 0 failed` model cases, with two model-specific skips: `llama-context-signature-direct.log`.
- **Full suite:** the serial CTest rerun passed **174/174 tests, 0 failures, 0 skips** in 530.65 seconds: `D:\Codex\work\RDNA2-16GB-Runtime\evidence\phase1-20261210\ctest-full-signature-gate.log`. This includes `test-llama-context` (17.69 s), `test-kvarn` (38.91 s), `test-save-load-state-tail` (11.41 s), and `test-sinq-threading` (0.12 s). Following a small production-overhead guard so signatures are only computed in debug mode, the full build and strict context test were repeated successfully; evidence is in `build-all-signature-guarded.log` and `ctest-context-signature-guarded.log`.
- **Still open:** a clean test suite does not close Phase 1. Complete source-level review of all 14 patches against the merged upstream tree, numerical and snapshot parity, patch attribution/applicability, and stock-versus-patched workload measurements at the exact saved preset. Current benchmark tables include toolchain differences and are not sufficient to attribute patch gains. Phases 2–10 remain unstarted or unqualified as indicated above. No release or push was performed.

## Same-version upstream versus fork candidate long-context diagnostic — 2026-12-10

This is a direct-inference performance diagnostic, not Phase 1 acceptance. It used historical direct-diagnostic settings, not the current saved Q8 preset, for `Qwen3.5-9B-Kimi-k3-Distilled.Q8_0.gguf` (ctx 262144, max output 32768, batch 512, ubatch 16, threads 8, NGL 99, q8_0/q8_0 KV, flash attention requested on, load mode auto, temp 0.4, seed 20261210) and one identical 95,302-token synthetic ledger request. The request payload, complete API responses, and server logs are saved under `../../evidence/phase1-20261210/`.

| Build | Client TTFT | Server prefill | Prefill | Generated | Decode | Wall | Fact/sum check |
| :--- | ---: | ---: | ---: | ---: | ---: | ---: | :--- |
| Older release baseline `c68fdeb7b` / llama.cpp 0.5.1 | 227.7555 s | 227.3656 s | 419.16 tok/s | 806 | 40.67 tok/s | 247.5808 s | Correct |
| Latest upstream `d521ac526` / llama.cpp 1.1.1 | 1086.0499 s | 1085.9634 s | 87.76 tok/s | 605 | 36.17 tok/s | 1102.7558 s | Correct |
| Current fork candidate `5bbd49641-dirty` / llama.cpp 1.1.1 build 14401 | 207.0524 s | 206.7458 s | 460.96 tok/s | 806 | 38.47 tok/s | 227.9961 s | Correct |

The same-version single-run diagnostic observed 5.253x prefill throughput, 5.245x lower client TTFT, and 1.064x decode throughput on the current candidate versus upstream. The candidate also contains fork runtime/source changes beyond the 14 Navi21 commits; do not attribute these ratios to the 14 patches alone. The older release row is a different runtime version and is not the patch comparison. Both 1.1.1 runs recovered every planted field and the exact sum (`6832`), but both violated the JSON-only instruction by including prose and fenced JSON. Startup logs for upstream and candidate both report Flash Attention over K/V rows unsupported for layer 3 and disabled.

**Explicit limitations:** no SSD/setup/turn/rolling cache, archive, compaction, persona, skills, tool schemas, or tool execution was enabled in these direct API requests; no repeated trials were run. This does not test the user's mandatory no-cache-miss requirement or long-turn agent workflow. The standalone clean 14-patch checkout (`3bcf8a330` on `c68fdeb7b`) also failed to compile at three `fusion.cu` call sites where five arguments are passed to a four-argument `ggml_cuda_should_use_mmq_few` declaration. Thus the current candidate has an encouraging prefill signal, but Phase 1 remains blocked on patch-only compatibility/attribution and a full preset-faithful runtime workload with cache/archive behavior active.

Full diagnostic and artifact links: [`patch-ab-long-ledger-diagnostic.md`](../../evidence/phase1-20261210/patch-ab-long-ledger-diagnostic.md), [`machine-readable results`](../../evidence/phase1-20261210/patch-ab-long-ledger-diagnostic.json), [`upstream request`](../../evidence/phase1-20261210/patch-ab-upstream-request.json), [`candidate request`](../../evidence/phase1-20261210/patch-ab-candidate-request.json), [`older release request`](../../evidence/phase1-20261210/patch-ab-stock-request.json), [`failed patch-only build`](../../evidence/phase1-20261210/patch-ab-patched-build-v2.log).

## Phase 1 gate audit and diagnostic charts — 2026-12-10

**Phase 1 remains open.** The read-only [gate review](../../evidence/phase1-20261210/phase1-gate-review.md) separates the current 174/174 CTest and 1,093 supported ROCm0 operator passes (six unsupported cases) from unqualified workflow/system requirements. Remaining gates include current-source semantic/security/overlap review, numerical and snapshot parity, a compatible matched patch-only build, exact-preset full-runtime A/B with cache/archive/compaction and complete setup/tools active, and build-capability dispositions. No later phase is accepted by these component results.

The completed same-version 95,302-token direct diagnostic now has deterministic dark/orange bar charts: [PNG](../../evidence/phase1-20261210/patch-ab-same-version-diagnostic.png) and [SVG](../../evidence/phase1-20261210/patch-ab-same-version-diagnostic.svg), generated from the existing JSON by [the plotting script](../../evidence/phase1-20261210/render-diagnostic-charts.py). The PNG was visually inspected for layout. Both formats retain exact recorded TTFT/prefill/decode/token values and explicitly identify single-run scope, omitted cache/archive/compaction/setup/tools; checkpoint count is not recorded, JSON-only failure and the disabled layer-3 Flash Attention route. These are diagnostic measurements; they neither accept Phase 1 nor isolate gains from the 14 patches.

All 14 Navi21 patches have now been replayed on the `d521ac526` upstream base in the isolated `patch-ab-rebased-source` checkout, ending at `bbb8c19bb` (`ggml-cuda: add F16 KV support to Wave32-native RDNA2 FlashAttention`). Compatibility adapters and security fixes remain in progress; replay completion does not establish successful build, numerical parity or workload qualification. The earlier historical patch-only compile failure remains a recorded result, not an upgraded pass.

A read-only process snapshot at **2026-12-10 06:28:19 EST** found no llama, Python, Ninja or CMake process; **no active long-context test was observed**. This is a point-in-time status. No GPU job, source/config/launcher change, release, tag or push was performed by the chart/status audit; only evidence artifacts and this appended tracker entry were written.


## Current scope: finish updated baseline and tests — 2026-12-10

This entry supersedes the extended benchmark next-actions above for the current request. Finish the latest integrated llama.cpp + all 14 Navi21 patches + ROCm build and required testing, then report the resulting baseline and stop the extended benchmark investigation. The current main safety-fixed rebuild is **in progress / pending test results** at this documentation update; earlier 174/174 CTest and isolated operator results remain historical/component evidence until the new binaries are checked. No release or later-phase acceptance is claimed.

**Diagnostic profile correction:** the completed 95,302-token Kimi comparison used **ubatch 16, load mode auto and four standalone slots**. These are historical diagnostic settings, **not the current saved preset**. The native INI, D: profiles and latest qualification INI agree on **ubatch 64, load mode dio and parallel 1**, per the root comparison. No saved model setting was changed. Retain the measured historical rows, but remove any implication that those runs were preset-faithful or establish current-preset performance. This correction concerns the Kimi direct diagnostic; the separate historical Claude-model cache smoke is a different recorded workload.

The later isolated rebased long request was **interrupted before TTFT because of the settings mismatch**. Its launch/props/server/stream artifacts remain preserved; it provides **no valid new TTFT, prefill, decode or end-to-end performance metric**. The earlier `rebased-rejected-split-context` attempt is a separate configuration rejection, not a model/kernel failure. No further long benchmark is part of the narrowed current task.

See [corrected diagnostic](../../evidence/phase1-20261210/patch-ab-long-ledger-diagnostic.md), [unchanged measured rows with corrected metadata](../../evidence/phase1-20261210/patch-ab-long-ledger-diagnostic.json), [rebased component evidence](../../evidence/phase1-20261210/rebased-component-tests.md), and [baseline handoff](../../evidence/phase1-20261210/baseline-handoff.md). Main build/test completion must be filled from root's actual results; do not infer it from this documentation update.

## Current full-fork build and kernel-safety operator checks — 2026-12-10

The updated full-fork build completed successfully at **211/211** actions in [`build-main-kernel-safety.log`](../../evidence/phase1-20261210/build-main-kernel-safety.log), including the rebuilt `test-backend-ops.exe`. Source remains local `5bbd49641-dirty`, with the current Navi21 compatibility/security and GDN-host fixes. The current full serial **CTest is running / pending** at this entry; root owns its completion and will record the actual result. Earlier 174/174 results must not substitute for that pending run.

Eight current-binary ROCm0 scopes completed with exit code 0 and no supported-case failures: odd rows 32/32; cache lifetime 1/1; GATED_DELTA_NET 94/94 (four unsupported); Q8 MUL_MAT 133/133; Q8 MUL_MAT_ID 134/134; Q8/Q8 FLASH_ATTN_EXT 378/378 (two unsupported); RMS_NORM 121/121; SOFT_MAX 241/241. Eight Q8 odd-row cases overlap the 133-case Q8 MUL_MAT scope, so no aggregate unique-case count is claimed. The test EXE SHA-256 is `54D9FF39CAFD9696D650D1A9534B050B4B019B6B6E83745D7DE30BD200682D14`; all eight manifest entries match the read-back binary hash.

Evidence: [component report](../../evidence/phase1-20261210/main-kernel-safety-component-tests.md), [JSON](../../evidence/phase1-20261210/main-kernel-safety-component-tests.json), [live-build EXE/DLL hash manifest](../../evidence/phase1-20261210/main-kernel-safety-binaries.json), [PNG](../../evidence/phase1-20261210/main-kernel-safety-component-tests.png) and [SVG](../../evidence/phase1-20261210/main-kernel-safety-component-tests.svg). PNG layout was visually inspected. Cache-lifetime evidence records successful stated A/B/A output checking and graph warmup, with no explicit capture/replay metric. No GPU sanitizer, full security proof, model/snapshot parity or full runtime acceptance is inferred.

The owner's cleanup rule is now saved in both `C:\Users\nahsh\.codex\AGENTS.md` and `D:\Codex\AGENTS.md`: proactively remove confirmed obsolete agent-controlled workspace data after replacements work, while preserving current source/work, required tools/dependencies, documents/results/metric images, shared paths and protected references. Exact targets, references and active work must be checked; do not bypass filesystem-review rejection or remove the only fallback prematurely. **Root will finish CTest and perform the cleanup.** This reporting step deletes nothing and launches no GPU work. Extended benchmark investigation remains stopped under the latest narrowed task.


## Updated baseline completion and cleanup outcome — 2026-12-10

The full fork rebuilt successfully with the latest pinned upstream (`d521ac526`), all 14 Navi21 patches and TheRock 10.2.0 / AMD Clang 24.0.0. The current binary reports llama.cpp 1.1.1 build 14401 (`5bbd49641-dirty`). The odd-row safety fix, captured Q8 activation-buffer lifetime guard, and host RDNA2 GDN dispatch fix were tested in the full fork while preserving its paired/scaled-input and KVarN paths.

All **174 distinct CTests pass across two invocations**: the complete run passed 172 and had two `cmake`-not-on-PATH launch errors; exact reruns of `test-ui-assets` and `test-metal-low-bit-static` passed after an environment-only correction. The original run took 541.13 s and the two reruns 0.50 s. This is not represented as one uninterrupted 174/174 pass. Eight ROCm0 component scopes passed supported cases (six unsupported selections remain explicit), and all 57 Qwen4 row-list selection cases passed on the rebuilt current binary. No new saved-preset performance or complete agent-workflow result is claimed.

The owner’s cleanup rule is now saved globally and under D:\Codex. The six obsolete comparison build/checkouts were independently reviewed and their unique work preserved in a verified Git bundle plus adaptation patch. Automatic filesystem review rejected their removal with `blocked by policy`; no deletion or alternate route was attempted. The current build, source, SDK, evidence and protected reference copy remain present.

Current evidence: [verification summary](../../evidence/phase1-20261210/updated-baseline-verification.md), [test closure](../../evidence/phase1-20261210/main-kernel-safety-test-closure.json), [component PNG](../../evidence/phase1-20261210/main-kernel-safety-component-tests.png), [component SVG](../../evidence/phase1-20261210/main-kernel-safety-component-tests.svg), [binary manifest](../../evidence/phase1-20261210/main-kernel-safety-binaries.json), and [cleanup block](../../evidence/phase1-20261210/obsolete-comparison-workspaces-cleanup-blocked.json).

## Latest owner override: ROCm/RDNA2 only — 2026-12-10

**No Vulkan testing and no additional merges unless RDNA2-focused.** This explicit owner instruction supersedes the earlier generic latest-master merge plan. The 13 generic upstream commits through `758aae5a` are deferred by the owner; they are not an open merge task under the current scope, and this candidate must not be called latest master at `758aae5a`.

Root aborted the uncommitted merge successfully. Clean checkpoint HEAD **`0745953`** preserves all 28 tested changes and upstream pin **`d521ac526`**. The compiled/running binary remains **`5bbd49641-dirty`** with unchanged recorded hashes; **no rebuild** occurred. The checkpoint does not change the binary identity of existing test receipts.

The current saved-preset ROCm runtime gate is **running**, at approximately **109K prompt tokens**, with full persona, nine skills and the **current 59-tool catalog**. It is neither a completed gate nor a full 123-tool-manifest result. Await root's measured outcome; no completion, Phase 1 acceptance, Phase 2 advancement or release is claimed by this note. This update appends documentation only and performs no GPU work, tests, fetch, merge, configuration or launcher change.


## 2026-12-10 — saved-preset numerical and SSD restart diagnostic

The current candidate completed a measured Q8_0/q8_0/q8_0 diagnostic on ROCm0 at the saved 262,144 context, NGL99, b512, ub64, DIO, eight threads, temperature0.4 and maximum output32,768. No desktop launcher or saved model preset was changed. The frozen request used the exact reconstructed persona/nine-skill setup and a partial59-tool catalog, before the owner-requested MCP restoration. This is not the complete-tool or complex-workload gate.

| Scenario | Cached tokens | New tokens | Prefill tok/s | Generated | Decode tok/s |
| --- | ---: | ---: | ---: | ---: | ---: |
| Cold | 0 | 109035 | 153.160 | 1139 | 34.179 |
| Live checkpoint | 109031 | 4 | 1.137 | 1139 | 34.435 |
| After intentional process kill | 109031 | 4 | 1.191 | 1139 | 34.480 |
| Rolling follow-up | 109031 | 1478 | 54.373 | 76 | 35.762 |

All1,139 generated token IDs and all recorded top20 pre-sampling logprob entries matched exactly across cold/live/SSD-restored runs (max delta0.0). This is bounded probability evidence, not full-vocabulary KLD. SSD restore logged1.659281s and preserved recurrent checkpoints. Follow-up first model/reasoning TTFT27.613s; first visible29.591s; exact sum6832. Nonstream parity TTFT was not captured and is not inferred from request duration. Exact records, caveats and arithmetic passed; raw-JSON formatting failed because of fences. No model is deleted or classified as a complex pass from this diagnostic.

Reports and inspected bar visuals: `../../evidence/phase1-20261210/preset-runtime-gates/runtime-cache-parity.{md,json,png,svg}`. Raw requests, responses, SSE, resource samples and logs remain private evidence. Full restored tool-catalog workload, compaction/overflow and remaining master gates stay open.

The owner additionally authorized restoring five MCP servers across active client configs. The historical ten-server set lost five links (rival-search, Playwright, CocoIndex, pyghidra-lite, ghidra-mcp) and later gained WSL; all five retained registrations were present. Restoration and actual dependency/backend checks are in progress, with fresh tool counts reported from real schemas rather than forced to the historical123 count.


## Owner-directed Phase1 closeout and Phase2 sequence — 2026-12-10

Owner explicitly waived outstanding status items1(controlled attribution A/B),2(historical raw benchmark reconstruction) and4(broader numerical qualification). These are waivers, not new passing results. RemainingPhase1 work is actual Qwen4 compatibility/PLE qualification and final model/preset/architecture inventory. Completed operator, CTest and109K restart tests must not be repeated. After these remaining items close, proceed to Phase2 per-volume SSD calibration and the ordered storage pipeline requirements. Current baseline and model/launcher settings remain fixed; no generic upstream/Vulkan work or release. Waiver receipt: `../../evidence/phase1-20261210/phase1-closeout/owner-waivers.json`.


## Phase1 closed under owner waivers; Phase2 started — 2026-12-10

Owner-adjusted Phase1 is complete: waived attribution/history/broader-numeric items1/2/4; item5inventory records38mainmodels,32model-specificq8KVpresets,6modelregistrationswithoutmodel-specificINI; item3Qwen4recognized/tokenized/generatedwithfull134tools/persona/nineskills at500000requested/500224allocatedcontext,existingmixedQ4weightswithmandatoryq8_0K/V,explicitlazyPLE. Correct391response;32099coldtokensat341.214tok/s,150generatedat42.602tok/s; firstmodel/reasoningTTFT94.822s,visible96.616s. Correctedownedtestguard14GBresidentceiling+2GiBWindowsAvailable reserve; systemwideother-processquotaisstillPhase3work. No completedtestsrepeated. Modelunloaded.

Phase1binarybaselinepreservedascompressedcoremodulefallbackwithSHA256manifestunderphase1-closeout,plusgitcheckpoint0745953. Phase2branchphase2-native-storage retainsoneactivecheckout/build/SDK. Step2.1nativeper-volumecalibrationisnowauthorizedandbeingimplemented; payloadI/O/crypto/restoreatomicityunchangeduntilthatstepisverified. No releaseorlauncher/presetchanges.
