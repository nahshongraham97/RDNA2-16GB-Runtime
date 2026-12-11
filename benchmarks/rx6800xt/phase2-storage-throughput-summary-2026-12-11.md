# Phase 2 SSD throughput summary

**Phase 2 remains open. Release is on hold. The strict 95% all-size, all-sample throughput gate is not passed; no all-18 pass is claimed.**

![Phase 2 SSD throughput summary](phase2-storage-throughput-summary-2026-12-11.png)

## CPU native 3.2 GB state I/O

| Direction | Native samples (MB/s) | Native median | Matched raw samples (MB/s) | Raw maximum | Median / raw maximum |
| --- | --- | ---: | --- | ---: | ---: |
| Save | 2765.10, 2705.64, 2769.49 | 2765.10 | 2848.00, 2557.05, 2501.86 | 2848.00 | 97.1% |
| Restore | 3055.38, 3053.32, 3052.23 | 3053.32 | 3145.75, 2059.91, 3195.58 | 3195.58 | 95.5% |

The native and matched raw samples use the large framed state (3,214,598,144 physical bytes). The native diagnostic used 2 MiB integrity chunks; it does not measure the production 8 MiB default. Ratios above use the matched raw maximum as the conservative denominator. These three CPU round trips passed exact readback for this size class only; they do not qualify every size and sample under the 95% gate.

## Current 769 MB read-only raw baseline

| Metric | Result |
| --- | ---: |
| Physical bytes / snapshot content root | 769,048,576 / `594cc9aa7cfac4eae13ef6e8504656ac8d40ddea9c125c71dc8fb5e967992f15` |
| DiskSpd read samples | 3141.55, 3160.76, 3176.73, 3174.04, 3172.29 MB/s |
| Median / minimum / maximum | 3172.29 / 3141.55 / 3176.73 MB/s |
| Geometry | 1 MiB I/O, queue depth 8, 1 worker, 5 × 3 s |
| Flags | Unbuffered; software-cache bypass |
| File extents | 10 (complete read-only metadata) |
| N5 restore median / current raw median | 67.4% |

The DiskSpd target has the same content root and size as the pinned N5 restore snapshot, but a different physical-generation pathname. This read-only finite-duration baseline is not a single-pass restore or disk-cold measurement; the ratio is a comparison, not a full-matrix gate pass. The earlier physical generation measured 2,675.27 MB/s median across five runs and had 44 extents; it remains a historical result and is not the current denominator.

## Integrated GPU restore cohorts (769 MB)

The historical one-pair result was 2599.06 MB/s save and 1410.86 MB/s restore. Three later restore cohorts are shown separately against the current same-content-root raw median (3172.29 MB/s).

| Cohort | Diagnostics | N | Median MB/s | Min–max MB/s | Median / current raw median |
| --- | --- | ---: | ---: | ---: | ---: |
| Earlier ad602 restore | On | 5 | 2137.62 | 1930.17–2153.46 | 67.4% |
| Retained 2a74 debug restore | On | 5 | 2219.90 | 1936.36–2231.06 | 70.0% |
| Retained 2a74 production restore | Off | 5 | 1943.99 | 1725.36–2195.76 | 61.3% |

All cohorts restored 769,048,576 physical bytes with successful 48 MiB staging pinning. The ad602 result is retained for history; the production cohort is the no-diagnostics runtime path. The retained debug and production cohorts share build SHA `cb82447e9d760223cbe724b3799badf7416f5b2e867af64f8283bd3680a69c5c`, but are not a controlled pin-on/pin-off comparison and do not qualify a speedup. The production cohort’s operation median was 395.603 ms, with 381.5248 ms median read I/O and 84.1480 ms median copy wall; its stage instrumentation was disabled, so do not infer stage attribution.

Production reported 155 prefetch-no-slot events and zero demanded slot-wait events per restore, with 72,785,920 reread bytes per restore. These counters describe different conditions; they do not prove ring starvation. Instrumented traces ran raw-read and hash-only controls before restore and may have primed data. OS cache was uncontrolled. No disk-cold, PCIe ceiling, bottleneck, or pinning-causality claim is made.

## Rejected 78e294 runtime candidate

The candidate is rejected as a runtime regression, not a model failure. Preferred rolling KV preparation failed, setup restored 32,037 tokens, and a second rolling restore reached 32,044; the request then produced no SSE delta for about 180 seconds. The incomplete HTTP 200 request was stopped by root-owned PID 8800. CPU unit checks passed 3/3. This run has no throughput result and is excluded from the chart and qualification data; investigation of the small view-reclaim source change continues.

## Phase 2 status

Phase 2 remains open and release is on hold until the required throughput gate is resolved. An earlier small-payload waiver decision has been superseded. No sustained SLC/thermal result or loaded-model inference rate is claimed.

[PNG](phase2-storage-throughput-summary-2026-12-11.png) | [SVG](phase2-storage-throughput-summary-2026-12-11.svg) | [Data and source hashes](phase2-storage-throughput-summary-2026-12-11.json)

Evidence inputs are listed with SHA-256 provenance in the JSON; source receipts remain unmodified.
