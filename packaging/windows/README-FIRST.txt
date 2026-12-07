RDNA2 Windows 16 GB v0.2.0 release

For compatible 16 GB RDNA 2 GPUs; benchmarked on the RX 6800 XT.
This gfx1030 package targets the RX 6800 / 6800 XT / 6900 XT / 6950 XT
architecture. The recorded performance numbers belong to the benchmark host.

AUTOMATIC SSD SAVE AND RESTORE IS ENABLED FOR ALL SIX PRESETS.
The launcher generates a valid local identity policy automatically when you
select a model. Extract to a folder on any Windows drive. Cache and settings
use writable user data beside the installation, with an automatic per-user
LocalAppData fallback when needed. No manual cache commands are needed.
The native server handles ordinary OpenAI Chat Completions requests from
compatible apps. Ordinary prefix matching needs no Msty-specific prompt
annotations. For Msty's per-chat archive and automatic compaction, run the
included Setup-Msty.cmd while Msty is closed to install durable chat identity.
This standalone package does not include Msty, its MCP execution, persona
or Skills Studio. Your client supplies its own active instructions and tools.
The v0.1.9 Q8 chart records three direct 500K load/inference/cache passes and
three separately scoped workload rows. The two Stage 1 failures are reported
as workload outcomes, not load failures. The earlier v0.1.8 cache-lifecycle
measurements remain in the project README and are historical. These results do
not establish a fully populated context benchmark or general agent accuracy.
The v0.2.0 memory report records the owner-verified 262,144-context long-turn
compaction and restart-recall workflow, with measured checkpoint sizes and
restore/save timings. TTFT and peak-memory values for that run were not supplied.
No model weights or projectors are bundled.

1. Install Microsoft's official Visual C++2015-2022 x64 Redistributable and
   a compatible AMD driver. Extract the COMPLETE archive to a writable folder
   on any Windows drive. Models and projectors may use any Windows drive too.
   Do not run inside the ZIP.
2. Double-click Start-RDNA2.cmd. Choose one of the six Q8_0 presets.
3. Choose that exact model GGUF file. Vision presets also require the matching
   BF16 projector where requested by the selected vision preset.
4. Wait for the model to load. Local chat opens at http://127.0.0.1:8080
   (or the next free nearby localhost port). Text, images, system prompt,
   streaming replies and Stop are available. Two presets support images.
5. Press S in the launcher window to stop the model and select another.
   Closing the launcher closes only its own Windows job and native children.

The presets use the context recorded for each model: 500000 for the three
direct 500K profiles and 262144 for the other three Q8 workload profiles. All
use q8_0/q8_0 KV, temperature 0.4, 8 logical CPU threads, 32768 maximum output,
and the NGL values shown in the README chart/table. A completely populated
context has not been benchmarked. The system RAM guard counts
native-job resident RAM plus GPU allocations in system RAM plus the launcher.
It stops early below 2.42 GB (2304 MiB) free to preserve at least 2.15 GB (2048 MiB), or above 10.00 GB (10,000,000,000 bytes)
usage. Unrelated browser/application memory is not in the owned-process sum,
but is reflected in the global-free-system-RAM limit. Sampled monitoring
cannot guarantee that every very brief peak is captured.

Paths and limits are saved in the selected user-data/settings.json: beside the
installation when writable, or in the automatic per-user LocalAppData fallback.
The launcher reports its active user-data location. Delete/rename that settings
file to choose paths again. Version 1 settings migrate automatically; the former default 6144 MiB becomes 10,000,000,000 bytes, while a user-set lower limit is preserved. Limits can be tightened in settings.json:
MaxSystemRamBytes must be <=10000000000, MinFreeRamMiB must be >=2048 MiB. GpuIndex selects
the AMD HIP device (default 0), renumbered as ROCm0 inside the process.
No Windows settings, existing app installations or model files are changed.
No updater is included. Logs stay in user-data/logs. Do not publish that folder.

Other apps may connect to the localhost OpenAI-compatible /v1 endpoint using
the exact GGUF filename as the model alias. The launcher prints its address.
Their tool execution and request settings remain the client's responsibility.
Stable system/persona/skill/tool prefixes are computed and saved automatically
on the first eligible request. Later processes restore matching prefixes;
changed user suffix tokens still need processing. The chat UI distinguishes
cache enabled from an actual reported SSD hit. See docs/app-integration.md.
Serialized KV state streams in chunks of at most 8 MiB, with up to 192 MiB of
bounded snapshot I/O workspace. Snapshot operations require 704 MiB free before
starting (512 MiB reserve plus workspace) and at least 512 MiB after a write.
Each model has an independent 80 GB (80000000000 bytes)
aggregate allowance and an 80 GB per-snapshot ceiling, with no shared quota.
Physical-space admission preserves 20 GB free on the SSD. These ceilings are
not reserved capacity; insufficient physical space can still refuse a save.
An 80 GB file ceiling does not require an 80 GB RAM payload buffer. Workspace and resource
admission still apply. A fresh 100k/200k user prompt still prefills all new
tokens after the matching cached setup. Oversized/refused cache operations
fall back to a smaller valid prefix or normal prefill without dropping prompt
tokens. Context/GPU allocation failures remain separate. Changed module/model/
template identities can require a ONE-TIME FRESH PREFIX CACHE BUILD; checks
are never bypassed. No 80 GB snapshot stress test is claimed. The old 12 GB
file and shared 34.36 GB limits are historical. See docs/ssd-streaming.md.
The runtime's source archive is stored in user-data/memory-archive (or the
Msty Setup-Msty-configured path), separate from per-model KV snapshots. The
default hard quota is 20 GB per profile and archive writes preserve 20 GB of
physical free SSD space. Eligible chats are archived before compaction; the
runtime compacts at 85% of the selected model's effective context, or earlier
when the requested output allowance no longer fits. Originals are retained
with source IDs and integrity hashes. Text rewritten by compaction is evaluated
again after restoring the longest compatible causal checkpoint.

The exact command is saved in user-data/last-launch-arguments.json. A scoped
runtime-only environment snapshot is in last-launch-environment.json. These
contain no API tokens; paths remain private to this local installation.

Optional checks without loading a model:
  Start-RDNA2.cmd -ListPresets
  Start-RDNA2.cmd -Preset 1 -ValidateOnly
  Start-RDNA2.cmd -Preset 1 -DryRun

If GPU performance counters are unavailable, the guarded launcher refuses
to start rather than pretending to enforce the full system RAM aggregate.
Inspect server stderr logs for runtime dependencies, incompatible GGUF or
template/projector mismatch. Context, quantization and safety limits are
never silently reduced to make a failed model appear functional.

Authored launcher/static-UI code: MIT. Native/runtime and model dependencies
retain their own licenses. Obtain weights, projectors and templates from
their publishers and follow their licenses. GLM has separate model terms.
