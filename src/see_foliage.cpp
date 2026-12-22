// Kerosene - developer lab: which collision-flag bits of a shape test see foliage, glass and fences (see_probe.h). Lab builds only.
//
// Read-only: nothing about any ped, the player or the world is changed.
//
// A sweep is one segment tested with flags -1 (all) and each single bit 0..15, plus the all-flags ray with options 0 and 4
// (all-flags with options 7 is the flags -1 ray). GTA V's bit meanings (1 world, 2 vehicles, 4/8 peds, 16 objects, 256
// foliage...) are only a hypothesis for GTA VI, so the rows name columns by numeric bit, never by meaning. Existing code
// uses only flags -1, 1, 2 and 7 (sandbox.cpp, spooner.cpp, weapons.cpp, engine_vicehook.cpp); bits 0..15 cover those.
//
// Commands (the words after "see foliage"):
//   on [SECONDS]      ped sweeps every SECONDS (default 1.0, 0.5..10): see::locked() to you, ignoring the ped
//   once              one ped sweep now
//   aim [SECONDS]     camera sweeps every 1 s for SECONDS (default 10, max 120), ignoring you: look at a bush/window/fence
//   off               stop, and log per-variant hit / clear / no-answer totals
//
// A sweep is spread over frames, at most 6 rays a frame. Its endpoints and the see::Sample are captured once at the
// start, so every ray in the sweep uses the same segment. A sweep is dropped when the ped goes away or you die.
#include "see_probe.h"

#ifdef KEROSENE_SEE
namespace {
constexpr float kPedZ = 0.7f;        // origin is believed to be mid-body: the ped end of a ped sweep
constexpr float kPlayerZ = 0.35f;    // the player end of a ped sweep
constexpr float kAimRange = 60.f;    // m along the gameplay camera for an aim sweep
constexpr int kRaysPerFrame = 6;
constexpr int kBits = 16;            // single bits 0..kBits-1
constexpr int kVariants = 1 + kBits + 2;  // all-flags, each bit, then all-flags with options 0 and 4
constexpr double kAimPeriod = 1.0;
constexpr double kAimDefault = 10.0, kAimMax = 120.0;
constexpr double kPedDefault = 1.0, kPedMin = 0.5, kPedMax = 10.0;

struct Variant {
    int flags;
    int options;
    const char* name;  // CSV / log label, by numeric bit only
};
// The bit labels stay in a table: util::fmt returns a temporary, a Variant must not point into one.
const char* bitName(int bit) {
    static const char* names[16] = {"b0", "b1", "b2", "b3", "b4", "b5", "b6", "b7",
                                    "b8", "b9", "b10", "b11", "b12", "b13", "b14", "b15"};
    return names[bit];
}
Variant varOf(int i) {
    if (i == 0) return {-1, 7, "all"};
    if (i <= kBits) return {1 << (i - 1), 7, bitName(i - 1)};
    return {-1, i == kBits + 1 ? 0 : 4, i == kBits + 1 ? "all_o0" : "all_o4"};
}

bool g_on = false;            // ped sweeps are due to run
bool g_aiming = false;        // aim sweeps run until g_aimUntil
double g_period = kPedDefault;
double g_next = 0;            // next ped sweep start
double g_aimUntil = 0;        // aim sweeps run while now <= this
double g_aimNext = 0;         // next aim sweep start

struct Sweep {
    bool active = false;
    bool aim = false;
    engine::Vec3 from, to;
    Entity ignore;
    Ped ped;                  // the subject ped (aim: game::me(), see below)
    see::Sample sample;
    int next = 0;             // next variant index to fire
    see::Ray rays[kVariants];
};
Sweep g_sweep;

struct Tally { int hit = 0, clear = 0, none = 0; };
Tally g_tally[kVariants];
int g_sweeps = 0;

see::Csv g_csv("foliage",
               "kind,"
               "all,all_d,all_m,"
               "b0,b0_d,b0_m,b1,b1_d,b1_m,b2,b2_d,b2_m,b3,b3_d,b3_m,"
               "b4,b4_d,b4_m,b5,b5_d,b5_m,b6,b6_d,b6_m,b7,b7_d,b7_m,"
               "b8,b8_d,b8_m,b9,b9_d,b9_m,b10,b10_d,b10_m,b11,b11_d,b11_m,"
               "b12,b12_d,b12_m,b13,b13_d,b13_m,b14,b14_d,b14_m,b15,b15_d,b15_m,"
               "all_o0,all_o0_d,all_o0_m,all_o4,all_o4_d,all_o4_m");

void tally(const see::Ray& r, int i) {
    if (r.hit == see::Hit::None) ++g_tally[i].none;        // no answer is never clear
    else if (r.hit == see::Hit::Clear) ++g_tally[i].clear;
    else ++g_tally[i].hit;
}

void logTotals() {
    std::string s = util::fmt("see: foliage: %d sweeps;", g_sweeps);
    for (int i = 0; i < kVariants; ++i)
        s += util::fmt(" %s hit %d clear %d none %d;", varOf(i).name, g_tally[i].hit, g_tally[i].clear, g_tally[i].none);
    util::log("%s", s.c_str());
}

void finishSweep() {
    const Sweep& sw = g_sweep;
    std::string values = sw.aim ? "aim" : "ped";
    std::string hits;
    for (int i = 0; i < kVariants; ++i) {
        const see::Ray& r = sw.rays[i];
        tally(r, i);
        values += util::fmt(",%s,%.2f,%016llX", see::hitName(r.hit), r.distance, (unsigned long long)r.model);
        if (r.hit != see::Hit::Clear && r.hit != see::Hit::None)
            hits += util::fmt(" %s=%s@%.1f", varOf(i).name, see::hitName(r.hit), r.distance);
    }
    ++g_sweeps;
    // Csv::row needs a ped: aim rows pass game::me() with a Sample whose clock/weather are filled below, so the common
    // columns are a same-frame reading of you instead of the ped's. The kind column says which kind of sweep it was.
    g_csv.row(sw.ped, sw.sample, values);
    util::log("see: foliage: %s sweep:%s", sw.aim ? "aim" : "ped", hits.empty() ? " all clear" : hits.c_str());
    g_sweep = Sweep{};
}

bool pollSweep() {
    if (!g_sweep.active) return false;
    if (!see::playerReady()) { g_sweep = Sweep{}; return false; }
    if (!g_sweep.aim && !toHandle(see::locked()).valid()) { g_sweep = Sweep{}; return false; }
    return true;
}

bool startSweep(bool aim) {
    Sweep sw;
    sw.aim = aim;
    if (aim) {
        // The gameplay camera's line, as the crosshair is (weapons.cpp aimHit, sandbox.cpp cameraHit): position plus
        // its view direction, ignoring you. No ped needed.
        const Ped me = game::me();
        const engine::Vec3 from = toVec3(CAM::GET_GAMEPLAY_CAM_COORD());
        const Vector3 d = game::rotToDir(CAM::GET_GAMEPLAY_CAM_ROT(2));
        sw.from = from;
        sw.to = {from.x + d.x * kAimRange, from.y + d.y * kAimRange, from.z + d.z * kAimRange};
        sw.ignore = me;
        sw.ped = me;
        sw.sample = see::sample(me);  // clock/weather (and dist 0) only; the ped columns are yours, see finishSweep
    } else {
        const Ped ped = see::locked();
        if (!toHandle(ped).valid() || !see::playerReady()) return false;
        const engine::Vec3 a = toVec3(game::coords(ped));
        const engine::Vec3 b = toVec3(game::coords(game::me()));
        sw.from = {a.x, a.y, a.z + kPedZ};
        sw.to = {b.x, b.y, b.z + kPlayerZ};
        sw.ignore = ped;
        sw.ped = ped;
        sw.sample = see::sample(ped);
    }
    g_sweep = sw;
    return true;
}

double secondsArg(const see::Args& args, double fallback) {
    if (args.size() < 2) return fallback;
    char* end = nullptr;
    const double v = std::strtod(args[1].c_str(), &end);
    return end != args[1].c_str() ? v : fallback;
}

void command(const see::Args& args) {
    const std::string sub = args.empty() ? "on" : util::lower(args[0]);
    if (sub == "off") {
        if (g_on || g_aiming || g_sweep.active) logTotals();
        g_on = g_aiming = false;
        g_sweep = Sweep{};
        util::log("see: foliage: off");
        return;
    }
    // Reset the totals for a fresh run of either kind.
    const bool wasOn = g_on || g_aiming;
    if (!wasOn) {
        std::memset(g_tally, 0, sizeof(g_tally));
        g_sweeps = 0;
    }
    if (sub == "on") {
        g_period = std::min(kPedMax, std::max(kPedMin, secondsArg(args, kPedDefault)));
        g_on = true;
        g_aiming = false;
        g_next = 0;  // due now: the first sweep starts on the next frame
        util::log("see: foliage: on every %.2f s (ped)", g_period);
    } else if (sub == "once") {
        g_on = false;
        g_aiming = false;
        if (!g_sweep.active && !startSweep(false)) util::log("see: foliage: once: no locked ped, or no living player");
    } else if (sub == "aim") {
        const double secs = std::min(kAimMax, std::max(kAimPeriod, secondsArg(args, kAimDefault)));
        const double now = util::now();
        g_aiming = true;
        g_on = false;
        g_aimUntil = now + secs;
        g_aimNext = now;  // due now
        util::log("see: foliage: aim for %.0f s, one sweep a second", secs);
    } else {
        util::log("see: foliage: use on [SECONDS] | off | once | aim [SECONDS]");
    }
}

void stop() {
    if (g_on || g_aiming || g_sweep.active) logTotals();
    g_on = g_aiming = false;
    g_sweep = Sweep{};
}

void tick(double now) {
    if (!g_on && !g_aiming && !g_sweep.active) return;
    if (!pollSweep()) {
        // dropped: the ped went away or you died. A dropped sweep logs nothing and tallies nothing.
        if (g_on) g_next = now;  // retry next frame once a ped is locked again
    } else {
        int done = 0;
        while (g_sweep.next < kVariants && done < kRaysPerFrame) {
            const Variant v = varOf(g_sweep.next);
            g_sweep.rays[g_sweep.next] = see::ray(g_sweep.from, g_sweep.to, g_sweep.ignore, v.flags, v.options);
            ++g_sweep.next;
            ++done;
        }
        if (g_sweep.next >= kVariants) finishSweep();
    }
    if (g_sweep.active) return;
    if (g_on && now >= g_next) {
        if (startSweep(false)) g_next = now + g_period;
        else g_next = now + 0.5;  // no locked ped yet: try again soon, quietly
    }
    if (g_aiming) {
        if (now > g_aimUntil) {
            g_aiming = false;
            logTotals();
            util::log("see: foliage: aim done");
        } else if (now >= g_aimNext) {
            if (startSweep(true)) g_aimNext = now + kAimPeriod;
            else g_aimNext = now + 0.5;
        }
    }
}

const see::Module kModule{"foliage", "see foliage on [SECONDS] | off | once | aim [SECONDS]: which collision flags a shape test hits",
                          command, tick, stop};
}  // namespace
#endif
