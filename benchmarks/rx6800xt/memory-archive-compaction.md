# Memory archive and 262,144-context compaction

![Memory archive and 262,144-context compaction report](memory-archive-compaction.png)

This report records the supplied long-context run for `Qwen3.8-9B-distill-heretic_nvfp4_q8_0.gguf` on the RX 6800 XT. The owner reports that repeated compaction, long-turn completion, post-restart SSD restore, and exact planted-fact recall all passed. The report uses the measured values present in the run record; it does not infer missing TTFT, peak-memory, or final-turn throughput values.

## Run configuration and recall check

| Item | Recorded value |
| :--- | :--- |
| Device | AMD Radeon RX 6800 XT (`ROCm0`) |
| Model | `Qwen3.8-9B-distill-heretic_nvfp4_q8_0.gguf` |
| Allocated context | 262,144 tokens |
| Compaction trigger | 85% of allocated context, at safe request boundaries |
| First prompt | 27,730 newly processed tokens; initial cache creation |
| Final recall | `ZETA-9918`; `C:\plant\valves_262k.json`; `+/-0.4 bar cold drift` |
| Owner-reported checks | Repeated compaction, long-turn completion, restart restore, exact fact recall: pass |

## Recorded cache and compaction metrics

| Stage | Event | Cached/restored or captured tokens | New tokens | Time / throughput | Snapshot size |
| :--- | :--- | ---: | ---: | :--- | ---: |
| Turn 2 | Setup restore | 190 | — | 54.6 ms | — |
| Turn 2 | Turn checkpoint saved | 26,663 | — | 1.19 s | — |
| Turn 2 | Rolling snapshot saved | 99,417 | — | 3.54 s | approx. 1.94 GB |
| Turn 3 | SSD turn checkpoint restore | 26,663 | 144,305 | 439.7 ms; 320.9 tok/s prefill | — |
| Turn 3 | Rolling snapshot saved | 170,959 | — | 6.06 s | approx. 3.24 GB |
| Turn 4 | Compacted request and setup restore | 190 setup tokens | 39,739 | 51.1 ms restore; 85.87 s prefill; 462.77 tok/s | 39,929 requested tokens |
| Following cycle | Compacted request and setup restore | 190 setup tokens | — | 53.7 ms restore | 32,882 requested tokens |
| Later long turn | SSD turn checkpoint restore | 98,213 | 74,193 | 1.488 s restore | 1.765 GB |
| Later long turn | Rolling snapshot saved | 172,397 | — | 6.435 s | approx. 3.322 GB |
| Later compaction cycle | Rolling snapshot saved | 76,246 | — | 2.808 s | approx. 1.540 GB |

The historical progress record also reports a 39,937-token compacted projection and subsequent 32,890- and 76,255-token requests. These are request sizes, not additional cache-hit measurements.

## Reading these results

- The initial 27,730-token prompt was a cold cache creation. Subsequent exact setup and turn checkpoints restored from SSD as listed.
- Compaction changes the active chat projection. The unchanged setup prefix and valid checkpoints can be restored; tokens in a changed suffix must be evaluated again.
- The run record includes one intermediate available-RAM-reserve fallback to normal prefill. The prompt and previous snapshot were preserved. The owner reports the final workflow passed, but a zero-fallback rate is not claimed here.
- TTFT and peak-memory values for this 262,144-context run were not supplied and are not estimated.

The original v0.1.9 six-model Q8 load/inference table and all historical cache/TTFT metrics remain in the [README](../../README.md) and the [Q8 qualification report](q8-qualification.md).
