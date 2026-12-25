// Kerosene - finite ped ammo, emulated (World API 1.3 ped_ammo_get / ped_ammo_set, and Riot: Finite Ammo).
//
// Why an estimate: on game build 1.0.2.1 no ammo native works on a ped's rounds (research/ammo/NOTES.md).
// _REMOVE_ALL_PED_AMMO does nothing, SET_PED_AMMO_BY_TYPE ignores lower values, GET_PED_AMMO_BY_TYPE is recorded
// stale (25 while the HUD said 26, 11) and SET_AMMO_IN_CLIP crashes the game (#115). So Kerosene keeps the count
// itself:
//   * one entry per (owner, ped): the newest ped_ammo_set replaces the ped's earlier entry, whatever weapon it
//     counted. The caps (kMaxPerAddon, kMaxCore) therefore count tracked peds. A tracked ped gets
//     SET_PED_INFINITE_AMMO_CLIP FALSE once (a ped's normal setting: it reloads, it just doesn't get a bottomless
//     clip) and is polled every 0.1 s;
//   * each poll reads two guarded things for that ped: IS_PED_SHOOTING and the weapon in hand. While the tracked gun
//     is the one in hand, a shot edge costs at least one round and continued fire costs a per-class rate times the
//     time since the last poll (handgun 3/s, SMG/rifle/MG 8/s, shotgun 1.2/s, sniper 0.7/s, a launcher 1 per shot
//     edge, anything else 4/s). Rounds are whole; the remainder is carried to the next poll;
//   * at 0, with KEROSENE_AMMO_STRIP_WHEN_EMPTY, the entry is "spent": the ped's carry class for that gun is removed
//     with _REMOVE_PED_WEAPONS_OF_TYPE (posted to the worker, as weapons.cpp clearKind runs it) and the ped falls
//     back to its other guns, melee or unarmed. A set of 0 with the flag is spent at once (the next poll strips it).
//     The strip job runs only while the ped still has that hash (guarded HAS_PED_GOT_WEAPON: no longer has it ends
//     the attempt, an unreadable read strips nothing and is retried once a second).
//     A spent entry is never refilled for the same gun by a set: untrack it first (a set without
//     KEROSENE_AMMO_FINITE, or untrack()) to resupply that gun. Without the flag the count just sits at 0 for the
//     addon to act on.
// It is an estimate: the rates are typical ones, a gun fired once per poll edge costs 1, and a resupply the addon does
// not report through ped_ammo_set is invisible. Nothing here runs for peds that are not tracked.
#include "kerosene.h"

#include <algorithm>

namespace pedammo {
namespace {
constexpr uint32_t kUnarmed = 0x5595784Fu;  // empty hands as the game reports them (the hash weapons.cpp skips)
constexpr double kPoll = 0.1;               // seconds between polls of the tracked peds
constexpr double kMaxStep = 0.5;            // a hitch (menu, load) cannot burn more than half a second of fire at once
constexpr double kStripLogEvery = 2.0;      // "out of ammo, removing ..." lines: at most one per this many seconds
constexpr double kStripRetry = 1.0;         // a strip that could not be queued is tried again no sooner than this
constexpr double kStripBusyLogEvery = 10.0; // "the queue is full" lines: at most one per this many seconds

struct Entry {
    engine::Handle ped;
    const void* owner;   // the Addon*, or nullptr for the core (Riot: Finite Ammo)
    uint32_t weapon;     // the hash being counted; 0 = waiting for a gun to appear in hand
    int32_t rounds;      // the estimate
    uint32_t flags;
    int cls;             // weapons::FireClass of `weapon`
    double frac;         // rate remainder under one round
    double lastPoll;     // last poll time
    bool firing;         // IS_PED_SHOOTING at the last poll
    bool stripped;       // ran out under the strip flag: spent for `weapon`, never refilled for it by a set
    bool posted;         // the remove job was queued, or there was no carry class to remove
    double retryAt;      // when `posted` is still false: the next time to try queueing the job
};

std::vector<Entry> g_entries;
double g_nextPoll = 0;
double g_lastStripLog = -1e9;

double rateOf(int cls) {  // rounds per second while the ped keeps shooting
    switch (cls) {
    case weapons::kFireHandgun: return 3.0;
    case weapons::kFireAuto: return 8.0;
    case weapons::kFireShotgun: return 1.2;
    case weapons::kFireSniper: return 0.7;
    case weapons::kFireLauncher: return 0.0;  // one per shooting edge
    default: return 4.0;
    }
}
// A gun in hand: not empty, not Unarmed, and not something the catalog puts in a group that doesn't fire rounds
// (melee, throwables, tools, unknown).
bool isGun(uint32_t h) { return h && h != kUnarmed && weapons::fireClass(h) != weapons::kFireOther; }
size_t countOf(const void* owner) {
    size_t n = 0;
    for (const Entry& e : g_entries)
        if (e.owner == owner) ++n;
    return n;
}
// The ped's one entry for that owner.
Entry* findByPed(engine::Handle ped, const void* owner) {
    for (Entry& e : g_entries)
        if (e.ped == ped && e.owner == owner) return &e;
    return nullptr;
}
std::string gunName(uint32_t h) {
    const std::string n = weapons::label(h);
    return n.empty() ? util::fmt("0x%08X", h) : n;
}
// As addons.cpp pedTaskable: it exists, it is a ped, it is not dead and it is not going down.
bool taskable(engine::Handle p) {
    return engine::entity::exists(p) && engine::entity::isPed(p) && !engine::entity::isDead(p) && !engine::ped::isKilled(p);
}

// Queues the remove for an entry that ran out with the strip flag. The job carries copies only (ped, weapon, owner,
// class) and checks everything again when it runs: by then the ped may be dead or gone, its owner may have dropped it,
// or a new set may have replaced the entry.
void postStrip(Entry& e, double now) {
    const int cls = carry::weaponClass(e.weapon);  // 3 long gun, 2 handgun, 1 one-of-a-kind, 0 not limited, -1 unknown
    if (cls < 1 || cls > 3) {
        e.posted = true;  // nothing to remove by class: the count just sits at 0
        if (now - g_lastStripLog >= kStripLogEvery) {
            g_lastStripLog = now;
            util::log("ped ammo: %s is out and has no carry class to remove (class %d); the count stays at 0",
                      gunName(e.weapon).c_str(), cls);
        }
        return;
    }
    if (now < e.retryAt) return;
    auto busy = [&](const char* why) {
        e.retryAt = now + kStripRetry;  // try again in a second, not on every 0.1 s poll
        if (now - g_lastStripLog >= kStripBusyLogEvery) {
            g_lastStripLog = now;
            util::log("ped ammo: %s is out; %s the worker job to remove it will be retried once a second",
                      gunName(e.weapon).c_str(), why);
        }
    };
    // 0.5.13 review follow-up: the strip removes the ped's whole carry class, which can be another gun of the same
    // class; only queue it while the ped still has this hash (guarded HAS_PED_GOT_WEAPON: 1 has it, 0 not, -1
    // unreadable). 0: nothing to strip for this entry, the attempt ends (posted, no retry). -1: not stripped,
    // retried once a second (retryAt, posted stays false) until the read answers.
    const int hasIt = engine::ped::hasWeaponStateGuarded(e.ped, e.weapon);
    if (hasIt == 0) {
        e.posted = true;
        if (now - g_lastStripLog >= kStripLogEvery) {
            g_lastStripLog = now;
            util::log("ped ammo: %s is out; the ped no longer has it, nothing to remove", gunName(e.weapon).c_str());
        }
        return;
    }
    if (hasIt < 0) {
        e.retryAt = now + kStripRetry;
        if (now - g_lastStripLog >= kStripLogEvery) {
            g_lastStripLog = now;
            util::log("ped ammo: %s is out; could not read whether the ped has it; the remove will be retried once a "
                      "second",
                      gunName(e.weapon).c_str());
        }
        return;
    }
    // A full queue would make jobs::post raise its "Busy" notice on every try, so do not call it then.
    if (jobs::queued() >= jobs::capacity()) { busy("the job queue is full;"); return; }
    const engine::Handle p = e.ped;
    const uint32_t w = e.weapon;
    const void* owner = e.owner;
    if (!jobs::post("Removing an empty gun", [p, w, owner, cls] {
            if (!taskable(p) || !owned(owner, p) || !spent(p, w, owner)) return;
            // Read again when the job runs (the ped may have dropped or swapped the gun): guarded read, 1 only;
            // 0 or -1 (unreadable) never strips, and this one-shot job ends without looping.
            if (engine::ped::hasWeaponStateGuarded(p, w) != 1) return;
            engine::ped::removeWeaponsOfTypeGuarded(p, cls);
        })) {
        busy("could not queue");
        return;
    }
    e.posted = true;
    if (now - g_lastStripLog >= kStripLogEvery) {
        g_lastStripLog = now;
        util::log("ped ammo: %s is out; removing its carry class %d", gunName(e.weapon).c_str(), cls);
    }
}
}  // namespace

int32_t set(engine::Handle ped, uint32_t weapon, int32_t total, uint32_t flags, const void* owner) {
    if (!ped.valid() || total < 0 || (flags & ~uint32_t(KEROSENE_AMMO_FINITE | KEROSENE_AMMO_STRIP_WHEN_EMPTY)))
        return KEROSENE_BAD_ARG;
    if (!(flags & KEROSENE_AMMO_FINITE)) {  // not finite: untrack the ped and leave the game alone
        untrack(ped, owner);
        return KEROSENE_OK;
    }
    Entry* e = findByPed(ped, owner);
    if (!e) {
        // The cap counts tracked peds (one entry per ped). At the cap nothing is touched, the ped isn't even given the
        // clip setting; a ped that already has its entry is always accepted, since a set replaces that entry.
        const size_t cap = owner ? size_t(kMaxPerAddon) : size_t(kMaxCore);
        if (countOf(owner) >= cap) return KEROSENE_LIMIT;
    }
    const double now = util::now();
    if (!weapon || weapon == kUnarmed) {
        weapon = engine::ped::heldWeapon(ped);
        if (!isGun(weapon)) weapon = 0;  // no gun in hand yet: wait for one (a knife or empty hands names no gun)
    }
    Entry* cur = e;
    if (e) {
        // H2: an entry that ran out and was stripped for this same gun stays spent; a set does not revive it. Untrack
        // first (set without KEROSENE_AMMO_FINITE, or untrack()) to resupply the same gun.
        if (weapon && e->weapon == weapon && e->rounds <= 0 && e->stripped) return KEROSENE_OK;
        // Otherwise the newest set replaces the ped's old entry, whatever gun it counted (one entry per ped).
        e->weapon = weapon;
        e->rounds = total;
        e->flags = flags;
        e->cls = weapon ? int(weapons::fireClass(weapon)) : int(weapons::kFireOther);
        e->frac = 0.0;
        e->lastPoll = now;
        e->firing = false;
        e->stripped = false;
        e->posted = false;
        e->retryAt = 0.0;
    } else {
        g_entries.push_back({ped, owner, weapon, total, flags,
                             weapon ? int(weapons::fireClass(weapon)) : int(weapons::kFireOther), 0.0, now,
                             false, false, false, 0.0});
        cur = &g_entries.back();
    }
    // A finite set of 0 with the strip flag is dry already: spent for this gun like an entry that fired its last
    // round, so the next poll strips it through the same postStrip path (and a later set for the same gun cannot
    // revive it). A set without the flag keeps its 0 count as before. weapon == 0 (no gun in hand yet) is left
    // unstripped here; tick() marks it spent once a gun appears in hand.
    if (weapon && total <= 0 && (flags & KEROSENE_AMMO_STRIP_WHEN_EMPTY)) {
        cur->rounds = 0;
        cur->stripped = true;
        cur->posted = false;
        cur->retryAt = 0.0;
    }
    // A ped's normal setting: it reloads, it just doesn't get a bottomless clip. The only value passed here.
    engine::ped::setInfiniteClipGuarded(ped, false);
    return KEROSENE_OK;
}

bool get(engine::Handle ped, uint32_t weapon, const void* owner, int32_t* out_total) {
    if (!ped.valid() || !weapon || weapon == kUnarmed || !out_total) return false;
    Entry* e = findByPed(ped, owner);
    if (!e) return false;
    if (e->weapon == weapon) {
        *out_total = e->rounds;
        return true;
    }
    // Tracked as "the weapon in hand" and holding `weapon` now: settle it here rather than at the next poll.
    if (e->weapon == 0 && isGun(weapon) && engine::ped::heldWeapon(ped) == weapon) {
        e->weapon = weapon;
        e->cls = int(weapons::fireClass(weapon));
        *out_total = e->rounds;
        return true;
    }
    return false;
}

bool tracked(engine::Handle ped, const void* owner) {
    const Entry* e = findByPed(ped, owner);
    return e && (e->weapon == 0 || e->rounds > 0);
}

bool spent(engine::Handle ped, uint32_t weapon, const void* owner) {
    const Entry* e = findByPed(ped, owner);
    return e && weapon && e->weapon == weapon && e->rounds <= 0 && e->stripped;
}

void untrack(engine::Handle ped, const void* owner) {
    g_entries.erase(std::remove_if(g_entries.begin(), g_entries.end(),
                                   [ped, owner](const Entry& e) { return e.ped == ped && e.owner == owner; }),
                    g_entries.end());
}

void untrackOwner(const void* owner) {
    g_entries.erase(std::remove_if(g_entries.begin(), g_entries.end(), [owner](const Entry& e) { return e.owner == owner; }),
                    g_entries.end());
}

void tick(double now) {
    if (g_entries.empty() || now < g_nextPoll) return;
    g_nextPoll = now + kPoll;
    for (size_t i = 0; i < g_entries.size();) {
        Entry& e = g_entries[i];
        // As pruneWorldPeds: a handle the game has dropped is not a live ped; the dead go too. And a ped that is alive
        // but no longer its owner's (despawned, adopted ped released, addon gone, rioter no longer tracked) gives its
        // slot back: a despawned handle can be handed out again to somebody else's ped.
        if (!engine::entity::exists(e.ped) || engine::entity::isDead(e.ped) || !owned(e.owner, e.ped)) {
            g_entries.erase(g_entries.begin() + long(i));
            continue;
        }
        const double step = e.lastPoll >= now ? 0.0 : std::min(now - e.lastPoll, kMaxStep);
        e.lastPoll = now;
        if (e.weapon == 0) {  // waiting for a gun in hand (armed with empty hands, or a rioter just given its set)
            const uint32_t h = engine::ped::heldWeapon(e.ped);
            if (!isGun(h)) {
                ++i;
                continue;
            }
            e.weapon = h;
            e.cls = weapons::fireClass(h);
            e.lastPoll = now;
        }
        if (e.rounds <= 0) {  // empty: the count sits at 0 until resupplied; a strip not yet queued is retried
            // A set at 0 with the strip flag (also one made before a gun was in hand) is dry like an entry that fired
            // its last round: strip it through the same path (set() already marks it; this covers weapon == 0 sets).
            if (!e.stripped && e.weapon != 0 && (e.flags & KEROSENE_AMMO_STRIP_WHEN_EMPTY)) {
                e.stripped = true;
                e.retryAt = 0.0;
            }
            if (e.stripped && !e.posted && now >= e.retryAt) postStrip(e, now);
            ++i;
            continue;
        }
        const uint32_t held = engine::ped::heldWeapon(e.ped);
        const bool shooting = engine::ped::isShootingGuarded(e.ped);
        if (held != e.weapon) {  // another weapon in hand: nothing is being spent on this one
            e.firing = false;
            ++i;
            continue;
        }
        double add = 0.0;
        if (shooting) {
            add = rateOf(e.cls) * step;
            if (!e.firing && add < 1.0) add = 1.0;  // at least one round per shooting edge (all a launcher gets)
        }
        e.firing = shooting;
        if (add > 0.0) {
            e.frac += add;
            const int whole = int(e.frac);
            if (whole > 0) {
                e.frac -= double(whole);
                e.rounds = whole >= e.rounds ? 0 : e.rounds - whole;
            }
        }
        if (e.rounds <= 0 && (e.flags & KEROSENE_AMMO_STRIP_WHEN_EMPTY) && !e.stripped) {
            e.rounds = 0;
            e.stripped = true;  // spent for this gun: never refilled for it by a set
            e.retryAt = 0.0;
            postStrip(e, now);
        }
        ++i;
    }
}

}  // namespace pedammo
