// Kerosene - developer lab: line-of-sight probe, lamps. Lab builds only. See see_probe.h.
//
// Question: the lights probe saw 0 lamp-named objects in every object-pool pass (87..239 objects, none of the 280
// lamp models from objects.txt, at night in a hurricane). Are map streetlights / light props in the game's object
// pool at all? This probe is READ-ONLY: it never moves, spawns, breaks, relights or writes any game state; the only
// natives it calls are the object pool read, entity existence, entity position, the entity's model key and
// HAS_OBJECT_BEEN_BROKEN.
//
//   see lamps dump [RADIUS]   once: scan the whole object pool, log the counts and the first 60 objects within RADIUS
//                             of the player (closest first), write one CSV row per object within RADIUS. RADIUS
//                             default 80 m, clamped 10..200.
//   see lamps on [SECONDS]    repeat that dump (same RADIUS as the last dump, default 80 m) every SECONDS (default 15,
//                             clamped 5..120) until off: walk to a lit street and collect samples without rewriting
//                             lab.run. Each scan is one "run" number in the CSV.
//   see lamps off             stop and log the last summary counts ("see stop" stops it too).
//   see lamps names           no natives: how many entries objects.txt has, how many are in its Lights category and how
//                             many the keyword rule calls lamp-like.
//
// A scan reads the game's object pool through worldGetAll(VH_WORLD_OBJECTS) (SEH-guarded, static buffer of up to
// 4096 handles, snapshot taken at the scan's start) and processes the objects over frames: at most 0.5 ms of object
// work per frame, at least one object per frame, finishing the same scan a frame or more later. A handle whose
// DOES_ENTITY_EXIST is false is skipped before any other native names it. For every existing object with a non-zero
// model key the distance and height difference (object z - player z) are measured from the player's position at the
// scan's start; objects within RADIUS are classified by model name through objects.txt (mods\Kerosene\objects.txt,
// the same parser as the Spooner: category|name|optional 0xKEY, key = util::modelKey(name) = MurmurHash3 lo64 when
// no key column): the maps are key -> name for every listed model and key -> name for the lamp-like subset (a
// lower-case name containing light, lamp, flood, torch, lantern, bulb, neon or beacon, minus the props that only look
// like one: flightcase, lighter, candle, soda, and the objects.txt false positives lightningrod, weldingtorch,
// blowtorch, sign_caution_flood, the same rule as see_lights). GTA VI's names are obfuscated, so "lamp by name" is a
// named assumption from objects.txt. HAS_OBJECT_BEEN_BROKEN(obj, FALSE) is read for each object within RADIUS.
//
// The CSV (mods\Kerosene\lab\see_lamps.csv, see::Csv) has these own columns after the common Sample ones
// (the ped is the locked ped when there is one, else the player ped with see::playerInfo() fields, as in see_lights):
//   run     scan number since the last dump/on command (1, 2, 3... in on mode)
//   kind    dump (one-off) or on (interval scan)
//   index   the object's slot in the worldGetAll buffer (0-based)
//   handle  the object entity handle, %llX:%llX (the two entity cells, as the common ped column)
//   dist    distance to the player, m
//   dz      height difference: object z - player z, m
//   x,y,z   object position, 1 decimal
//   key     the object's 64-bit model key, %016llX
//   name    objects.txt name, "-" when unknown
//   lamp    1 when the name matches the lamp keyword rule, else 0
//   broken  HAS_OBJECT_BEEN_BROKEN(obj, FALSE): 1/0, -1 when the native did not answer
// Rows are sorted by distance (closest first) and capped at 8192 per scan (the 4096 handle buffer caps it first).
#include "see_probe.h"

#ifdef KEROSENE_SEE
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <string>
#include <unordered_map>
#include <vector>

namespace {
constexpr int kObjCap = 4096;             // handles kept from worldGetAll (static buffer below)
constexpr double kFrameCapMs = 0.5;       // object work per frame during a scan
constexpr float kDefaultRadius = 80.f;    // dump radius when none is given, m
constexpr float kMinRadius = 10.f, kMaxRadius = 200.f;
constexpr double kDefaultInterval = 15.0, kMinInterval = 5.0, kMaxInterval = 120.0;  // "on" seconds
constexpr size_t kTopLog = 60;            // closest objects within the radius listed by each scan
constexpr int kCsvCap = 8192;             // rows written to see_lamps.csv per scan
constexpr size_t kMaxNames = 20000;       // objects.txt entries kept (the shipped file has about 4,770)

Entity g_objects[kObjCap];  // worldGetAll's handles of the scan in progress

bool g_on = false;
double g_interval = kDefaultInterval;  // seconds between "on" scans
double g_next = 0;                     // next "on" scan
float g_radius = kDefaultRadius;       // dump radius; "on" repeats the same dump
bool g_dumpPending = false;
bool g_namesPending = false;           // see lamps names: logged from tick() (no natives)
long g_run = 0;                        // scan counter: reset by dump/on, ++ per scan
bool g_grabLogged = false, g_capLogged = false;

bool g_namesLoaded = false;
int g_lightCat = 0;  // objects.txt entries in the Lights category (see lamps names)
std::unordered_map<uint64_t, std::string> g_objNames;  // objects.txt: every listed key -> name
std::unordered_map<uint64_t, std::string> g_lamps;     // the lamp-like subset: key -> name

// Own CSV columns; values written by finishScan() in this exact order.
see::Csv g_csv("lamps", "run,kind,index,handle,dist,dz,x,y,z,key,name,lamp,broken");

struct Rec {
    int index = 0;      // slot in the worldGetAll buffer
    Entity e{};
    uint64_t key = 0;
    engine::Vec3 p{};
    float dist = 0, dz = 0;
    int broken = -1;
    bool lamp = false;
};

struct KeyInfo {
    int pool = 0;  // objects with this key in the whole scanned pool
    int inRadius = 0;  // ...of which within the radius
};

enum class ScanKind { None, Dump, Timed };

struct Scan {
    ScanKind kind = ScanKind::None;
    long run = 0;
    float radius = kDefaultRadius;
    int total = 0;      // worldGetAll return: pool count; -1 failed; may exceed kObjCap
    int at = 0;         // next handle index
    engine::Vec3 pp{};  // player position at the scan's start
    double worstMs = 0; // worst per-frame object-processing time of this scan, ms
    std::vector<Rec> recs;                       // existing objects within the radius
    std::unordered_map<uint64_t, KeyInfo> keys;  // every existing object's model key in the scanned pool
};
Scan g_scan;

struct LastSummary {
    bool have = false;
    long run = 0;
    bool dump = true;
    int pool = 0, scanned = 0, within = 0, distinct = 0, distinctPool = 0, known = 0, lamp = 0, unknown = 0;
    float radius = kDefaultRadius;
};
LastSummary g_last;

bool isHexKey(const std::string& s) { return s.size() > 2 && s[0] == '0' && (s[1] == 'x' || s[1] == 'X'); }

bool isLampName(const std::string& name) {
    static const char* const kNot[] = {"flightcase", "lighter", "candle", "soda", "lightningrod", "weldingtorch",
                                       "blowtorch", "sign_caution_flood"};
    static const char* const kYes[] = {"light", "lamp", "flood", "torch", "lantern", "bulb", "neon", "beacon"};
    const std::string n = util::lower(name);
    for (const char* x : kNot)
        if (n.find(x) != std::string::npos) return false;
    for (const char* x : kYes)
        if (n.find(x) != std::string::npos) return true;
    return false;
}

// objects.txt: "category|name" or "category|name|0xKEY", exactly as the Spooner reads it. Called from tick() once.
void loadNames() {
    g_namesLoaded = true;
    const std::wstring path = util::dataDir() + L"objects.txt";
    if (!util::fileExists(path)) {
        util::log("see: lamps: objects.txt not found: objects cannot be named and no lamp can be classified");
        return;
    }
    int lines = 0;
    for (const std::string& raw : util::readLines(path)) {
        if (g_objNames.size() >= kMaxNames) {
            util::log("see: lamps: objects.txt: stopped at %d names", int(g_objNames.size()));
            break;
        }
        const std::string l = util::trim(raw);
        if (l.empty() || l[0] == '#') continue;
        const std::vector<std::string> f = util::split(l, '|');
        if (f.size() < 2) continue;
        const std::string cat = util::trim(f[0]);
        const std::string name = util::trim(f[1]);
        const std::string hex = f.size() > 2 ? util::trim(f[2]) : std::string();
        const uint64_t key = isHexKey(hex) ? strtoull(hex.c_str() + 2, nullptr, 16) : util::modelKey(name);
        if (name.empty() || !key) continue;
        ++lines;
        if (util::lower(cat) == "lights") ++g_lightCat;
        g_objNames.emplace(key, name);
        if (isLampName(name)) g_lamps.emplace(key, name);
    }
    util::log("see: lamps: objects.txt: %d lines read, %d object names, %d in the Lights category, %d lamp-like by "
              "keyword", lines, int(g_objNames.size()), g_lightCat, int(g_lamps.size()));
}

std::string csvSafe(std::string s) {
    for (char& c : s)
        if (c == ',' || c == '"' || c == '\r' || c == '\n') c = '_';
    return s.empty() ? "-" : s;
}

// SEH-guarded worldGetAll: a fault in the pool walk fails this scan, not the game.
int grabObjects() {
    __try {
        return worldGetAll(VH_WORLD_OBJECTS, g_objects, kObjCap);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}

// HAS_OBJECT_BEEN_BROKEN (natives.h) for an object: -1 when it is gone or the native did not answer.
// p1 FALSE as in the GTA V native's common call; what p1 means in this build is unverified.
int brokenOf(const Entity& e) {
    if (!game::exists(e)) return -1;
    BOOL b = FALSE;
    if (!see::call(0xB633BC1D754048F3ull, "HAS_OBJECT_BEEN_BROKEN", &b, e, BOOL(FALSE))) return -1;
    return b != FALSE ? 1 : 0;
}

// One handle from the object pool. Existence is checked before any other entity native touches it.
void scanObject(const Entity& e, int index) {
    if (!game::exists(e)) return;  // a pooled handle can go stale between worldGetAll and this frame
    const engine::Handle h = toHandle(e);
    const uint64_t key = engine::entity::model(h);
    if (!key) return;  // no model key read: nothing to name or classify
    const engine::Vec3 p = engine::entity::position(h);
    const float d = engine::dist(g_scan.pp, p);
    KeyInfo& ki = g_scan.keys[key];
    ++ki.pool;
    if (d > g_scan.radius) return;
    ++ki.inRadius;
    Rec r;
    r.index = index;
    r.e = e;
    r.key = key;
    r.p = p;
    r.dist = d;
    r.dz = p.z - g_scan.pp.z;
    r.lamp = g_lamps.find(key) != g_lamps.end();
    r.broken = brokenOf(e);
    g_scan.recs.push_back(r);
}

// The common columns' ped and Sample, as in see_lights: the locked ped when there is one, else the player ped with
// see::playerInfo() fields (never see::sample(you)).
Ped rowPedAndSample(see::Sample* s) {
    const Ped lk = see::locked();
    if (toHandle(lk).valid()) {
        *s = see::sample(lk);
        return lk;
    }
    const see::PlayerInfo pi = see::playerInfo();
    *s = see::Sample{};
    s->crouch = pi.crouch;
    s->speed = pi.speed;
    s->weatherPrev = pi.weatherPrev;
    s->weatherNext = pi.weatherNext;
    s->hour = pi.hour;
    s->minute = pi.minute;
    return game::me();  // row handle only, never sampled as a ped
}

void finishScan() {
    Scan& sc = g_scan;
    if (sc.kind == ScanKind::None) {
        sc = Scan{};
        return;
    }
    const bool dump = sc.kind == ScanKind::Dump;
    const char* kindName = dump ? "dump" : "on";
    std::sort(sc.recs.begin(), sc.recs.end(), [](const Rec& a, const Rec& b) { return a.dist < b.dist; });

    // Counts (objects within the radius; distinct keys over the scanned pool and the radius).
    int known = 0, lamp = 0, broken1 = 0, broken0 = 0, brokenNa = 0;
    int distinctNear = 0, lampKeys = 0, unknownKeys = 0;
    for (const Rec& r : sc.recs) {
        const bool isKnown = g_objNames.find(r.key) != g_objNames.end();
        if (isKnown) ++known;
        if (r.lamp) ++lamp;
        if (r.broken > 0) ++broken1;
        else if (r.broken == 0) ++broken0;
        else ++brokenNa;
    }
    for (const auto& kv : sc.keys) {
        if (kv.second.inRadius <= 0) continue;
        ++distinctNear;
        if (g_lamps.find(kv.first) != g_lamps.end()) ++lampKeys;
        if (g_objNames.find(kv.first) == g_objNames.end()) ++unknownKeys;
    }
    const int within = int(sc.recs.size());
    const int unknown = within - known;
    const int distinctPool = int(sc.keys.size());
    // The radius caps the pool at kObjCap handles, so the CSV cap is a safeguard only.
    int csvRows = within;
    if (csvRows > kCsvCap) csvRows = kCsvCap;

    // CSV: one row per object within the radius, closest first. The common ped/Sample is read once for the scan.
    if (csvRows > 0) {
        see::Sample s;
        const Ped ped = rowPedAndSample(&s);
        for (int i = 0; i < csvRows; ++i) {
            const Rec& r = sc.recs[i];
            const auto nm = g_objNames.find(r.key);
            const std::string name = nm != g_objNames.end() ? csvSafe(nm->second) : std::string("-");
            g_csv.row(ped, s,
                      util::fmt("%ld,%s,%d,%llX:%llX,%.2f,%.2f,%.1f,%.1f,%.1f,%016llX,%s,%d,%d", sc.run, kindName,
                                r.index, (unsigned long long)r.e.a, (unsigned long long)r.e.b, double(r.dist),
                                double(r.dz), double(r.p.x), double(r.p.y), double(r.p.z),
                                (unsigned long long)r.key, name.c_str(), r.lamp ? 1 : 0, r.broken));
        }
    }

    util::log("see: lamps: run %ld (%s): pool %d, scanned %d, within %.0f m %d, distinct model keys %d (pool %d; "
              "lamp-like keys %d, unknown keys %d), known names %d, lamp-like %d, unknown-key objects %d, broken "
              "1/0/-1 %d/%d/%d, csv rows %d%s, worst slice %.3f ms",
              sc.run, kindName, sc.total, sc.at, double(sc.radius), within, distinctNear, distinctPool, lampKeys,
              unknownKeys, known, lamp, unknown, broken1, broken0, brokenNa, csvRows,
              within > csvRows ? " (capped)" : "", sc.worstMs);

    // The first kTopLog objects in the radius, closest first.
    const int top = std::min(within, int(kTopLog));
    for (int i = 0; i < top; ++i) {
        const Rec& r = sc.recs[i];
        const auto nm = g_objNames.find(r.key);
        const std::string name = nm != g_objNames.end() ? nm->second : std::string("-");
        util::log("see: lamps: #%d d=%.1fm dz=%+.1fm key=%016llX name=%s lamp=%d broken=%d %.1f,%.1f,%.1f", i + 1,
                  double(r.dist), double(r.dz), (unsigned long long)r.key, name.c_str(), r.lamp ? 1 : 0, r.broken,
                  double(r.p.x), double(r.p.y), double(r.p.z));
    }
    if (within > top) util::log("see: lamps: %d more objects within %.0f m not listed here", within - top, double(sc.radius));

    g_last.have = true;
    g_last.run = sc.run;
    g_last.dump = dump;
    g_last.pool = sc.total;
    g_last.scanned = sc.at;
    g_last.within = within;
    g_last.distinct = distinctNear;
    g_last.distinctPool = distinctPool;
    g_last.known = known;
    g_last.lamp = lamp;
    g_last.unknown = unknown;
    g_last.radius = sc.radius;
    g_scan = Scan{};
    g_csv.flush();
}

void startScan(ScanKind kind, double now) {
    g_scan = Scan{};
    g_scan.kind = kind;
    g_scan.run = ++g_run;
    g_scan.radius = g_radius;
    g_scan.pp = engine::entity::position(toHandle(game::me()));
    if (kind == ScanKind::Timed) g_next = now + g_interval;  // the next scan is due one interval after this start
    util::log("see: lamps: run %ld (%s): object pool within %.0f m of the player at %.1f,%.1f,%.1f", g_scan.run,
              kind == ScanKind::Dump ? "dump" : "on", double(g_scan.radius), double(g_scan.pp.x), double(g_scan.pp.y),
              double(g_scan.pp.z));
    g_scan.total = grabObjects();
    if (g_scan.total < 0) {
        if (!g_grabLogged) {
            g_grabLogged = true;
            util::log("see: lamps: worldGetAll(VH_WORLD_OBJECTS) failed (%d): this build has no object pool to read",
                      g_scan.total);
        }
        finishScan();  // still logs the summary (pool -1, no objects)
        return;
    }
    if (g_scan.total > kObjCap && !g_capLogged) {
        g_capLogged = true;
        util::log("see: lamps: object pool %d is larger than the buffer %d: only the first %d are scanned", g_scan.total,
                  kObjCap, kObjCap);
    }
    if (g_scan.total == 0) finishScan();
}

// Object work for this frame: under kFrameCapMs, at least one object, until the pool snapshot is done.
void slice() {
    const double t0 = util::now();
    const int end = std::min(g_scan.total, kObjCap);
    while (g_scan.at < end) {
        const int index = g_scan.at++;
        scanObject(g_objects[index], index);
        if ((util::now() - t0) * 1000.0 >= kFrameCapMs) break;
    }
    const double ms = (util::now() - t0) * 1000.0;
    if (ms > g_scan.worstMs) g_scan.worstMs = ms;
    if (g_scan.at >= end) finishScan();
}

void summary() {
    if (!g_last.have) {
        util::log("see: lamps: off: no scan completed yet");
        return;
    }
    util::log("see: lamps: off: last scan run %ld (%s): pool %d, scanned %d, within %.0f m %d, distinct model keys %d "
              "(pool %d), known names %d, lamp-like %d, unknown-key objects %d",
              g_last.run, g_last.dump ? "dump" : "on", g_last.pool, g_last.scanned, double(g_last.radius), g_last.within,
              g_last.distinct, g_last.distinctPool, g_last.known, g_last.lamp, g_last.unknown);
}

bool active() { return g_on || g_dumpPending || g_scan.kind != ScanKind::None; }

void stop() {
    const bool wasActive = active();
    g_on = false;
    g_dumpPending = false;
    g_scan = Scan{};  // a dump is read-only, nothing to restore
    if (!wasActive) return;
    summary();
    g_csv.flush();
}

void tick(double now) {
    if (g_namesPending) {  // see lamps names: no natives
        g_namesPending = false;
        if (!g_namesLoaded) loadNames();
        util::log("see: lamps: names: objects.txt: %d entries, %d in the Lights category, %d lamp-like by keyword",
                  int(g_objNames.size()), g_lightCat, int(g_lamps.size()));
    }
    if (!active()) return;  // idle: back at once
    if (!g_namesLoaded) loadNames();
    if (g_scan.kind == ScanKind::None) {
        if (g_dumpPending) {
            if (!see::playerReady()) return;  // try again when you are back on your feet
            g_dumpPending = false;
            startScan(ScanKind::Dump, now);
        } else if (g_on && now >= g_next) {
            if (!see::playerReady()) {
                g_next = now + 0.5;
                return;
            }
            startScan(ScanKind::Timed, now);
        } else {
            return;
        }
    }
    if (g_scan.kind == ScanKind::None) return;  // the scan finished inside startScan (failed or empty pool)
    if (!see::playerReady()) {                  // died or lost the player mid-scan: drop it, no rows
        util::log("see: lamps: run %ld scan dropped: player not ready", g_scan.run);
        g_scan = Scan{};
        if (g_on) g_next = now + 0.5;
        return;
    }
    slice();
}

void command(const see::Args& args) {
    const std::string sub = args.empty() ? std::string() : util::lower(args[0]);
    if (sub == "off") {
        const bool wasActive = active();
        stop();
        if (!wasActive) summary();  // "off" always answers with the last summary counts
        return;
    }
    if (sub == "dump") {
        g_radius = kDefaultRadius;
        if (args.size() > 1) {
            const double v = strtod(args[1].c_str(), nullptr);
            if (v > 0) g_radius = float(std::min(double(kMaxRadius), std::max(double(kMinRadius), v)));
        }
        g_run = 0;  // a fresh run: the next scan is run 1
        g_scan = Scan{};  // a fresh dump: a scan of an earlier run does not carry over
        g_dumpPending = true;  // tick() runs it
        return;
    }
    if (sub == "names") {
        g_namesPending = true;  // tick() logs it
        return;
    }
    if (sub != "on") {
        util::log("see: lamps: use dump [RADIUS] | on [SECONDS] | off | names");
        return;
    }
    double sec = kDefaultInterval;
    if (args.size() > 1) {
        const double v = strtod(args[1].c_str(), nullptr);
        if (v > 0) sec = v;
    }
    g_interval = std::min(kMaxInterval, std::max(kMinInterval, sec));
    g_run = 0;
    g_dumpPending = false;
    g_scan = Scan{};  // a fresh run: a scan of an earlier run does not carry over
    g_on = true;
    g_next = 0;  // first scan on the next tick
    util::log("see: lamps: on every %.1f s: object pool dump within %.0f m (the radius of the last dump, default %.0f)",
              g_interval, double(g_radius), double(kDefaultRadius));
}

const see::Module kModule{"lamps", "see lamps dump [RADIUS] | see lamps on [SECONDS] | see lamps off | see lamps names",
                          command, tick, stop};
}  // namespace
#endif
