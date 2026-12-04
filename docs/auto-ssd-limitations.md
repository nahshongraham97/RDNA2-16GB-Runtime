# Native automatic-SSD scope

The native server implementation is included; the original application integration is not. Presets, standalone runtime source and published measurements do not by themselves reproduce the original one-click application, its persona/skills construction, tool execution, resource guard or update controls.

Automatic SSD is opt-in through `MSTY_AUTO_SSD_CACHE_POLICY`. No portable identity-policy generator is included in this export. Do not copy a policy from a measured installation: its file paths, timestamps, model headers, runtime hashes and fingerprints are installation-specific. Rebuilding any bound module requires a policy generated from the new files and a reviewed compatibility decision before reusing old snapshots.

The current native policy intentionally retains these restrictions:

- Windows paths canonicalized to the D: drive. This restriction is native code, not an INI placeholder-expansion feature.
- Schema3 and prefix mode `incremental_pre_prompt_v1`.
- Exactly the six aliases in `presets/six-models.json`, with legacy seven-entry admission retained only for compatibility. Other partial sets, duplicate aliases and unknown names are rejected. No additional model preset or performance result is published for the legacy path.
- Identity checks bind model and projector facts, bounded GGUF header hashes, runtime module file facts/hashes, effective runtime configuration and relevant math environment values. Template/tool content is checked through causal token-prefix matching instead of whole-cache invalidation merely because a tool was added.
- At most768MiB per snapshot,32GiB owned cache budget, and2560MiB available-system-RAM reserve in addition to the admitted snapshot size. This reserve is2GiB free plus a512MiB operation allowance. A publication rechecks the reserve after flushing without charging the already-written payload twice.
- Checksum validation before restore, exclusive owned I/O locking and atomic generation publication. Existing manual slot-cache files are outside the owned generation set.

Capture targets are derived server-side from structured chat formatting: complete setup before the first user, current-turn pre-prompt history, the unchanged tool-list tail, and bounded periodic checkpoints. Changed prompts reuse only a validated causal prefix. Recurrent/hybrid models require whole safe checkpoints; dense models may use supported group-aligned causal truncation. Chunked computation still traverses the full available KV context.

`MSTY_AUTO_SSD_CACHE_DISABLED=1` overrides the policy. Without a valid policy, the server falls back to normal prefill. Lower resource use or SSD reuse must be measured in that actual configuration; neither is implied by merely setting the environment variable.

The OpenAI-compatible client must supply its own full system/persona/skills/tool pre-prompt and execute requested tools. No private schemas, persona data, skill identities or conversations are shipped here. The provided render helper only substitutes model/projector/template paths; it does **not** create or weaken an SSD identity policy.
