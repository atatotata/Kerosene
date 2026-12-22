// Kerosene - developer lab: see aware, how long one ped remembers you and what it does when you hide.
// Lab builds only. See see_probe.h for the shared part (lock, sample, CSV).
//
// `see aware on` polls the locked ped every 0.1 s and records only state changes (a change counts
// once it held for 2 polls, stamped when first seen): canSee, losEnt, cached, inCombat, combatMe,
// investigating, shooting. -1 from a sample means its native is off there: unknown, not false.
//
// Derived rows: lost_sight (losEnt 1->0 in combat with you), regained (losEnt 0->1 after that),
// gave_up (combatMe 1->0 while the ped is alive and out of combat; with lock auto the ped stays
// locked after it stops fighting, which is what makes this observable) -- hidden ones (it had lost
// sight of you) carry the memory duration, in the summary split from ones it gave up while visible,
// and switched (combatMe 1->0 while still in combat: it picked another target, not forgetting you).
// combatMe is fed before losEnt in a poll, so lost_sight in the same poll is judged against the new
// combatMe; for gave_up/switched on that poll, the hidden state is judged on the raw losEnt reading:
// noticed (combatMe 0->1: only catchable for a ped
// locked before it fought you, i.e. via `see lock aim`), hunting (while hidden and still combatMe,
// every 2 s: distance to where it last saw you vs to where you are now). A timeline ends cleanly
// (ended: dead, gone, lock changed, or you died); death/despawn is never recorded as gave_up.
// `see aware off` (and see stop) logs a per-mark summary; turning it on resets the counts.
#include "see_probe.h"

#ifdef KEROSENE_SEE
namespace {

enum FieldIdx { F_CANSEE, F_LOS, F_CACHED, F_INCOMBAT, F_COMBATME, F_INVESTIGATING, F_SHOOTING, F_COUNT };
const char* const kFieldNames[F_COUNT] = {"canSee", "losEnt", "cached", "inCombat", "combatMe", "investigating", "shooting"};
constexpr int64_t kUnset = INT64_MIN;  // no known value yet

struct FieldState {
    int64_t cur = kUnset;    // value now held (after debounce)
    int64_t pend = kUnset;   // candidate new value
    double pendAt = 0;       // when pend was first seen
    double since = 0;        // when cur was first seen
    int pendN = 0;           // consecutive polls showing pend
};

struct Stats {
    int noticed = 0, lostSight = 0, gaveUp = 0, gaveUpVisible = 0, switched = 0, regained = 0, hunting = 0;
    std::vector<double> gaveUpSecs;    // seconds since losEnt was last 1, at each hidden gave_up
    std::vector<double> regainedSecs;  // hidden seconds, at each regained
};

bool g_on = false;
double g_nextPoll = 0, g_huntNext = 0;
Ped g_ped;  // the ped the current timeline follows; invalid between timelines
see::Sample g_lastSample;
FieldState g_fields[F_COUNT];
double g_losLast = -1, g_canSeeLast = -1;  // last poll time each raw reading was 1; -1: never
double g_lostAt = -1;                      // when the current lost_sight began; -1: not hidden
engine::Vec3 g_lastSeePos{};               // your position the last time losEnt read 1
bool g_haveLastSee = false;
engine::Vec3 g_pedAnchor{}, g_playerAnchor{};  // positions at the last row written
bool g_pedAnchorOk = false, g_playerAnchorOk = false;
std::map<std::string, Stats> g_stats;  // by mark, reset on `on`

see::Csv g_csv{"aware", "event,field,from,to,oldSecs,sinceLos1,sinceCanSee1,pedMoved,playerMoved,pedSpeed,"
                       "hiddenSecs,distLastSeen,distPlayer,endReason"};

// Elapsed time since `at`, never negative: an event can be stamped one poll before the poll that
// confirmed it, and that poll already moved the last-seen stamps to `now`. -1 only ever means never.
double elapsed(double stamp, double at) {
    if (at < 0) return -1;
    const double d = stamp - at;
    return d > 0 ? d : 0;
}
double hiddenSecsAt(double stamp) { return elapsed(stamp, g_lostAt); }

double moved(engine::Handle h, const engine::Vec3& anchor, bool ok) {
    if (!ok || !h.valid() || !engine::entity::exists(h)) return -1;
    return double(engine::dist(engine::entity::position(h), anchor));
}
void resetAnchors(engine::Handle ph, engine::Handle mh) {
    g_pedAnchorOk = ph.valid() && engine::entity::exists(ph);
    if (g_pedAnchorOk) g_pedAnchor = engine::entity::position(ph);
    g_playerAnchorOk = mh.valid() && engine::entity::exists(mh);
    if (g_playerAnchorOk) g_playerAnchor = engine::entity::position(mh);
}

// One CSV row. Moves since the previous row are measured from the anchors, which this resets.
void emitRow(const Ped& ped, const see::Sample& s, const char* ev, const char* field, int64_t from, int64_t to,
             double oldSecs, double hiddenSecs, double distLast, double distPlayer, const char* endReason, double stamp) {
    const engine::Handle ph = toHandle(ped), mh = toHandle(game::me());
    const double sinceLos = elapsed(stamp, g_losLast);
    const double sinceCan = elapsed(stamp, g_canSeeLast);
    const double pedMoved = moved(ph, g_pedAnchor, g_pedAnchorOk);
    const double playerMoved = moved(mh, g_playerAnchor, g_playerAnchorOk);
    const double pedSpeed = ph.valid() && engine::entity::exists(ph) ? double(engine::entity::speed(ph)) : -1;
    resetAnchors(ph, mh);
    g_csv.row(ped, s, util::fmt("%s,%s,%lld,%lld,%.1f,%.1f,%.1f,%.1f,%.1f,%.1f,%.1f,%.1f,%.1f,%s", ev, field,
                                (long long)from, (long long)to, oldSecs, sinceLos, sinceCan, pedMoved, playerMoved,
                                pedSpeed, hiddenSecs, distLast, distPlayer, endReason[0] ? endReason : "-"));
}

void emitHunting(const Ped& ped, const see::Sample& s, double now) {
    const engine::Vec3 pp = engine::entity::position(toHandle(ped));
    const double dLast = g_haveLastSee ? double(engine::dist(pp, g_lastSeePos)) : -1;
    const double dYou = double(engine::dist(pp, engine::entity::position(toHandle(game::me()))));
    g_stats[see::mark()].hunting++;
    util::log("see: aware: hunting, %.1f s hidden, to last seen %.1f m, to you %.1f m, mark %s", now - g_lostAt, dLast,
              dYou, see::mark().c_str());
    emitRow(ped, s, "hunting", "-", -1, -1, -1, now - g_lostAt, dLast, dYou, "", now);
}

// The derived events a debounced change can cause, on top of its own change row.
void derived(int idx, int64_t from, int64_t to, double oldSecs, double stamp, const Ped& ped, const see::Sample& s) {
    Stats& st = g_stats[see::mark()];
    if (idx == F_LOS && from == 1 && to == 0 && g_fields[F_COMBATME].cur == 1) {
        g_lostAt = stamp;
        g_huntNext = stamp + 2.0;
        st.lostSight++;
        util::log("see: aware: lost_sight, d=%.1f, mark %s", double(s.dist), see::mark().c_str());
        emitRow(ped, s, "lost_sight", "losEnt", from, to, oldSecs, 0, -1, -1, "", stamp);
    } else if (idx == F_LOS && from == 0 && to == 1 && g_lostAt >= 0) {
        const double hidden = stamp - g_lostAt;
        g_lostAt = -1;
        st.regained++;
        st.regainedSecs.push_back(hidden);
        util::log("see: aware: regained after hidden %.1f s, d=%.1f, mark %s", hidden, double(s.dist),
                  see::mark().c_str());
        emitRow(ped, s, "regained", "losEnt", from, to, oldSecs, hidden, -1, -1, "", stamp);
    } else if (idx == F_COMBATME && from == 0 && to == 1) {
        st.noticed++;
        util::log("see: aware: noticed (combatMe 0->1), d=%.1f, mark %s", double(s.dist), see::mark().c_str());
        emitRow(ped, s, "noticed", "combatMe", from, to, oldSecs, hiddenSecsAt(stamp), -1, -1, "", stamp);
    } else if (idx == F_COMBATME && from == 1 && to == 0 && see::eligible(ped)) {
        const double hidden = hiddenSecsAt(stamp);
        const bool wasHidden = g_lostAt >= 0;  // it had lost sight of you: this is the memory duration
        const double sinceLos = elapsed(stamp, g_losLast);  // -1 only when it never saw you clear
        if (s.inCombat == 1) {  // still fighting, just someone else: switched target, did not forget you
            st.switched++;
            if (wasHidden)
                util::log("see: aware: switched (now fighting someone else), %.1f s hidden, d=%.1f, mark %s",
                          hidden, double(s.dist), see::mark().c_str());
            else
                util::log("see: aware: switched (now fighting someone else), d=%.1f, mark %s", double(s.dist),
                          see::mark().c_str());
            emitRow(ped, s, "switched", "combatMe", from, to, oldSecs, hidden, -1, -1, "", stamp);
        } else {  // out of combat altogether: it gave up on you
            // Hidden also when it began fighting without a clear view, so no lost_sight ever set g_lostAt.
            // losEnt here is this poll's raw reading, so the split still knows on a poll where both fell.
            if (wasHidden || s.losEnt == 0) {
                st.gaveUp++;
                if (sinceLos >= 0) st.gaveUpSecs.push_back(sinceLos);
                if (sinceLos >= 0)
                    util::log("see: aware: gave_up (hidden), %.1f s since it last saw you, d=%.1f, mark %s",
                              sinceLos, double(s.dist), see::mark().c_str());
                else
                    util::log("see: aware: gave_up (hidden), never saw you clear, d=%.1f, mark %s",
                              double(s.dist), see::mark().c_str());
            } else {
                st.gaveUpVisible++;
                if (sinceLos >= 0)
                    util::log("see: aware: gave_up (visible), %.1f s since it last saw you, d=%.1f, mark %s",
                              sinceLos, double(s.dist), see::mark().c_str());
                else
                    util::log("see: aware: gave_up (visible), never saw you clear, d=%.1f, mark %s",
                              double(s.dist), see::mark().c_str());
            }
            emitRow(ped, s, "gave_up", "combatMe", from, to, oldSecs, hidden, -1, -1, "", stamp);
        }
        g_lostAt = -1;
    }
}

void feed(int idx, int64_t v, bool known, const Ped& ped, const see::Sample& s, double now) {
    FieldState& f = g_fields[idx];
    if (!known) {  // native off (-1): unknown, breaks a pending change, never a change itself
        f.pendN = 0;
        return;
    }
    if (f.cur == kUnset) {  // first known reading: the baseline, not a change
        f.cur = v;
        f.since = now;
        f.pendN = 0;
        return;
    }
    if (v == f.cur) {
        f.pendN = 0;
        return;
    }
    if (f.pendN > 0 && f.pend == v)
        f.pendN++;
    else {
        f.pend = v;
        f.pendAt = now;
        f.pendN = 1;
    }
    if (f.pendN < 2) return;  // must hold for 2 consecutive polls
    const int64_t from = f.cur;
    const double stamp = f.pendAt;  // stamped when the new value was first seen
    const double oldSecs = stamp - f.since;
    f.cur = v;
    f.since = stamp;
    f.pendN = 0;
    util::log("see: aware: %s %lld->%lld after %.1f s, d=%.1f, mark %s", kFieldNames[idx], (long long)from,
              (long long)v, oldSecs, double(s.dist), see::mark().c_str());
    emitRow(ped, s, "change", kFieldNames[idx], from, v, oldSecs, hiddenSecsAt(stamp), -1, -1, "", stamp);
    derived(idx, from, v, oldSecs, stamp, ped, s);
}

void poll(const Ped& ped, double now) {
    const see::Sample s = see::sample(ped);
    g_lastSample = s;
    const engine::Handle ph = toHandle(ped);
    if (s.losEnt == 1) {
        g_losLast = now;
        g_lastSeePos = engine::entity::position(toHandle(game::me()));
        g_haveLastSee = true;
    }
    if (s.canSee == 1) g_canSeeLast = now;
    struct Reading {
        int idx;
        int64_t v;
        bool known;
    };
    const Reading readings[F_COUNT] = {
        {F_CANSEE, s.canSee, s.canSee != -1},
        {F_CACHED, s.cached, s.cached != -1},
        {F_INCOMBAT, s.inCombat, true},
        {F_INVESTIGATING, s.investigating, s.investigating != -1},
        {F_SHOOTING, engine::ped::isShootingGuarded(ph) ? 1 : 0, true},
        {F_COMBATME, s.combatMe, true},  // before losEnt: lost_sight is judged against the new combatMe
        {F_LOS, s.losEnt, s.losEnt != -1},
    };
    for (const Reading& r : readings) feed(r.idx, r.v, r.known, ped, s, now);
    if (g_lostAt >= 0 && g_fields[F_COMBATME].cur == 1 && now >= g_huntNext) {
        emitHunting(ped, s, now);
        g_huntNext = now + 2.0;
    }
}

// ---- timelines: one per locked ped ------------------------------------------------------------

void clearTimeline() {
    g_ped = Ped{};
    g_lastSample = see::Sample{};
    for (FieldState& f : g_fields) f = FieldState{};
    g_losLast = g_canSeeLast = g_lostAt = -1;
    g_haveLastSee = false;
    g_pedAnchorOk = g_playerAnchorOk = false;
}

const char* endReasonFor(const Ped& old) {  // why a followed ped stops being followed
    const engine::Handle h = toHandle(old);
    if (!engine::entity::exists(h)) return "gone";  // existence first: dead checks on a gone ped ask the game about nothing
    if (engine::ped::isKilled(h) || engine::entity::isDead(h)) return "dead";
    return "lock";  // still there: the lock moved to someone else
}

void endTimeline(const char* reason, double now) {
    if (!toHandle(g_ped).valid()) return;
    util::log("see: aware: ended (%s), d=%.1f, mark %s", reason, double(g_lastSample.dist), see::mark().c_str());
    emitRow(g_ped, g_lastSample, "ended", "-", -1, -1, -1, hiddenSecsAt(now), -1, -1, reason, now);
}

void startTimeline(const Ped& ped) {
    clearTimeline();
    g_ped = ped;
    resetAnchors(toHandle(ped), toHandle(game::me()));
    util::log("see: aware: following %llX:%llX, mark %s", (unsigned long long)ped.a, (unsigned long long)ped.b,
              see::mark().c_str());
}

// ---- summary ----------------------------------------------------------------------------------

std::string durStats(const std::vector<double>& v) {
    if (v.empty()) return "n/a";
    double mn = v[0], mx = v[0], sum = 0;
    for (double d : v) {
        if (d < mn) mn = d;
        if (d > mx) mx = d;
        sum += d;
    }
    return util::fmt("min %.1f / mean %.1f / max %.1f s (n=%d)", mn, sum / double(v.size()), mx, int(v.size()));
}

void printSummary() {
    for (const auto& kv : g_stats) {
        const Stats& st = kv.second;
        util::log("see: aware: summary %s: noticed %d, lost_sight %d, regained %d, gave_up hidden %d, visible %d, "
                  "switched %d, hunting %d; gave_up hidden sinceLos %s; regained hidden %s",
                  kv.first.c_str(), st.noticed, st.lostSight, st.regained, st.gaveUp, st.gaveUpVisible,
                  st.switched, st.hunting, durStats(st.gaveUpSecs).c_str(), durStats(st.regainedSecs).c_str());
    }
}

void turnOff() {
    if (!g_on) return;
    g_on = false;
    printSummary();
    util::log("see: aware: off");
}

// ---- the module -------------------------------------------------------------------------------

void command(const see::Args& args) {
    const std::string sub = args.empty() ? std::string() : util::lower(args[0]);
    if (sub == "on") {
        g_stats.clear();
        clearTimeline();
        g_on = true;
        g_nextPoll = 0;
        util::log("see: aware: on (needs a locked ped: see lock auto, or see lock aim to catch 'noticed')");
    } else if (sub == "off") {
        turnOff();
    } else {
        util::log("see: aware: use on|off");
    }
}

void tick(double now) {
    if (!g_on) return;
    if (!see::playerReady()) {  // your death ends the timeline; nothing is sampled against a dead you
        if (toHandle(g_ped).valid()) {
            endTimeline("playerDead", now);
            clearTimeline();
        }
        return;
    }
    const Ped ped = see::locked();
    if (!toHandle(ped).valid()) {
        if (toHandle(g_ped).valid()) {
            endTimeline(endReasonFor(g_ped), now);
            clearTimeline();
        }
        return;
    }
    if (!(toHandle(ped) == toHandle(g_ped))) {
        if (toHandle(g_ped).valid()) endTimeline(endReasonFor(g_ped), now);
        startTimeline(ped);
        g_nextPoll = 0;
    }
    if (now < g_nextPoll) return;
    g_nextPoll = now + 0.1;
    poll(ped, now);
}

void stop() { turnOff(); }

const see::Module kModule{"aware",
                          "see aware on|off (one ped's noticing/losing/forgetting timeline; 'noticed' needs see lock aim first)",
                          command, tick, stop};

}  // namespace
#endif
