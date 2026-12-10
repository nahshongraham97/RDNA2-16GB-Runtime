# Using SSD cache, memory archive and automatic compaction

These instructions describe the native v0.2.3 runtime. Msty is optional. The examples are documentation, not additional qualification tests.

## Everyday use

1. Extract the complete Windows package to a writable location, run `Start-RDNA2.cmd`, and select the model and its files. The standalone launcher normally serves `http://127.0.0.1:8080`; use the address printed by your launcher. Protected Msty normally uses port `11454` instead.
2. Chat in the browser UI or connect a supported OpenAI-compatible Chat Completions client. Keep using the same conversation and persistent data directory. Clients should resend the transcript on follow-up requests.
3. Send document text, attach documents through a client that extracts their text, or let a real filesystem/execution tool read files into the conversation. Content must reach the runtime to be archived: a filename alone does not import the file, and a repository is not automatically indexed merely because it exists on disk.
4. Continue the task normally. Compatible cached prefixes are reused; the native archive captures originals, and automatic compaction bounds the working prompt at safe request/tool-result/document boundaries.
5. To recall something, be specific: “Find the earlier valve pressure limit, quote its temperature caveat exactly, and include the source ID.” The native retrieval pass selects relevant archived evidence for the request. If exact source inspection is needed, use the search/get APIs below.

There is no special “save memory” phrase. The archive retains original messages, tool calls/results and received document material; it is separate from a summary and from the KV cache. A model can still answer incorrectly, so use the original source when an exact number, path or caveat matters.

## What happens automatically

| Feature | What you do | What the runtime does |
| --- | --- | --- |
| SSD cache | Continue the conversation with the same compatible setup. | Saves and restores setup, turn, interval and rolling-history checkpoints; evaluates new or changed tokens. |
| Archive | Supply messages, extracted document text and tool results. | Durably captures originals and source identities before prompt projection/compaction. |
| Retrieval | Ask about earlier material using distinctive terms, IDs or the exact subject. | Searches the conversation archive and adds selected evidence to the working prompt. Manual source retrieval remains available. |
| Compaction | Keep working, including within a long tool-using turn. | Triggers at 85% of effective context or earlier for output allowance, retains the static setup, and processes bounded document/tool material at safe boundaries. |
| Restart continuity | Retain the persistent data directory and reopen the same chat/transcript. | Reopens the archive and restores compatible SSD state. Changed model/runtime/prefix identities can require a rebuild. |

Compaction is not an arbitrary mid-token edit: it is applied between generation requests and at supported tool/document processing boundaries. Unchanged causal prefixes remain reusable; a rewritten summary or newly retrieved excerpt still costs tokens to evaluate. Archived material outside the prompt does not occupy the model's context window.

## Search and retrieve exact archived text

The runtime provides `POST /v1/memory/search` and `POST /v1/memory/get`. The following PowerShell example uses explicit IDs so manual retrieval targets exactly the same chat. Custom identity headers are not required for ordinary chatting; these IDs make this API example easy to reproduce.

Set the base URL to your running server. If you configured an API key, add its normal `Authorization: Bearer ...` header to these requests.

```powershell
$base = 'http://127.0.0.1:8080'
$model = (Invoke-RestMethod "$base/v1/models").data[0].id
$identity = @{
    provider_profile_id = 'archive-demo'
    conversation_id = 'valve-notes-1'
    branch_id = 'main'
}
$messages = @(
    @{ role = 'system'; content = 'Answer precisely and retain source caveats.' }
    @{ role = 'user'; content = 'Maintenance note: valve V482 has a 4.2 bar limit. Caveat: this limit applies only at 20 C with the supply isolated. Acknowledge the note.' }
)
$request = @{
    model = $model
    messages = $messages
    metadata = $identity
    temperature = 0.4
    max_tokens = 32768
}
$reply = Invoke-RestMethod -Method Post -Uri "$base/v1/chat/completions" `
    -ContentType 'application/json; charset=utf-8' `
    -Body ([Text.Encoding]::UTF8.GetBytes(($request | ConvertTo-Json -Depth 20)))
$reply.choices[0].message.content
```

The real application normally supplies its own system prompt/persona/tools. This small demo is a usage example, not a benchmark profile or a replacement for saved presets.

Search that chat's archived originals:

```powershell
$search = @{
    profile_id = 'archive-demo'
    conversation_id = 'valve-notes-1'
    branch_id = 'main'
    query = 'V482 pressure limit caveat'
    limit = 4
}
$hits = Invoke-RestMethod -Method Post -Uri "$base/v1/memory/search" `
    -ContentType 'application/json' -Body ($search | ConvertTo-Json)
$hits.results | Select-Object source_id, role, kind, byte_offset, text
```

Search returns relevant excerpts with `source_id` values. Retrieve a bounded range of one exact original:

```powershell
if (@($hits.results).Count -eq 0) { throw 'No matching source in this chat.' }
$get = @{
    profile_id = 'archive-demo'
    conversation_id = 'valve-notes-1'
    branch_id = $hits.branch_id
    source_id = $hits.results[0].source_id
    text_only = $true
    text_offset = 0
    max_bytes = 12000
}
$source = Invoke-RestMethod -Method Post -Uri "$base/v1/memory/get" `
    -ContentType 'application/json' -Body ($get | ConvertTo-Json)
$source.text
```

If `has_more` is true, send another get request with `text_offset = $source.next_offset`. Offsets are UTF-8 byte offsets, not character counts; use the returned offset rather than calculating one. The text-range endpoint caps each response at 16,000 bytes. Omitting `text_only`, or setting it to false, returns the original JSON payload instead; use ranged text for large sources.

Your app or MCP adapter can expose these endpoints as model tools. The native automatic retrieval pass does not depend on a separate memory skill, and writing a tool name in a prompt does not install that tool. Manual API retrieval returns data to the caller; to make the model reason over it, pass the selected excerpt back as a tool result or message, with its source ID.

## Continue after compaction or restart

Keep the same `metadata` IDs for this explicit-ID demo. Append the actual assistant reply and the next user message to `$messages`, then send another Chat Completions request. Do not replace the original transcript with an invented assistant answer. For an app-managed chat, reopen the chat normally and let the client resend its history.

Compaction changes only the runtime's active projection; it does not delete archived originals. Asking for a source by ID or retrieving a text range remains possible after older turns have left the working prompt. Supplying a new conversation ID intentionally scopes a different chat.

## Storage, backup and diagnosis

The portable launcher normally stores data beside the extracted package in `user-data`; if that location is not writable, it chooses a writable per-user fallback. Its archive is the `memory-archive` subdirectory. `LLAMA_MEMORY_ARCHIVE_DIR` explicitly selects the native archive location for manual server launches; without it, `LLAMA_CACHE/memory-archive` or the platform cache location is used. The launcher's `last-launch-environment.json` records its selected archive path.

For a simple consistent backup, stop the runtime and copy the **whole archive directory**, including the SQLite files and content blobs. Keep that persistent directory when upgrading, and preserve existing chat IDs/history. Copying only a summary or a single database file is not a full archive backup.

The archive defaults to a separate **20 GB quota** and **20 GB free-disk reserve**; these are distinct from the independent **80 GB per-model KV snapshot allowance**. `LLAMA_MEMORY_ARCHIVE_QUOTA_BYTES` and `LLAMA_MEMORY_ARCHIVE_RESERVE_BYTES` control those native archive budgets. At a storage limit, an admission error must be addressed; unlimited archival storage is not implied.

For a missing result, first confirm that the original content actually reached this server, that you are searching the same profile/conversation/branch, and that the persistent archive directory has not changed. Inspect `source_id`/`branch_id` in search responses, archive capture/retrieval errors in server logs, and the response's native `timings.cache_source` / `cache_n` fields when supplied. `live`, `checkpoint` and `ssd` describe different reuse paths; a cached follow-up's prefill rate is not a cold-prefill benchmark.

[Implementation and measured scope](memory-archive-adapter-status.md) · [SSD streaming](ssd-streaming.md) · [Client integration](app-integration.md) · [Current model reports](../benchmarks/rx6800xt/all-model-qualification-2026-12-10.md).
