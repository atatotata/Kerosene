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
    double startT = 0, nextSample = 0, restoreAt = 0;
    bool restoreDone = false, blockedSet = false, accChanged = false;
    int before = -1, setVal = -1, after = -1, restored = -1;  // restored: 1 yes, 0 no, -1 nothing to put back
    engine::Vec3 lkPos{}, startPos{};
    double tDrop = -1, tReturn = -1, returnAbs = -1, tAnyCombat = -1;
    double outSince = -1, maxOut = 0, movedMax = 0, closestLk = -1;
    int losYes = 0, losN = 0, polls = 0, shootingPolls = 0;
    see::Sample last{};
};
State g;
see::Csv g_csv{"react", "test,param,outcome,droppedAt,returnedAt,anyCombatAt,maxOut,movedMax,closestLk,losEntShare,shootingPolls,polls,beforeVal,afterVal,restored"};

void restoreOnce() {
    if (g.restoreDone) return;
    g.restoreDone = true;
    if (!g.ph.valid()) return;
    if (!engine::entity::exists(g.ph)) {  // never touch a handle that no longer exists
        if (g.kind == Kind::Block || g.kind == Kind::Accuracy || g.kind == Kind::Rate || g.kind == Kind::Loss)
            util::log("see: react: ped is gone; restore skipped");
        return;
    }
    const Entity e = toEntity(g.ph);
    switch (g.kind) {
        case Kind::Block:
            if (g.blockedSet) {
                see::callVoid(kSetBlocking, "SET_BLOCKING_OF_NON_TEMPORARY_EVENTS", e, g.before ? BOOL(TRUE) : BOOL(FALSE));
                g.blockedSet = false;
                BOOL b = FALSE;
                if (see::call(kGetBlocking, "_GET_BLOCKING_OF_NON_TEMPORARY_EVENTS", &b, e)) {
                    g.after = b != FALSE ? 1 : 0;
                    g.restored = g.after == g.before ? 1 : 0;
                }
            }
            break;
        case Kind::Accuracy:
            if (g.accChanged) {
                see::callVoid(kSetAccuracy, "SET_PED_ACCURACY", e, g.before);
                g.accChanged = false;
                int v = -1;
                if (see::call(kGetAccuracy, "GET_PED_ACCURACY", &v, e)) {
                    g.after = v;
                    g.restored = v == g.before ? 1 : 0;
                }
            }
            break;
        case Kind::Rate:  // no getter: 100 is the assumed default, stated in the log
            if (see::callVoid(kSetShootRate, "SET_PED_SHOOT_RATE", e, 100)) {
                g.after = 100;
                g.restored = 1;
                util::log("see: react: shoot rate restored to 100 (assumed default; there is no getter)");
            }
            break;
        default: break;  // loss has no getter and cannot be restored; none/clear/goto changed nothing lasting
    }
}

const char* outcomeNow() {
    if (g.tDrop < 0) return "kept_fighting";
    return g.tReturn >= 0 ? "dropped_then_returned" : "dropped";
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
    std::snprintf(vals, sizeof(vals), "%s,%d,%s,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%d,%d,%d,%d,%d", kindName(g.kind), g.param, outcome,
                  g.tDrop, g.tReturn, g.tAnyCombat, g.maxOut, g.movedMax, g.closestLk, share, g.shootingPolls, g.polls, g.before, g.after,
                  g.restored);
    g_csv.row(g.ped, g.last, vals);
    util::log("see: react: %s param %d outcome %s dropped %.2f returned %.2f anyCombat %.2f maxOut %.2f moved %.2f closestLk %.2f los %.2f "
              "shooting %d/%d before %d after %d restored %d",
              kindName(g.kind), g.param, outcome, g.tDrop, g.tReturn, g.tAnyCombat, g.maxOut, g.movedMax, g.closestLk, share,
              g.shootingPolls, g.polls, g.before, g.after, g.restored);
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

    g.ped = p;
    g.ph = h;
    g.lkPos = engine::entity::position(me);     // the last known position, recorded at the start
    g.startPos = engine::entity::position(h);
    g.startT = now;
    g.nextSample = now;
    g.restoreDone = false;
    g.blockedSet = false;
    g.accChanged = false;
    g.before = g.setVal = g.after = -1;
    g.restored = (g.kind == Kind::None || g.kind == Kind::Clear || g.kind == Kind::Goto) ? -1 : 0;
    g.tDrop = g.tReturn = g.returnAbs = g.tAnyCombat = g.outSince = -1;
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
            if (!see::callVoid(kSetBlocking, "SET_BLOCKING_OF_NON_TEMPORARY_EVENTS", e, BOOL(TRUE))) ok = false;
            else {
                g.blockedSet = true;
                ok = engine::ped::clearTasksGuarded(h);
            }
            break;
        }
        case Kind::Accuracy: {
            int v = -1;
            if (!see::call(kGetAccuracy, "GET_PED_ACCURACY", &v, e)) {
                refuse("the accuracy could not be read, so it could not be put back"); return;
            }
            g.before = v;
            if (!see::callVoid(kSetAccuracy, "SET_PED_ACCURACY", e, g.param)) ok = false;
            else {
                g.accChanged = true;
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
    if (s.combatMe == 0 && g.tDrop < 0) g.tDrop = t;
    if (s.combatMe == 1 && g.tDrop >= 0 && g.tReturn < 0) {
        g.tReturn = t;
        g.returnAbs = now;
    }
    if (s.inCombat && g.tAnyCombat < 0) g.tAnyCombat = t;
    if (s.combatMe == 0) {
        if (g.outSince < 0) g.outSince = t;
    } else if (g.outSince >= 0) {
        if (t - g.outSince > g.maxOut) g.maxOut = t - g.outSince;
        g.outSince = -1;
    }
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
    if (toHandle(see::locked()) != g.ph) {  // the lock moved off the ped we changed
        util::log("see: react: the lock changed");
        finish("cancelled", now);
        return;
    }
    if (now >= g.nextSample) poll(now);
    const double confirmFrom = timed(g.kind) ? g.restoreAt : g.startT;  // never before the restore, on timed tests
    if (g.tReturn >= 0 && now >= confirmFrom + 3.0 && now >= g.returnAbs + 3.0) { finish(outcomeNow(), now); return; }
    if (now >= g.startT + 15.0) finish(outcomeNow(), now);
}

void stopProbe() { g.stopReq = true; }  // worker fiber: tick() acts on it next frame

const see::Module kModule{"react", "see react none|clear|goto|block|accuracy [N]|loss N|rate N|cancel", command, tick, stopProbe};
}  // namespace
#endif
