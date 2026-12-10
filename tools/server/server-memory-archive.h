#pragma once

#include "json.h"

#include <cstdint>
#include <filesystem>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace server_memory_archive {

using json = common_json;

struct identity {
    std::string profile_id;
    std::string conversation_id;
    std::string branch_id;
    // Set only when a client supplied no durable chat ID. The archive then
    // follows exact ordered transcript prefixes and isolates ambiguous shorter
    // prefixes into a new branch instead of guessing that they are one chat.
    bool transcript_scoped = false;

    explicit operator bool() const {
        return !profile_id.empty() && !conversation_id.empty() && !branch_id.empty();
    }
};

struct capture_result {
    bool enabled = false;
    bool is_prefix_only = false;
    std::string branch_id;
    std::string error;
    std::vector<std::string> source_ids;
};

struct search_hit {
    std::string source_id;
    std::string role;
    std::string kind;
    std::string text;
    uint64_t byte_offset = 0;
};

struct text_range {
    std::string text;
    uint64_t byte_offset = 0;
    uint64_t next_offset = 0;
    uint64_t total_bytes = 0;
};

struct text_chunk {
    uint64_t byte_offset = 0;
    std::string text;
};

class archive {
public:
    archive();
    archive(std::filesystem::path root, uint64_t quota_bytes, uint64_t reserve_bytes);

    static identity identity_from_request(
            const std::map<std::string, std::string> & headers,
            const json & request);

    capture_result capture_messages(const identity & id, const json & messages);
    std::string active_branch(const identity & id, std::string & error);
    bool append_event(
            const identity & id,
            const std::string & branch_id,
            const std::string & role,
            const std::string & kind,
            const std::string & status,
            const json & payload,
            std::string & source_id,
            std::string & error);
    bool append_auxiliary_event(
            const identity & id,
            const std::string & branch_id,
            const std::string & role,
            const std::string & kind,
            const std::string & status,
            const std::string & dedupe_key,
            const json & payload,
            std::string & source_id,
            std::string & error);
    bool get_auxiliary_event(
            const identity & id,
            const std::string & branch_id,
            const std::string & kind,
            const std::string & dedupe_key,
            json & payload,
            std::string & source_id,
            std::string & error);
    bool get_latest_auxiliary_event(
            const identity & id,
            const std::string & branch_id,
            const std::string & kind,
            json & payload,
            std::string & source_id,
            std::string & error);
    std::vector<search_hit> search(
            const identity & id,
            const std::string & branch_id,
            const std::string & query,
            const std::set<std::string> & excluded_source_ids,
            size_t limit,
            std::string & error);
    bool get_json(const identity & id, const std::string & branch_id, const std::string & source_id, json & payload, std::string & error);
    bool get_text_range(
            const identity & id,
            const std::string & branch_id,
            const std::string & source_id,
            uint64_t byte_offset,
            size_t max_bytes,
            text_range & result,
            std::string & error);

    std::filesystem::path root() const { return root_; }
    uint64_t quota_bytes() const { return quota_bytes_; }
    uint64_t reserve_bytes() const { return reserve_bytes_; }

private:
    std::filesystem::path root_;
    uint64_t quota_bytes_;
    uint64_t reserve_bytes_;

    std::filesystem::path profile_dir(const identity & id) const;
};

std::string extract_text(const json & value, size_t max_bytes = 1024 * 1024);
std::string extract_requested_labeled_fields(const std::string & query, const std::string & source, size_t max_bytes);
std::string make_prompt_projection(
        const std::string & source_id,
        const std::string & task_text,
        const std::string & retrieved_evidence,
        size_t edge_bytes = 2048);
std::vector<text_chunk> split_text_chunks(const std::string & text, size_t target_bytes);

} // namespace server_memory_archive
