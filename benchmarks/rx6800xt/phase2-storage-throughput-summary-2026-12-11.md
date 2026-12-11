# Phase 2 SSD throughput measurements

**Phase 2 OPEN. Release held. No waiver; the strict 95% gate is not passed.**

## Current clean candidate

Model: Qwen4-35B-A3B-10GB-REAP25-UD-Q4_K_XL.gguf with Qwen4-35B-A3B-ngram-table-IQ4_NL.gguf_file; existing-weight exception, Q8 K/V, DIO and lazy PLE. Device ROCm0 is the RX 6800 XT (HIP_VISIBLE_DEVICES=0). This is a READY restore component, not another complex-agent test.

Source 473a869e6fe81c10b3bef4bb198fb5d0fc3c69b8, native build b14420, server SHA-256 6279b58b9090bb76db56ad21b577e33a02935e24f4f92d2c448355233952a0dd. Qwen4 uses its saved 500K context, Q8 K/V, batch 512, micro-batch 64, eight threads, temperature 0.4 and 32,768 maximum output. The READY request includes the full 134-tool/persona/skills setup. Installed apps, launchers, presets and app cache are unchanged.

Five production restart restores all returned READY with 32,044 SSD-cached tokens and four reprocessed tokens. Median **2.887 GB/s**, minimum **2.819**, maximum **2.893**; median **266.393 ms** for **769,056,768 bytes**. Independent raw N=5 at the same size, volume and 1 MiB/QD8 measured **3.200 GB/s median**. Restore reaches **90.224%**; the 95% target is **3.040 GB/s**.

![Measured storage throughput](phase2-storage-throughput-summary-2026-12-11.png)

[SVG](phase2-storage-throughput-summary-2026-12-11.svg) | [Full data, hashes and prior cohorts](phase2-storage-throughput-summary-2026-12-11.json)

## Production cohorts

| Source | Read block / QD | Snapshot bytes | N | Restore median / min / max MB/s | Own raw median MB/s | Restore / raw |
| --- | --- | ---: | ---: | --- | ---: | ---: |
| 2d469b505 | 256 KiB / 8 | 769048576 | 5 | 2085.91 / 1983.22 / 2213.26 | 2718.35 | 76.73% |
| 2a13bb73c | 256 KiB / 8 | 769048576 | 5 | 2410.63 / 2395.51 / 2414.06 | 3207.86 | 75.15% |
| 473a869e6 | 1024 KiB / 8 | 769056768 | 5 | 2886.93 / 2818.91 / 2892.76 | 3199.72 | 90.22% |

Each raw run uses the same logical content/root but a later physical generation after normal rolling replacement. File identities and before/after checks are in JSON. Do not exchange denominators between cohorts or infer a causal per-patch gain. Raw tests are steady three-second unbuffered reads, not a finite single-pass or proven disk-cold restore.

## Changes and measured queue behavior

- Retain already authenticated checkpoint descriptors with the selected pinned source generation, avoiding a second sparse scan. Payload materialization and final verification stay enabled.
- Refill one sequential tail leaf immediately after its complete consumer returns. Partial leaves, scalar metadata, failed and aborted consumers do not advance read-ahead.
- Newly written automatic snapshots use 2 MiB authenticated leaves with the existing 48 MiB ring (24 slots), reducing sparse metadata amplification. The format still supports 8 MiB snapshots, subject to runtime/model identity validation.
- Across current N=5, extra reads are 11,968,512 bytes; queue-empty intervals are 13.1–14.0 ms. Slot waits and prefetch refusals are zero. All five registered 48 MiB of HIP staging without fallback.
- The 192 MiB shared workspace, authentication, transactional publication and final durability flush remain enabled. No OS security or filesystem protections were disabled.

Four focused stream/integrity/restore-capability/checkpoint tests passed for the refill/descriptor change; the automatic publisher transaction test passed after the 2 MiB change. These are separate from the earlier completed model workload sweep.

## Separated stage control (same build, N=1)

The trace has 3,564 events and zero drops. Raw-only phase: 282.093 ms; read+hash phase: 260.759 ms; full restore phase: 278.760 ms; candidate discovery: 18.331 ms; cleanup: 2.516 ms. Diagnostic operation time was 298.253 ms excluding its preceding controls. The inclusive log time also contains controls and is not comparable to production wall time.

Full restore interval unions: read **264.143 ms**, hash **259.121 ms**, consumer copy **101.671 ms**. These overlap and must not be added. Copy includes CPU checkpoint copies and synchronous tensor-set callbacks; it is not isolated PCIe DMA time. The diagnostic reopens/primes input and does not substitute for production N=5 or establish a hardware ceiling.

## Earlier component evidence and exclusions

The CPU-only 3.2 GB fixture used 2 MiB leaves and three-run medians: save 2,765.10 MB/s (97.09% of its matched raw maximum), restore 3,053.32 MB/s (95.55%). This one large component row does not qualify the full all-size integrated runtime.

Earlier integrated observations remain in the full JSON: historical N=1 restore 1,410.86 MB/s; ad602 diagnostic N=5 median 2,137.62; 2a74 debug N=5 2,219.90; 2a74 production N=5 1,943.99. Diagnostic controls reopen/prime input, so their bars are separate from production. The exploratory 1.83 GB/s N=1 is excluded from all N=5 statistics. The rejected 78e294 runtime attempt is preserved as an unqualified failure, not a model failure or throughput bar.

## Remaining Part 2 criteria

Current restore is below 95%, the all-size save/restore matrix remains unpassed, and the small-file <=2 ms overhead criterion is not established. Another drive type is unavailable. There is no owner waiver, no Phase 5 deferral, no hardware-ceiling claim, and no Phase 3 or release transition. Raw XML, per-run requests, stage events, resource logs, archive evidence and all build hashes remain preserved locally; public JSON contains only summarized measurements and provenance.
