#include "server-storage-prefetch.h"

#include <cstdio>
#include <limits>
#include <stdexcept>
#include <string>
#include <vector>

static unsigned checks = 0;
#define CHECK(x) do { ++checks; if (!(x)) throw std::runtime_error(std::to_string(__LINE__) + ": " #x); } while (false)

int main() {
    try {
        using nlohmann::json;
        using server_storage_prefetch::hint_leaves;

        const auto valid = hint_leaves(json::array({{4090, 12}, {4102, 16}, {8191, 2}}),
                4090, 8192, 16384, 4096);
        CHECK((valid == std::vector<uint64_t>{0, 1, 2})); // Crossing and duplicate leaves dedupe.
        CHECK(hint_leaves(json::array(), 0, 4096, 4096, 4096).empty());

        CHECK(hint_leaves(json::array({{4096, 0}}), 4096, 4096, 8192, 4096).empty());
        CHECK(hint_leaves(json::array({{-1, 8}}), 0, 4096, 8192, 4096).empty());
        CHECK(hint_leaves(json::array({{4096, 33}}), 4096, 4096, 8192, 4096).empty());
        CHECK(hint_leaves(json::array({{4096, 8}, {4100, 8}}), 4096, 4096, 8192, 4096).empty());
        CHECK(hint_leaves(json::array({{4100, 8}, {4096, 4}}), 4096, 4096, 8192, 4096).empty());
        CHECK(hint_leaves(json::array({{8190, 8}}), 4096, 4096, 8192, 4096).empty());
        CHECK(hint_leaves(json::array({{std::numeric_limits<uint64_t>::max(), 8}}),
                0, std::numeric_limits<uint64_t>::max(), std::numeric_limits<uint64_t>::max(), 4096).empty());
        CHECK(hint_leaves(json::array({{4096.0, 8}}), 4096, 4096, 8192, 4096).empty());
        CHECK(hint_leaves(json::array({{4096, 8, 1}}), 4096, 4096, 8192, 4096).empty());

        json too_many = json::array();
        for (size_t i = 0; i <= server_storage_prefetch::max_ranges; ++i) {
            too_many.push_back({4096 + uint64_t(i) * 32, 8});
        }
        CHECK(hint_leaves(too_many, 4096, 16384, 32768, 4096).empty());

        json too_many_leaves = json::array();
        for (size_t i = 0; i < 17; ++i) {
            too_many_leaves.push_back({uint64_t(i) * 32, 32});
        }
        const auto capped = hint_leaves(too_many_leaves, 0, 17 * 32, 17 * 32, 1);
        CHECK(capped.empty());

        std::printf("storage prefetch hints: %u checks PASS\n", checks);
        return 0;
    } catch (const std::exception & error) {
        std::fprintf(stderr, "%s\n", error.what());
        return 1;
    }
}
