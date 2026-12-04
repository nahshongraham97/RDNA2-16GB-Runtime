# Native automatic-SSD scope

The project is for **compatible 16 GB RDNA 2 GPUs**, with published results **benchmarked on the RX 6800 XT**. Automatic SSD persistence is not tied to that GPU's model name. The current `gfx1030` package targets the RX 6800 / 6800 XT / 6900 XT / 6950 XT architecture; other architectures require matching runtime/kernel/library support.

The native server implementation is included; the original application integration is not. Presets, standalone runtime source and published measurements do not by themselves reproduce the original one-click application, its persona/skills construction, tool execution, resource guard or update controls.

The v0.1.4 portable launcher enables automatic SSD for every preset and generates its own policy using `RDNA2.Cache.ps1` before native startup. It binds the selected model/projector, module facts/hashes, effective preset and scoped environment, without reading Msty configuration. The package, model and projector may be on any Windows drive. Only the selected preset needs its files configured; inactive policy entries cannot admit another model. Moving the installation or changing bound files regenerates the policy and prevents incompatible snapshot reuse. Do not copy a measured installation's policy.

`MSTY_AUTO_SSD_CACHE_POLICY` is a legacy native environment-variable name, not a dependency on Msty. Manual native integrations can point it at an independently generated valid policy. The normal launcher sets it automatically and clears the disabling override. Cache, policy and settings storage is chosen automatically in writable user data beside the installation; when that location is not writable, the launcher uses a per-user LocalAppData fallback. There is no fixed-drive requirement or manual cache command. No saved conversation/cache payload is distributed.

The current native policy intentionally retains these restrictions:

- Canonical Windows file identities, without a fixed-drive restriction. Version 0.1.2 removes the earlier native path guard; the installation, models and projectors may be on any Windows drive.
- Schema3 and prefix mode `incremental_pre_prompt_v1`.
- Exactly the six aliases in `presets/six-models.json`, with legacy seven-entry admission retained only for compatibility. Unconfigured aliases have inactive entries with no matching model path; the selected alias receives the full valid identity. Other partial sets, duplicate aliases and unknown names are rejected. No additional model preset or performance result is published for the legacy path.
- Identity checks bind model and projector facts, bounded GGUF header hashes, runtime module file facts/hashes, effective runtime configuration and relevant math environment values. Template/tool content is checked through causal token-prefix matching instead of whole-cache invalidation merely because a tool was added.
- At most **12 GB per KV-state snapshot** (12,000,000,000 bytes) and **34.36 GB** steady owned-cache capacity (34,359,738,368 bytes). Transfer chunks are at most **8 MiB**; token/operation metadata and temporary staging have additional bounded costs. The operating RAM reserve applies beyond admitted workspace instead of beyond the whole file. The launcher retains eight threads, the existing 6144 MiB owned-RAM ceiling (6 GiB; 6.44 GB), and a 2 GiB free-system-RAM target.
- This is a serialized KV-state file limit, not a raw document/upload limit or extra context capacity. Code and documents must first be ingested by the client and fit the model's token/context budget. The recorded six-model measurements used the earlier 0.81 GB ceiling; a full 12 GB snapshot has not been benchmarked.
- Checksum validation before restore, exclusive owned I/O locking and atomic generation publication. Existing manual slot-cache files are outside the owned generation set.

Capture targets are derived server-side from structured chat formatting: complete setup before the first user, current-turn pre-prompt history, the unchanged tool-list tail, and bounded periodic checkpoints. Changed prompts reuse only a validated causal prefix. Recurrent/hybrid models require whole safe checkpoints; dense models may use supported group-aligned causal truncation. Chunked computation still traverses the full available KV context.

`MSTY_AUTO_SSD_CACHE_DISABLED=1` overrides the policy. Without a valid policy, the server falls back to normal prefill. Lower resource use or SSD reuse must be measured in that actual configuration; neither is implied by merely setting the environment variable.

The OpenAI-compatible client supplies its own full system/persona/skills/tool pre-prompt and executes requested tools. The native server automatically derives cache boundaries from that ordinary request: clients do not send trusted cache annotations. No private schemas, persona data, skill identities or conversations are shipped here. A stable prefix is computed once and reused when it matches; new suffix tokens still require computation. Dense caches may retain an aligned common prefix after edits; recurrent/hybrid caches require a safe saved checkpoint. App-agnostic does not mean that differently formatted prompts share identical tokens.

Historically, v0.1.3 raised the file ceiling to 12 GB while retaining a whole-payload RAM requirement. Version 0.1.4 removes that whole-payload requirement through bounded streaming. A large snapshot no longer requires an equally large host payload buffer. Workspace, integrity, context and disk budgets still apply; allocation or I/O failure does not make the runtime truncate the incoming prompt. [100k/200k prompt behavior](ssd-streaming.md).

**Core/server DLL identities change in v0.1.4, requiring a one-time fresh cache build for each used prefix.** Older payload identity checks are not bypassed.

The earlier twelve accepted six-model save/restore cases used ordinary API requests and remain historical evidence. Version 0.1.4 changes the core/server DLLs while retaining HIP/common libraries. No new model benchmark or full 12 GB stress test is claimed. Cache identities still bind the current modules, and payload integrity checks remain enforced.
