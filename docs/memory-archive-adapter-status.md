# Memory archive and automatic compaction

[How to use the features: automatic behavior, archive search, exact retrieval, storage and restart examples](memory-quickstart.md).

## Native behavior (introduced in v0.2.0; retained in v0.2.3)

The shared native server handles archive capture, source-linked retrieval, and context compaction for its supported request paths. The optional Msty adapter can supply durable conversation and branch identity; clients without those headers use native transcript-lineage fallback. The browser client uses the same native server. These capabilities were introduced in v0.2.0 and are retained in v0.2.3. Current [model workload measurements](../benchmarks/rx6800xt/all-model-qualification-2026-12-10.md) are separate from the historical lifecycle/compaction evidence below; completed feature checks are not repeated in that sweep.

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

## Runtime behavior without an application adapter

The archive and SSD rolling-cache path live in the native server. For Windows OpenAI-compatible Chat Completions, no Msty process, special conversation header, private cache annotation, or separately installed memory service is required. When identity headers are absent, the server assigns an anonymous transcript lineage and keeps ambiguous branches isolated. The client must resend the message history it expects the model to see; a stateless request that omits prior messages cannot recover omitted conversation content.

On 2026-12-07, a direct HTTP smoke test with only `Content-Type: application/json` seeded an empty cache, stopped the complete server process, and sent a follow-up with the full transcript. The runtime restored 617 of 691 prompt tokens from an SSD rolling snapshot in 146.866 ms; request TTFT was 2.149 s and the model returned the planted ID, path, and caveat exactly. The first request was a cold seed. This demonstrates the app-independent standard endpoint, not every third-party protocol or all model/resource combinations. See the [report](../benchmarks/rx6800xt/client-agnostic-cache-restart-2026-12-07.md) and [machine-readable results](../benchmarks/rx6800xt/client-agnostic-cache-restart-2026-12-07.json).

The cache applies regardless of whether a compatible client sends a stable chat ID: the server can derive an anonymous transcript lineage from the ordinary messages. A client that intentionally sends only the latest message gives the server no prior text to archive or replay; no runtime can restore conversation content it never receives.

See the [v0.2.0 release notes](releases/v0.2.0-windows-hip.md), [full archive/compaction report](../benchmarks/rx6800xt/memory-archive-compaction.md), [integration plan](../RDNA2-Integration-Plan.md), and [application guide](app-integration.md).

## Fresh-reboot follow-up — 2026-12-07

The rebuilt local server passed a streamed rolling-snapshot smoke test at 262,144 context: live follow-up cached 4,996/5,028 prompt tokens; after server restart, SSD restored 5,024/5,106 and exact recall passed. See the [full report, including measured TTFT and save timing](../benchmarks/rx6800xt/rolling-cache-reboot-2026-12-07.md). This is one short single-model test, not an Msty UI or all-model qualification.

Reviewing the complete earlier 262,144-context logs found two SSD restore admissions refused under the available-RAM reserve (39,937-token and 72,933-token requests). Prompt contents were preserved and standard prefill continued, but those are cache-reuse fallbacks; exact free RAM at those instants was not logged. The earlier progress note counted one. The small patched-build smoke did not reproduce them, so long-context zero-fallback behavior remains unverified.

## Multiple over-context documents — 2026-12-07

A separate live test sent two text document parts, each 35,000+ tokens, to a 32,768-token context. Both were chunk-processed and archived; the first answer returned both records exactly, and the post-restart follow-up restored 2,513 of 3,217 prompt tokens and returned both records again. First-response TTFT was 151.549 s because the same model processed three document chunks before answering; restart follow-up TTFT was 3.489 s. A tool-boundary check also compacted a 37,556-token tool result into a prompt that returned the exact planted fields without a context error (3.557 s TTFT). These are focused one-model tests, not an all-model or all-context guarantee. Full measurements and scope limits are in the [report](../benchmarks/rx6800xt/memory-archive-compaction.md#multiple-documents-each-larger-than-context), [document JSON](../benchmarks/rx6800xt/oversized-multidoc-2026-12-07.json), [tool-result JSON](../benchmarks/rx6800xt/oversized-tool-result-2026-12-07.json), and [visual](../benchmarks/rx6800xt/oversized-multidoc-2026-12-07.png).
