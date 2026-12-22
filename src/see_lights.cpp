// Kerosene - developer lab: line-of-sight probe, lights. Lab builds only. See see_probe.h.
//
// Question: is lighting already in the world as entities the game tracks (map streetlights in the object pool,
// vehicle headlights on the vehicles), so an addon that makes visibility depend on light can read entities instead
// of screen pixels? The probe is READ-ONLY: it never moves, spawns, breaks or relights anything.
//
//   see lights on [SECONDS]   sample every SECONDS (default 2, 1..30)
//   see lights off            stop and log the summary (samples, average pool size, lamp-within-15 m share, worst ms)
//   see lights dump           once: the 30 nearest objects and 10 nearest vehicles, unknown model keys within 150 m,
//                             and what ViceHook's gameFieldInfo says about four plausible vehicle light fields
//
// A sample reads the game's object pool through worldGetAll(VH_WORLD_OBJECTS) (SEH-guarded, static buffer of up to
// 4096 handles) and processes the objects over frames: at most 0.5 ms of object work per frame, at least one object
// per frame. A handle whose DOES_ENTITY_EXIST is false is skipped before any other native names it. Objects are
// classified by model name through objects.txt (mods\Kerosene\objects.txt, the same parser as the Spooner): the
// maps are key -> name for every listed model (for the dump) and key -> name for the lamp-like subset (a lower-case
// name containing light, lamp, flood, torch, lantern, bulb, neon or beacon, minus the props that only look like one:
// flightcase, lighter, candle, soda, and the objects.txt false positives lightningrod, weldingtorch, blowtorch,
// sign_caution_flood). GTA VI's names are obfuscated, so "lamp by name" is a named assumption from objects.txt.
// A dump also logs the raw 0x key of every object model not in objects.txt within 150 m of the player.
//
// The CSV (mods\Kerosene\lab\see_lights.csv, see::Csv) has these own columns after the common Sample ones
// (seeingRange is the common column: the locked ped's seeing range from see::sample, -1 when no ped is locked):
//   pool             worldGetAll(VH_WORLD_OBJECTS) count (-1: failed)
//   scanned          objects processed (<= 4096; less than pool when the pool is larger)
//   lamps15/50/150   lamp-named objects within 15 / 50 / 150 m of the player's position at the sample's start
//   nearestLamp      nearest lamp-named object's name, "-" when none is in the pool
//   nearestLampDist  its distance to the player, m (-1 without one)
//   nearestLampDz    its height difference: object z - player z, m (0 without one)
//   nearestLampBroken  HAS_OBJECT_BEEN_BROKEN(nearest lamp, FALSE): 1/0, -1 when the native did not answer
//   veh80            vehicles within 80 m
//   vehDriven        those whose driver seat (GET_PED_IN_VEHICLE_SEAT, seat -1) holds an existing entity
//   vehCone          those within 80 m with the player inside their forward cone (horizontal half-angle 30 deg)
//   vehDrivenCone    those that are both driven and have the player in that cone
//   interior         GET_INTERIOR_FROM_ENTITY(player), -1 when the native did not answer
//   night            hour >= 21 or < 6 (the see_weather assumption)
// A sample with no locked ped still writes a row: it passes game::me() as the ped handle only, with the Sample
// fields filled from see::playerInfo() (clock, weather, crouch, speed), never see::sample(you).
//
// The player's position is captured once at the sample's start; every object distance in the sample is measured
// from it. "Off" and "see stop" also drop a pending or partial dump (a dump is read-only, nothing to restore).
#include "see_probe.h"

#ifdef KEROSENE_SEE
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <string>
#include <unordered_map>
#include <vector>

namespace {
constexpr int kObjCap = 4096;           // handles kept from worldGetAll (static buffer below)
constexpr double kFrameCapMs = 0.5;     // object work per frame during a scan
constexpr float kLampNear = 15.f, kLampMid = 50.f, kLampFar = 150.f;
constexpr float kVehRadius = 80.f;
constexpr int kMaxVeh = 96;             // nearbyVehicles cap; bounds the dump's vehicle walk
constexpr float kConeCos = 0.8660254f;  // cos 30 deg: the forward cone's horizontal half-angle
constexpr size_t kTopObjects = 30;      // nearest objects listed by dump
constexpr size_t kTopVehicles = 10;     // nearest vehicles listed by dump
constexpr size_t kMaxNames = 20000;     // objects.txt entries kept (the shipped file has about 4,770)
constexpr size_t kMaxUnknown = 64;      // distinct unknown model keys logged by dump

Entity g_objects[kObjCap];  // worldGetAll's handles of the scan in progress

bool g_on = false;
double g_interval = 2.0;   // seconds between samples
double g_next = 0;         // next sample
bool g_dumpPending = false;

long g_samples = 0;        // completed sample scans (summary)
long g_lamp15Samples = 0;  // ...of which saw a lamp within 15 m
long g_poolN = 0;          // samples that got a pool count
double g_poolSum = 0;
double g_worstMs = 0;      // worst per-frame object-processing time of any scan, ms
bool g_grabLogged = false, g_capLogged = false, g_fieldsLogged = false;
bool g_saidFirst = false, g_saidLamp = false;

bool g_namesLoaded = false;
std::unordered_map<uint64_t, std::string> g_objNames;  // objects.txt: every listed key -> name (dump)
std::unordered_map<uint64_t, std::string> g_lamps;     // the lamp-like subset: key -> name

// Own CSV columns; values written by finishSample() in this exact order.
see::Csv g_csv("lights", "pool,scanned,lamps15,lamps50,lamps150,nearestLamp,nearestLampDist,nearestLampDz,"
                         "nearestLampBroken,veh80,vehDriven,vehCone,vehDrivenCone,interior,night");

struct Unk { float minDist = 0; int n = 0; };
std::unordered_map<uint64_t, Unk> g_unknown;  // dump: unknown model keys within kLampFar

struct DumpObj { Entity e{}; uint64_t key = 0; float dist = 0, dz = 0; bool lamp = false; };

enum class ScanKind { None, Sample, Dump };

struct Scan {
    ScanKind kind = ScanKind::None;
    int total = 0;      // worldGetAll return: pool count; -1 failed; may exceed kObjCap
    int at = 0;         // next handle index
    engine::Vec3 pp{};  // player position at the scan's start
    // sample
    int lamps15 = 0, lamps50 = 0, lamps150 = 0;
    bool haveLamp = false;
    uint64_t lampKey = 0;
    Entity lampEnt{};
    float lampDist = 0, lampDz = 0;
    std::string lampName;
    // dump
    DumpObj top[kTopObjects];
    int topN = 0;
    int lampsInPool = 0;  // lamp-named objects among those scanned
    int unknownNear = 0;  // objects without a name within kLampFar
};
Scan g_scan;

struct VehStats { int total = 0, driven = 0, cone = 0, drivenCone = 0; };

bool nightOf(int hour) { return hour >= 21 || hour < 6; }  // the see_weather assumption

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
        util::log("see: lights: objects.txt not found: objects cannot be named and no lamp can be classified");
        return;
    }
    int lines = 0;
    for (const std::string& raw : util::readLines(path)) {
        if (g_objNames.size() >= kMaxNames) {
            util::log("see: lights: objects.txt: stopped at %d names", int(g_objNames.size()));
            break;
        }
        const std::string l = util::trim(raw);
        if (l.empty() || l[0] == '#') continue;
        const std::vector<std::string> f = util::split(l, '|');
        if (f.size() < 2) continue;
        const std::string name = util::trim(f[1]);
        const std::string hex = f.size() > 2 ? util::trim(f[2]) : std::string();
        const uint64_t key = isHexKey(hex) ? strtoull(hex.c_str() + 2, nullptr, 16) : util::modelKey(name);
        if (name.empty() || !key) continue;
        ++lines;
        g_objNames.emplace(key, name);
        if (isLampName(name)) g_lamps.emplace(key, name);
    }
    util::log("see: lights: objects.txt: %d lines read, %d object names, %d lamp names", lines,
              int(g_objNames.size()), int(g_lamps.size()));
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

// SEH-guarded gameFieldInfo (only read: nothing calls gameFieldSet or gameFieldGet).
int fieldInfo(const char* name, char* out, int cap) {
    __try {
        return gameFieldInfo(name, out, cap);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -2;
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

// GET_INTERIOR_FROM_ENTITY (natives.h) for the player; -1 when it did not answer.
int interiorOf() {
    const Ped me = game::me();
    if (!game::exists(me)) return -1;
    int id = -1;
    if (!see::call(0xA89B909E4BE89767ull, "GET_INTERIOR_FROM_ENTITY", &id, me)) return -1;
    return id;
}

// Vehicles within 80 m of `pp`: count, driven (driver seat in GET_PED_IN_VEHICLE_SEAT, seat -1, holds a ped),
// and with `pp` inside the vehicle's forward cone (horizontal, half-angle 30 deg, GET_ENTITY_FORWARD_VECTOR).
VehStats probeVehicles(const engine::Vec3& pp) {
    VehStats st;
    const std::vector<engine::Handle> vs = engine::world::nearbyVehicles(kVehRadius, kMaxVeh);
    for (const engine::Handle& h : vs) {
        const Entity v = toEntity(h);
        if (!game::exists(v)) continue;
        const engine::Vec3 vp = engine::entity::position(h);
        if (engine::dist(pp, vp) > kVehRadius) continue;
        ++st.total;
        Entity drv{};
        const bool driven = see::call(0x8F49AC9944BF22DDull, "GET_PED_IN_VEHICLE_SEAT", &drv, v, -1) && game::exists(drv);
        if (driven) ++st.driven;
        Vector3 fwd{};
        if (!see::call(0xA44F6468DBED263Full, "GET_ENTITY_FORWARD_VECTOR", &fwd, v)) continue;
        const float fl = std::sqrt(fwd.x * fwd.x + fwd.y * fwd.y);
        const float dx = pp.x - vp.x, dy = pp.y - vp.y;
        const float dl = std::sqrt(dx * dx + dy * dy);
        if (fl < 1e-4f || dl < 1e-4f) continue;
        if ((fwd.x * dx + fwd.y * dy) / (fl * dl) < kConeCos) continue;
        ++st.cone;
        if (driven) ++st.drivenCone;
    }
    return st;
}

void topAdd(const DumpObj& o) {
    if (g_scan.topN < int(kTopObjects)) {
        g_scan.top[g_scan.topN++] = o;
        return;
    }
    int worst = 0;
    for (int i = 1; i < int(kTopObjects); ++i)
        if (g_scan.top[i].dist > g_scan.top[worst].dist) worst = i;
    if (o.dist < g_scan.top[worst].dist) g_scan.top[worst] = o;
}

// One handle from the object pool. Existence is checked before any other entity native touches it.
void scanObject(const Entity& e) {
    if (!game::exists(e)) return;  // a pooled handle can go stale between worldGetAll and this frame
    const engine::Handle h = toHandle(e);
    const uint64_t key = engine::entity::model(h);
    if (!key) return;
    if (g_scan.kind == ScanKind::Sample) {
        const auto it = g_lamps.find(key);
        if (it == g_lamps.end()) return;  // only lamps need a position or a distance
        const engine::Vec3 p = engine::entity::position(h);
        const float d = engine::dist(g_scan.pp, p);
        if (d <= kLampNear) ++g_scan.lamps15;
        if (d <= kLampMid) ++g_scan.lamps50;
        if (d <= kLampFar) ++g_scan.lamps150;
        if (!g_scan.haveLamp || d < g_scan.lampDist) {
            g_scan.haveLamp = true;
            g_scan.lampDist = d;
            g_scan.lampDz = p.z - g_scan.pp.z;
            g_scan.lampKey = key;
            g_scan.lampEnt = e;
            g_scan.lampName = it->second;
        }
        return;
    }
    // Dump: every existing object is measured to rank the nearest 30.
    const engine::Vec3 p = engine::entity::position(h);
    const float d = engine::dist(g_scan.pp, p);
    const auto nm = g_objNames.find(key);
    const bool known = nm != g_objNames.end();
    const bool lamp = known && g_lamps.find(key) != g_lamps.end();
    if (lamp) ++g_scan.lampsInPool;
    if (!known && d <= kLampFar) {
        ++g_scan.unknownNear;
        const auto u = g_unknown.find(key);
        if (u != g_unknown.end()) {
            ++u->second.n;
            if (d < u->second.minDist) u->second.minDist = d;
        } else if (g_unknown.size() < kMaxUnknown) {
            g_unknown[key] = Unk{d, 1};
        }
    }
    DumpObj o;
    o.e = e;
    o.key = key;
    o.dist = d;
    o.dz = p.z - g_scan.pp.z;
    o.lamp = lamp;
    topAdd(o);
}

void finishSample() {
    Scan& sc = g_scan;
    const int total = sc.total;
    const int scanned = sc.at;
    const int broken = sc.haveLamp ? brokenOf(sc.lampEnt) : -1;
    const std::string lampName = sc.haveLamp ? csvSafe(sc.lampName) : std::string("-");
    const float lampDist = sc.haveLamp ? sc.lampDist : -1.f;
    const float lampDz = sc.haveLamp ? sc.lampDz : 0.f;
    const VehStats veh = probeVehicles(sc.pp);
    const int interior = interiorOf();
    const Ped lk = see::locked();
    Ped rowPed{};
    see::Sample s;
    int locked = 0;
    if (toHandle(lk).valid()) {
        rowPed = lk;
        s = see::sample(lk);  // its seeingRange is the common seeingRange column
        locked = 1;
    } else {
        rowPed = game::me();  // row handle only, never sampled as a ped
        const see::PlayerInfo pi = see::playerInfo();
        s = see::Sample{};
        s.crouch = pi.crouch;
        s.speed = pi.speed;
        s.weatherPrev = pi.weatherPrev;
        s.weatherNext = pi.weatherNext;
        s.hour = pi.hour;
        s.minute = pi.minute;
    }
    const int night = nightOf(s.hour) ? 1 : 0;
    g_csv.row(rowPed, s,
              util::fmt("%d,%d,%d,%d,%d,%s,%.2f,%.2f,%d,%d,%d,%d,%d,%d,%d", total, scanned, sc.lamps15, sc.lamps50,
                        sc.lamps150, lampName.c_str(), double(lampDist), double(lampDz), broken, veh.total,
                        veh.driven, veh.cone, veh.drivenCone, interior, night));
    ++g_samples;
    if (total >= 0) {
        g_poolSum += total;
        ++g_poolN;
    }
    if (sc.lamps15 > 0) ++g_lamp15Samples;
    if (!g_saidFirst) {
        g_saidFirst = true;
        util::log("see: lights: first sample: pool %d, scanned %d, lamps 15/50/150 %d/%d/%d, nearest %s %.1f m "
                  "(dz %+.1f m, broken %d), veh80 %d driven %d cone %d/%d, interior %d, night %d, locked %d",
                  total, scanned, sc.lamps15, sc.lamps50, sc.lamps150, lampName.c_str(), double(lampDist),
                  double(lampDz), broken, veh.total, veh.driven, veh.cone, veh.drivenCone, interior, night, locked);
    }
    if (sc.haveLamp && !g_saidLamp) {
        g_saidLamp = true;
        util::log("see: lights: first lamp in the pool: %s at %.1f m (object 0x%016llX), dz %+.1f m, broken %d",
                  lampName.c_str(), double(sc.lampDist), (unsigned long long)sc.lampKey, double(sc.lampDz), broken);
    }
    g_scan = Scan{};
}

void finishDump() {
    Scan& sc = g_scan;
    util::log("see: lights: dump: pool %d, scanned %d, lamp-named objects %d", sc.total, sc.at, sc.lampsInPool);
    std::sort(sc.top, sc.top + sc.topN, [](const DumpObj& a, const DumpObj& b) { return a.dist < b.dist; });
    for (int i = 0; i < sc.topN; ++i) {
        const DumpObj& o = sc.top[i];
        const auto nm = g_objNames.find(o.key);
        const std::string label = nm != g_objNames.end() ? nm->second : util::fmt("0x%016llX", (unsigned long long)o.key);
        util::log("see: lights: dump obj %2d: %-40s dist %6.2f m dz %+6.2f m broken %d%s", i + 1, label.c_str(),
                  double(o.dist), double(o.dz), brokenOf(o.e), o.lamp ? " [lamp]" : "");
    }
    util::log("see: lights: dump objects: %d shown (nearest of pool %d), %d within %.0f m have no name in objects.txt",
              sc.topN, sc.total, sc.unknownNear, double(kLampFar));
    for (const auto& kv : g_unknown)
        util::log("see: lights: dump unknown model 0x%016llX: nearest %.2f m, %d objects within %.0f m",
                  (unsigned long long)kv.first, double(kv.second.minDist), kv.second.n, double(kLampFar));
    if (g_unknown.size() >= kMaxUnknown)
        util::log("see: lights: dump unknown models: key list capped at %d", int(kMaxUnknown));
    // 10 nearest vehicles within 80 m (engine::world::nearbyVehicles: nearest first)
    const std::vector<engine::Handle> vs = engine::world::nearbyVehicles(kVehRadius, kMaxVeh);
    int shown = 0;
    for (const engine::Handle& h : vs) {
        if (shown >= int(kTopVehicles)) break;
        const Entity v = toEntity(h);
        if (!game::exists(v)) continue;
        const engine::Vec3 vp = engine::entity::position(h);
        const float d = engine::dist(sc.pp, vp);
        if (d > kVehRadius) continue;
        const uint64_t key = engine::entity::model(h);
        const models::Model* m = models::find(models::VEHICLES, key);
        const std::string label = m ? m->name : util::fmt("0x%016llX", (unsigned long long)key);
        Entity drv{};
        const bool driven = see::call(0x8F49AC9944BF22DDull, "GET_PED_IN_VEHICLE_SEAT", &drv, v, -1) && game::exists(drv);
        util::log("see: lights: dump veh %2d: %-28s dist %6.2f m driven %d", shown + 1, label.c_str(), double(d),
                  driven ? 1 : 0);
        ++shown;
    }
    util::log("see: lights: dump vehicles: %d shown of %d within %.0f m (cap %d)", shown, int(vs.size()),
              double(kVehRadius), kMaxVeh);
    // ViceHook gameFieldInfo once per session: what these four names are in this build (read-only; no field is set)
    if (!g_fieldsLogged) {
        g_fieldsLogged = true;
        static const char* const kFields[] = {"vehicle.lights", "vehicle.headlights", "vehicle.light_multiplier",
                                              "vehicle.engine_on"};
        for (const char* f : kFields) {
            char out[512] = {};
            const int r = fieldInfo(f, out, int(sizeof(out)));
            util::log("see: lights: gameFieldInfo(%s) = %d: %s", f, r, out[0] ? out : "(no answer text)");
        }
    }
    g_scan = Scan{};
    g_unknown.clear();
}

void finishScan() {
    if (g_scan.kind == ScanKind::Sample)
        finishSample();
    else if (g_scan.kind == ScanKind::Dump)
        finishDump();
    else
        g_scan = Scan{};
}

void startScan(ScanKind kind, double now) {
    g_scan = Scan{};
    g_scan.kind = kind;
    g_scan.pp = engine::entity::position(toHandle(game::me()));
    if (kind == ScanKind::Sample) g_next = now + g_interval;  // the next sample is due one interval after this start
    else g_unknown.clear();
    g_scan.total = grabObjects();
    if (g_scan.total < 0) {
        if (!g_grabLogged) {
            g_grabLogged = true;
            util::log("see: lights: worldGetAll(VH_WORLD_OBJECTS) failed (%d): this build has no object pool to read",
                      g_scan.total);
        }
        finishScan();  // sample: still writes a row (pool -1, vehicles, cone, interior, night); dump: still logs
        return;
    }
    if (g_scan.total > kObjCap && !g_capLogged) {
        g_capLogged = true;
        util::log("see: lights: object pool %d is larger than the buffer %d: only the first %d are scanned", g_scan.total,
                  kObjCap, kObjCap);
    }
    if (g_scan.total == 0) finishScan();
}

// Object work for this frame: under kFrameCapMs, at least one object, until the pool snapshot is done.
void slice() {
    const double t0 = util::now();
    const int end = std::min(g_scan.total, kObjCap);
    while (g_scan.at < end) {
        const Entity e = g_objects[g_scan.at++];
        scanObject(e);
        if ((util::now() - t0) * 1000.0 >= kFrameCapMs) break;
    }
    const double ms = (util::now() - t0) * 1000.0;
    if (ms > g_worstMs) g_worstMs = ms;
    if (g_scan.at >= end) finishScan();
}

void summary() {
    const double avgPool = g_poolN ? g_poolSum / double(g_poolN) : 0.0;
    const double share15 = g_samples ? 100.0 * double(g_lamp15Samples) / double(g_samples) : 0.0;
    util::log("see: lights: off: samples %ld, avg pool %.1f, lamp within 15 m in %ld/%ld samples (%.1f%%), "
              "worst processing %.3f ms (cap %.1f ms per frame)",
              g_samples, avgPool, g_lamp15Samples, g_samples, share15, g_worstMs, kFrameCapMs);
}

void stop() {
    const bool wasOn = g_on || g_scan.kind == ScanKind::Sample;
    g_on = false;
    g_dumpPending = false;
    g_scan = Scan{};
    g_unknown.clear();
    if (!wasOn) return;
    summary();
    g_csv.flush();
}

void tick(double now) {
    const bool busy = g_on || g_dumpPending || g_scan.kind != ScanKind::None;
    if (!busy) return;  // idle: back at once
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
            startScan(ScanKind::Sample, now);
        } else {
            return;
        }
    }
    if (g_scan.kind == ScanKind::None) return;  // the scan finished inside startScan (failed or empty pool)
    if (!see::playerReady()) {                  // died or lost the player mid-scan: drop it, no row
        util::log("see: lights: %s scan dropped: player not ready", g_scan.kind == ScanKind::Sample ? "sample" : "dump");
        g_scan = Scan{};
        if (g_on) g_next = now + 0.5;
        return;
    }
    slice();
}

void command(const see::Args& args) {
    const std::string sub = args.empty() ? std::string() : util::lower(args[0]);
    if (sub == "off") {
        stop();
        return;
    }
    if (sub == "dump") {
        g_dumpPending = true;  // tick() runs it
        return;
    }
    if (sub != "on") {
        util::log("see: lights: use on [SECONDS] | off | dump");
        return;
    }
    double sec = 2.0;
    if (args.size() > 1) {
        const double v = strtod(args[1].c_str(), nullptr);
        if (v > 0) sec = v;
    }
    g_interval = std::min(30.0, std::max(1.0, sec));
    g_samples = 0;
    g_lamp15Samples = 0;
    g_poolSum = 0;
    g_poolN = 0;
    g_worstMs = 0;
    g_saidFirst = false;
    g_saidLamp = false;
    g_scan = Scan{};  // a fresh run: a scan of an earlier run does not carry over
    g_on = true;
    g_next = 0;       // first sample on the next tick
    util::log("see: lights: on every %.1f s: object pool, lamps, vehicles, forward cone, interior, night", g_interval);
}

const see::Module kModule{"lights", "see lights on [SECONDS] | see lights off | see lights dump", command, tick, stop};
}  // namespace
#endif
