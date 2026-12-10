#include "server-memory-archive.h"

#include "hash/hash.h"
#include "miniz.h"
#include "sqlite3.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cctype>
#include <chrono>
#include <cstdlib>
#include <fstream>
#include <functional>
#include <limits>
#include <sstream>
#include <stdexcept>
#include <system_error>
#include <thread>

#if defined(_WIN32)
#define NOMINMAX
#include <windows.h>
#else
#include <fcntl.h>
#include <unistd.h>
#endif

namespace server_memory_archive {
namespace fs = std::filesystem;

namespace {

constexpr uint64_t default_quota_bytes = 20'000'000'000ull;
constexpr uint64_t default_reserve_bytes = 20'000'000'000ull;
constexpr uint64_t max_payload_bytes = 256ull * 1024 * 1024;

std::string env_value(const char * name) {
    const char * value = std::getenv(name);
    return value == nullptr ? std::string() : std::string(value);
}

uint64_t env_u64(const char * name, uint64_t fallback) {
    const auto text = env_value(name);
    if (text.empty()) return fallback;
    char * end = nullptr;
    const auto value = std::strtoull(text.c_str(), &end, 10);
    return end != text.c_str() && *end == '\0' ? static_cast<uint64_t>(value) : fallback;
}

fs::path default_root() {
    const auto explicit_root = env_value("LLAMA_MEMORY_ARCHIVE_DIR");
    if (!explicit_root.empty()) return fs::u8path(explicit_root);

    const auto llama_cache = env_value("LLAMA_CACHE");
    if (!llama_cache.empty()) return fs::u8path(llama_cache) / "memory-archive";

#if defined(_WIN32)
    auto base = env_value("LOCALAPPDATA");
    if (base.empty()) base = env_value("USERPROFILE");
    if (base.empty()) throw std::runtime_error("memory archive needs LLAMA_MEMORY_ARCHIVE_DIR or LOCALAPPDATA");
    return fs::u8path(base) / "llama.cpp" / "memory-archive";
#elif defined(__APPLE__)
    auto base = env_value("HOME");
    if (base.empty()) throw std::runtime_error("memory archive needs LLAMA_MEMORY_ARCHIVE_DIR or HOME");
    return fs::u8path(base) / "Library" / "Caches" / "llama.cpp" / "memory-archive";
#else
    auto base = env_value("XDG_CACHE_HOME");
    if (base.empty()) {
        base = env_value("HOME");
        if (base.empty()) throw std::runtime_error("memory archive needs LLAMA_MEMORY_ARCHIVE_DIR, XDG_CACHE_HOME or HOME");
        return fs::u8path(base) / ".cache" / "llama.cpp" / "memory-archive";
    }
    return fs::u8path(base) / "llama.cpp" / "memory-archive";
#endif
}

std::string digest(const std::string & value) {
    return hash_sha256_hex(value.data(), value.size());
}

std::string digest(const void * value, size_t size) {
    return hash_sha256_hex(value, size);
}

std::string now_ms() {
    const auto now = std::chrono::system_clock::now().time_since_epoch();
    return std::to_string(std::chrono::duration_cast<std::chrono::milliseconds>(now).count());
}

std::string anonymous_branch_nonce() {
    static std::atomic<uint64_t> counter{0};
    const auto thread = std::hash<std::thread::id>{}(std::this_thread::get_id());
    return now_ms() + ":" + std::to_string(thread) + ":" +
            std::to_string(counter.fetch_add(1, std::memory_order_relaxed));
}

bool valid_identity_part(const std::string & value, size_t max_bytes) {
    if (value.empty() || value.size() > max_bytes) return false;
    for (const unsigned char c : value) {
        if (c < 0x21 || c == 0x7f) return false;
    }
    return true;
}

std::string header_value(const std::map<std::string, std::string> & headers, const std::string & key) {
    for (const auto & item : headers) {
        if (item.first.size() != key.size()) continue;
        bool equal = true;
        for (size_t i = 0; i < key.size(); ++i) {
            unsigned char c = static_cast<unsigned char>(item.first[i]);
            if (c >= 'A' && c <= 'Z') c = static_cast<unsigned char>(c + ('a' - 'A'));
            if (c != static_cast<unsigned char>(key[i])) { equal = false; break; }
        }
        if (equal) return item.second;
    }
    return {};
}

std::string json_string(const json & object, const char * key) {
    if (!object.is_object() || !object.contains(key) || !object.at(key).is_string()) return {};
    return object.at(key).get<std::string>();
}

std::string status_for(const json & message) {
    if (!message.is_object()) return "unknown";
    if (message.contains("isError") && message.at("isError").is_boolean()) {
        return message.at("isError").get<bool>() ? "failure" : "success";
    }
    if (message.contains("error") && !message.at("error").is_null() && message.at("error") != false) return "failure";
    return "unknown";
}

void append_strings(const json & value, std::string & output, size_t max_bytes, const std::string & key = {}) {
    if (output.size() >= max_bytes) return;
    if (value.is_string()) {
        // Do not index image/audio payloads, base64, or data URLs as searchable prose.
        if (key == "data" || key == "image_url" || key == "audio" || key == "video" || key == "base64") return;
        const auto text = value.get<std::string>();
        if (text.rfind("data:", 0) == 0) return;
        const size_t take = std::min(max_bytes - output.size(), text.size());
        output.append(text.data(), take);
        if (output.size() < max_bytes) output.push_back('\n');
    } else if (value.is_array()) {
        for (const auto & child : value) append_strings(child, output, max_bytes);
    } else if (value.is_object()) {
        for (auto it = value.begin(); it != value.end(); ++it) {
            if (it.key() == "data" || it.key() == "image_url" || it.key() == "audio" || it.key() == "video" || it.key() == "base64") continue;
            append_strings(it.value(), output, max_bytes, it.key());
        }
    }
}

struct sqlite_db {
    sqlite3 * handle = nullptr;
    explicit sqlite_db(const fs::path & path) {
        const auto filename = path.u8string();
        const int code = sqlite3_open_v2(filename.c_str(), &handle,
                SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE | SQLITE_OPEN_FULLMUTEX, nullptr);
        if (code != SQLITE_OK) {
            const std::string detail = handle ? sqlite3_errmsg(handle) : "allocation failed";
            if (handle) sqlite3_close(handle);
            handle = nullptr;
            throw std::runtime_error("memory archive database open failed: " + detail);
        }
        sqlite3_busy_timeout(handle, 5000);
        execute("PRAGMA journal_mode=WAL");
        execute("PRAGMA synchronous=FULL");
        execute("PRAGMA foreign_keys=ON");
        execute("PRAGMA trusted_schema=OFF");
        sqlite3_limit(handle, SQLITE_LIMIT_LENGTH, static_cast<int>(max_payload_bytes));
        execute(
            "CREATE TABLE IF NOT EXISTS branches ("
            "conversation_id TEXT NOT NULL, branch_id TEXT NOT NULL, parent_branch_id TEXT, fork_seq INTEGER NOT NULL DEFAULT 0, created_ms INTEGER NOT NULL, last_active_ms INTEGER NOT NULL DEFAULT 0,"
            "PRIMARY KEY(conversation_id,branch_id))"
        );
        bool has_last_active = false;
        sqlite3_stmt * branch_columns = nullptr;
        if (sqlite3_prepare_v2(handle, "PRAGMA table_info(branches)", -1, &branch_columns, nullptr) != SQLITE_OK)
            throw std::runtime_error("memory archive branch schema inspection failed");
        while (sqlite3_step(branch_columns) == SQLITE_ROW) {
            const auto * name = sqlite3_column_text(branch_columns, 1);
            if (name && std::string(reinterpret_cast<const char *>(name)) == "last_active_ms") {
                has_last_active = true;
                break;
            }
        }
        sqlite3_finalize(branch_columns);
        if (!has_last_active) execute("ALTER TABLE branches ADD COLUMN last_active_ms INTEGER NOT NULL DEFAULT 0");
        execute(
            "CREATE TABLE IF NOT EXISTS blobs ("
            "sha256 TEXT PRIMARY KEY, relative_path TEXT NOT NULL, raw_bytes INTEGER NOT NULL, compressed_bytes INTEGER NOT NULL)"
        );
        execute(
            "CREATE TABLE IF NOT EXISTS events ("
            "source_id TEXT PRIMARY KEY, payload_sha256 TEXT NOT NULL, blob_sha256 TEXT NOT NULL, role TEXT NOT NULL, kind TEXT NOT NULL, status TEXT NOT NULL,"
            "text TEXT NOT NULL, created_ms INTEGER NOT NULL, payload_schema_version INTEGER NOT NULL DEFAULT 1,"
            "FOREIGN KEY(blob_sha256) REFERENCES blobs(sha256))"
        );
        bool has_payload_schema_version = false;
        sqlite3_stmt * columns = nullptr;
        if (sqlite3_prepare_v2(handle, "PRAGMA table_info(events)", -1, &columns, nullptr) != SQLITE_OK)
            throw std::runtime_error("memory archive schema inspection failed");
        while (sqlite3_step(columns) == SQLITE_ROW) {
            const auto * name = sqlite3_column_text(columns, 1);
            if (name && std::string(reinterpret_cast<const char *>(name)) == "payload_schema_version") {
                has_payload_schema_version = true;
                break;
            }
        }
        sqlite3_finalize(columns);
        if (!has_payload_schema_version) execute("ALTER TABLE events ADD COLUMN payload_schema_version INTEGER NOT NULL DEFAULT 1");
        execute(
            "CREATE TABLE IF NOT EXISTS branch_events ("
            "conversation_id TEXT NOT NULL, branch_id TEXT NOT NULL, seq INTEGER NOT NULL, source_id TEXT NOT NULL,"
            "PRIMARY KEY(conversation_id,branch_id,seq), FOREIGN KEY(conversation_id,branch_id) REFERENCES branches(conversation_id,branch_id),"
            "FOREIGN KEY(source_id) REFERENCES events(source_id))"
        );
        execute("CREATE INDEX IF NOT EXISTS branch_events_source ON branch_events(source_id)");
        execute(
            "CREATE TABLE IF NOT EXISTS branch_archive_events ("
            "conversation_id TEXT NOT NULL, branch_id TEXT NOT NULL, source_id TEXT NOT NULL, visible_after_seq INTEGER NOT NULL DEFAULT 0,"
            "PRIMARY KEY(conversation_id,branch_id,source_id), FOREIGN KEY(conversation_id,branch_id) REFERENCES branches(conversation_id,branch_id),"
            "FOREIGN KEY(source_id) REFERENCES events(source_id))"
        );
        bool has_visibility_boundary = false;
        sqlite3_stmt * archive_columns = nullptr;
        if (sqlite3_prepare_v2(handle, "PRAGMA table_info(branch_archive_events)", -1, &archive_columns, nullptr) != SQLITE_OK)
            throw std::runtime_error("memory archive lineage schema inspection failed");
        while (sqlite3_step(archive_columns) == SQLITE_ROW) {
            const auto * name = sqlite3_column_text(archive_columns, 1);
            if (name && std::string(reinterpret_cast<const char *>(name)) == "visible_after_seq") {
                has_visibility_boundary = true;
                break;
            }
        }
        sqlite3_finalize(archive_columns);
        if (!has_visibility_boundary) {
            execute("ALTER TABLE branch_archive_events ADD COLUMN visible_after_seq INTEGER NOT NULL DEFAULT 0");
            // Older development archives did not record when compacted-away
            // sources became visible. Keep those records available; new writes
            // use the exact boundary below.
        }
        execute("CREATE INDEX IF NOT EXISTS branch_archive_source ON branch_archive_events(source_id)");
        execute("CREATE TABLE IF NOT EXISTS archive_meta (key TEXT PRIMARY KEY, value TEXT NOT NULL)");
        bool has_archive_lineage = false;
        sqlite3_stmt * meta = nullptr;
        if (sqlite3_prepare_v2(handle, "SELECT 1 FROM archive_meta WHERE key='branch-archive-v1'", -1, &meta, nullptr) != SQLITE_OK)
            throw std::runtime_error("memory archive lineage migration inspection failed");
        has_archive_lineage = sqlite3_step(meta) == SQLITE_ROW;
        sqlite3_finalize(meta);
        if (!has_archive_lineage) {
            execute("BEGIN IMMEDIATE");
            try {
                execute("INSERT OR IGNORE INTO branch_archive_events(conversation_id,branch_id,source_id) SELECT conversation_id,branch_id,source_id FROM branch_events");
                execute("INSERT OR REPLACE INTO archive_meta(key,value) VALUES('branch-archive-v1','1')");
                execute("COMMIT");
            } catch (...) { try { execute("ROLLBACK"); } catch (...) {} throw; }
        }
        execute("CREATE VIRTUAL TABLE IF NOT EXISTS event_fts USING fts5(source_id UNINDEXED, text, tokenize='unicode61 remove_diacritics 2')");
        execute("CREATE VIRTUAL TABLE IF NOT EXISTS event_fts_segments USING fts5(source_id UNINDEXED, byte_offset UNINDEXED, text, tokenize='unicode61 remove_diacritics 2')");
    }
    ~sqlite_db() { if (handle) sqlite3_close(handle); }
    sqlite_db(const sqlite_db &) = delete;
    sqlite_db & operator=(const sqlite_db &) = delete;
    void execute(const char * sql) {
        char * message = nullptr;
        const int code = sqlite3_exec(handle, sql, nullptr, nullptr, &message);
        if (code != SQLITE_OK) {
            const std::string detail = message ? message : sqlite3_errmsg(handle);
            sqlite3_free(message);
            throw std::runtime_error("memory archive SQL failed: " + detail);
        }
    }
};

struct statement {
    sqlite3_stmt * value = nullptr;
    statement(sqlite_db & db, const char * sql) {
        if (sqlite3_prepare_v2(db.handle, sql, -1, &value, nullptr) != SQLITE_OK)
            throw std::runtime_error(std::string("memory archive SQL prepare failed: ") + sqlite3_errmsg(db.handle));
    }
    ~statement() { if (value) sqlite3_finalize(value); }
    statement(const statement &) = delete;
    statement & operator=(const statement &) = delete;
};

void bind_text(sqlite3_stmt * stmt, int index, const std::string & text) {
    if (sqlite3_bind_text(stmt, index, text.data(), static_cast<int>(text.size()), SQLITE_TRANSIENT) != SQLITE_OK)
        throw std::runtime_error("memory archive SQL text bind failed");
}

uint64_t sql_u64(sqlite_db & db, const char * sql) {
    statement stmt(db, sql);
    if (sqlite3_step(stmt.value) != SQLITE_ROW) throw std::runtime_error("memory archive SQL count failed");
    return static_cast<uint64_t>(sqlite3_column_int64(stmt.value, 0));
}

void fsync_file(const fs::path & path) {
#if defined(_WIN32)
    HANDLE file = CreateFileW(path.c_str(), GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) throw std::runtime_error("memory archive temporary blob cannot be opened for flush");
    const bool ok = FlushFileBuffers(file) != 0;
    CloseHandle(file);
    if (!ok) throw std::runtime_error("memory archive temporary blob flush failed");
#else
    const int file = ::open(path.c_str(), O_RDONLY);
    if (file < 0) throw std::runtime_error("memory archive temporary blob cannot be opened for fsync");
    const bool ok = ::fsync(file) == 0;
    ::close(file);
    if (!ok) throw std::runtime_error("memory archive temporary blob fsync failed");
#endif
}

void write_blob_atomic(const fs::path & destination, const std::vector<unsigned char> & bytes) {
    fs::create_directories(destination.parent_path());
    if (fs::exists(destination)) return;
    const auto nonce = std::chrono::steady_clock::now().time_since_epoch().count();
    fs::path temporary = destination;
    temporary += ".tmp-" + std::to_string(nonce) + "-" + std::to_string(std::hash<std::thread::id>{}(std::this_thread::get_id()));
    {
        std::ofstream output(temporary, std::ios::binary | std::ios::trunc);
        if (!output) throw std::runtime_error("memory archive temporary blob cannot be created");
        output.write(reinterpret_cast<const char *>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
        output.flush();
        if (!output) throw std::runtime_error("memory archive temporary blob write failed");
    }
    fsync_file(temporary);
    std::error_code ec;
    fs::rename(temporary, destination, ec);
    if (ec) {
        if (fs::exists(destination)) fs::remove(temporary, ec);
        else {
            fs::remove(temporary, ec);
            throw std::runtime_error("memory archive atomic blob publication failed");
        }
    }
}

std::vector<unsigned char> compress_payload(const std::string & payload) {
    if (payload.size() > max_payload_bytes || payload.size() > std::numeric_limits<mz_ulong>::max())
        throw std::runtime_error("memory archive source exceeds the per-record size limit");
    const auto bound = mz_compressBound(static_cast<mz_ulong>(payload.size()));
    std::vector<unsigned char> compressed(static_cast<size_t>(bound));
    mz_ulong length = bound;
    const int result = mz_compress2(compressed.data(), &length,
            reinterpret_cast<const unsigned char *>(payload.data()), static_cast<mz_ulong>(payload.size()), MZ_BEST_SPEED);
    if (result != MZ_OK) throw std::runtime_error("memory archive compression failed");
    compressed.resize(static_cast<size_t>(length));
    return compressed;
}

std::string read_blob(const fs::path & path, uint64_t expected_raw, const std::string & expected_hash) {
    if (expected_raw > max_payload_bytes) throw std::runtime_error("memory archive record exceeds the read limit");
    const auto compressed_size = fs::file_size(path);
    if (compressed_size == 0 || compressed_size > max_payload_bytes + 1024 * 1024)
        throw std::runtime_error("memory archive blob size is invalid");
    std::vector<unsigned char> compressed(static_cast<size_t>(compressed_size));
    std::ifstream input(path, std::ios::binary);
    if (!input) throw std::runtime_error("memory archive blob is unavailable");
    input.read(reinterpret_cast<char *>(compressed.data()), static_cast<std::streamsize>(compressed.size()));
    if (!input || static_cast<size_t>(input.gcount()) != compressed.size()) throw std::runtime_error("memory archive blob read was incomplete");
    std::string result(static_cast<size_t>(expected_raw), '\0');
    mz_ulong result_size = static_cast<mz_ulong>(result.size());
    if (mz_uncompress(reinterpret_cast<unsigned char *>(result.data()), &result_size, compressed.data(), static_cast<mz_ulong>(compressed.size())) != MZ_OK || result_size != expected_raw)
        throw std::runtime_error("memory archive blob decompression or size validation failed");
    if (digest(result) != expected_hash) throw std::runtime_error("memory archive blob SHA-256 mismatch");
    return result;
}

fs::path blob_path(const fs::path & profile, const std::string & hash) {
    return profile / "blobs" / hash.substr(0, 2) / (hash + ".deflate");
}

void begin(sqlite_db & db) { db.execute("BEGIN IMMEDIATE"); }
void commit(sqlite_db & db) { db.execute("COMMIT"); }
void rollback(sqlite_db & db) noexcept { try { db.execute("ROLLBACK"); } catch (...) {} }

uint64_t archive_used_bytes(sqlite_db & db, const fs::path & directory) {
    (void) db;
    // Count the physical profile tree, including orphaned blobs left by a
    // crash between durable blob publication and SQLite commit. Counting only
    // indexed blobs would make those bytes invisible to the quota.
    uint64_t bytes = 0;
    std::error_code ec;
    for (fs::recursive_directory_iterator it(directory, fs::directory_options::skip_permission_denied, ec), end; it != end; it.increment(ec)) {
        if (ec) { ec.clear(); continue; }
        if (!it->is_regular_file(ec) || ec) { ec.clear(); continue; }
        const auto size = it->file_size(ec);
        if (ec) { ec.clear(); continue; }
        if (size > std::numeric_limits<uint64_t>::max() - bytes) return std::numeric_limits<uint64_t>::max();
        bytes += size;
    }
    return bytes;
}

std::string quote_fts_query(const std::string & query) {
    static const std::set<std::string> stop_words = {
        "a", "an", "and", "are", "as", "at", "be", "but", "by", "can", "could",
        "did", "do", "does", "for", "from", "had", "has", "have", "he", "her",
        "here", "hers", "him", "his", "how", "if", "in", "into", "is", "it",
        "its", "me", "my", "of", "on", "or", "our", "ours", "please", "she",
        "should", "that", "the", "their", "them", "there", "they", "this", "to",
        "was", "we", "were", "what", "when", "where", "which", "who", "will",
        "with", "would", "you", "your",
    };
    std::vector<std::string> raw_terms;
    std::string current;
    for (const unsigned char c : query) {
        if (std::isalnum(c) || c >= 0x80 || c == '_') current.push_back(static_cast<char>(c));
        else if (!current.empty()) { raw_terms.push_back(std::move(current)); current.clear(); }
        if (raw_terms.size() >= 128) break;
    }
    if (!current.empty() && raw_terms.size() < 128) raw_terms.push_back(std::move(current));

    std::vector<std::string> prioritized;
    std::set<std::string> seen;
    for (const auto & term : raw_terms) {
        if (term.size() < 2) continue;
        std::string folded = term;
        std::transform(folded.begin(), folded.end(), folded.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        if (stop_words.count(folded) || !seen.insert(folded).second) continue;
        prioritized.push_back(term);
    }
    if (prioritized.empty()) {
        for (const auto & term : raw_terms) {
            if (term.size() < 2) continue;
            std::string folded = term;
            std::transform(folded.begin(), folded.end(), folded.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            if (seen.insert(folded).second) prioritized.push_back(term);
        }
    }
    if (prioritized.size() > 24) {
        std::stable_sort(prioritized.begin(), prioritized.end(), [](const std::string & a, const std::string & b) {
            auto has_digit = [](const std::string & s) {
                return std::any_of(s.begin(), s.end(), [](unsigned char c) { return std::isdigit(c) != 0; });
            };
            const bool da = has_digit(a);
            const bool db = has_digit(b);
            if (da != db) return da > db;
            return a.size() > b.size();
        });
        prioritized.resize(24);
    }
    std::string result;
    for (const auto & term : prioritized) {
        if (!result.empty()) result += " OR ";
        result += '"';
        for (const char c : term) { if (c == '"') result += '"'; result += c; }
        result += '"';
    }
    return result;
}

void index_event_text(sqlite_db & db, const std::string & source_id, const std::string & text) {
    constexpr size_t segment_bytes = 32 * 1024;
    constexpr size_t overlap_bytes = 256;
    size_t start = 0;
    do {
        size_t end = std::min(text.size(), start + segment_bytes);
        while (end < text.size() && end > start && (static_cast<unsigned char>(text[end]) & 0xc0) == 0x80) ++end;
        const auto segment = text.substr(start, end - start);
        statement fts(db, "INSERT INTO event_fts_segments(source_id,byte_offset,text) VALUES(?1,?2,?3)");
        bind_text(fts.value, 1, source_id);
        sqlite3_bind_int64(fts.value, 2, static_cast<sqlite3_int64>(start));
        bind_text(fts.value, 3, segment);
        if (sqlite3_step(fts.value) != SQLITE_DONE) throw std::runtime_error("memory archive segmented search index write failed");
        if (end >= text.size()) break;
        start = end > overlap_bytes ? end - overlap_bytes : end;
        while (start > 0 && start < text.size() && (static_cast<unsigned char>(text[start]) & 0xc0) == 0x80) --start;
        if (start >= end) start = end;
    } while (start < text.size());
}

struct stored_event {
    std::string source_id;
    std::string payload_hash;
    std::string role;
    std::string kind;
    std::string text;
};

std::vector<stored_event> branch_events(sqlite_db & db, const std::string & conversation, const std::string & branch) {
    statement stmt(db,
        "SELECT e.source_id,e.payload_sha256,e.role,e.kind,e.text FROM branch_events b JOIN events e ON e.source_id=b.source_id "
        "WHERE b.conversation_id=?1 AND b.branch_id=?2 ORDER BY b.seq");
    bind_text(stmt.value, 1, conversation);
    bind_text(stmt.value, 2, branch);
    std::vector<stored_event> result;
    while (sqlite3_step(stmt.value) == SQLITE_ROW) {
        auto col = [&](int i) { const auto * p = sqlite3_column_text(stmt.value, i); return p ? std::string(reinterpret_cast<const char *>(p)) : std::string(); };
        result.push_back({col(0), col(1), col(2), col(3), col(4)});
    }
    return result;
}

json normalize_assistant_echo(const json & message) {
    if (!message.is_object()) return message;
    json copy = message;
    copy.erase("reasoning_content");
    for (const auto * key : {"name", "tool_call_id"}) {
        if (copy.contains(key) && (copy.at(key).is_null() || (copy.at(key).is_string() && copy.at(key).get<std::string>().empty()))) {
            copy.erase(key);
        }
    }
    if (copy.contains("tool_calls") && (copy.at("tool_calls").is_null() || (copy.at("tool_calls").is_array() && copy.at("tool_calls").empty()))) {
        copy.erase("tool_calls");
    }
    if (!copy.contains("content") || copy.at("content").is_null()) copy["content"] = "";
    return copy;
}

bool assistant_echo_matches(
        sqlite_db & db,
        const fs::path & profile,
        const stored_event & saved,
        const json & incoming_msg) {
    if (saved.kind != "assistant_output" || !incoming_msg.is_object() || json_string(incoming_msg, "role") != "assistant") {
        return false;
    }
    if (incoming_msg.contains("reasoning_content") && incoming_msg.at("reasoning_content").is_string() &&
            !incoming_msg.at("reasoning_content").get<std::string>().empty()) {
        return false;
    }
    statement stmt(db, "SELECT e.payload_sha256,b.relative_path,b.raw_bytes FROM events e JOIN blobs b ON b.sha256=e.blob_sha256 WHERE e.source_id=?1");
    bind_text(stmt.value, 1, saved.source_id);
    if (sqlite3_step(stmt.value) != SQLITE_ROW) return false;
    const auto * hash_ptr = sqlite3_column_text(stmt.value, 0);
    const auto * path_ptr = sqlite3_column_text(stmt.value, 1);
    if (!hash_ptr || !path_ptr) return false;
    const auto raw_bytes = static_cast<uint64_t>(sqlite3_column_int64(stmt.value, 2));
    try {
        const auto saved_json = json::parse(read_blob(profile / fs::u8path(reinterpret_cast<const char *>(path_ptr)),
                raw_bytes, reinterpret_cast<const char *>(hash_ptr)));
        return normalize_assistant_echo(saved_json).dump() == normalize_assistant_echo(incoming_msg).dump();
    } catch (...) {
        return false;
    }
}

void link_branch_archive_event(sqlite_db & db, const std::string & conversation, const std::string & branch,
        const std::string & source_id, uint64_t visible_after_seq) {
    statement link(db, "INSERT OR IGNORE INTO branch_archive_events(conversation_id,branch_id,source_id,visible_after_seq) VALUES(?1,?2,?3,?4)");
    bind_text(link.value, 1, conversation);
    bind_text(link.value, 2, branch);
    bind_text(link.value, 3, source_id);
    sqlite3_bind_int64(link.value, 4, static_cast<sqlite3_int64>(visible_after_seq));
    if (sqlite3_step(link.value) != SQLITE_DONE) throw std::runtime_error("memory archive source lineage update failed");
}

std::string new_source_id(const std::string & profile_id, const std::string & conversation, const std::string & branch, uint64_t seq, const std::string & payload_hash) {
    return "evt-" + digest(profile_id + "\n" + conversation + "\n" + branch + "\n" + std::to_string(seq) + "\n" + payload_hash);
}

std::string new_auxiliary_source_id(const identity & id, const std::string & branch, const std::string & kind, const std::string & dedupe_key) {
    return "aux-" + digest(id.profile_id + "\n" + id.conversation_id + "\n" + branch + "\n" + kind + "\n" + dedupe_key);
}

bool insert_event(
        sqlite_db & db,
        const std::string & profile_id,
        const fs::path & profile,
        const fs::path & profile_root,
        uint64_t quota_bytes,
        uint64_t reserve_bytes,
        const std::string & conversation,
        const std::string & branch,
        uint64_t seq,
        const std::string & role,
        const std::string & kind,
        const std::string & status,
        const std::string & payload,
        const std::string & text,
        std::string & source_id,
        bool transcript_event = true,
        const std::string & forced_source_id = {}) {
    const std::string payload_hash = digest(payload);
    source_id = forced_source_id.empty()
            ? new_source_id(profile_id, conversation, branch, seq, payload_hash)
            : forced_source_id;
    if (transcript_event) {
        statement exists(db, "SELECT 1 FROM branch_events WHERE conversation_id=?1 AND branch_id=?2 AND seq=?3");
        bind_text(exists.value, 1, conversation);
        bind_text(exists.value, 2, branch);
        sqlite3_bind_int64(exists.value, 3, static_cast<sqlite3_int64>(seq));
        if (sqlite3_step(exists.value) == SQLITE_ROW) return false;
    }

    const auto relative = fs::path("blobs") / payload_hash.substr(0, 2) / (payload_hash + ".deflate");
    const auto path = profile / relative;
    uint64_t compressed_bytes = 0;
    bool blob_known = false;
    {
        statement blob(db, "SELECT compressed_bytes FROM blobs WHERE sha256=?1");
        bind_text(blob.value, 1, payload_hash);
        if (sqlite3_step(blob.value) == SQLITE_ROW) {
            compressed_bytes = static_cast<uint64_t>(sqlite3_column_int64(blob.value, 0));
            blob_known = true;
        }
    }

    std::vector<unsigned char> compressed;
    if (!blob_known) {
        compressed = compress_payload(payload);
        compressed_bytes = compressed.size();
        if (fs::exists(path)) {
            // A previous crash can leave an unindexed content-addressed blob.
            // Reuse it only after validating its raw hash and length.
            const auto existing = read_blob(path, payload.size(), payload_hash);
            (void) existing;
            compressed_bytes = fs::file_size(path);
        }
    } else if (!fs::is_regular_file(path)) {
        throw std::runtime_error("memory archive index refers to a missing content blob");
    }

    // Every new journal row grows SQLite and the FTS index, even when its
    // payload blob is deduplicated. Reserve those bytes on every event.
    const uint64_t index_estimate = static_cast<uint64_t>(text.size()) * 3 + 64 * 1024;
    const uint64_t blob_estimate = blob_known || fs::exists(path) ? 0 : compressed_bytes;
    const uint64_t used = archive_used_bytes(db, profile);
    if (used > quota_bytes || index_estimate > quota_bytes - used || blob_estimate > quota_bytes - used - index_estimate)
        throw std::runtime_error("memory archive profile quota reached; existing archive and prompt projection were preserved");
    std::error_code ec;
    const auto free = fs::space(profile_root, ec).available;
    if (ec || free < reserve_bytes || index_estimate > free - reserve_bytes || blob_estimate > free - reserve_bytes - index_estimate)
        throw std::runtime_error("memory archive free-space reserve would be crossed; existing archive and prompt projection were preserved");

    if (!blob_known) {
        if (!fs::exists(path)) write_blob_atomic(path, compressed);
        statement insert_blob(db, "INSERT OR IGNORE INTO blobs(sha256,relative_path,raw_bytes,compressed_bytes) VALUES(?1,?2,?3,?4)");
        bind_text(insert_blob.value, 1, payload_hash);
        bind_text(insert_blob.value, 2, relative.generic_u8string());
        sqlite3_bind_int64(insert_blob.value, 3, static_cast<sqlite3_int64>(payload.size()));
        sqlite3_bind_int64(insert_blob.value, 4, static_cast<sqlite3_int64>(compressed_bytes));
        if (sqlite3_step(insert_blob.value) != SQLITE_DONE) throw std::runtime_error("memory archive blob index failed");
    }

    {
        statement insert(db, "INSERT INTO events(source_id,payload_sha256,blob_sha256,role,kind,status,text,created_ms,payload_schema_version) VALUES(?1,?2,?3,?4,?5,?6,?7,?8,1)");
        bind_text(insert.value, 1, source_id);
        bind_text(insert.value, 2, payload_hash);
        bind_text(insert.value, 3, payload_hash);
        bind_text(insert.value, 4, role);
        bind_text(insert.value, 5, kind);
        bind_text(insert.value, 6, status);
        bind_text(insert.value, 7, text);
        const auto timestamp = std::stoll(now_ms());
        sqlite3_bind_int64(insert.value, 8, timestamp);
        if (sqlite3_step(insert.value) != SQLITE_DONE) throw std::runtime_error("memory archive event journal write failed");
    }
    if (transcript_event) {
        statement link(db, "INSERT INTO branch_events(conversation_id,branch_id,seq,source_id) VALUES(?1,?2,?3,?4)");
        bind_text(link.value, 1, conversation);
        bind_text(link.value, 2, branch);
        sqlite3_bind_int64(link.value, 3, static_cast<sqlite3_int64>(seq));
        bind_text(link.value, 4, source_id);
        if (sqlite3_step(link.value) != SQLITE_DONE) throw std::runtime_error("memory archive branch index write failed");
    }
    index_event_text(db, source_id, text);
    return true;
}

} // namespace

archive::archive()
    : archive(default_root(), env_u64("LLAMA_MEMORY_ARCHIVE_QUOTA_BYTES", default_quota_bytes),
            env_u64("LLAMA_MEMORY_ARCHIVE_RESERVE_BYTES", default_reserve_bytes)) {}

archive::archive(fs::path root, uint64_t quota_bytes, uint64_t reserve_bytes)
    : root_(std::move(root)), quota_bytes_(quota_bytes), reserve_bytes_(reserve_bytes) {}

fs::path archive::profile_dir(const identity & id) const {
    return root_ / digest(id.profile_id);
}

identity archive::identity_from_request(const std::map<std::string, std::string> & headers, const json & request) {
    identity result;
    result.profile_id = header_value(headers, "x-llama-profile-id");
    result.conversation_id = header_value(headers, "x-llama-conversation-id");
    result.branch_id = header_value(headers, "x-llama-branch-id");
    if (request.is_object() && request.contains("_llama_memory_archive") && request.at("_llama_memory_archive").is_object()) {
        const auto & saved = request.at("_llama_memory_archive");
        if (result.profile_id.empty()) result.profile_id = json_string(saved, "profile_id");
        if (result.conversation_id.empty()) result.conversation_id = json_string(saved, "conversation_id");
        if (result.branch_id.empty()) result.branch_id = json_string(saved, "branch_id");
        result.transcript_scoped = saved.contains("transcript_scoped") &&
                saved.at("transcript_scoped").is_boolean() && saved.at("transcript_scoped").get<bool>();
    }
    if (request.is_object() && request.contains("metadata") && request.at("metadata").is_object()) {
        const auto & meta = request.at("metadata");
        if (result.profile_id.empty()) result.profile_id = json_string(meta, "provider_profile_id");
        if (result.conversation_id.empty()) {
            for (const auto * key : {"conversation_id", "chat_id", "cache_chat_id"}) {
                result.conversation_id = json_string(meta, key);
                if (!result.conversation_id.empty()) break;
            }
        }
        if (result.branch_id.empty()) result.branch_id = json_string(meta, "branch_id");
    }
    if (result.conversation_id.empty() && request.is_object()) result.conversation_id = json_string(request, "conversation_id");
    if (result.profile_id.empty() && request.is_object()) result.profile_id = json_string(request, "profile_id");
    if (result.branch_id.empty() && request.is_object()) result.branch_id = json_string(request, "branch_id");
    // X-Conversation-Id is also used for per-model stream identity by some
    // clients. Prefer a stable transcript ID from metadata or the request
    // body so the durable archive follows a chat across model switches.
    if (result.conversation_id.empty()) result.conversation_id = header_value(headers, "x-conversation-id");
    if (result.conversation_id.empty() && request.is_object() && request.contains("messages") && request.at("messages").is_array()) {
        bool has_user_message = false;
        for (const auto & message : request.at("messages")) {
            if (message.is_object() && json_string(message, "role") == "user") {
                has_user_message = true;
                break;
            }
        }
        if (has_user_message) {
            // The identifier is a shared namespace, not an inferred chat ID.
            // capture_messages separates conversations by exact transcript
            // lineage and prevents ambiguous shorter prefixes from inheriting
            // branch-specific derived records.
            result.conversation_id = "anonymous-transcript-lineage-v1";
            result.transcript_scoped = true;
        }
    }
    if (result.profile_id.empty()) result.profile_id = "default";
    if (result.branch_id.empty()) result.branch_id = "main";
    if (!valid_identity_part(result.profile_id, 512) || !valid_identity_part(result.conversation_id, 1024) || !valid_identity_part(result.branch_id, 512)) return {};
    return result;
}

std::string archive::active_branch(const identity & id, std::string & error) {
    if (!id) { error = "profile and conversation ID are required"; return {}; }
    try {
        const auto profile = profile_dir(id);
        if (!fs::is_regular_file(profile / "archive.sqlite")) return id.branch_id;
        sqlite_db db(profile / "archive.sqlite");
        statement stmt(db,
            "SELECT branch_id FROM branches WHERE conversation_id=?1 "
            "ORDER BY last_active_ms DESC,created_ms DESC,branch_id LIMIT 1");
        bind_text(stmt.value, 1, id.conversation_id);
        if (sqlite3_step(stmt.value) != SQLITE_ROW) return id.branch_id;
        const auto * branch = sqlite3_column_text(stmt.value, 0);
        return branch ? reinterpret_cast<const char *>(branch) : id.branch_id;
    } catch (const std::exception & e) { error = e.what(); return {}; }
}

std::string extract_text(const json & value, size_t max_bytes) {
    std::string result;
    append_strings(value, result, max_bytes);
    return result;
}

std::string extract_requested_labeled_fields(const std::string & query, const std::string & source, size_t max_bytes) {
    if (query.empty() || source.empty() || max_bytes == 0) return {};

    std::vector<std::string> fields;
    std::set<std::string> seen_fields;
    std::string token;
    auto flush = [&]() {
        if (token.empty()) return;
        const auto letters = static_cast<size_t>(std::count_if(token.begin(), token.end(), [](unsigned char c) {
            return std::isalpha(c) != 0;
        }));
        const bool has_separator = token.find('_') != std::string::npos;
        if (((has_separator && letters >= 2) || letters >= 5) && seen_fields.insert(token).second) fields.push_back(token);
        token.clear();
    };
    for (const unsigned char c : query) {
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_') {
            token.push_back(static_cast<char>(std::tolower(c)));
        } else {
            flush();
        }
    }
    flush();
    if (fields.empty()) return {};

    auto aliases_for = [](const std::string & field) {
        if (field == "document_id" || field == "documentid") {
            return std::vector<std::string>{"document_id", "document id", "document marker", "record id"};
        }
        if (field == "source_path" || field == "sourcepath") {
            return std::vector<std::string>{"source_path", "source path"};
        }
        return std::vector<std::string>{field};
    };

    std::string lower_source = source;
    std::transform(lower_source.begin(), lower_source.end(), lower_source.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    std::string result;
    std::set<std::string> seen_lines;
    for (const auto & field : fields) {
        for (const auto & label : aliases_for(field)) {
            size_t pos = lower_source.find(label);
            while (pos != std::string::npos) {
                const bool left_boundary = pos == 0 ||
                        (!std::isalnum(static_cast<unsigned char>(lower_source[pos - 1])) && lower_source[pos - 1] != '_');
                size_t value_start = pos + label.size();
                while (value_start < source.size() && (source[value_start] == ' ' || source[value_start] == '\t')) ++value_start;
                if (left_boundary && value_start < source.size() && (source[value_start] == ':' || source[value_start] == '=')) {
                    ++value_start;
                    while (value_start < source.size() && (source[value_start] == ' ' || source[value_start] == '\t')) ++value_start;
                    size_t value_end = value_start;
                    while (value_end < source.size() && source[value_end] != '\n' && source[value_end] != '\r' && source[value_end] != ';') ++value_end;
                    size_t line_start = source.rfind('\n', pos);
                    line_start = line_start == std::string::npos ? 0 : line_start + 1;
                    size_t line_end = source.find_first_of("\r\n", value_end);
                    if (line_end == std::string::npos) line_end = source.size();
                    const std::string evidence = source.substr(line_start, line_end - line_start);
                    const size_t separator_bytes = result.empty() ? 0 : 1;
                    if (!evidence.empty() && seen_lines.insert(evidence).second && result.size() + separator_bytes <= max_bytes &&
                            evidence.size() <= max_bytes - result.size() - separator_bytes) {
                        if (separator_bytes) result.push_back('\n');
                        result += evidence;
                    }
                }
                pos = lower_source.find(label, pos + label.size());
            }
        }
    }
    return result;
}

std::string make_prompt_projection(
        const std::string & source_id,
        const std::string & task_text,
        const std::string & retrieved_evidence,
        size_t edge_bytes) {
    auto utf8_end = [](const std::string & text, size_t at) {
        at = std::min(at, text.size());
        while (at < text.size() && at > 0 && (static_cast<unsigned char>(text[at]) & 0xc0) == 0x80) ++at;
        return at;
    };
    auto utf8_start = [](const std::string & text, size_t at) {
        at = std::min(at, text.size());
        while (at > 0 && at < text.size() && (static_cast<unsigned char>(text[at]) & 0xc0) == 0x80) --at;
        return at;
    };

    std::string result = "[Runtime archive projection. The complete original user message is preserved as source " +
            source_id + ". Only the following opening/closing text and retrieved excerpts are present in this prompt; " +
            "the runtime has not evaluated omitted source text. The runtime may add relevant archived excerpts on later requests.]\n";
    edge_bytes = std::max<size_t>(1, edge_bytes);
    if (task_text.size() <= edge_bytes * 2) {
        result += task_text;
    } else {
        const size_t first_end = utf8_end(task_text, std::min(edge_bytes, task_text.size()));
        const size_t last_start = utf8_start(task_text, task_text.size() - edge_bytes);
        result.append(task_text.data(), first_end);
        result += "\n\n[Middle of the archived source omitted from this prompt.]\n\n";
        if (last_start < task_text.size()) result.append(task_text.data() + last_start, task_text.size() - last_start);
    }
    if (!retrieved_evidence.empty()) result += "\n\n" + retrieved_evidence;
    return result;
}

std::vector<text_chunk> split_text_chunks(const std::string & text, size_t target_bytes) {
    std::vector<text_chunk> result;
    if (text.empty()) return result;
    target_bytes = std::max<size_t>(1, target_bytes);
    size_t start = 0;
    while (start < text.size()) {
        size_t end = std::min(text.size(), start + target_bytes);
        while (end < text.size() && end > start && (static_cast<unsigned char>(text[end]) & 0xc0) == 0x80) ++end;
        if (end < text.size()) {
            const size_t search_floor = start + (end - start) / 2;
            const size_t newline = text.rfind('\n', end - 1);
            if (newline != std::string::npos && newline >= search_floor && newline >= start) end = newline + 1;
        }
        if (end <= start) {
            end = std::min(text.size(), start + 1);
            while (end < text.size() && (static_cast<unsigned char>(text[end]) & 0xc0) == 0x80) ++end;
        }
        result.push_back({static_cast<uint64_t>(start), text.substr(start, end - start)});
        start = end;
    }
    return result;
}

capture_result archive::capture_messages(const identity & id, const json & messages) {
    capture_result result;
    if (!id || !messages.is_array()) return result;
    result.enabled = true;
    result.branch_id = id.branch_id;
    try {
        fs::create_directories(profile_dir(id));
        const auto profile = profile_dir(id);
        sqlite_db db(profile / "archive.sqlite");

        std::vector<json> incoming;
        std::vector<std::string> hashes;
        std::vector<std::string> roles;
        std::vector<std::string> kinds;
        std::vector<std::string> texts;
        incoming.reserve(messages.size());
        for (const auto & message : messages) {
            const std::string raw = message.dump();
            incoming.push_back(message);
            hashes.push_back(digest(raw));
            roles.push_back(message.is_object() ? json_string(message, "role") : "unknown");
            texts.push_back(extract_text(message, max_payload_bytes));
            kinds.push_back(texts.back().find("This conversation was compacted.") != std::string::npos ? "compaction_summary" : "message");
        }

        struct candidate { std::string branch; std::vector<stored_event> events; size_t common = 0; bool full_prefix = false; };
        std::vector<candidate> candidates;
        {
            statement list(db, "SELECT branch_id FROM branches WHERE conversation_id=?1");
            bind_text(list.value, 1, id.conversation_id);
            while (sqlite3_step(list.value) == SQLITE_ROW) {
                const auto * name = sqlite3_column_text(list.value, 0);
                if (!name) continue;
                candidate item;
                item.branch = reinterpret_cast<const char *>(name);
                item.events = branch_events(db, id.conversation_id, item.branch);
                while (item.common < item.events.size() && item.common < hashes.size() &&
                        (item.events[item.common].payload_hash == hashes[item.common] ||
                         assistant_echo_matches(db, profile, item.events[item.common], incoming[item.common]))) {
                    ++item.common;
                }
                item.full_prefix = item.common == std::min(item.events.size(), hashes.size());
                candidates.push_back(std::move(item));
            }
        }

        candidate * best = nullptr;
        for (auto & item : candidates) {
            if (item.full_prefix && item.events.size() <= hashes.size() && (!best || item.events.size() > best->events.size())) best = &item;
        }
        if (best) {
            result.branch_id = best->branch;
            if (hashes.size() < best->events.size()) {
                result.is_prefix_only = true;
                for (size_t i = 0; i < hashes.size(); ++i) result.source_ids.push_back(best->events[i].source_id);
                statement active(db, "UPDATE branches SET last_active_ms=MAX(?1,(SELECT COALESCE(MAX(last_active_ms),0)+1 FROM branches WHERE conversation_id=?2)) WHERE conversation_id=?2 AND branch_id=?3");
                sqlite3_bind_int64(active.value, 1, std::stoll(now_ms()));
                bind_text(active.value, 2, id.conversation_id);
                bind_text(active.value, 3, result.branch_id);
                if (sqlite3_step(active.value) != SQLITE_DONE) throw std::runtime_error("memory archive branch activity update failed");
                return result;
            }
            begin(db);
            try {
                for (size_t i = 0; i < best->events.size(); ++i) result.source_ids.push_back(best->events[i].source_id);
                uint64_t seq = best->events.size();
                for (size_t i = best->events.size(); i < incoming.size(); ++i, ++seq) {
                    std::string source;
                    insert_event(db, id.profile_id, profile, root_, quota_bytes_, reserve_bytes_, id.conversation_id, result.branch_id, seq,
                            roles[i], kinds[i], status_for(incoming[i]), incoming[i].dump(), texts[i], source);
                    link_branch_archive_event(db, id.conversation_id, result.branch_id, source, seq);
                    result.source_ids.push_back(std::move(source));
                }
                statement active(db, "UPDATE branches SET last_active_ms=MAX(?1,(SELECT COALESCE(MAX(last_active_ms),0)+1 FROM branches WHERE conversation_id=?2)) WHERE conversation_id=?2 AND branch_id=?3");
                sqlite3_bind_int64(active.value, 1, std::stoll(now_ms()));
                bind_text(active.value, 2, id.conversation_id);
                bind_text(active.value, 3, result.branch_id);
                if (sqlite3_step(active.value) != SQLITE_DONE) throw std::runtime_error("memory archive branch activity update failed");
                commit(db);
                return result;
            } catch (...) { rollback(db); throw; }
        }

        // No saved branch is a prefix of this prompt. Fork at the longest
        // unchanged event prefix; the old transcript and branch stay intact.
        candidate * parent = nullptr;
        for (auto & item : candidates) if (!parent || item.common > parent->common || (item.common == parent->common && item.events.size() > parent->events.size())) parent = &item;
        const size_t common = parent ? parent->common : 0;
        const std::string parent_id = parent ? parent->branch : id.branch_id;
        size_t compaction_seq = hashes.size();
        for (size_t i = common; i < kinds.size(); ++i) {
            if (kinds[i] == "compaction_summary") {
                compaction_seq = i;
                break;
            }
        }
        const bool is_compaction_projection = compaction_seq < hashes.size();
        const bool ambiguous_anonymous_prefix = id.transcript_scoped && parent &&
                common == hashes.size() && parent->events.size() > hashes.size();
        std::string fork_seed = parent_id + "\n" + std::to_string(common);
        if (ambiguous_anonymous_prefix) fork_seed += "\nnew-anonymous-prefix:" + anonymous_branch_nonce();
        for (size_t i = common; i < hashes.size(); ++i) fork_seed += "\n" + hashes[i];
        std::string branch = common == 0 && !parent && id.branch_id == "main" ? "main" : "branch-" + digest(fork_seed).substr(0, 32);
        result.branch_id = branch;
        begin(db);
        try {
            {
                statement create(db, "INSERT OR IGNORE INTO branches(conversation_id,branch_id,parent_branch_id,fork_seq,created_ms,last_active_ms) VALUES(?1,?2,?3,?4,?5,?5)");
                bind_text(create.value, 1, id.conversation_id);
                bind_text(create.value, 2, branch);
                if (parent) bind_text(create.value, 3, parent_id); else sqlite3_bind_null(create.value, 3);
                sqlite3_bind_int64(create.value, 4, static_cast<sqlite3_int64>(common));
                sqlite3_bind_int64(create.value, 5, std::stoll(now_ms()));
                if (sqlite3_step(create.value) != SQLITE_DONE) throw std::runtime_error("memory archive branch creation failed");
            }
            if (parent) {
                statement copy(db, "INSERT OR IGNORE INTO branch_events(conversation_id,branch_id,seq,source_id) SELECT conversation_id,?1,seq,source_id FROM branch_events WHERE conversation_id=?2 AND branch_id=?3 AND seq<?4 ORDER BY seq");
                bind_text(copy.value, 1, branch);
                bind_text(copy.value, 2, id.conversation_id);
                bind_text(copy.value, 3, parent_id);
                sqlite3_bind_int64(copy.value, 4, static_cast<sqlite3_int64>(common));
                if (sqlite3_step(copy.value) != SQLITE_DONE) throw std::runtime_error("memory archive branch prefix copy failed");
                if (ambiguous_anonymous_prefix) {
                    // Copy only exact transcript events in the common prefix.
                    // Derived notes/projections from the longer parent branch
                    // are not evidence that this shorter anonymous transcript
                    // belongs to the same chat.
                    for (size_t i = 0; i < common && i < parent->events.size(); ++i) {
                        link_branch_archive_event(db, id.conversation_id, branch,
                                parent->events[i].source_id, i);
                    }
                    result.is_prefix_only = true;
                } else if (is_compaction_projection) {
                    statement archive_list(db, "SELECT source_id FROM branch_archive_events WHERE conversation_id=?1 AND branch_id=?2");
                    bind_text(archive_list.value, 1, id.conversation_id);
                    bind_text(archive_list.value, 2, parent_id);
                    while (sqlite3_step(archive_list.value) == SQLITE_ROW) {
                        const auto * source = sqlite3_column_text(archive_list.value, 0);
                        if (!source) continue;
                        const std::string source_id(reinterpret_cast<const char *>(source));
                        uint64_t visible_after = compaction_seq;
                        const auto parent_event = std::find_if(parent->events.begin(), parent->events.end(), [&](const stored_event & event) {
                            return event.source_id == source_id;
                        });
                        if (parent_event != parent->events.end()) {
                            for (size_t i = compaction_seq; i < hashes.size(); ++i) {
                                if (hashes[i] == parent_event->payload_hash) {
                                    visible_after = i;
                                    break;
                                }
                            }
                        }
                        link_branch_archive_event(db, id.conversation_id, branch, source_id, visible_after);
                    }
                } else {
                    // Auxiliary event boundary N means visible after the first
                    // N transcript messages. A child sharing exactly N messages
                    // must inherit it; strict comparison loses projections and
                    // notes on ordinary agent-tool continuations.
                    statement archive_copy(db, "INSERT OR IGNORE INTO branch_archive_events(conversation_id,branch_id,source_id,visible_after_seq) SELECT conversation_id,?1,source_id,visible_after_seq FROM branch_archive_events WHERE conversation_id=?2 AND branch_id=?3 AND visible_after_seq<=?4");
                    bind_text(archive_copy.value, 1, branch);
                    bind_text(archive_copy.value, 2, id.conversation_id);
                    bind_text(archive_copy.value, 3, parent_id);
                    sqlite3_bind_int64(archive_copy.value, 4, static_cast<sqlite3_int64>(common));
                    if (sqlite3_step(archive_copy.value) != SQLITE_DONE) throw std::runtime_error("memory archive branch source prefix copy failed");
                }
                for (size_t i = 0; i < common; ++i) result.source_ids.push_back(parent->events[i].source_id);
            }
            for (size_t i = common; i < incoming.size(); ++i) {
                std::string source;
                insert_event(db, id.profile_id, profile, root_, quota_bytes_, reserve_bytes_, id.conversation_id, branch, i,
                        roles[i], kinds[i], status_for(incoming[i]), incoming[i].dump(), texts[i], source);
                link_branch_archive_event(db, id.conversation_id, branch, source, i);
                result.source_ids.push_back(std::move(source));
            }
            statement active(db, "UPDATE branches SET last_active_ms=MAX(?1,(SELECT COALESCE(MAX(last_active_ms),0)+1 FROM branches WHERE conversation_id=?2)) WHERE conversation_id=?2 AND branch_id=?3");
            sqlite3_bind_int64(active.value, 1, std::stoll(now_ms()));
            bind_text(active.value, 2, id.conversation_id);
            bind_text(active.value, 3, result.branch_id);
            if (sqlite3_step(active.value) != SQLITE_DONE) throw std::runtime_error("memory archive branch activity update failed");
            commit(db);
        } catch (...) { rollback(db); throw; }
    } catch (const std::exception & e) {
        result.error = e.what();
    }
    return result;
}

bool archive::append_event(
        const identity & id,
        const std::string & branch_id,
        const std::string & role,
        const std::string & kind,
        const std::string & status,
        const json & payload,
        std::string & source_id,
        std::string & error) {
    if (!id || !valid_identity_part(branch_id, 512)) return false;
    try {
        const auto profile = profile_dir(id);
        fs::create_directories(profile);
        sqlite_db db(profile / "archive.sqlite");
        begin(db);
        try {
            {
                statement create(db, "INSERT OR IGNORE INTO branches(conversation_id,branch_id,parent_branch_id,fork_seq,created_ms,last_active_ms) VALUES(?1,?2,NULL,0,?3,?3)");
                bind_text(create.value, 1, id.conversation_id);
                bind_text(create.value, 2, branch_id);
                sqlite3_bind_int64(create.value, 3, std::stoll(now_ms()));
                if (sqlite3_step(create.value) != SQLITE_DONE) throw std::runtime_error("memory archive branch ensure failed");
            }
            statement next(db, "SELECT COALESCE(MAX(seq)+1,0) FROM branch_events WHERE conversation_id=?1 AND branch_id=?2");
            bind_text(next.value, 1, id.conversation_id);
            bind_text(next.value, 2, branch_id);
            if (sqlite3_step(next.value) != SQLITE_ROW) throw std::runtime_error("memory archive sequence lookup failed");
            const uint64_t seq = static_cast<uint64_t>(sqlite3_column_int64(next.value, 0));
            const auto text = extract_text(payload, max_payload_bytes);
            insert_event(db, id.profile_id, profile, root_, quota_bytes_, reserve_bytes_, id.conversation_id, branch_id, seq,
                    role, kind, status, payload.dump(), text, source_id);
            link_branch_archive_event(db, id.conversation_id, branch_id, source_id, seq);
            statement active(db, "UPDATE branches SET last_active_ms=MAX(?1,(SELECT COALESCE(MAX(last_active_ms),0)+1 FROM branches WHERE conversation_id=?2)) WHERE conversation_id=?2 AND branch_id=?3");
            sqlite3_bind_int64(active.value, 1, std::stoll(now_ms()));
            bind_text(active.value, 2, id.conversation_id);
            bind_text(active.value, 3, branch_id);
            if (sqlite3_step(active.value) != SQLITE_DONE) throw std::runtime_error("memory archive branch activity update failed");
            commit(db);
            return true;
        } catch (...) { rollback(db); throw; }
    } catch (const std::exception & e) {
        error = e.what();
        return false;
    }
}

bool archive::append_auxiliary_event(
        const identity & id,
        const std::string & branch_id,
        const std::string & role,
        const std::string & kind,
        const std::string & status,
        const std::string & dedupe_key,
        const json & payload,
        std::string & source_id,
        std::string & error) {
    if (!id || !valid_identity_part(branch_id, 512) || dedupe_key.empty() || dedupe_key.size() > 4096) {
        error = "profile, conversation, branch and a bounded auxiliary-event key are required";
        return false;
    }
    try {
        const auto profile = profile_dir(id);
        fs::create_directories(profile);
        sqlite_db db(profile / "archive.sqlite");
        const std::string payload_text = payload.dump();
        const std::string indexed_text = extract_text(payload, max_payload_bytes);
        const std::string stable_id = new_auxiliary_source_id(id, branch_id, kind, dedupe_key);
        begin(db);
        try {
            {
                statement create(db, "INSERT OR IGNORE INTO branches(conversation_id,branch_id,parent_branch_id,fork_seq,created_ms,last_active_ms) VALUES(?1,?2,NULL,0,?3,?3)");
                bind_text(create.value, 1, id.conversation_id);
                bind_text(create.value, 2, branch_id);
                sqlite3_bind_int64(create.value, 3, std::stoll(now_ms()));
                if (sqlite3_step(create.value) != SQLITE_DONE) throw std::runtime_error("memory archive auxiliary branch ensure failed");
            }

            uint64_t visible_after = 0;
            {
                statement next(db, "SELECT COALESCE(MAX(seq)+1,0) FROM branch_events WHERE conversation_id=?1 AND branch_id=?2");
                bind_text(next.value, 1, id.conversation_id);
                bind_text(next.value, 2, branch_id);
                if (sqlite3_step(next.value) != SQLITE_ROW) throw std::runtime_error("memory archive auxiliary boundary lookup failed");
                visible_after = static_cast<uint64_t>(sqlite3_column_int64(next.value, 0));
            }

            bool exists = false;
            {
                statement present(db, "SELECT 1 FROM events WHERE source_id=?1");
                bind_text(present.value, 1, stable_id);
                exists = sqlite3_step(present.value) == SQLITE_ROW;
            }
            if (!exists) {
                insert_event(db, id.profile_id, profile, root_, quota_bytes_, reserve_bytes_,
                        id.conversation_id, branch_id, 0, role, kind, status,
                        payload_text, indexed_text, source_id, false, stable_id);
            } else {
                source_id = stable_id;
            }
            link_branch_archive_event(db, id.conversation_id, branch_id, source_id, visible_after);
            statement active(db, "UPDATE branches SET last_active_ms=MAX(?1,(SELECT COALESCE(MAX(last_active_ms),0)+1 FROM branches WHERE conversation_id=?2)) WHERE conversation_id=?2 AND branch_id=?3");
            sqlite3_bind_int64(active.value, 1, std::stoll(now_ms()));
            bind_text(active.value, 2, id.conversation_id);
            bind_text(active.value, 3, branch_id);
            if (sqlite3_step(active.value) != SQLITE_DONE) throw std::runtime_error("memory archive auxiliary branch activity update failed");
            commit(db);
            return true;
        } catch (...) { rollback(db); throw; }
    } catch (const std::exception & e) {
        error = e.what();
        return false;
    }
}

bool archive::get_auxiliary_event(
        const identity & id,
        const std::string & branch_id,
        const std::string & kind,
        const std::string & dedupe_key,
        json & payload,
        std::string & source_id,
        std::string & error) {
    if (!id || !valid_identity_part(branch_id, 512) || dedupe_key.empty() || dedupe_key.size() > 4096) {
        error = "profile, conversation, branch and a bounded auxiliary-event key are required";
        return false;
    }
    try {
        const auto profile = profile_dir(id);
        if (!fs::is_regular_file(profile / "archive.sqlite")) return false;
        bool linked = false;
        {
            sqlite_db db(profile / "archive.sqlite");
            // Auxiliary source IDs include the branch where they were created.
            // A child branch can inherit the source link while keeping the
            // original ID, so search only this branch's ancestry for its ID.
            // Sibling branches remain invisible.
            std::string ancestor = branch_id;
            std::set<std::string> visited;
            for (size_t depth = 0; depth < 1024 && !ancestor.empty() && visited.insert(ancestor).second; ++depth) {
                const auto candidate_source = new_auxiliary_source_id(id, ancestor, kind, dedupe_key);
                statement find(db,
                        "SELECT 1 FROM events e JOIN branch_archive_events b ON b.source_id=e.source_id "
                        "WHERE e.source_id=?1 AND e.kind=?2 AND b.conversation_id=?3 AND b.branch_id=?4");
                bind_text(find.value, 1, candidate_source);
                bind_text(find.value, 2, kind);
                bind_text(find.value, 3, id.conversation_id);
                bind_text(find.value, 4, branch_id);
                if (sqlite3_step(find.value) == SQLITE_ROW) {
                    source_id = candidate_source;
                    linked = true;
                    break;
                }
                statement parent(db, "SELECT parent_branch_id FROM branches WHERE conversation_id=?1 AND branch_id=?2");
                bind_text(parent.value, 1, id.conversation_id);
                bind_text(parent.value, 2, ancestor);
                if (sqlite3_step(parent.value) != SQLITE_ROW) break;
                const auto * parent_name = sqlite3_column_text(parent.value, 0);
                ancestor = parent_name ? reinterpret_cast<const char *>(parent_name) : std::string();
            }
        }
        if (!linked) { source_id.clear(); return false; }
        return get_json(id, branch_id, source_id, payload, error);
    } catch (const std::exception & e) {
        error = e.what();
        source_id.clear();
        return false;
    }
}

bool archive::get_latest_auxiliary_event(
        const identity & id,
        const std::string & branch_id,
        const std::string & kind,
        json & payload,
        std::string & source_id,
        std::string & error) {
    if (!id || !valid_identity_part(branch_id, 512) || !valid_identity_part(kind, 128)) {
        error = "profile, conversation, branch and event kind are required";
        return false;
    }
    try {
        const auto profile = profile_dir(id);
        if (!fs::is_regular_file(profile / "archive.sqlite")) return false;
        {
            sqlite_db db(profile / "archive.sqlite");
            statement latest(db,
                "SELECT e.source_id FROM events e JOIN branch_archive_events b ON b.source_id=e.source_id "
                "WHERE b.conversation_id=?1 AND b.branch_id=?2 AND e.kind=?3 "
                "ORDER BY b.visible_after_seq DESC,e.created_ms DESC,e.source_id DESC LIMIT 1");
            bind_text(latest.value, 1, id.conversation_id);
            bind_text(latest.value, 2, branch_id);
            bind_text(latest.value, 3, kind);
            if (sqlite3_step(latest.value) != SQLITE_ROW) return false;
            const auto * value = sqlite3_column_text(latest.value, 0);
            source_id = value ? reinterpret_cast<const char *>(value) : std::string();
        }
        if (source_id.empty()) return false;
        return get_json(id, branch_id, source_id, payload, error);
    } catch (const std::exception & e) {
        error = e.what();
        source_id.clear();
        return false;
    }
}

std::vector<search_hit> archive::search(
        const identity & id,
        const std::string & branch_id,
        const std::string & query,
        const std::set<std::string> & excluded_source_ids,
        size_t limit,
        std::string & error) {
    std::vector<search_hit> result;
    if (!id || branch_id.empty() || query.empty() || limit == 0) return result;
    try {
        const auto profile = profile_dir(id);
        if (!fs::is_regular_file(profile / "archive.sqlite")) return result;
        sqlite_db db(profile / "archive.sqlite");
        const auto match = quote_fts_query(query);
        if (match.empty()) return result;
        if (excluded_source_ids.size() > 30000) throw std::runtime_error("memory archive query has too many already-visible source IDs");
        std::set<std::string> seen_sources;
        auto collect = [&](bool segmented) {
            if (result.size() >= limit) return;
            std::string sql;
            if (segmented) {
                sql =
                    "SELECT event_fts_segments.source_id,e.role,e.kind,event_fts_segments.text,event_fts_segments.byte_offset,bm25(event_fts_segments) AS rank "
                    "FROM event_fts_segments JOIN events e ON e.source_id=event_fts_segments.source_id "
                    "JOIN branch_archive_events b ON b.source_id=e.source_id WHERE b.conversation_id=?1 AND b.branch_id=?2 "
                    "AND e.kind IN ('message','assistant_output','document_chunk_note','working_state') "
                    "AND event_fts_segments MATCH ?3";
            } else {
                sql =
                    "SELECT f.source_id,e.role,e.kind,f.text,0,bm25(event_fts) AS rank FROM event_fts f "
                    "JOIN events e ON e.source_id=f.source_id JOIN branch_archive_events b ON b.source_id=e.source_id "
                    "WHERE b.conversation_id=?1 AND b.branch_id=?2 AND e.kind IN ('message','assistant_output','document_chunk_note','working_state') "
                    "AND event_fts MATCH ?3 AND NOT EXISTS(SELECT 1 FROM event_fts_segments s WHERE s.source_id=e.source_id)";
            }
            int bind_index = 4;
            for (const auto & source_id : excluded_source_ids) { (void) source_id; sql += " AND e.source_id<>?" + std::to_string(bind_index++); }
            sql += " ORDER BY rank,e.created_ms DESC LIMIT ?" + std::to_string(bind_index);
            statement stmt(db, sql.c_str());
            bind_text(stmt.value, 1, id.conversation_id);
            bind_text(stmt.value, 2, branch_id);
            bind_text(stmt.value, 3, match);
            bind_index = 4;
            for (const auto & source_id : excluded_source_ids) bind_text(stmt.value, bind_index++, source_id);
            const size_t scan_limit = segmented ? std::min<size_t>(std::max<size_t>((limit - result.size()) * 8, 32), 512)
                                                : std::min<size_t>(limit - result.size(), 256);
            sqlite3_bind_int64(stmt.value, bind_index, static_cast<sqlite3_int64>(scan_limit));
            int step_code = SQLITE_OK;
            while ((step_code = sqlite3_step(stmt.value)) == SQLITE_ROW && result.size() < limit) {
                auto col = [&](int i) { const auto * p = sqlite3_column_text(stmt.value, i); return p ? std::string(reinterpret_cast<const char *>(p)) : std::string(); };
                std::string hit_id = col(0);
                if (!seen_sources.insert(hit_id).second) continue;
                search_hit item{std::move(hit_id), col(1), col(2), col(3), static_cast<uint64_t>(sqlite3_column_int64(stmt.value, 4))};
                result.push_back(std::move(item));
            }
            if (result.size() < limit && step_code != SQLITE_DONE)
                throw std::runtime_error(std::string("memory archive search query failed: ") + sqlite3_errmsg(db.handle));
        };
        collect(true);
        collect(false);
    } catch (const std::exception & e) { error = e.what(); }
    return result;
}

bool archive::get_json(const identity & id, const std::string & branch_id, const std::string & source_id, json & payload, std::string & error) {
    if (!id || !valid_identity_part(branch_id, 512) || source_id.empty()) { error = "profile, conversation, branch and source ID are required"; return false; }
    try {
        const auto profile = profile_dir(id);
        if (!fs::is_regular_file(profile / "archive.sqlite")) { error = "source record was not found"; return false; }
        sqlite_db db(profile / "archive.sqlite");
        statement stmt(db,
            "SELECT e.payload_sha256,b.relative_path,b.raw_bytes FROM events e JOIN blobs b ON b.sha256=e.blob_sha256 "
            "JOIN branch_archive_events m ON m.source_id=e.source_id WHERE e.source_id=?1 AND m.conversation_id=?2 AND m.branch_id=?3");
        bind_text(stmt.value, 1, source_id);
        bind_text(stmt.value, 2, id.conversation_id);
        bind_text(stmt.value, 3, branch_id);
        if (sqlite3_step(stmt.value) != SQLITE_ROW) { error = "source record was not found in this conversation"; return false; }
        const auto * hash_ptr = sqlite3_column_text(stmt.value, 0);
        const auto * path_ptr = sqlite3_column_text(stmt.value, 1);
        if (!hash_ptr || !path_ptr) throw std::runtime_error("memory archive source metadata is incomplete");
        const std::string hash(reinterpret_cast<const char *>(hash_ptr));
        const auto relative = fs::u8path(reinterpret_cast<const char *>(path_ptr));
        const auto raw_bytes = static_cast<uint64_t>(sqlite3_column_int64(stmt.value, 2));
        const auto raw = read_blob(profile / relative, raw_bytes, hash);
        payload = json::parse(raw);
        return true;
    } catch (const std::exception & e) { error = e.what(); return false; }
}

bool archive::get_text_range(
        const identity & id,
        const std::string & branch_id,
        const std::string & source_id,
        uint64_t byte_offset,
        size_t max_bytes,
        text_range & result,
        std::string & error) {
    json payload;
    if (!get_json(id, branch_id, source_id, payload, error)) return false;
    try {
        // Message/document ranges are defined over their user-visible content,
        // not over JSON serialization fields such as "role" and "content".
        // Auxiliary records and non-message records continue to use their
        // complete extracted text.
        const auto full_text = payload.is_object() && payload.contains("content")
                ? extract_text(payload.at("content"), 256 * 1024 * 1024)
                : extract_text(payload, 256 * 1024 * 1024);
        const size_t start_requested = static_cast<size_t>(std::min<uint64_t>(byte_offset, full_text.size()));
        size_t start = start_requested;
        while (start > 0 && start < full_text.size() && (static_cast<unsigned char>(full_text[start]) & 0xc0) == 0x80) --start;
        size_t end = std::min(full_text.size(), start + std::max<size_t>(1, max_bytes));
        while (end < full_text.size() && (static_cast<unsigned char>(full_text[end]) & 0xc0) == 0x80) ++end;

        result.text = full_text.substr(start, end - start);
        result.byte_offset = start;
        result.next_offset = end;
        result.total_bytes = full_text.size();
        return true;
    } catch (const std::exception & e) {
        error = e.what();
        return false;
    }
}

} // namespace server_memory_archive
