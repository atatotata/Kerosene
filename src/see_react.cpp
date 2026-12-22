// Kerosene - developer lab: probe 5, "react": which one change to one hostile ped makes it lose you, and how soon it fights again. Lab builds only.
//
//   see react none          baseline: watch only
//   see react clear         CLEAR_PED_TASKS once
//   see react goto          clear, then walk to your position at the start (the last known position)
//   see react block         block non-temporary events for 5 s (the old value is read first and put back), clearing tasks
//   see react accuracy [N]  SET_PED_ACCURACY N (default 5) for 10 s, old value put back
//   see react loss N        SET_PED_TARGET_LOSS_RESPONSE N (0..3); there is no getter, so it is never put back
//   see react rate N        SET_PED_SHOOT_RATE N for 10 s, then put back to 100 (assumed default; there is no getter)
//   see react cancel        end the running test now, putting back whatever was changed
//
// TASK_INVESTIGATE is deliberately left out: two of its arguments are unknown.
// command() only validates and queues; every ped change happens in tick() on the UI fiber.
// Do not reload plugins during a test: the change is put back by this code, so end a test with
// "see react cancel" (or "see stop") before reloading.
//
// The restored column: 1 = put back and verified by reading it back, 2 = set to the assumed default and
// not verified (rate; there is no getter), 0 = not put back or could not be verified, -1 = nothing to put back.
// A drop or return counts only after 2 consecutive polls say so, stamped at the first of the pair; the tracked
// state is the confirmed one, and the early finish needs it unbroken for 3 s.
// Outcomes: kept_fighting, dropped_then_returned, dropped_again (it came back, then dropped you again),
// dropped (it also stopped fighting anyone), switched (it dropped you but never left combat with anyone),
// not_fighting (it never fought you in the test), player_changed (you became a different ped and the test ended).
#include "see_probe.h"

#ifdef KEROSENE_SEE
namespace {
// Native ids copied from sdk\vicehook\inc\natives.h.
constexpr uint64_t kGetBlocking = 0x0FCD5772D974C514ull;   // _GET_BLOCKING_OF_NON_TEMPORARY_EVENTS
constexpr uint64_t kSetBlocking = 0x9268240B607556B2ull;   // SET_BLOCKING_OF_NON_TEMPORARY_EVENTS
constexpr uint64_t kGetAccuracy = 0x1343F329C80B52A9ull;   // GET_PED_ACCURACY
constexpr uint64_t kSetAccuracy = 0xE2B62149851047A3ull;   // SET_PED_ACCURACY
constexpr uint64_t kSetShootRate = 0x66F8AD239EB25FDDull;  // SET_PED_SHOOT_RATE
constexpr uint64_t kSetTargetLoss = 0x67DC25B5F8FC46F8ull; // SET_PED_TARGET_LOSS_RESPONSE
constexpr uint64_t kClearTasks = 0xE9500D321E10C3EDull;    // CLEAR_PED_TASKS (clearTasksGuarded runs it)
constexpr uint64_t kGoToCoord = 0x8705C177A43BB734ull;     // TASK_GO_TO_COORD_ANY_MEANS (goToCoord runs it)

enum class Kind { None, Clear, Goto, Block, Accuracy, Loss, Rate };
const char* kindName(Kind k) {
    switch (k) {
        case Kind::Clear: return "clear";
        case Kind::Goto: return "goto";
        case Kind::Block: return "block";
        case Kind::Accuracy: return "accuracy";
        case Kind::Loss: return "loss";
        case Kind::Rate: return "rate";
        default: return "none";
    }
}
bool hasParam(Kind k) { return k == Kind::Accuracy || k == Kind::Loss || k == Kind::Rate; }
bool timed(Kind k) { return k == Kind::Block || k == Kind::Accuracy || k == Kind::Rate; }

struct State {
    bool pending = false, cancelReq = false, stopReq = false;
    Kind pendKind = Kind::None;
    int pendParam = -1;

    bool running = false;
    Kind kind = Kind::None;
    int param = -1;
    Ped ped{};                  // the ped we changed, kept for the restore; never re-read see::locked() for it
    engine::Handle ph{};
    engine::Handle player{};    // the player handle at the start: if it changes the test ends player_changed
    double startT = 0, nextSample = 0, restoreAt = 0;
    bool restoreDone = false, blockedSet = false, accChanged = false;
    int before = -1, setVal = -1, after = -1, restored = -1;  // restored: 1 verified, 2 assumed default, 0 no, -1 nothing
    engine::Vec3 lkPos{}, startPos{};
    double tDrop = -1, tReturn = -1, returnAbs = -1, tLeftCombat = -1, tAnyCombat = -1;
    double outSince = -1, maxOut = 0, movedMax = 0, closestLk = -1;
    bool sawCombatMe = false, sawAnyCombat = false, pendingDropSet = false, pendingReturnSet = false, pendingLeftSet = false,
         pendingAnySet = false;
    double pendDropAt = -1, pendReturnAt = -1, pendLeftAt = -1, pendAnyAt = -1;
    bool confirmedWithMe = false, confirmedAny = false;  // the confirmed state (needs 2 polls to change), for the early finish
    double withMeSince = -1;                              // when it last became true and stayed true
    int drops = 0;                                        // confirmed drops of you (droppedAt/returnedAt keep the first)
    int losYes = 0, losN = 0, polls = 0, shootingPolls = 0;
    see::Sample last{};
};
State g;
see::Csv g_csv{"react", "test,param,outcome,droppedAt,returnedAt,leftCombatAt,anyCombatAt,maxOut,movedMax,closestLk,losEntShare,shootingPolls,polls,beforeVal,afterVal,restored,drops"};

void restoreOnce() {
    if (g.restoreDone) return;
    g.restoreDone = true;
    if (!g.ph.valid()) return;
    if (!engine::entity::exists(g.ph)) {  // never touch a handle that no longer exists
        if (g.kind == Kind::Block || g.kind == Kind::Accuracy || g.kind == Kind::Rate || g.kind == Kind::Loss) {
            util::log("see: react: ped is gone; restore skipped, so the ped may keep the changed value");
            g.restored = 0;
        }
        return;
    }
    if (g.ph == toHandle(game::me())) {  // you became the tested ped: never write to your own ped
        if (g.kind == Kind::Block || g.kind == Kind::Accuracy || g.kind == Kind::Rate || g.kind == Kind::Loss) {
            util::log("see: react: the tested ped is now your own ped; restore skipped, so it may keep the changed value");
            g.restored = 0;
        }
        return;
    }
    const Entity e = toEntity(g.ph);
    switch (g.kind) {
        case Kind::Block:
            if (g.blockedSet) {
                g.blockedSet = false;
                if (!see::callVoid(kSetBlocking, "SET_BLOCKING_OF_NON_TEMPORARY_EVENTS", e, g.before ? BOOL(TRUE) : BOOL(FALSE))) {
                    util::log("see: react: the blocking events could not be put back (the native faulted or is off); the ped may keep the changed value");
                    g.restored = 0;
                    break;
                }
                BOOL b = FALSE;
                if (see::call(kGetBlocking, "_GET_BLOCKING_OF_NON_TEMPORARY_EVENTS", &b, e)) {
                    g.after = b != FALSE ? 1 : 0;
                    g.restored = g.after == g.before ? 1 : 0;
                    if (!g.restored) util::log("see: react: blocking read-back is %d, wanted %d (before %d)", g.after, g.before, g.before);
                } else {
                    g.restored = 0;
                    util::log("see: react: blocking read-back failed (wanted %d, before %d)", g.before, g.before);
                }
            }
            break;
        case Kind::Accuracy:
            if (g.accChanged) {
                g.accChanged = false;
                if (!see::callVoid(kSetAccuracy, "SET_PED_ACCURACY", e, g.before)) {
                    util::log("see: react: the accuracy could not be put back (the native faulted or is off); the ped may keep the changed value");
                    g.restored = 0;
                    break;
                }
                int v = -1;
                if (see::call(kGetAccuracy, "GET_PED_ACCURACY", &v, e)) {
                    g.after = v;
                    g.restored = v == g.before ? 1 : 0;
                    if (!g.restored) util::log("see: react: accuracy read-back is %d, wanted %d (before %d)", g.after, g.before, g.before);
                } else {
                    g.restored = 0;
                    util::log("see: react: accuracy read-back failed (wanted %d, before %d)", g.before, g.before);
                }
            }
            break;
        case Kind::Rate:  // no getter: 100 is the assumed default, stated in the log; restored 2 means not verified
            if (see::callVoid(kSetShootRate, "SET_PED_SHOOT_RATE", e, 100)) {
                g.after = 100;
                g.restored = 2;
                util::log("see: react: shoot rate set to 100 (assumed default; there is no getter, so this is not verified)");
            } else {
                util::log("see: react: the shoot rate could not be put back (the native faulted or is off); the ped may keep the changed value");
                g.restored = 0;
            }
            break;
        default: break;  // loss has no getter and cannot be restored; none/clear/goto changed nothing lasting
    }
}

const char* outcomeNow() {
    if (!g.confirmedWithMe && g.tDrop < 0) return "not_fighting";  // never confirmed (2 polls) as fighting you
    if (!g.confirmedWithMe) {  // out of combat with you at the end, confirmed
        if (g.tReturn >= 0) return "dropped_again";  // it came back, then dropped you again
        return g.tLeftCombat < 0 ? "switched" : "dropped";  // switched: still fighting someone
    }
    return g.tDrop >= 0 ? "dropped_then_returned" : "kept_fighting";
}

void finish(const char* outcome, double now) {
    if (!g.running) return;
    restoreOnce();
    if (g.outSince >= 0) {
        const double span = (now - g.startT) - g.outSince;
        if (span > g.maxOut) g.maxOut = span;
        g.outSince = -1;
    }
    const double share = g.losN > 0 ? double(g.losYes) / double(g.losN) : -1.0;
    char vals[512];
    std::snprintf(vals, sizeof(vals), "%s,%d,%s,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%d,%d,%d,%d,%d,%d", kindName(g.kind), g.param, outcome,
                  g.tDrop, g.tReturn, g.tLeftCombat, g.tAnyCombat, g.maxOut, g.movedMax, g.closestLk, share, g.shootingPolls, g.polls,
                  g.before, g.after, g.restored, g.drops);
    g_csv.row(g.ped, g.last, vals);
    util::log("see: react: %s param %d outcome %s dropped %.2f returned %.2f leftCombat %.2f anyCombat %.2f maxOut %.2f moved %.2f "
              "closestLk %.2f los %.2f shooting %d/%d before %d after %d restored %d drops %d",
              kindName(g.kind), g.param, outcome, g.tDrop, g.tReturn, g.tLeftCombat, g.tAnyCombat, g.maxOut, g.movedMax, g.closestLk, share,
              g.shootingPolls, g.polls, g.before, g.after, g.restored, g.drops);
    g.running = false;
}

void refuse(const char* why) {
    util::log("see: react: refused: %s", why);
    g.running = false;
}

void startTest(double now) {
    g.pending = false;
    g.kind = g.pendKind;
    g.param = g.pendParam;
    const Ped p = see::locked();
    if (!toHandle(p).valid()) { refuse("there is no locked ped"); return; }
    if (!see::playerReady()) { refuse("the player is not ready"); return; }
    if (!see::eligible(p)) { refuse("the locked ped is not eligible (dead, gone, you, or a bodyguard)"); return; }
    const engine::Handle h = toHandle(p);
    if (engine::ped::inAnyVehicle(h)) { refuse("the ped is in a vehicle"); return; }
    const engine::Handle me = toHandle(game::me());
    if (g.kind != Kind::None && !engine::ped::inCombatWith(h, me)) { refuse("the ped is not fighting you"); return; }
    if (g.kind != Kind::None) {  // interventions only ever change a street ped: never a mission/scene cast member or your own characters
        if (!game::streetEntity(p)) { refuse("the ped is a mission or scripted-scene ped, not a street ped"); return; }
        if (toHandle(game::basePed()) == h) { refuse("the ped is your story character"); return; }
        if (engine::ped::isPlayer(h)) { refuse("the ped is a player ped"); return; }
        const uint64_t setter = g.kind == Kind::Block ? kSetBlocking
                                : g.kind == Kind::Accuracy ? kSetAccuracy
                                : g.kind == Kind::Loss ? kSetTargetLoss
                                : g.kind == Kind::Rate ? kSetShootRate
                                : g.kind == Kind::Goto ? kGoToCoord
                                : kClearTasks;
        if (!see::usable(setter)) { refuse("the native this test sets is switched off or faulted"); return; }
    }

    g.ped = p;
    g.ph = h;
    g.player = me;
    g.lkPos = engine::entity::position(me);     // the last known position, recorded at the start
    g.startPos = engine::entity::position(h);
    g.startT = now;
    g.nextSample = now;
    g.restoreDone = false;
    g.blockedSet = false;
    g.accChanged = false;
    g.before = g.setVal = g.after = -1;
    g.restored = (g.kind == Kind::None || g.kind == Kind::Clear || g.kind == Kind::Goto) ? -1 : 0;
    g.tDrop = g.tReturn = g.returnAbs = g.tLeftCombat = g.tAnyCombat = g.outSince = -1;
    g.sawCombatMe = g.sawAnyCombat = g.pendingDropSet = g.pendingReturnSet = g.pendingLeftSet = g.pendingAnySet = false;
    g.pendDropAt = g.pendReturnAt = g.pendLeftAt = g.pendAnyAt = -1;
    g.confirmedWithMe = g.kind != Kind::None;  // B1: the check just proved it fights you, so an instant drop still counts
    g.confirmedAny = g.kind != Kind::None;
    g.withMeSince = g.kind != Kind::None ? now : -1;
    g.drops = 0;
    g.maxOut = g.movedMax = 0;
    g.closestLk = engine::dist(g.startPos, g.lkPos);
    g.losYes = g.losN = g.polls = g.shootingPolls = 0;
    g.last = see::Sample{};
    g.restoreAt = g.startT + (g.kind == Kind::Block ? 5.0 : (timed(g.kind) ? 10.0 : 0.0));
    g.running = true;

    const Entity e = toEntity(h);
    bool ok = true;
    switch (g.kind) {
        case Kind::None: break;
        case Kind::Clear: ok = engine::ped::clearTasksGuarded(h); break;
        case Kind::Goto:  // walk speed 2.5: the value bodyguards patrol at (kPatrolSpeed in bodyguards.cpp)
            ok = engine::ped::clearTasksGuarded(h) && engine::ped::goToCoord(h, g.lkPos, 2.5f);
            break;
        case Kind::Block: {
            BOOL b = FALSE;
            if (!see::call(kGetBlocking, "_GET_BLOCKING_OF_NON_TEMPORARY_EVENTS", &b, e)) {
                refuse("the blocking value could not be read, so it could not be put back"); return;
            }
            g.before = b != FALSE ? 1 : 0;
            g.blockedSet = true;  // before the set: a fault part-way may still have written the value
            if (!see::callVoid(kSetBlocking, "SET_BLOCKING_OF_NON_TEMPORARY_EVENTS", e, BOOL(TRUE))) ok = false;
            else ok = engine::ped::clearTasksGuarded(h);
            break;
        }
        case Kind::Accuracy: {
            int v = -1;
            if (!see::call(kGetAccuracy, "GET_PED_ACCURACY", &v, e)) {
                refuse("the accuracy could not be read, so it could not be put back"); return;
            }
            g.before = v;
            g.accChanged = true;  // before the set: a fault part-way may still have written the value
            if (!see::callVoid(kSetAccuracy, "SET_PED_ACCURACY", e, g.param)) ok = false;
            else {
                int rb = -1;
                if (see::call(kGetAccuracy, "GET_PED_ACCURACY", &rb, e)) g.setVal = rb;  // read back: did it stick?
            }
            break;
        }
        case Kind::Loss:
            if (!see::callVoid(kSetTargetLoss, "SET_PED_TARGET_LOSS_RESPONSE", e, g.param)) ok = false;
            else util::log("see: react: target loss response set to %d; there is no getter, so it cannot be restored", g.param);
            break;
        case Kind::Rate: ok = see::callVoid(kSetShootRate, "SET_PED_SHOOT_RATE", e, g.param); break;
    }
    if (!ok) {
        util::log("see: react: the intervention itself failed (a native faulted or is off)");
        finish("fault", now);
        return;
    }
    if (g.kind == Kind::Accuracy)
        util::log("see: react: accuracy %d -> %d (read back %d, stuck %s) for 10 s", g.before, g.param, g.setVal, g.setVal == g.param ? "yes" : "no");
    util::log("see: react: %s%s%d started on ped %llX:%llX, %.1f m away; watching 15 s", kindName(g.kind),
              hasParam(g.kind) ? " " : "", hasParam(g.kind) ? g.param : 0, (unsigned long long)g.ped.a, (unsigned long long)g.ped.b,
              g.closestLk);
}

void poll(double now) {
    const double t = now - g.startT;
    const see::Sample s = see::sample(g.ped);
    g.last = s;
    ++g.polls;
    if (engine::ped::isShootingGuarded(g.ph)) ++g.shootingPolls;
    const engine::Vec3 pos = engine::entity::position(g.ph);
    const double moved = engine::dist(pos, g.startPos);
    if (moved > g.movedMax) g.movedMax = moved;
    const double toLk = engine::dist(pos, g.lkPos);
    if (g.closestLk < 0 || toLk < g.closestLk) g.closestLk = toLk;
    if (s.losEnt >= 0) {
        ++g.losN;
        if (s.losEnt) ++g.losYes;
    }
    // Each change needs 2 consecutive polls saying so, stamped at the first of the pair. combatMe drives the
    // confirmed state: a confirmed return closes the out-span (at the pending stamp) and a later confirmed
    // drop reopens it; droppedAt/returnedAt keep the first times, drops counts every confirmed drop.
    if (s.combatMe == 1) {
        g.sawCombatMe = true;
        g.pendingDropSet = false;
        if (!g.confirmedWithMe) {
            if (!g.pendingReturnSet) {
                g.pendingReturnSet = true;
                g.pendReturnAt = t;
            } else {
                const double back = g.pendReturnAt;
                if (g.tDrop >= 0 && g.tReturn < 0) {
                    g.tReturn = back;
                    g.returnAbs = g.startT + back;
                }
                if (g.outSince >= 0) {
                    if (back - g.outSince > g.maxOut) g.maxOut = back - g.outSince;
                    g.outSince = -1;
                }
                g.confirmedWithMe = true;
                g.withMeSince = back;
                g.pendingReturnSet = false;
            }
        }
    } else if (s.combatMe == 0) {
        g.pendingReturnSet = false;
        if (g.confirmedWithMe) {
            if (!g.pendingDropSet) {
                g.pendingDropSet = true;
                g.pendDropAt = t;
            } else {
                const double out = g.pendDropAt;
                ++g.drops;
                if (g.tDrop < 0) g.tDrop = out;  // first times only; later drops only count
                g.outSince = out;
                g.confirmedWithMe = false;
                g.withMeSince = -1;
                g.pendingReturnSet = false;
                g.pendingDropSet = false;
            }
        }
    } else g.pendingReturnSet = g.pendingDropSet = false;
    if (s.inCombat == 1) {
        g.sawAnyCombat = true;
        g.pendingLeftSet = false;
        if (!g.confirmedAny) {
            if (!g.pendingAnySet) {
                g.pendingAnySet = true;
                g.pendAnyAt = t;
            } else {
                if (g.tLeftCombat >= 0 && g.tAnyCombat < 0) g.tAnyCombat = g.pendAnyAt;
                g.confirmedAny = true;
                g.pendingAnySet = false;
            }
        }
    } else if (s.inCombat == 0) {
        g.pendingAnySet = false;
        if (g.confirmedAny) {
            if (!g.pendingLeftSet) {
                g.pendingLeftSet = true;
                g.pendLeftAt = t;
            } else {
                if (g.tLeftCombat < 0) g.tLeftCombat = g.pendLeftAt;
                g.confirmedAny = false;
                g.pendingLeftSet = false;
            }
        }
    } else g.pendingAnySet = g.pendingLeftSet = false;
    g.nextSample = now + 0.1;
}

bool parseNum(const std::string& s, int lo, int hi, int* out) {
    if (s.empty()) return false;
    char* end = nullptr;
    const long v = strtol(s.c_str(), &end, 10);
    if (end == s.c_str() || *end != '\0' || v < lo || v > hi) return false;
    *out = int(v);
    return true;
}

void command(const see::Args& args) {  // worker fiber: syntax only, no ped calls here
    if (args.empty()) {
        util::log("see: react: use none | clear | goto | block | accuracy [N] | loss N | rate N | cancel");
        return;
    }
    const std::string sub = util::lower(args[0]);
    if (sub == "cancel") {
        if (g.running || g.pending) {
            g.cancelReq = true;
            util::log("see: react: cancel queued");
        } else util::log("see: react: nothing is running");
        return;
    }
    Kind k;
    int param = -1;
    if (sub == "none") k = Kind::None;
    else if (sub == "clear") k = Kind::Clear;
    else if (sub == "goto") k = Kind::Goto;
    else if (sub == "block") k = Kind::Block;
    else if (sub == "accuracy") {
        k = Kind::Accuracy;
        param = 5;
        if (args.size() > 1 && !parseNum(args[1], 0, 100, &param)) { util::log("see: react: accuracy needs a number in 0..100"); return; }
    } else if (sub == "loss") {
        k = Kind::Loss;
        if (args.size() < 2 || !parseNum(args[1], 0, 3, &param)) { util::log("see: react: loss needs a number in 0..3"); return; }
    } else if (sub == "rate") {
        k = Kind::Rate;
        if (args.size() < 2 || !parseNum(args[1], 0, 100, &param)) { util::log("see: react: rate needs a number in 0..100"); return; }
    } else {
        util::log("see: react: use none | clear | goto | block | accuracy [N] | loss N | rate N | cancel");
        return;
    }
    if (g.running || g.pending) {
        util::log("see: react: a test is already running; cancel it first");
        return;
    }
    g.pendKind = k;
    g.pendParam = param;
    g.pending = true;
}

void tick(double now) {  // UI fiber, every frame; returns at once when idle
    if (g.stopReq || g.cancelReq) {
        const bool byStop = g.stopReq;
        g.stopReq = g.cancelReq = false;
        if (g.running) {
            util::log("see: react: %s", byStop ? "stopped by see stop" : "cancelled");
            finish("cancelled", now);
        } else if (g.pending) {
            g.pending = false;
            util::log("see: react: queued test discarded");
        }
        return;
    }
    if (g.pending && !g.running) startTest(now);
    if (!g.running) return;
    if (timed(g.kind) && !g.restoreDone && now >= g.restoreAt) restoreOnce();
    if (!engine::entity::exists(g.ph)) { finish("ped_gone", now); return; }
    if (engine::entity::isDead(g.ph) || engine::ped::isKilled(g.ph)) { finish("ped_dead", now); return; }
    if (!see::playerReady()) { finish("player_dead", now); return; }
    if (toHandle(game::me()) != g.player) {  // you became a different ped (or the tested handle is now you)
        util::log("see: react: the player ped changed");
        finish("player_changed", now);
        return;
    }
    if (toHandle(see::locked()) != g.ph) {  // the lock moved off the ped we changed
        util::log("see: react: the lock changed");
        finish("cancelled", now);
        return;
    }
    if (now >= g.nextSample) poll(now);
    const double confirmFrom = timed(g.kind) ? g.restoreAt : g.startT;  // never before the restore, on timed tests
    // early finish: combat with you confirmed and unbroken for 3 s (any new confirmed drop restarts the wait)
    if (g.confirmedWithMe && g.withMeSince >= 0 && g.tReturn >= 0 && now >= confirmFrom + 3.0 && now >= g.startT + g.withMeSince + 3.0) {
        finish(outcomeNow(), now);
        return;
    }
    if (now >= g.startT + 15.0) finish(outcomeNow(), now);
}

void stopProbe() {  // worker fiber, like command(): a queued test is dropped here, where it was queued
    // A running test is left alone so tick() finishes it properly next frame (restore, row, log); it then refuses a
    // new test in command() until that frame has landed. A pending-but-not-started test is cleared directly, so
    // "see stop" followed by "see react X" in the same file starts X instead of losing it to a leftover stop flag.
    g.pending = false;
    if (!g.running) g.stopReq = false;
    else g.stopReq = true;
}

const see::Module kModule{"react", "see react none|clear|goto|block|accuracy [N]|loss N|rate N|cancel", command, tick, stopProbe};
}  // namespace
#endif
