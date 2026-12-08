# Windows Q8 model presets

The portable Windows launcher reads its 32 per-model configurations from
[`packaging/windows/presets/models.json`](../packaging/windows/presets/models.json).
The catalog is exported from the configured model profiles and includes each
model's context, GPU layer count, K/V cache types, batch settings, sampling
values, output limit, and projector filename when required. Absolute local
paths are replaced with model/projector placeholders; model files are not
distributed.

| Configured context | Preset count | Per-model values |
| ---: | ---: | --- |
| 131,072 | 1 | Mellum2.1 12B Instruct profile |
| 262,144 | 28 | Other configured profiles at their saved context |
| 500,000 | 3 | Three 1M-class models with verified 500K profiles |

All 32 profiles use `q8_0` for both K and V, temperature `0.4`, eight CPU
threads, and `32768` maximum output tokens. The preset preserves the configured
GPU-layer count and vision projector requirement for each model. A matching
projector is requested only for entries that declare one.

All 32 models were loaded at their configured settings. The catalog describes
those load profiles; it does not imply that every model passed the same complex
workload. See the [Q8 qualification report](../benchmarks/rx6800xt/q8-qualification.md)
for the measured model-specific outcomes, and the [release measurements](releases/v0.2.2-windows-hip.md)
for cache, compaction and restart evidence.

To print the available entries without loading a model:

```powershell
Start-RDNA2.cmd -ListPresets
```

The launcher validates the package identity and runtime hashes before listing
or loading presets. It applies the selected profile unchanged and generates
that model's SSD policy before starting inference.
