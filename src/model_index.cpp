// First-index lookup per model kind for models::find (models.cpp). No header: models.cpp and tests/perf_ped_test.cpp
// declare this interface locally, so no existing header or ABI changes. add() keeps the earliest index for a key,
// matching the first match of the old linear scan.
#include <cstddef>
#include <cstdint>
#include <unordered_map>

namespace modelindex {
namespace {
std::unordered_map<uint64_t, size_t> g_index[2];
}  // namespace
void clear(int kind) { g_index[kind & 1].clear(); }
void add(int kind, uint64_t key, size_t index) { g_index[kind & 1].emplace(key, index); }
bool find(int kind, uint64_t key, size_t& index) {
    const auto& m = g_index[kind & 1];
    const auto it = m.find(key);
    if (it == m.end()) return false;
    index = it->second;
    return true;
}
}  // namespace modelindex
