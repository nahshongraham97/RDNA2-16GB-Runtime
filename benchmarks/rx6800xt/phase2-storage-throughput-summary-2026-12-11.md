# Phase 2 SSD throughput summary

**Phase 2 remains open. Release is on hold. The strict 95% all-size, all-sample throughput gate is not passed; no all-18 pass is claimed.**

![Phase 2 SSD throughput summary](phase2-storage-throughput-summary-2026-12-11.png)

## CPU native 3.2 GB state I/O

| Direction | Native samples (MB/s) | Native median | Matched raw samples (MB/s) | Raw maximum | Median / raw maximum |
| --- | --- | ---: | --- | ---: | ---: |
| Save | 2765.10, 2705.64, 2769.49 | 2765.10 | 2848.00, 2557.05, 2501.86 | 2848.00 | 97.1% |
| Restore | 3055.38, 3053.32, 3052.23 | 3053.32 | 3145.75, 2059.91, 3195.58 | 3195.58 | 95.5% |

The native and matched raw samples use the large framed state (3,214,598,144 physical bytes). The native diagnostic used 2 MiB integrity chunks; it does not measure the production 8 MiB default. Ratios above use the matched raw maximum as the conservative denominator. These three CPU round trips passed exact readback for this size class only; they do not qualify every size and sample under the 95% gate.

## Exact 769 MB read-only raw baseline

| Metric | Result |
| --- | ---: |
| Exact snapshot size | 769,048,576 bytes |
| DiskSpd read samples | 2654.30, 2668.98, 2678.22, 2675.27, 2680.31 MB/s |
| Median / minimum / maximum | 2675.27 / 2654.30 / 2680.31 MB/s |
| Geometry | 1 MiB I/O, queue depth 8, 1 worker, 5 × 3 s |
| Flags | Unbuffered; software-cache bypass |
| File extents | 44 (complete read-only extent query) |

This finite-duration DiskSpd run is read-only. It is not a save/write denominator, single-pass restore measurement, or disk-cold qualification.

## Integrated GPU observations (769 MB)

The historical one-pair result was 2599.06 MB/s save and 1410.86 MB/s restore. A separate five-sample pinned restore campaign completed verified READY requests for 769,048,576 physical bytes across five fresh server processes. All restores had the same Merkle content root (594cc9aa7cfac4eae13ef6e8504656ac8d40ddea9c125c71dc8fb5e967992f15) though their blob file paths differed.

| End-to-end restore | N | Median | Minimum | Maximum |
| --- | ---: | ---: | ---: | ---: |
| Pinned 48 MiB staging ring (MB/s) | 5 | **2137.62** | 1930.17 | 2153.46 |

All five registered the 48 MiB staging ring; pin-time median was 2.2188 ms. Read-I/O median was 293.2995 ms, consumer-copy median 84.2276 ms, and internal reader-total median 303.0725 ms. The end-to-end restore rate uses the full operation timer; these internal stages overlap and should not be summed. Each restore read 808,280,064 bytes, including 39,231,488 reread bytes.

Each trace ran raw-read and hash-only controls before restore (median 240.03 ms and 241.76 ms); they may have primed file data or metadata. OS page-cache state was uncontrolled. All five reported zero demanded slot-wait events; that does not prove ring starvation. No pin-off matched control was run, so this result does not isolate pinning's causal effect. The read-only DiskSpd rate is not a restore denominator, and no PCIe ceiling or bottleneck is established.

## Phase 2 status

Phase 2 remains open and release is on hold until the required throughput gate is resolved. An earlier small-payload waiver decision has been superseded. No sustained SLC/thermal result or loaded-model inference rate is claimed.

[PNG](phase2-storage-throughput-summary-2026-12-11.png) | [SVG](phase2-storage-throughput-summary-2026-12-11.svg) | [Data and source hashes](phase2-storage-throughput-summary-2026-12-11.json)

Evidence inputs are listed with SHA-256 provenance in the JSON; source receipts remain unmodified.
