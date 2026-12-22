// Kerosene - developer lab: line-of-sight probe, "calm": what a calm (non-fighting) ped's sight does, and
// whether blocking its non-temporary events stops it noticing you. Lab builds only. See see_probe.h.
//
//   see calm on [SECONDS]   READ-ONLY survey every SECONDS (default 2, 1..30): up to 12 living calm peds (not in
//                           combat) within 60 m, at most 4 sampled a frame, no lock needed. CSV see_calm.csv
//   see calm off            stop the survey and log the seeing-range summary per (weather pair, night, mark)
//   see calm test block     20 s test on the locked ped, or the nearest eligible calm ped with none locked:
//                           blocks non-temporary events (the old value is read first and must be FALSE)
//   see calm test none      the same 20 s test, watching only (control)
//   see calm cancel         end the running test now, putting back whatever it changed
//
// The survey rows are the common Sample columns plus: night, inside (the player's inside/outside at the survey's
// start: -1 unknown, 0 out, 1 in), relationship (GET_RELATIONSHIP_BETWEEN_PEDS ped, you), popType
// (GET_ENTITY_POPULATION_TYPE), hear (_CAN_PED_HEAR_TARGET_PED ped, you), facing (IS_PED_FACING_PED ped, you, 60),
// fleeing (IS_PED_FLEEING), blocking (_GET_BLOCKING_OF_NON_TEMPORARY_EVENTS) and event: "-" or the turn this
// survey saw since the last one: "combat" (it started fighting YOU), "flee", "investigate" (combat first, then
// flee, then investigate). A first sighting is never a turn. -1 everywhere means unknown, never "no".
//
// Night is the same named assumption as the weather probe: hour >= 21 or < 6. The survey summary groups by the
// weather pair (weatherPrev -> weatherNext), night and mark, as specified; it does not split by ped model, so
// models whose seeing range differs may widen a group.
//
// The test row (see_calmtest.csv): test, outcome, minDist (closest the ped got to you over the polls, m),
// tCombat (first poll in combat with YOU), tAnyCombat (first poll in combat with anyone), tFlee (first poll
// fleeing), tInvestigate (first poll investigating), the shares of answered polls saying canSee / losEnt / heard
// (-1: no answered poll), polls, blockBefore / blockSet (read-back right after the set) / blockAfter (read-back
// after putting it back), stuck (1 the flag read back TRUE after the set, 0 it did not, -1 not tried/unknown),
// restored (1 put back and verified by reading it back, 0 not put back or not verified, -1 nothing to put back).
// Outcomes: completed (20 s ran out), cancelled, stopped (see stop), player_shot (released at once because you
// shot), player_dead, player_changed, ped_gone, ped_dead, fault (the set itself failed). A refusal logs and
// writes no row. The flag is held for the whole 20 s and put back on every exit, by restoreOnce().
//
// Refused: mission or scripted-scene peds (not game::streetEntity), player peds, bodyguards, your story
// character, peds in vehicles or in combat, and (for block) a ped that already blocks non-temporary events.
// command() only validates and queues; every ped change happens in tick() on the UI fiber. End a test with
// "see calm cancel" or "see stop" before reloading plugins.
#include "see_probe.h"

#ifdef KEROSENE_SEE
#include <algorithm>
#include <map>

namespace {
// Native ids copied from sdk\vicehook\inc\natives.h.
constexpr uint64_t kIsPedInCombat = 0x9959D871B7A60E03ull;           // IS_PED_IN_COMBAT
constexpr uint64_t kRelationship = 0xF1508EDE145A52C5ull;           // GET_RELATIONSHIP_BETWEEN_PEDS
constexpr uint64_t kPopType = 0x492847A4521D779Dull;                // GET_ENTITY_POPULATION_TYPE
constexpr uint64_t kHear = 0x5C4FE9FEF1561534ull;                   // _CAN_PED_HEAR_TARGET_PED
constexpr uint64_t kFacing = 0xF5ABA55C28E9B624ull;                 // IS_PED_FACING_PED
constexpr uint64_t kFleeing = 0xC7E07B7D44331FF4ull;                // IS_PED_FLEEING
constexpr uint64_t kGetBlocking = 0x0FCD5772D974C514ull;            // _GET_BLOCKING_OF_NON_TEMPORARY_EVENTS
constexpr uint64_t kSetBlocking = 0x9268240B607556B2ull;            // SET_BLOCKING_OF_NON_TEMPORARY_EVENTS

constexpr int kMaxPeds = 12;       // surveyed per interval
constexpr float kRadius = 60.f;    // ...within this, metres
constexpr int kPerFrame = 4;       // most sampled in one frame, so a survey costs no frame
constexpr int kCandidates = 48;    // nearby peds looked at to find up to kMaxPeds calm ones (nearest first)
constexpr size_t kMaxGroups = 200; // summary groups kept
constexpr size_t kLogged = 40;     // largest groups logged at the end
constexpr double kTestSeconds = 20.0;
constexpr double kPollSeconds = 0.1;

bool there(const engine::Handle& h) { return h.valid() && engine::entity::exists(h); }

// ============================================================================================
//  Survey: read-only, nothing is changed
// ============================================================================================
bool g_on = false;
double g_interval = 2.0;    // seconds between surveys
double g_next = 0;          // next survey
std::vector<Entity> g_todo; // this survey's peds, sampled kPerFrame a frame
size_t g_at = 0;
int g_inside = -1;          // the player's inside/outside at this survey's start: -1 unknown, 0 out, 1 in

see::Csv g_csv("calm", "night,inside,relationship,popType,hear,facing,fleeing,blocking,event");

struct Seen { int combatMe = 0, fleeing = -1, investigating = -1, inCombat = -1; };
std::map<uint64_t, Seen> g_seen;  // by handle key, pruned to this survey's peds each survey

struct RangeGroup {
    uint32_t prev = 0, next = 0;
    int night = 0;
    std::string mark;
    long n = 0;
    float lo = 0, hi = 0;
    double sum = 0;
};
std::vector<RangeGroup> g_ranges;

uint32_t g_prev = 0, g_nextW = 0;  // last weather pair logged
int g_night = -1;                  // last night flag logged, -1: none yet
long g_rows = 0;

bool nightOf(int hour) { return hour >= 21 || hour < 6; }  // the assumption above

uint64_t keyOf(const Entity& e) {
    const engine::Handle h = toHandle(e);
    return (h.a << 32) ^ h.b;
}

std::string modelName(const Entity& e) {
    const models::Model* m = models::find(models::PEDS, engine::entity::model(toHandle(e)));
    return m ? m->name : "-";
}

void rangeAdd(const std::string& model, uint32_t prev, uint32_t next, int night, const std::string& mk, float v) {
    if (v < 0.f) return;  // no reading: nothing to group
    for (RangeGroup& g : g_ranges)
        if (g.prev == prev && g.next == next && g.night == night && g.mark == mk) {
            if (g.n == 0 || v < g.lo) g.lo = v;
            if (g.n == 0 || v > g.hi) g.hi = v;
            ++g.n;
            g.sum += v;
            return;
        }
    if (g_ranges.size() < kMaxGroups) g_ranges.push_back({prev, next, night, mk, 1, v, v, double(v)});
}

void summary() {
    util::log("see: calm: off: %ld rows surveyed", g_rows);
    std::sort(g_ranges.begin(), g_ranges.end(), [](const RangeGroup& a, const RangeGroup& b) { return a.n > b.n; });
    const size_t shown = std::min(g_ranges.size(), kLogged);
    for (size_t i = 0; i < shown; ++i) {
        const RangeGroup& g = g_ranges[i];
        util::log("see: calm: seeing range prev %08X -> %08X night %d mark %s: n %ld, min %.1f, mean %.1f, max %.1f m",
                  g.prev, g.next, g.night, g.mark.c_str(), g.n, g.lo, g.sum / double(g.n), g.hi);
    }
    util::log("see: calm: seeing range: %d of %d groups shown", int(shown), int(g_ranges.size()));
}

void surveyStop() {  // state only: safe on either fiber
    if (!g_on) return;
    g_on = false;
    g_todo.clear();
    g_at = 0;
    summary();
    g_csv.flush();
}

void surveyPed(const Entity& ped) {
    if (!see::playerReady()) return;
    const Ped me = game::me();
    const engine::Handle ph = toHandle(ped), mh = toHandle(me);
    if (!there(ph) || !there(mh)) return;  // exists check before each entity native
    const see::Sample s = see::sample(ped);
    const int night = nightOf(s.hour) ? 1 : 0;
    if (s.weatherPrev != g_prev || s.weatherNext != g_nextW || night != g_night) {
        util::log("see: calm: %08X -> %08X, night %d (hour %d)", s.weatherPrev, s.weatherNext, night, s.hour);
        g_prev = s.weatherPrev;
        g_nextW = s.weatherNext;
        g_night = night;
    }
    // The extra columns, each guarded and -1 when the native gave no answer.
    int rel = -1, pop = -1, hear = -1, facing = -1, fleeing = -1, blocking = -1;
    if (there(ph) && there(mh)) {
        Hash h = 0;
        if (see::call(kRelationship, "GET_RELATIONSHIP_BETWEEN_PEDS", &h, ped, me)) rel = int(h);
        h = 0;
        if (see::call(kPopType, "GET_ENTITY_POPULATION_TYPE", &h, ped)) pop = int(h);
        BOOL b = FALSE;
        if (see::call(kHear, "_CAN_PED_HEAR_TARGET_PED", &b, ped, me)) hear = b != FALSE ? 1 : 0;
        b = FALSE;
        if (see::call(kFacing, "IS_PED_FACING_PED", &b, ped, me, 60.f)) facing = b != FALSE ? 1 : 0;
        b = FALSE;
        if (see::call(kFleeing, "IS_PED_FLEEING", &b, ped)) fleeing = b != FALSE ? 1 : 0;
        b = FALSE;
        if (see::call(kGetBlocking, "_GET_BLOCKING_OF_NON_TEMPORARY_EVENTS", &b, ped)) blocking = b != FALSE ? 1 : 0;
    }
    // A turn is a confirmed change since the previous survey of this ped; a first sighting is none.
    const uint64_t key = keyOf(ped);
    const auto it = g_seen.find(key);
    const char* ev = "-";
    if (it != g_seen.end()) {
        if (it->second.combatMe == 0 && s.combatMe == 1) ev = "combat";
        else if (it->second.fleeing == 0 && fleeing == 1) ev = "flee";
        else if (it->second.investigating == 0 && s.investigating == 1) ev = "investigate";
    }
    g_seen[key] = {s.combatMe, fleeing, s.investigating, s.inCombat};
    const std::string mk = see::mark();
    if (s.inCombat != 1) rangeAdd(modelName(ped), s.weatherPrev, s.weatherNext, night, mk, s.seeingRange);
    g_csv.row(ped, s, util::fmt("%d,%d,%d,%d,%d,%d,%d,%d,%s", night, g_inside, rel, pop, hear, facing, fleeing, blocking, ev));
    ++g_rows;
}

void startSurvey(double now) {
    g_todo.clear();
    g_at = 0;
    g_next = now + g_interval;
    if (!see::playerReady()) return;  // try again next interval
    for (const engine::Handle& h : engine::world::nearbyPeds(kRadius, kCandidates)) {  // nearest first
        const Entity e = toEntity(h);
        if (!see::eligible(e)) continue;
        BOOL b = FALSE;
        if (!see::call(kIsPedInCombat, "IS_PED_IN_COMBAT", &b, e, Entity{})) continue;  // cannot confirm it is calm
        if (b != FALSE) {  // fighting: only a ped that was calm last survey gets one more row, for its "combat" turn
            const auto was = g_seen.find(keyOf(e));
            if (was == g_seen.end() || was->second.inCombat != 0) continue;
        }
        g_todo.push_back(e);
        if (g_todo.size() >= size_t(kMaxPeds)) break;
    }
    engine::world::Inside in;
    const bool positive = engine::world::inside(&in);  // once per survey; fault-guarded in the adapter
    g_inside = !in.nativeAnswered && !in.roofKnown ? -1 : (positive ? 1 : 0);  // -1: no probe answered
    std::map<uint64_t, Seen> keep;  // prune the remembered handles to this survey's peds
    for (const Entity& e : g_todo) {
        const auto it = g_seen.find(keyOf(e));
        if (it != g_seen.end()) keep.emplace(it->first, it->second);
    }
    g_seen.swap(keep);
}

void surveyTick(double now) {
    if (!g_on) return;
    if (g_todo.empty() && now >= g_next) startSurvey(now);
    int done = 0;
    while (g_at < g_todo.size() && done < kPerFrame) {
        const Entity p = g_todo[g_at++];
        ++done;
        if (!see::eligible(p)) continue;  // died, gone or turned bodyguard since the survey started
        if (!engine::entity::exists(toHandle(p))) continue;
        surveyPed(p);
    }
    if (g_at >= g_todo.size()) g_todo.clear();
}

// ============================================================================================
//  Test: block non-temporary events (or watch only) for 20 s on one calm ped
// ============================================================================================
enum class Kind { Block, None };

const char* kindName(Kind k) { return k == Kind::Block ? "block" : "none"; }

struct State {
    bool pending = false, cancelReq = false, stopReq = false;
    Kind pendKind = Kind::None;

    bool running = false;
    Kind kind = Kind::None;
    Ped ped{};                // the ped we changed, kept for the restore; never re-read see::locked() for it
    engine::Handle ph{};
    engine::Handle player{};  // the player handle at the start: if it changes the test ends player_changed
    double startT = 0, nextSample = 0;
    bool restoreDone = false, blockedSet = false;  // blockedSet: we may have written TRUE (marked before the set)
    int before = -1, setVal = -1, after = -1, stuck = -1, restored = -1;
    double minDist = -1, tCombat = -1, tAnyCombat = -1, tFlee = -1, tInvestigate = -1;
    int canSeeYes = 0, canSeeN = 0, losYes = 0, losN = 0, heardYes = 0, heardN = 0, polls = 0;
    see::Sample last{};
};
State g;
see::Csv g_testCsv("calmtest",
                   "test,outcome,minDist,tCombat,tAnyCombat,tFlee,tInvestigate,canSeeShare,losShare,heardShare,polls,"
                   "blockBefore,blockSet,blockAfter,stuck,restored");

void restoreOnce() {  // the changed flag back to what the getter said before the set; verified by read-back
    if (g.restoreDone) return;
    g.restoreDone = true;
    if (!g.ph.valid()) return;
    if (!engine::entity::exists(g.ph)) {  // never touch a handle that no longer exists
        if (g.blockedSet) {
            g.blockedSet = false;
            util::log("see: calm: ped is gone; restore skipped, so the ped may keep the changed value");
            g.restored = 0;
        }
        return;
    }
    if (g.ph == toHandle(game::me())) {  // you became the tested ped: never write to your own ped
        if (g.blockedSet) {
            g.blockedSet = false;
            util::log("see: calm: the tested ped is now your own ped; restore skipped, so it may keep the changed value");
            g.restored = 0;
        }
        return;
    }
    if (g.kind != Kind::Block || !g.blockedSet) return;
    g.blockedSet = false;
    const Entity e = toEntity(g.ph);
    if (!see::callVoid(kSetBlocking, "SET_BLOCKING_OF_NON_TEMPORARY_EVENTS", e, g.before ? BOOL(TRUE) : BOOL(FALSE))) {
        util::log("see: calm: blocking events could not be put back (the native faulted or is off); the ped may keep the changed value");
        g.restored = 0;
        return;
    }
    BOOL b = FALSE;
    if (see::call(kGetBlocking, "_GET_BLOCKING_OF_NON_TEMPORARY_EVENTS", &b, e)) {
        g.after = b != FALSE ? 1 : 0;
        g.restored = g.after == g.before ? 1 : 0;
        if (!g.restored) util::log("see: calm: blocking read-back is %d, wanted %d (before %d)", g.after, g.before, g.before);
    } else {
        g.restored = 0;
        util::log("see: calm: blocking read-back failed (wanted %d, before %d)", g.before, g.before);
    }
}

double share(int yes, int n) { return n > 0 ? double(yes) / double(n) : -1.0; }

void finish(const char* outcome, double now) {
    if (!g.running) return;
    restoreOnce();
    const double t = now - g.startT;
    char vals[640];
    std::snprintf(vals, sizeof(vals), "%s,%s,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%d,%d,%d,%d,%d,%d", kindName(g.kind), outcome,
                  g.minDist, g.tCombat, g.tAnyCombat, g.tFlee, g.tInvestigate, share(g.canSeeYes, g.canSeeN),
                  share(g.losYes, g.losN), share(g.heardYes, g.heardN), g.polls, g.before, g.setVal, g.after, g.stuck,
                  g.restored);
    g_testCsv.row(g.ped, g.last, vals);
    util::log("see: calm: test %s outcome %s after %.2f s: minDist %.2f tCombat %.2f tAnyCombat %.2f tFlee %.2f "
              "tInvestigate %.2f canSee %.2f los %.2f heard %.2f polls %d block before %d set %d after %d stuck %d restored %d",
              kindName(g.kind), outcome, t, g.minDist, g.tCombat, g.tAnyCombat, g.tFlee, g.tInvestigate,
              share(g.canSeeYes, g.canSeeN), share(g.losYes, g.losN), share(g.heardYes, g.heardN), g.polls, g.before,
              g.setVal, g.after, g.stuck, g.restored);
    g.running = false;
}

void refuse(const char* why) {
    util::log("see: calm: refused: %s", why);
    g.running = false;
}

// Why this ped cannot be tested (nullptr: it can). Every entity native is guarded and only runs after an exists
// check (see::eligible and engine::entity::exists).
const char* refuseReason(const Ped& p, const engine::Handle& me) {
    const engine::Handle h = toHandle(p);
    if (!h.valid() || !see::eligible(p)) return "the ped is not eligible (dead, gone, you, or a bodyguard)";
    if (!engine::entity::exists(h)) return "the ped is not there";
    if (engine::ped::inAnyVehicle(h)) return "the ped is in a vehicle";
    BOOL b = FALSE;
    if (!see::call(kIsPedInCombat, "IS_PED_IN_COMBAT", &b, p, Entity{})) return "the ped's combat state could not be read";
    if (b != FALSE) return "the ped is in combat";
    if (!engine::entity::exists(h) || !engine::entity::exists(me)) return "the ped or the player is gone";
    if (!game::streetEntity(p)) return "the ped is a mission or scripted-scene ped, not a street ped";
    if (toHandle(game::basePed()) == h) return "the ped is your story character";
    if (engine::ped::isPlayer(h)) return "the ped is a player ped";
    return nullptr;
}

void startTest(double now) {
    g.pending = false;
    g.kind = g.pendKind;
    if (!see::playerReady()) { refuse("the player is not ready"); return; }
    const engine::Handle me = toHandle(game::me());
    Ped p = see::locked();
    if (!toHandle(p).valid()) {
        // None locked: the nearest eligible calm ped within kRadius.
        bool got = false;
        for (const engine::Handle& h : engine::world::nearbyPeds(kRadius, kCandidates)) {  // nearest first
            const Entity e = toEntity(h);
            if (refuseReason(e, me)) continue;  // not eligible, in combat, in a vehicle...
            p = e;
            got = true;
            break;
        }
        if (!got) { refuse("no eligible calm ped within 60 m and none locked"); return; }
    } else {
        const char* why = refuseReason(p, me);
        if (why) { refuse(why); return; }
    }
    if (g.kind == Kind::Block && (!see::usable(kGetBlocking) || !see::usable(kSetBlocking))) {
        refuse("the blocking native is switched off or faulted");
        return;
    }

    const engine::Handle h = toHandle(p);
    g.ped = p;
    g.ph = h;
    g.player = me;
    g.startT = now;
    g.nextSample = now;
    g.restoreDone = false;
    g.blockedSet = false;
    g.before = g.setVal = g.after = -1;
    g.stuck = -1;
    g.restored = -1;  // nothing to put back unless the set is attempted below
    g.minDist = g.tCombat = g.tAnyCombat = g.tFlee = g.tInvestigate = -1;
    g.canSeeYes = g.canSeeN = g.losYes = g.losN = g.heardYes = g.heardN = g.polls = 0;
    g.last = see::Sample{};
    g.running = true;

    if (g.kind == Kind::Block) {
        const Entity e = toEntity(h);
        BOOL b = FALSE;
        if (!see::call(kGetBlocking, "_GET_BLOCKING_OF_NON_TEMPORARY_EVENTS", &b, e)) {
            refuse("the blocking value could not be read, so it could not be put back");
            return;
        }
        g.before = b != FALSE ? 1 : 0;
        if (g.before != 0) { refuse("the ped already blocks non-temporary events; nothing to test"); return; }
        g.restored = 0;      // from here on something may need putting back
        g.blockedSet = true; // before the set: a fault part-way may still have written the value
        if (!see::callVoid(kSetBlocking, "SET_BLOCKING_OF_NON_TEMPORARY_EVENTS", e, BOOL(TRUE))) {
            util::log("see: calm: the blocking set itself failed (the native faulted or is off)");
            finish("fault", now);
            return;
        }
        BOOL rb = FALSE;
        if (see::call(kGetBlocking, "_GET_BLOCKING_OF_NON_TEMPORARY_EVENTS", &rb, e)) {
            g.setVal = rb != FALSE ? 1 : 0;
            g.stuck = g.setVal == 1 ? 1 : 0;
        } else g.stuck = -1;
        if (g.setVal == 0) util::log("see: calm: blocking was set but read back FALSE (it did not stick)");
    }
    util::log("see: calm: test %s started on ped %llX:%llX, %.1f m away; watching %.0f s", kindName(g.kind),
              (unsigned long long)g.ped.a, (unsigned long long)g.ped.b, engine::dist(engine::entity::position(me), engine::entity::position(h)),
              kTestSeconds);
}

void poll(double now) {
    const double t = now - g.startT;
    const see::Sample s = see::sample(g.ped);
    g.last = s;
    ++g.polls;
    if (s.dist >= 0.f && (g.minDist < 0 || s.dist < g.minDist)) g.minDist = s.dist;
    if (s.combatMe == 1 && g.tCombat < 0) g.tCombat = t;
    if (s.inCombat == 1 && g.tAnyCombat < 0) g.tAnyCombat = t;
    if (s.investigating == 1 && g.tInvestigate < 0) g.tInvestigate = t;
    if (s.canSee >= 0) {
        ++g.canSeeN;
        if (s.canSee) ++g.canSeeYes;
    }
    if (s.losEnt >= 0) {
        ++g.losN;
        if (s.losEnt) ++g.losYes;
    }
    int fleeing = -1, heard = -1;
    if (there(g.ph)) {  // exists check before each entity native
        BOOL b = FALSE;
        if (see::call(kFleeing, "IS_PED_FLEEING", &b, g.ped)) fleeing = b != FALSE ? 1 : 0;
        if (there(g.player) && there(g.ph)) {
            b = FALSE;
            if (see::call(kHear, "_CAN_PED_HEAR_TARGET_PED", &b, g.ped, toEntity(g.player))) heard = b != FALSE ? 1 : 0;
        }
    }
    if (fleeing == 1 && g.tFlee < 0) g.tFlee = t;
    if (heard >= 0) {
        ++g.heardN;
        if (heard) ++g.heardYes;
    }
    g.nextSample = now + kPollSeconds;
}

void testTick(double now) {
    if (g.stopReq || g.cancelReq) {
        const bool byStop = g.stopReq;
        g.stopReq = g.cancelReq = false;
        if (g.running) {
            util::log("see: calm: %s", byStop ? "stopped by see stop" : "cancelled");
            finish(byStop ? "stopped" : "cancelled", now);
        } else if (g.pending) {
            g.pending = false;
            util::log("see: calm: queued test discarded");
        }
        return;
    }
    if (g.pending && !g.running) startTest(now);
    if (!g.running) return;
    if (!engine::entity::exists(g.ph)) { finish("ped_gone", now); return; }
    if (engine::entity::isDead(g.ph) || engine::ped::isKilled(g.ph)) { finish("ped_dead", now); return; }
    if (!see::playerReady()) { finish("player_dead", now); return; }
    if (toHandle(game::me()) != g.player) {  // you became a different ped (or the tested handle is now you)
        util::log("see: calm: the player ped changed");
        finish("player_changed", now);
        return;
    }
    if (engine::ped::isShootingGuarded(toHandle(game::me()))) {
        util::log("see: calm: the player shot; releasing the ped now");
        finish("player_shot", now);
        return;
    }
    if (now >= g.nextSample) poll(now);
    if (now >= g.startT + kTestSeconds) finish("completed", now);
}

void tick(double now) {
    testTick(now);
    surveyTick(now);
}

void stopProbe() {  // worker fiber, like command(): survey stops here; a running test is put back by tick() next frame
    surveyStop();
    g.pending = false;
    if (!g.running) g.stopReq = false;
    else g.stopReq = true;
}

void command(const see::Args& args) {  // worker fiber: syntax only, no ped calls here
    const std::string sub = args.empty() ? std::string() : util::lower(args[0]);
    const char* usage = "see calm on [SECONDS] | see calm off | see calm test block|none | see calm cancel";
    if (sub == "off") {
        surveyStop();
        return;
    }
    if (sub == "on") {
        double sec = 2.0;
        if (args.size() > 1) {
            const double v = strtod(args[1].c_str(), nullptr);
            if (v > 0) sec = v;
        }
        g_interval = std::min(30.0, std::max(1.0, sec));
        g_ranges.clear();
        g_seen.clear();
        g_rows = 0;
        g_prev = g_nextW = 0;
        g_night = -1;
        g_inside = -1;
        g_todo.clear();
        g_at = 0;
        g_next = 0;  // first survey on the next tick
        g_on = true;
        util::log("see: calm: on every %.1f s, up to %d calm peds within %.0f m", g_interval, kMaxPeds, double(kRadius));
        return;
    }
    if (sub == "cancel") {
        if (g.running || g.pending) {
            g.cancelReq = true;
            util::log("see: calm: cancel queued");
        } else util::log("see: calm: no test is running");
        return;
    }
    if (sub == "test") {
        const std::string which = args.size() > 1 ? util::lower(args[1]) : std::string();
        Kind k;
        if (which == "block") k = Kind::Block;
        else if (which == "none") k = Kind::None;
        else {
            util::log("see: calm: use test block | test none");
            return;
        }
        if (g.running || g.pending) {
            util::log("see: calm: a test is already running or queued; cancel it first");
            return;
        }
        g.pendKind = k;
        g.pending = true;
        return;
    }
    util::log("see: calm: %s", usage);
}

const see::Module kModule{"calm", "see calm on [SECONDS] | see calm off | see calm test block|none | see calm cancel",
                          command, tick, stopProbe};
}  // namespace
#endif
