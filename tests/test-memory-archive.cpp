#include "server-memory-archive.h"

#include "hash/hash.h"
#include "sqlite3.h"

#include <chrono>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>

namespace fs = std::filesystem;
using server_memory_archive::json;

static void require(bool condition, const char * message) {
    if (!condition) throw std::runtime_error(message);
}

static fs::path blob_for_source(const fs::path & root, const std::string & source_id) {
    for (const auto & entry : fs::recursive_directory_iterator(root)) {
        if (!entry.is_regular_file() || entry.path().filename() != "archive.sqlite") continue;
        sqlite3 * db = nullptr;
        if (sqlite3_open_v2(entry.path().string().c_str(), &db, SQLITE_OPEN_READONLY, nullptr) != SQLITE_OK) {
            if (db) sqlite3_close(db);
            continue;
        }
        sqlite3_stmt * query = nullptr;
        const bool prepared = sqlite3_prepare_v2(db,
                "SELECT b.relative_path FROM events e JOIN blobs b ON b.sha256=e.blob_sha256 WHERE e.source_id=?1",
                -1, &query, nullptr) == SQLITE_OK;
        if (prepared) {
            sqlite3_bind_text(query, 1, source_id.data(), static_cast<int>(source_id.size()), SQLITE_TRANSIENT);
            if (sqlite3_step(query) == SQLITE_ROW) {
                const auto * value = sqlite3_column_text(query, 0);
                if (value) {
                    const auto path = entry.path().parent_path() / fs::u8path(reinterpret_cast<const char *>(value));
                    sqlite3_finalize(query);
                    sqlite3_close(db);
                    return path;
                }
            }
        }
        if (query) sqlite3_finalize(query);
        sqlite3_close(db);
    }
    return {};
}

static bool has_column(sqlite3 * db, const char * table, const char * wanted) {
    const std::string sql = std::string("PRAGMA table_info(") + table + ")";
    sqlite3_stmt * stmt = nullptr;
    if (sqlite3_prepare_v2(db, sql.c_str(), -1, &stmt, nullptr) != SQLITE_OK) return false;
    bool found = false;
    while (sqlite3_step(stmt) == SQLITE_ROW) {
        const auto * name = sqlite3_column_text(stmt, 1);
        if (name && std::string(reinterpret_cast<const char *>(name)) == wanted) { found = true; break; }
    }
    sqlite3_finalize(stmt);
    return found;
}

int main() {
    const auto nonce = std::chrono::steady_clock::now().time_since_epoch().count();
    const auto root = fs::current_path() / ("memory-archive-test-" + std::to_string(nonce));
    const server_memory_archive::identity chat_a {"profile-a", "chat-a", "main"};
    const server_memory_archive::identity chat_b {"profile-a", "chat-b", "main"};
    std::string original_source;
    std::string assistant_source;
    std::string edited_branch;

    try {
        {
            const auto short_projection = server_memory_archive::make_prompt_projection(
                    "evt-short", "Task summary.", "Retrieved evidence: FACT-1042.", 8 * 1024);
            require(short_projection.find("evt-short") != std::string::npos, "short projection omitted its source ID");
            require(short_projection.find("Task summary.") != std::string::npos, "short projection changed the task text");
            require(short_projection.find("Task summary.", short_projection.find("Task summary.") + 1) == std::string::npos,
                    "short projection duplicated task text");
            require(short_projection.find("FACT-1042") != std::string::npos, "short projection omitted retrieved evidence");

            const auto long_projection = server_memory_archive::make_prompt_projection(
                    "evt-long", "AB\xf0\x9f\x99\x82" "CDEFGH", "Evidence: EXACT-TAIL-771.", 3);
            require(long_projection.find("evt-long") != std::string::npos, "long projection omitted its source ID");
            require(long_projection.find("AB\xf0\x9f\x99\x82") != std::string::npos,
                    "long projection split a UTF-8 character at the opening edge");
            require(long_projection.find("FGH") != std::string::npos, "long projection omitted its closing task text");
            require(long_projection.find("CDE") == std::string::npos, "long projection retained the omitted middle text");
            require(long_projection.find("EXACT-TAIL-771") != std::string::npos, "long projection omitted source-linked evidence");

            const std::string chunk_source = "alpha line\n" "beta \xf0\x9f\x99\x82 paragraph\n" "omega tail";
            const auto chunks = server_memory_archive::split_text_chunks(chunk_source, 9);
            require(chunks.size() > 1, "long document was not split into bounded chunks");
            std::string rebuilt;
            uint64_t expected_offset = 0;
            for (const auto & chunk : chunks) {
                require(chunk.byte_offset == expected_offset, "document chunks have a byte-range gap or overlap");
                rebuilt += chunk.text;
                expected_offset += chunk.text.size();
            }
            require(rebuilt == chunk_source && expected_offset == chunk_source.size(),
                    "document chunks did not preserve the complete source in order");

            const std::string fields_query = "Extract the exact document_id, amount, caveat, and source_path for DOC-A and DOC-B.";
            const std::string fields_source =
                    "Document marker: DOC-A. Record ID ORBIT-A-901.\n"
                    "Amount: 18473.62\n"
                    "Caveat: excludes pending orders\n"
                    "Source path: D:\\archive\\2026\\finance\\a.csv\n"
                    "Document marker: DOC-B. Record ID ORBIT-B-225.\n"
                    "Amount: 3090.17\n"
                    "Caveat: only rows marked verified\n"
                    "Source path: D:\\archive\\2026\\finance\\b.csv\n";
            const auto exact_fields = server_memory_archive::extract_requested_labeled_fields(fields_query, fields_source, 4096);
            for (const auto * expected : {"DOC-A", "ORBIT-A-901", "18473.62", "excludes pending orders",
                    "D:\\archive\\2026\\finance\\a.csv", "DOC-B", "ORBIT-B-225", "3090.17",
                    "only rows marked verified", "D:\\archive\\2026\\finance\\b.csv"}) {
                require(exact_fields.find(expected) != std::string::npos,
                        "requested labeled field extraction omitted exact source evidence");
            }
        }
        {
            const std::map<std::string, std::string> headers = {{"X-Conversation-Id", "chat-stable::qwen-q8"}};
            const json request = {{"metadata", {{"conversation_id", "chat-stable"}, {"provider_profile_id", "provider-a"}}}};
            const auto identity = server_memory_archive::archive::identity_from_request(headers, request);
            require(identity.conversation_id == "chat-stable", "model-scoped stream ID replaced the stable chat identity");
            require(identity.profile_id == "provider-a", "provider profile identity was not preserved");
            const auto body_identity = server_memory_archive::archive::identity_from_request({}, {
                {"profile_id", "generic-provider"}, {"conversation_id", "generic-chat"}, {"branch_id", "generic-branch"}
            });
            require(body_identity.profile_id == "generic-provider" && body_identity.conversation_id == "generic-chat" &&
                    body_identity.branch_id == "generic-branch", "generic OpenAI metadata identity fields were not accepted");
            const auto anonymous = server_memory_archive::archive::identity_from_request({}, {
                {"messages", json::array({{{"role", "user"}, {"content", "same first prompt"}}})}
            });
            require(anonymous && anonymous.transcript_scoped &&
                    anonymous.conversation_id == "anonymous-transcript-lineage-v1",
                    "an identityless OpenAI chat did not receive a transcript-lineage identity");
            const std::map<std::string, std::string> stable_header = {
                {"X-Conversation-Id", "chat-stable::qwen-q8"},
                {"X-Llama-Profile-Id", "msty-local"},
                {"X-Llama-Conversation-Id", "chat-stable"},
                {"X-Llama-Branch-Id", "split-17"},
            };
            const auto header_identity = server_memory_archive::archive::identity_from_request(stable_header, {});
            require(header_identity.profile_id == "msty-local" && header_identity.conversation_id == "chat-stable" &&
                    header_identity.branch_id == "split-17", "explicit Msty profile/chat/split headers were not preserved");

            const auto saved_identity = server_memory_archive::archive::identity_from_request({}, {
                {"_llama_memory_archive", {{"profile_id", "provider-b"}, {"conversation_id", "chat-b"}, {"branch_id", "branch-active"}}}
            });
            require(saved_identity.profile_id == "provider-b" && saved_identity.conversation_id == "chat-b" &&
                    saved_identity.branch_id == "branch-active", "saved archive identity was not accepted for exact retrieval");
        }
        {
            server_memory_archive::archive archive(root, 32 * 1024 * 1024, 0);
            {
                const server_memory_archive::identity anonymous_chat {
                    "anonymous-profile", "anonymous-transcript-lineage-v1", "main", true
                };
                const json opening = json::array({
                    {{"role", "system"}, {"content", "Shared system prefix"}},
                    {{"role", "user"}, {"content", "Shared opening prompt"}},
                });
                const auto first = archive.capture_messages(anonymous_chat, opening);
                require(first.enabled && first.error.empty() && first.branch_id == "main" && first.source_ids.size() == 2,
                        "identityless first transcript was not captured");
                std::string error;
                std::string first_answer;
                require(archive.append_event(anonymous_chat, first.branch_id, "assistant", "assistant_output", "unknown",
                        {{"role", "assistant"}, {"content", "PRIVATE_ANSWER_FROM_CHAT_A"}}, first_answer, error),
                        "identityless first answer was not archived");

                // A new chat containing only the same opening transcript must
                // fork at that exact prefix and must not inherit later answer
                // or auxiliary records from the older branch.
                const auto second = archive.capture_messages(anonymous_chat, opening);
                require(second.enabled && second.error.empty() && second.is_prefix_only &&
                        second.branch_id != first.branch_id && second.source_ids.size() == opening.size(),
                        "ambiguous identityless shorter prefix did not fork safely");
                error.clear();
                const auto leaked = archive.search(anonymous_chat, second.branch_id,
                        "PRIVATE_ANSWER_FROM_CHAT_A", {}, 8, error);
                require(error.empty() && leaked.empty(), "identityless prefix branch exposed a later answer from another chat");
                json payload;
                error.clear();
                require(!archive.get_json(anonymous_chat, second.branch_id, first_answer, payload, error),
                        "identityless source lookup crossed a branch boundary");

                std::string second_answer;
                error.clear();
                require(archive.append_event(anonymous_chat, second.branch_id, "assistant", "assistant_output", "unknown",
                        {{"role", "assistant"}, {"content", "PRIVATE_ANSWER_FROM_CHAT_B"}}, second_answer, error),
                        "identityless second answer was not archived");
                json continuation = opening;
                continuation.push_back({{"role", "assistant"}, {"content", "PRIVATE_ANSWER_FROM_CHAT_B"}});
                continuation.push_back({{"role", "user"}, {"content", "Continue chat B"}});
                const auto continued = archive.capture_messages(anonymous_chat, continuation);
                require(continued.enabled && continued.error.empty() && continued.branch_id == second.branch_id,
                        "identityless exact transcript continuation did not return to its branch");
                error.clear();
                const auto chat_a_only = archive.search(anonymous_chat, continued.branch_id,
                        "PRIVATE_ANSWER_FROM_CHAT_A", {}, 8, error);
                require(error.empty() && chat_a_only.empty(), "identityless continuation retrieved another branch's answer");
                error.clear();
                const auto chat_b_only = archive.search(anonymous_chat, continued.branch_id,
                        "PRIVATE_ANSWER_FROM_CHAT_B", {}, 8, error);
                require(error.empty() && !chat_b_only.empty(), "identityless continuation lost its own exact transcript history");
            }
            const json messages = json::array({
                {{"role", "user"}, {"content", "The invoice reference is INV-8712 and the caveat is net of tax."}},
                {{"role", "assistant"}, {"content", "I will verify the invoice before calculating."}},
            });
            const auto captured = archive.capture_messages(chat_a, messages);
            require(captured.enabled && captured.error.empty(), "initial conversation capture failed");
            require(captured.branch_id == "main" && captured.source_ids.size() == 2, "initial source mapping is incomplete");
            original_source = captured.source_ids.front();

            std::string error;
            const auto hits = archive.search(chat_a, captured.branch_id, "INV-8712 net tax", {}, 8, error);
            if (!error.empty()) throw std::runtime_error("archive search error: " + error);
            require(!hits.empty(), "archive search did not find the planted evidence");
            json payload;
            require(archive.get_json(chat_a, captured.branch_id, original_source, payload, error), "exact source retrieval failed");
            require(payload.at("content").get<std::string>().find("INV-8712") != std::string::npos, "exact source payload changed");

            const server_memory_archive::identity range_chat {"profile-a", "chat-ranges", "main"};
            const json range_message = {{"role", "user"}, {"content", std::string("A") + "\xf0\x9f\x99\x82" + "BCDE"}};
            const std::string ranged_text = server_memory_archive::extract_text(range_message.at("content"));
            const auto range_capture = archive.capture_messages(range_chat, json::array({range_message}));
            require(range_capture.enabled && range_capture.error.empty() && range_capture.source_ids.size() == 1,
                    "range source capture failed");
            std::string rebuilt;
            uint64_t range_offset = 0;
            for (size_t i = 0; i < 16; ++i) {
                server_memory_archive::text_range range;
                error.clear();
                require(archive.get_text_range(range_chat, range_capture.branch_id, range_capture.source_ids.front(),
                        range_offset, 2, range, error), "UTF-8 text range retrieval failed");
                require(error.empty() && range.byte_offset == range_offset, "text range offset was not exact");
                require(!range.text.empty() || range.next_offset == range.total_bytes, "text range made no progress");
                rebuilt += range.text;
                if (range.next_offset == range.total_bytes) break;
                require(range.next_offset > range_offset, "text range continuation did not advance");
                range_offset = range.next_offset;
            }
            require(rebuilt == ranged_text, "UTF-8 text ranges did not reconstruct the original source exactly");

            const server_memory_archive::identity long_chat {"profile-a", "chat-long", "main"};
            const std::string long_text = "document-start " + std::string(2 * 1024 * 1024, 'x') + " UNIQUE-TAILFACT-39173 caveat remains exact.";
            const auto long_capture = archive.capture_messages(long_chat, json::array({
                {{"role", "user"}, {"content", long_text}},
            }));
            require(long_capture.enabled && long_capture.error.empty() && long_capture.source_ids.size() == 1,
                    "large source capture failed");
            error.clear();
            const auto long_hits = archive.search(long_chat, long_capture.branch_id, "TAILFACT-39173", {}, 4, error);
            require(error.empty() && !long_hits.empty(), "search did not index the end of a large source");
            require(long_hits.front().role == "user", "large active user source was not searchable by role");
            require(long_hits.front().byte_offset > 1024 * 1024, "large-source search did not report the matching byte range");
            error.clear();
            require(archive.get_json(long_chat, long_capture.branch_id, long_capture.source_ids.front(), payload, error),
                    "large source exact retrieval failed");
            require(payload.at("content").get<std::string>() == long_text, "large source was not retained exactly");

            const json chunk_note = {
                {"source_id", long_capture.source_ids.front()},
                {"byte_start", 1024 * 1024},
                {"byte_end", 1024 * 1024 + 32768},
                {"note", "Source-linked working note AUX-NOTE-883104 preserves the exact range and caveat."},
            };
            std::string note_source;
            error.clear();
            require(archive.append_auxiliary_event(long_chat, long_capture.branch_id, "memory", "document_chunk_note", "derived",
                    long_capture.source_ids.front() + ":1048576:1081344:v1", chunk_note, note_source, error),
                    "source-linked auxiliary note append failed");
            require(error.empty() && !note_source.empty(), "auxiliary note append returned an error or empty ID");
            std::string duplicate_note_source;
            error.clear();
            require(archive.append_auxiliary_event(long_chat, long_capture.branch_id, "memory", "document_chunk_note", "derived",
                    long_capture.source_ids.front() + ":1048576:1081344:v1", chunk_note, duplicate_note_source, error),
                    "idempotent auxiliary note append failed");
            require(note_source == duplicate_note_source, "auxiliary note deduplication changed its source ID");
            error.clear();
            const auto note_hits = archive.search(long_chat, long_capture.branch_id, "AUX-NOTE-883104", {}, 4, error);
            require(error.empty() && note_hits.size() == 1 && note_hits.front().source_id == note_source &&
                    note_hits.front().kind == "document_chunk_note", "source-linked note was not searchable exactly once");
            error.clear();
            require(archive.get_json(long_chat, long_capture.branch_id, note_source, payload, error),
                    "source-linked note exact retrieval failed");
            require(payload.at("source_id") == long_capture.source_ids.front() && payload.at("byte_start") == 1024 * 1024,
                    "source-linked note lost its original source/range provenance");
            const auto unchanged_transcript = archive.capture_messages(long_chat, json::array({
                {{"role", "user"}, {"content", long_text}},
            }));
            require(unchanged_transcript.enabled && unchanged_transcript.error.empty() &&
                    unchanged_transcript.branch_id == long_capture.branch_id && unchanged_transcript.source_ids.size() == 1,
                    "auxiliary note polluted or forked the canonical transcript sequence");

            const auto other = archive.capture_messages(chat_b, json::array({
                {{"role", "user"}, {"content", "Separate conversation: project code BLUE-229."}},
            }));
            require(other.enabled && other.error.empty(), "second conversation capture failed");
            error.clear();
            require(!archive.get_json(chat_b, other.branch_id, original_source, payload, error), "source ID crossed conversation boundary");

            require(archive.append_event(chat_a, captured.branch_id, "assistant", "assistant_output", "unknown",
                    {{"role", "assistant"}, {"content", "The invoice caveat is net of tax."}}, assistant_source, error),
                    "assistant result append failed");

            // Normal follow-up turn omitting reasoning_content stays on the active branch
            const server_memory_archive::identity echo_chat {"profile-a", "chat-echo-match", "main"};
            const json echo_turn1 = json::array({
                {{"role", "user"}, {"content", "Explain step one with full reasoning."}},
            });
            const auto echo_c1 = archive.capture_messages(echo_chat, echo_turn1);
            require(echo_c1.enabled && echo_c1.error.empty() && echo_c1.branch_id == "main", "echo baseline capture failed");
            std::string echo_a1;
            error.clear();
            require(archive.append_event(echo_chat, "main", "assistant", "assistant_output", "unknown",
                    {{"role", "assistant"}, {"content", "Step one answer."}, {"reasoning_content", "Detailed internal reasoning."}},
                    echo_a1, error), "echo assistant_output append failed");
            const json echo_turn2 = json::array({
                {{"role", "user"}, {"content", "Explain step one with full reasoning."}},
                {{"role", "assistant"}, {"content", "Step one answer."}},
                {{"role", "user"}, {"content", "Now summarize please, could you please check all the notes and tell me the exact word TOKEN-LONGQ-4419?"}},
            });
            const auto echo_c2 = archive.capture_messages(echo_chat, echo_turn2);
            require(echo_c2.enabled && echo_c2.error.empty() && echo_c2.branch_id == "main" && echo_c2.source_ids.size() == 3,
                    "normal assistant echo without reasoning_content spuriously forked a branch");
            error.clear();
            const auto long_q_hits = archive.search(echo_chat, "main",
                    "please could you check all the detailed notes and every step and tell me what exact value was recorded near TOKEN-LONGQ-4419",
                    {echo_c1.source_ids.front(), echo_a1}, 4, error);
            require(error.empty() && !long_q_hits.empty(), "long query with excluded_source_ids and stop-words missed end identifier");

            // Auxiliary state visible at the exact common-prefix boundary must
            // follow a transcript fork that shares that prefix.
            const server_memory_archive::identity boundary_chat {"profile-a", "chat-aux-boundary", "main"};
            const json boundary_prefix = json::array({
                {{"role", "system"}, {"content", "Stable setup."}},
                {{"role", "user"}, {"content", "The long source is archived."}},
            });
            const auto boundary_capture = archive.capture_messages(boundary_chat, boundary_prefix);
            require(boundary_capture.enabled && boundary_capture.error.empty() && boundary_capture.branch_id == "main",
                    "auxiliary-boundary baseline capture failed");
            const std::string boundary_key = "projection-visible-after-prefix-v1";
            std::string boundary_source;
            error.clear();
            require(archive.append_auxiliary_event(boundary_chat, "main", "memory", "prompt_projection_v1", "derived",
                    boundary_key, {{"projection", "EXACT-BOUNDARY-PROJECTION-3814"}}, boundary_source, error),
                    "auxiliary event at the common-prefix boundary could not be saved");
            std::string prior_answer;
            error.clear();
            require(archive.append_event(boundary_chat, "main", "assistant", "assistant_output", "unknown",
                    {{"role", "assistant"}, {"content", "Original answer."}}, prior_answer, error),
                    "boundary branch assistant event could not be saved");
            json edited_continuation = boundary_prefix;
            edited_continuation.push_back({{"role", "assistant"}, {"content", "Regenerated answer."}});
            const auto boundary_fork = archive.capture_messages(boundary_chat, edited_continuation);
            require(boundary_fork.enabled && boundary_fork.error.empty() && boundary_fork.branch_id != "main" &&
                    boundary_fork.source_ids.size() == edited_continuation.size(),
                    "edited continuation did not fork at the expected shared prefix");
            json inherited_projection;
            std::string inherited_source;
            error.clear();
            require(archive.get_auxiliary_event(boundary_chat, boundary_fork.branch_id, "prompt_projection_v1",
                    boundary_key, inherited_projection, inherited_source, error) && error.empty(),
                    "child branch dropped the projection visible exactly at its common-prefix boundary");
            require(inherited_projection.at("projection") == "EXACT-BOUNDARY-PROJECTION-3814",
                    "child branch changed the inherited prompt projection");

            // BM25 ranking must prioritize exact early matches over later incidental noise.
            const server_memory_archive::identity rank_chat {"profile-a", "chat-bm25-rank", "main"};
            const auto r_old = archive.capture_messages(rank_chat, json::array({
                {{"role", "user"}, {"content", "Recorded early artifact code CHECKPOINT-RANK-8812 path D:\\logs\\alpha.csv rebate 12.5%."}},
            }));
            require(r_old.enabled && r_old.error.empty(), "rank baseline capture failed");
            json grow = json::array({{{"role", "user"}, {"content", "Recorded early artifact code CHECKPOINT-RANK-8812 path D:\\logs\\alpha.csv rebate 12.5%."}}});
            for (int k = 1; k <= 5; ++k) {
                grow.push_back({{"role", "user"}, {"content", "Recorded later noise batch item " + std::to_string(k)}});
            }
            const auto r_grow = archive.capture_messages(rank_chat, grow);
            require(r_grow.enabled && r_grow.error.empty(), "rank growth capture failed");
            error.clear();
            const auto rank_hits = archive.search(rank_chat, "main",
                    "What exact artifact code CHECKPOINT-RANK-8812 path and rebate caveat were recorded?",
                    {}, 2, error);
            require(error.empty() && !rank_hits.empty() && rank_hits.front().source_id == r_old.source_ids.front(),
                    "archive search ranked recent noise above exact early BM25 match");

            const json edited = json::array({
                messages[0],
                {{"role", "assistant"}, {"content", "Correction: invoice INV-8712 is gross of tax."}},
            });
            const auto fork = archive.capture_messages(chat_a, edited);
            require(fork.enabled && fork.error.empty(), "edited branch capture failed");
            require(fork.branch_id != captured.branch_id, "edited history overwrote the original branch");
            edited_branch = fork.branch_id;
            error.clear();
            require(archive.active_branch(chat_a, error) == edited_branch && error.empty(), "active edited branch was not selected for archive retrieval");
            require(fork.source_ids.size() == 2, "edited branch source mapping is incomplete");
            error.clear();
            require(archive.get_json(chat_a, captured.branch_id, original_source, payload, error), "original branch was not preserved");
            require(archive.get_json(chat_a, edited_branch, fork.source_ids.back(), payload, error), "edited branch exact source retrieval failed");
            require(payload.at("content").get<std::string>().find("gross of tax") != std::string::npos, "edited branch returned stale content");

            const server_memory_archive::identity compacted_chat {"profile-a", "chat-compacted", "main"};
            const auto before_compaction = archive.capture_messages(compacted_chat, json::array({
                {{"role", "system"}, {"content", "Pinned setup stays unchanged."}},
                {{"role", "user"}, {"content", "The exact source marker is ARCHIVE-TOKEN-725419."}},
            }));
            require(before_compaction.enabled && before_compaction.error.empty(), "pre-compaction branch capture failed");
            const auto after_compaction = archive.capture_messages(compacted_chat, json::array({
                {{"role", "system"}, {"content", "Pinned setup stays unchanged."}},
                {{"role", "user"}, {"content", "This conversation was compacted. Earlier complete turns are summarized; original sources remain available."}},
                {{"role", "user"}, {"content", "What exact source marker was recorded?"}},
            }));
            require(after_compaction.enabled && after_compaction.error.empty() && after_compaction.branch_id != before_compaction.branch_id,
                    "compaction projection did not create a distinct prompt branch");
            error.clear();
            const auto compacted_hits = archive.search(compacted_chat, after_compaction.branch_id, "ARCHIVE-TOKEN-725419", {}, 4, error);
            require(error.empty() && !compacted_hits.empty(), "compaction projection lost access to its archived source evidence");
            error.clear();
            require(archive.get_json(compacted_chat, after_compaction.branch_id, before_compaction.source_ids.back(), payload, error),
                    "compacted branch could not retrieve the original pre-compaction source");
            require(payload.at("content").get<std::string>().find("ARCHIVE-TOKEN-725419") != std::string::npos,
                    "compacted branch returned incorrect original evidence");

            const server_memory_archive::identity edit_chat {"profile-a", "chat-compaction-edit", "main"};
            const json original_history = json::array({
                {{"role", "system"}, {"content", "Pinned setup."}},
                {{"role", "user"}, {"content", "Old evidence contains ARCHIVE-OLD-1182."}},
                {{"role", "assistant"}, {"content", "The archived old value is ARCHIVE-OLD-1182."}},
                {{"role", "user"}, {"content", "Recent task marker RECENT-MARKER-9331."}},
                {{"role", "assistant"}, {"content", "Future answer contains FUTURE-ONLY-4728."}},
            });
            const auto original_branch = archive.capture_messages(edit_chat, original_history);
            require(original_branch.enabled && original_branch.error.empty(), "branch-edit baseline capture failed");
            const json compacted_history = json::array({
                original_history[0],
                {{"role", "user"}, {"content", "This conversation was compacted. Summary keeps the working goal; exact evidence remains in the archive."}},
                original_history[3],
                original_history[4],
            });
            const auto compacted_branch = archive.capture_messages(edit_chat, compacted_history);
            require(compacted_branch.enabled && compacted_branch.error.empty() &&
                    compacted_branch.branch_id != original_branch.branch_id, "compaction did not create an archive branch");
            error.clear();
            const auto old_evidence = archive.search(edit_chat, compacted_branch.branch_id, "ARCHIVE-OLD-1182", {}, 8, error);
            require(error.empty() && !old_evidence.empty(), "compaction dropped evidence folded behind its summary");
            error.clear();
            const auto future_evidence = archive.search(edit_chat, compacted_branch.branch_id, "FUTURE-ONLY-4728", {}, 8, error);
            require(error.empty() && !future_evidence.empty(), "compacted branch could not search a retained recent turn");

            const json edited_after_compaction = json::array({
                compacted_history[0],
                compacted_history[1],
                {{"role", "user"}, {"content", "The recent task was edited; use marker EDITED-RECENT-8294."}},
            });
            const auto edited_after_compaction_branch = archive.capture_messages(edit_chat, edited_after_compaction);
            require(edited_after_compaction_branch.enabled && edited_after_compaction_branch.error.empty() &&
                    edited_after_compaction_branch.branch_id != compacted_branch.branch_id,
                    "editing a retained turn did not fork the compacted archive branch");
            error.clear();
            const auto old_after_edit = archive.search(edit_chat, edited_after_compaction_branch.branch_id, "ARCHIVE-OLD-1182", {}, 8, error);
            require(error.empty() && !old_after_edit.empty(), "editing after compaction lost older archived evidence");
            error.clear();
            const auto future_after_edit = archive.search(edit_chat, edited_after_compaction_branch.branch_id, "FUTURE-ONLY-4728", {}, 8, error);
            require(error.empty() && future_after_edit.empty(), "edited compacted branch leaked a message from its discarded future");
        }

        // A new archive object represents a server process restart. Journal and
        // exact retrieval must survive it without relying on in-memory state.
        {
            server_memory_archive::archive restarted(root, 8 * 1024 * 1024, 0);
            std::string error;
            json payload;
            require(restarted.get_json(chat_a, "main", original_source, payload, error), "source did not survive archive reopen");
            require(restarted.get_json(chat_a, "main", assistant_source, payload, error), "assistant output did not survive archive reopen");
            require(restarted.get_json(chat_a, edited_branch, "", payload, error) == false, "empty source ID unexpectedly resolved");
        }

        // Quota refusal must preserve prior committed records and must not
        // partially publish an event into the branch.
        {
            const auto quota_root = root / "quota-case";
            server_memory_archive::archive small(quota_root, 1024 * 1024, 0);
            const server_memory_archive::identity quota_chat {"profile-q", "chat-q", "main"};
            const auto first = small.capture_messages(quota_chat, json::array({
                {{"role", "user"}, {"content", "Committed before quota refusal: FACT-6619."}},
            }));
            require(first.enabled && first.error.empty() && first.source_ids.size() == 1, "quota baseline event failed");
            std::string last_error;
            bool refused = false;
            for (int i = 0; i < 16 && !refused; ++i) {
                std::string source;
                std::string error;
                const json event = {{"role", "tool"}, {"content", "quota payload " + std::to_string(i) + " " + std::string(256 * 1024, 'x')}};
                refused = !small.append_event(quota_chat, first.branch_id, "tool", "message", "success", event, source, error);
                last_error = error;
            }
            require(refused && last_error.find("quota reached") != std::string::npos, "hard profile quota was not enforced");

            const json over_quota = json::array({
                {{"role", "user"}, {"content", "Committed before quota refusal: FACT-6619."}},
                {{"role", "tool"}, {"tool_call_id", "call-large"}, {"content", std::string(512 * 1024, 'z')}},
            });
            const auto rejected = small.capture_messages(quota_chat, over_quota);
            require(rejected.enabled && !rejected.error.empty(), "archive accepted a prompt it could not durably store");
            require(rejected.error.find("quota reached") != std::string::npos, "failed capture did not report quota exhaustion");
            std::string error;
            json payload;
            require(small.get_json(quota_chat, first.branch_id, first.source_ids.front(), payload, error), "quota refusal damaged prior committed evidence");
            require(payload.at("content").get<std::string>().find("FACT-6619") != std::string::npos, "prior evidence changed after quota refusal");
        }

        // Opening an archive created by the initial schema adds the explicit
        // event-payload version and active-branch ordering columns in place.
        {
            const auto migration_root = root / "migration-case";
            const std::string profile = hash_sha256_hex("profile-m", strlen("profile-m"));
            const auto profile_dir = migration_root / profile;
            fs::create_directories(profile_dir);
            sqlite3 * legacy = nullptr;
            require(sqlite3_open((profile_dir / "archive.sqlite").string().c_str(), &legacy) == SQLITE_OK, "legacy archive fixture could not be created");
            const char * legacy_sql =
                "CREATE TABLE branches(conversation_id TEXT NOT NULL,branch_id TEXT NOT NULL,parent_branch_id TEXT,fork_seq INTEGER NOT NULL DEFAULT 0,created_ms INTEGER NOT NULL,PRIMARY KEY(conversation_id,branch_id));"
                "CREATE TABLE events(source_id TEXT PRIMARY KEY,payload_sha256 TEXT NOT NULL,blob_sha256 TEXT NOT NULL,role TEXT NOT NULL,kind TEXT NOT NULL,status TEXT NOT NULL,text TEXT NOT NULL,created_ms INTEGER NOT NULL);";
            require(sqlite3_exec(legacy, legacy_sql, nullptr, nullptr, nullptr) == SQLITE_OK, "legacy archive schema fixture failed");
            sqlite3_close(legacy);
            server_memory_archive::archive migrated(migration_root, 8 * 1024 * 1024, 0);
            const server_memory_archive::identity migration_chat {"profile-m", "chat-m", "main"};
            const auto captured = migrated.capture_messages(migration_chat, json::array({{{"role", "user"}, {"content", "schema migration"}}}));
            require(captured.enabled && captured.error.empty(), "legacy archive schema migration failed");
            require(sqlite3_open_v2((profile_dir / "archive.sqlite").string().c_str(), &legacy, SQLITE_OPEN_READONLY, nullptr) == SQLITE_OK, "migrated archive could not be reopened");
            require(has_column(legacy, "events", "payload_schema_version"), "event payload version column was not migrated");
            require(has_column(legacy, "branches", "last_active_ms"), "active branch timestamp column was not migrated");
            sqlite3_close(legacy);
        }

        // Tamper with one content-addressed blob and require retrieval to fail
        // closed instead of returning corrupted evidence.
        {
            const fs::path blob = blob_for_source(root, original_source);
            require(!blob.empty(), "no content-addressed archive blob was written");
            {
                std::fstream file(blob, std::ios::binary | std::ios::in | std::ios::out);
                require(static_cast<bool>(file), "archive blob could not be opened for corruption test");
                char byte = 0;
                file.read(&byte, 1);
                require(static_cast<bool>(file), "archive blob is empty");
                byte ^= 0x5a;
                file.seekp(0);
                file.write(&byte, 1);
            }
            server_memory_archive::archive verify(root, 8 * 1024 * 1024, 0);
            std::string error;
            json payload;
            require(!verify.get_json(chat_a, "main", original_source, payload, error), "tampered blob was returned as valid evidence");
            require(error.find("SHA-256 mismatch") != std::string::npos || error.find("decompression") != std::string::npos,
                    "archive corruption did not report integrity failure");
        }

        fs::remove_all(root);
        std::cout << "memory archive tests passed\n";
        return 0;
    } catch (const std::exception & error) {
        std::error_code ec;
        fs::remove_all(root, ec);
        std::cerr << error.what() << '\n';
        return 1;
    }
}
