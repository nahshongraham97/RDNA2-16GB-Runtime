# SSD streaming, RAM limits and long prompts

Version 0.1.4 saves and restores serialized KV-state files through transfer chunks of at most **8 MiB** (0.0084 GB). The whole snapshot is not retained in a system-RAM payload vector. Token lists, operation descriptors and other staging have separate bounded costs; required additional staging uses SSD space. Temporary staging can require disk space beyond the steady published generations.

The file ceiling is **12 GB** (12,000,000,000 bytes). The steady owned-cache budget is **34.36 GB**. These are serialized KV-state sizes, rather than raw document/upload allowances or additional model context. Save/restore still checks model/runtime/configuration identity, file integrity, workspace, operating RAM reserve and valid causal token prefixes.

Admission reserves **192 MiB** (0.20 GB) for transfer buffers, bounded descriptors and token envelopes, plus the existing **2.68 GB** free-RAM reserve. It does not require free RAM equal to the snapshot's file size. Deferred transfer descriptors are capped at 32 MiB and token envelopes at 16 MiB; exceeding a metadata limit safely refuses that snapshot. Windows output is flushed periodically, and owned staging uses write-through disk storage with a bounded 1 MiB stream buffer.

The launcher keeps **eight CPU threads** and the existing **6 GiB** owned-system-RAM allowance (**6144 MiB; 6.44 GB**). It supervises a minimum **2 GiB** free-system-RAM reserve (2.15 GB), using an earlier stop threshold. The aggregate includes owned resident memory and GPU allocations in system RAM. Unrelated applications can consume RAM, and sampled monitoring cannot prevent every brief spike. A manual start outside the protected launcher bypasses that supervision.

**The new core/server DLL identities require a one-time fresh cache build for each used prefix.** Integrity and module-identity checks are not bypassed to reuse an older generation.

## Behavior & Limits

- **Warm-slot SSD reuse (v0.1.7):** a short live auxiliary prefix no longer prevents a better validated SSD prefix from being considered before decoding the next request. The runtime retains live reuse when it is already as good or better. In the actual GLM UI sequence, a follow-up after title generation restored 36,619 input tokens and prefilled only 11 new tokens. [Exact observations and scope](ui-lifecycle-validation.md).

- **Auxiliary-request retention (v0.1.6):** a smaller setup with a different tool schema cannot overwrite a valid larger committed setup. Its save callback is skipped and the original manifest/payload stay intact. This protects full-tool setup snapshots from small no-tools title requests. It is a retention rule, not independent storage for every possible setup variant; same-schema edits and larger changed-schema setups can still replace the current setup.

- **100k/200k prompt growth:** reuse only a valid matching setup/history prefix; prefill every remaining token. A changed earlier prefix or an unavailable snapshot can require more recomputation than only the latest message.
- **File or workspace limit:** skip the refused snapshot, try a smaller eligible prefix or use standard prefill. The complete incoming prompt remains unchanged; the 12 GB file cap never silently drops user tokens.
- **Context overflow:** the configured 750k context remains a separate limit. Input/output that cannot fit needs the existing context-limit handling; SSD caching does not expand context or introduce cache-driven prompt trimming.
- **Version distinction:** v0.1.3 raised the disk ceiling but still admitted RAM for the whole payload. v0.1.4 bounds file-backed transfers, including secondary payload/staging reads, without retaining a whole-snapshot RAM buffer. Other in-memory restore paths are separate.
- **Evidence:** bounded transfer sizes and source/build records describe implementation limits. They are not a measured 12 GB restore, a measured peak-memory claim or proof of coherence at 100k/200k tokens. Historical benchmarks remain unchanged.

## What happens at 100k or 200k prompt tokens

The actual token boundary matters:

For a text-only example with a 28k-token matching setup, a **100k-token total input** contains **72k new tokens**, while a **200k-token total input** contains **172k new tokens**. Those are token-accounting examples, not newly measured workloads. If the user message itself contains 100k new tokens, all 100k still require prefill in addition to restoring the setup.

| Request | Work performed |
|---|---|
| Matching cached setup, followed by a new 100k-token user prompt | Restore the eligible matching setup, then prefill all 100k new user tokens. |
| Matching cached setup, followed by a new 200k-token user prompt | Restore the eligible matching setup, then prefill all 200k new user tokens. |
| A later request includes unchanged history previously saved as a valid prefix | The matching history may be restored; only its changed/new suffix requires prefill. |
| The best candidate is too large, corrupt, incompatible or lacks workspace | Try another eligible smaller matching snapshot, or process the complete prompt by normal prefill. |
| A newly computed history snapshot would exceed 12 GB | Skip that snapshot publication. Keep the valid prior generation and continue the request. |

The file cap does **not** silently truncate the current prompt or shorten a snapshot into an invalid state. Dense-model causal-prefix reuse may deliberately retain only an aligned matching prefix and recompute the remaining dependent tokens. Recurrent/hybrid models require a valid whole saved checkpoint. Both preserve the full incoming prompt's computation.

The new current-turn prompt cannot be assumed cached merely because setup is cached. Formatting, persona, tools, images and earlier edits can alter the matching token boundary. A cache hit is conditional, and SSD restore time depends on the actual serialized bytes and storage speed.

## Context and GPU memory are separate limits

The presets still request **750,000 context tokens**, with **750,080 allocated**. Restored state ultimately resides in the model's configured KV tensors. A large cache file is not a way to keep an arbitrarily large active KV state on SSD instead of allocating GPU memory.

Prompt evaluation runs through the preset's batches and micro-batches; a 100k-token input is not submitted as one 100k-token GPU micro-batch. Context allocation, model/vision memory, attention workspace and output-token space still have their own limits. Cache fallback cannot fix a failed model allocation or make an input exceeding the configured context valid. A context-limit error or the client's own history trimming is separate from the SSD file cap.

## Validation scope

No full 12 GB snapshot stress test, model rerun, new speed measurement or new 100k/200k coherence result is claimed for this update. The published six-model metrics remain the earlier measured observations. The current source/build receipts describe the implementation and binaries, rather than extending those historical measurements.

The implementation passed **24 small admission checks** and **13 actual streaming reader/writer CPU checks** using an 8,388,645-byte file. The latter verified an 8,388,608-byte maximum transfer, deferred preparation, owned disk staging, cancellation, range rejection, write-denied source pinning and temporary-file cleanup. This is small implementation validation, not a 12 GB or model-inference benchmark.
