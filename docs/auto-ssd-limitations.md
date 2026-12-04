# Native automatic-SSD scope

The native server implementation is included; the original application integration is not. Presets, standalone runtime source and published measurements do not by themselves reproduce the original one-click application, its persona/skills construction, tool execution, resource guard or update controls.

The portable launcher enables automatic SSD for every preset and generates its own policy using `RDNA2.Cache.ps1` before native startup. It binds the selected model/projector, module facts/hashes, effective preset and scoped environment, without reading Msty configuration. Only the selected preset needs its files configured; inactive policy entries cannot admit another model. Moving the installation or changing bound files regenerates the policy and prevents incompatible snapshot reuse. Do not copy a measured installation's policy.

`MSTY_AUTO_SSD_CACHE_POLICY` is a legacy native environment-variable name, not a dependency on Msty. Manual native integrations can point it at an independently generated valid policy. The normal launcher sets it automatically and clears the disabling override. Cache files default to `D:\Codex\cache\rdna2\<installation-id>`; policies and settings remain in the installation's `user-data` directory. No saved conversation/cache payload is distributed.

The current native policy intentionally retains these restrictions:

- Windows paths canonicalized to the D: drive. This restriction is native code, not an INI placeholder-expansion feature.
- Schema3 and prefix mode `incremental_pre_prompt_v1`.
- Exactly the six aliases in `presets/six-models.json`, with legacy seven-entry admission retained only for compatibility. Unconfigured aliases have inactive entries with no matching model path; the selected alias receives the full valid identity. Other partial sets, duplicate aliases and unknown names are rejected. No additional model preset or performance result is published for the legacy path.
- Identity checks bind model and projector facts, bounded GGUF header hashes, runtime module file facts/hashes, effective runtime configuration and relevant math environment values. Template/tool content is checked through causal token-prefix matching instead of whole-cache invalidation merely because a tool was added.
- At most768MiB per snapshot,32GiB owned cache budget, and2560MiB available-system-RAM reserve in addition to the admitted snapshot size. This reserve is2GiB free plus a512MiB operation allowance. A publication rechecks the reserve after flushing without charging the already-written payload twice.
- Checksum validation before restore, exclusive owned I/O locking and atomic generation publication. Existing manual slot-cache files are outside the owned generation set.

Capture targets are derived server-side from structured chat formatting: complete setup before the first user, current-turn pre-prompt history, the unchanged tool-list tail, and bounded periodic checkpoints. Changed prompts reuse only a validated causal prefix. Recurrent/hybrid models require whole safe checkpoints; dense models may use supported group-aligned causal truncation. Chunked computation still traverses the full available KV context.

`MSTY_AUTO_SSD_CACHE_DISABLED=1` overrides the policy. Without a valid policy, the server falls back to normal prefill. Lower resource use or SSD reuse must be measured in that actual configuration; neither is implied by merely setting the environment variable.

The OpenAI-compatible client supplies its own full system/persona/skills/tool pre-prompt and executes requested tools. The native server automatically derives cache boundaries from that ordinary request: clients do not send trusted cache annotations. No private schemas, persona data, skill identities or conversations are shipped here. A stable prefix is computed once and reused when it matches; new suffix tokens still require computation. Dense caches may retain an aligned common prefix after edits; recurrent/hybrid caches require a safe saved checkpoint. App-agnostic does not mean that differently formatted prompts share identical tokens.

The earlier twelve accepted six-model save/restore cases already used ordinary API requests and the identical packaged native modules. Those results are reused. No new model runs or checks were performed for the portable policy/launcher update, following the user's explicit instruction.
