# SSD streaming, RAM limits and long prompts

## Per-model SSD allowance — v0.1.9

The current release has an **80 GB per-model allowance** and an **80 GB per-file ceiling** (each 80,000,000,000 bytes). There is **no aggregate quota shared between models**. Saved setup, history and checkpoint generations for one model count toward that model's allowance; another model does not consume its quota. Model identity and actual token-prefix checks still isolate restore compatibility.

These limits are ceilings, not physical reservations. Admission also preserves **20 GB of free SSD space**. Six 80 GB allowances total 480 GB, so a host with about 297 GB currently free cannot promise that all six can simultaneously fill their allowances. A save can be refused when physical space is insufficient even if that model has unused quota. Existing cache data is not cleaned up or moved as part of this configuration change.

Streaming uses transfers of at most **8 MiB** and budgets up to **192 MiB** for snapshot I/O workspace, separate from the serialized file stored on SSD. Increasing the file ceiling does not require an 80 GB RAM buffer, add model context or guarantee an 80 GB snapshot. The current protected launcher allows up to **10 GB decimal** across runtime-owned processes, preserves a **2,048 MiB** free-RAM floor and stops new model loads at **2,304 MiB** available. Snapshot operations separately require **704 MiB** free before starting and at least 512 MiB after a write. These limits share system RAM with Windows; they do not reserve memory in advance. Eight CPU threads and the model presets remain unchanged. No 80 GB snapshot stress test is claimed.

The older 32 GiB (34.36 GB) directory budget and 12 GB file ceiling below are historical. The installed per-model implementation passed all six rolling-cache sequences and all 30 recorded responses. The separate complex-workflow results and limitations are documented under task adherence; cache success does not establish general agent accuracy.



## Earlier quota descriptions (historical; retained)


Version 0.1.4 saves and restores serialized KV-state files through transfer chunks of at most **8 MiB** (0.0084 GB). The whole snapshot is not retained in a system-RAM payload vector. Token lists, operation descriptors and other staging have separate bounded costs; required additional staging uses SSD space. Temporary staging can require disk space beyond the steady published generations.

Historically, v0.1.4 used a **12 GB** file ceiling (12,000,000,000 bytes) and a shared **34.36 GB** steady owned-cache budget. These were serialized KV-state sizes, rather than raw document/upload allowances or additional model context. Current v0.1.9 limits are the independent 80 GB per-model/per-file ceilings above. Save/restore still checks model/runtime/configuration identity, file integrity, workspace, operating RAM reserve and valid causal token prefixes.

Admission reserves **192 MiB** (0.20 GB) for transfer buffers, bounded descriptors and token envelopes, plus the existing **2.68 GB** free-RAM reserve. It does not require free RAM equal to the snapshot's file size. Deferred transfer descriptors are capped at 32 MiB and token envelopes at 16 MiB; exceeding a metadata limit safely refuses that snapshot. Windows output is flushed periodically, and owned staging uses write-through disk storage with a bounded 1 MiB stream buffer.

The launcher keeps **eight CPU threads** and the existing **6 GiB** owned-system-RAM allowance (**6144 MiB; 6.44 GB**). It supervises a minimum **2 GiB** free-system-RAM reserve (2.15 GB), using an earlier stop threshold. The aggregate includes owned resident memory and GPU allocations in system RAM. Unrelated applications can consume RAM, and sampled monitoring cannot prevent every brief spike. A manual start outside the protected launcher bypasses that supervision.

**The new core/server DLL identities require a one-time fresh cache build for each used prefix.** Integrity and module-identity checks are not bypassed to reuse an older generation.

## Behavior & Limits

- **Separate working history:** the setup snapshot remains independent of a per-model/conversation rolling snapshot captured through the last stable input prompt part, with input-minus-one fallback, including completed tool results. Stable `X-Conversation-Id` or optional metadata IDs provide reliable chat namespaces; identical first-message fallback keys can compete. [Capture boundaries, restarts, compaction and new Q4 results](q4-and-rolling-cache.md).

- **Warm-slot SSD reuse (v0.1.7):** a short live auxiliary prefix no longer prevents a better validated SSD prefix from being considered before decoding the next request. The runtime retains live reuse when it is already as good or better. In the actual GLM UI sequence, a follow-up after title generation restored 36,619 input tokens and prefilled only 11 new tokens. [Exact observations and scope](ui-lifecycle-validation.md).

- **Auxiliary-request retention (v0.1.6):** a smaller setup with a different tool schema cannot overwrite a valid larger committed setup. Its save callback is skipped and the original manifest/payload stay intact. This protects full-tool setup snapshots from small no-tools title requests. It is a retention rule, not independent storage for every possible setup variant; same-schema edits and larger changed-schema setups can still replace the current setup.

- **100k/200k prompt growth:** reuse only a valid matching setup/history prefix; prefill every remaining token. A changed earlier prefix or an unavailable snapshot can require more recomputation than only the latest message.
- **File, per-model quota, physical-space or workspace limit:** skip the refused snapshot, try a smaller eligible prefix or use standard prefill. The complete incoming prompt remains unchanged; the current 80 GB file/model ceilings never silently drop user tokens.
- **Context overflow:** each model's configured context remains a separate limit. Input/output that cannot fit needs the existing context-limit handling; SSD caching does not expand context or introduce cache-driven prompt trimming.
- **Version distinction:** v0.1.3 raised the disk ceiling but still admitted RAM for the whole payload. v0.1.4 bounds file-backed transfers, including secondary payload/staging reads, without retaining a whole-snapshot RAM buffer. Other in-memory restore paths are separate.
- **Evidence:** bounded transfer sizes and source/build records describe implementation limits. They do not establish an 80 GB restore or coherence at 100k/200k tokens. Historical measurements remain unchanged; current measured cache behavior is reported in the 30-response results.

## What happens at 100k or 200k prompt tokens

The actual token boundary matters:

For a text-only example with a 28k-token matching setup, a **100k-token total input** contains **72k new tokens**, while a **200k-token total input** contains **172k new tokens**. Those are token-accounting examples, not newly measured workloads. If the user message itself contains 100k new tokens, all 100k still require prefill in addition to restoring the setup.

| Request | Work performed |
|---|---|
| Matching cached setup, followed by a new 100k-token user prompt | Restore the eligible matching setup, then prefill all 100k new user tokens. |
| Matching cached setup, followed by a new 200k-token user prompt | Restore the eligible matching setup, then prefill all 200k new user tokens. |
| A later request includes unchanged history previously saved as a valid prefix | The matching history may be restored; only its changed/new suffix requires prefill. |
| The best candidate is too large, corrupt, incompatible or lacks workspace | Try another eligible smaller matching snapshot, or process the complete prompt by normal prefill. |
| A newly computed history snapshot would exceed 80 GB, its model's remaining allowance, or the physical-space reserve | Skip that snapshot publication. Keep the valid prior generation and continue the request. |

The file cap does **not** silently truncate the current prompt or shorten a snapshot into an invalid state. Dense-model causal-prefix reuse may deliberately retain only an aligned matching prefix and recompute the remaining dependent tokens. Recurrent/hybrid models require a valid whole saved checkpoint. Both preserve the full incoming prompt's computation.

The new current-turn prompt cannot be assumed cached merely because setup is cached. Formatting, persona, tools, images and earlier edits can alter the matching token boundary. A cache hit is conditional, and SSD restore time depends on the actual serialized bytes and storage speed.

## Context and GPU memory are separate limits

The v0.1.9 six-model Q8 presets request the contexts recorded in the [qualification report](../benchmarks/rx6800xt/q8-qualification.md): 500,000 for the three direct 500K profiles and 262,144 for the other three workload profiles. The separate Msty auto-discovery policy writes per-model limits from the registered/GGUF context and validated model profile. Restored state ultimately resides in the model's configured KV tensors. A large cache file is not a way to keep an arbitrarily large active KV state on SSD instead of allocating GPU memory.

Prompt evaluation runs through the preset's batches and micro-batches; a 100k-token input is not submitted as one 100k-token GPU micro-batch. Context allocation, model/vision memory, attention workspace and output-token space still have their own limits. Cache fallback cannot fix a failed model allocation or make an input exceeding the configured context valid. A context-limit error or the client's own history trimming is separate from the SSD file cap.

## Validation scope

The v0.1.8 per-model implementation passed six cache lifecycle sequences and all 30 timed responses. The v0.1.9 Q8 qualification records separate load/inference and workload checks in its own report. These measurements are not an 80 GB snapshot stress test or a fully populated-context benchmark. Earlier measurements retain their original scope.

Historical v0.1.4 implementation validation passed **24 small admission checks** and **13 streaming reader/writer CPU checks** using an 8,388,645-byte file. The latter verified an 8,388,608-byte maximum transfer, deferred preparation, owned disk staging, cancellation, range rejection, write-denied source pinning and temporary-file cleanup. Those were small implementation checks, not a 12 GB or model-inference benchmark. Current per-model quota/path checks and native response evidence are recorded in the [v0.1.9 release notes](releases/v0.1.9-windows-hip.md) and [Q8 report](../benchmarks/rx6800xt/q8-qualification.md).
