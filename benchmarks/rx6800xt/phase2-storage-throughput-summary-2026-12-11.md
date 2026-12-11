# Phase 2 SSD throughput summary

**Owner-accepted Phase 2 closure includes a small-payload percentage waiver. The strict 95% all-size, all-sample gate is not passed or proven. No all-18 pass is claimed.**

![Phase 2 SSD throughput summary](phase2-storage-throughput-summary-2026-12-11.png)

## CPU native 3.2 GB state I/O

| Direction | Native samples (MB/s) | Native median | Matched raw samples (MB/s) | Raw maximum | Median / raw maximum |
| --- | --- | ---: | --- | ---: | ---: |
| Save | 2765.10, 2705.64, 2769.49 | 2765.10 | 2848.00, 2557.05, 2501.86 | 2848.00 | 97.1% |
| Restore | 3055.38, 3053.32, 3052.23 | 3053.32 | 3145.75, 2059.91, 3195.58 | 3195.58 | 95.5% |

The native and raw samples use the large framed state (3,214,598,144 physical bytes). The native diagnostic used 2 MiB integrity chunks; it does not measure the production 8 MiB default. Ratios above use the matched raw maximum as the conservative denominator. All three native round trips in this size class passed exact readback; this does not qualify every size and sample under the 95% gate.

## Exact 769 MB read-only raw baseline

| Metric | Result |
| --- | ---: |
| Exact snapshot size | 769,048,576 bytes |
| DiskSpd read samples | 2654.30, 2668.98, 2678.22, 2675.27, 2680.31 MB/s |
| Median / minimum / maximum | 2675.27 / 2654.30 / 2680.31 MB/s |
| Geometry | 1 MiB I/O, queue depth 8, 1 worker, 5 × 3 s |
| Flags | Unbuffered; software-cache bypass |
| File extents | 44 (complete read-only extent query) |

This read-only finite-duration DiskSpd run targets the exact same 769,048,576-byte snapshot as the historical integrated GPU observation. It is not a single-pass restore measurement, not a save/write denominator, and does not establish disk-cold performance.

## Integrated GPU historical observation

One historical rolling-state pair measured 2599.06 MB/s save and 1410.86 MB/s restore for 769,048,576 physical bytes. The restore recorded 484.87 ms read I/O (808,280,064 bytes read, including 39,231,488 reread bytes), 99.65 ms consumer-copy wall, 21.61 ms deserialize, 1.80 ms setup, 0 ms hash wait, and unrecorded hash CPU time. These stages overlap; do not sum them. `copy_ms` covers the reader consumer callback, including backend tensor-set calls; it is not isolated PCIe transfer time. This was not a repeated matched raw matrix and does not measure the PCIe ceiling or identify a PCIe bottleneck.

## Owner acceptance and limits

- The owner accepted closure with a small-payload percentage waiver. This is an administrative waiver, not a measured pass.
- A 2 ms fixed-overhead allowance is illustrative and unverified; no receipt proves a fixed 2 ms overhead.
- The strict full-size/full-sample 95% matrix remains unpassed. The CPU diagnostic is not loaded-model inference.
- No sustained SLC/thermal result or PCIe bottleneck attribution is claimed.
- The isolated 8 MiB HIP host-registration capability probe passed; the 48 MiB runtime pinned path remains in integration without speed qualification.

[PNG](phase2-storage-throughput-summary-2026-12-11.png) | [SVG](phase2-storage-throughput-summary-2026-12-11.svg) | [Data and source hashes](phase2-storage-throughput-summary-2026-12-11.json)

Evidence inputs are listed with SHA-256 provenance in the JSON. Native CPU and matched raw rate data are preserved there by run reference; no receipt was edited.
