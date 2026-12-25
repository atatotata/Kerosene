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
// The "level floor in view" step (levelFloorInView; only the IndoorAfterOld gate with NO_STREET, never IndoorFirst):
//   a finished, clear chest-height line from the player alone, on a floor already confirmed at his level (10. under
//   an awning, bridge or tree beside which the old path worked, no roof is needed).
// Old-path roof check (oldRoofAbovePlayerLevel): IndoorAfterOld only, within kOldRoofRange: an old-path point whose
//   surface is kRoofClear or more above a floor at the player's level (low probe) found under it is a roof (11.).
// The near-phase sampling helpers (per-step outer bound, probe share, angles and fractions) are pure too, so the
// tests can simulate the sampling (12.).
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
constexpr float kStreetLevelTol = 1.5f;     // the nearest vehicle node's height must be this close to that surface
constexpr float kStreetNodeNear = 10.f;     // ... and its horizontal distance at most this far (road within reach)
constexpr float kStreetAvoidRoad = 4.f;    // AVOID_ROAD: a street fallback this close to a vehicle node is a road point
constexpr int kIndoorProbeBudget = 60;       // placement (shape) probes one indoor search may spend (cover scoring has its own 12)
constexpr int kIndoorProbesPerCandidate = 6;  // one chest line + one headroom + four wall rays
constexpr double kSpawnBudgetS = 0.8;        // seconds one find_spawn_point may take (addons.cpp kSpawnBudget)
constexpr double kStreetTimeReserve = 0.25;  // kept back from an indoor search when a street fallback may follow it
constexpr float kIndoorMinAvoid = 3.f;       // the relaxed indoor passes never come closer to the player than this
constexpr int kIndoorAvoidSteps = 3;         // clearance steps tried indoors: avoid_player, min(avoid, 5 m), min(avoid, 3 m)
constexpr float kAvoidCaps[kIndoorAvoidSteps] = {1.0e9f, 5.f, 3.f};
// Near phases: the three clearance steps plus, for IndoorAfterOld with NO_STREET only, a last "level floor in view"
// step. Each step has a guaranteed probe share, unspent probes carry forward (so a step that runs out moves on to the next one), its own outer bound
// around the player, and its own angle / radius offsets so rejected points are not tried again.
constexpr int kIndoorStepCount = 4;
constexpr int kIndoorProbeStepCaps[kIndoorStepCount] = {12, 12, 6, 6};           // probes guaranteed to each step
constexpr float kIndoorStepOuterCaps[kIndoorStepCount] = {40.f, 14.f, 8.f, 14.f};  // farthest radius around the player
constexpr int kIndoorStepRingTries[kIndoorStepCount] = {16, 16, 24, 24};         // golden-angle samples around the player
constexpr int kIndoorStepLineTries[kIndoorStepCount] = {8, 8, 8, 8};             // samples along the line toward centre
constexpr float kIndoorLineSide = 0.6f;      // side offset of the line samples (alternating sign)
constexpr float kIndoorStepAngleShift = 1.7f;  // per-step angle rotation of the samples
constexpr float kIndoorStepFracShift = 0.37f;  // per-step radius fraction shift of the samples
constexpr float kOldRoofRange = 60.f;        // old-path roof check range (addons.cpp kFallbackRoofRange)
constexpr float kIndoorSepMin = 1.2f;      // live occupancy radius indoors (from min_separation), at least ...
constexpr float kIndoorSepMax = 2.f;       // ... and at most this
constexpr double kIndoorMemoryS = 5.0;     // an indoor placement this young still counts as occupied
constexpr int kIndoorWaitEvery = 2;        // WAIT(0) before every second full candidate (spreads the shape tests)
// Yielding: also one WAIT(0) after this many candidates checked without a shape probe in one frame, so a ring of
// cheap rejections does not run in a single frame.
constexpr int kIndoorCheapPerFrame = 8;    // indoor candidates checked per frame before the worker yields
constexpr int kStreetCheapPerFrame = 4;    // street-fallback candidates checked per frame before the worker yields
// A walking player does not abort a search: a flat move up to kSameSpotMove re-bases the snapshot silently; a larger
// jump (teleport) re-bases at most kIndoorMaxRebases times per search; beyond that the search stops as interrupted.
constexpr float kSameSpotMove = 1.5f;
constexpr int kIndoorMaxRebases = 2;
// Phase-1 ring miss memory: when the ring around the query centre found nothing for the player standing at (x, y) on
// his floor, the next search for the same spot within kRingMissWindowS skips the ring (it only saves probes; the
// near steps and the street fallback still run).
constexpr double kRingMissWindowS = 3.0;
constexpr float kRingMissRadius = 1.5f;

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
// The probes the near steps after `step` still need (all of them when step < 0): what the earlier phase must leave.
inline int stepReserveAfter(int step) {
    int sum = 0;
    for (int i = (step < 0 ? 0 : step + 1); i < kIndoorStepCount; ++i) sum += kIndoorProbeStepCaps[i];
    return sum;
}
inline int indoorPhase1Reserve() { return stepReserveAfter(-1); }
// Whether near step `step` may start one more full candidate: every later step must keep its guaranteed share. Probes
// that earlier phases left unspent carry forward, so in a small room (where the wide steps reject everything without a
// shape probe) the close steps can check several spots instead of one.
inline bool indoorStepMaySpend(int probesLeft, int step) {
    if (step < 0 || step >= kIndoorStepCount) return false;
    return probesLeft - kIndoorProbesPerCandidate >= stepReserveAfter(step);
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
// The "level floor in view" step: only for IndoorAfterOld (a roof overhead but the interior vote says outside:
// awning, bridge, tree, a building with no interior id) with NO_STREET (ally calls), never for IndoorFirst.
inline bool levelFloorStepAllowed(Gate g, bool noStreet) { return g == Gate::IndoorAfterOld && noStreet; }
// That step's evidence: a finished, clear chest line from the player and nothing else (the floor was already
// confirmed at the player's level; no interior id or roof needed).
inline bool levelFloorInView(bool losAnswered, bool losClear) { return losAnswered && losClear; }
// Outer bound around the player for near step `step`, and the ring bounds for it (inner = relaxed clear distance).
inline float nearOuterCap(int step) {
    const int s = step < 0 ? 0 : (step >= kIndoorStepCount ? kIndoorStepCount - 1 : step);
    return kIndoorStepOuterCaps[s];
}
inline bool nearStepBounds(float dCentre, float maxR, float avoidPlayer, int step, float* inner, float* outer) {
    const float in = relaxedAvoid(avoidPlayer, step);
    const float cap = nearOuterCap(step);
    float out = dCentre + maxR;
    if (!(out < cap)) out = cap;
    if (!(out >= in + 1.0f)) return false;
    if (inner) *inner = in;
    if (outer) *outer = out;
    return true;
}
// Sampling of near step `step`: its own angle rotation and radius fraction shift so two steps do not repeat a
// point, and the radius is biased toward the inner edge (the area element grows with the radius, so frac^2 keeps
// more samples just beyond the clear distance, where small rooms have room).
inline float stepAngle(float startAngle, int step, int sample) {
    return startAngle + float(step) * kIndoorStepAngleShift + float(sample) * 2.39996323f;
}
inline float stepFrac(float startFrac, int step, int sample) {
    float f = startFrac + float(step) * kIndoorStepFracShift + float(sample) * 0.61803399f;
    f -= std::floor(f);
    return f;
}
inline float nearRadius(float inner, float outer, float frac) {
    const float u = frac < 0.f ? 0.f : (frac > 1.f ? 1.f : frac);
    const float u2 = u * u;
    return inner + (outer - inner) * u2;
}
// Line samples: position along the player-to-centre segment (varied per step) and the alternating side offset.
inline float lineFrac(int tries, int step, int sample) {
    if (tries <= 0) return 0.5f;
    const float off = (step % 2 == 0) ? 0.5f : 0.25f;
    float u = (float(sample) + off) / float(tries) + float(step / 2) * 0.5f;
    u -= std::floor(u);
    return u;
}
inline float lineSide(int step, int sample) { return ((sample + step) % 2 == 0) ? kIndoorLineSide : -kIndoorLineSide; }

// Old-path roof check (IndoorAfterOld only, within kOldRoofRange): an old-path point whose surface lies at least
// kRoofClear above a floor at the player's own level found just under it (the low probe answers on his level) is a
// roof over that floor, not a street point. Counted as roof. Outdoor queries never call it.
inline bool oldRoofAbovePlayerLevel(bool indoorAfterOld, float flatToPlayer, float pointZ, bool lowAnswered, float lowZ,
                                    float playerFloorZ) {
    if (!indoorAfterOld || flatToPlayer > kOldRoofRange) return false;
    if (!lowAnswered || !std::isfinite(lowZ) || !std::isfinite(pointZ)) return false;
    if (floorVerdict(true, lowZ, playerFloorZ) != FloorVerdict::Ok) return false;
    return pointZ >= lowZ + kRoofClear;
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
// and a downward probe started at the player's feet must answer with the same surface, and collision must report no
// interior there. The nearest vehicle node confirms road level: it must answer, lie within kStreetNodeNear horizontal
// metres (beyond that the node says nothing about this spot; the AVOID_ROAD rule rejects nearer than 4 m, so a
// sidewalk next to a road is 4..10 m from the node) and within kStreetLevelTol vertically of the surface (1.5 m: a low
// roof, at least a storey above the road, cannot pass even if the ground native ignored the low probe's start height
// and answered the roof for both probes).
inline bool streetConfirmed(bool topAnswered, float topZ, bool lowAnswered, float lowZ, bool nodeAnswered, float nodeZ,
                            float nodeFlat, int candInterior) {
    if (!topAnswered || !lowAnswered || !nodeAnswered) return false;
    if (!std::isfinite(topZ) || !std::isfinite(lowZ) || !std::isfinite(nodeZ) || !std::isfinite(nodeFlat)) return false;
    if (std::fabs(topZ - lowZ) > kStreetAgree) return false;
    if (std::fabs(nodeZ - lowZ) > kStreetLevelTol) return false;
    if (nodeFlat > kStreetNodeNear) return false;
    return candInterior == 0;
}
// AVOID_ROAD on the street fallback: nearer than kStreetAvoidRoad to a vehicle node is a road point.
inline bool streetBlockedByRoad(bool avoidRoad, bool nodeAnswered, float nodeFlat) {
    return avoidRoad && nodeAnswered && nodeFlat < kStreetAvoidRoad;
}
// Yielding after cheap (probe-free) candidates: true when the worker should WAIT(0) and re-check state before the
// next candidate.
inline bool yieldDue(int candidatesSinceYield, int perFrame) { return candidatesSinceYield >= perFrame; }
// Re-basing on a moving player: silent while the flat move stays within kSameSpotMove; a larger move needs one of
// kIndoorMaxRebases re-bases; beyond that the search stops as interrupted.
inline bool rebaseAllowed(float flatMove, int rebasesUsed) {
    return !(flatMove > kSameSpotMove) || rebasesUsed < kIndoorMaxRebases;
}
// Phase-1 miss memory: fresh within the window, and the player is still at the remembered spot and floor.
inline bool ringMissFresh(double when, double now) { return memoryFresh(when, now, kRingMissWindowS); }
inline bool sameIndoorSpot(float x, float y, float floorZ, float otherX, float otherY, float otherFloorZ) {
    return std::hypot(x - otherX, y - otherY) < kRingMissRadius && std::fabs(floorZ - otherFloorZ) <= kFloorTol;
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
