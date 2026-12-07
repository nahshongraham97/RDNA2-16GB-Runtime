# Memory archive and automatic compaction

## v0.2.0 release status

The shared native server handles archive capture, source-linked retrieval, and context compaction for its supported request paths. Msty supplies durable conversation and branch identity through the included adapter; the bundled browser UI uses the same native archive endpoints. These capabilities ship in the v0.2.0 Windows HIP package.

The archive stores original conversation events, tool calls/results, and document sources. The active prompt is a bounded projection with the stable setup prefix, structured working state, recent conversation, and retrieved evidence. Compaction is triggered at 85% of allocated context or when the output allowance requires it, and runs at safe request/tool/document boundaries. Long documents are handled as ordered chunks. Partial assistant output is retained when a response is stopped, and auxiliary title prompts do not overwrite the conversation's setup or rolling snapshot.

Compaction changes the prompt projection. Saved state is reused through the longest compatible prefix/checkpoint; the changed suffix is evaluated again and a new rolling snapshot is captured. The feature preserves original evidence in the archive so it can be retrieved by source ID after repeated compaction. It does not claim zero prefill for rewritten text or unlimited verbatim detail inside a finite context window.

## Recorded long-context run

The owner reports a pass for repeated compaction, long-turn completion, process restart, SSD restoration, and exact fact recall at 262,144 allocated context. Numeric values from the supplied run record are published in [the report](../benchmarks/rx6800xt/memory-archive-compaction.md) and its [JSON source](../benchmarks/rx6800xt/memory-archive-compaction.json).

| Check | Recorded outcome |
| :--- | :--- |
| Model and device | `Qwen3.8-9B-distill-heretic_nvfp4_q8_0.gguf`, AMD RX 6800 XT (`ROCm0`) |
| Allocated context | 262,144 tokens |
| Compaction | Repeated 85% threshold compaction; owner-reported pass |
| Post-restart state | SSD restore; owner-reported pass |
| Exact recall | `ZETA-9918`; `C:\plant\valves_262k.json`; `+/-0.4 bar cold drift` |
| Reported intermediate admission | One available-RAM-reserve fallback to standard prefill; previous snapshot and input preserved |

The last item is retained from the supplied progress log. It is not described as an SSD feature disable. A zero-fallback rate is not claimed. TTFT and peak-memory values for this run were not supplied.

## Storage and identity

- Cache snapshots are partitioned by model identity and use the configured independent per-model allowance (80 GB in the release preset policy).
- Profile, conversation, and branch IDs prevent unrelated chats from sharing archived history.
- Original source payloads remain available for exact retrieval; summaries and working-state notes point back to archived source IDs.
- The full v0.1.9 Q8 qualification and earlier cache/TTFT measurements remain historical, unchanged records.

See the [v0.2.0 release notes](releases/v0.2.0-windows-hip.md), [full archive/compaction report](../benchmarks/rx6800xt/memory-archive-compaction.md), [integration plan](../RDNA2-Integration-Plan.md), and [application guide](app-integration.md).
