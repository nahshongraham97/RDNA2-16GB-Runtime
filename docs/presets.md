# Six-model presets

`presets/six-models.ini` is a portable template copied from the six retained native configurations. The companion JSON separates server settings from OpenAI-compatible request options. Weights, projectors, external chat templates and tool definitions are not included.

Replace the three path tokens before loading the INI. The server does **not** expand them automatically:

```powershell
python tools/render-presets.py --models ./models --projectors ./projectors --templates ./templates --output ./models-preset.ini
```

Relative paths resolve from the server's working directory. Keep the exact section/model aliases when using the native automatic-SSD allowlist.

| Model filename | KV K / V | Microbatch | Temperature | Extra file |
|---|---|---:|---:|---|
| `Huihui-Qwythos-9B-Claude-Mythos-5-1M-abliterated-Q4_K.gguf` | q4_0 / q3_1 |16|0.1|Matching `Huihui-Qwythos-9B-Claude-Mythos-5-1M-abliterated.mmproj-Q8_0.gguf` |
| `PINQWEN-3.5-9B-1M-BF16.i1-Q4_K_S.gguf` | q4_0 / q3_1 |16|0|Matching `PINQWEN-3.5-9B-1M-BF16.mmproj-Q8_0.gguf` |
| `Qwythos-9B-Claude-Mythos-5-1M-heretic-abliterated.i1-Q4_K_S.gguf` | q4_0 / q3_1 |16|0|Matching `Qwythos-9B-Claude-Mythos-5-1M-heretic-abliterated.mmproj-Q8_0.gguf` |
| `Qwythos-9B-Claude-Mythos-5-1M-Q4_K_M.gguf` | q4_0 / q3_1 |16|0|`Qwen3.5-9B.mmproj-Q8_0.gguf` |
| `Qwen2.5-7B-Instruct-1M-Q4_K_S.gguf` | kvarn4 / kvarn3 |64|0|Embedded compatible chat template |
| `glm-4-9b-chat-1m.i1-Q4_K_S.gguf` | kvarn2 / kvarn2 |64|0|Compatible GLM OpenAI-tools Jinja adapter, named `glm4-openai-tools.jinja` here |

Each model requests750000 context, uses8 CPU threads, batch512, one sequence, full GPU layer offload and DIO loading. Allocation in the measured runtime was750080 after padding. The GLM preset additionally retains a2048-token F16 tail and sets `tokenizer.ggml.eom_token_id=int:151338`. The two KVarN model families use window-chunk4096; these chunks bound scratch allocation while traversing the full available KV sequence. They do not truncate attention to4096 tokens.

Apply `config/runtime-env.json` before starting the runtime. In particular, preserve both `GGML_KVARN_RDNA2_WINDOW=1` and `GGML_KVARN_RDNA2_WINDOW_DECODE=1`. The standard q4_0/q3_1 route uses its reviewed1024-token scratch tiles internally. Keep `HSA_OVERRIDE_GFX_VERSION` unset. No RoPE/context metadata override is included.

The request must also send the options under each JSON entry's `request`, including `max_tokens:32768` and `parallel_tool_calls:false`. These are request fields, not invented INI options. Supply your own actual tool definitions and execute their results in the client. Model/tool schemas, persona text, skill content and conversation history are not distributed.

The measured configurations targeted a16GB RX6800XT/gfx1030 system. They are observations for these exact model quants and runtime changes, not universal settings for similarly named models. Recorded prompts populated roughly28–36k tokens; a fully populated750k workload was not benchmarked. See the separate measurement documentation for the distinction between cached probes and actual tool workflows.

## Templates and upstream terms

For GLM, use the official model's token/role conventions and a compatible OpenAI-tools adapter. A plain unrelated Qwen template is not interchangeable. Obtain the official template metadata from [the model publisher](https://huggingface.co/zai-org/glm-4-9b-chat-1m/blob/main/tokenizer_config.json). The exact locally tested adapter is not redistributed in this configuration export, so the public presets alone do not reproduce GLM tool formatting until an appropriate adapter is supplied.

The runtime code license does not grant rights to model weights, projectors or model-derived templates. GLM uses its [separate GLM-4 model license](https://huggingface.co/zai-org/glm-4-9b-chat-1m/blob/main/LICENSE). The official Qwen2.5 model publishes an [Apache2.0 license](https://huggingface.co/Qwen/Qwen2.5-7B-Instruct-1M/blob/main/LICENSE). Check each derivative model and projector publisher's terms separately. No weights or projectors are redistributed here.

Automatic SSD policy generation and the original application's selection/persona/tool integration are separate from these presets. See [the SSD limitations](auto-ssd-limitations.md).
