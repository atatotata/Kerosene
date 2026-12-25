// Indoor floor placement (World API 1.20): the decisions findSpawnPoint (addons.cpp) makes when an AVOID_ROOF foot query
// runs while the player is under a roof. Pure functions only, so tests/indoor_spawn_test.cpp checks them without the game.
//
// What the native probes can tell (see addons.cpp, engine_vicehook.cpp):
//  - the player's origin is kFeet (1.0 m) above his soles; a downward ground probe started at feet + kProbeAbovePlayer
//    finds his own floor (under him, and at each candidate). Never z=1000: from the sky that answers the roof indoors;
//  - GET_INTERIOR_FROM_COLLISION at a candidate's chest is its interior id (0 = none reported);
//  - a chest-height line-of-sight shape test from the player to the candidate; clear means no wall between them. A
//    probe only counts when GET_SHAPE_TEST_RESULT finished it (status 2): status 0/1 is not a clear line;
//  - the z=1000 ground probe at the candidate: kRoofClear or more above the floor means a roof overhead;
//  - headroom (one vertical probe over the candidate) and four horizontal chest-height wall probes.
// The evidence that a candidate is in the player's building, strongest first:
//  1. SameInterior: the candidate's collision interior is the player's own interior id (no shape test needed).
//  2. LineOfSight: clear chest-height line from the player and an interior id of its own at the candidate (a
//     neighbouring room of a multi-room building with a different id).
//  3. RoofAndLineOfSight: clear chest-height line from the player and a roof overhead at the candidate, when collision
//     reports no interior id there (buildings with no interior id at all, id 0 under a roof, or interior natives that
//     faulted and left only the roof test). A street point seen through an open door has no roof overhead.
// Anything else is Rejected (counted as "interior" in the reject tally).
#ifndef KEROSENE_INDOOR_SPAWN_H
#define KEROSENE_INDOOR_SPAWN_H

#include <cmath>

namespace indoor {

constexpr float kFeet = 1.0f;              // the ped's origin sits this far above the soles (player.cpp kFeet)
constexpr float kFloorTol = 1.5f;          // a floor this far from the player's feet is the same floor
constexpr float kProbeAbovePlayer = 1.5f;  // low floor probes start this far above the feet
constexpr float kRoofClear = 2.2f;         // a roof at least this far above the candidate floor counts as cover overhead
constexpr float kChest = 0.95f;            // chest height above a floor, for the line-of-sight and wall probes
constexpr float kHeadLow = 0.35f;          // headroom probe: from just above the floor ...
constexpr float kHeadHigh = 1.85f;         // ... to just above standing height
constexpr float kWallReach = 0.5f;         // wall probe length
constexpr float kWallNear = 0.4f;          // a wall hit closer than this counts as touching
constexpr int kWallRays = 4;
constexpr int kWallBlockHits = 3;          // this many of four rays touching = inside a wall or prop
constexpr float kStreetAgree = 0.75f;      // top and low ground probes must give the same surface within this
constexpr float kStreetLevelTol = 3.f;     // the nearest vehicle node's height must be this close to that surface
constexpr float kStreetAvoidRoad = 4.f;    // AVOID_ROAD: a street fallback this close to a vehicle node is a road point
constexpr int kIndoorProbeBudget = 48;     // placement (shape) probes one indoor search may spend in all
constexpr int kIndoorNearReserve = 24;     // ... of which the indoor ring phase must leave this many for the near phases
constexpr int kIndoorProbesPerCandidate = 6;  // one chest line + one headroom + four wall rays
constexpr double kSpawnBudgetS = 0.8;      // seconds one find_spawn_point may take (addons.cpp kSpawnBudget)
constexpr double kStreetTimeReserve = 0.25;  // kept back from an indoor search when a street fallback may follow it
constexpr float kIndoorMinAvoid = 3.f;     // the relaxed indoor passes never come closer to the player than this
constexpr int kIndoorAvoidSteps = 3;       // clearances tried indoors: avoid_player, min(avoid, 5 m), min(avoid, 3 m)
constexpr float kAvoidCaps[kIndoorAvoidSteps] = {1.0e9f, 5.f, 3.f};
constexpr float kIndoorSepMin = 1.2f;      // live occupancy radius indoors (from min_separation), at least ...
constexpr float kIndoorSepMax = 2.f;       // ... and at most this
constexpr double kIndoorMemoryS = 5.0;     // an indoor placement this young still counts as occupied
constexpr int kIndoorWaitEvery = 2;        // WAIT(0) before every second full candidate (spreads the shape tests)

inline float feetFromOrigin(float originZ) { return originZ - kFeet; }

// The player's floor: the downward probe started just above his feet when it answers near them; otherwise the origin
// minus kFeet (the sole height).
enum class PlayerFloor : unsigned char { Probed, Origin };
inline PlayerFloor playerFloor(bool answered, float probeZ, float feetZ, float* floor) {
    if (answered && std::isfinite(probeZ) && std::fabs(probeZ - feetZ) <= kFloorTol) {
        if (floor) *floor = probeZ;
        return PlayerFloor::Probed;
    }
    if (floor) *floor = feetZ;
    return PlayerFloor::Origin;
}

enum class FloorVerdict : unsigned char { Ok, NoFloor, Height };
// The low floor probe answered with floorZ (compared against the player's feet): Ok when it is the player's floor,
// Height when it is another level (the roof, a lower floor, the street), NoFloor when nothing was found or the value
// is not finite.
inline FloorVerdict floorVerdict(bool answered, float floorZ, float playerFeetZ) {
    if (!answered || !std::isfinite(floorZ)) return FloorVerdict::NoFloor;
    if (std::fabs(floorZ - playerFeetZ) > kFloorTol) return FloorVerdict::Height;
    return FloorVerdict::Ok;
}

// Shape probe answers: only status 2 is a finished probe (GET_SHAPE_TEST_RESULT status 0/1 = still pending; losProbeCore
// sets answered for any status, so either alone is not an answer).
inline bool probeFinished(bool answered, int status) { return answered && status == 2; }
inline bool probeClear(bool answered, int status, bool hit) { return probeFinished(answered, status) && !hit; }

// Which path a query may take. Outdoor everywhere unless AVOID_ROOF, a known player, a foot query and a roof above
// the player (ground probe from z=1000 above his origin by more than the roof margin):
//  - IndoorFirst (the interior vote also says inside): only the indoor floor search, then (war queries) the street
//    fallback; the old ring, ring fallback and scatter never accept a point;
//  - IndoorAfterOld (roof overhead but the interior vote says outside: bridges, trees, awnings, buildings with no
//    interior id): the normal outdoor search runs first and behaves as before; when it fails the indoor floor search
//    runs, then (war queries) the street fallback, before NOT_FOUND.
enum class Gate : unsigned char { Outdoor, IndoorFirst, IndoorAfterOld };
inline Gate gateFor(bool avoidRoof, bool playerKnown, bool road, bool roof, bool positive) {
    if (!avoidRoof || !playerKnown || road || !roof) return Gate::Outdoor;
    return positive ? Gate::IndoorFirst : Gate::IndoorAfterOld;
}
inline bool oldRingAllowed(Gate g) { return g != Gate::IndoorFirst; }
inline bool oldFallbackAllowed(Gate g) { return g != Gate::IndoorFirst; }
inline bool streetFallbackAllowed(Gate g, bool noStreet) { return g != Gate::Outdoor && !noStreet; }

// The indoor search must stop by this time: the query's budget, less kStreetTimeReserve when a street fallback may
// follow it.
inline double indoorDeadline(double started, double budget, double streetReserve, bool streetMayFollow) {
    return started + budget - (streetMayFollow ? streetReserve : 0.0);
}
// Whether a phase may start one more full candidate: perCandidate probes must remain above the reserved share.
inline bool indoorPhaseMaySpend(int probesLeft, int reserve, int perCandidate) {
    return probesLeft - (reserve > 0 ? reserve : 0) >= perCandidate;
}

// The clear distance from the player for indoor pass `step`: the caller's avoid_player, then 5 m, then 3 m, never
// below kIndoorMinAvoid.
inline float relaxedAvoid(float avoidPlayer, int step) {
    const float base = avoidPlayer > 0.5f ? avoidPlayer : 0.5f;
    const int s = step < 0 ? 0 : (step >= kIndoorAvoidSteps ? kIndoorAvoidSteps - 1 : step);
    float v = base < kAvoidCaps[s] ? base : kAvoidCaps[s];
    if (v < kIndoorMinAvoid) v = kIndoorMinAvoid;
    return v;
}

// WAIT(0) goes in before every kIndoorWaitEvery-th full candidate (not the first), so the shape tests are spread
// over frames.
inline bool waitBeforeCandidate(int candidateIndex) {
    return candidateIndex > 0 && (candidateIndex % kIndoorWaitEvery) == 0;
}

// Live occupancy radius indoors from the query's min_separation (outdoor memory keeps its own min_separation).
inline float occupancyRadius(float minSep) {
    return minSep < kIndoorSepMin ? kIndoorSepMin : (minSep > kIndoorSepMax ? kIndoorSepMax : minSep);
}
// A remembered indoor placement counts while it is younger than windowS seconds.
inline bool memoryFresh(double when, double now, double windowS) { return now >= when && (now - when) < windowS; }
// A ped (given by its origin z) stands on the candidate's floor.
inline bool sameLevel(float otherOriginZ, float floorZ) {
    return std::fabs((otherOriginZ - kFeet) - floorZ) <= kFloorTol;
}
// Indoor separation: a live ped or a recent indoor placement on the same level and nearer than radius blocks the spot.
inline bool indoorSeparationBlocked(bool occupiedSameLevel, float occupiedFlat, bool recentSameLevel, float recentFlat,
                                     float radius) {
    return (occupiedSameLevel && occupiedFlat < radius) || (recentSameLevel && recentFlat < radius);
}

enum class Evidence : unsigned char { SameInterior, LineOfSight, RoofAndLineOfSight, Rejected };
struct EvidenceIn {
    int playerId = 0;             // the player's interior id (0: none or not trusted)
    bool playerIdTrusted = false; // the id came from the native vote, not from the roof fallback
    int candId = 0;               // interior id at the candidate floor (0: none)
    bool losAnswered = false;     // the chest-height line probe from the player finished (status 2)
    bool losClear = false;        // ... and hit nothing
    bool roofKnown = false;       // the z=1000 probe at the candidate answered
    float roofZ = 0.f;
    float floorZ = 0.f;
};
inline Evidence evidence(const EvidenceIn& in) {
    if (in.playerIdTrusted && in.playerId > 0 && in.candId == in.playerId) return Evidence::SameInterior;
    if (!in.losAnswered || !in.losClear) return Evidence::Rejected;
    if (in.candId != 0) return Evidence::LineOfSight;
    const bool roofAbove = in.roofKnown && std::isfinite(in.roofZ) && std::isfinite(in.floorZ) &&
                           in.roofZ >= in.floorZ + kRoofClear;
    return roofAbove ? Evidence::RoofAndLineOfSight : Evidence::Rejected;
}
inline bool accepted(Evidence e) { return e != Evidence::Rejected; }
inline bool needsLineOfSight(const EvidenceIn& in) {
    return !(in.playerIdTrusted && in.playerId > 0 && in.candId == in.playerId);
}

enum class RoomVerdict : unsigned char { Ok, Headroom, Blocked };
// Standing room from the shape probes: a finished headroom probe that hit is Headroom; an unfinished headroom probe or
// at least kWallBlockHits of the kWallRays wall rays touching within kWallNear (an unfinished ray counts as touching:
// no answer is not a clear space) is Blocked.
inline RoomVerdict roomVerdict(bool headFinished, bool headHit, int raysFinished, int raysNear) {
    if (headFinished && headHit) return RoomVerdict::Headroom;
    if (!headFinished) return RoomVerdict::Blocked;
    const int done = raysFinished < 0 ? 0 : (raysFinished > kWallRays ? kWallRays : raysFinished);
    const int nearCount = (raysNear < 0 ? 0 : raysNear) + (kWallRays - done);
    return nearCount >= kWallBlockHits ? RoomVerdict::Blocked : RoomVerdict::Ok;
}

// A street-level point outside the building, for a war query whose player is indoors: the ground probe from 1000 (top)
// and a downward probe started at the player's feet must answer with the same surface, the nearest vehicle node must
// be at that same height (road level, not a low roof), and collision must report no interior there.
inline bool streetConfirmed(bool topAnswered, float topZ, bool lowAnswered, float lowZ, bool nodeAnswered, float nodeZ,
                            int candInterior) {
    if (!topAnswered || !lowAnswered || !nodeAnswered) return false;
    if (!std::isfinite(topZ) || !std::isfinite(lowZ) || !std::isfinite(nodeZ)) return false;
    if (std::fabs(topZ - lowZ) > kStreetAgree) return false;
    if (std::fabs(nodeZ - lowZ) > kStreetLevelTol) return false;
    return candInterior == 0;
}
// AVOID_ROAD on the street fallback: nearer than kStreetAvoidRoad to a vehicle node is a road point.
inline bool streetBlockedByRoad(bool avoidRoad, bool nodeAnswered, float nodeFlat) {
    return avoidRoad && nodeAnswered && nodeFlat < kStreetAvoidRoad;
}

// Ring bounds around the player for the "nearer the player" indoor search: from the pass's clear distance out to the
// reach of the requested ring around `centre` (dCentre from the player), capped at `cap`. False when no ring fits.
inline bool nearPlayerRing(float dCentre, float maxR, float avoidPlayer, float cap, float* inner, float* outer) {
    const float in = avoidPlayer > 0.5f ? avoidPlayer : 0.5f;
    float out = dCentre + maxR;
    if (!(out < cap)) out = cap;
    if (!(out >= in + 1.0f)) return false;
    if (inner) *inner = in;
    if (outer) *outer = out;
    return true;
}

}  // namespace indoor

#endif
