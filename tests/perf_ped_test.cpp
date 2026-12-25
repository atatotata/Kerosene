// Pure tests for new perf_log/ped_info logic: the bounded per-addon timing table (src/perf_addon_table.cpp) and the
// first-index model lookup (src/model_index.cpp). No game, no header changes.
// Build: cl /nologo /std:c++17 /EHsc /W4 /WX tests\perf_ped_test.cpp src\perf_addon_table.cpp src\model_index.cpp
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>

namespace perftable {
void reset();
void add(const char* name, double ms);
int count();
const char* name(int i);
double sum(int i);
double worst(int i);
bool hasOther();
double otherSum();
double otherWorst();
}  // namespace perftable
namespace modelindex {
void clear(int kind);
void add(int kind, uint64_t key, size_t index);
bool find(int kind, uint64_t key, size_t& index);
}  // namespace modelindex

static int g_failed = 0, g_passed = 0;
static void check(bool ok, const char* what) {
    if (ok) {
        ++g_passed;
    } else {
        ++g_failed;
        std::printf("FAIL: %s\n", what);
    }
}
static bool near(double a, double b) { return a > b ? a - b < 1e-9 : b - a < 1e-9; }

static void testPerfTable() {
    perftable::reset();
    check(perftable::count() == 0 && !perftable::hasOther(), "empty after reset");

    char source[16];
    std::snprintf(source, sizeof source, "%s", "pedwar");
    perftable::add(source, 2.0);
    source[0] = 'x';  // the table must have copied the name
    source[1] = 'x';
    perftable::add("pedwar", 5.5);
    perftable::add("sandbox", 0.5);
    check(perftable::count() == 2, "two distinct addons are two rows");
    check(std::string(perftable::name(0)) == "pedwar", "name copied, not kept as a pointer");
    check(std::string(perftable::name(1)) == "sandbox", "second row keeps its own name");
    check(near(perftable::sum(0), 7.5) && near(perftable::worst(0), 5.5), "same addon accumulates sum and worst");
    check(near(perftable::sum(1), 0.5) && near(perftable::worst(1), 0.5), "other addon stays separate");

    perftable::add("", 1.0);  // blank id gets a readable placeholder
    check(perftable::count() == 3 && std::string(perftable::name(2)) == "?", "blank id becomes ?");

    perftable::reset();
    for (int i = 0; i < 10; ++i) {
        char n[8];
        std::snprintf(n, sizeof n, "a%d", i);
        perftable::add(n, double(i + 1));
    }
    check(perftable::count() == 8, "bounded to 8 named rows");
    check(perftable::hasOther(), "overflow is reported");
    check(near(perftable::otherSum(), 9.0 + 10.0) && near(perftable::otherWorst(), 10.0), "overflow sums in other");
    perftable::add("a0", 100.0);  // a row already named still accumulates after overflow
    check(near(perftable::sum(0), 101.0) && near(perftable::worst(0), 100.0), "known addon after overflow still its row");
    perftable::add("a9", 1.0);    // a later addon of the overflow set adds to other too
    check(near(perftable::otherSum(), 20.0) && near(perftable::otherWorst(), 10.0), "overflow keeps accumulating");

    perftable::reset();
    check(perftable::count() == 0 && !perftable::hasOther() && near(perftable::otherSum(), 0.0), "reset clears everything");
}

static void testModelIndex() {
    modelindex::clear(0);
    modelindex::clear(1);
    size_t at = 999;
    check(!modelindex::find(0, 42, at), "empty index misses");

    modelindex::add(0, 42, 7);
    modelindex::add(0, 42, 9);  // duplicate key: first index wins, as the linear scan did
    modelindex::add(0, 43, 8);
    check(modelindex::find(0, 42, at) && at == 7, "first add wins for a duplicate key");
    check(modelindex::find(0, 43, at) && at == 8, "other key found");
    check(!modelindex::find(0, 44, at), "missing key not found");

    modelindex::add(1, 42, 3);
    check(modelindex::find(1, 42, at) && at == 3, "second kind has its own index");
    check(modelindex::find(0, 42, at) && at == 7, "first kind unaffected by second");

    modelindex::clear(0);
    check(!modelindex::find(0, 42, at), "clear invalidates the kind's index");
    check(modelindex::find(1, 42, at) && at == 3, "clear leaves the other kind");
    modelindex::add(0, 42, 11);
    check(modelindex::find(0, 42, at) && at == 11, "rebuilt index answers the new first match");
}

int main() {
    testPerfTable();
    testModelIndex();
    std::printf("perf_ped_test: %d passed, %d failed\n", g_passed, g_failed);
    return g_failed ? 1 : 0;
}
