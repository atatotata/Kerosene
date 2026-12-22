// Kerosene - developer lab: the shared part of the line-of-sight probes (see_probe.cpp). Lab builds only.
//
// Each probe is one file, src\see_<name>.cpp, that registers itself with a static see::Module:
//   #include "see_probe.h"
//   #ifdef KEROSENE_SEE
//   namespace { ... const see::Module kModule{"rays", "see rays on|off", command, tick, stop}; }
//   #endif
// "see <name> ..." in lab.run then reaches command() with the words after the name. command() runs on the worker fiber,
// tick() on the UI fiber every frame. Neither may WAIT inside a probe: set state in command(), do the work in tick().
#pragma once
#include "kerosene.h"

#if defined(_WIN32) && defined(KEROSENE_LAB)
#define KEROSENE_SEE 1

namespace see {
using Args = std::vector<std::string>;

struct Module {
    const char* name;   // the word after "see", lower case
    const char* usage;  // one line, shown by "see help"
    void (*command)(const Args& args);
    void (*tick)(double now);  // every frame, also while off: return at once then. May be null
    void (*stop)();            // off, and put back anything changed. Called by "see stop". May be null
    Module(const char* n, const char* u, void (*c)(const Args&), void (*t)(double), void (*s)());
};

// ---- guarded natives: false when this build lacks the native or it faulted once (then off for the session) ----
bool usable(uint64_t id);
void fault(uint64_t id, const char* name);
template <class R, class... A>
bool call(uint64_t id, const char* name, R* out, A... a) {
    if (!usable(id)) return false;
    __try {
        *out = vh::invoke<R>(id, a...);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        fault(id, name);
        return false;
    }
}
template <class... A>
bool callVoid(uint64_t id, const char* name, A... a) {
    if (!usable(id)) return false;
    __try {
        vh::invoke<void>(id, a...);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        fault(id, name);
        return false;
    }
}

// ---- rays ----
enum class Hit : uint8_t { None, Clear, World, Player, Ped, Vehicle, Object };  // None: the game gave no answer
const char* hitName(Hit h);
struct Ray {
    Hit hit = Hit::None;
    float distance = -1.f;  // from `from` to the hit, -1 without one
    engine::Vec3 at;
    engine::Handle entity;
    uint64_t model = 0;  // the hit entity's model key, 0 without one
    double ms = 0;       // what the two natives cost
};
constexpr int kRayAll = -1;  // what core uses: everything
// Synchronous. `ignore` is the entity the ray starts in. Shares no budget with core: keep it to about 12 a frame.
Ray ray(const engine::Vec3& from, const engine::Vec3& to, const Entity& ignore, int flags = kRayAll, int options = 7);

// ---- the ped being studied: one for all the probes, so their rows can be compared ----
// "see lock auto" (default): the nearest living ped fighting you, kept until it dies or is gone, then the next one.
// "see lock aim": the ped you aim at now, fighting or not. "see unlock": none.
Ped locked();        // invalid: none. Checked alive and present this frame
bool playerReady();  // you exist and are alive
bool eligible(const Entity& ped);  // living, not you, not a bodyguard

// ---- one reading of `ped` against you ----
struct Sample {
    float dist = -1;
    int canSee = -1;    // CAN_PED_IN_COMBAT_SEE_TARGET. -1 everywhere here: native off
    int losEnt = -1;    // HAS_ENTITY_CLEAR_LOS_TO_ENTITY
    int64_t cached = -1;  // CAN_PED_SEE_PED_CACHED, raw: meaning unverified
    int inCombat = 0, combatMe = 0;
    int investigating = -1;
    float seeingRange = -1;
    int crouch = -1;
    float speed = -1;
    uint32_t weatherPrev = 0, weatherNext = 0;
    int hour = 0, minute = 0;
};
Sample sample(const Ped& ped);
// The player-only readings sample() makes: your crouch flag, your speed, the weather pair and the clock. use it when
// there is no ped to pair them with (it never samples yourself as the ped), so a probe stores the same fields.
struct PlayerInfo {
    int crouch = -1;
    float speed = -1;
    uint32_t weatherPrev = 0, weatherNext = 0;
    int hour = 0, minute = 0;
};
PlayerInfo playerInfo();

// ---- what you are testing now: "see mark wall" ----
const std::string& mark();  // "-" when none

// ---- CSV: mods\Kerosene\lab\see_<name>.csv, appended to; written out about every 2 s ----
class Csv {
public:
    // columns: your own, comma separated, after the common ones (Sample, mark, session, time, ped)
    Csv(const char* name, const char* columns);
    // The file is mods\Kerosene\lab\see_<name>.csv, appended to. If an existing file's first line is not this header,
    // the old file is renamed aside (timestamp suffix) and a new one starts; rows are never appended under a wrong header.
    void row(const Ped& ped, const Sample& s, const std::string& values);  // values: matches `columns`
    void flush();
private:
    std::string name_, columns_;
    FILE* file_ = nullptr;
    bool failed_ = false;
};

void command(const Args& args);  // the words after "see"; from lab.cpp
void tick(double now);           // from lab.cpp, every frame
}  // namespace see
#endif
