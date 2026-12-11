#pragma once

#include "nlohmann/json.hpp"

#include <algorithm>
#include <cstdint>
#include <limits>
#include <vector>

namespace server_storage_prefetch {

constexpr size_t max_ranges = 257;
constexpr size_t max_leaves = 514;
constexpr uint64_t max_hint_bytes = 32;

// Parse untrusted, optional metadata hints into bounded integrity-leaf indices.
// The result is only a scheduling hint; callers must still authenticate and
// parse the underlying bytes through the normal reader path.
inline std::vector<uint64_t> hint_leaves(const nlohmann::json & hints,
        uint64_t frame_offset, uint64_t frame_bytes, uint64_t logical_bytes,
        uint64_t chunk_bytes) {
    try {
        if (!hints.is_array() || hints.size() > max_ranges || !frame_bytes ||
                !logical_bytes || !chunk_bytes || frame_offset > logical_bytes ||
                frame_bytes > logical_bytes - frame_offset) {
            return {};
        }

        const uint64_t frame_end = frame_offset + frame_bytes;
        std::vector<uint64_t> leaves;
        leaves.reserve(std::min(max_leaves, hints.size() * size_t(2)));
        uint64_t previous_end = frame_offset;
        bool have_previous = false;

        auto as_u64 = [](const nlohmann::json & value, uint64_t & result) {
            if (value.is_number_unsigned()) {
                result = value.get<uint64_t>();
                return true;
            }
            if (value.is_number_integer()) {
                const int64_t signed_value = value.get<int64_t>();
                if (signed_value < 0) return false;
                result = uint64_t(signed_value);
                return true;
            }
            return false;
        };

        for (const auto & range : hints) {
            if (!range.is_array() || range.size() != 2) return {};
            uint64_t offset = 0, bytes = 0;
            if (!as_u64(range[0], offset) || !as_u64(range[1], bytes) ||
                    !bytes || bytes > max_hint_bytes || offset > logical_bytes ||
                    bytes > logical_bytes - offset || offset < frame_offset ||
                    offset + bytes > frame_end || (have_previous && offset < previous_end)) {
                return {};
            }
            previous_end = offset + bytes;
            have_previous = true;

            const uint64_t first = offset / chunk_bytes;
            const uint64_t last = (offset + bytes - 1) / chunk_bytes;
            for (uint64_t leaf = first; leaf <= last; ++leaf) {
                if (std::find(leaves.begin(), leaves.end(), leaf) == leaves.end()) {
                    if (leaves.size() == max_leaves) return {};
                    leaves.push_back(leaf);
                }
            }
        }

        std::sort(leaves.begin(), leaves.end());
        return leaves;
    } catch (...) {
        // Malformed or allocation-failed hints degrade to the normal scan.
        return {};
    }
}

} // namespace server_storage_prefetch
