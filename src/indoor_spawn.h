// Indoor floor placement (World API 1.20): the decisions findSpawnPoint (addons.cpp) makes when an AVOID_ROOF foot query
// runs while the player is indoors. Pure functions only, so tests/indoor_spawn_test.cpp checks them without the game.
//
// What the native probes can tell (see addons.cpp, engine_vicehook.cpp):
//  - a downward ground probe started just above the player's own height (never z=1000: from the sky that answers with
//    the roof indoors) gives the candidate's floor; it is accepted when it is within kFloorTol of the player's feet;
//  - GET_INTERIOR_FROM_COLLISION at that floor is the candidate's interior id (0 = none reported);
//  - a chest-height line-of-sight shape test from the player to the candidate; clear means no wall between them;
//  - the z=1000 ground probe at the candidate: above the floor by kRoofClear or more means there is a roof overhead;
//  - headroom (one vertical probe over the candidate) and four horizontal chest-height wall probes.
// The evidence that a candidate is in the player's building, strongest first:
//  1. SameInterior: the candidate's collision interior is the player's own interior id (no shape test needed).
//  2. LineOfSight: clear chest-height line from the player to the candidate and the candidate reports an interior id
//     of its own (a neighbouring room of a multi-room building with a different id, or the player's room reporting
//     none while this one does).
//  3. RoofAndLineOfSight: clear chest-height line from the player and a roof overhead at the candidate, when collision
//     reports no interior id there (buildings with no interior id at all, id 0 under a roof, or interior natives that
//     faulted and left only the roof test). A street point seen through an open door has no roof overhead.
// Anything else is Rejected (counted as "interior" in the reject tally).
#ifndef KEROSENE_INDOOR_SPAWN_H
#define KEROSENE_INDOOR_SPAWN_H

#include <cmath>

namespace indoor {

constexpr float kFloorTol = 1.5f;       // a floor this far from the player's feet is the same floor
constexpr float kProbeAbovePlayer = 1.5f;  // the low floor probe starts this far above the player's feet
constexpr float kRoofClear = 2.2f;      // a roof at least this far above the candidate floor counts as cover overhead
constexpr float kChest = 0.95f;         // chest height above a floor, for the line-of-sight and wall probes
constexpr float kHeadLow = 0.35f;       // headroom probe: from just above the floor ...
constexpr float kHeadHigh = 1.85f;      // ... to just above standing height
constexpr float kWallReach = 0.5f;      // wall probe length
constexpr float kWallNear = 0.4f;       // a wall hit closer than this counts as touching
constexpr int kWallRays = 4;
constexpr int kWallBlockHits = 3;       // this many of four rays touching = inside a wall or prop
constexpr float kStreetAgree = 0.75f;   // top and low ground probes must give the same surface within this
constexpr float kStreetLevelTol = 3.f;  // the nearest vehicle node's height must be this close to that surface

enum class FloorVerdict : unsigned char { Ok, NoFloor, Height };
// The low floor probe answered with floorZ: Ok when it is the player's floor, Height when it is another level (the
// roof, a lower floor, the street), NoFloor when nothing was found or the value is not finite.
inline FloorVerdict floorVerdict(bool answered, float floorZ, float playerZ) {
    if (!answered || !std::isfinite(floorZ)) return FloorVerdict::NoFloor;
    if (std::fabs(floorZ - playerZ) > kFloorTol) return FloorVerdict::Height;
    return FloorVerdict::Ok;
}

enum class Evidence : unsigned char { SameInterior, LineOfSight, RoofAndLineOfSight, Rejected };
struct EvidenceIn {
    int playerId = 0;             // the player's interior id (0: none or not trusted)
    bool playerIdTrusted = false; // the id came from the native vote, not from the roof fallback
    int candId = 0;               // interior id reported at the candidate floor (0: none)
    bool losAnswered = false;     // the chest-height line probe from the player answered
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
// Standing room from the shape probes: a hit on the headroom probe is Headroom; an unanswered headroom probe or at
// least kWallBlockHits of the kWallRays wall rays touching within kWallNear (an unanswered ray counts as touching: no
// answer is not a clear space) is Blocked.
inline RoomVerdict roomVerdict(bool headAnswered, bool headHit, int raysAnswered, int raysNear) {
    if (headAnswered && headHit) return RoomVerdict::Headroom;
    if (!headAnswered) return RoomVerdict::Blocked;
    const int answered = raysAnswered < 0 ? 0 : (raysAnswered > kWallRays ? kWallRays : raysAnswered);
    const int nearCount = (raysNear < 0 ? 0 : raysNear) + (kWallRays - answered);
    return nearCount >= kWallBlockHits ? RoomVerdict::Blocked : RoomVerdict::Ok;
}

// A street-level point outside the building, for a war query whose player is indoors: the ground probe from 1000 (top)
// and a downward probe started at the player's own height must answer with the same surface (nothing overhead and the
// surface is at or below the player's level), the nearest vehicle node must be at that same height (road level, not a
// low roof), and collision must report no interior there.
inline bool streetConfirmed(bool topAnswered, float topZ, bool lowAnswered, float lowZ, bool nodeAnswered, float nodeZ,
                            int candInterior) {
    if (!topAnswered || !lowAnswered || !nodeAnswered) return false;
    if (!std::isfinite(topZ) || !std::isfinite(lowZ) || !std::isfinite(nodeZ)) return false;
    if (std::fabs(topZ - lowZ) > kStreetAgree) return false;
    if (std::fabs(nodeZ - lowZ) > kStreetLevelTol) return false;
    return candInterior == 0;
}

// Ring bounds around the player for the "nearer the player" indoor search: from the caller's avoid_player distance out
// to the reach of the requested ring around `centre` (dCentre from the player), capped at `cap`. False when no ring
// fits (the player is not closer to anything than avoid_player allows, or the cap is inside avoid_player).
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
