// Kerosene - Heat (Player > Wanted Level > Heat): Clear Heat, Clear Identification, and the icon switches.
//
// 0.11.0, from Gamen0ut's pull request #62 (the research and the record layout are his: research/heat/NOTES.md).
//
// After the stars are gone, GTA VI's police keep searching where the crime happened: the red "heat" stars under the
// minimap, which step down (3, 2, 1) until the game says "Heat cleared", and the profiling icons under them: what the
// police know about you (clothing, appearance, vehicle, weapon). No native ends it: the natives the scripts use for
// crimes and incidents didn't touch it, and none of them is called when the game clears it (traced in game). The heat
// lives in police records in the game's memory (16-byte aligned):
//
//   record +0x00   1, then a small count (1 / 1 in most heats, 2 / 1 in a heat set from 6 stars)
//   record +0x10   appearance: hair, face, hat, glasses (item hashes, to +0x2F)
//   record +0x30   clothing: shirt, trousers (to +0x3B); +0x3C the weapon group: erasing it didn't take the weapon icon
//                  away (a live check: a weapon in your hands in the area)
//   record +0x70   the vehicle model the police saw, and a hash after it (empty on foot)
//   record +0xC0   a count, then a second one up to it: 6 / 1 and 6 / 5 while the stars are still on, 6 / 6,
//                  7 / 7, 9 / 9 once only the heat is left (#113)
//   record +0xD0   the heat tier, one of six hashes (1 DCE6E966 ... 6 9326A70C, the criminal-status tiers worldsmith by
//                  worldsmithh lists), and 0x6B1418B5 after it
//
// Checked in game on 1.0.2.1 (larp, 2026-12-10, #62): the tier set to 0 in every record -> "Heat cleared" at once; each
// part of the description set to 0 -> its icon goes while the heat goes on, and comes back when the values are written
// back (clothing, appearance, vehicle). Setting the tier one up or down didn't move the red stars on the HUD (left out).
//
// The records have no fixed address, so the first option looks for them (heat_scan.h): writable private memory below
// 8 GB (where every record seen was). The records found are kept while they still hold a heat tier, so the switches
// after the first one act at once, with no search. A record is only taken when the head, the count, the tier and its
// tag match; it is checked again before every write, and each write is a compare-and-swap of the value read (under
// SEH), so memory the game has since reused is never written. Game build 1.0.2.1 only.
//
// 0.14.2 (#368, Vektor010's log): the search took 47-87 s for 5.1-5.5 GB, 4 ms a frame on the jobs fiber, and every
// spawn, loadout and wardrobe change waited behind it ("Still working on the last request"). Now:
//   - it runs on a thread of its own (below normal priority, no natives, it only reads), and nothing queues behind it.
//     It hands the records it finds to the UI fiber (tick, every frame), which checks them again and does every write,
//     as before, on the script thread.
//   - it reads only the memory in the game's working set (heatscan::Pages::Resident): the police records are memory the
//     game uses. The rest (paged out, or never touched: reading those makes Windows give them RAM, which grew the game
//     by gigabytes) is left out; the log says how much.
//   - the regions the last records were in are searched first, so the next heat's records turn up at once.
//   - a request while a search runs joins it (one more search after it) instead of "still looking".
// Clear Wanted Level (player.cpp) asks for the heat with clearAsync and goes on: it doesn't wait for the search either.
#include "kerosene.h"
#include "heat_scan.h"

#include <algorithm>
#include <atomic>
#include <cstring>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace heat {
namespace {
using heatscan::isRecord;
using heatscan::kTierOff;
using heatscan::peek;
using heatscan::swap32;
using heatscan::tierOf;
constexpr size_t kFaceFrom = 0x10, kFaceTo = 0x30;      // hair, face, hat, glasses: the appearance icon
constexpr size_t kOutfitFrom = 0x30, kOutfitTo = 0x3C;  // shirt, trousers: the clothing icon
constexpr size_t kCarFrom = 0x70, kCarTo = 0x78;        // the vehicle model the police saw, and a hash after it
constexpr int kMaxRecords = 32;
constexpr size_t kMaxHot = 8;                           // regions remembered to search first
constexpr double kRetry = 1.5;                          // Clear Wanted: none found as the stars went, looked for again

int level(uintptr_t r) {
    uint32_t t = 0;
    return isRecord(r, &t) ? tierOf(t) : 0;
}

// ---- the search thread ---------------------------------------------------------------------------------------------
// Order: what one search goes through. Out: what it found, under g_mx (the thread adds, the UI fiber takes).
struct Order {
    int gen = 0;
    std::vector<heatscan::Range> hot;   // searched first
#if defined(_WIN32) && defined(_MSC_VER)
    HMODULE self = nullptr;             // the thread's own reference to Kerosene (FreeLibraryAndExitThread)
#endif
};
struct Out {
    int gen = 0;
    std::vector<uintptr_t> found;       // records not taken by the UI fiber yet
    bool done = false;
    heatscan::Stats mem;
    double secs = 0;
    int records = 0;
};
std::mutex g_mx;
Out g_out;
std::atomic<bool> g_stop{false};        // Kerosene unloading: a search ends at its next chunk

// A plugin reload's new copy runs the game now: this one's search stops (its thread holds this copy loaded).
bool stopping() {
    if (!g_stop && instance::otherCopyOwns()) g_stop = true;
    return g_stop;
}

void searchMain(const Order& o) {
    const double t0 = util::now();
    uintptr_t seen[kMaxRecords];
    int n = 0;
    auto on = [&](uintptr_t r, uint32_t) {
        for (int i = 0; i < n; ++i) if (seen[i] == r) return true;
        seen[n++] = r;
        {
            std::lock_guard<std::mutex> lk(g_mx);
            if (g_out.gen == o.gen) g_out.found.push_back(r);
        }
        return n < kMaxRecords;
    };
    heatscan::Stats mem;
    bool go = !stopping();
    for (const heatscan::Range& h : o.hot)  // where the last records were
        if (go) go = heatscan::search(h.from, h.to, heatscan::Pages::Resident, nullptr, 0, g_stop, mem, on) && !stopping();
    if (go) heatscan::search(heatscan::kScanFrom, heatscan::kScanTo, heatscan::Pages::Resident, o.hot.data(), o.hot.size(), g_stop, mem, on);
    std::lock_guard<std::mutex> lk(g_mx);
    if (g_out.gen != o.gen) return;
    g_out.mem = mem;
    g_out.secs = util::now() - t0;
    g_out.records = n;
    g_out.done = true;
}

#if defined(_WIN32) && defined(_MSC_VER)
DWORD WINAPI threadMain(LPVOID p) {
    Order* o = static_cast<Order*>(p);
    const HMODULE self = o->self;
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);  // the game's threads first
    searchMain(*o);
    delete o;
    FreeLibraryAndExitThread(self, 0);
    return 0;
}
// False: no thread (the search is over, with nothing).
bool launch(Order* o) {
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS, reinterpret_cast<LPCWSTR>(&threadMain), &o->self)) {
        delete o;
        return false;
    }
    HANDLE t = CreateThread(nullptr, 256 * 1024, threadMain, o, STACK_SIZE_PARAM_IS_A_RESERVATION, nullptr);
    if (!t) {
        FreeLibrary(o->self);
        delete o;
        return false;
    }
    CloseHandle(t);
    return true;
}
#else
bool launch(Order* o) {  // the simulator: the search runs at once, and the UI fiber takes its answer next frame
    searchMain(*o);
    delete o;
    return true;
}
#endif

void unloadNow() { g_stop = true; }  // ViceHook's unload handler: a search under way ends (its thread holds Kerosene)

// ---- the records found last, kept while they're still records with a heat tier ------------------------------------
// A part of the description hidden (an icon switched off) is saved per record, and written back when it's switched on.
struct Part {
    size_t from, to;
    uint32_t saved[8];
    bool hidden;
};
struct Rec {
    uintptr_t at;
    Part face{kFaceFrom, kFaceTo, {}, false}, outfit{kOutfitFrom, kOutfitTo, {}, false}, car{kCarFrom, kCarTo, {}, false};
};
std::vector<Rec> g_recs;
std::vector<heatscan::Range> g_hot;     // the regions records were found in, the latest first
bool g_outfitIcon = true, g_faceIcon = true, g_carIcon = true;
double g_nextCheck = 0;

// The requests (UI fiber only).
bool g_searching = false;               // a search is out
int g_gen = 0;
bool g_again = false;                   // a request came while it ran: one more search after it
bool g_clearing = false;                // every record seen is cleared, until the requests are answered
int g_cleared = 0, g_top = 0;           // what the clearing did so far: records, highest heat level
int g_retries = 0;                      // searches left when none is found (Clear Wanted as the stars go)
double g_retryAt = 0;                   // when the next of them starts (0: none waiting)
bool g_iconsReq = false;                // the switches, applied when the search ends
std::vector<std::function<void(int, int, bool)>> g_waiting;  // clearAsync's callers

// The wanted_state_get watch (World API fork ABI 1.11): an addon asking for the wanted state keeps the search for the
// police records going on its own, so the red heat stars turn up without Clear Heat or the icon switches. The
// g_want* clock and answer are atomics: a worker job stamps the watch and reads the last answer, the UI fiber does
// all the reading, searching and publishing.
constexpr double kWantWatch = 2.5;        // an ask this long ago or less: an addon is watching
constexpr double kWantSpacing = 4.0;      // between the starts of two automatic searches
constexpr double kWantTail = 15.0;        // how long after wanted and score drop to 0 the look goes on
constexpr double kWantQuietLog = 60.0;    // automatic searches that found nothing: one log line this often
std::atomic<double> g_wantAt{-1e9};       // util::now() of the last wanted_state_get (any fiber)
std::atomic<bool> g_wantPositive{false};  // that ask had wanted or score above 0
std::atomic<int> g_wantTier{-1};          // the last answer published for the worker fiber (and a UI-fiber ask)
std::atomic<uint32_t> g_wantFlags{0};
double g_wantNextAuto = 0;                // earliest start of the next automatic search
double g_wantPositiveUntil = 0;           // the tail after wanted and score were last above 0
double g_wantQuietAt = 0;                 // earliest next log of automatic searches that found nothing
int g_wantQuietCount = 0;                 // automatic searches that found nothing since that log
bool g_searchAuto = false;                // the search out now was started by the watch

bool busy() { return g_searching || g_retryAt > 0 || g_clearing; }

// Drops the records that are gone or cleared. When the heat has ended (records known, none left) and it isn't the
// player's own switch being applied, the icons are the game's again: every switch back on, for the next heat.
void forgetGone(bool heatEnded = true) {
    if (g_recs.empty()) return;
    g_recs.erase(std::remove_if(g_recs.begin(), g_recs.end(), [](const Rec& r) { return level(r.at) == 0; }), g_recs.end());
    if (g_recs.empty() && heatEnded) g_outfitIcon = g_faceIcon = g_carIcon = true;
}

void hide(uintptr_t r, Part& p) {
    if (p.hidden) return;
    uint32_t cur[8] = {};
    const size_t n = (p.to - p.from) / 4;
    if (!peek(r + p.from, cur, n * 4)) return;
    for (size_t k = 0; k < n; ++k) p.saved[k] = cur[k] && swap32(r + p.from + 4 * k, cur[k], 0) ? cur[k] : 0;
    p.hidden = true;
}

void show(uintptr_t r, Part& p) {
    if (!p.hidden) return;
    for (size_t k = 0; k < (p.to - p.from) / 4; ++k)
        if (p.saved[k]) swap32(r + p.from + 4 * k, 0, p.saved[k]);  // only where it's still erased
    p.hidden = false;
}

// Makes every known record match the switches. Each record is checked again first: one whose heat ended is dropped,
// never written (the game may have reused its memory).
void applyIcons() {
    forgetGone(false);
    for (Rec& r : g_recs) {
        if (!isRecord(r.at)) continue;
        if (g_faceIcon) show(r.at, r.face); else hide(r.at, r.face);
        if (g_outfitIcon) show(r.at, r.outfit); else hide(r.at, r.outfit);
        if (g_carIcon) show(r.at, r.car); else hide(r.at, r.car);
    }
}

const char* onOff(bool on) { return on ? "on" : "off"; }
void notifyIcons() {
    const int n = int(g_recs.size());
    util::notify(n == 1 ? "Clothing icon %s, appearance icon %s, vehicle icon %s (%d police record)"
                        : "Clothing icon %s, appearance icon %s, vehicle icon %s (%d police records)",
                 i18n::tr(onOff(g_outfitIcon)).c_str(), i18n::tr(onOff(g_faceIcon)).c_str(), i18n::tr(onOff(g_carIcon)).c_str(), n);
}

bool supported() {
    if (getGameVersion() == KEROSENE_GAME_BUILD) return true;
    util::notify("Heat: needs game build 1.0.2.1");
    return false;
}

// A record's heat level to 0 (checked again first; a compare-and-swap of the tier read).
void clear(uintptr_t r) {
    uint32_t tier = 0;
    if (isRecord(r, &tier) && swap32(r + kTierOff, tier, 0)) {
        ++g_cleared;
        g_top = std::max(g_top, tierOf(tier));
    }
}

void rememberRegion(uintptr_t r) {
    heatscan::Range rg{};
    if (!heatscan::regionOf(r, &rg)) return;
    g_hot.erase(std::remove_if(g_hot.begin(), g_hot.end(), [&](const heatscan::Range& h) { return h.from < rg.to && rg.from < h.to; }),
                g_hot.end());
    g_hot.insert(g_hot.begin(), rg);
    if (g_hot.size() > kMaxHot) g_hot.resize(kMaxHot);
}

// A record the search found: checked again, kept, and cleared if a clear is asked for.
void take(uintptr_t r) {
    if (!isRecord(r)) return;
    if (g_recs.size() < size_t(kMaxRecords) && std::none_of(g_recs.begin(), g_recs.end(), [r](const Rec& k) { return k.at == r; })) {
        g_recs.push_back(Rec{r});
        rememberRegion(r);
    }
    if (g_clearing) clear(r);  // kept or not
}

void startSearch(bool autoSearch = false) {
    if (g_stop) return;
    static const bool s_unloadHandler = util::onPluginUnload(&unloadNow);
    (void)s_unloadHandler;
    auto* o = new Order;
    o->hot = g_hot;
    {
        std::lock_guard<std::mutex> lk(g_mx);
        g_out = Out{};
        g_out.gen = o->gen = ++g_gen;
    }
    g_searching = true;
    g_searchAuto = autoSearch;
    if (!launch(o)) {
        util::log("heat: the search thread didn't start");
        std::lock_guard<std::mutex> lk(g_mx);
        g_out.done = true;
    }
}

// Every request answered: the clear's callers, then the switches.
void finish() {
    if (g_clearing) {
        forgetGone();
        util::log("heat: %d record(s) cleared (highest heat level %d)", g_cleared, g_top);
        auto waiting = std::move(g_waiting);
        g_waiting.clear();
        const int cleared = g_cleared, top = g_top;
        g_clearing = false;
        g_cleared = g_top = 0;
        g_retries = 0;
        for (auto& f : waiting) f(cleared, top, true);
    }
    if (g_iconsReq) {
        g_iconsReq = false;
        forgetGone(false);
        if (g_recs.empty()) {
            g_outfitIcon = g_faceIcon = g_carIcon = true;
            util::notify("No heat: the icons only show while the police are searching");
        } else {
            applyIcons();
            notifyIcons();
        }
    }
}

// UI fiber, every frame: the records the search found so far, and what follows when it ends.
void pump(double now) {
    if (!g_searching) {
        if (g_retryAt > 0 && now >= g_retryAt) {
            g_retryAt = 0;
            startSearch();
        }
        return;
    }
    std::vector<uintptr_t> got;
    Out end;
    bool done = false;
    {
        std::lock_guard<std::mutex> lk(g_mx);
        got.swap(g_out.found);
        done = g_out.done;
        if (done) end = g_out;
    }
    for (uintptr_t r : got) take(r);
    if (!done) return;
    g_searching = false;
    if (g_searchAuto && end.records == 0 && !g_clearing && !g_iconsReq && !g_again) {  // the watch looked and found nothing
        // The same nothing every few seconds while an addon watches (and after the stars go): one line this often.
        if (now >= g_wantQuietAt) {
            if (g_wantQuietCount)
                util::log("heat: watch: %d more search(es) found no police records", g_wantQuietCount + 1);
            else
                util::log("heat: watch: searched %llu MB in memory in %.2f s (%llu MB not in memory left out): 0 police records",
                          (unsigned long long)(end.mem.searched >> 20), end.secs, (unsigned long long)(end.mem.left >> 20));
            g_wantQuietCount = 0;
            g_wantQuietAt = now + kWantQuietLog;
        } else {
            ++g_wantQuietCount;
        }
    } else {
        util::log("heat: searched %llu MB in memory in %.2f s (%llu MB not in memory left out): %d candidate(s), %d police record(s)",
                  (unsigned long long)(end.mem.searched >> 20), end.secs, (unsigned long long)(end.mem.left >> 20), end.mem.candidates,
                  end.records);
    }
    if (g_stop) return;
    if (g_again) {  // a request came during it: its records may be where this one had already been
        g_again = false;
        startSearch();
        return;
    }
    if (g_clearing && g_cleared == 0 && g_retries > 0) {  // none yet: the heat may start a moment after the stars go
        --g_retries;
        g_retryAt = now + kRetry;
        const auto waiting = g_waiting;  // a copy: a caller may ask again from its callback
        for (auto& f : waiting) f(0, 0, false);
        return;
    }
    finish();
}

// The switches to the records: at once when they're known, otherwise after a search.
void icons() {
    if (!supported()) { g_outfitIcon = g_faceIcon = g_carIcon = true; return; }
    if (busy()) { g_iconsReq = true; return; }  // applied when the search ends, as the switches are then
    forgetGone(false);
    if (!g_recs.empty()) {
        applyIcons();
        notifyIcons();
        return;
    }
    g_iconsReq = true;
    startSearch();
}

// UI fiber: the wanted_state_get watch. Drops the records the game has ended, starts an automatic search when one is
// due, and publishes the answer (the heat tier, or -1 with the looking flag while the records aren't known yet).
// `asked`: this call is wanted_state_get's on the UI fiber, which stamps the watch with `positive` (wanted or score
// above 0). tick calls it every frame without asking, which serves a worker job that asks and keeps the look going.
void wantedTick(double now, bool asked, bool positive) {
    if (asked) {
        g_wantAt = now;
        g_wantPositive = positive;
    }
    const bool watched = now - g_wantAt.load() < kWantWatch;
    if (asked || watched) forgetGone();
    if (watched && g_wantPositive) g_wantPositiveUntil = now + kWantTail;
    pump(now);
    if (watched && g_recs.empty() && !busy() && (g_wantPositive || now < g_wantPositiveUntil) && now >= g_wantNextAuto) {
        g_wantNextAuto = now + kWantSpacing;
        startSearch(true);  // on the search thread: the call never waits for it
    }
    int t = 0;
    uint32_t f = 0;
    if (g_recs.empty()) {
        if (busy() || (watched && (g_wantPositive || now < g_wantPositiveUntil))) {
            t = -1;
            f = kHeatLooking;
        }
    } else {
        for (const Rec& r : g_recs) t = std::max(t, level(r.at));  // live: 0 once the game ends the heat
    }
    g_wantTier = t;
    g_wantFlags = f;
}
}  // namespace

// Every record's heat level to 0: the known ones at once (the game ends the heat as soon as they're 0), then any others
// a search finds. done(cleared, top, final) on the UI fiber: final once every search is over; before that (final false)
// when a search found none and another follows (retries: Clear Wanted, whose heat may start as the stars go). cleared -1:
// not game build 1.0.2.1 (done is called at once). Clear Wanted Level (0.12.1, from Syarx's #85) asks for it after the
// stars; Clear Heat too.
void clearAsync(std::function<void(int, int, bool)> done, int retries) {
    if (getGameVersion() != KEROSENE_GAME_BUILD) {
        if (done) done(-1, 0, true);
        return;
    }
    g_clearing = true;
    g_retries = std::max(g_retries, retries);
    for (const Rec& r : g_recs) clear(r.at);
    if (done) g_waiting.push_back(std::move(done));
    if (g_searching) {
        g_again = true;
    } else {
        g_retryAt = 0;
        startSearch();
    }
}

void clearHeat() {
    if (!supported()) return;
    clearAsync([](int cleared, int top, bool final) {
        if (!final) return;
        if (cleared > 0) util::notify(cleared == 1 ? "Heat cleared (%d police record, heat level %d)" : "Heat cleared (%d police records, heat level %d)", cleared, top);
        else util::notify("No heat to clear");
    }, 0);
}

void clearIdentification() {
    g_outfitIcon = g_faceIcon = g_carIcon = false;
    icons();
}

std::string levelText() {
    if (busy()) return "...";
    int h = 0;
    for (const Rec& r : g_recs) h = std::max(h, level(r.at));
    return h ? util::fmt("%d", h) : std::string("-");
}

bool* outfitIcon() { return &g_outfitIcon; }
bool* faceIcon() { return &g_faceIcon; }
bool* carIcon() { return &g_carIcon; }
void iconsChanged() { icons(); }

Area heatArea() {  // World API heat_area_get (fork ABI 1.18): UI fiber only
    Area a;
    if (getGameVersion() != KEROSENE_GAME_BUILD) {
        a.unsupported = true;
        return a;
    }
    const double now = util::now();
    const bool watched = now - g_wantAt.load() < kWantWatch;
    a.looking = busy() || g_recs.empty() || (watched && (g_wantPositive || now < g_wantPositiveUntil));
    a.records = int(g_recs.size());
    if (g_recs.empty()) return a;
    // HYPOTHESIS (research/heat/NOTES.md, one heat only): the record is copy-0x30, so the notes' copy+0xD0 x, y and
    // copy+0xE0 radius are record+0x100 and record+0x110. Expected to match the search circle the minimap draws,
    // unverified in game. kRecordSize (0xD8) is what isRecord checks; these fields sit past it and are read with
    // the same fault-guarded peek, inside the record's own allocation (the record is larger; the fields are at
    // +0x100..+0x117).
    constexpr size_t kAreaPosOff = 0x100, kAreaRadiusOff = 0x110;
    constexpr float kAreaRadiusMin = 20.f, kAreaRadiusMax = 2000.f, kAreaXYMax = 20000.f, kAreaZMax = 5000.f;
    const Ped me = game::me();
    const bool havePlayer = game::exists(me);
    const Vector3 pp = havePlayer ? game::coords(me) : Vector3{};
    bool have = false, bestContains = false, inside = false;
    float bx = 0.f, by = 0.f, bz = 0.f, br = 0.f, bd = 0.f, bestD2 = 0.f;
    int btier = 0;
    for (const Rec& r : g_recs) {
        uint32_t tier = 0;
        if (!isRecord(r.at, &tier)) continue;  // the game ended this record since the list was made
        float p[3];
        float rad = 0.f;
        if (!peek(r.at + kAreaPosOff, p, sizeof p) || !peek(r.at + kAreaRadiusOff, &rad, sizeof rad)) continue;
        if (!std::isfinite(p[0]) || !std::isfinite(p[1]) || !std::isfinite(p[2]) || !std::isfinite(rad)) continue;
        if (std::fabs(p[0]) > kAreaXYMax || std::fabs(p[1]) > kAreaXYMax || std::fabs(p[2]) > kAreaZMax) continue;
        if (std::fabs(p[0]) < 1.f && std::fabs(p[1]) < 1.f) continue;  // (0,0): never a real search centre
        if (rad < kAreaRadiusMin || rad > kAreaRadiusMax) continue;
        ++a.validRecords;
        const float dx = pp.x - p[0], dy = pp.y - p[1];  // 2D: z is not used for the inside test
        const float d2 = havePlayer ? dx * dx + dy * dy : 0.f;
        const bool contains = havePlayer && d2 <= rad * rad;
        if (!have || (contains && !bestContains) || (contains == bestContains && d2 < bestD2)) {
            have = true;
            bestContains = contains;
            bx = p[0]; by = p[1]; bz = p[2]; br = rad; btier = tierOf(tier); bestD2 = d2;
            bestD2 = d2;
        }
    }
    if (!have) return a;
    // Any other usable record that disagrees with the chosen area (more than 1 m / 1 m radius different).
    for (const Rec& r : g_recs) {
        uint32_t tier = 0;
        if (!isRecord(r.at, &tier)) continue;
        float p[3];
        float rad = 0.f;
        if (!peek(r.at + kAreaPosOff, p, sizeof p) || !peek(r.at + kAreaRadiusOff, &rad, sizeof rad)) continue;
        if (!std::isfinite(p[0]) || !std::isfinite(p[1]) || !std::isfinite(p[2]) || !std::isfinite(rad)) continue;
        if (std::fabs(p[0]) > kAreaXYMax || std::fabs(p[1]) > kAreaXYMax || std::fabs(p[2]) > kAreaZMax) continue;
        if (std::fabs(p[0]) < 1.f && std::fabs(p[1]) < 1.f) continue;
        if (rad < kAreaRadiusMin || rad > kAreaRadiusMax) continue;
        if (std::fabs(p[0] - bx) > 1.f || std::fabs(p[1] - by) > 1.f || std::fabs(rad - br) > 1.f) ++a.differ;
    }
    a.valid = true; a.inside = bestContains; a.x = bx; a.y = by; a.z = bz; a.radius = br; a.tier = btier;
    a.distance = std::sqrt(bestD2);
    // One line for the next game log, to compare with the minimap circle: on change, at most every 10 s while it stays the same.
    static double g_logAt = -1e9;
    static std::string g_logSig;
    char sig[96];
    std::snprintf(sig, sizeof sig, "%.0f,%.0f,%.0f,%.0f,%d,%d", double(bx), double(by), double(bz), double(br), btier, bestContains ? 1 : 0);
    if (g_logSig != sig || now - g_logAt >= 10.0) {
        g_logSig = sig;
        g_logAt = now;
        util::log("heat: area (hypothesis: record+0x100 x,y,z and record+0x110 radius; expected to match the search circle, "
                  "unverified in game): x %.1f y %.1f z %.1f radius %.1f tier %d, player %.1f m away, %s; %d record(s) known, "
                  "%d with a usable area%s",
                  double(bx), double(by), double(bz), double(br), btier, double(a.distance), bestContains ? "inside" : "outside",
                  a.records, a.validRecords,
                  a.differ > 0 ? "; other usable record(s) disagree" : "");
    }
    return a;
}

int wantedHeat(int wanted, int score, uint32_t* flags) {
    if (getGameVersion() != KEROSENE_GAME_BUILD) {  // no police records to read on this build: no look is started
        if (flags) *flags = kHeatUnsupported;
        return -1;
    }
    const bool positive = wanted > 0 || score > 0;
    if (jobs::onWorker()) {  // a worker job: stamp the watch; the UI fiber (tick) does the reading and the searching
        g_wantAt = util::now();
        g_wantPositive = positive;
    } else {
        wantedTick(util::now(), true, positive);
    }
    const int t = g_wantTier.load();
    uint32_t f = g_wantFlags.load();
    if (t < 0) f |= kHeatLooking;  // nothing published yet (a worker job before the first tick): a look comes next
    if (flags) *flags = f;
    return t;
}

void tick(double now) {  // UI fiber: the search's answers every frame, the wanted_state_get watch; once a second, drops the records the game has ended
    wantedTick(now, false, false);  // pumps the search first
    if (now < g_nextCheck || busy() || g_recs.empty()) return;
    g_nextCheck = now + 1.0;
    forgetGone();
}

#if !(defined(_WIN32) && defined(_MSC_VER))
void setTestMemory(const void* p, size_t n) {  // simulator only: the memory the search goes through
    heatscan::testMemory().clear();
    if (p && n) heatscan::testMemory().push_back({reinterpret_cast<uintptr_t>(p), reinterpret_cast<uintptr_t>(p) + n});
}
#endif

}  // namespace heat
