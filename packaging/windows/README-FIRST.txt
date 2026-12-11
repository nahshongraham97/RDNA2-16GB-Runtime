RDNA2 Windows HIP Runtime v0.2.3 - Qwen4 Support and RDNA2 Decode Optimizations

This build integrates the 14 Navi21 optimization patches with upstream
compatibility and kernel safety fixes. It includes Qwen4 model/tokenizer and
lazy PLE support, plus matching TheRock ROCm 10.2 dependencies. HIP graphs use the current tested runtime default; the old package-only
graph-disable override is removed. No individual
patch speedup percentage or all-model workload pass is implied. Model files
and optional PLE shards remain separate downloads. Existing preset settings are preserved; additional downloaded-model profiles
are included with their qualification status.

Portable runtime for compatible Windows RDNA 2 (gfx1030) GPUs. Runtime
performance measurements were made on an RX 6800 XT; other systems may differ.

This package contains the runtime, a one-click launcher, a browser chat UI,
configured model presets, and the optional Msty setup/patcher. It does not
contain model weights, vision projectors, private Msty persona/skill data, or
MCP tool definitions. Keep your model files where they are.

GET STARTED

1. Install a compatible AMD driver and Microsoft's Visual C++ 2015-2022 x64
   Redistributable. Extract the complete ZIP to a writable folder on any drive.
2. Double-click Start-RDNA2.cmd. Choose a saved model preset.
3. Select the exact GGUF listed by that preset. For vision presets, also select
   the matching projector file named by the launcher.
4. Wait for the server to report Ready. The launcher opens its local browser
   chat and prints the OpenAI-compatible API URL and model ID.
5. Press S in the launcher window to stop this model and return to the menu.

PRESET SETTINGS

The complete per-model settings are in presets/models.json. They are exported
from the configured model profiles. Each profile records its context and GPU
layer settings; qualification reports distinguish successful loads from desired
profiles whose loads remain unverified. All use Q8_0 KV for
both K and V, temperature 0.4, eight CPU threads, and 32768 maximum output
tokens. Each model retains its configured GPU-layer count and matching
projector requirement. The launcher does not silently lower these settings.

Automatic SSD checkpointing is configured for every preset before model start.
Each model has its own cache allowance. Matching prefixes/checkpoints can be
restored; new or changed prompt text still has to be evaluated by the model.
The cache does not make an incompatible or divergent prompt a cache hit.

OPTIONAL MSTY SETUP

Close Msty Studio and run Setup-Msty.cmd. The patcher checks for a supported
Msty build, retains an app backup, and installs the chat-identity, managed
local-model-selection and optional native tool-guard integrations. Restart
Msty after setup. Model selection can request loading through the registered
managed local endpoint; the runtime and its per-model settings remain the
source of truth. Msty itself is not included. Python 3.10+ is needed only for
the optional tool-guard bridge.

FILES AND SUPPORT

The archive contains only the runtime and its dependencies, HIP kernel data,
runtime configuration, model preset catalog, browser UI, launch/setup scripts,
required license notices, and package identity manifests. Source documentation,
benchmarks, historical bundles and test fixtures stay in the GitHub repository
and are not needed to run the package.

The package keeps settings, logs, cache and memory archive in a writable
per-installation or per-user data folder. It does not change Windows settings,
move model files, or install Msty. Review README.md in the source repository
for measured results, limitations, and app-integration notes.

Native SSD reuse, archive search/get and compaction quickstart:
https://github.com/nahshongraham97/RDNA2-AgenticMemory.cpp/blob/main/docs/memory-quickstart.md
