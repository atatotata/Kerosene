// Kerosene - World Timers backend (World API 1.5, worldtimers.cpp): resets open-world cooldown timers on request from
// a standalone addon (kerosene-worldtimers: gang hideout respawns, the vehicle-fence sale cooldown and daily cap,
// vendor restock timers, and all of them at once).
//
// NOT MAPPED YET for game build 1.0.2.1 (PE timestamp 1794606036): no timer address, table offset or signature has
// been found or verified for this build, so kSlots1794606036 holds no slot. reset() still validates the build and
// answers mapped = false; nothing in the game is read or written, and the World API call returns KEROSENE_ERROR.
//
// A live-session discovery pass fills in the table:
//   - the timer slots below are absolute addresses in game_scarlett_master.exe (or offsets from the module base,
//     recorded as such in `note`), each one verified in game on 1.0.2.1 before it is added;
//   - every read and write of a slot happens here, one slot at a time, and must be guarded by BOTH:
//       1. getGameVersion() == KEROSENE_GAME_BUILD (this build's table only; a different build never uses it), and
//       2. SEH (a guarded helper like the engines' guarded()/fault counter) around the dereference, because the
//          table may not exist yet (loading screen, menus, mission scripts) and a fault must never crash the game.
//   - A slot that faults is skipped and not counted; a reset only reports what it actually wrote.
// The addon side is unchanged by that pass: it calls world_timers_reset(mask) and shows the count.
#include "kerosene.h"

namespace worldtimers {
namespace {

// What a slot holds.
enum Kind : uint8_t {
    kCooldown = 0,  // a time stamp / countdown a menu or script compares against the clock; 0 means "ready now"
    kCounter = 1,   // a used / remaining count (e.g. the vehicle-fence daily cap); 0 means "fresh"
};

// One mapped timer or counter. The table is terminated by an entry with name == nullptr.
struct TimerSlot {
    const char* name;   // what it holds, e.g. "gang hideout respawn timer"; nullptr ends the table
    uint8_t group;      // kHideouts, kFences or kVendors
    uint8_t kind;       // Kind
    uint8_t size;       // bytes to clear at `address` (1, 2 or 4)
    uint8_t reserved;
    uintptr_t address;  // absolute address in game_scarlett_master.exe; 0: not mapped yet
    const char* note;   // where it was found and how it was verified (discovery notes)
};

// Timer slots found for game build 1.0.2.1 (PE timestamp 1794606036). Empty until the discovery pass: add one entry
// per timer/counter. No placeholder addresses: an unmapped slot is simply absent from the list.
const TimerSlot kSlots1794606036[] = {
    { nullptr, 0, kCooldown, 0, 0, 0, nullptr },
};

// One entry per game build a timer table is known for (build = getGameVersion(), the executable's PE timestamp).
struct BuildTable {
    uint32_t build;
    const char* name;    // "1.0.2.1"
    const TimerSlot* slots;
};

const BuildTable kBuilds[] = {
    { KEROSENE_GAME_BUILD, "1.0.2.1", kSlots1794606036 },
};

// The slot table for the running build, or nullptr when this build has none (or the game reported another one).
const TimerSlot* slotsForBuild() {
    const uint32_t ver = getGameVersion();
    if (ver != KEROSENE_GAME_BUILD) return nullptr;  // only the build the table was verified on
    for (const BuildTable& b : kBuilds)
        if (b.build == ver) return b.slots;
    return nullptr;
}

// One throttled line per reset call at most (an addon may call in a loop): the outcome and, while unmapped, why.
void logReset(uint32_t mask, int total, const Report& r) {
    static double lastAt = -1e9;
    const double now = util::now();
    if (now - lastAt < 1.0) return;  // at most one worldtimers line per second
    lastAt = now;
    if (!r.mapped)
        util::log("worldtimers: reset mask 0x%X -> %d (hideout %d, fence %d, vendor %d) [timer map not yet available for game build %u]",
                  mask, total, r.hideouts, r.fences, r.vendors, getGameVersion());
    else
        util::log("worldtimers: reset mask 0x%X -> %d (hideout %d, fence %d, vendor %d)", mask, total, r.hideouts, r.fences,
                  r.vendors);
}

// Adds one reset to the report's per-group tally.
void count(Report& r, uint8_t group) {
    switch (group) {
    case kHideouts: ++r.hideouts; break;
    case kFences: ++r.fences; break;
    case kVendors: ++r.vendors; break;
    default: break;
    }
}

// SEH-guarded clear of `size` bytes at `address` to 0. Returns false (slot skipped, not counted) when the address
// does not exist yet or the write faults: a fault must never crash the game. Plain data only: no objects with
// destructors here, so __try/__except is allowed under /EHsc.
bool clearGuarded(uintptr_t address, uint8_t size) {
    __try {
        switch (size) {
        case 1: *reinterpret_cast<volatile uint8_t*>(address) = 0; break;
        case 2: *reinterpret_cast<volatile uint16_t*>(address) = 0; break;
        case 4: *reinterpret_cast<volatile uint32_t*>(address) = 0; break;
        default: return false;
        }
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

}  // namespace

int reset(uint32_t mask, Report* report) {
    Report r;
    const uint32_t m = (mask & kAll) ? kMask : mask;  // 8 (all groups) includes every group
    const TimerSlot* slots = slotsForBuild();

    // Mapped: this build has a slot table and at least one slot for the groups the mask asks for.
    for (const TimerSlot* s = slots; s && s->name; ++s) {
        if ((m & s->group) && s->address && s->size) {
            r.mapped = true;
            break;
        }
    }

    // Clear the mapped slots the mask asks for, one at a time, each under SEH (clearGuarded). slotsForBuild()
    // already required getGameVersion() == KEROSENE_GAME_BUILD (this build's table only). A slot that faults is
    // skipped and not counted: the result only reports what was actually written. No slot is mapped yet, so this
    // does nothing today and r.mapped is false.
    if (r.mapped) {
        for (const TimerSlot* s = slots; s && s->name; ++s) {
            if (!(m & s->group) || !s->address || !s->size) continue;
            if (clearGuarded(s->address, s->size)) count(r, s->group);
        }
    }

    const int total = r.hideouts + r.fences + r.vendors;
    logReset(mask, total, r);
    if (report) *report = r;
    return total;
}

}  // namespace worldtimers
