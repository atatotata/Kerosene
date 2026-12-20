// Kerosene - addons: other plugins that add pages and items to the menu (include\kerosene_addon.h, docs\ADDONS.md).
//
// An addon page is an ordinary ui::Menu whose items are rebuilt from the addon's own item list each time the page
// is entered, so a page can change while it is open and no raw pointer into the addon's memory is ever kept.
//
// The addon API is by NaVAWU (github.com/NaVAWU), pull request #30, ported to 0.10.0 on merge: translated labels,
// %% in number formats, the fault and data-reload fixes listed in CHANGELOG.md. API 1.2 (0.12.1), spawning through
// Kerosene, is Kyuhl's pull request #102 (github.com/Kyuhl), ported to 0.12.1 on merge: see spawn() below.
#include "kerosene.h"

extern bool g_unloaded;  // main.cpp: Unload Kerosene was used (nothing new is started after that)

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cmath>
#include <cstddef>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <memory>
#include <type_traits>

namespace addons {
namespace {
// Settings kept in settings.ini (the Addon Settings page).
struct Config {
    bool enabled = true;
    int jobCap = 8;                 // pending jobs per addon
    int faultLimit = 3;             // faults inside faultWindow seconds that switch an addon off
    int faultWindow = 30;
    int slowMs = 5;                 // a callback slower than this is logged (0: never)
    int maxItems = 128;             // items shown at once on one page
    int maxPages = 32;              // pages per addon
    int maxSubs = 32;               // event subscriptions per addon
    int notifyMs = 400;             // least time between two notifications of one addon
    int logLines = 40;              // log lines per 10 s per addon
    int maxEvents = 64;             // events waiting for the UI fiber
    int maxData = 2000;             // vehicles, peds and scenarios one addon may add, each
    int maxSpawns = 64;             // (API 1.2) entities one addon's spawn calls may have alive at once
    bool saveValues = true;         // remember the values of items an addon asked to be saved
    std::vector<std::string> off;   // ids the user switched off
} g_cfg;

bool contains(const std::vector<std::string>& v, const std::string& s) { return std::find(v.begin(), v.end(), s) != v.end(); }

// Active: running. Disabled: switched off (by the user, or all addons are). Gone: its module was unloaded.
// Rejected: init failed. Faulted: switched off after repeated faults. Replaced: switched off and on again, a newer record took its place.
enum class State { Active, Gone, Rejected, Disabled, Replaced, Faulted };
enum class Kind { Action, Toggle, Int, Float, List, Link, Info, Header, Text };

struct AItem {
    Kind kind = Kind::Action;
    std::string label, desc, fmt;
    std::vector<std::string> opts;
    bool b = false;
    int i = 0, imin = 0, imax = 0, istep = 1;
    float f = 0, fmin = 0, fmax = 0, fstep = 0.1f;
    int badge = KEROSENE_BADGE_NONE;
    bool removed = false;
    bool hidden = false;
    KeroMenu target = 0;
    KeroActionFn onAction = nullptr;
    KeroToggleFn onToggle = nullptr;
    KeroIntFn onInt = nullptr;
    KeroFloatFn onFloat = nullptr;
    KeroTextFn onText = nullptr;
    KeroStringFn onString = nullptr;
    std::string text, prompt;  // Text items: the value and what the prompt asks
    bool saved = false;        // item_set_saved: the value is kept in the addon's values.ini
    std::string saveKey;
    void* user = nullptr;
};

constexpr size_t kMaxSlots = 4096;  // items added to one page since it was last cleared (removed ones keep their slot)

struct AMenu {
    int ui = -1;  // id in ui::
    std::string title;
    std::deque<std::unique_ptr<AItem>> items;     // a slot number is the position + 1
    std::deque<std::unique_ptr<AItem>> graveyard; // cleared items, kept until the end of the frame (the ui may still point at them)
    uint8_t gen = 0;                              // bumped by menu_clear: older handles stop working
    int live = 0;                                 // items not removed (what the Max Items Per Page limit counts)
    bool visible = true;
};

// A KeroItem: page (7 bits), generation (8 bits), slot (17 bits).
KeroItem makeHandle(KeroMenu menu, uint8_t gen, uint32_t slot) { return (menu << 25) | (uint32_t(gen) << 17) | slot; }

struct Subscription {
    int32_t handle;
    uint32_t type;
    KeroEventFn fn;
    void* user;
};

struct AdoptedPed {              // an ambient ped this addon adopted: not spawned, so never deleted
    engine::Handle ped;
    uint32_t side = 0;           // the relationship group it had before
    bool wasMission = false;     // it was already a mission entity, so release leaves that alone
    bool madeMission = false;    // we made it one with KEROSENE_ADOPT_MISSION
};

struct World {
    std::vector<engine::Handle> peds, vehicles;
    std::vector<AdoptedPed> adopted;  // owned too, but released rather than removed
    std::vector<uint32_t> sides;
    std::vector<int32_t> blips;
};

struct Addon {
    Addon(const Module& m, const KeroseneAddonInfoV1& i) : mod(m), info(i), on(!contains(g_cfg.off, i.id)) {}
    Module mod;
    KeroseneAddonInfoV1 info;
    KeroseneApiV1 api{};
    State state = State::Active;
    bool on = true;  // the user's switch for this addon
    std::deque<AMenu> menus;  // KeroMenu is the index + 1
    KeroTickFn tick = nullptr;
    void* tickUser = nullptr;
    int pendingJobs = 0;
    std::vector<int> dirty;   // menus to rebuild at the end of the frame
    std::vector<double> faults;  // times of the latest faults
    std::string lastError;
    double lastSlowLog = -1e9;
    std::vector<Subscription> subs;
    int32_t nextSub = 0;
    double notifyAt = -1e9;               // last notification, for the rate limit
    double logWindow = -1e9;              // start of the current 10 s window of log lines
    double worldPedLimitLogAt = -1e9;     // last generic world-ped limit diagnostic (10 s apart)
    double worldVehicleLimitLogAt = -1e9;  // last generic world-vehicle limit diagnostic
    int logCount = 0, logDropped = 0;
    std::vector<std::string> limitsSaid;  // limits already logged for this addon (once each)
    std::vector<std::string> data[4];     // lines added by add_data / add_location: vehicles, peds, scenarios, locations
    bool feeds = false;                   // it adds to Kerosene's lists (files or add_data): they are reloaded when it comes or goes
    int nextLoc = 1;
    util::Ini values;                     // saved values (values.ini in the addon's data folder)
    bool valuesLoaded = false, valuesDirty = false;
    double valuesAt = -1e9;               // last write
    std::vector<KeroItem> restore;        // items whose saved value is to be handed to the addon on the next tick
    std::vector<Entity> spawned;          // (API 1.2) made by its spawn calls; pruned of what is gone when it's at the limit
    World world;                          // World API entities, sides and blips this addon owns
    // Placement memory: the last 64 points find_spawn_point / find_road_spawn / spawn_ped_placed returned to this
    // addon (a ring), so a burst of spawns spreads out instead of stacking on one pavement node. Cleared with the world.
    engine::Vec3 spawnPoints[64]{};
    int spawnPointCount = 0, spawnPointNext = 0;
    int spawnCovered = 0, spawnOpen = 0;  // results of PREFER_COVER / NEAR_COVER placement so far
    std::atomic<uint32_t> spawnSeq{0};    // rotating start for a query whose seed is 0
};

// An event waiting to be delivered on the UI fiber (spawns and model changes happen on the worker fiber).
struct Pending {
    uint32_t type;
    double time;
    std::vector<uint8_t> data;
    const Addon* except = nullptr;  // (API 1.2) not told: its own spawn call made this entity, and it has the handle
};

// (API 1.2) The addon whose job is running on the worker fiber, while that job's code runs. guarded() clears it around
// every other call into an addon (a tick, a row, an event on the UI fiber while the job waits) and puts it back after,
// so the spawn calls, which wait, work only from inside the calling addon's own job. On Windows the job's fiber is
// checked too, so a script fiber of the addon's own can't call in while its job waits. (Kyuhl's design, #102.)
Addon* g_jobAddon = nullptr;
#ifdef _WIN32
void* g_jobFiber = nullptr;
#endif
std::vector<Pending> g_pending;
bool g_menuWasOpen = false;
bool g_cleanWas = false;
bool g_dataDirty = false;  // an addon came or went: its vehicles, peds and scenarios are reloaded at the end of the frame

std::deque<std::unique_ptr<Addon>> g_addons;
int g_pageId = -1;
bool g_pageDirty = false;  // the Addons page lists something that changed

void fault(Addon& a, const char* what, unsigned code);
void slow(Addon& a, const char* what, double seconds);

#ifdef _WIN32
unsigned sehCall(void (*fn)(void*), void* arg) {
    unsigned code = 0;
    __try {
        fn(arg);
    } __except (code = GetExceptionCode(), EXCEPTION_EXECUTE_HANDLER) {
        return code ? code : 1;
    }
    return 0;
}
#endif
template <class F> void thunk(void* p) { (*static_cast<F*>(p))(); }

// Every call into an addon goes through here: a fault (access violation, thrown exception...) is caught and counted,
// and a slow call is logged. Returns false after a fault.
template <class F> bool guarded(Addon* a, const char* what, F&& f) {
    using Fn = std::remove_reference_t<F>;
    const double t0 = util::now();
    unsigned code = 0;
    Addon* const job = g_jobAddon;  // a job sets it inside f; every other call runs with none
    g_jobAddon = nullptr;
#ifdef _WIN32
    code = sehCall(thunk<Fn>, &f);
#else
    try { f(); } catch (...) { code = 1; }
#endif
    g_jobAddon = job;
    if (a) {
        if (code) fault(*a, what, code);
        // Worker jobs run on the same thread as the UI, but they legitimately WAIT: every yield hands control back
        // to the game and the timer keeps running, so wall-clock time here counts frames spent parked, not work.
        // The slow-callback warning is about UI responsiveness; a job's yields are not that. Keep it for actions,
        // menus, ticks and events (all UI-fiber), and do not raise it for the worker fiber.
        else if (!jobs::onWorker()) slow(*a, what, util::now() - t0);
    }
    return code == 0;
}

Addon* byContext(void* ctx) {
    for (auto& a : g_addons)
        if (a.get() == ctx && a->state == State::Active) return a.get();
    return nullptr;
}

std::string clip(const char* s, size_t chars) {
    std::string out;
    for (; s && *s; ++s)
        if (static_cast<unsigned char>(*s) >= 0x20 && *s != 0x7F) out += *s;
    return util::utf8Prefix(out, chars);
}

// A printf format for one number: exactly one conversion from `allowed` (flags, then a width and a precision of at
// most two digits each), with any text and %% around it; otherwise the default. Kept short: it is printed every frame
// (and passed through the translation lookup of util::fmt, whose translations are checked against the English).
std::string safeFmt(const char* f, const char* allowed, const char* def) {
    if (!f) return def;
    const std::string s = f;
    if (s.size() > 32) return def;
    auto digit = [](char c) { return c >= '0' && c <= '9'; };
    int conversions = 0;
    for (size_t i = 0; i < s.size(); ++i) {
        if (static_cast<unsigned char>(s[i]) < 0x20) return def;
        if (s[i] != '%') continue;
        if (i + 1 < s.size() && s[i + 1] == '%') { ++i; continue; }  // a literal percent sign
        size_t q = i + 1;
        while (q < s.size() && strchr("-+ 0#", s[q])) ++q;
        size_t d = q;
        while (q < s.size() && digit(s[q])) ++q;
        if (q - d > 2) return def;
        if (q < s.size() && s[q] == '.') {
            d = ++q;
            while (q < s.size() && digit(s[q])) ++q;
            if (q - d > 2) return def;
        }
        if (q >= s.size() || !strchr(allowed, s[q]) || ++conversions > 1) return def;
        i = q;
    }
    return conversions == 1 ? s : def;
}

bool validId(const char* id) {
    if (!id || !*id) return false;
    for (const char* p = id; *p; ++p)
        if (!isalnum(static_cast<unsigned char>(*p)) && *p != '.' && *p != '_' && *p != '-') return false;
    // The id names a folder: no "..", and no leading or trailing dot.
    return id[0] != '.' && id[strlen(id) - 1] != '.' && !strstr(id, "..");
}

// An addon hit one of the user's limits: said once in the log, so the author can find out why.
void limitReached(Addon& a, const char* what) {
    if (contains(a.limitsSaid, what)) return;
    a.limitsSaid.push_back(what);
    util::log("addon %s: the limit for %s is reached (Settings > Advanced > Addon Settings > Limits)", a.info.id, what);
}

AMenu* menuOf(Addon& a, KeroMenu m) { return m >= 1 && m <= a.menus.size() ? &a.menus[m - 1] : nullptr; }

AItem* itemOf(Addon& a, KeroItem h, int* menuIndex = nullptr) {
    const uint32_t mi = (h >> 25), gen = (h >> 17) & 0xFF, ii = (h & 0x1FFFF);
    if (!mi || !ii || mi > a.menus.size() || gen != a.menus[mi - 1].gen || ii > a.menus[mi - 1].items.size()) return nullptr;
    AItem& it = *a.menus[mi - 1].items[ii - 1];
    if (it.removed) return nullptr;
    if (menuIndex) *menuIndex = int(mi - 1);
    return &it;
}

// ---- saved values ----------------------------------------------------------------------------------------
std::wstring addonDirW(const Addon& a) {
    std::wstring d = util::dataDir() + L"addons\\";
    for (const char* c = a.info.id; *c; ++c) d += wchar_t(*c);  // ids are plain ASCII (validId)
    return d + L"\\";
}

std::string valueText(const AItem& it) {
    switch (it.kind) {
    case Kind::Toggle: return it.b ? "1" : "0";
    case Kind::Int: case Kind::List: return std::to_string(it.i);
    case Kind::Float: return util::fmt("%.6g", double(it.f));
    case Kind::Text: return it.text;
    default: return "";
    }
}

// Sets the item to a saved value (clamped like any value). False if it can't be read.
bool applyValue(AItem& it, const std::string& v) {
    switch (it.kind) {
    case Kind::Toggle: it.b = v == "1"; return true;
    case Kind::Int: it.i = std::min(std::max(int(strtol(v.c_str(), nullptr, 10)), it.imin), it.imax); return true;
    case Kind::List: it.i = std::min(std::max(int(strtol(v.c_str(), nullptr, 10)), 0), int(it.opts.size()) - 1); return true;
    case Kind::Float: {
        const float f = strtof(v.c_str(), nullptr);
        if (!std::isfinite(f)) return false;
        it.f = std::min(std::max(f, it.fmin), it.fmax);
        return true;
    }
    case Kind::Text: it.text = clip(v.c_str(), KEROSENE_MAX_TEXT); return true;
    default: return false;
    }
}

// A saved item changed: remember it (written a moment later, in addons::tick).
void noteChange(Addon& a, const AItem& it) {
    if (!it.saved || !g_cfg.saveValues) return;
    a.values.set(it.saveKey, valueText(it));
    a.valuesDirty = true;
}

void flushValues(Addon& a) {
    if (!a.valuesDirty) return;
    a.valuesDirty = false;
    a.valuesAt = util::now();
    CreateDirectoryW((util::dataDir() + L"addons\\").c_str(), nullptr);
    CreateDirectoryW(addonDirW(a).c_str(), nullptr);
    if (!a.values.save(addonDirW(a) + L"values.ini", "# Kerosene: values this addon asked to keep (page/label = value)\n"))
        util::log("addon %s: could not write values.ini", a.info.id);
}

void markDirty(Addon& a, int menuIndex) {
    if (std::find(a.dirty.begin(), a.dirty.end(), menuIndex) == a.dirty.end()) a.dirty.push_back(menuIndex);
}

// Does the addon's data folder hold lists or themes for Kerosene? (Only then are the lists reloaded when it starts.)
bool hasDataFiles(const Addon& a) {
    static const wchar_t* const kFiles[] = {L"vehicles.txt", L"peds.txt", L"scenarios.txt", L"locations.txt"};
    const std::wstring dir = addonDirW(a);
    for (const wchar_t* f : kFiles)
        if (util::fileExists(dir + f)) return true;
#ifdef _WIN32
    const DWORD at = GetFileAttributesW((dir + L"themes").c_str());
    return at != INVALID_FILE_ATTRIBUTES && (at & FILE_ATTRIBUTE_DIRECTORY);
#else
    return false;
#endif
}

// An adopted ped goes back to the world as it was: its group, its tasks, and its mission flag if we set it. Kerosene
// never deletes an adopted ped, so this is also what an unload, a fault or a reload does. Dead peds are just dropped.
void releaseAdopted(Addon& a, size_t i) {
    const AdoptedPed ad = a.world.adopted[i];
    a.world.adopted.erase(a.world.adopted.begin() + long(i));
    const engine::Handle p = ad.ped;
    pedammo::untrack(p, &a);  // a released ped is no longer this addon's to count rounds for
    if (!engine::entity::exists(p) || engine::entity::isDead(p)) return;
    if (ad.side) engine::ped::setSideGuarded(p, ad.side);
    engine::ped::clearTasksGuarded(p);
    if (ad.madeMission && !ad.wasMission) engine::entity::noLongerNeeded(p);
    static double lastLog = -1e9;
    const double now = util::now();
    if (now - lastLog >= 2.0) {
        lastLog = now;
        util::log("world: released 0x%016llX%016llX", (unsigned long long)p.a, (unsigned long long)p.b);
    }
}

// Everything the World API made for this addon goes: its blips, its peds, its vehicles (occupants first) and its sides.
void worldCleanup(Addon& a) {
    pedammo::untrackOwner(&a);  // its finite-ammo estimates end with its world
    for (int32_t b : a.world.blips) {
        int blip = b;
        engine::blips::remove(blip);
    }
    a.world.blips.clear();
    // Adopted peds are released, never deleted, and before the sides they are on go away.
    for (size_t i = a.world.adopted.size(); i-- > 0;) releaseAdopted(a, i);
    for (engine::Handle& p : a.world.peds) engine::entity::remove(p);
    a.world.peds.clear();
    for (engine::Handle& v : a.world.vehicles) {
        for (int seat = -1; seat < 8; ++seat) {  // empty the seats before the vehicle goes
            engine::Handle occ = engine::vehicle::pedInSeat(v, seat);
            if (occ.valid()) engine::entity::remove(occ);
        }
        engine::entity::remove(v);
    }
    a.world.vehicles.clear();
    a.spawnPointCount = 0;
    a.spawnPointNext = 0;
    a.spawnCovered = 0;
    a.spawnOpen = 0;
    // A player relation set through player_side_relation goes back to neutral before the group is freed.
    const engine::Handle player = engine::world::player();
    const uint32_t playerGroup = engine::entity::exists(player) ? engine::ped::sideGuarded(player) : 0;
    for (uint32_t s : a.world.sides) {
        if (playerGroup) engine::ped::setSideRelation(s, playerGroup, KEROSENE_REL_NEUTRAL);
        engine::ped::removeSide(s);
    }
    a.world.sides.clear();
}

// The addon stops being called; its pages say so the next time they are drawn.
void retire(Addon& a, State to) {
    worldCleanup(a);
    flushValues(a);
    a.state = to;
    // Its vehicles, peds, scenarios, places and themes go: a full reload, so only when it had some.
    if (a.feeds || hasDataFiles(a)) g_dataDirty = true;
    a.tick = nullptr;
    a.subs.clear();
    for (size_t i = 0; i < a.menus.size(); ++i) markDirty(a, int(i));
    g_pageDirty = true;
}

std::string faultText(unsigned code) {
#ifdef _WIN32
    return code == 0xC0000005u ? "access violation" : util::fmt("exception 0x%08X", code);
#else
    return util::fmt("exception %u", code);
#endif
}

void fault(Addon& a, const char* what, unsigned code) {
    const double now = util::now();
    a.faults.erase(std::remove_if(a.faults.begin(), a.faults.end(), [&](double t) { return now - t > g_cfg.faultWindow; }), a.faults.end());
    a.faults.push_back(now);
    a.lastError = util::fmt("%s: %s", what, i18n::tr(faultText(code)).c_str());
    util::log("addon %s faulted in %s (%s), %d in the last %d s", a.info.id, what, faultText(code).c_str(), int(a.faults.size()), g_cfg.faultWindow);
    if (a.state != State::Active || int(a.faults.size()) < g_cfg.faultLimit) return;
    // Off and saved as off, so it stays off until the user switches it back on.
    a.on = false;
    if (!contains(g_cfg.off, a.info.id)) g_cfg.off.push_back(a.info.id);
    retire(a, State::Faulted);
    settingsm::save();
    util::notify("Addon %s switched off after %d faults (Settings > Advanced > Addon Settings)", a.info.name, int(a.faults.size()));
}

void slow(Addon& a, const char* what, double seconds) {
    if (g_cfg.slowMs <= 0 || seconds * 1000.0 < g_cfg.slowMs) return;
    if (!strcmp(what, "job")) return;  // a job runs on the worker and may WAIT: its time is the game's, not a stall (0.12.1)
    const double now = util::now();
    if (now - a.lastSlowLog < 10.0) return;  // not more than a line per 10 s
    a.lastSlowLog = now;
    util::log("addon %s: %s took %.1f ms (limit %d ms)", a.info.id, what, seconds * 1000.0, g_cfg.slowMs);
}

void rebuild(Addon* a, int mi, ui::Menu& m) {
    if (a->state != State::Active) {
        m.info(a->state == State::Disabled ? "This addon is switched off" : a->state == State::Faulted ? "This addon was switched off after repeated faults" : a->state == State::Rejected ? "This addon failed to start" : "This addon is no longer loaded",
               "Switch it on in Settings > Advanced > Addon Settings.");
        return;
    }
    // An item's function runs only while the addon does: a row may still be on screen for the rest of the frame in
    // which the addon was switched off, faulted or found unloaded.
    auto live = [a] { return a->state == State::Active; };
    const auto& items = a->menus[mi].items;
    for (size_t slot = 0; slot < items.size(); ++slot) {
        AItem& it = *items[slot];
        if (it.removed || it.hidden) continue;
        AItem* p = &it;  // owned by a unique_ptr: stays put until the page is cleared (and then until the frame ends)
        switch (it.kind) {
        case Kind::Action:
            m.action(it.label, it.desc, [a, p, live] { if (live()) guarded(a, "action", [&] { if (p->onAction) p->onAction(p->user); }); });
            break;
        case Kind::Toggle:
            m.toggle(it.label, &p->b, it.desc, [a, p, live] {
                if (!live()) return;
                noteChange(*a, *p);
                guarded(a, "toggle", [&] { if (p->onToggle) p->onToggle(p->user, p->b ? 1 : 0); });
            });
            break;
        case Kind::Int:
            m.integer(it.label, &p->i, it.imin, it.imax, it.istep, p->fmt.c_str(), it.desc, [a, p, live] {
                if (!live()) return;
                noteChange(*a, *p);
                guarded(a, "int", [&] { if (p->onInt) p->onInt(p->user, p->i); });
            });
            break;
        case Kind::Float:
            m.real(it.label, &p->f, it.fmin, it.fmax, it.fstep, p->fmt.c_str(), it.desc, [a, p, live] {
                if (!live()) return;
                noteChange(*a, *p);
                guarded(a, "float", [&] { if (p->onFloat) p->onFloat(p->user, p->f); });
            });
            break;
        case Kind::List:
            m.list(it.label, &p->i, it.opts, it.desc, [a, p, live] {
                if (!live()) return;
                noteChange(*a, *p);
                guarded(a, "list", [&] { if (p->onInt) p->onInt(p->user, p->i); });
            });
            break;
        case Kind::Link: {
            AMenu* t = menuOf(*a, it.target);
            if (t && t->visible) m.link(it.label, t->ui, it.desc);
            break;
        }
        case Kind::Text: {
            // By slot number (a deque's elements aren't contiguous, so no pointer arithmetic on them).
            const KeroItem h = makeHandle(KeroMenu(mi + 1), a->menus[mi].gen, uint32_t(slot) + 1);
            m.action(it.label, it.desc, [a, h, live] {
                AItem* q = live() ? itemOf(*a, h) : nullptr;
                if (!q) return;
                ui::textInput(q->prompt.empty() ? q->label : q->prompt, q->text, [a, h](const std::string& v) {
                    AItem* r = a->state == State::Active ? itemOf(*a, h) : nullptr;
                    if (!r) return;
                    r->text = clip(v.c_str(), KEROSENE_MAX_TEXT);
                    noteChange(*a, *r);
                    markDirty(*a, int((h >> 25) - 1));
                    guarded(a, "text", [&] { if (r->onString) r->onString(r->user, r->text.c_str()); });
                });
            }).val([p] { return p->text.empty() ? i18n::tr("(empty)") : p->text; });
            break;
        }
        case Kind::Header:  // a heading, or a plain line when the label is empty
            m.info(it.label.empty() ? std::string("--------") : "---- " + it.label + " ----", it.desc, [] { return std::string(); });
            break;
        case Kind::Info:
            m.info(it.label, it.desc, [a, p, live] {
                char buf[KEROSENE_MAX_TEXT + 1] = {};
                if (!p->onText || !live()) return std::string();
                guarded(a, "info", [&] { p->onText(p->user, buf, KEROSENE_MAX_TEXT); });
                buf[KEROSENE_MAX_TEXT] = 0;
                return clip(buf, KEROSENE_MAX_TEXT);
            });
            break;
        }
        if (it.badge == KEROSENE_BADGE_EXP) m.exp();
        else if (it.badge == KEROSENE_BADGE_NA) m.na();
    }
}

KeroItem addItem(void* ctx, KeroMenu menu, Kind kind, const char* label, const char* desc, AItem** out) {
    Addon* a = byContext(ctx);
    AMenu* m = a ? menuOf(*a, menu) : nullptr;
    if (!m || !label || m->items.size() >= kMaxSlots) return 0;  // label may be empty (a separator)
    if (m->live >= g_cfg.maxItems) {
        limitReached(*a, "items per page");
        return 0;
    }
    m->items.push_back(std::make_unique<AItem>());
    ++m->live;
    AItem& it = *m->items.back();
    it.kind = kind;
    it.label = clip(label, KEROSENE_MAX_LABEL);
    it.desc = clip(desc, KEROSENE_MAX_DESCRIPTION);
    *out = &it;
    markDirty(*a, int(menu - 1));
    return makeHandle(menu, m->gen, uint32_t(m->items.size()));
}

// ---- the API table ---------------------------------------------------------------------------------------
int32_t KEROSENE_CALL api_register_tick(void* ctx, KeroTickFn fn, void* user) {
    Addon* a = byContext(ctx);
    if (!a) return KEROSENE_NOT_ACTIVE;
    a->tick = fn;
    a->tickUser = user;
    return KEROSENE_OK;
}

int32_t KEROSENE_CALL api_unregister_addon(void* ctx) {
    Addon* a = byContext(ctx);
    if (!a) return KEROSENE_NOT_ACTIVE;
    retire(*a, State::Gone);
    util::log("addon %s: unregistered", a->info.id);
    return KEROSENE_OK;
}

int32_t KEROSENE_CALL api_post_job(void* ctx, const char* label, KeroJobFn fn, void* user) {
    Addon* a = byContext(ctx);
    if (!a) return KEROSENE_NOT_ACTIVE;
    if (!fn) return KEROSENE_BAD_ARG;
    // Addons together leave 8 of the worker's 32 places to Kerosene, so a busy addon never makes a spawn say "Busy".
    if (a->pendingJobs >= g_cfg.jobCap || jobs::queued() >= 24) return KEROSENE_QUEUE_FULL;
    ++a->pendingJobs;
    const std::string name = clip(label, 40);
    const bool queued = jobs::post(name.empty() ? a->info.name : name.c_str(), [a, fn, user] {
        --a->pendingJobs;
        if (a->state != State::Active) return;
        guarded(a, "job", [&] {
            g_jobAddon = a;  // the spawn calls are allowed from here on (guarded puts the old value back after)
#ifdef _WIN32
            g_jobFiber = GetCurrentFiber();
#endif
            fn(user);
        });
    });
    if (!queued) --a->pendingJobs;
    return queued ? KEROSENE_OK : KEROSENE_QUEUE_FULL;
}

KeroMenu KEROSENE_CALL api_menu_create(void* ctx, const char* title) {
    Addon* a = byContext(ctx);
    if (!a || !title) return 0;
    if (a->menus.size() >= size_t(g_cfg.maxPages)) {
        limitReached(*a, "pages");
        return 0;
    }
    const int mi = int(a->menus.size());
    a->menus.emplace_back();
    a->menus.back().title = clip(title, KEROSENE_MAX_LABEL);
    a->menus.back().ui = ui::create(a->menus.back().title.c_str());
    ui::get(a->menus.back().ui).rebuild = [a, mi](ui::Menu& m) { rebuild(a, mi, m); };
    ui::get(a->menus.back().ui).remember = false;  // an addon keeps its own values (Save Addon Values)
    return KeroMenu(mi + 1);
}

int32_t KEROSENE_CALL api_menu_set_visible(void* ctx, KeroMenu menu, int32_t visible) {
    Addon* a = byContext(ctx);
    AMenu* m = a ? menuOf(*a, menu) : nullptr;
    if (!m) return KEROSENE_BAD_HANDLE;
    m->visible = visible != 0;
    for (size_t i = 0; i < a->menus.size(); ++i) markDirty(*a, int(i));
    return KEROSENE_OK;
}

KeroItem KEROSENE_CALL api_add_action(void* ctx, KeroMenu menu, const char* label, const char* desc, KeroActionFn fn, void* user) {
    AItem* it;
    const KeroItem h = addItem(ctx, menu, Kind::Action, label, desc, &it);
    if (h) { it->onAction = fn; it->user = user; }
    return h;
}

KeroItem KEROSENE_CALL api_add_toggle(void* ctx, KeroMenu menu, const char* label, const char* desc, int32_t initial,
                                      KeroToggleFn fn, void* user) {
    AItem* it;
    const KeroItem h = addItem(ctx, menu, Kind::Toggle, label, desc, &it);
    if (h) { it->b = initial != 0; it->onToggle = fn; it->user = user; }
    return h;
}

KeroItem KEROSENE_CALL api_add_int(void* ctx, KeroMenu menu, const char* label, const char* desc, int32_t initial, int32_t mn,
                                   int32_t mx, int32_t step, const char* fmt, KeroIntFn fn, void* user) {
    if (mn > mx) return 0;
    AItem* it;
    const KeroItem h = addItem(ctx, menu, Kind::Int, label, desc, &it);
    if (!h) return 0;
    it->imin = mn; it->imax = mx; it->istep = step > 0 ? step : 1;
    it->i = std::min(std::max(initial, mn), mx);
    it->fmt = safeFmt(fmt, "di", "%d");
    it->onInt = fn; it->user = user;
    return h;
}

KeroItem KEROSENE_CALL api_add_float(void* ctx, KeroMenu menu, const char* label, const char* desc, float initial, float mn,
                                     float mx, float step, const char* fmt, KeroFloatFn fn, void* user) {
    if (!(mn <= mx)) return 0;
    AItem* it;
    const KeroItem h = addItem(ctx, menu, Kind::Float, label, desc, &it);
    if (!h) return 0;
    it->fmin = mn; it->fmax = mx; it->fstep = step > 0 ? step : 0.1f;
    it->f = std::min(std::max(initial, mn), mx);
    it->fmt = safeFmt(fmt, "fFgGeE", "%.2f");
    it->onFloat = fn; it->user = user;
    return h;
}

KeroItem KEROSENE_CALL api_add_list(void* ctx, KeroMenu menu, const char* label, const char* desc, const char* const* options,
                                    uint32_t count, int32_t initial, KeroIntFn fn, void* user) {
    if (!options || !count || count > uint32_t(KEROSENE_MAX_OPTIONS)) return 0;
    AItem* it;
    const KeroItem h = addItem(ctx, menu, Kind::List, label, desc, &it);
    if (!h) return 0;
    for (uint32_t k = 0; k < count; ++k) it->opts.push_back(clip(options[k], KEROSENE_MAX_OPTION));
    it->i = std::min(std::max(initial, 0), int(count) - 1);
    it->onInt = fn; it->user = user;
    return h;
}

KeroItem KEROSENE_CALL api_add_link(void* ctx, KeroMenu menu, const char* label, const char* desc, KeroMenu target) {
    Addon* a = byContext(ctx);
    if (!a || !menuOf(*a, target)) return 0;
    AItem* it;
    const KeroItem h = addItem(ctx, menu, Kind::Link, label, desc, &it);
    if (h) it->target = target;
    return h;
}

KeroItem KEROSENE_CALL api_add_text_input(void* ctx, KeroMenu menu, const char* label, const char* desc, const char* prompt,
                                          const char* initial, KeroStringFn fn, void* user) {
    AItem* it;
    const KeroItem h = addItem(ctx, menu, Kind::Text, label, desc, &it);
    if (!h) return 0;
    it->prompt = clip(prompt, KEROSENE_MAX_LABEL);
    it->text = clip(initial, KEROSENE_MAX_TEXT);
    it->onString = fn; it->user = user;
    return h;
}

int32_t KEROSENE_CALL api_item_set_text(void* ctx, KeroItem h, const char* text) {
    Addon* a = byContext(ctx);
    int mi;
    AItem* it = a && text ? itemOf(*a, h, &mi) : nullptr;
    if (!it || it->kind != Kind::Text) return KEROSENE_BAD_HANDLE;
    it->text = clip(text, KEROSENE_MAX_TEXT);
    noteChange(*a, *it);
    markDirty(*a, mi);
    return KEROSENE_OK;
}

// Keep this item's value between sessions (see the header). The saved value, if any, replaces the one it was created with
// and is handed to the addon's callback on the next tick.
int32_t KEROSENE_CALL api_item_set_saved(void* ctx, KeroItem h, int32_t saved) {
    Addon* a = byContext(ctx);
    int mi;
    AItem* it = a ? itemOf(*a, h, &mi) : nullptr;
    if (!it || it->kind == Kind::Action || it->kind == Kind::Link || it->kind == Kind::Info || it->kind == Kind::Header) return KEROSENE_BAD_HANDLE;
    if (!saved || !g_cfg.saveValues) {
        it->saved = false;
        return KEROSENE_OK;
    }
    std::string key = a->menus[mi].title + "/" + it->label;
    for (char& c : key)
        if (c == '=' || c == '\n' || c == '\r') c = '_';
    if (key[0] == '#' || key[0] == ';' || key[0] == '[') key[0] = '_';
    it->saved = true;
    it->saveKey = key;
    if (!a->valuesLoaded) {
        a->valuesLoaded = true;
        a->values.load(addonDirW(*a) + L"values.ini");
    }
    for (const auto& kv : a->values.kv) {
        if (kv.first != key) continue;
        const std::string before = valueText(*it);
        if (applyValue(*it, kv.second) && valueText(*it) != before) {
            a->restore.push_back(h);
            markDirty(*a, mi);
        }
        break;
    }
    return KEROSENE_OK;
}

KeroItem KEROSENE_CALL api_add_header(void* ctx, KeroMenu menu, const char* label) {
    AItem* it;
    return addItem(ctx, menu, Kind::Header, label ? label : "", "", &it);
}

KeroItem KEROSENE_CALL api_add_info(void* ctx, KeroMenu menu, const char* label, const char* desc, KeroTextFn fn, void* user) {
    AItem* it;
    const KeroItem h = addItem(ctx, menu, Kind::Info, label, desc, &it);
    if (h) { it->onText = fn; it->user = user; }
    return h;
}

int32_t KEROSENE_CALL api_item_set_label(void* ctx, KeroItem h, const char* label) {
    Addon* a = byContext(ctx);
    int mi;
    AItem* it = a && label ? itemOf(*a, h, &mi) : nullptr;
    if (!it) return KEROSENE_BAD_HANDLE;
    it->label = clip(label, KEROSENE_MAX_LABEL);
    markDirty(*a, mi);
    return KEROSENE_OK;
}

int32_t KEROSENE_CALL api_item_set_badge(void* ctx, KeroItem h, int32_t badge) {
    Addon* a = byContext(ctx);
    int mi;
    AItem* it = a ? itemOf(*a, h, &mi) : nullptr;
    if (!it || badge < KEROSENE_BADGE_NONE || badge > KEROSENE_BADGE_NA) return KEROSENE_BAD_HANDLE;
    it->badge = badge;
    markDirty(*a, mi);
    return KEROSENE_OK;
}

int32_t KEROSENE_CALL api_item_set_toggle(void* ctx, KeroItem h, int32_t v) {
    Addon* a = byContext(ctx);
    AItem* it = a ? itemOf(*a, h) : nullptr;
    if (!it || it->kind != Kind::Toggle) return KEROSENE_BAD_HANDLE;
    it->b = v != 0;
    noteChange(*a, *it);
    return KEROSENE_OK;
}

int32_t KEROSENE_CALL api_item_set_int(void* ctx, KeroItem h, int32_t v) {
    Addon* a = byContext(ctx);
    AItem* it = a ? itemOf(*a, h) : nullptr;
    if (!it || it->kind != Kind::Int) return KEROSENE_BAD_HANDLE;
    it->i = std::min(std::max(v, it->imin), it->imax);
    noteChange(*a, *it);
    return KEROSENE_OK;
}

int32_t KEROSENE_CALL api_item_set_float(void* ctx, KeroItem h, float v) {
    Addon* a = byContext(ctx);
    AItem* it = a ? itemOf(*a, h) : nullptr;
    if (!it || it->kind != Kind::Float) return KEROSENE_BAD_HANDLE;
    it->f = std::min(std::max(v, it->fmin), it->fmax);
    noteChange(*a, *it);
    return KEROSENE_OK;
}

int32_t KEROSENE_CALL api_item_set_list(void* ctx, KeroItem h, int32_t index) {
    Addon* a = byContext(ctx);
    AItem* it = a ? itemOf(*a, h) : nullptr;
    if (!it || it->kind != Kind::List) return KEROSENE_BAD_HANDLE;
    it->i = std::min(std::max(index, 0), int(it->opts.size()) - 1);
    noteChange(*a, *it);
    return KEROSENE_OK;
}

int32_t KEROSENE_CALL api_item_remove(void* ctx, KeroItem h) {
    Addon* a = byContext(ctx);
    int mi;
    AItem* it = a ? itemOf(*a, h, &mi) : nullptr;
    if (!it) return KEROSENE_BAD_HANDLE;
    it->removed = true;
    --a->menus[size_t(mi)].live;
    markDirty(*a, mi);
    return KEROSENE_OK;
}

int32_t KEROSENE_CALL api_item_set_visible(void* ctx, KeroItem h, int32_t visible) {
    Addon* a = byContext(ctx);
    int mi;
    AItem* it = a ? itemOf(*a, h, &mi) : nullptr;
    if (!it) return KEROSENE_BAD_HANDLE;
    it->hidden = visible == 0;
    markDirty(*a, mi);
    return KEROSENE_OK;
}

int32_t KEROSENE_CALL api_item_set_description(void* ctx, KeroItem h, const char* text) {
    Addon* a = byContext(ctx);
    int mi;
    AItem* it = a && text ? itemOf(*a, h, &mi) : nullptr;
    if (!it) return KEROSENE_BAD_HANDLE;
    it->desc = clip(text, KEROSENE_MAX_DESCRIPTION);
    markDirty(*a, mi);
    return KEROSENE_OK;
}

// Removes every item of a page at once (the handles of the old items stop working). The items are freed at the end of the frame.
int32_t KEROSENE_CALL api_menu_clear(void* ctx, KeroMenu menu) {
    Addon* a = byContext(ctx);
    AMenu* m = a ? menuOf(*a, menu) : nullptr;
    if (!m) return KEROSENE_BAD_HANDLE;
    for (auto& it : m->items) m->graveyard.push_back(std::move(it));
    m->items.clear();
    m->live = 0;
    ++m->gen;
    markDirty(*a, int(menu - 1));
    return KEROSENE_OK;
}

// <mods>\Kerosene\addons\<id>\ (made if missing), UTF-8, with the closing backslash.
int32_t KEROSENE_CALL api_get_data_dir(void* ctx, char* out, uint32_t capacity) {
    Addon* a = byContext(ctx);
    if (!a) return KEROSENE_NOT_ACTIVE;
    if (!out || !capacity) return KEROSENE_BAD_ARG;
    std::wstring dir = util::dataDir() + L"addons\\";
    CreateDirectoryW(dir.c_str(), nullptr);
    for (const char* c = a->info.id; *c; ++c) dir += wchar_t(*c);  // ids are plain ASCII (validId)
    dir += L"\\";
    CreateDirectoryW(dir.c_str(), nullptr);
    const std::string path = util::toUtf8(dir);
    if (path.size() + 1 > capacity) {
        out[0] = 0;
        return KEROSENE_LIMIT;
    }
    memcpy(out, path.c_str(), path.size() + 1);
    return KEROSENE_OK;
}

bool plainText(const char* s, size_t max) {
    if (!s || !*s || strlen(s) > max) return false;
    for (const unsigned char* c = reinterpret_cast<const unsigned char*>(s); *c; ++c)
        if (*c < 32 || *c == '|' || *c == 127) return false;
    return true;
}

int32_t KEROSENE_CALL api_add_data(void* ctx, int32_t kind, const char* category, const char* name, uint64_t key) {
    Addon* a = byContext(ctx);
    if (!a) return KEROSENE_NOT_ACTIVE;
    if (kind < 0 || kind > 2 || !plainText(name, 64) || (category && *category && !plainText(category, 48))) return KEROSENE_BAD_ARG;
    auto& v = a->data[kind];
    if (int(v.size()) >= g_cfg.maxData) {
        limitReached(*a, "vehicles, peds or scenarios added");
        return KEROSENE_LIMIT;
    }
    std::string line;
    if (kind == 2) line = util::fmt("%s|0x%X", name, unsigned(key ? key : util::joaat(name)));
    else line = util::fmt("%s|%s|0x%016llX", category && *category ? category : "Other", name, (unsigned long long)(key ? key : util::modelKey(name)));
    v.push_back(line);
    a->feeds = true;
    g_dataDirty = true;
    return KEROSENE_OK;
}

int32_t KEROSENE_CALL api_add_location(void* ctx, const char* name, float x, float y, float z, const char* region, const char* district, const char* category) {
    Addon* a = byContext(ctx);
    if (!a) return KEROSENE_NOT_ACTIVE;
    auto optional = [](const char* s) { return !s || !*s || plainText(s, 48); };
    if (!plainText(name, 64) || !std::isfinite(x) || !std::isfinite(y) || !std::isfinite(z) || !optional(region) || !optional(district) || !optional(category)) return KEROSENE_BAD_ARG;
    if (int(a->data[3].size()) >= g_cfg.maxData) {
        limitReached(*a, "locations added");
        return KEROSENE_LIMIT;
    }
    a->data[3].push_back(util::fmt("%d|%.2f|%.2f|%.2f|%s|%s|%s||%s|", a->nextLoc++, x, y, z, region ? region : "", district ? district : "", category ? category : "", name));
    a->feeds = true;
    g_dataDirty = true;
    return KEROSENE_OK;
}

uint32_t KEROSENE_CALL api_get_state(void* ctx) {
    if (!byContext(ctx)) return 0;
    return (ui::isOpen() ? KEROSENE_STATE_MENU_OPEN : 0) | (ui::settings.cleanMode ? KEROSENE_STATE_CLEAN_MODE : 0) |
           (ui::captureState() == 1 ? KEROSENE_STATE_HIDDEN_FROM_CAPTURE : 0);
}

void KEROSENE_CALL api_notify(void* ctx, const char* text) {
    Addon* a = byContext(ctx);
    if (!a || !text) return;
    const double now = util::now();
    if (now - a->notifyAt < g_cfg.notifyMs / 1000.0) return;  // a message at most every notifyMs per addon
    a->notifyAt = now;
    util::notify("%s", clip(text, 120).c_str());
}

void KEROSENE_CALL api_log(void* ctx, int32_t level, const char* text) {
    Addon* a = byContext(ctx);
    static const char* const tag[] = {"", " warning", " error"};
    if (!a || !text) return;
    const double now = util::now();
    if (now - a->logWindow >= 10.0) {  // at most logLines lines per 10 s per addon
        if (a->logDropped) util::log("addon %s: %d log lines dropped", a->info.id, a->logDropped);
        a->logWindow = now;
        a->logCount = a->logDropped = 0;
    }
    if (a->logCount >= g_cfg.logLines) { ++a->logDropped; return; }
    ++a->logCount;
    util::log("addon %s%s: %s", a->info.id, tag[std::min(std::max(level, 0), 2)], clip(text, 400).c_str());
}

int32_t KEROSENE_CALL api_subscribe(void* ctx, uint32_t type, KeroEventFn fn, void* user) {
    Addon* a = byContext(ctx);
    if (!a || !fn || type < KEROSENE_EVENT_MENU_OPENED || type > KEROSENE_EVENT_CLEAN_MODE_CHANGED) return 0;
    if (a->subs.size() >= size_t(g_cfg.maxSubs)) {
        limitReached(*a, "event subscriptions");
        return 0;
    }
    a->subs.push_back({++a->nextSub, type, fn, user});
    return a->nextSub;
}

int32_t KEROSENE_CALL api_unsubscribe(void* ctx, int32_t handle) {
    Addon* a = byContext(ctx);
    if (!a) return KEROSENE_NOT_ACTIVE;
    for (size_t i = 0; i < a->subs.size(); ++i)
        if (a->subs[i].handle == handle) {
            a->subs.erase(a->subs.begin() + long(i));
            return KEROSENE_OK;
        }
    return KEROSENE_BAD_HANDLE;
}

// ---- spawning (API 1.2, Kyuhl's #102) -------------------------------------------------------------------------
// Kerosene's own creation path (game::createVehicle / createPed / createObject, Kerosene's slot first, then ViceHook's
// spawn*), done the way its own spawners do it: model checked and loaded, made, once more after 250 ms if the game
// refused, the model released, then a mission entity facing `heading`. #102 called the create alone: without the model
// requested first, a model not already in memory was left to the create's own wait (the Vehicle Spawner loads first
// for that reason, vehicles.cpp), a refused create wasn't retried, a ped faced its spawn heading only by chance, and the
// model was never released.
bool inOwnJob(const Addon* a) {
    if (!a || g_jobAddon != a) return false;
#ifdef _WIN32
    if (GetCurrentFiber() != g_jobFiber) return false;
#endif
    return true;
}
bool sane(float v, float lim) { return std::isfinite(v) && std::fabs(v) <= lim; }
const char* kindName(int kind) { return kind == KEROSENE_ENTITY_VEHICLE ? "vehicle" : kind == KEROSENE_ENTITY_PED ? "ped" : "object"; }
// What the game says the key is now. Some ped models are only known once they've been requested (peds.cpp checks
// after loading for that reason), so a -1 before loading is not the last word.
int gameKindOf(uint64_t key) {
    if (!key) return -1;
    if (game::modelIsVehicle(key)) return KEROSENE_ENTITY_VEHICLE;
    if (game::modelIsPed(key)) return KEROSENE_ENTITY_PED;
    return game::modelValid(key) ? KEROSENE_ENTITY_OBJECT : -1;
}
// Kerosene's own lists first (a model they list and the game hasn't rejected), then the game.
int modelKindOf(uint64_t key) {
    if (!key) return -1;
    if (const models::Model* m = models::find(models::VEHICLES, key); m && m->state >= 0) return KEROSENE_ENTITY_VEHICLE;
    if (const models::Model* m = models::find(models::PEDS, key); m && m->state >= 0) return KEROSENE_ENTITY_PED;
    return gameKindOf(key);
}
// An addon's spawns still alive (what Max Spawned Entities counts): the gone ones dropped.
int aliveSpawns(Addon& a) {
    a.spawned.erase(std::remove_if(a.spawned.begin(), a.spawned.end(), [](const Entity& e) { return !game::exists(e); }), a.spawned.end());
    return int(a.spawned.size());
}

int32_t spawn(void* ctx, int kind, uint64_t key, float x, float y, float z, float heading, uint64_t out[2]) {
    if (out) out[0] = out[1] = 0;
    Addon* a = byContext(ctx);
    if (!a) return KEROSENE_NOT_ACTIVE;
    if (!inOwnJob(a)) return KEROSENE_NOT_IN_JOB;
    if (!out || !key || !sane(x, 1e5f) || !sane(y, 1e5f) || !sane(z, 1e5f) || !sane(heading, 1e4f)) return KEROSENE_BAD_ARG;
    const char* what = kindName(kind);
    auto wrongKind = [&](int is) {
        util::log("addon %s: spawn_%s 0x%016llX: %s", a->info.id, what, (unsigned long long)key,
                  is < 0 ? "not a model in this game build" : util::fmt("a %s model, not a %s", kindName(is), what).c_str());
        return KEROSENE_BAD_ARG;
    };
    const int known = modelKindOf(key);
    if (known >= 0 && known != kind) return wrongKind(known);  // another kind for sure: refused before anything loads
    if (int(a->spawned.size()) >= g_cfg.maxSpawns && aliveSpawns(*a) >= g_cfg.maxSpawns) {
        limitReached(*a, "spawned entities");
        return KEROSENE_LIMIT;
    }
    const Vector3 at = game::vec(x, y, z);
    if (!game::loadModel(key, 6000)) util::log("addon %s: spawn_%s 0x%016llX not loaded after 6 s, creating anyway", a->info.id, what, (unsigned long long)key);
    if (const int is = gameKindOf(key); is != kind) {  // what the game says once it's requested
        game::releaseModel(key);
        return wrongKind(is);
    }
    Entity e;
    auto make = [&] {
        Vehicle v;
        Ped p;
        Object o;
        const bool ok = kind == KEROSENE_ENTITY_VEHICLE ? game::createVehicle(key, at, heading, &v)
                        : kind == KEROSENE_ENTITY_PED   ? game::createPed(key, at, heading, &p)
                                                        : game::createObject(key, at, &o);
        e = kind == KEROSENE_ENTITY_VEHICLE ? Entity(v) : kind == KEROSENE_ENTITY_PED ? Entity(p) : Entity(o);
        return ok && game::exists(e);
    };
    bool ok = make();
    if (!ok) {
        WAIT(250);
        game::loadModel(key, 2000);
        ok = make();
    }
    game::releaseModel(key);
    if (!ok) {
        util::log("addon %s: spawn_%s 0x%016llX failed (the game didn't make it)", a->info.id, what, (unsigned long long)key);
        return KEROSENE_ERROR;
    }
    ENTITY::SET_ENTITY_AS_MISSION_ENTITY(e, TRUE, TRUE);  // the addon's to keep or delete: the game doesn't despawn it
    if (kind != KEROSENE_ENTITY_VEHICLE) ENTITY::SET_ENTITY_HEADING(e, heading);  // the vehicle create takes it; peds and objects keep theirs
    // The event about it goes to every other addon, not this one (it has the handle; no loop of spawns answering spawns).
    for (Pending& p : g_pending)
        if (p.type == KEROSENE_EVENT_ENTITY_SPAWNED && p.data.size() == sizeof(KeroEntitySpawnedV1)) {
            const KeroEntitySpawnedV1* d = reinterpret_cast<const KeroEntitySpawnedV1*>(p.data.data());
            if (d->entity[0] == e.a && d->entity[1] == e.b) p.except = a;
        }
    a->spawned.push_back(e);  // counted while it exists, even if the addon is switched off meanwhile
    out[0] = e.a;
    out[1] = e.b;
    return KEROSENE_OK;
}

int32_t KEROSENE_CALL api_spawn_vehicle(void* ctx, uint64_t key, float x, float y, float z, float heading, uint64_t out[2]) {
    return spawn(ctx, KEROSENE_ENTITY_VEHICLE, key, x, y, z, heading, out);
}
int32_t KEROSENE_CALL api_spawn_ped(void* ctx, uint64_t key, float x, float y, float z, float heading, uint64_t out[2]) {
    return spawn(ctx, KEROSENE_ENTITY_PED, key, x, y, z, heading, out);
}
int32_t KEROSENE_CALL api_spawn_object(void* ctx, uint64_t key, float x, float y, float z, float heading, uint64_t out[2]) {
    return spawn(ctx, KEROSENE_ENTITY_OBJECT, key, x, y, z, heading, out);
}

// Only what this addon's spawn calls made: an addon can't delete the player, story peds or Kerosene's own spawns this way.
int32_t KEROSENE_CALL api_delete_spawned(void* ctx, const uint64_t h[2]) {
    Addon* a = byContext(ctx);
    if (!a) return KEROSENE_NOT_ACTIVE;
    if (!h || (!h[0] && !h[1])) return KEROSENE_BAD_ARG;
    Entity e;
    e.a = h[0];
    e.b = h[1];
    const auto it = std::find(a->spawned.begin(), a->spawned.end(), e);
    if (it == a->spawned.end()) return KEROSENE_BAD_HANDLE;
    if (!game::exists(e) || game::deleteEntity(e)) {
        a->spawned.erase(std::find(a->spawned.begin(), a->spawned.end(), Entity{h[0], h[1]}));
        return KEROSENE_OK;
    }
    return KEROSENE_ERROR;
}

// The key Kerosene's lists have for the name (a 0xKEY column wins), else the name hashed as the game hashes model names.
uint64_t KEROSENE_CALL api_model_key(void* ctx, const char* name) {
    if (!byContext(ctx) || !name) return 0;
    const std::string n = util::trim(clip(name, 64));
    if (n.empty() || strlen(name) > 64) return 0;
    for (models::Kind k : {models::VEHICLES, models::PEDS})
        for (const models::Model& m : models::list(k))
            if (m.name.size() == n.size() && util::lower(m.name) == util::lower(n)) return m.key;
    return util::modelKey(n);
}

int32_t KEROSENE_CALL api_model_kind(void* ctx, uint64_t key) {
    if (!byContext(ctx)) return -1;
    return modelKindOf(key);
}

int32_t KEROSENE_CALL api_get_player_position(void* ctx, float out[4]) {
    if (!byContext(ctx)) return KEROSENE_NOT_ACTIVE;
    if (!out) return KEROSENE_BAD_ARG;
    const Ped me = game::me();
    if (!game::exists(me)) {
        out[0] = out[1] = out[2] = out[3] = 0.f;
        return KEROSENE_ERROR;
    }
    const Vector3 p = game::coords(me);
    out[0] = p.x;
    out[1] = p.y;
    out[2] = p.z;
    out[3] = game::heading(me);
    return KEROSENE_OK;
}

// ---- World API (ABI 1.3 in this fork: fields follow upstream's 1.2 fields) --------------------------------------
static engine::Handle toEngineHandle(const KeroHandle& h) { return engine::Handle{h.a, h.b}; }
static KeroHandle toKeroHandle(const engine::Handle& h) {
    KeroHandle r = KEROSENE_HANDLE_NONE;
    r.a = h.a;
    r.b = h.b;
    return r;
}
static bool haveShape(const KeroVec3& v) { return v.x != 0.f || v.y != 0.f || v.z != 0.f; }
static engine::Vec3 toVec(const KeroVec3& v) { return engine::Vec3{v.x, v.y, v.z}; }

// A ped the World API may task or mutate: it exists, it is a ped, and it is neither dead nor killed. The game keeps
// a dying ped's handle valid for a moment after it has dropped the task and target state those natives read, so
// tasking or querying one is how a World API call faults. Dead adopted peds are released without this check.
static bool pedTaskable(const engine::Handle& p) {
    return engine::entity::exists(p) && engine::entity::isPed(p) && !engine::entity::isDead(p) &&
           !engine::ped::isKilled(p);
}

static uint32_t categoryOf(const engine::Handle& p, uint64_t model) {
    if (!engine::ped::isHuman(p)) return KEROSENE_CATEGORY_ANIMAL;
    if (const models::Model* m = models::find(models::PEDS, model)) {
        const std::string& c = m->category;
        if (c == "Police & Law") return KEROSENE_CATEGORY_LAW;
        if (c == "Gangs") return KEROSENE_CATEGORY_GANG;
        if (c == "Service & Workers") return KEROSENE_CATEGORY_SERVICE;
        if (c == "Ambient Female" || c == "Ambient Male") return KEROSENE_CATEGORY_AMBIENT;
        if (c == "Animals") return KEROSENE_CATEGORY_ANIMAL;
    }
    return KEROSENE_CATEGORY_OTHER;
}

// A spawn may name a model key, or one of the KEROSENE_CATEGORY_* values to take a default model for that kind.
static uint64_t resolveModel(uint64_t model) {
    switch (model) {
    case KEROSENE_CATEGORY_LAW: return util::modelKey("s_m_x_aa_privatesecurityhighend_00");
    case KEROSENE_CATEGORY_GANG: return util::modelKey("g_m_m_guardia_grd_00");
    case KEROSENE_CATEGORY_SERVICE: return util::modelKey("s_m_m_aa_bouncerhigh_00");
    case KEROSENE_CATEGORY_ANIMAL: return util::modelKey("a_c_deer_01");
    case KEROSENE_CATEGORY_AMBIENT:
    case KEROSENE_CATEGORY_OTHER: return util::modelKey("s_m_m_aa_bouncerhigh_00");
    default: return model;
    }
}

static bool ownsSide(const Addon& a, uint32_t side) {
    return std::find(a.world.sides.begin(), a.world.sides.end(), side) != a.world.sides.end();
}
struct PedSlots {
    size_t tracked = 0, alive = 0, dead = 0, gone = 0, adopted = 0;
};
// What the cap really sees: a dead ped still holds its slot until the addon despawns it, and a handle the game has
// already dropped still holds one until it is pruned. Adopted peds are counted the same way.
static PedSlots pedSlots(const Addon& a) {
    PedSlots s;
    for (const engine::Handle& p : a.world.peds) {
        if (!engine::entity::exists(p)) { ++s.gone; continue; }
        if (engine::entity::isDead(p)) ++s.dead; else ++s.alive;
    }
    for (const AdoptedPed& ad : a.world.adopted) {
        if (!engine::entity::exists(ad.ped)) { ++s.gone; continue; }
        if (engine::entity::isDead(ad.ped)) ++s.dead; else ++s.alive;
    }
    s.adopted = a.world.adopted.size();
    s.tracked = a.world.peds.size() + a.world.adopted.size();
    return s;
}
// Every owned ped counts against the 48-ped cap, spawned and adopted alike.
static size_t pedCount(const Addon& a) { return a.world.peds.size() + a.world.adopted.size(); }
// A handle the game has dropped is not a live ped: drop it before a cap check so it cannot hold a slot forever.
// Dead peds stay: only the owning addon frees those (despawn, or ped_release for an adopted ped).
static size_t pruneWorldPeds(Addon& a) {
    const size_t before = pedCount(a);
    a.world.peds.erase(std::remove_if(a.world.peds.begin(), a.world.peds.end(),
                                      [](const engine::Handle& p) { return !engine::entity::exists(p); }),
                       a.world.peds.end());
    a.world.adopted.erase(std::remove_if(a.world.adopted.begin(), a.world.adopted.end(),
                                         [](const AdoptedPed& ad) { return !engine::entity::exists(ad.ped); }),
                          a.world.adopted.end());
    return before - pedCount(a);
}
static size_t capPedCount(Addon& a) {
    pruneWorldPeds(a);
    return pedCount(a);
}
// Generic limit diagnostics, at most once per 10 s per addon. The ped line is logged before pruning so "gone" says
// how many handles were stale; the wording names the addon, never a caller, so every addon gets the same shape.
static void worldPedLimit(Addon& a) {
    const PedSlots s = pedSlots(a);
    pruneWorldPeds(a);
    const double now = util::now();
    if (now - a.worldPedLimitLogAt >= 10.0) {
        a.worldPedLimitLogAt = now;
        util::log("world: %s ped limit: tracked %zu (alive %zu, dead %zu, gone %zu, adopted %zu)", a.info.id,
                  s.tracked, s.alive, s.dead, s.gone, s.adopted);
    }
    limitReached(a, "world peds");
}
static void worldVehicleLimit(Addon& a) {
    const double now = util::now();
    if (now - a.worldVehicleLimitLogAt >= 10.0) {
        a.worldVehicleLimitLogAt = now;
        size_t alive = 0, gone = 0;
        for (const engine::Handle& v : a.world.vehicles) {
            if (engine::entity::exists(v)) ++alive; else ++gone;
        }
        util::log("world: %s vehicle limit: tracked %zu (alive %zu, gone %zu)", a.info.id, a.world.vehicles.size(),
                  alive, gone);
    }
    limitReached(a, "world vehicles");
}
static const AdoptedPed* adoptedPed(const Addon& a, engine::Handle ped) {
    for (const AdoptedPed& ad : a.world.adopted)
        if (ad.ped == ped) return &ad;
    return nullptr;
}
static bool ownsPed(const Addon& a, engine::Handle ped) {
    if (std::find(a.world.peds.begin(), a.world.peds.end(), ped) != a.world.peds.end()) return true;
    return adoptedPed(a, ped) != nullptr;
}
// A ped this addon's own spawn_ped (API 1.2) made: the entry is in `spawned` (untyped, so vehicles and objects sit in
// it too) and it really is a ped now. Matching here is only a membership test, never a kind; the caller decides.
static bool ownsSpawnedPed(const Addon& a, engine::Handle ped) {
    const Entity e{ped.a, ped.b};
    return std::find(a.spawned.begin(), a.spawned.end(), e) != a.spawned.end() && pedTaskable(ped);
}
// Another addon already has it: adopting it would give two owners and two releases.
static bool ownedByAnyAddon(const engine::Handle& ped) {
    for (const auto& other : g_addons)
        if (ownsPed(*other, ped)) return true;
    return false;
}
static bool ownsVehicle(const Addon& a, engine::Handle vehicle) {
    return std::find(a.world.vehicles.begin(), a.world.vehicles.end(), vehicle) != a.world.vehicles.end();
}
static bool ownsBlip(const Addon& a, int32_t blip) {
    return std::find(a.world.blips.begin(), a.world.blips.end(), blip) != a.world.blips.end();
}

static void evictThenRemove(engine::Handle v) {
    for (int seat = -1; seat < 8; ++seat) {
        engine::Handle occ = engine::vehicle::pedInSeat(v, seat);
        if (occ.valid()) engine::entity::remove(occ);
    }
    engine::entity::remove(v);
}

int32_t KEROSENE_CALL api_player_pos(void* ctx, KeroVec3* out) {
    Addon* a = byContext(ctx);
    if (!a) return KEROSENE_NOT_ACTIVE;
    if (!out) return KEROSENE_BAD_ARG;
    const engine::Handle p = engine::world::player();
    if (!engine::entity::exists(p)) return KEROSENE_BAD_HANDLE;
    const engine::Vec3 v = engine::entity::position(p);
    out->x = v.x; out->y = v.y; out->z = v.z;
    return KEROSENE_OK;
}

int32_t KEROSENE_CALL api_wanted_get(void* ctx) {
    Addon* a = byContext(ctx);
    if (!a) return KEROSENE_NOT_ACTIVE;
    return engine::world::wantedLevel();
}

int32_t KEROSENE_CALL api_wanted_clear(void* ctx) {
    Addon* a = byContext(ctx);
    if (!a) return KEROSENE_NOT_ACTIVE;
    return engine::world::clearWanted() ? KEROSENE_OK : KEROSENE_ERROR;
}

uint32_t KEROSENE_CALL api_peds_near(void* ctx, KeroVec3 pos, float radius, KeroHandle* out, uint32_t cap) {
    Addon* a = byContext(ctx);
    if (!a) return 0;
    if (!out || !cap || !(radius > 0.f)) return 0;
    const engine::Handle player = engine::world::player();
    engine::Vec3 ref = toVec(pos);
    if (!haveShape(pos) && engine::entity::exists(player)) ref = engine::entity::position(player);
    const std::vector<engine::Handle> found = engine::world::nearbyPeds(radius, int(cap) + 8);
    uint32_t n = 0;
    for (const engine::Handle& h : found) {
        if (n >= cap) break;
        if (haveShape(pos) && engine::dist(engine::entity::position(h), ref) > radius) continue;
        out[n++] = toKeroHandle(h);
    }
    return n;
}

int32_t KEROSENE_CALL api_ped_info(void* ctx, KeroHandle ped, KeroPedInfoV1* out) {
    Addon* a = byContext(ctx);
    if (!a) return KEROSENE_NOT_ACTIVE;
    if (!out) return KEROSENE_BAD_ARG;
    if (out->size && out->size < sizeof(KeroPedInfoV1)) return KEROSENE_BAD_ARG;
    const engine::Handle p = toEngineHandle(ped);
    if (!engine::entity::exists(p) || !engine::entity::isPed(p)) return KEROSENE_BAD_HANDLE;
    const uint64_t model = engine::entity::model(p);
    KeroPedInfoV1 info{};
    info.size = sizeof(KeroPedInfoV1);
    info.model = model;
    info.kind = engine::ped::isHuman(p) ? KEROSENE_KIND_PED : KEROSENE_KIND_ANIMAL;
    // Alive first: the vehicle and armed reads below touch state the game has already dropped when a ped dies. A
    // dead ped keeps its identity (model, side, position, health), but is not asked what it rides or carries.
    // IN_COMBAT comes from IS_PED_IN_COMBAT(ped, 0), which core already calls safely (Bodyguards, ESP). Reading the
    // target with GET_CURRENT_TARGET_FOR_PED is NOT safe on a living ped: it faulted on freshly spawned alive peds
    // with no combat state yet, and a fault inside a script native kills the game's script thread even when caught.
    const bool alive = !engine::entity::isDead(p) && !engine::ped::isKilled(p);
    info.alive = alive ? 1u : 0u;
    info.side = engine::ped::sideGuarded(p);
    info.home_side = engine::ped::homeSideGuarded(p);
    info.category = categoryOf(p, model);
    if (engine::ped::isPlayer(p)) info.flags |= KEROSENE_PEDFLAG_PLAYER;
    if (bodyguards::isBodyguard(p)) info.flags |= KEROSENE_PEDFLAG_BODYGUARD;
    if (alive) {
        const engine::Handle veh = engine::ped::vehicleUsing(p);
        info.in_vehicle = engine::ped::inAnyVehicle(p) ? 1u : 0u;
        info.vehicle = toKeroHandle(veh);
        if (engine::tags::pedArmed(p, 2)) info.flags |= KEROSENE_PEDFLAG_ARMED;
        if (engine::ped::inCombatWith(p, engine::Handle{})) info.flags |= KEROSENE_PEDFLAG_IN_COMBAT;
    }
    const engine::Vec3 at = engine::entity::position(p);
    info.pos = KeroVec3{at.x, at.y, at.z};
    info.heading = engine::entity::heading(p);
    info.health = engine::entity::health(p);
    info.max_health = engine::entity::maxHealth(p);
    *out = info;
    return KEROSENE_OK;
}

uint32_t KEROSENE_CALL api_side_create(void* ctx, const char* name) {
    Addon* a = byContext(ctx);
    if (!a || !name || !*name) return 0;
    if (a->world.sides.size() >= size_t(KEROSENE_MAX_WORLD_SIDES)) {
        limitReached(*a, "world sides");
        return 0;
    }
    const uint32_t side = engine::ped::createSide(name);
    if (!side) return 0;
    if (!ownsSide(*a, side)) a->world.sides.push_back(side);
    return side;
}

int32_t KEROSENE_CALL api_side_relation(void* ctx, uint32_t a, uint32_t b, int32_t level) {
    Addon* ad = byContext(ctx);
    if (!ad) return KEROSENE_NOT_ACTIVE;
    if (level < KEROSENE_REL_COMPANION || level > KEROSENE_REL_HATE) return KEROSENE_BAD_ARG;
    // Only addon-owned sides: game-owned groups (CIVMALE, COP ...) are shared and changing them was suspected of a crash.
    if (!ownsSide(*ad, a) || !ownsSide(*ad, b)) return KEROSENE_BAD_ARG;
    return engine::ped::setSideRelation(a, b, level) ? KEROSENE_OK : KEROSENE_ERROR;
}

int32_t KEROSENE_CALL api_player_side_relation(void* ctx, uint32_t side, int32_t relation) {
    Addon* a = byContext(ctx);
    if (!a) return KEROSENE_NOT_ACTIVE;
    if (relation < KEROSENE_REL_COMPANION || relation > KEROSENE_REL_HATE) return KEROSENE_BAD_ARG;
    // Only the caller's own side: game-owned and other addons' groups are never written.
    if (!ownsSide(*a, side)) return KEROSENE_BAD_ARG;
    const engine::Handle player = engine::world::player();
    if (!engine::entity::exists(player)) return KEROSENE_BAD_HANDLE;
    const uint32_t playerGroup = engine::ped::sideGuarded(player);
    if (!playerGroup) return KEROSENE_ERROR;
    if (playerGroup == side) return KEROSENE_BAD_ARG;
    // Both directions, and only between the owned side and the player's group.
    const bool toPlayer = engine::ped::setSideRelation(side, playerGroup, relation);
    const bool toSide = engine::ped::setSideRelation(playerGroup, side, relation);
    return (toPlayer && toSide) ? KEROSENE_OK : KEROSENE_ERROR;
}

int32_t KEROSENE_CALL api_ped_set_side(void* ctx, KeroHandle ped, uint32_t side) {
    Addon* a = byContext(ctx);
    if (!a) return KEROSENE_NOT_ACTIVE;
    if (!ownsSide(*a, side)) return KEROSENE_BAD_ARG;
    const engine::Handle p = toEngineHandle(ped);
    if (!pedTaskable(p)) return KEROSENE_BAD_HANDLE;
    engine::ped::setSideGuarded(p, side);
    return KEROSENE_OK;
}

uint32_t KEROSENE_CALL api_ped_get_side(void* ctx, KeroHandle ped) {
    Addon* a = byContext(ctx);
    if (!a) return 0;
    const engine::Handle p = toEngineHandle(ped);
    if (!engine::entity::exists(p) || !engine::entity::isPed(p)) return KEROSENE_BAD_HANDLE;
    // Guarded read: a dying ped's relationship read can fault, and the guarded call returns 0 instead of taking the tick with it.
    return engine::ped::sideGuarded(p);
}

int32_t KEROSENE_CALL api_ped_fight(void* ctx, KeroHandle ped, KeroHandle target) {
    Addon* a = byContext(ctx);
    if (!a) return KEROSENE_NOT_ACTIVE;
    const engine::Handle p = toEngineHandle(ped), t = toEngineHandle(target);
    if (!pedTaskable(p) || !pedTaskable(t)) return KEROSENE_BAD_HANDLE;
    return engine::ped::fightGuarded(p, t) ? KEROSENE_OK : KEROSENE_ERROR;
}

int32_t KEROSENE_CALL api_ped_go_to(void* ctx, KeroHandle ped, KeroVec3 at, float speed) {
    Addon* a = byContext(ctx);
    if (!a) return KEROSENE_NOT_ACTIVE;
    const engine::Handle p = toEngineHandle(ped);
    if (!pedTaskable(p)) return KEROSENE_BAD_HANDLE;
    if (!(speed > 0.f)) return KEROSENE_BAD_ARG;
    return engine::ped::goToCoord(p, toVec(at), speed) ? KEROSENE_OK : KEROSENE_ERROR;
}

int32_t KEROSENE_CALL api_ped_combat_style(void* ctx, KeroHandle ped, int32_t preset) {
    Addon* a = byContext(ctx);
    if (!a) return KEROSENE_NOT_ACTIVE;
    const engine::Handle p = toEngineHandle(ped);
    if (!pedTaskable(p)) return KEROSENE_BAD_HANDLE;
    if (preset < KEROSENE_COMBAT_STAND || preset > KEROSENE_COMBAT_COVER_ADVANCE) return KEROSENE_BAD_ARG;
    using F = engine::combat::Flag;
    const bool cover = preset == KEROSENE_COMBAT_COVER_HOLD || preset == KEROSENE_COMBAT_COVER_ADVANCE;
    engine::combat::Style s;
    s.ability = engine::combat::Ability::Professional;
    s.range = engine::combat::Range::Far;
    s.targetLoss = engine::combat::TargetLoss::NeverLoseTarget;
    s.on = {F::DisableFleeFromCombat, F::DisableBulletReactions, F::DisableEntryReactions,
            F::CanFightArmedPedsWhenNotArmed};
    s.off = {F::AlwaysFlee, F::CanBeOverwhelmed, F::CanCharge};
    if (!cover) s.on.push_back(F::AlwaysFight);
    if (preset == KEROSENE_COMBAT_STAND) {
        s.movement = engine::combat::Movement::Stationary;
        s.off.push_back(F::UseCover);
    } else if (preset == KEROSENE_COMBAT_CHASE) {
        s.movement = engine::combat::Movement::WillAdvance;
        s.on.push_back(F::CanChaseTargetOnFoot);
    } else {
        // Cover presets: no AlwaysFight and no Stationary. Movement is Defensive (hold) or WillAdvance (advance).
        s.movement = preset == KEROSENE_COMBAT_COVER_HOLD ? engine::combat::Movement::Defensive
                                                          : engine::combat::Movement::WillAdvance;
        s.on.push_back(F::UseCover);
        if (preset == KEROSENE_COMBAT_COVER_HOLD) s.on.push_back(F::SwitchToAdvanceIfCantFindCover);
        else s.on.push_back(F::CanChaseTargetOnFoot);
    }
    engine::combat::apply(p, s);
    if (cover) {
        // Cover use goes through the build's own behaviour-flag table (Flag::UseCover -> 102 on 1794606036, read from
        // the executable and verified in game; tools/re/combat). The old extra SET_PED_COMBAT_ATTRIBUTES(ped, 0) was
        // GTA V's CanUseCover id from a guide, not this game's, so it is gone.
        if (preset == KEROSENE_COMBAT_COVER_HOLD)
            engine::combat::sphereDefensiveArea(p, engine::entity::position(p), 10.f, true, false, true);
    }
    return KEROSENE_OK;
}

int32_t KEROSENE_CALL api_ped_arm_set(void* ctx, KeroHandle ped, int32_t set) {
    Addon* a = byContext(ctx);
    if (!a) return KEROSENE_NOT_ACTIVE;
    const engine::Handle p = toEngineHandle(ped);
    if (!pedTaskable(p)) return KEROSENE_BAD_HANDLE;
    if (set < 0 || set >= engine::ped::weaponSetCount()) return KEROSENE_BAD_ARG;
    engine::ped::giveWeaponSet(p, set);
    return KEROSENE_OK;
}

int32_t KEROSENE_CALL api_ped_accuracy(void* ctx, KeroHandle ped, int32_t accuracy) {
    Addon* a = byContext(ctx);
    if (!a) return KEROSENE_NOT_ACTIVE;
    if (accuracy < 0 || accuracy > 100) return KEROSENE_BAD_ARG;
    const engine::Handle p = toEngineHandle(ped);
    if (!pedTaskable(p)) return KEROSENE_BAD_HANDLE;
    // Only the addon's own peds: another addon's or a game ped is not ours to tune.
    if (!ownsPed(*a, p)) return KEROSENE_BAD_HANDLE;
    return engine::ped::setAccuracyGuarded(p, int(accuracy)) ? KEROSENE_OK : KEROSENE_ERROR;
}

static int32_t api_spawn_ped_world(void* ctx, uint64_t model, KeroVec3 at, float heading, KeroHandle* out) {  // (not in the table: upstream spawn_ped owns the name; see spawn_ped_placed)
    Addon* a = byContext(ctx);
    if (!a) return KEROSENE_NOT_ACTIVE;
    if (out) *out = KEROSENE_HANDLE_NONE;
    if (!jobs::onWorker()) return KEROSENE_NOT_IN_JOB;
    const uint64_t key = resolveModel(model);
    if (!key) return KEROSENE_BAD_ARG;
    if (capPedCount(*a) >= size_t(KEROSENE_MAX_WORLD_PEDS)) {
        worldPedLimit(*a);
        return KEROSENE_LIMIT;
    }
    engine::Handle h;
    if (!engine::assets::createPed(key, toVec(at), heading, &h) || !h.valid()) return KEROSENE_ERROR;
    a->world.peds.push_back(h);
    if (out) *out = toKeroHandle(h);
    return KEROSENE_OK;
}

int32_t KEROSENE_CALL api_spawn_vehicle_crew(void* ctx, uint64_t model, KeroVec3 at, float heading, int32_t crew,
                                             uint32_t category, KeroHandle* out_vehicle, KeroHandle* out_peds,
                                             uint32_t peds_cap) {
    Addon* a = byContext(ctx);
    if (!a) return KEROSENE_NOT_ACTIVE;
    if (out_vehicle) *out_vehicle = KEROSENE_HANDLE_NONE;
    if (!out_peds) peds_cap = 0;
    if (!jobs::onWorker()) return KEROSENE_NOT_IN_JOB;
    if (crew < 0) return KEROSENE_BAD_ARG;
    if (crew > 0 && !out_peds) return KEROSENE_BAD_ARG;
    const uint64_t key = resolveModel(model);
    if (!key) return KEROSENE_BAD_ARG;
    if (a->world.vehicles.size() >= size_t(KEROSENE_MAX_WORLD_VEHICLES)) {
        worldVehicleLimit(*a);
        return KEROSENE_LIMIT;
    }
    if (capPedCount(*a) + size_t(crew) > size_t(KEROSENE_MAX_WORLD_PEDS)) {
        worldPedLimit(*a);
        return KEROSENE_LIMIT;
    }
    // Hardened spawn (World API contract): model first, collision at the spot (<= 1 s), ground snap, then settle the
    // vehicle on the ground and mark it a mission entity so it does not despawn under the addon.
    static double lastSpawnLog = 0;
    const double spawnStarted = util::now();
    if (!game::loadModel(key, 5000)) {
        util::log("world: spawn_vehicle_crew: model 0x%016llX did not load in 5 s", (unsigned long long)key);
        return KEROSENE_ERROR;
    }
    engine::Vec3 spawnAt = toVec(at);
    for (int i = 0; i < 10; ++i) {
        if (engine::world::collisionLoaded(spawnAt)) break;
        WAIT(100);
    }
    float groundZ = 0.f;
    if (engine::world::groundZ(spawnAt, &groundZ)) spawnAt.z = groundZ + 0.05f;
    Vehicle v;
    const bool spawned = game::createVehicle(key, toVector3(spawnAt), heading, &v) && v.valid();
    game::releaseModel(key);
    if (!spawned) {
        util::log("world: spawn_vehicle_crew: the game made no vehicle for 0x%016llX at %.1f %.1f %.1f",
                  (unsigned long long)key, spawnAt.x, spawnAt.y, spawnAt.z);
        return KEROSENE_ERROR;
    }
    const engine::Handle vh = toHandle(v);
    engine::vehicle::missionEntity(vh);
    engine::vehicle::onGroundProperly(vh);
    const double nowSpawn = util::now();
    if (nowSpawn - lastSpawnLog >= 2.0) {
        lastSpawnLog = nowSpawn;
        util::log("world: spawn_vehicle_crew 0x%016llX at %.1f %.1f %.1f (heading %.1f) in %.0f ms", (unsigned long long)key,
                  spawnAt.x, spawnAt.y, spawnAt.z, double(heading), (nowSpawn - spawnStarted) * 1000.0);
    }
    a->world.vehicles.push_back(vh);
    if (out_vehicle) *out_vehicle = toKeroHandle(vh);
    const uint64_t crewModel = resolveModel(category);
    int32_t made = 0;
    for (int32_t i = 0; i < crew && uint32_t(i) < peds_cap; ++i) {
        engine::Handle ph;
        engine::Vec3 spot = toVec(at);
        spot.x += 0.5f * float(i + 1);
        if (!engine::assets::createPed(crewModel, spot, heading, &ph) || !ph.valid()) break;
        engine::ped::putInVehicleGuarded(ph, vh, i == 0 ? -1 : i - 1);
        a->world.peds.push_back(ph);
        out_peds[i] = toKeroHandle(ph);
        ++made;
    }
    return made;
}

int32_t KEROSENE_CALL api_despawn(void* ctx, KeroHandle entity) {
    Addon* a = byContext(ctx);
    if (!a) return KEROSENE_NOT_ACTIVE;
    const engine::Handle h = toEngineHandle(entity);
    // An adopted ped is not ours to delete: it goes back to the world with ped_release.
    if (adoptedPed(*a, h)) return KEROSENE_BAD_ARG;
    for (size_t i = 0; i < a->world.peds.size(); ++i)
        if (a->world.peds[i] == h) {
            engine::entity::remove(a->world.peds[i]);
            a->world.peds.erase(a->world.peds.begin() + long(i));
            return KEROSENE_OK;
        }
    for (size_t i = 0; i < a->world.vehicles.size(); ++i)
        if (a->world.vehicles[i] == h) {
            engine::Handle v = a->world.vehicles[i];
            evictThenRemove(v);
            a->world.vehicles.erase(a->world.vehicles.begin() + long(i));
            return KEROSENE_OK;
        }
    return KEROSENE_BAD_HANDLE;
}

int32_t KEROSENE_CALL api_ped_release(void* ctx, KeroHandle ped) {
    Addon* a = byContext(ctx);
    if (!a) return KEROSENE_NOT_ACTIVE;
    const engine::Handle p = toEngineHandle(ped);
    for (size_t i = 0; i < a->world.adopted.size(); ++i)
        if (a->world.adopted[i].ped == p) {
            releaseAdopted(*a, i);
            return KEROSENE_OK;
        }
    return KEROSENE_BAD_HANDLE;
}

int32_t KEROSENE_CALL api_ped_adopt(void* ctx, KeroHandle ped, uint32_t flags) {
    Addon* a = byContext(ctx);
    if (!a) return KEROSENE_NOT_ACTIVE;
    if (flags & ~uint32_t(KEROSENE_ADOPT_MISSION)) return KEROSENE_BAD_ARG;
    const engine::Handle p = toEngineHandle(ped);
    if (!engine::entity::exists(p) || !engine::entity::isPed(p)) return KEROSENE_BAD_HANDLE;
    if (engine::entity::isDead(p) || engine::ped::isKilled(p)) return KEROSENE_BAD_HANDLE;
    if (engine::ped::isPlayer(p)) return KEROSENE_BAD_HANDLE;
    // Not ours to take: another addon's ped (spawned or adopted) stays its own.
    if (ownedByAnyAddon(p)) return KEROSENE_BAD_HANDLE;
    // The player's companions belong to the player: a bodyguard is an argument error, the group the same.
    if (bodyguards::isBodyguard(p)) return KEROSENE_BAD_ARG;
    const engine::Handle player = engine::world::player();
    if (engine::entity::exists(player)) {
        const engine::Handle group = engine::ped::groupOf(player);
        if (group.valid() && engine::ped::inGroup(p, group)) return KEROSENE_BAD_ARG;
    }
    if (capPedCount(*a) >= size_t(KEROSENE_MAX_WORLD_PEDS)) {
        worldPedLimit(*a);
        return KEROSENE_LIMIT;
    }
    AdoptedPed ad;
    ad.ped = p;
    ad.side = engine::ped::sideGuarded(p);
    ad.wasMission = engine::entity::isMissionEntity(p);
    ad.madeMission = (flags & KEROSENE_ADOPT_MISSION) != 0;
    if (ad.madeMission) engine::vehicle::missionEntity(p);
    a->world.adopted.push_back(ad);
    static double lastLog = -1e9;
    const double now = util::now();
    if (now - lastLog >= 2.0) {
        lastLog = now;
        util::log("world: adopted 0x%016llX%016llX (group %08X)", (unsigned long long)p.a, (unsigned long long)p.b, ad.side);
    }
    return KEROSENE_OK;
}

int32_t KEROSENE_CALL api_vehicle_drive_to(void* ctx, KeroHandle vehicle, KeroVec3 at, float speed, int32_t style) {
    Addon* a = byContext(ctx);
    if (!a) return KEROSENE_NOT_ACTIVE;
    const engine::Handle v = toEngineHandle(vehicle);
    if (!engine::entity::exists(v)) return KEROSENE_BAD_HANDLE;
    if (!(speed > 0.f)) return KEROSENE_BAD_ARG;
    return engine::vehicle::driveTo(v, toVec(at), speed, style) ? KEROSENE_OK : KEROSENE_ERROR;
}

int32_t KEROSENE_CALL api_ped_leave_vehicle(void* ctx, KeroHandle ped) {
    Addon* a = byContext(ctx);
    if (!a) return KEROSENE_NOT_ACTIVE;
    const engine::Handle p = toEngineHandle(ped);
    if (!pedTaskable(p)) return KEROSENE_BAD_HANDLE;
    return engine::ped::leaveVehicleGuarded(p) ? KEROSENE_OK : KEROSENE_ERROR;
}

// ---- placement ---------------------------------------------------------------------------------
// One tolerates a slow find: up to 6 frames of collision streaming per candidate. Nothing here waits beyond that.
static bool outOfPlayerSight(const engine::Vec3& at, const engine::Vec3& eye) {
    if (engine::world::sphereVisible(at, 1.5f)) return false;  // IS_SPHERE_VISIBLE true: they could see it
    engine::world::ShapeResult los;
    if (engine::world::losProbe(eye, at, &los) && los.hit) return true;  // a wall blocks the view
    const engine::Vec3 cam = engine::screen::cameraPosition();
    const float yaw = engine::screen::cameraYaw();
    // cameraYaw: forward is (-sin yaw, cos yaw). Negative dot means behind the camera.
    return (-std::sin(yaw)) * (at.x - cam.x) + std::cos(yaw) * (at.y - cam.y) < 0.f;
}
static bool coverWithin3m(const engine::Vec3& at, const engine::Vec3& enemy) {
    engine::world::ShapeResult los;
    const engine::Vec3 a{at.x, at.y, at.z + 1.2f}, b{enemy.x, enemy.y, enemy.z + 1.2f};
    if (!engine::world::losProbe(a, b, &los) || !los.hit) return false;
    return los.distance >= 0.f && los.distance <= 3.f;
}
// PREFER_COVER scoring: a chest-height (1.0 m) probe from the candidate toward coverFrom that hits within 0.5-4 m is
// full cover (2); a crouch-height (0.5 m) probe that hits within 4 m is partial cover (1). -1: no probe was available
// (budget spent or faulted), so the caller keeps its normal candidate rather than reading it as open.
static int coverScore(const engine::Vec3& cand, const engine::Vec3& coverFrom, float* hitDist, int* probesUsed) {
    if (hitDist) *hitDist = -1.f;
    if (probesUsed) *probesUsed = 0;
    engine::Vec3 dir{coverFrom.x - cand.x, coverFrom.y - cand.y, 0.f};
    const float len = std::sqrt(dir.x * dir.x + dir.y * dir.y);
    if (len > 0.001f) {
        dir.x /= len;
        dir.y /= len;
    } else {
        dir = {1.f, 0.f, 0.f};  // coverFrom right on the point: probe in a fixed direction rather than skip
    }
    auto probe = [&](float eye) {
        engine::world::ShapeResult los;
        const engine::Vec3 from{cand.x, cand.y, cand.z + eye};
        const engine::Vec3 to{from.x + dir.x * 4.f, from.y + dir.y * 4.f, from.z};
        return engine::world::losProbeBudgeted(from, to, &los, engine::Handle{}) ? los : engine::world::ShapeResult{};
    };
    engine::world::ShapeResult chest = probe(1.0f);
    if (chest.answered) {
        if (probesUsed) *probesUsed = 1;
        if (chest.hit && chest.distance >= 0.5f && chest.distance <= 4.f) {
            if (hitDist) *hitDist = chest.distance;
            return 2;
        }
    } else {
        return -1;
    }
    engine::world::ShapeResult crouch = probe(0.5f);
    if (!crouch.answered) { if (probesUsed && chest.answered) *probesUsed = 1; return 0; }
    if (probesUsed) *probesUsed = 2;
    if (crouch.hit && crouch.distance >= 0.f && crouch.distance <= 4.f) {
        if (hitDist) *hitDist = crouch.distance;
        return 1;
    }
    return 0;
}
static float flatDistance(const engine::Vec3& a, const engine::Vec3& b) {
    const float dx = a.x - b.x, dy = a.y - b.y;
    return std::sqrt(dx * dx + dy * dy);
}
// Samples rings around the centre. On success out is the point and method says which probe placed it. Nothing is
// ever placed at the exact centre: when no sample passes, a ring point at a rotated angle is ground-snapped and kept
// apart from previous results, with a random 1.5-4 m scatter as the last resort (method "ring fallback").
constexpr float kMaxSpawnRadius = 300.f;   // the largest radius a query may ask for
constexpr double kSpawnBudget = 0.8;       // seconds one find_spawn_point may spend waiting for collision
constexpr int kSpawnMemory = 64;           // recent points remembered per addon
constexpr uint32_t kSpawnQueryV1Size = uint32_t(offsetof(KeroSpawnQuery, seed));  // struct size before the appended fields
struct SpawnTally {
    int noCollision = 0, noNode = 0, tooNear = 0, roof = 0, road = 0, seen = 0, noCover = 0;
    bool budgetHit = false;  // the per-call time budget stopped the collision waits
    double ms = 0;           // time spent in the call
    float coverDist = -1.f;  // nearest cover hit for the chosen point, -1 when none
    int probes = 0;          // placement probes spent on cover scoring
};

// The appended fields, with their defaults. A shorter (older) query keeps working and gets them.
struct SpawnExtras {
    uint32_t seed = 0;
    float minSep = 2.0f;
    float avoidPlayer = 5.0f;
    bool hasCoverFrom = false;
    engine::Vec3 coverFrom{};
};
static SpawnExtras spawnExtras(const KeroSpawnQuery& q) {
    SpawnExtras e;
    const size_t base = offsetof(KeroSpawnQuery, seed);
    if (q.size >= base + sizeof(uint32_t)) e.seed = q.seed;
    if (q.size >= base + sizeof(uint32_t) + sizeof(float) && q.min_separation > 0.f) e.minSep = q.min_separation;
    if (q.size >= base + 2 * sizeof(uint32_t) + sizeof(float) && q.avoid_player > 0.f) e.avoidPlayer = q.avoid_player;
    // cover_from is only read when the caller's struct covers it; all zero means "use the enemy/player fallback".
    if (q.size >= base + 2 * sizeof(uint32_t) + 2 * sizeof(float) + sizeof(KeroVec3)) {
        const engine::Vec3 c = toVec(q.cover_from);
        if (c.x != 0.f || c.y != 0.f || c.z != 0.f) {
            e.hasCoverFrom = true;
            e.coverFrom = c;
        }
    }
    return e;
}
static uint32_t spawnSeed(Addon& a, const SpawnExtras& e) {
    if (e.seed) return e.seed;
    return a.spawnSeq.fetch_add(1, std::memory_order_relaxed) + 1u;  // a fresh start for every search
}
static void rememberSpawn(Addon& a, const engine::Vec3& p) {
    a.spawnPoints[a.spawnPointNext] = p;
    a.spawnPointNext = (a.spawnPointNext + 1) % kSpawnMemory;
    if (a.spawnPointCount < kSpawnMemory) ++a.spawnPointCount;
}
static bool nearRemembered(const Addon& a, const engine::Vec3& p, float minSep) {
    if (!(minSep > 0.f)) return false;
    for (int i = 0; i < a.spawnPointCount; ++i)
        if (flatDistance(p, a.spawnPoints[i]) < minSep) return true;
    return false;
}

static bool findSpawnPoint(Addon& a, const KeroSpawnQuery& q, engine::Vec3* out, std::string* method,
                           SpawnTally* tally = nullptr) {
    const SpawnExtras ex = spawnExtras(q);
    const engine::Handle player = engine::world::player();
    engine::Vec3 playerAt{};
    const bool playerKnown = engine::entity::exists(player);
    if (playerKnown) playerAt = engine::entity::position(player);
    engine::Vec3 centre = toVec(q.centre);
    if (!haveShape(q.centre) && playerKnown) centre = playerAt;
    const float minR = std::max(0.5f, q.min_radius);
    const float maxR = std::min(kMaxSpawnRadius, std::max(minR, q.max_radius > minR ? q.max_radius : minR + 15.f));
    const double started = util::now();
    engine::Vec3 enemy = playerAt;
    if (q.enemy.a || q.enemy.b) {
        const engine::Handle e = toEngineHandle(q.enemy);
        if (engine::entity::exists(e)) enemy = engine::entity::position(e);
    }
    const bool avoidRoof = (q.flags & KEROSENE_SPAWN_AVOID_ROOF) != 0;
    engine::world::Inside insidePlayer;
    if (avoidRoof && playerKnown) engine::world::inside(&insidePlayer);
    const bool road = q.mode == KEROSENE_SPAWN_ROAD;
    const bool preferCover = (q.flags & KEROSENE_SPAWN_PREFER_COVER) != 0;
    const bool nearCover = (q.flags & KEROSENE_SPAWN_NEAR_COVER) != 0;
    const bool coverMode = !road && (preferCover || nearCover);  // PREFER_COVER is foot-only, as NEAR_COVER already is
    const engine::Vec3 coverToward = ex.hasCoverFrom ? ex.coverFrom : enemy;
    constexpr int kMaxCoverCandidates = 6;
    engine::Vec3 coverCandidates[kMaxCoverCandidates]{};
    int coverCandidateCount = 0;
    SpawnTally counts;
    // The start of the golden-angle sequence is rotated per search, so identical queries do not all try the same first
    // point (the old fixed i=0 start always sampled centre+(minR,0,0) and snapped to the same pavement node).
    const uint32_t seed = spawnSeed(a, ex);
    const float startAngle = float(seed % 4096u) * 2.39996323f + float((seed >> 12) % 360u) * 0.01745329f;
    const float startFrac = float(seed % 1000u) / 1000.f;
    // One collision request covers the whole ring; per-candidate waits are short (below).
    engine::world::collisionLoaded(centre);
    // Samples scale with the ring: about one per 10 m of radius, 12 at the old 80 m cap, 40 at 300 m.
    const int tries = std::min(40, std::max(12, int(maxR / 10.f) + 8));
    for (int i = 0; i < tries; ++i) {
        if (util::now() - started > kSpawnBudget) { counts.budgetHit = true; break; }
        // Golden-angle ring: spreads samples without repeating an angle.
        float frac = startFrac + float(i) * 0.61803399f;
        frac -= std::floor(frac);
        const float angle = startAngle + float(i) * 2.39996323f;
        const float radius = minR + (maxR - minR) * frac;
        engine::Vec3 cand{centre.x + std::cos(angle) * radius, centre.y + std::sin(angle) * radius, centre.z};

        // At most two frames per candidate; a candidate whose ground Z already answers needs no wait at all.
        bool loaded = engine::world::collisionLoaded(cand);
        for (int wait = 0; wait < 2 && !loaded; ++wait) {
            if (util::now() - started > kSpawnBudget) { counts.budgetHit = true; break; }
            WAIT(0);
            loaded = engine::world::collisionLoaded(cand);
        }
        if (counts.budgetHit) break;
        float ground = 0.f;
        const bool haveGround = engine::world::groundZ(cand, &ground);
        if (!loaded && !haveGround) { ++counts.noCollision; continue; }

        engine::Vec3 snapped{};
        float heading = 0.f;
        if (road) {
            const engine::Vec3 dir{cand.x - centre.x, cand.y - centre.y, 0.f};
            if (!engine::world::vehicleNodeFavourDirection(cand, dir, 1, &snapped, &heading) &&
                !engine::world::closestVehicleNode(cand, &snapped, &heading)) {
                ++counts.noNode;
                continue;
            }
        } else {
            if (!engine::world::safeCoordForPed(cand, true, 16, &snapped)) {
                if (!haveGround) { ++counts.noNode; continue; }
                snapped = cand;  // collision is still streaming: the ground probe already knows where it is
                snapped.z = ground;
            }
            if (q.flags & KEROSENE_SPAWN_AVOID_ROAD) {
                engine::Vec3 node{};
                if (engine::world::closestVehicleNode(snapped, &node, nullptr) && flatDistance(snapped, node) < 4.f) {
                    ++counts.road;
                    continue;
                }
            }
        }
        cand = snapped;

        if (avoidRoof && playerKnown) {
            if (std::fabs(cand.z - playerAt.z) > 6.f) { ++counts.roof; continue; }
            if (insidePlayer.positive && engine::world::interiorFromCollision(cand) != insidePlayer.id) {
                ++counts.roof;
                continue;
            }
        }
        if ((q.flags & KEROSENE_SPAWN_OUT_OF_SIGHT) && playerKnown &&
            !outOfPlayerSight(cand, engine::entity::position(player))) {
            ++counts.seen;
            continue;
        }
        if (!coverMode && nearCover && !coverWithin3m(cand, enemy)) {
            ++counts.noCover;
            continue;
        }
        if (nearRemembered(a, cand, ex.minSep)) { ++counts.tooNear; continue; }
        if (playerKnown && flatDistance(cand, playerAt) < ex.avoidPlayer) { ++counts.tooNear; continue; }
        if (coverMode) {
            // Score candidates instead of first-pass-wins: keep up to six valid points, then pick the best covered.
            coverCandidates[coverCandidateCount++] = cand;
            if (coverCandidateCount >= kMaxCoverCandidates) break;
            continue;
        }
        *out = cand;
        *method = road ? "road node" : "pavement";
        rememberSpawn(a, cand);
        counts.ms = (util::now() - started) * 1000.0;
        if (tally) *tally = counts;
        return true;
    }

    if (coverMode && coverCandidateCount > 0) {
        // Six placement probes per query, from their own budget (engine::losProbeBudgeted); the climb throttle is
        // untouched. A probe that cannot run leaves the normal candidate in place rather than counting as open.
        engine::world::beginPlacementProbes(12);
        int best = -1, bestScore = -1;
        float bestDist = -1.f;
        for (int i = 0; i < coverCandidateCount; ++i) {
            if (util::now() - started > kSpawnBudget) { counts.budgetHit = true; break; }
            float d = -1.f;
            int used = 0;
            const int score = coverScore(coverCandidates[i], coverToward, &d, &used);
            counts.probes += used;
            if (score < 0) break;
            if (score > bestScore) { bestScore = score; best = i; bestDist = d; }
        }
        if (best < 0 && preferCover) { best = 0; bestScore = 0; }  // probes unavailable: PREFER still never fails
        if (best >= 0 && (bestScore > 0 || preferCover)) {
            const engine::Vec3 chosen = coverCandidates[best];
            if (bestScore > 0) {
                ++a.spawnCovered;
                *method = "pavement+cover";
                counts.coverDist = bestDist;
            } else {
                ++a.spawnOpen;
                *method = "pavement (open)";
                counts.coverDist = -1.f;
            }
            *out = chosen;
            rememberSpawn(a, chosen);
            counts.ms = (util::now() - started) * 1000.0;
            if (tally) *tally = counts;
            return true;
        }
        // NEAR_COVER alone is hard: uncovered candidates are rejects, and the ring fallback follows below.
        counts.noCover += coverCandidateCount;
    }

    // Nothing passed: never the exact centre. Try up to eight ring angles (rotated by the seed), ground-snapped and
    // kept apart from previous results; if all are rejected or too close, add a random 1.5-4 m scatter.
    engine::Vec3 fb{};
    bool placed = false;
    for (int k = 0; k < 8 && !placed; ++k) {
        float frac = startFrac + float(k) * 0.61803399f;
        frac -= std::floor(frac);
        const float angle = startAngle + float(k) * 2.39996323f;
        const float radius = minR + (maxR - minR) * frac;
        engine::Vec3 p{centre.x + std::cos(angle) * radius, centre.y + std::sin(angle) * radius, centre.z};
        float z = 0.f;
        if (engine::world::groundZ(p, &z)) p.z = z;
        if (nearRemembered(a, p, ex.minSep)) continue;
        if (playerKnown && flatDistance(p, playerAt) < ex.avoidPlayer) continue;
        fb = p;
        placed = true;
    }
    if (!placed) {
        float frac = startFrac + float(std::rand() % 1000) * 0.001f;
        frac -= std::floor(frac);
        const float angle = startAngle + float(std::rand() % 628) * 0.01f;
        const float radius = minR + (maxR - minR) * frac;
        const float scatter = 1.5f + float(std::rand() % 2501) * 0.001f;  // 1.5..4.0 m
        const float sa = float(std::rand() % 628) * 0.01f;
        fb = {centre.x + std::cos(angle) * radius + std::cos(sa) * scatter,
              centre.y + std::sin(angle) * radius + std::sin(sa) * scatter, centre.z};
        float z = 0.f;
        if (engine::world::groundZ(fb, &z)) fb.z = z;
    }
    *out = fb;
    *method = "ring fallback";
    rememberSpawn(a, fb);
    counts.ms = (util::now() - started) * 1000.0;
    if (tally) *tally = counts;
    return true;
}
static void logSpawnPoint(const char* method, const KeroSpawnQuery& q, const SpawnTally& r, const engine::Vec3& at) {
    // Up to four lines a second across all addons: enough to see a burst, not enough to flood the log.
    static double win = -1e9;
    static int lines = 0;
    const double now = util::now();
    if (now - win >= 1.0) { win = now; lines = 0; }
    if (lines >= 4) return;
    ++lines;
    const engine::Handle player = engine::world::player();
    engine::Vec3 playerAt{};
    const bool playerKnown = engine::entity::exists(player);
    if (playerKnown) playerAt = engine::entity::position(player);
    engine::Vec3 centre = toVec(q.centre);
    if (!haveShape(q.centre) && playerKnown) centre = playerAt;
    const float dCentre = flatDistance(centre, at);
    const float dPlayer = playerKnown ? flatDistance(playerAt, at) : -1.f;
    util::log("world: spawn point %s at %.1f %.1f %.1f (%.1f m from centre, %.1f m from player) for %s query "
              "(%.1f..%.1f m, flags %u) in %.0f ms%s; cover %.1f m, probes %d; rejects: collision %d, node %d, near %d, "
              "roof %d, road %d, seen %d, cover %d",
              method, at.x, at.y, at.z, dCentre, dPlayer, q.mode == KEROSENE_SPAWN_ROAD ? "road" : "foot",
              double(q.min_radius), double(q.max_radius), q.flags, r.ms, r.budgetHit ? " (hit its budget)" : "",
              double(r.coverDist), r.probes, r.noCollision, r.noNode, r.tooNear, r.roof, r.road, r.seen, r.noCover);
}

// ---- road nodes (World API vehicle extension) ---------------------------------------------------
// Field-tested in game: the WITH_HEADING native first, then the nth-node ids
// through GET_VEHICLE_NODE_POSITION, rejecting a node further than maxDist from `from`.
static bool roadNodeNear(const engine::Vec3& from, float maxDist, engine::Vec3* out, float* heading) {
    engine::Vec3 node{};
    float hdg = 0.f;
    if (engine::world::closestVehicleNode(from, &node, &hdg)) {
        const float d = flatDistance(from, node);
        if ((node.x != 0.f || node.y != 0.f) && std::isfinite(node.z) && d <= maxDist) {
            *out = node;
            if (heading) *heading = hdg;
            return true;
        }
    }
    float best = -1.f;
    engine::Vec3 bestPos{};
    float bestHdg = 0.f;
    for (int nth = 1; nth <= 3; ++nth) {
        engine::Vec3 pos{};
        float h = 0.f;
        const int id = engine::world::nthVehicleNodeIdWithHeading(from, nth, &pos, &h);
        if (id <= 0) continue;
        if (pos.x == 0.f && pos.y == 0.f && !engine::world::vehicleNodePosition(id, &pos)) continue;
        if (pos.x == 0.f && pos.y == 0.f) continue;
        const float d = flatDistance(from, pos);
        if (d <= maxDist && (best < 0.f || d < best)) {
            best = d;
            bestPos = pos;
            bestHdg = h;
        }
    }
    if (best >= 0.f) {
        *out = bestPos;
        if (heading) *heading = bestHdg;
        return true;
    }
    return false;
}

static const double kRoadSpawnBudget = 1.0;  // seconds of collision streaming, per call

static bool findRoadSpawn(Addon& a, const KeroSpawnQuery& q, engine::Vec3* out, float* outHeading, SpawnTally* tally) {
    const SpawnExtras ex = spawnExtras(q);
    const engine::Handle player = engine::world::player();
    engine::Vec3 playerAt{};
    const bool playerKnown = engine::entity::exists(player);
    if (playerKnown) playerAt = engine::entity::position(player);
    engine::Vec3 centre = toVec(q.centre);
    if (!haveShape(q.centre) && playerKnown) centre = playerAt;
    const float minR = std::max(0.5f, q.min_radius);
    const float maxR = std::min(kMaxSpawnRadius, std::max(minR, q.max_radius > minR ? q.max_radius : minR + 15.f));
    const double started = util::now();
    SpawnTally counts;
    // Same seeded rotation as findSpawnPoint: two identical road queries no longer start on the same node.
    const uint32_t seed = spawnSeed(a, ex);
    const float startAngle = float(seed % 4096u) * 2.39996323f + float((seed >> 12) % 360u) * 0.01745329f;
    const float startFrac = float(seed % 1000u) / 1000.f;
    engine::world::collisionLoaded(centre);  // one request for the whole ring
    const int tries = std::min(40, std::max(12, int(maxR / 10.f) + 8));
    for (int i = 0; i < tries; ++i) {
        if (util::now() - started > kRoadSpawnBudget) { counts.budgetHit = true; break; }
        float frac = startFrac + float(i) * 0.61803399f;
        frac -= std::floor(frac);
        const float angle = startAngle + float(i) * 2.39996323f;
        const float radius = minR + (maxR - minR) * frac;
        const engine::Vec3 cand{centre.x + std::cos(angle) * radius, centre.y + std::sin(angle) * radius, centre.z};
        // Two frames at most; if the ground already answers, try the node without waiting further.
        bool loaded = engine::world::collisionLoaded(cand);
        for (int wait = 0; wait < 2 && !loaded; ++wait) {
            if (util::now() - started > kRoadSpawnBudget) { counts.budgetHit = true; break; }
            WAIT(0);
            loaded = engine::world::collisionLoaded(cand);
        }
        if (counts.budgetHit) break;
        if (!loaded) {
            float gz = 0.f;
            if (!engine::world::groundZ(cand, &gz)) { ++counts.noCollision; continue; }
        }
        engine::Vec3 node{};
        float heading = 0.f;
        if (!roadNodeNear(cand, 25.f, &node, &heading)) { ++counts.noNode; continue; }
        const float dCentre = flatDistance(centre, node);
        if (dCentre < minR || dCentre > maxR) { ++counts.noNode; continue; }
        if ((q.flags & KEROSENE_SPAWN_OUT_OF_SIGHT) && playerKnown &&
            !outOfPlayerSight(node, engine::entity::position(player))) {
            ++counts.seen;
            continue;
        }
        if (nearRemembered(a, node, ex.minSep)) { ++counts.tooNear; continue; }
        if (playerKnown && flatDistance(node, playerAt) < ex.avoidPlayer) { ++counts.tooNear; continue; }
        *out = node;
        if (outHeading) *outHeading = heading;
        rememberSpawn(a, node);
        counts.ms = (util::now() - started) * 1000.0;
        if (tally) *tally = counts;
        return true;
    }
    // Nothing passed: a road node on a seeded ring around the centre (never the centre itself), kept apart from
    // previous results. If no node is reachable, a ground-snapped ring point is the caller's error fallback.
    for (int k = 0; k < 8; ++k) {
        float frac = startFrac + float(k) * 0.61803399f;
        frac -= std::floor(frac);
        const float angle = startAngle + float(k) * 2.39996323f;
        const float radius = minR + (maxR - minR) * frac;
        const engine::Vec3 wish{centre.x + std::cos(angle) * radius, centre.y + std::sin(angle) * radius, centre.z};
        engine::Vec3 node{};
        float heading = 0.f;
        if (!roadNodeNear(wish, 25.f, &node, &heading)) continue;
        if (nearRemembered(a, node, ex.minSep)) continue;
        if (playerKnown && flatDistance(node, playerAt) < ex.avoidPlayer) continue;
        *out = node;
        if (outHeading) *outHeading = heading;
        rememberSpawn(a, node);
        counts.ms = (util::now() - started) * 1000.0;
        if (tally) *tally = counts;
        return true;
    }
    float frac = startFrac + float(std::rand() % 1000) * 0.001f;
    frac -= std::floor(frac);
    const float angle = startAngle + float(std::rand() % 628) * 0.01f;
    const float radius = minR + (maxR - minR) * frac;
    engine::Vec3 p{centre.x + std::cos(angle) * radius, centre.y + std::sin(angle) * radius, centre.z};
    float z = 0.f;
    if (engine::world::groundZ(p, &z)) p.z = z;
    *out = p;
    if (outHeading) *outHeading = 0.f;
    rememberSpawn(a, p);
    counts.ms = (util::now() - started) * 1000.0;
    if (tally) *tally = counts;
    return false;
}

static void logRoadSpawn(const char* method, const engine::Vec3& at, const SpawnTally& r, const KeroSpawnQuery& q) {
    static double win = -1e9;
    static int lines = 0;
    const double now = util::now();
    if (now - win >= 1.0) { win = now; lines = 0; }
    if (lines >= 4) return;  // up to four lines a second, like the spawn-point log
    ++lines;
    const engine::Handle player = engine::world::player();
    engine::Vec3 playerAt{};
    const bool playerKnown = engine::entity::exists(player);
    if (playerKnown) playerAt = engine::entity::position(player);
    engine::Vec3 centre = toVec(q.centre);
    if (!haveShape(q.centre) && playerKnown) centre = playerAt;
    const float dCentre = flatDistance(centre, at);
    const float dPlayer = playerKnown ? flatDistance(playerAt, at) : -1.f;
    util::log("world: road spawn %s at %.1f %.1f %.1f (%.1f m from centre, %.1f m from player) in %.0f ms%s; "
              "rejects: collision %d, node %d, near %d, seen %d",
              method, at.x, at.y, at.z, dCentre, dPlayer, r.ms, r.budgetHit ? " (hit its 1 s budget)" : "",
              r.noCollision, r.noNode, r.tooNear, r.seen);
}

// A road node between minD and maxD from `from`, in the direction of `toward`; the nearest node is the fallback.
// `seed` rotates the golden-angle fraction, so repeated calls do not all probe the same distance first.
static bool roadNodeToward(const engine::Vec3& from, const engine::Vec3& toward, float minD, float maxD, uint32_t seed,
                           engine::Vec3* out, float* heading) {
    const float dx = toward.x - from.x, dy = toward.y - from.y;
    const float len = std::sqrt(dx * dx + dy * dy);
    if (len < 0.5f) return false;
    const float mid = (minD + maxD) * 0.5f;
    const float startFrac = float(seed % 1000u) / 1000.f;
    float bestScore = -1.f;
    engine::Vec3 bestPos{};
    float bestHdg = 0.f;
    for (int i = 0; i < 5; ++i) {
        float frac = startFrac + float(i) * 0.61803399f;
        frac -= std::floor(frac);
        const float d = minD + (maxD - minD) * frac;
        const engine::Vec3 wish{from.x + dx / len * d, from.y + dy / len * d, from.z};
        engine::Vec3 node{};
        float h = 0.f;
        if (!roadNodeNear(wish, 25.f, &node, &h)) continue;
        const float dn = flatDistance(from, node);
        if (dn < minD || dn > maxD) continue;
        const float score = std::fabs(dn - mid);
        if (bestScore < 0.f || score < bestScore) {
            bestScore = score;
            bestPos = node;
            bestHdg = h;
        }
    }
    if (bestScore >= 0.f) {
        *out = bestPos;
        if (heading) *heading = bestHdg;
        return true;
    }
    if (engine::world::closestVehicleNode(from, out, heading)) {
        static double last = 0;
        const double now = util::now();
        if (now - last >= 2.0) {
            last = now;
            util::log("world: road node toward: no node in %.0f-%.0f m; using the nearest node instead", double(minD), double(maxD));
        }
        return true;
    }
    return false;
}

int32_t KEROSENE_CALL api_find_road_spawn(void* ctx, const KeroSpawnQuery* query, KeroVec3* out_pos, float* out_heading) {
    Addon* a = byContext(ctx);
    if (!a) return KEROSENE_NOT_ACTIVE;
    if (!query || !out_pos || query->size < kSpawnQueryV1Size) return KEROSENE_BAD_ARG;
    if (!jobs::onWorker()) return KEROSENE_WRONG_FIBER;
    engine::Vec3 at{};
    float heading = 0.f;
    SpawnTally tally;
    const bool found = findRoadSpawn(*a, *query, &at, &heading, &tally);
    logRoadSpawn(found ? "road node" : "ring fallback", at, tally, *query);
    out_pos->x = at.x;
    out_pos->y = at.y;
    out_pos->z = at.z;
    if (out_heading) *out_heading = heading;
    return found ? KEROSENE_OK : KEROSENE_ERROR;
}

int32_t KEROSENE_CALL api_road_node_toward(void* ctx, KeroVec3 from, KeroVec3 toward, float min_d, float max_d,
                                           KeroVec3* out_pos, float* out_heading) {
    Addon* a = byContext(ctx);
    if (!a) return KEROSENE_NOT_ACTIVE;
    if (!out_pos || !(min_d >= 0.f) || !(max_d > min_d)) return KEROSENE_BAD_ARG;
    if (!jobs::onWorker()) return KEROSENE_WRONG_FIBER;
    engine::Vec3 at{};
    float heading = 0.f;
    const uint32_t seed = a->spawnSeq.fetch_add(1, std::memory_order_relaxed) + 1u;
    if (!roadNodeToward(toVec(from), toVec(toward), min_d, max_d, seed, &at, &heading)) return KEROSENE_ERROR;
    out_pos->x = at.x;
    out_pos->y = at.y;
    out_pos->z = at.z;
    if (out_heading) *out_heading = heading;
    return KEROSENE_OK;
}

int32_t KEROSENE_CALL api_vehicle_prepare(void* ctx, KeroHandle vehicle) {
    Addon* a = byContext(ctx);
    if (!a) return KEROSENE_NOT_ACTIVE;
    const engine::Handle v = toEngineHandle(vehicle);
    if (!engine::entity::exists(v) || !ownsVehicle(*a, v)) return KEROSENE_BAD_HANDLE;
    return engine::vehicle::prepare(v) ? KEROSENE_OK : KEROSENE_ERROR;
}

int32_t KEROSENE_CALL api_vehicle_drive_to_ex(void* ctx, KeroHandle vehicle, KeroVec3 at, float speed, int32_t style,
                                              float stop_range) {
    Addon* a = byContext(ctx);
    if (!a) return KEROSENE_NOT_ACTIVE;
    const engine::Handle v = toEngineHandle(vehicle);
    if (!engine::entity::exists(v) || !ownsVehicle(*a, v)) return KEROSENE_BAD_HANDLE;
    if (!(speed > 0.f) || !(stop_range >= 0.f)) return KEROSENE_BAD_ARG;
    return engine::vehicle::driveToEx(v, toVec(at), speed, style, stop_range) ? KEROSENE_OK : KEROSENE_ERROR;
}

int32_t KEROSENE_CALL api_vehicle_wander(void* ctx, KeroHandle vehicle, float speed, int32_t style) {
    Addon* a = byContext(ctx);
    if (!a) return KEROSENE_NOT_ACTIVE;
    const engine::Handle v = toEngineHandle(vehicle);
    if (!engine::entity::exists(v) || !ownsVehicle(*a, v)) return KEROSENE_BAD_HANDLE;
    if (!(speed > 0.f)) return KEROSENE_BAD_ARG;
    return engine::vehicle::wander(v, speed, style) ? KEROSENE_OK : KEROSENE_ERROR;
}

int32_t KEROSENE_CALL api_vehicle_info(void* ctx, KeroHandle vehicle, KeroVehicleInfoV1* out) {
    Addon* a = byContext(ctx);
    if (!a) return KEROSENE_NOT_ACTIVE;
    if (!out) return KEROSENE_BAD_ARG;
    if (out->size && out->size < sizeof(KeroVehicleInfoV1)) return KEROSENE_BAD_ARG;
    const uint32_t size = out->size ? out->size : uint32_t(sizeof(KeroVehicleInfoV1));
    KeroVehicleInfoV1 r{};
    r.size = size;
    const engine::Handle v = toEngineHandle(vehicle);
    if (!engine::entity::exists(v)) {
        *out = r;  // exists = 0, everything else zero
        return KEROSENE_BAD_HANDLE;
    }
    r.exists = 1;
    const engine::Vec3 pos = engine::entity::position(v);
    r.pos.x = pos.x;
    r.pos.y = pos.y;
    r.pos.z = pos.z;
    r.heading = engine::entity::heading(v);
    r.speed = engine::entity::speed(v);
    r.health = float(engine::entity::health(v));
    const engine::Handle driver = engine::vehicle::pedInSeat(v, -1);
    r.driver = toKeroHandle(driver);
    for (int seat = -1; seat <= 10; ++seat)
        if (engine::vehicle::pedInSeat(v, seat).valid()) ++r.occupants;
    r.frozen = engine::vehicle::frozen(v);
    r.drive_task = driver.valid() ? engine::vehicle::driveTaskStatus(driver) : -1;
    *out = r;
    return KEROSENE_OK;
}

int32_t KEROSENE_CALL api_vehicle_unload(void* ctx, KeroHandle vehicle, int32_t flags) {
    Addon* a = byContext(ctx);
    if (!a) return KEROSENE_NOT_ACTIVE;
    const engine::Handle v = toEngineHandle(vehicle);
    if (!engine::entity::exists(v) || !ownsVehicle(*a, v)) return -KEROSENE_BAD_HANDLE;
    const int ordered = engine::vehicle::unload(v, flags);
    if (ordered < 0) return -KEROSENE_ERROR;
    return ordered;  // count ordered out (0 or more); any negative value is an error
}

int32_t KEROSENE_CALL api_ped_give_weapon(void* ctx, KeroHandle ped, uint32_t weapon_hash, int32_t ammo, int32_t equip) {
    Addon* a = byContext(ctx);
    if (!a) return KEROSENE_NOT_ACTIVE;
    const engine::Handle p = toEngineHandle(ped);
    if (!pedTaskable(p) || (!ownsPed(*a, p) && !ownsSpawnedPed(*a, p))) return KEROSENE_BAD_HANDLE;
    if (!weapon_hash || ammo < 0) return KEROSENE_BAD_ARG;
    // VI_GIVE_ITEM_TO_PED_ASYNC reports through a task and the wrapper waits on it: worker fiber only.
    if (!jobs::onWorker()) return KEROSENE_WRONG_FIBER;
    if (!engine::ped::giveWeaponItemAmmo(p, weapon_hash, ammo)) return KEROSENE_ERROR;
    if (!engine::ped::hasWeapon(p, weapon_hash)) return KEROSENE_ERROR;
    if (equip) engine::ped::setCurrentWeapon(p, weapon_hash);
    return KEROSENE_OK;
}

// Finite ped ammo (ABI 1.3, worker only in the set half). No native on this build reads or sets an NPC ped's rounds
// (research/ammo/NOTES.md), so Kerosene keeps an estimated count itself while the ped is tracked (pedammo.cpp):
// ped_ammo_set starts or resets it, ped_ammo_get returns it. A ped or weapon that is not tracked is KEROSENE_UNSUPPORTED.
int32_t KEROSENE_CALL api_ped_ammo_get(void* ctx, KeroHandle ped, uint32_t weapon, int32_t* out_total) {
    Addon* a = byContext(ctx);
    if (!a) return KEROSENE_NOT_ACTIVE;
    if (!out_total) return KEROSENE_BAD_ARG;
    const engine::Handle p = toEngineHandle(ped);
    if (!pedTaskable(p) || (!ownsPed(*a, p) && !ownsSpawnedPed(*a, p))) return KEROSENE_BAD_HANDLE;
    uint32_t w = weapon;
    if (!w) {  // 0 names the weapon in hand; with nothing in hand there is no count to ask for
        w = engine::ped::heldWeapon(p);
        if (!w) return KEROSENE_BAD_ARG;
    }
    int32_t total = 0;
    if (!pedammo::get(p, w, a, &total)) return KEROSENE_UNSUPPORTED;
    *out_total = total;
    return KEROSENE_OK;
}

int32_t KEROSENE_CALL api_ped_ammo_set(void* ctx, KeroHandle ped, uint32_t weapon, int32_t total, uint32_t flags) {
    Addon* a = byContext(ctx);
    if (!a) return KEROSENE_NOT_ACTIVE;
    if (total < 0 || (flags & ~uint32_t(KEROSENE_AMMO_FINITE | KEROSENE_AMMO_STRIP_WHEN_EMPTY))) return KEROSENE_BAD_ARG;
    const engine::Handle p = toEngineHandle(ped);
    if (!pedTaskable(p) || (!ownsPed(*a, p) && !ownsSpawnedPed(*a, p))) return KEROSENE_BAD_HANDLE;
    // Worker only, matching ped_give_weapon and the other World API calls that touch weapon state.
    if (!jobs::onWorker()) return KEROSENE_WRONG_FIBER;
    // Without KEROSENE_AMMO_FINITE the call only untracks the ped: no weapon is needed (an unarmed or empty-handed ped can
    // be untracked), nothing is resolved and the game is left alone. Use it that way before re-setting the same gun.
    if (!(flags & KEROSENE_AMMO_FINITE)) {
        pedammo::untrack(p, a);
        return KEROSENE_OK;
    }
    uint32_t w = weapon;
    if (!w) {  // finite: 0 = the weapon in hand now, and there has to be one
        w = engine::ped::heldWeapon(p);
        if (!w) return KEROSENE_BAD_ARG;
    }
    return pedammo::set(p, w, total, flags, a);  // OK, or LIMIT when this addon's tracking cap is full
}

int32_t KEROSENE_CALL api_spawn_air_crew(void* ctx, uint64_t model, KeroVec3 at, float heading, int32_t crew,
                                         int32_t category, KeroHandle* out_vehicle, KeroHandle* out_peds,
                                         int32_t peds_cap) {
    Addon* a = byContext(ctx);
    if (!a) return KEROSENE_NOT_ACTIVE;
    if (out_vehicle) *out_vehicle = KEROSENE_HANDLE_NONE;
    if (!out_peds) peds_cap = 0;
    if (!jobs::onWorker()) return KEROSENE_WRONG_FIBER;
    if (crew < 0 || peds_cap < 0) return KEROSENE_BAD_ARG;
    if (crew > 0 && !out_peds) return KEROSENE_BAD_ARG;
    const uint64_t key = resolveModel(model);
    if (!key) return KEROSENE_BAD_ARG;
    const engine::vehicle::AirKind air = engine::vehicle::airKind(key);
    if (air == engine::vehicle::AirKind::None) {
        util::log("world: spawn_air_crew: 0x%016llX is not a helicopter or plane", (unsigned long long)key);
        return KEROSENE_BAD_ARG;
    }
    if (a->world.vehicles.size() >= size_t(KEROSENE_MAX_WORLD_VEHICLES)) {
        worldVehicleLimit(*a);
        return KEROSENE_LIMIT;
    }
    if (capPedCount(*a) + size_t(crew) > size_t(KEROSENE_MAX_WORLD_PEDS)) {
        worldPedLimit(*a);
        return KEROSENE_LIMIT;
    }
    if (!game::loadModel(key, 5000)) {
        util::log("world: spawn_air_crew: model 0x%016llX did not load in 5 s", (unsigned long long)key);
        return KEROSENE_ERROR;
    }
    // at.z is the altitude above the ground; no collision wait or ground snap (the aircraft starts in the air).
    engine::Vec3 spawnAt = toVec(at);
    float groundZ = 0.f;
    if (engine::world::groundZ(spawnAt, &groundZ)) spawnAt.z = groundZ + std::max(30.f, at.z);
    else spawnAt.z += std::max(30.f, at.z);
    Vehicle v;
    const bool spawned = game::createVehicle(key, toVector3(spawnAt), heading, &v) && v.valid();
    game::releaseModel(key);
    if (!spawned) {
        util::log("world: spawn_air_crew: the game made no vehicle for 0x%016llX at %.1f %.1f %.1f",
                  (unsigned long long)key, spawnAt.x, spawnAt.y, spawnAt.z);
        return KEROSENE_ERROR;
    }
    const engine::Handle vh = toHandle(v);
    engine::vehicle::missionEntity(vh);
    engine::vehicle::engineOn(vh);
    if (air == engine::vehicle::AirKind::Plane) {
        // A plane spawned in the air stalls without airspeed: point it along `heading` at about 40 m/s.
        const engine::Vec3 vel{-std::sin(heading) * 40.f, std::cos(heading) * 40.f, 0.f};
        engine::vehicle::setVelocity(vh, vel);
    }
    a->world.vehicles.push_back(vh);
    if (out_vehicle) *out_vehicle = toKeroHandle(vh);
    util::log("world: spawn_air_crew 0x%016llX (%s) at %.1f %.1f %.1f (heading %.1f)", (unsigned long long)key,
              air == engine::vehicle::AirKind::Plane ? "plane" : "heli", spawnAt.x, spawnAt.y, spawnAt.z,
              double(heading));
    const uint64_t crewModel = resolveModel(uint64_t(category));
    int32_t made = 0;
    for (int32_t i = 0; i < crew && i < peds_cap; ++i) {
        engine::Handle ph;
        engine::Vec3 spot = spawnAt;
        spot.x += 0.5f * float(i + 1);
        if (!engine::assets::createPed(crewModel, spot, heading, &ph) || !ph.valid()) break;
        engine::ped::putInVehicleGuarded(ph, vh, i == 0 ? -1 : i - 1);
        a->world.peds.push_back(ph);
        out_peds[i] = toKeroHandle(ph);
        ++made;
    }
    return made;
}

int32_t KEROSENE_CALL api_air_task(void* ctx, KeroHandle vehicle, int32_t mode, KeroVec3 at, KeroHandle target,
                                   float speed, float radius, float altitude) {
    Addon* a = byContext(ctx);
    if (!a) return KEROSENE_NOT_ACTIVE;
    const engine::Handle v = toEngineHandle(vehicle);
    if (!engine::entity::exists(v) || !ownsVehicle(*a, v)) return KEROSENE_BAD_HANDLE;
    if (mode < KEROSENE_AIR_GOTO || mode > KEROSENE_AIR_LAND) return KEROSENE_BAD_ARG;
    if (!(speed > 0.f)) return KEROSENE_BAD_ARG;
    const engine::Handle tgt = toEngineHandle(target);
    if (mode == KEROSENE_AIR_CHASE && !tgt.valid()) return KEROSENE_BAD_ARG;
    const engine::vehicle::AirKind air = engine::vehicle::airKind(engine::entity::model(v));
    if (air == engine::vehicle::AirKind::None) return KEROSENE_BAD_ARG;
    const engine::Handle pilot = engine::vehicle::pedInSeat(v, -1);
    if (!pedTaskable(pilot)) return KEROSENE_ERROR;  // a dead pilot is not worth tasking; the vehicle will be cleaned up
    // Mission ids are GTA V's eVehicleMission, as in src\autodrive.cpp: 4 goto, 9 circle, 6 attack, 20 land.
    constexpr int kGoto = 4, kCircle = 9, kAttack = 6, kLand = 20;
    if (air == engine::vehicle::AirKind::Heli) {
        if (mode == KEROSENE_AIR_CHASE && tgt.valid()) {
            const engine::Vec3 off{0.f, 0.f, altitude};
            return engine::vehicle::taskHeliChase(pilot, tgt, off) ? KEROSENE_OK : KEROSENE_ERROR;
        }
        const int mission = mode == KEROSENE_AIR_CIRCLE ? kCircle : (mode == KEROSENE_AIR_LAND ? kLand : kGoto);
        const float r = mode == KEROSENE_AIR_CIRCLE ? (radius > 0.f ? radius : 60.f) : 20.f;
        const int maxHeight = altitude > 0.f ? int(altitude) : (mode == KEROSENE_AIR_LAND ? 0 : 150);
        const float minHeight = mode == KEROSENE_AIR_LAND ? 0.f : 40.f;
        return engine::vehicle::taskHeliMission(pilot, v, tgt, toVec(at), mission, speed, r, -1.f, maxHeight, minHeight)
                   ? KEROSENE_OK
                   : KEROSENE_ERROR;
    }
    // Planes: goto, circle (mission 9) and chase (attack 6). A plane cannot hover to land here.
    if (mode == KEROSENE_AIR_LAND) return KEROSENE_ERROR;
    if (mode == KEROSENE_AIR_CHASE && !tgt.valid()) return KEROSENE_BAD_ARG;
    const int mission = mode == KEROSENE_AIR_CHASE ? kAttack : (mode == KEROSENE_AIR_CIRCLE ? kCircle : kGoto);
    const float r = mode == KEROSENE_AIR_CIRCLE ? (radius > 0.f ? radius : 60.f) : 50.f;
    const int maxHeight = altitude > 0.f ? int(altitude) : 300;
    engine::Vec3 dest = toVec(at);
    if (mode == KEROSENE_AIR_CHASE && tgt.valid()) {
        dest = engine::entity::position(tgt);
        dest.z += altitude;
    }
    return engine::vehicle::taskPlaneMission(pilot, v, mode == KEROSENE_AIR_CHASE ? tgt : engine::Handle{}, dest,
                                             mission, speed, r, maxHeight)
               ? KEROSENE_OK
               : KEROSENE_ERROR;
}

int32_t KEROSENE_CALL api_ped_rappel(void* ctx, KeroHandle ped) {
    Addon* a = byContext(ctx);
    if (!a) return KEROSENE_NOT_ACTIVE;
    const engine::Handle p = toEngineHandle(ped);
    if (!pedTaskable(p) || !ownsPed(*a, p)) return KEROSENE_BAD_HANDLE;
    const engine::Handle v = engine::ped::vehicleUsing(p);
    if (!v.valid() || !ownsVehicle(*a, v)) return KEROSENE_ERROR;
    if (engine::vehicle::airKind(engine::entity::model(v)) != engine::vehicle::AirKind::Heli) return KEROSENE_ERROR;
    return engine::ped::rappelFromHeli(p) ? KEROSENE_OK : KEROSENE_ERROR;
}

float KEROSENE_CALL api_entity_height_above_ground(void* ctx, KeroHandle entity) {
    Addon* a = byContext(ctx);
    if (!a) return -1.f;
    const engine::Handle e = toEngineHandle(entity);
    if (!engine::entity::exists(e)) return -1.f;
    return engine::entity::heightAboveGround(e);
}

// ---- Transport (ABI 1.3 in this fork; fields follow upstream's seven 1.2 fields) ----------------

// Known places, loaded once from data\mapmarkers.txt and data\locations.txt. mapmarkers is
// group|kind|x|y|type|name (type: Airport, Marina, Helipad, Station); locations is
// id|x|y|z|region|district|category|flags|name|area. Neither file carries a heading, so heading is 0.
struct Place {
    uint32_t kind = 0;
    engine::Vec3 pos{};
    float heading = 0.f;
    char name[48] = {};
};
static std::vector<Place> g_places;
static bool g_placesLoaded = false;

static uint32_t placeKindFromMarker(const std::string& type) {
    if (type == "Airport") return 0;
    if (type == "Marina") return 1;
    if (type == "Helipad") return 2;
    if (type == "Station") return 3;
    return 0xFFFFFFFFu;
}
static uint32_t placeKindFromLocation(const std::string& cat, const std::string& name) {
    const std::string lc = util::lower(cat), ln = util::lower(name);
    if (lc == "airport" || lc == "train station" || lc == "marina") {
        if (lc == "airport") return 0;
        if (lc == "marina") return 1;
        return 3;
    }
    // This build's locations use broad categories ("Transport") and put the kind in the name.
    if (ln.find("train station") != std::string::npos) return 3;
    if (ln.find("marina") != std::string::npos) return 1;
    if (ln.find("airport") != std::string::npos || ln.find("airfield") != std::string::npos) return 0;
    return 0xFFFFFFFFu;
}
static void addPlace(const Place& p) {
    // The two files overlap (e.g. an airport in both). Fold near-duplicates of the same kind.
    for (const Place& q : g_places)
        if (q.kind == p.kind && flatDistance(q.pos, p.pos) < 30.f) return;
    g_places.push_back(p);
}
static void loadPlaces() {
    if (g_placesLoaded) return;
    g_placesLoaded = true;
    for (const std::string& raw : util::readLines(util::dataDir() + L"mapmarkers.txt")) {
        const std::string line = util::trim(raw);
        if (line.empty() || line[0] == '#') continue;
        const std::vector<std::string> p = util::split(line, '|');
        if (p.size() < 6) continue;
        const uint32_t kind = placeKindFromMarker(util::trim(p[4]));
        if (kind == 0xFFFFFFFFu) continue;
        Place place;
        place.kind = kind;
        place.pos = engine::Vec3{strtof(p[2].c_str(), nullptr), strtof(p[3].c_str(), nullptr), 0.f};
        std::snprintf(place.name, sizeof(place.name), "%s", util::trim(p[5]).c_str());
        addPlace(place);
    }
    for (const std::string& raw : util::readLines(util::dataDir() + L"locations.txt")) {
        const std::string line = util::trim(raw);
        if (line.empty() || line[0] == '#') continue;
        const std::vector<std::string> p = util::split(line, '|');
        if (p.size() < 9) continue;
        const std::string name = util::trim(p[8]);
        const uint32_t kind = placeKindFromLocation(util::trim(p[6]), name);
        if (kind == 0xFFFFFFFFu) continue;
        Place place;
        place.kind = kind;
        place.pos = engine::Vec3{strtof(p[1].c_str(), nullptr), strtof(p[2].c_str(), nullptr),
                                 strtof(p[3].c_str(), nullptr)};
        std::snprintf(place.name, sizeof(place.name), "%s", name.c_str());
        addPlace(place);
    }
    util::log("world: places: %zu airports/marinas/helipads/stations cached", g_places.size());
}

int32_t KEROSENE_CALL api_places_near(void* ctx, uint32_t kind, KeroVec3 from, float max_d, KeroPlace* out,
                                      uint32_t cap) {
    Addon* a = byContext(ctx);
    if (!a) return KEROSENE_NOT_ACTIVE;
    if (!out || !cap || !(max_d > 0.f)) return KEROSENE_BAD_ARG;
    loadPlaces();
    engine::Handle player = engine::world::player();
    engine::Vec3 ref = toVec(from);
    if (!haveShape(from) && engine::entity::exists(player)) ref = engine::entity::position(player);
    const bool worker = jobs::onWorker();
    std::vector<std::pair<float, const Place*>> found;
    for (const Place& p : g_places) {
        if (p.kind != kind) continue;
        const float d = flatDistance(p.pos, ref);
        if (d > max_d) continue;
        found.push_back({d, &p});
    }
    std::sort(found.begin(), found.end(),
              [](const std::pair<float, const Place*>& x, const std::pair<float, const Place*>& y) { return x.first < y.first; });
    uint32_t n = 0;
    for (const auto& f : found) {
        if (n >= cap) break;
        KeroPlace& o = out[n];
        o.size = sizeof(KeroPlace);
        o.kind = f.second->kind;
        o.pos.x = f.second->pos.x;
        o.pos.y = f.second->pos.y;
        o.pos.z = f.second->pos.z;
        float gz = 0.f;
        // groundZ is a game call: only run it on the worker fiber, otherwise z stays 0 (documented).
        if (worker && engine::world::groundZ(f.second->pos, &gz)) o.pos.z = gz;
        o.heading = f.second->heading;
        std::snprintf(o.name, sizeof(o.name), "%s", f.second->name);
        ++n;
    }
    return int32_t(n);
}

// A parachute item hash from data\weapons.txt, if this build names one ("parachute").
static uint32_t parachuteHash() {
    static bool looked = false;
    static uint32_t hash = 0;
    if (looked) return hash;
    looked = true;
    for (const std::string& raw : util::readLines(util::dataDir() + L"weapons.txt")) {
        const std::string line = util::trim(raw);
        if (line.empty() || line[0] == '#') continue;
        if (util::lower(line).find("parachute") == std::string::npos) continue;
        hash = uint32_t(strtoul(line.c_str(), nullptr, 16));
        if (hash) {
            util::log("world: parachute item hash %08X from data\\weapons.txt", hash);
            return hash;
        }
    }
    util::log("world: no parachute item in this build's weapons list; peds jump without one");
    return 0;
}

static void logWaterSpawn(const char* method, const engine::Vec3& at, int rejects) {
    static double win = -1e9;
    static int lines = 0;
    const double now = util::now();
    if (now - win >= 1.0) { win = now; lines = 0; }
    if (lines >= 4) return;
    ++lines;
    util::log("world: water spawn %s at %.1f %.1f %.1f; rejects: %d", method, at.x, at.y, at.z, rejects);
}

int32_t KEROSENE_CALL api_find_water_spawn(void* ctx, const KeroSpawnQuery* q, KeroVec3* out_pos, float* out_heading) {
    Addon* a = byContext(ctx);
    if (!a) return KEROSENE_NOT_ACTIVE;
    if (!q || !out_pos || q->size < kSpawnQueryV1Size) return KEROSENE_BAD_ARG;
    if (!jobs::onWorker()) return KEROSENE_WRONG_FIBER;
    const SpawnExtras ex = spawnExtras(*q);
    const engine::Handle player = engine::world::player();
    engine::Vec3 playerAt{};
    const bool playerKnown = engine::entity::exists(player);
    if (playerKnown) playerAt = engine::entity::position(player);
    engine::Vec3 centre = toVec(q->centre);
    if (!haveShape(q->centre) && playerKnown) centre = playerAt;
    const float minR = std::max(0.5f, q->min_radius);
    const float maxR = std::min(kMaxSpawnRadius, std::max(minR, q->max_radius > minR ? q->max_radius : minR + 15.f));
    const uint32_t seed = spawnSeed(*a, ex);
    const float startAngle = float(seed % 4096u) * 2.39996323f + float((seed >> 12) % 360u) * 0.01745329f;
    const float startFrac = float(seed % 1000u) / 1000.f;
    const int tries = std::min(40, std::max(12, int(maxR / 10.f) + 8));
    int rejects = 0;
    for (int i = 0; i < tries; ++i) {
        float frac = startFrac + float(i) * 0.61803399f;
        frac -= std::floor(frac);
        const float angle = startAngle + float(i) * 2.39996323f;
        const float radius = minR + (maxR - minR) * frac;
        engine::Vec3 cand{centre.x + std::cos(angle) * radius, centre.y + std::sin(angle) * radius, centre.z};
        float gz = 0.f;
        if (!engine::world::groundZ(cand, &gz)) { ++rejects; continue; }
        float wh = 0.f;
        if (!engine::world::waterHeight(cand, &wh) || !(wh > gz + 1.5f)) { ++rejects; continue; }
        if ((q->flags & KEROSENE_SPAWN_OUT_OF_SIGHT) && playerKnown &&
            !outOfPlayerSight(cand, engine::entity::position(player))) { ++rejects; continue; }
        if (nearRemembered(*a, cand, ex.minSep)) { ++rejects; continue; }
        if (playerKnown && flatDistance(cand, playerAt) < ex.avoidPlayer) { ++rejects; continue; }
        cand.z = wh;
        *out_pos = KeroVec3{cand.x, cand.y, cand.z};
        if (out_heading) *out_heading = 0.f;
        rememberSpawn(*a, cand);
        logWaterSpawn("water", cand, rejects);
        return KEROSENE_OK;
    }
    logWaterSpawn("none (no water in the ring)", centre, rejects);
    return KEROSENE_ERROR;
}

int32_t KEROSENE_CALL api_find_shore(void* ctx, KeroVec3 from, KeroVec3 toward, float max_d, KeroVec3* out_land,
                                     KeroVec3* out_water) {
    Addon* a = byContext(ctx);
    if (!a) return KEROSENE_NOT_ACTIVE;
    if (!out_land || !out_water || !(max_d > 0.f)) return KEROSENE_BAD_ARG;
    if (!jobs::onWorker()) return KEROSENE_WRONG_FIBER;
    engine::Handle player = engine::world::player();
    engine::Vec3 fromAt = toVec(from);
    if (!haveShape(from) && engine::entity::exists(player)) fromAt = engine::entity::position(player);
    const engine::Vec3 towardAt = toVec(toward);
    const float maxD = std::min(kMaxSpawnRadius, max_d);
    bool found = false;
    float best = -1.f;
    engine::Vec3 bestLand{}, bestWater{};
    for (int i = 0; i < 40; ++i) {
        float frac = float(i) * 0.61803399f;
        frac -= std::floor(frac);
        const float angle = float(i) * 2.39996323f;
        const float radius = 3.f + (maxD - 3.f) * frac;
        engine::Vec3 land{fromAt.x + std::cos(angle) * radius, fromAt.y + std::sin(angle) * radius, fromAt.z};
        float gz = 0.f;
        if (!engine::world::groundZ(land, &gz)) continue;
        land.z = gz;
        float wh = 0.f;
        if (engine::world::waterHeight(land, &wh) && wh > gz + 1.5f) continue;  // this point is water, not land
        // Look for water within 6 m of the land point; the closest hit is the approach point.
        float waterBest = -1.f;
        engine::Vec3 water{};
        for (int k = 0; k < 8; ++k) {
            const float a2 = float(k) * 0.78539816f;
            engine::Vec3 probe{land.x + std::cos(a2) * 6.f, land.y + std::sin(a2) * 6.f, land.z};
            float pwh = 0.f, pgz = 0.f;
            if (!engine::world::waterHeight(probe, &pwh)) continue;
            if (engine::world::groundZ(probe, &pgz) && !(pwh > pgz + 1.5f)) continue;
            const float d = flatDistance(land, probe);
            if (waterBest < 0.f || d < waterBest) { waterBest = d; water = probe; water.z = pwh; }
        }
        if (waterBest < 0.f) continue;
        const float score = towardAt.x == 0.f && towardAt.y == 0.f ? radius : flatDistance(land, towardAt);
        if (!found || score < best) { found = true; best = score; bestLand = land; bestWater = water; }
    }
    if (!found) return KEROSENE_ERROR;
    *out_land = KeroVec3{bestLand.x, bestLand.y, bestLand.z};
    *out_water = KeroVec3{bestWater.x, bestWater.y, bestWater.z};
    return KEROSENE_OK;
}

int32_t KEROSENE_CALL api_spawn_boat_crew(void* ctx, uint64_t model, KeroVec3 at, float heading, uint32_t crew,
                                          uint32_t category, KeroHandle* out_vehicle, KeroHandle* out_peds,
                                          uint32_t peds_cap) {
    Addon* a = byContext(ctx);
    if (!a) return KEROSENE_NOT_ACTIVE;
    if (out_vehicle) *out_vehicle = KEROSENE_HANDLE_NONE;
    if (!out_peds) peds_cap = 0;
    if (!jobs::onWorker()) return KEROSENE_WRONG_FIBER;
    if (crew > 0 && !out_peds) return KEROSENE_BAD_ARG;
    const uint64_t key = resolveModel(model);
    if (!key) return KEROSENE_BAD_ARG;
    if (!engine::vehicle::isBoat(key)) {
        util::log("world: spawn_boat_crew: 0x%016llX is not a boat", (unsigned long long)key);
        return KEROSENE_BAD_ARG;
    }
    if (a->world.vehicles.size() >= size_t(KEROSENE_MAX_WORLD_VEHICLES)) {
        worldVehicleLimit(*a);
        return KEROSENE_LIMIT;
    }
    if (capPedCount(*a) + size_t(crew) > size_t(KEROSENE_MAX_WORLD_PEDS)) {
        worldPedLimit(*a);
        return KEROSENE_LIMIT;
    }
    if (!game::loadModel(key, 5000)) {
        util::log("world: spawn_boat_crew: model 0x%016llX did not load in 5 s", (unsigned long long)key);
        return KEROSENE_ERROR;
    }
    // No collision wait and no ground snap: a boat sits on the water surface, 0.3 m above it.
    engine::Vec3 spawnAt = toVec(at);
    float water = 0.f;
    spawnAt.z = engine::world::waterHeight(spawnAt, &water) ? water + 0.3f : at.z + 0.3f;
    Vehicle v;
    const bool spawned = game::createVehicle(key, toVector3(spawnAt), heading, &v) && v.valid();
    game::releaseModel(key);
    if (!spawned) {
        util::log("world: spawn_boat_crew: the game made no boat for 0x%016llX at %.1f %.1f %.1f",
                  (unsigned long long)key, spawnAt.x, spawnAt.y, spawnAt.z);
        return KEROSENE_ERROR;
    }
    const engine::Handle vh = toHandle(v);
    engine::vehicle::missionEntity(vh);
    engine::vehicle::engineOn(vh);
    a->world.vehicles.push_back(vh);
    if (out_vehicle) *out_vehicle = toKeroHandle(vh);
    util::log("world: spawn_boat_crew 0x%016llX at %.1f %.1f %.1f (heading %.1f)", (unsigned long long)key,
              spawnAt.x, spawnAt.y, spawnAt.z, double(heading));
    const uint64_t crewModel = resolveModel(category);
    int32_t made = 0;
    for (uint32_t i = 0; i < crew && i < peds_cap; ++i) {
        engine::Handle ph;
        engine::Vec3 spot = spawnAt;
        spot.x += 0.5f * float(i + 1);
        if (!engine::assets::createPed(crewModel, spot, heading, &ph) || !ph.valid()) break;
        engine::ped::putInVehicleGuarded(ph, vh, i == 0 ? -1 : int(i) - 1);
        a->world.peds.push_back(ph);
        out_peds[i] = toKeroHandle(ph);
        ++made;
    }
    return made;
}

int32_t KEROSENE_CALL api_boat_drive_to(void* ctx, KeroHandle boat, KeroVec3 at, float speed, int32_t beach) {
    Addon* a = byContext(ctx);
    if (!a) return KEROSENE_NOT_ACTIVE;
    const engine::Handle v = toEngineHandle(boat);
    if (!engine::entity::exists(v) || !ownsVehicle(*a, v)) return KEROSENE_BAD_HANDLE;
    if (!(speed > 0.f)) return KEROSENE_BAD_ARG;
    const engine::Handle driver = engine::vehicle::pedInSeat(v, -1);
    if (!driver.valid()) return KEROSENE_ERROR;
    if (beach) {
        engine::vehicle::setBoatIgnoreLandProbes(v, true);
        engine::vehicle::setBoatDisableAvoidance(v, true);
    }
    return engine::vehicle::taskBoatMission(driver, v, toVec(at), speed, 4, beach) ? KEROSENE_OK : KEROSENE_ERROR;
}

int32_t KEROSENE_CALL api_boat_anchor(void* ctx, KeroHandle boat, int32_t on) {
    Addon* a = byContext(ctx);
    if (!a) return KEROSENE_NOT_ACTIVE;
    const engine::Handle v = toEngineHandle(boat);
    if (!engine::entity::exists(v) || !ownsVehicle(*a, v)) return KEROSENE_BAD_HANDLE;
    return engine::vehicle::setBoatAnchor(v, on != 0) ? KEROSENE_OK : KEROSENE_ERROR;
}

int32_t KEROSENE_CALL api_ped_parachute(void* ctx, KeroHandle ped) {
    Addon* a = byContext(ctx);
    if (!a) return KEROSENE_NOT_ACTIVE;
    const engine::Handle p = toEngineHandle(ped);
    if (!pedTaskable(p) || !ownsPed(*a, p)) return KEROSENE_BAD_HANDLE;
    if (engine::ped::inAnyVehicle(p)) {
        const engine::Handle v = engine::ped::vehicleUsing(p);
        if (!v.valid() || !ownsVehicle(*a, v)) return KEROSENE_BAD_HANDLE;
        engine::ped::leaveVehicleGuarded(p);
    }
    const uint32_t chute = parachuteHash();
    if (chute && jobs::onWorker()) engine::ped::giveWeaponItemAmmo(p, chute, 1);
    return engine::ped::parachute(p) ? KEROSENE_OK : KEROSENE_ERROR;
}

int32_t KEROSENE_CALL api_ped_parachute_state(void* ctx, KeroHandle ped) {
    Addon* a = byContext(ctx);
    if (!a) return -1;
    const engine::Handle p = toEngineHandle(ped);
    if (!pedTaskable(p)) return -1;
    return engine::ped::parachuteState(p);
}

int32_t KEROSENE_CALL api_spawn_train_crew(void* ctx, uint64_t model, KeroVec3 at, uint32_t crew, uint32_t category,
                                           uint32_t flags, KeroHandle* out_train, KeroHandle* out_peds,
                                           uint32_t peds_cap) {
    // This build has no CREATE_MISSION_TRAIN wrapper or hash. SET_MISSION_TRAIN_COORDS on a vehicle made by
    // game::createVehicle faults a game native; even when the SEH exception is caught it leaves the script
    // thread broken and the game crashes later. Never call a mission-train native here: fail cleanly instead.
    (void)ctx; (void)model; (void)at; (void)crew; (void)category;
    (void)flags; (void)out_peds; (void)peds_cap;
    if (out_train) *out_train = KEROSENE_HANDLE_NONE;
    util::log("world: spawn_train_crew: trains are disabled in this build (unsafe native)");
    return KEROSENE_ERROR;
}

int32_t KEROSENE_CALL api_train_speed(void* ctx, KeroHandle train, float speed) {
    // No train can be spawned in this build, so there is no valid mission train to speed up. Calling the
    // train-speed natives on an ordinary vehicle is unsafe for the same reason as spawn_train_crew.
    (void)ctx; (void)train; (void)speed;
    util::log("world: train_speed: trains are disabled in this build (unsafe native)");
    return KEROSENE_ERROR;
}

int32_t KEROSENE_CALL api_find_spawn_point(void* ctx, const KeroSpawnQuery* query, KeroVec3* out) {
    Addon* a = byContext(ctx);
    if (!a) return KEROSENE_NOT_ACTIVE;
    if (!query || !out || query->size < kSpawnQueryV1Size) return KEROSENE_BAD_ARG;
    if (!jobs::onWorker()) return KEROSENE_WRONG_FIBER;
    engine::Vec3 at{};
    std::string method;
    SpawnTally tally;
    if (!findSpawnPoint(*a, *query, &at, &method, &tally)) return KEROSENE_ERROR;
    logSpawnPoint(method.c_str(), *query, tally, at);
    out->x = at.x; out->y = at.y; out->z = at.z;
    return KEROSENE_OK;
}

int32_t KEROSENE_CALL api_spawn_ped_placed(void* ctx, uint64_t model, const KeroSpawnQuery* query, float heading,
                                           KeroHandle* out) {
    Addon* a = byContext(ctx);
    if (!a) return KEROSENE_NOT_ACTIVE;
    if (out) *out = KEROSENE_HANDLE_NONE;
    if (!jobs::onWorker()) return KEROSENE_WRONG_FIBER;
    const uint64_t key = resolveModel(model);
    if (!key) return KEROSENE_BAD_ARG;
    if (capPedCount(*a) >= size_t(KEROSENE_MAX_WORLD_PEDS)) {
        worldPedLimit(*a);
        return KEROSENE_LIMIT;
    }
    engine::Vec3 at{};
    if (query) {
        if (query->size < kSpawnQueryV1Size) return KEROSENE_BAD_ARG;
        if (query->flags & KEROSENE_SPAWN_USE_PLACEMENT) {
            std::string method;
            SpawnTally tally;
            if (!findSpawnPoint(*a, *query, &at, &method, &tally)) return KEROSENE_ERROR;
            if (method == "ring fallback") {
                // A fallback point gets a small random nudge, still apart from earlier results and the player.
                const SpawnExtras ex = spawnExtras(*query);
                const engine::Handle p = engine::world::player();
                engine::Vec3 playerAt{};
                const bool playerKnown = engine::entity::exists(p);
                if (playerKnown) playerAt = engine::entity::position(p);
                for (int k = 0; k < 8; ++k) {
                    const float a2 = float(std::rand() % 628) * 0.01f;
                    const float r2 = 0.5f + float(std::rand() % 1001) * 0.001f;  // 0.5..1.5 m
                    engine::Vec3 p2{at.x + std::cos(a2) * r2, at.y + std::sin(a2) * r2, at.z};
                    float z = 0.f;
                    if (engine::world::groundZ(p2, &z)) p2.z = z;
                    if (nearRemembered(*a, p2, ex.minSep)) continue;
                    if (playerKnown && flatDistance(p2, playerAt) < ex.avoidPlayer) continue;
                    at = p2;
                    rememberSpawn(*a, at);
                    break;
                }
            }
            logSpawnPoint(method.c_str(), *query, tally, at);
        } else {
            at = toVec(query->centre);
            if (!haveShape(query->centre)) {
                const engine::Handle p = engine::world::player();
                if (engine::entity::exists(p)) at = engine::entity::position(p);
            }
        }
    } else {
        const engine::Handle p = engine::world::player();
        if (!engine::entity::exists(p)) return KEROSENE_BAD_HANDLE;
        at = engine::entity::position(p);
    }
    engine::Handle h;
    if (!engine::assets::createPed(key, at, heading, &h) || !h.valid()) return KEROSENE_ERROR;
    a->world.peds.push_back(h);
    if (out) *out = toKeroHandle(h);
    return KEROSENE_OK;
}


int32_t KEROSENE_CALL api_blip_attach(void* ctx, KeroHandle entity, uint32_t sprite, uint32_t colour) {
    Addon* a = byContext(ctx);
    if (!a) return KEROSENE_NOT_ACTIVE;
    (void)colour;  // this build has no blip-colour native; the style's default colour is used
    const engine::Handle e = toEngineHandle(entity);
    if (!engine::entity::exists(e)) return KEROSENE_BAD_HANDLE;
    if (a->world.blips.size() >= size_t(KEROSENE_MAX_WORLD_BLIPS)) {
        limitReached(*a, "world blips");
        return KEROSENE_LIMIT;
    }
    int blip = engine::blips::addAt(engine::entity::position(e), sprite);
    if (!blip) return KEROSENE_ERROR;
    engine::blips::attach(blip, e);
    a->world.blips.push_back(blip);
    return blip;
}

int32_t KEROSENE_CALL api_blip_remove(void* ctx, int32_t blip) {
    Addon* a = byContext(ctx);
    if (!a) return KEROSENE_NOT_ACTIVE;
    if (!ownsBlip(*a, blip)) return KEROSENE_BAD_HANDLE;
    int b = blip;
    engine::blips::remove(b);
    a->world.blips.erase(std::remove(a->world.blips.begin(), a->world.blips.end(), blip), a->world.blips.end());
    return KEROSENE_OK;
}

int32_t KEROSENE_CALL api_blip_colour(void* ctx, int32_t blip, uint32_t colour) {
    Addon* a = byContext(ctx);
    if (!a) return KEROSENE_NOT_ACTIVE;
    if (!colour) return KEROSENE_BAD_ARG;
    if (!ownsBlip(*a, blip)) return KEROSENE_BAD_HANDLE;
    return engine::blips::setColourGuarded(blip, colour) ? KEROSENE_OK : KEROSENE_ERROR;
}

void fillApi(Addon& a) {
    KeroseneApiV1& t = a.api;
    t = KeroseneApiV1{};
    t.size = sizeof(t);
    t.abi_major = KEROSENE_ADDON_ABI_MAJOR;
    t.abi_minor = KEROSENE_ADDON_ABI_MINOR;
    t.init_reason = KEROSENE_INIT_FIRST_START;
    t.kerosene_major = KEROSENE_VERSION_MAJOR;
    t.kerosene_minor = KEROSENE_VERSION_MINOR;
    t.kerosene_patch = KEROSENE_VERSION_PATCH;
    t.game_build = getGameVersion();
    t.kerosene_version = KEROSENE_VERSION_STRING;
    t.context = &a;
    t.register_tick = api_register_tick;
    t.unregister_addon = api_unregister_addon;
    t.post_job = api_post_job;
    t.menu_create = api_menu_create;
    t.menu_set_visible = api_menu_set_visible;
    t.add_action = api_add_action;
    t.add_toggle = api_add_toggle;
    t.add_int = api_add_int;
    t.add_float = api_add_float;
    t.add_list = api_add_list;
    t.add_link = api_add_link;
    t.add_info = api_add_info;
    t.item_set_label = api_item_set_label;
    t.item_set_badge = api_item_set_badge;
    t.item_set_toggle = api_item_set_toggle;
    t.item_set_int = api_item_set_int;
    t.item_set_float = api_item_set_float;
    t.item_set_list = api_item_set_list;
    t.item_remove = api_item_remove;
    t.notify = api_notify;
    t.log = api_log;
    t.subscribe = api_subscribe;
    t.unsubscribe = api_unsubscribe;
    t.menu_clear = api_menu_clear;
    t.item_set_visible = api_item_set_visible;
    t.item_set_description = api_item_set_description;
    t.get_data_dir = api_get_data_dir;
    t.get_state = api_get_state;
    t.add_data = api_add_data;
    t.add_location = api_add_location;
    t.add_header = api_add_header;
    t.add_text_input = api_add_text_input;
    t.item_set_text = api_item_set_text;
    t.item_set_saved = api_item_set_saved;
    t.spawn_vehicle = api_spawn_vehicle;
    t.spawn_ped = api_spawn_ped;
    t.spawn_object = api_spawn_object;
    t.delete_spawned = api_delete_spawned;
    t.model_key = api_model_key;
    t.model_kind = api_model_kind;
    t.get_player_position = api_get_player_position;
    // World API (ABI 1.3 in this fork; fields follow upstream's seven 1.2 fields above)
    t.player_pos = api_player_pos;
    t.wanted_get = api_wanted_get;
    t.wanted_clear = api_wanted_clear;
    t.peds_near = api_peds_near;
    t.ped_info = api_ped_info;
    t.side_create = api_side_create;
    t.side_relation = api_side_relation;
    t.ped_set_side = api_ped_set_side;
    t.ped_get_side = api_ped_get_side;
    t.ped_fight = api_ped_fight;
    t.ped_go_to = api_ped_go_to;
    t.ped_combat_style = api_ped_combat_style;
    t.ped_arm_set = api_ped_arm_set;
    t.spawn_vehicle_crew = api_spawn_vehicle_crew;
    t.despawn = api_despawn;
    t.vehicle_drive_to = api_vehicle_drive_to;
    t.blip_attach = api_blip_attach;
    t.blip_remove = api_blip_remove;
    t.ped_leave_vehicle = api_ped_leave_vehicle;
    t.find_spawn_point = api_find_spawn_point;
    t.spawn_ped_placed = api_spawn_ped_placed;
    t.player_side_relation = api_player_side_relation;
    t.ped_accuracy = api_ped_accuracy;
    t.blip_colour = api_blip_colour;
    t.find_road_spawn = api_find_road_spawn;
    t.road_node_toward = api_road_node_toward;
    t.vehicle_prepare = api_vehicle_prepare;
    t.vehicle_drive_to_ex = api_vehicle_drive_to_ex;
    t.vehicle_wander = api_vehicle_wander;
    t.vehicle_info = api_vehicle_info;
    t.vehicle_unload = api_vehicle_unload;
    t.ped_give_weapon = api_ped_give_weapon;
    t.spawn_air_crew = api_spawn_air_crew;
    t.air_task = api_air_task;
    t.ped_rappel = api_ped_rappel;
    t.entity_height_above_ground = api_entity_height_above_ground;
    t.find_water_spawn = api_find_water_spawn;
    t.find_shore = api_find_shore;
    t.spawn_boat_crew = api_spawn_boat_crew;
    t.boat_drive_to = api_boat_drive_to;
    t.boat_anchor = api_boat_anchor;
    t.ped_parachute = api_ped_parachute;
    t.ped_parachute_state = api_ped_parachute_state;
    t.places_near = api_places_near;
    t.spawn_train_crew = api_spawn_train_crew;
    t.train_speed = api_train_speed;
    t.ped_adopt = api_ped_adopt;
    t.ped_release = api_ped_release;
    t.ped_ammo_get = api_ped_ammo_get;
    t.ped_ammo_set = api_ped_ammo_set;
}

bool lowerLess(const std::string& x, const std::string& y) {
    return std::lexicographical_compare(x.begin(), x.end(), y.begin(), y.end(),
                                        [](char p, char q) { return tolower(static_cast<unsigned char>(p)) < tolower(static_cast<unsigned char>(q)); });
}

// The addons to list: alphabetical, the ones that are not running last.
std::vector<Addon*> listed() {
    std::vector<Addon*> list;
    for (auto& a : g_addons)
        if (a->state != State::Replaced) list.push_back(a.get());
    std::sort(list.begin(), list.end(), [](Addon* x, Addon* y) {
        if ((x->state == State::Active) != (y->state == State::Active)) return x->state == State::Active;
        return lowerLess(x->info.name, y->info.name);
    });
    return list;
}

const char* stateText(const Addon& a) {
    switch (a.state) {
    case State::Active: return "Active";
    case State::Disabled: return "Off";
    case State::Faulted: return "Faulted";
    case State::Rejected: return "Failed";
    default: return "Gone";
    }
}

// An addon record whose module could still be loaded (everything but Gone and Replaced).
bool notRunningButKnown(const Addon& a) { return a.state != State::Gone && a.state != State::Replaced; }

// ---- starting and stopping one addon -------------------------------------------------------------------------
bool activate(Addon& a, uint32_t reason) {
    a.state = State::Active;
    a.api.init_reason = reason;
    int32_t r = KEROSENE_ERROR;
    const bool ok = guarded(&a, "init", [&] { r = a.mod.init(&a.api); });
    if (!ok || r != KEROSENE_OK) {
        if (ok) a.lastError = util::fmt("init returned %d", int(r));
        if (a.state == State::Active) retire(a, State::Rejected);
        util::log("addon %s: kerosene_addon_init %s, so it is switched off", a.info.id, ok ? util::fmt("returned %d", int(r)).c_str() : "faulted");
        return false;
    }
    util::log("addon %s %s (%s): loaded, %d page(s)", a.info.id, a.info.version, a.mod.file.c_str(), int(a.menus.size()));
    g_pageDirty = true;
    if (!a.feeds && hasDataFiles(a)) a.feeds = true;
    if (a.feeds) g_dataDirty = true;  // its lists are read now; an addon without any doesn't restart the model checks
    return true;
}

void deactivate(Addon& a) {
    if (a.mod.shutdown) guarded(&a, "shutdown", [&] { a.mod.shutdown(); });
    retire(a, State::Disabled);
    util::log("addon %s: switched off", a.info.id);
}

// Switched on again: a fresh record runs init again, so pages from the earlier run can never come back.
void reactivate(Addon& old) {
    auto n = std::make_unique<Addon>(old.mod, old.info);
    fillApi(*n);
    n->spawned = std::move(old.spawned);  // its spawns still alive keep counting (and can still be deleted) after a restart
    Addon* p = n.get();
    g_addons.push_back(std::move(n));
    old.state = State::Replaced;
    g_pageDirty = true;
    activate(*p, KEROSENE_INIT_REENABLED);
}

void setOn(Addon& a, bool on) {
    a.on = on;
    const auto it = std::find(g_cfg.off.begin(), g_cfg.off.end(), a.info.id);
    if (on && it != g_cfg.off.end()) g_cfg.off.erase(it);
    if (!on && it == g_cfg.off.end()) g_cfg.off.push_back(a.info.id);
    if (!on && a.state == State::Active) deactivate(a);
    else if (on && (a.state == State::Disabled || a.state == State::Faulted || a.state == State::Rejected) && g_cfg.enabled) reactivate(a);
    settingsm::save();
}

void setMaster() {
    for (size_t i = 0; i < g_addons.size(); ++i) {
        Addon& a = *g_addons[i];
        if (!g_cfg.enabled && a.state == State::Active) deactivate(a);
        else if (g_cfg.enabled && a.state == State::Disabled && a.on) reactivate(a);
    }
    settingsm::save();
    g_pageDirty = true;
}

// ---- the pages -----------------------------------------------------------------------------------------------
int g_settingsId = -1, g_limitsId = -1;

// 0.11.0: the Addons page lists the addons' own pages; their settings are in Settings > Advanced > Addon Settings, and
// the main menu shows Addons only while there's an addon (known()), so it fits on one screen for everyone else.
void rebuildPage(ui::Menu& m) {
    const std::vector<Addon*> list = listed();
    if (list.empty()) {
        m.info("No addons loaded", "Plugins that use Kerosene's addon API show up here a minute or two after the "
               "game starts. Rescan Addons looks again.");
        return;
    }
    for (Addon* a : list) {
        if (a->state != State::Active || a->menus.empty() || !a->menus[0].visible) {
            m.info(a->info.name, a->state == State::Active ? "This addon has no pages to show."
                                                           : "This addon is not running: Settings > Advanced > Addon Settings switches it on and says why.")
                .val([a] { return a->state == State::Active ? std::string(a->info.version) : i18n::tr(a->state == State::Disabled ? "off" : a->state == State::Faulted ? "faulted" : a->state == State::Rejected ? "failed" : "gone"); });
            continue;
        }
        m.link(a->info.name, a->menus[0].ui, util::fmt("%s %s (%s)", a->info.name, a->info.version, a->info.id))
            .val([a] { return std::string(a->info.version); });
    }
}

void rebuildLimits(ui::Menu& m) {
    auto save = [] { settingsm::save(); };
    m.integer("Max Pending Jobs", &g_cfg.jobCap, 1, 16, 1, "%d", "Jobs one addon may have waiting for the worker. Above that it is told the queue is full.", save);
    m.integer("Max Items Per Page", &g_cfg.maxItems, 8, 512, 8, "%d", "Items one addon page shows at once. Removed items don't count.", save);
    m.integer("Max Pages Per Addon", &g_cfg.maxPages, 1, 64, 1, "%d", "Pages (menus) one addon may create.", save);
    m.integer("Max Event Subscriptions", &g_cfg.maxSubs, 1, 128, 1, "%d", "Events one addon may subscribe to at once.", save);
    m.integer("Max Queued Events", &g_cfg.maxEvents, 16, 512, 16, "%d", "Events waiting to be delivered on the next frame; more are dropped.", save);
    m.integer("Notification Interval", &g_cfg.notifyMs, 0, 5000, 50, "%d ms", "The least time between two notifications of one addon (0: no limit).", save);
    m.integer("Max Data Entries", &g_cfg.maxData, 100, 10000, 100, "%d", "Vehicles, peds and scenarios one addon may add, each.", save);
    m.integer("Max Spawned Entities", &g_cfg.maxSpawns, 1, 512, 1, "%d", "How many vehicles, peds and objects one "
                                                                         "addon can have spawned at once. Past this, "
                                                                         "its spawns are refused.", save);
    m.integer("Log Lines Per 10 s", &g_cfg.logLines, 5, 500, 5, "%d", "How many log lines one addon may write in 10 seconds.", save);
}

void rebuildSettings(ui::Menu& m) {
    m.toggle("Addons Enabled", &g_cfg.enabled, "Master switch. Off: every addon is stopped and none is started.", [] { setMaster(); });
    m.toggle("Save Addon Values", &g_cfg.saveValues, "Keep the values an addon saves and give them back next time. "
                                                     "Off: it starts from its own defaults.", [] { settingsm::save(); });
    m.action("Rescan Addons", "Look for new addons now. Kerosene also checks on its own after the game starts, then "
                              "every 2 minutes.", [] {
        const size_t before = g_addons.size();
        instance::rescan();
        util::notify("Rescan done: %d new addon(s)", int(g_addons.size() - before));
    });
    m.link("Limits", g_limitsId, "How much one addon may use: items, pages, jobs, events, messages.");
    m.integer("Fault Limit", &g_cfg.faultLimit, 1, 10, 1, "%d", "Faults (crashes) inside the window that switch an addon off.", [] { settingsm::save(); });
    m.integer("Fault Window", &g_cfg.faultWindow, 5, 120, 5, "%d s", "How many seconds the faults are counted over.", [] { settingsm::save(); });
    m.integer("Slow Callback Warning", &g_cfg.slowMs, 0, 50, 1, "%d ms", "Log an addon call that takes longer than this (0 is off). It is never stopped.", [] { settingsm::save(); });
    for (Addon* a : listed()) {
        m.toggle(a->info.name, &a->on, util::fmt("%s %s (%s)", a->info.version, a->info.id, a->mod.file.c_str()), [a] { setOn(*a, a->on); });
        m.info("    Status", "", [a] { return i18n::tr(stateText(*a)); });
        if (!a->lastError.empty()) m.info("    Last error", "The latest fault of this addon.", [a] { return a->lastError; });
    }
}
}  // namespace

// H3: is `ped` still `owner`'s? Called from pedammo.cpp's 0.1 s poll to give back the slot of an entry whose ped is
// alive but no longer the owner's (despawned, adopted ped released, or a despawned handle handed out again). nullptr is
// the core (Riot: Finite Ammo), whose peds are the current rioters. Unknown owners get false: clean-up already untracked.
bool pedammoOwned(const void* owner, engine::Handle ped) {
    if (!owner) return world::riotHolds(ped);
    for (const auto& up : g_addons)
        if (up.get() == owner) return ownsPed(*up, ped) || ownsSpawnedPed(*up, ped);
    return false;
}

int settingsMenu() { return g_settingsId; }
int known() { return int(listed().size()); }

int buildMenu() {
    g_pageId = ui::create("Addons", "addons");
    g_settingsId = ui::create("Addon Settings", "addon_settings");
    g_limitsId = ui::create("Addon Limits", "addon_limits");
    ui::get(g_pageId).remember = false;      // each addon's switch is saved by the addon code (settings.ini)
    ui::get(g_settingsId).remember = false;  // saved in settings.ini by the addon code itself
    ui::get(g_limitsId).remember = false;
    ui::get(g_pageId).rebuild = rebuildPage;
    ui::get(g_settingsId).rebuild = rebuildSettings;
    ui::get(g_limitsId).rebuild = rebuildLimits;
    return g_pageId;
}

void readSettings(const util::Ini& ini) {
    g_cfg.enabled = ini.geti("addons_enabled", 1) != 0;
    g_cfg.jobCap = std::min(16, std::max(1, ini.geti("addon_job_cap", 8)));
    g_cfg.faultLimit = std::min(10, std::max(1, ini.geti("addon_fault_limit", 3)));
    g_cfg.faultWindow = std::min(120, std::max(5, ini.geti("addon_fault_window", 30)));
    g_cfg.slowMs = std::min(50, std::max(0, ini.geti("addon_slow_ms", 5)));
    g_cfg.maxItems = std::min(512, std::max(8, ini.geti("addon_max_items", 128)));
    g_cfg.maxPages = std::min(64, std::max(1, ini.geti("addon_max_pages", 32)));
    g_cfg.maxSubs = std::min(128, std::max(1, ini.geti("addon_max_subscriptions", 32)));
    g_cfg.maxEvents = std::min(512, std::max(16, ini.geti("addon_max_events", 64)));
    g_cfg.notifyMs = std::min(5000, std::max(0, ini.geti("addon_notify_ms", 400)));
    g_cfg.logLines = std::min(500, std::max(5, ini.geti("addon_log_lines", 40)));
    g_cfg.maxData = std::min(10000, std::max(100, ini.geti("addon_max_data", 2000)));
    g_cfg.maxSpawns = std::min(512, std::max(1, ini.geti("addon_max_spawns", 64)));
    g_cfg.saveValues = ini.geti("addon_save_values", 1) != 0;
    g_cfg.off.clear();
    const std::string list = ini.get("addon_disabled", "");
    for (size_t i = 0; i < list.size();) {
        size_t j = list.find(',', i);
        if (j == std::string::npos) j = list.size();
        const std::string id = util::trim(list.substr(i, j - i));
        if (!id.empty()) g_cfg.off.push_back(id);
        i = j + 1;
    }
}

void writeSettings(util::Ini& ini) {
    ini.seti("addons_enabled", g_cfg.enabled);
    ini.seti("addon_job_cap", g_cfg.jobCap);
    ini.seti("addon_fault_limit", g_cfg.faultLimit);
    ini.seti("addon_fault_window", g_cfg.faultWindow);
    ini.seti("addon_slow_ms", g_cfg.slowMs);
    ini.seti("addon_max_items", g_cfg.maxItems);
    ini.seti("addon_max_pages", g_cfg.maxPages);
    ini.seti("addon_max_subscriptions", g_cfg.maxSubs);
    ini.seti("addon_max_events", g_cfg.maxEvents);
    ini.seti("addon_notify_ms", g_cfg.notifyMs);
    ini.seti("addon_log_lines", g_cfg.logLines);
    ini.seti("addon_max_data", g_cfg.maxData);
    ini.seti("addon_max_spawns", g_cfg.maxSpawns);
    ini.seti("addon_save_values", g_cfg.saveValues ? 1 : 0);
    std::string list;
    for (const std::string& id : g_cfg.off) list += (list.empty() ? "" : ",") + id;
    ini.set("addon_disabled", list);
}

bool load(const Module& mod) {
    if (g_unloaded) return false;  // Unload Kerosene: nothing new starts
    KeroseneAddonInfoV1 info{};
    info.size = sizeof(info);
    int32_t r = KEROSENE_ERROR;
    guarded(nullptr, "info", [&] { r = mod.info ? mod.info(&info) : KEROSENE_ERROR; });
    info.id[KEROSENE_MAX_ID] = 0;
    info.name[KEROSENE_MAX_LABEL] = 0;
    info.version[32] = 0;
    if (r != KEROSENE_OK || !validId(info.id)) {
        util::log("addon %s: rejected (kerosene_addon_info failed or gave no valid id)", mod.file.c_str());
        return false;
    }
    // Only the major version must match: a newer minor is the same layout with fields added at the end, and an addon
    // that uses them is expected to check KEROSENE_API_HAS (size and offset) first. So a minor-2 addon still loads on
    // a minor-1 host; the fields it does not find read as null and its HAS checks are false.
    if (info.abi_major != KEROSENE_ADDON_ABI_MAJOR || info.abi_minor > KEROSENE_ADDON_ABI_MINOR) {
        util::log("addon %s: rejected (built for addon API %u.%u, this Kerosene has %u.%u)", info.id, info.abi_major, info.abi_minor,
                  KEROSENE_ADDON_ABI_MAJOR, KEROSENE_ADDON_ABI_MINOR);
        return false;
    }
    for (auto& o : g_addons)
        if (notRunningButKnown(*o) && strcmp(o->info.id, info.id) == 0) {  // a faulted or failed one too: switching it on would run both
            util::log("addon %s (%s): rejected, another loaded addon already uses this id", info.id, mod.file.c_str());
            return false;
        }
    snprintf(info.name, sizeof info.name, "%s", clip(info.name, KEROSENE_MAX_LABEL).empty() ? info.id : clip(info.name, KEROSENE_MAX_LABEL).c_str());
    auto a = std::make_unique<Addon>(mod, info);
    fillApi(*a);
    Addon* p = a.get();
    g_addons.push_back(std::move(a));
    g_pageDirty = true;
    if (!g_cfg.enabled || !p->on) {
        p->state = State::Disabled;
        util::log("addon %s %s (%s): found, switched off", p->info.id, p->info.version, mod.file.c_str());
        return true;
    }
    const bool ok = activate(*p, KEROSENE_INIT_FIRST_START);
    if (ok) util::toast("Addon loaded: %s", p->info.name);
    return ok;
}

// Does any running addon want events of this type? (Most spawns and teleports have no listener: nothing is queued.)
static bool wanted(uint32_t type) {
    for (const auto& a : g_addons)
        if (a->state == State::Active)
            for (const Subscription& s : a->subs)
                if (s.type == type) return true;
    return false;
}

static void emit(uint32_t type, const void* data, size_t size) {
    if (!wanted(type)) return;
    if (g_pending.size() >= size_t(g_cfg.maxEvents)) return;  // nobody is listening fast enough: drop rather than grow
    Pending e{type, util::now(), {}};
    if (data) e.data.assign(static_cast<const uint8_t*>(data), static_cast<const uint8_t*>(data) + size);
    g_pending.push_back(std::move(e));
}

void entitySpawned(int kind, uint64_t model, const Entity& e) {
    KeroEntitySpawnedV1 d{};
    d.kind = uint32_t(kind);
    d.model = model;
    d.entity[0] = e.a;
    d.entity[1] = e.b;
    emit(KEROSENE_EVENT_ENTITY_SPAWNED, &d, sizeof d);
}

// The lines an addon adds to the vehicle, ped, scenario or location list (kind 0 to 3): its files, then its add_data calls.
std::vector<std::string> dataLines(int kind) {
    static const wchar_t* const files[4] = {L"vehicles.txt", L"peds.txt", L"scenarios.txt", L"locations.txt"};
    std::vector<std::string> out;
    if (kind < 0 || kind > 3) return out;
    for (const auto& a : g_addons) {
        if (a->state != State::Active) continue;
        std::wstring dir = util::dataDir() + L"addons\\";
        for (const char* c = a->info.id; *c; ++c) dir += wchar_t(*c);
        std::vector<std::string> mine = util::readLines(dir + L"\\" + files[kind]);
        for (const std::string& l : a->data[kind]) mine.push_back(l);
        int n = 0;
        for (const std::string& raw : mine) {
            std::string l = util::trim(raw);
            if (l.empty() || l[0] == '#') continue;
            if (++n > g_cfg.maxData) { util::log("addon %s: more than %d lines of %ls, the rest is ignored", a->info.id, g_cfg.maxData, files[kind]); break; }
            if (kind == 2) { out.push_back(l); continue; }
            std::vector<std::string> p = util::split(l, '|');
            if (kind == 3) {  // id | x | y | z | region | district | category | flags | name | area
                if (p.size() < 9 || util::trim(p[0]).empty()) continue;
                p[0] = std::string(a->info.id) + ":" + util::trim(p[0]);
                p[6] = std::string(a->info.name) + ": " + (util::trim(p[6]).empty() ? "Other" : util::trim(p[6]));
                std::string joined;
                for (size_t i = 0; i < p.size(); ++i) joined += (i ? "|" : "") + p[i];
                out.push_back(joined);
                continue;
            }
            std::string cat = p.size() > 1 ? util::trim(p[0]) : "Other", rest = p.size() > 1 ? p[1] : p[0];
            if (p.size() > 2) rest += "|" + p[2];  // the optional 0xKEY; a 4th column (a vehicle setup) is not taken from addons
            if (cat.empty()) cat = "Other";
            out.push_back(std::string(a->info.name) + ": " + cat + "|" + rest);
        }
    }
    return out;
}

std::vector<std::pair<std::string, std::string>> themeSources() {
    std::vector<std::pair<std::string, std::string>> out;
    for (const auto& a : g_addons)
        if (a->state == State::Active) out.emplace_back(a->info.id, a->info.name);
    return out;
}

void event(uint32_t type) { emit(type, nullptr, 0); }

void teleported(Vector3 at, bool water) {
    KeroTeleportedV1 d{at.x, at.y, at.z, water ? 1u : 0u};
    emit(KEROSENE_EVENT_TELEPORTED, &d, sizeof d);
}

void playerModelChanged(uint64_t from, uint64_t to) {
    KeroModelChangedV1 d{from, to};
    emit(KEROSENE_EVENT_PLAYER_MODEL_CHANGED, &d, sizeof d);
}

namespace {
// Delivered in the order of the Addons page, each addon only what it subscribed to.
void deliver() {
    if (g_pending.empty()) return;
    std::vector<Pending> events;
    events.swap(g_pending);
    const std::vector<Addon*> order = listed();  // once per frame, not once per event
    for (const Pending& p : events) {
        KeroEventV1 ev{sizeof(KeroEventV1), p.type, p.time, p.data.empty() ? nullptr : p.data.data(), uint32_t(p.data.size())};
        for (Addon* a : order) {
            if (a->state != State::Active || a == p.except) continue;
            const std::vector<Subscription> subs = a->subs;  // an addon may unsubscribe from inside its callback
            for (const Subscription& s : subs)
                if (s.type == p.type && a->state == State::Active) guarded(a, "event", [&] { s.fn(s.user, &ev); });
        }
    }
}
}  // namespace

#ifdef _WIN32
// Is the addon's DLL still loaded? (Checked once a second, so a call into freed memory is rare.)
static bool moduleLoaded(const Addon& a) {
    HMODULE h = nullptr;
    return GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                              reinterpret_cast<LPCWSTR>(reinterpret_cast<uintptr_t>(a.mod.init)), &h) &&
           reinterpret_cast<uint64_t>(h) == a.mod.base;
}
#endif

void tick(double now, float dt) {
#ifdef _WIN32
    static double nextLoadedCheck = 0;
    if (now >= nextLoadedCheck) {
        nextLoadedCheck = now + 1.0;
        for (auto& a : g_addons)
            if (notRunningButKnown(*a) && !moduleLoaded(*a)) {
                retire(*a, State::Gone);
                util::log("addon %s: its module was unloaded", a->info.id);
            }
    }
#else
    (void)now;
#endif
    // A ped the game deletes on its own must not hold an addon's world slot until the next spawn. The same
    // prune runs before every cap check; this sweep also covers addons that are idle.
    static double nextWorldPrune = 0;
    if (now >= nextWorldPrune) {
        nextWorldPrune = now + 1.0;
        for (auto& a : g_addons) pruneWorldPeds(*a);
    }
    const bool open = ui::isOpen();
    if (open != g_menuWasOpen) {
        g_menuWasOpen = open;
        emit(open ? KEROSENE_EVENT_MENU_OPENED : KEROSENE_EVENT_MENU_CLOSED, nullptr, 0);
    }
    if (ui::settings.cleanMode != g_cleanWas) {
        g_cleanWas = ui::settings.cleanMode;
        KeroCleanModeV1 d{g_cleanWas ? 1u : 0u};
        emit(KEROSENE_EVENT_CLEAN_MODE_CHANGED, &d, sizeof d);
    }
    deliver();
    for (size_t i = 0; i < g_addons.size(); ++i) {
        Addon& a = *g_addons[i];
        if (a.state == State::Active && !a.restore.empty()) {  // saved values go back to the addon, outside its init
            std::vector<KeroItem> todo;
            todo.swap(a.restore);
            for (KeroItem h : todo) {
                AItem* it = itemOf(a, h);
                if (!it) continue;
                guarded(&a, "restore", [&] {
                    if (it->kind == Kind::Toggle && it->onToggle) it->onToggle(it->user, it->b ? 1 : 0);
                    else if ((it->kind == Kind::Int || it->kind == Kind::List) && it->onInt) it->onInt(it->user, it->i);
                    else if (it->kind == Kind::Float && it->onFloat) it->onFloat(it->user, it->f);
                    else if (it->kind == Kind::Text && it->onString) it->onString(it->user, it->text.c_str());
                });
            }
        }
        if (a.valuesDirty && now - a.valuesAt >= 2.0) flushValues(a);
        if (a.state == State::Active && a.tick) guarded(&a, "tick", [&] { a.tick(a.tickUser, double(dt)); });
        // Menus changed this frame are rebuilt here, never from inside the item that changed them.
        for (int mi : a.dirty)
            if (mi < int(a.menus.size()) && ui::currentMenu() == a.menus[mi].ui) ui::refresh();
        a.dirty.clear();
    }
    if (g_pageDirty && (ui::currentMenu() == g_pageId || ui::currentMenu() == g_settingsId)) ui::refresh();
    g_pageDirty = false;
    if (g_dataDirty) {
        g_dataDirty = false;
        models::load();
        locations::load();
        ui::reloadThemes();
        npc::reloadScenarios();
        ui::refresh();
    }
    // Cleared items go now: the menu that showed them has been rebuilt, and a page further back is rebuilt when it is entered again.
    for (auto& a : g_addons)
        for (AMenu& m : a->menus) m.graveyard.clear();
}

void reap(const std::vector<uint64_t>& present) {
    for (auto& a : g_addons) {
        if (!notRunningButKnown(*a)) continue;
        if (std::find(present.begin(), present.end(), a->mod.base) != present.end()) continue;
        retire(*a, State::Gone);
        util::log("addon %s: its module is gone", a->info.id);
    }
}

void shutdown() {
    for (auto& a : g_addons) {
        if (a->state != State::Active) continue;
        if (a->mod.shutdown) guarded(a.get(), "shutdown", [&] { a->mod.shutdown(); });
        retire(*a, State::Gone);
    }
}

#ifdef _WIN32
void found(HMODULE m, const std::wstring& path) {
    auto init = reinterpret_cast<KeroseneAddonInitFn>(GetProcAddress(m, "kerosene_addon_init"));
    if (!init) return;
    const size_t s = path.find_last_of(L"\\/");
    Module mod;
    mod.file = util::toUtf8(s == std::wstring::npos ? path : path.substr(s + 1));
    mod.info = reinterpret_cast<KeroseneAddonInfoFn>(GetProcAddress(m, "kerosene_addon_info"));
    mod.init = init;
    mod.shutdown = reinterpret_cast<KeroseneAddonShutdownFn>(GetProcAddress(m, "kerosene_addon_shutdown"));
    mod.base = reinterpret_cast<uint64_t>(m);
    if (!mod.info) {
        util::log("addon %s: exports kerosene_addon_init but not kerosene_addon_info, so it is ignored", mod.file.c_str());
        return;
    }
    load(mod);
}
#endif
}  // namespace addons

namespace pedammo {
// The finite-ammo tracker's ownership question (kerosene.h namespace pedammo); the answer lives in addons.cpp.
bool owned(const void* owner, engine::Handle ped) { return addons::pedammoOwned(owner, ped); }
}  // namespace pedammo
