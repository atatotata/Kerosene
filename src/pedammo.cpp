// Kerosene - finite ped ammo, emulated (World API 1.3 ped_ammo_get / ped_ammo_set, and Riot: Finite Ammo).
//
// Why an estimate: on game build 1.0.2.1 no ammo native works on a ped's rounds (research/ammo/NOTES.md).
// _REMOVE_ALL_PED_AMMO does nothing, SET_PED_AMMO_BY_TYPE ignores lower values, GET_PED_AMMO_BY_TYPE is recorded
// stale (25 while the HUD said 26, 11) and SET_AMMO_IN_CLIP crashes the game (#115). So Kerosene keeps the count
// itself:
//   * a tracked ped gets SET_PED_INFINITE_AMMO_CLIP FALSE once (a ped's normal setting: it reloads, it just doesn't
//     get a bottomless clip) and is polled every 0.1 s;
//   * each poll reads two guarded things for that ped: IS_PED_SHOOTING and the weapon in hand. While the tracked gun
//     is the one in hand, a shot edge costs at least one round and continued fire costs a per-class rate times the
//     time since the last poll (handgun 3/s, SMG/rifle/MG 8/s, shotgun 1.2/s, sniper 0.7/s, a launcher 1 per shot
//     edge, anything else 4/s). Rounds are whole; the remainder is carried to the next poll;
//   * at 0, with KEROSENE_AMMO_STRIP_WHEN_EMPTY, the ped's carry class for that gun is removed with
//     _REMOVE_PED_WEAPONS_OF_TYPE (posted to the worker, as weapons.cpp clearKind runs it) and the ped falls back to
//     its other guns, melee or unarmed. Without the flag the count just sits at 0 for the addon to act on.
// It is an estimate: the rates are typical ones, a gun fired once per poll edge costs 1, and a resupply the addon does
// not report through ped_ammo_set is invisible. An addon resupplies by calling ped_ammo_set again (after
// ped_give_weapon). Nothing here runs for peds that are not tracked.
#include "kerosene.h"

#include <algorithm>

namespace pedammo {
namespace {
constexpr uint32_t kUnarmed = 0x5595784Fu;  // empty hands as the game reports them (the hash weapons.cpp skips)
constexpr double kPoll = 0.1;               // seconds between polls of the tracked peds
constexpr double kMaxStep = 0.5;            // a hitch (menu, load) cannot burn more than half a second of fire at once
constexpr double kStripLogEvery = 2.0;      // "out of ammo, removing ..." lines: at most one per this many seconds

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
    bool stripped;       // the strip was posted, or there was nothing to strip by class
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
Entry* find(engine::Handle ped, const void* owner, uint32_t weapon) {
    for (Entry& e : g_entries)
        if (e.ped == ped && e.owner == owner && e.weapon == weapon) return &e;
    return nullptr;
}
std::string gunName(uint32_t h) {
    const std::string n = weapons::label(h);
    return n.empty() ? util::fmt("0x%08X", h) : n;
}

void strip(Entry& e, double now) {
    e.stripped = true;
    const int cls = carry::weaponClass(e.weapon);  // 3 long gun, 2 handgun, 1 one-of-a-kind, 0 not limited, -1 unknown
    if (cls < 1 || cls > 3) {
        if (now - g_lastStripLog >= kStripLogEvery) {
            g_lastStripLog = now;
            util::log("ped ammo: %s is out and has no carry class to remove (class %d); the count stays at 0",
                      gunName(e.weapon).c_str(), cls);
        }
        return;
    }
    const engine::Handle p = e.ped;
    // The remove native waits on the game (clearKind polls frames after it): post it to the worker.
    if (!jobs::post("Removing an empty gun", [p, cls] { engine::ped::removeWeaponsOfTypeGuarded(p, cls); })) {
        e.stripped = false;  // the queue is full: try again on the next poll
        return;
    }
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
    const double now = util::now();
    if (!weapon || weapon == kUnarmed) {
        weapon = engine::ped::heldWeapon(ped);
        if (!isGun(weapon)) weapon = 0;  // no gun in hand yet: wait for one (a knife or empty hands names no gun)
    }
    Entry* e = find(ped, owner, weapon);
    if (!e && weapon) {  // an entry still waiting for its gun takes this one
        if (Entry* waiting = find(ped, owner, 0)) {
            waiting->weapon = weapon;
            waiting->cls = weapons::fireClass(weapon);
            e = waiting;
        }
    }
    if (!e) {
        const size_t cap = owner ? size_t(kMaxPerAddon) : size_t(kMaxCore);
        if (countOf(owner) >= cap) return KEROSENE_LIMIT;
        g_entries.push_back({ped, owner, weapon, total, flags,
                             weapon ? int(weapons::fireClass(weapon)) : int(weapons::kFireOther), 0.0, now, false, false});
    } else {
        e->weapon = weapon;
        e->rounds = total;
        e->flags = flags;
        e->cls = weapon ? int(weapons::fireClass(weapon)) : int(weapons::kFireOther);
        e->frac = 0.0;
        e->lastPoll = now;
        e->firing = false;
        e->stripped = false;
    }
    // A ped's normal setting: it reloads, it just doesn't get a bottomless clip. The only value passed here.
    engine::ped::setInfiniteClipGuarded(ped, false);
    return KEROSENE_OK;
}

bool get(engine::Handle ped, uint32_t weapon, const void* owner, int32_t* out_total) {
    if (!ped.valid() || !weapon || weapon == kUnarmed || !out_total) return false;
    if (Entry* e = find(ped, owner, weapon)) {
        *out_total = e->rounds;
        return true;
    }
    // A ped tracked as "the weapon in hand" that is holding `weapon` now: settle it here rather than at the next poll.
    Entry* waiting = isGun(weapon) ? find(ped, owner, 0) : nullptr;
    if (waiting && engine::ped::heldWeapon(ped) == weapon) {
        waiting->weapon = weapon;
        waiting->cls = weapons::fireClass(weapon);
        *out_total = waiting->rounds;
        return true;
    }
    return false;
}

bool tracked(engine::Handle ped, const void* owner) {
    for (const Entry& e : g_entries)
        if (e.ped == ped && e.owner == owner && (e.weapon == 0 || e.rounds > 0)) return true;
    return false;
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
        // As pruneWorldPeds: a handle the game has dropped is not a live ped. Dead ones go too, so a corpse cannot hold
        // a slot of the cap.
        if (!engine::entity::exists(e.ped) || engine::entity::isDead(e.ped)) {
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
        if (e.rounds <= 0) {  // empty: the count sits at 0 until the addon or world resupplies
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
            strip(e, now);
        }
        ++i;
    }
}

}  // namespace pedammo
