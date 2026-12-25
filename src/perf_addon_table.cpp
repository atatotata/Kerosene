// Bounded per-addon timing table for perf_log=1 (main.cpp). No header: main.cpp and tests/perf_ped_test.cpp declare
// this interface locally, so no existing header or ABI changes. Names are copied into std::string: an addon id lives
// in its Addon, which can be retired inside the 10 s window.
#include <algorithm>
#include <string>

namespace perftable {
namespace {
constexpr int kMaxRows = 8;
struct Row {
    std::string name;
    double sum = 0, worst = 0;
};
Row g_rows[kMaxRows];
int g_count = 0;
bool g_other = false;
double g_otherSum = 0, g_otherWorst = 0;
}  // namespace
void reset() {
    g_count = 0;
    g_other = false;
    g_otherSum = g_otherWorst = 0;
}
void add(const char* name, double ms) {
    if (!name || !*name) name = "?";
    for (int i = 0; i < g_count; ++i)
        if (g_rows[i].name == name) {
            g_rows[i].sum += ms;
            g_rows[i].worst = std::max(g_rows[i].worst, ms);
            return;
        }
    if (g_count < kMaxRows) {
        Row& r = g_rows[g_count++];
        r.name = name;
        r.sum = ms;
        r.worst = ms;
        return;
    }
    g_other = true;
    g_otherSum += ms;
    g_otherWorst = std::max(g_otherWorst, ms);
}
int count() { return g_count; }
const char* name(int i) { return g_rows[i].name.c_str(); }
double sum(int i) { return g_rows[i].sum; }
double worst(int i) { return g_rows[i].worst; }
bool hasOther() { return g_other; }
double otherSum() { return g_otherSum; }
double otherWorst() { return g_otherWorst; }
}  // namespace perftable
