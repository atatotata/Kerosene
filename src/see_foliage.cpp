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
//   on [SECONDS]      ped sweeps every SECONDS (default 1.0, 0.5..10): see::locked() to you, ignoring the ped;
//                     an aim sweep gets only your clock/weather/crouch/speed (see::playerInfo), never a sample of you
//   once              one ped sweep now
//   aim [SECONDS]     camera sweeps every 1 s for SECONDS (default 10, max 120), ignoring you: look at a bush/window/fence
//   off               stop, and log per-mark, per-variant hit / clear / no-answer totals
//
// A sweep is spread over frames, at most 6 rays a frame. Its endpoints, the see::Sample and the current see::mark()
// are captured once at the start, so every ray in the sweep uses the same segment and the same label. A sweep is
// dropped when the ped is replaced or goes away, when the mark changes mid-sweep (Csv::row would label the row with
// the new mark), or when you die.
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
bool g_once = false;          // one ped sweep is due: set by command(), started by tick()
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
    Ped ped;                  // the subject ped (aim: game::me() as the row handle only, never sampled: see startSweep)
    std::string mark;         // see::mark() at sweep start: the label this sweep is filed under
    see::Sample sample;
    int next = 0;             // next variant index to fire
    see::Ray rays[kVariants];
};
Sweep g_sweep;

struct Tally { int hit = 0, clear = 0, none = 0; };
constexpr int kMaxMarks = 32;  // bound the per-mark tables: wall, bush, glass, fence and a few more is plenty
struct MarkTally {
    std::string mark;
    int sweeps = 0;
    Tally var[kVariants];
};
MarkTally g_marks[kMaxMarks];
int g_markCount = 0;

MarkTally& tallyFor(const std::string& mark) {
    for (int i = 0; i < g_markCount; ++i)
        if (g_marks[i].mark == mark) return g_marks[i];
    // Past the bound every further mark shares the last slot: its sweeps still count somewhere, and the bound keeps
    // the tables (and the totals lines) to a sane size no matter how often the mark key is pressed.
    if (g_markCount >= kMaxMarks) return g_marks[kMaxMarks - 1];
    MarkTally& m = g_marks[g_markCount++];
    m.mark = mark;
    return m;
}
void resetTallies() {
    for (int i = 0; i < g_markCount; ++i) g_marks[i] = MarkTally{};
    g_markCount = 0;
}

see::Csv g_csv("foliage",
               "kind,"
               "all,all_d,all_m,"
               "b0,b0_d,b0_m,b1,b1_d,b1_m,b2,b2_d,b2_m,b3,b3_d,b3_m,"
               "b4,b4_d,b4_m,b5,b5_d,b5_m,b6,b6_d,b6_m,b7,b7_d,b7_m,"
               "b8,b8_d,b8_m,b9,b9_d,b9_m,b10,b10_d,b10_m,b11,b11_d,b11_m,"
               "b12,b12_d,b12_m,b13,b13_d,b13_m,b14,b14_d,b14_m,b15,b15_d,b15_m,"
               "all_o0,all_o0_d,all_o0_m,all_o4,all_o4_d,all_o4_m");

void tally(MarkTally& m, const see::Ray& r, int i) {
    if (r.hit == see::Hit::None) ++m.var[i].none;          // no answer is never clear
    else if (r.hit == see::Hit::Clear) ++m.var[i].clear;
    else ++m.var[i].hit;
}

// One line per mark: comparing wall, bush, glass and fence is the point of the probe. Printing consumes the
// tallies (resetTallies), so a later off/stop cannot print the same run twice.
void logTotals() {
    for (int k = 0; k < g_markCount; ++k) {
        const MarkTally& m = g_marks[k];
        std::string s = util::fmt("see: foliage: mark %s: %d sweeps;", m.mark.c_str(), m.sweeps);
        for (int i = 0; i < kVariants; ++i)
            s += util::fmt(" %s hit %d clear %d none %d;", varOf(i).name, m.var[i].hit, m.var[i].clear, m.var[i].none);
        util::log("%s", s.c_str());
    }
    resetTallies();
}

void finishSweep() {
    const Sweep& sw = g_sweep;
    MarkTally& m = tallyFor(sw.mark);
    ++m.sweeps;
    std::string values = sw.aim ? "aim" : "ped";
    std::string hits;
    for (int i = 0; i < kVariants; ++i) {
        const see::Ray& r = sw.rays[i];
        tally(m, r, i);
        values += util::fmt(",%s,%.2f,%016llX", see::hitName(r.hit), r.distance, (unsigned long long)r.model);
        if (r.hit != see::Hit::Clear && r.hit != see::Hit::None)
            hits += util::fmt(" %s=%s@%.1f", varOf(i).name, see::hitName(r.hit), r.distance);
    }
    // Csv::row needs a ped: aim rows pass game::me() as the handle only, with a Sample filled from see::playerInfo()
    // (clock/weather/crouch/speed), never from see::sample(me). The kind column says which kind of sweep it was.
    // pollSweep dropped the sweep if the mark changed, so Csv::row labels this row with sw.mark.
    g_csv.row(sw.ped, sw.sample, values);
    util::log("see: foliage: %s sweep mark %s:%s", sw.aim ? "aim" : "ped", sw.mark.c_str(),
              hits.empty() ? " all clear" : hits.c_str());
    g_sweep = Sweep{};
}

// True while an ACTIVE sweep may continue. An idle frame (no sweep) is false too, but nothing was dropped: tick()
// tells the two apart by checking g_sweep.active itself, so an idle frame never touches the schedule.
bool pollSweep() {
    if (!g_sweep.active) return false;
    if (!see::playerReady()) { g_sweep = Sweep{}; return false; }
    if (g_sweep.mark != see::mark()) { g_sweep = Sweep{}; return false; }  // the label changed under this sweep
    if (!g_sweep.aim) {
        const Ped nowLocked = see::locked();
        if (!toHandle(nowLocked).valid() || toHandle(nowLocked) != toHandle(g_sweep.ped)) {
            g_sweep = Sweep{};  // gone, or replaced by another ped: not the segment this sweep started on
            return false;
        }
    }
    return true;
}

bool startSweep(bool aim) {
    if (!see::playerReady()) return false;  // both kinds start from a living you
    Sweep sw;
    sw.aim = aim;
    sw.mark = see::mark();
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
        const see::PlayerInfo pi = see::playerInfo();  // your clock/weather/crouch/speed only; never sample yourself as a ped
        sw.sample = see::Sample{};
        sw.sample.crouch = pi.crouch;
        sw.sample.speed = pi.speed;
        sw.sample.weatherPrev = pi.weatherPrev;
        sw.sample.weatherNext = pi.weatherNext;
        sw.sample.hour = pi.hour;
        sw.sample.minute = pi.minute;
    } else {
        const Ped ped = see::locked();
        if (!toHandle(ped).valid()) return false;
        const engine::Vec3 a = toVec3(game::coords(ped));
        const engine::Vec3 b = toVec3(game::coords(game::me()));
        sw.from = {a.x, a.y, a.z + kPedZ};
        sw.to = {b.x, b.y, b.z + kPlayerZ};
        sw.ignore = ped;
        sw.ped = ped;
        sw.sample = see::sample(ped);
    }
    sw.active = true;  // without this tick() never casts a ray and the sweep never finishes or lands in the CSV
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
        logTotals();  // prints only if a run tallied anything, and consumes it, so `see stop` cannot repeat it
        g_on = g_aiming = g_once = false;
        g_sweep = Sweep{};
        util::log("see: foliage: off");
        return;
    }
    // A fresh run of either kind starts clean; switching kind mid-run (on -> aim) keeps the tallies, which the
    // per-mark/kind columns separate anyway.
    const bool wasOn = g_on || g_aiming;
    if (!wasOn) resetTallies();
    if (sub == "on") {
        g_period = std::min(kPedMax, std::max(kPedMin, secondsArg(args, kPedDefault)));
        g_on = true;
        g_once = false;
        g_aiming = false;
        g_next = 0;  // due now: the first sweep starts on the next frame
        util::log("see: foliage: on every %.2f s (ped)", g_period);
    } else if (sub == "once") {
        g_on = false;
        g_aiming = false;
        g_once = true;  // tick() starts it: command() runs on the worker fiber and must not fire natives itself
    } else if (sub == "aim") {
        const double secs = std::min(kAimMax, std::max(kAimPeriod, secondsArg(args, kAimDefault)));
        const double now = util::now();
        g_aiming = true;
        g_once = false;
        g_on = false;
        g_aimUntil = now + secs;
        g_aimNext = now;  // due now
        util::log("see: foliage: aim for %.0f s, one sweep a second", secs);
    } else {
        util::log("see: foliage: use on [SECONDS] | off | once | aim [SECONDS]");
    }
}

void stop() {
    logTotals();  // no-op when nothing tallied (e.g. off already printed it)
    g_on = g_aiming = g_once = false;
    g_sweep = Sweep{};
}

void tick(double now) {
    if (!g_on && !g_aiming && !g_once && !g_sweep.active) return;
    // An active sweep may have been dropped by pollSweep (ped replaced/gone, mark changed, you died): it logs
    // nothing and tallies nothing. Only that case moves the schedule: an idle frame must leave g_next/g_aimNext
    // alone, or the interval between sweeps collapses and they run back to back.
    const bool wasActive = g_sweep.active;
    const bool dropped = wasActive && !pollSweep();
    if (!dropped && g_sweep.active) {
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
    if (g_once) {
        g_once = false;
        if (!startSweep(false)) util::log("see: foliage: once: no locked ped, or no living player");
        return;  // a once sweep is the whole command: no schedule to keep
    }
    if (g_on) {
        if (dropped) {
            g_next = now;  // the segment changed under the sweep: start the replacement's sweep now
        } else if (now >= g_next) {
            if (startSweep(false)) g_next = now + g_period;
            else g_next = now + 0.5;  // no locked ped yet: try again soon, quietly
        }
    }
    if (g_aiming) {
        if (now > g_aimUntil) {
            g_aiming = false;
            logTotals();
            util::log("see: foliage: aim done");
        } else if (dropped || now >= g_aimNext) {
            // dropped (you died, the mark changed): retry the aim sweep now, still inside the aim window
            if (startSweep(true)) g_aimNext = now + kAimPeriod;
            else g_aimNext = now + 0.5;
        }
    }
}

const see::Module kModule{"foliage", "see foliage on [SECONDS] | off | once | aim [SECONDS]: which collision flags a shape test hits",
                          command, tick, stop};
}  // namespace
#endif
