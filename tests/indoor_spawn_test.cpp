// Pure-logic checks for the indoor floor placement rules (src/indoor_spawn.h) and the World API 1.20 flag bit.
// MSVC: cl /nologo /std:c++17 /EHsc /W4 /WX tests\indoor_spawn_test.cpp /Fe:build\indoor_spawn_test.exe
// g++:  g++ -std=c++17 -Wall -Wextra -Werror tests/indoor_spawn_test.cpp -o build/indoor_spawn_test
#include "../src/indoor_spawn.h"
#include "../include/kerosene_addon.h"

#include <algorithm>
#include <cstdio>

static int g_fail = 0, g_pass = 0;
static bool check_(bool ok, const char* what, int line) {
    if (ok) {
        ++g_pass;
        return true;
    }
    ++g_fail;
    std::printf("FAIL line %d: %s\n", line, what);
    return false;
}
#define CHECK(cond) check_(static_cast<bool>(cond), #cond, __LINE__)

using indoor::Evidence;
using indoor::EvidenceIn;
using indoor::FloorVerdict;
using indoor::Gate;
using indoor::PlayerFloor;
using indoor::RoomVerdict;

static EvidenceIn base() {
    EvidenceIn in;
    in.playerId = 1234;
    in.playerIdTrusted = true;
    in.candId = 0;
    in.losAnswered = true;
    in.losClear = true;
    in.roofKnown = true;
    in.roofZ = 16.f;
    in.floorZ = 13.f;
    return in;
}

// ---- deterministic simulation of the near-phase sampling with the real helpers ----
// An empty room is a rectangle (half extents hx, hy) around the player (origin, feet at floor level): only points
// inside it have the player's floor (outside, the low probe answers a lower surface = Height, a cheap reject that
// spends no shape probe); no live peds, no remembered points. War query: ring 17.5..25 m around an anchor 20 m away
// on +x, avoid_player 8 m, the seed-driven start angle and fraction computed as findSpawnPoint does. Inside the room
// the first candidate spends 6 probes and passes (trusted interior id, empty room, full step share), so "hit" means
// the samples of the near steps (indoor::kIndoorStepLineTries / kIndoorStepRingTries, nearStepBounds, nearRadius,
// stepFrac, stepAngle, lineFrac, lineSide) landing at least once inside the room. Phase 1 cannot accept here: every
// point of this room is under 8 m from the player.
struct SimResult {
    int queries = 0;
    int hits = 0;
};
static bool roomFloor(float x, float y, float hx, float hy) { return std::fabs(x) < hx && std::fabs(y) < hy; }
static SimResult simulateRoom(float hx, float hy, int seedFirst, int seedCount) {
    SimResult r;
    for (int sd = seedFirst; sd < seedFirst + seedCount; ++sd) {
        const uint32_t seed = uint32_t(sd) * 2654435761u;
        const float startAngle = float(seed % 4096u) * 2.39996323f + float((seed >> 12) % 360u) * 0.01745329f;
        const float startFrac = float(seed % 1000u) / 1000.f;
        ++r.queries;
        bool hit = false;
        for (int step = 0; step < indoor::kIndoorAvoidSteps && !hit; ++step) {
            float inner = 0.f, outer = 0.f;
            if (!indoor::nearStepBounds(20.f, 25.f, 8.f, step, &inner, &outer)) continue;
            const int lineTries = indoor::kIndoorStepLineTries[step];
            const float hi = std::min(20.f, outer);
            for (int k = 0; k < lineTries && !hit; ++k) {
                const float d = inner + (hi - inner) * indoor::nearRadius(0.f, 1.f, indoor::lineFrac(lineTries, step, k));
                const float side = indoor::lineSide(step, k);
                if (roomFloor(d, side, hx, hy) && std::hypot(d, side) >= inner) hit = true;
            }
            const int ringTries = indoor::kIndoorStepRingTries[step];
            for (int i = 0; i < ringTries && !hit; ++i) {
                const float rad = indoor::nearRadius(inner, outer, indoor::stepFrac(startFrac, step, i));
                const float ang = indoor::stepAngle(startAngle, step, i);
                const float x = std::cos(ang) * rad, y = std::sin(ang) * rad;
                if (roomFloor(x, y, hx, hy) && std::hypot(x, y) >= inner) hit = true;
            }
        }
        if (hit) ++r.hits;
    }
    return r;
}

int main() {
    // ---- the player's feet are 1.0 m under his origin (player.cpp kFeet) ----
    CHECK(indoor::kFeet == 1.0f);
    CHECK(indoor::feetFromOrigin(14.f) == 13.f);
    CHECK(std::fabs(indoor::feetFromOrigin(0.9f) + 0.1f) < 1e-6f);
    {
        float floor = 0.f;
        // A ground probe under the player at his feet answers the floor.
        CHECK(indoor::playerFloor(true, 13.1f, 13.f, &floor) == PlayerFloor::Probed);
        CHECK(floor == 13.1f);
        // No answer or a roof/lower answer falls back to the sole height.
        CHECK(indoor::playerFloor(false, 18.f, 13.f, &floor) == PlayerFloor::Origin);
        CHECK(floor == 13.f);
        CHECK(indoor::playerFloor(true, 18.f, 13.f, &floor) == PlayerFloor::Origin);
        CHECK(indoor::playerFloor(true, NAN, 13.f, &floor) == PlayerFloor::Origin);
        CHECK(indoor::playerFloor(true, 14.6f, 13.f, &floor) == PlayerFloor::Origin);  // 1.6 m off: not his floor
    }

    // ---- floor verdicts: the low probe must find the player's own floor ----
    CHECK(indoor::floorVerdict(true, 13.2f, 13.f) == FloorVerdict::Ok);
    CHECK(indoor::floorVerdict(true, 11.8f, 13.f) == FloorVerdict::Ok);   // within kFloorTol below
    CHECK(indoor::floorVerdict(true, 14.5f, 13.f) == FloorVerdict::Ok);   // at the tolerance edge (above origin)
    CHECK(indoor::floorVerdict(true, 14.6f, 13.f) == FloorVerdict::Height);  // the roof just over a low room
    CHECK(indoor::floorVerdict(true, 18.f, 13.f) == FloorVerdict::Height);   // the roof
    CHECK(indoor::floorVerdict(true, 9.f, 13.f) == FloorVerdict::Height);    // the street below, another floor
    CHECK(indoor::floorVerdict(false, 13.f, 13.f) == FloorVerdict::NoFloor);
    CHECK(indoor::floorVerdict(true, NAN, 13.f) == FloorVerdict::NoFloor);
    CHECK(indoor::floorVerdict(true, INFINITY, 13.f) == FloorVerdict::NoFloor);

    // ---- shape probe status: only status 2 is a finished probe; 0/1 is pending, never clear ----
    CHECK(indoor::probeFinished(true, 2));
    CHECK(!indoor::probeFinished(true, 0));
    CHECK(!indoor::probeFinished(true, 1));
    CHECK(!indoor::probeFinished(false, 2));
    CHECK(indoor::probeClear(true, 2, false));
    CHECK(!indoor::probeClear(true, 2, true));
    CHECK(!indoor::probeClear(true, 0, false));
    CHECK(!indoor::probeClear(true, 1, false));

    // ---- gate: which paths a query may take ----
    // Outdoor: no AVOID_ROOF, unknown player, road query, or no roof overhead (open street, upper floor's own ceiling
    // not above the threshold). The old paths stay exactly as they were.
    CHECK(indoor::gateFor(false, true, false, true, true) == Gate::Outdoor);
    CHECK(indoor::gateFor(true, false, false, true, true) == Gate::Outdoor);
    CHECK(indoor::gateFor(true, true, true, true, true) == Gate::Outdoor);   // car wave road query
    CHECK(indoor::gateFor(true, true, false, false, true) == Gate::Outdoor);
    // Roof overhead and the interior vote says inside: indoor search and street fallback only.
    CHECK(indoor::gateFor(true, true, false, true, true) == Gate::IndoorFirst);
    // Roof overhead but the interior vote says outside (bridge, tree, awning, id-0 building): old search first.
    CHECK(indoor::gateFor(true, true, false, true, false) == Gate::IndoorAfterOld);
    // Old ring / ring fallback / scatter: refused in IndoorFirst only.
    CHECK(indoor::oldRingAllowed(Gate::Outdoor));
    CHECK(indoor::oldFallbackAllowed(Gate::Outdoor));
    CHECK(indoor::oldRingAllowed(Gate::IndoorAfterOld));
    CHECK(indoor::oldFallbackAllowed(Gate::IndoorAfterOld));
    CHECK(!indoor::oldRingAllowed(Gate::IndoorFirst));
    CHECK(!indoor::oldFallbackAllowed(Gate::IndoorFirst));
    // Street fallback: only when the player is under a roof and the caller did not forbid it (ally calls set it).
    CHECK(!indoor::streetFallbackAllowed(Gate::Outdoor, false));
    CHECK(indoor::streetFallbackAllowed(Gate::IndoorFirst, false));
    CHECK(!indoor::streetFallbackAllowed(Gate::IndoorFirst, true));
    CHECK(indoor::streetFallbackAllowed(Gate::IndoorAfterOld, false));
    CHECK(!indoor::streetFallbackAllowed(Gate::IndoorAfterOld, true));

    // ---- budget and reserve ----
    CHECK(indoor::indoorDeadline(10.0, 0.8, 0.25, true) == 10.0 + 0.55);
    CHECK(indoor::indoorDeadline(10.0, 0.8, 0.25, false) == 10.0 + 0.8);
    CHECK(indoor::indoorPhaseMaySpend(60, indoor::indoorPhase1Reserve(), 6));
    CHECK(indoor::indoorPhaseMaySpend(42, indoor::indoorPhase1Reserve(), 6));
    CHECK(!indoor::indoorPhaseMaySpend(41, indoor::indoorPhase1Reserve(), 6));
    CHECK(indoor::indoorPhaseMaySpend(6, 0, 6));
    CHECK(!indoor::indoorPhaseMaySpend(5, 0, 6));
    // 60 probes: phase 1 ring at most 24 (leave 36 for the near steps) = 4 candidates, steps 12/12/6/6.
    CHECK(indoor::kIndoorProbeBudget == 60);
    CHECK(indoor::indoorPhase1Reserve() == 36);
    CHECK(indoor::kIndoorProbeStepCaps[0] == 12);
    CHECK(indoor::kIndoorProbeStepCaps[1] == 12);
    CHECK(indoor::kIndoorProbeStepCaps[2] == 6);
    CHECK(indoor::kIndoorProbeStepCaps[3] == 6);
    CHECK(indoor::kIndoorProbesPerCandidate == 6);
    CHECK(indoor::kSpawnBudgetS == 0.8);
    CHECK(indoor::stepReserveAfter(-1) == 36);
    CHECK(indoor::stepReserveAfter(0) == 24);
    CHECK(indoor::stepReserveAfter(1) == 12);
    CHECK(indoor::stepReserveAfter(2) == 6);
    CHECK(indoor::stepReserveAfter(3) == 0);
    // Each step may use what is left above the later steps' guaranteed shares; unspent probes carry forward.
    CHECK(indoor::indoorStepMaySpend(36, 0));
    CHECK(indoor::indoorStepMaySpend(30, 0));
    CHECK(!indoor::indoorStepMaySpend(24, 0));       // the rest belongs to steps 1..3
    CHECK(indoor::indoorStepMaySpend(24, 1));
    CHECK(!indoor::indoorStepMaySpend(12, 1));
    CHECK(indoor::indoorStepMaySpend(12, 2));
    CHECK(!indoor::indoorStepMaySpend(6, 2));        // kept for the last step
    CHECK(indoor::indoorStepMaySpend(6, 3));
    CHECK(!indoor::indoorStepMaySpend(5, 3));
    CHECK(!indoor::indoorStepMaySpend(60, 4));       // no step 4
    CHECK(!indoor::indoorStepMaySpend(60, -1));
    {
        // Small room: nothing spent before the 3 m step, so it can check nine spots, not one.
        int left = indoor::kIndoorProbeBudget, spots = 0;
        while (indoor::indoorStepMaySpend(left, 2)) { left -= indoor::kIndoorProbesPerCandidate; ++spots; }
        CHECK(spots == 9);
        CHECK(left == indoor::stepReserveAfter(2));
    }

    // ---- relaxed clear distance indoors: avoid_player, then 5 m, then 3 m, never below 3 m ----
    CHECK(indoor::relaxedAvoid(8.f, 0) == 8.f);
    CHECK(indoor::relaxedAvoid(8.f, 1) == 5.f);
    CHECK(indoor::relaxedAvoid(8.f, 2) == 3.f);
    CHECK(indoor::relaxedAvoid(3.5f, 0) == 3.5f);
    CHECK(indoor::relaxedAvoid(3.5f, 1) == 3.5f);
    CHECK(indoor::relaxedAvoid(3.5f, 2) == 3.f);
    CHECK(indoor::relaxedAvoid(1.f, 0) == 3.f);      // a caller asking closer than 3 m still gets 3 m indoors
    CHECK(indoor::relaxedAvoid(0.f, 2) == 3.f);
    CHECK(indoor::relaxedAvoid(8.f, -1) == 8.f);
    CHECK(indoor::relaxedAvoid(8.f, 9) == 3.f);
    CHECK(indoor::kIndoorAvoidSteps == 3);

    // ---- frame spreading ----
    CHECK(!indoor::waitBeforeCandidate(0));  // first candidate spends its probes in the arriving frame
    CHECK(!indoor::waitBeforeCandidate(1));
    CHECK(indoor::waitBeforeCandidate(2));   // then one frame wait before every second full candidate
    CHECK(!indoor::waitBeforeCandidate(3));
    CHECK(indoor::waitBeforeCandidate(4));

    // ---- live occupancy and recent indoor placements ----
    CHECK(indoor::occupancyRadius(2.f) == 2.f);
    CHECK(indoor::occupancyRadius(0.f) == 1.2f);
    CHECK(indoor::occupancyRadius(0.5f) == 1.2f);
    CHECK(indoor::occupancyRadius(5.f) == 2.f);
    CHECK(indoor::occupancyRadius(10.f) == 2.f);
    CHECK(indoor::memoryFresh(10.0, 12.0, 5.0));
    CHECK(indoor::memoryFresh(10.0, 10.0, 5.0));
    CHECK(!indoor::memoryFresh(10.0, 15.0, 5.0));  // 5 s old: expired
    CHECK(!indoor::memoryFresh(10.0, 9.0, 5.0));   // clock before the record: not fresh
    // A ped origin is 1.0 m above its soles: sameLevel compares its soles with the candidate floor.
    CHECK(indoor::sameLevel(14.0f, 13.f));
    CHECK(indoor::sameLevel(14.9f, 13.f));
    CHECK(!indoor::sameLevel(15.6f, 13.f));
    CHECK(!indoor::sameLevel(17.0f, 13.f));        // the floor above / a roof
    CHECK(indoor::indoorSeparationBlocked(true, 1.0f, false, 1e9f, 2.f));
    CHECK(!indoor::indoorSeparationBlocked(true, 2.0f, false, 1e9f, 2.f));  // at the radius: not nearer
    CHECK(indoor::indoorSeparationBlocked(false, 1e9f, true, 1.1f, 1.2f));
    CHECK(!indoor::indoorSeparationBlocked(false, 1e9f, true, 1.2f, 1.2f));
    CHECK(!indoor::indoorSeparationBlocked(false, 0.f, false, 0.f, 2.f));

    // ---- evidence rules ----
    // Same interior id: accepted without any shape probe (multi-room buildings with one id).
    {
        EvidenceIn in = base();
        in.candId = 1234;
        in.losAnswered = false;
        CHECK(indoor::needsLineOfSight(in) == false);
        CHECK(indoor::evidence(in) == Evidence::SameInterior);
        CHECK(indoor::accepted(indoor::evidence(in)));
    }
    // A matching id from an untrusted (roof-fallback) reading is not the same interior.
    {
        EvidenceIn in = base();
        in.playerIdTrusted = false;
        in.candId = 1234;
        in.losAnswered = false;
        CHECK(indoor::needsLineOfSight(in));
        CHECK(indoor::evidence(in) == Evidence::Rejected);
    }
    // Player id 0 is never a match.
    {
        EvidenceIn in = base();
        in.playerId = 0;
        in.candId = 0;
        in.roofZ = 13.f + indoor::kRoofClear;
        CHECK(indoor::evidence(in) == Evidence::RoofAndLineOfSight);
    }
    // Clear line + roof overhead at the candidate (id 0 under a roof): accepted.
    {
        EvidenceIn in = base();
        CHECK(indoor::evidence(in) == Evidence::RoofAndLineOfSight);
        in.roofZ = 13.f + indoor::kRoofClear - 0.01f;
        CHECK(indoor::evidence(in) == Evidence::Rejected);
        in.roofZ = 13.f + indoor::kRoofClear;
        CHECK(indoor::evidence(in) == Evidence::RoofAndLineOfSight);
    }
    // A street point seen through an open door: id 0, no roof overhead -> rejected.
    {
        EvidenceIn in = base();
        in.roofZ = 13.f;
        CHECK(indoor::evidence(in) == Evidence::Rejected);
        in.roofKnown = false;
        CHECK(indoor::evidence(in) == Evidence::Rejected);
        in.roofKnown = true;
        in.roofZ = INFINITY;
        CHECK(indoor::evidence(in) == Evidence::Rejected);
    }
    // Neighbouring room with a different interior id: needs the clear line, no roof probe.
    {
        EvidenceIn in = base();
        in.candId = 5678;
        CHECK(indoor::needsLineOfSight(in));
        auto ev = indoor::evidence(in);
        CHECK(ev == Evidence::LineOfSight);
        in.losClear = false;
        ev = indoor::evidence(in);
        CHECK(ev == Evidence::Rejected);
        in.losClear = true;
        in.losAnswered = false;
        ev = indoor::evidence(in);
        CHECK(ev == Evidence::Rejected);
    }
    // Wrong player id with a blocked line: rejected.
    {
        EvidenceIn in = base();
        in.candId = 9999;
        in.losClear = false;
        CHECK(indoor::needsLineOfSight(in));
        CHECK(indoor::evidence(in) == Evidence::Rejected);
    }

    // ---- standing room (headroom + wall rays); unfinished probes never count as clear ----
    CHECK(indoor::roomVerdict(true, false, 4, 0) == RoomVerdict::Ok);
    CHECK(indoor::roomVerdict(true, true, 4, 0) == RoomVerdict::Headroom);
    CHECK(indoor::roomVerdict(true, true, 0, 0) == RoomVerdict::Headroom);  // ceiling hit is reported even low down
    CHECK(indoor::roomVerdict(false, false, 4, 0) == RoomVerdict::Blocked);  // unfinished headroom probe: not clear
    CHECK(indoor::roomVerdict(false, true, 4, 0) == RoomVerdict::Blocked);   // unfinished: hit bit meaningless
    CHECK(indoor::roomVerdict(true, false, 4, 2) == RoomVerdict::Ok);
    CHECK(indoor::roomVerdict(true, false, 4, 3) == RoomVerdict::Blocked);
    CHECK(indoor::roomVerdict(true, false, 4, 4) == RoomVerdict::Blocked);
    CHECK(indoor::roomVerdict(true, false, 2, 0) == RoomVerdict::Ok);        // 2 pending rays count as touching: 2 < 3
    CHECK(indoor::roomVerdict(true, false, 1, 0) == RoomVerdict::Blocked);   // 1 finished + 3 pending = 3: blocked
    CHECK(indoor::roomVerdict(true, false, 0, 0) == RoomVerdict::Blocked);   // no ray finished: blocked
    CHECK(indoor::roomVerdict(true, false, 4, -1) == RoomVerdict::Ok);
    CHECK(indoor::roomVerdict(true, false, 9, 9) == RoomVerdict::Blocked);
    CHECK(indoor::kWallRays == 4 && indoor::kWallBlockHits == 3);

    // ---- street-level confirmation for the war fallback ----
    CHECK(indoor::kStreetNodeNear == 10.f && indoor::kStreetLevelTol == 1.5f && indoor::kStreetAvoidRoad == 4.f);
    CHECK(indoor::kStreetAvoidRoad < indoor::kStreetNodeNear);  // AVOID_ROAD band 4..10 m is not empty
    CHECK(indoor::streetConfirmed(true, 15.f, true, 15.f, true, 15.f, 6.f, 0));
    CHECK(indoor::streetConfirmed(true, 15.f, true, 15.f, true, 15.5f, 4.f, 0));  // node 0.5 m off, 4 m away
    CHECK(indoor::streetConfirmed(true, 15.f, true, 15.f, true, 13.5f, 10.f, 0));  // at both limits
    CHECK(!indoor::streetConfirmed(true, 15.f, true, 15.f, true, 13.4f, 6.f, 0));  // node 1.6 m off vertically
    CHECK(!indoor::streetConfirmed(true, 15.f, true, 15.f, true, 12.f, 6.f, 0));   // old 3 m tolerance gone
    CHECK(!indoor::streetConfirmed(true, 15.f, true, 15.f, true, 15.f, 10.1f, 0)); // node too far horizontally
    // Low roof: ground native ignored the start height, so both probes answered the roof (18 m) while the node is the
    // street (15 m): 3 m vertical gap fails (a low roof cannot pass as street).
    CHECK(!indoor::streetConfirmed(true, 18.f, true, 18.f, true, 15.f, 2.f, 0));
    CHECK(!indoor::streetConfirmed(true, 16.6f, true, 16.6f, true, 15.f, 2.f, 0));  // 1.6 m low roof also fails
    CHECK(indoor::streetConfirmed(true, 15.f, true, 15.3f, true, 15.f, 6.f, 0));    // probes agree within kStreetAgree
    CHECK(!indoor::streetConfirmed(true, 15.f, true, 15.8f, true, 15.f, 6.f, 0));
    CHECK(!indoor::streetConfirmed(true, 15.f, true, 15.f, true, 15.f, 6.f, 1234));  // interior: not street
    CHECK(!indoor::streetConfirmed(false, 15.f, true, 15.f, true, 15.f, 6.f, 0));
    CHECK(!indoor::streetConfirmed(true, 15.f, false, 15.f, true, 15.f, 6.f, 0));
    CHECK(!indoor::streetConfirmed(true, 15.f, true, 15.f, false, 15.f, 6.f, 0));
    CHECK(!indoor::streetConfirmed(true, NAN, true, 15.f, true, 15.f, 6.f, 0));
    CHECK(!indoor::streetConfirmed(true, 15.f, true, INFINITY, true, 15.f, 6.f, 0));
    CHECK(!indoor::streetConfirmed(true, 15.f, true, 15.f, true, 15.f, NAN, 0));

    // ---- yielding after cheap candidates ----
    CHECK(indoor::kIndoorCheapPerFrame == 8 && indoor::kStreetCheapPerFrame == 4);
    CHECK(!indoor::yieldDue(0, indoor::kIndoorCheapPerFrame));
    CHECK(!indoor::yieldDue(7, indoor::kIndoorCheapPerFrame));
    CHECK(indoor::yieldDue(8, indoor::kIndoorCheapPerFrame));
    CHECK(!indoor::yieldDue(3, indoor::kStreetCheapPerFrame));
    CHECK(indoor::yieldDue(4, indoor::kStreetCheapPerFrame));

    // ---- re-basing on a moving player ----
    CHECK(indoor::kSameSpotMove == 1.5f && indoor::kIndoorMaxRebases == 2);
    CHECK(indoor::rebaseAllowed(0.f, 0));     // still
    CHECK(indoor::rebaseAllowed(1.5f, 0));    // walking within the same spot: silent, no re-base used
    CHECK(indoor::rebaseAllowed(1.6f, 0));    // first big jump
    CHECK(indoor::rebaseAllowed(30.f, 1));    // second big jump
    CHECK(!indoor::rebaseAllowed(30.f, 2));   // third big jump: interrupted
    CHECK(indoor::rebaseAllowed(0.4f, 2));    // walking still never interrupts after the allowance is used

    // ---- phase-1 ring miss memory ----
    CHECK(indoor::kRingMissWindowS == 3.0 && indoor::kRingMissRadius == 1.5f);
    CHECK(indoor::ringMissFresh(10.0, 10.5));
    CHECK(indoor::ringMissFresh(10.0, 12.9));
    CHECK(!indoor::ringMissFresh(10.0, 13.0));
    CHECK(!indoor::ringMissFresh(10.0, 9.0));
    CHECK(indoor::sameIndoorSpot(1.f, 2.f, 13.f, 1.5f, 2.5f, 13.4f));
    CHECK(!indoor::sameIndoorSpot(1.f, 2.f, 13.f, 2.6f, 2.f, 13.f));
    CHECK(!indoor::sameIndoorSpot(1.f, 2.f, 13.f, 1.f, 2.f, 14.6f));  // another floor

    // ---- AVOID_ROAD on the street fallback ----
    CHECK(indoor::streetBlockedByRoad(true, true, 3.9f));
    CHECK(!indoor::streetBlockedByRoad(true, true, 4.0f));
    CHECK(!indoor::streetBlockedByRoad(false, true, 1.0f));
    CHECK(!indoor::streetBlockedByRoad(true, false, 1.0f));

    // ---- near steps: each has its own outer bound, angles and fractions ----
    {
        float in = 0.f, out = 0.f;
        CHECK(indoor::kIndoorStepCount == 4);
        CHECK(indoor::nearOuterCap(0) == 40.f);
        CHECK(indoor::nearOuterCap(1) == 14.f);
        CHECK(indoor::nearOuterCap(2) == 8.f);
        CHECK(indoor::nearOuterCap(3) == 14.f);
        // War query: ring 17.5..25 m about a centre 20 m away, avoid 8 m.
        CHECK(indoor::nearStepBounds(20.f, 25.f, 8.f, 0, &in, &out));
        CHECK(in == 8.f && out == 40.f);
        CHECK(indoor::nearStepBounds(20.f, 25.f, 8.f, 1, &in, &out));
        CHECK(in == 5.f && out == 14.f);
        CHECK(indoor::nearStepBounds(20.f, 25.f, 8.f, 2, &in, &out));
        CHECK(in == 3.f && out == 8.f);
        CHECK(indoor::nearStepBounds(20.f, 25.f, 8.f, 3, &in, &out));
        CHECK(in == 3.f && out == 14.f);
        // Ally call: ring 1..5 m about a centre 16 m away, avoid 8 m.
        CHECK(indoor::nearStepBounds(16.f, 5.f, 8.f, 0, &in, &out));
        CHECK(in == 8.f && out == 21.f);
        CHECK(indoor::nearStepBounds(16.f, 5.f, 8.f, 1, &in, &out));
        CHECK(in == 5.f && out == 14.f);
        CHECK(indoor::nearStepBounds(16.f, 5.f, 8.f, 2, &in, &out));
        CHECK(in == 3.f && out == 8.f);
        // No ring when the bound is not wider than the clear distance by 1 m.
        CHECK(indoor::nearStepBounds(0.f, 5.f, 8.f, 0, &in, &out) == false);
        CHECK(indoor::nearStepBounds(0.f, 4.f, 3.f, 2, &in, &out));
        CHECK(in == 3.f && out == 4.f);
        // Steps do not repeat the same angles, fractions or line positions.
        CHECK(indoor::stepAngle(1.f, 0, 0) == 1.f);
        CHECK(std::fabs(indoor::stepAngle(1.f, 1, 0) - (1.f + indoor::kIndoorStepAngleShift)) < 1e-5f);
        CHECK(indoor::stepFrac(0.f, 1, 0) != indoor::stepFrac(0.f, 0, 0));
        CHECK(indoor::stepFrac(0.f, 2, 0) != indoor::stepFrac(0.f, 1, 0));
        CHECK(indoor::stepFrac(0.9f, 3, 5) >= 0.f && indoor::stepFrac(0.9f, 3, 5) < 1.f);
        CHECK(indoor::lineFrac(8, 0, 0) != indoor::lineFrac(8, 1, 0));
        CHECK(indoor::lineFrac(8, 0, 0) >= 0.f && indoor::lineFrac(8, 0, 0) < 1.f);
        CHECK(indoor::lineSide(0, 0) == 0.6f && indoor::lineSide(0, 1) == -0.6f);
        CHECK(indoor::lineSide(1, 0) == -0.6f);
        // Radius is biased toward the inner edge (frac^2).
        CHECK(indoor::nearRadius(3.f, 8.f, 0.f) == 3.f);
        CHECK(indoor::nearRadius(3.f, 8.f, 1.f) == 8.f);
        CHECK(indoor::nearRadius(3.f, 8.f, 0.5f) == 3.f + 5.f * 0.25f);
        CHECK(indoor::nearRadius(3.f, 8.f, -1.f) == 3.f);
        CHECK(indoor::nearRadius(3.f, 8.f, 2.f) == 8.f);
    }

    // ---- level floor in view: only IndoorAfterOld with NO_STREET, never IndoorFirst ----
    CHECK(indoor::levelFloorStepAllowed(Gate::IndoorAfterOld, true));
    CHECK(!indoor::levelFloorStepAllowed(Gate::IndoorAfterOld, false));
    CHECK(!indoor::levelFloorStepAllowed(Gate::IndoorFirst, true));
    CHECK(!indoor::levelFloorStepAllowed(Gate::IndoorFirst, false));
    CHECK(!indoor::levelFloorStepAllowed(Gate::Outdoor, true));
    CHECK(indoor::levelFloorInView(true, true));
    CHECK(!indoor::levelFloorInView(true, false));
    CHECK(!indoor::levelFloorInView(false, true));
    CHECK(!indoor::levelFloorInView(false, false));

    // ---- old-path roof check for IndoorAfterOld: a roof over the player's own floor is rejected ----
    CHECK(indoor::kOldRoofRange == 60.f);
    CHECK(indoor::oldRoofAbovePlayerLevel(true, 10.f, 17.f, true, 13.f, 13.f));    // roof 4 m over his floor
    CHECK(!indoor::oldRoofAbovePlayerLevel(true, 10.f, 13.1f, true, 13.f, 13.f));  // street at his level
    CHECK(!indoor::oldRoofAbovePlayerLevel(true, 10.f, 15.f, true, 13.f, 13.f));   // only 2 m up: under kRoofClear
    CHECK(!indoor::oldRoofAbovePlayerLevel(true, 10.f, 17.f, true, 4.f, 16.f));    // low floor is not his floor
    CHECK(!indoor::oldRoofAbovePlayerLevel(true, 10.f, 17.f, false, 13.f, 13.f));  // low probe unanswered
    CHECK(!indoor::oldRoofAbovePlayerLevel(true, 60.5f, 17.f, true, 13.f, 13.f));  // beyond 60 m: old acceptance
    CHECK(indoor::oldRoofAbovePlayerLevel(true, 60.f, 17.f, true, 13.f, 13.f));
    CHECK(!indoor::oldRoofAbovePlayerLevel(false, 10.f, 17.f, true, 13.f, 13.f));  // Outdoor / IndoorFirst never

    // ---- ring bounds around the player for the near phase ----
    {
        float in = 0.f, out = 0.f;
        // Ally call: ring 1..5 m about a point 16 m away, avoid 8 m.
        CHECK(indoor::nearPlayerRing(16.f, 5.f, 8.f, 40.f, &in, &out));
        CHECK(in == 8.f && out == 21.f);
        // War: ring 17.5..25 m, centre 20 m away, avoid 8 m.
        CHECK(indoor::nearPlayerRing(20.f, 25.f, 8.f, 40.f, &in, &out));
        CHECK(in == 8.f && out == 40.f);
        // Cap applies.
        CHECK(indoor::nearPlayerRing(20.f, 25.f, 8.f, 30.f, &in, &out));
        CHECK(in == 8.f && out == 30.f);
        // Tiny max radius with the centre on the player: out = dCentre + maxR.
        CHECK(indoor::nearPlayerRing(0.f, 5.f, 8.f, 40.f, &in, &out) == false);
        CHECK(indoor::nearPlayerRing(0.f, 3.5f, 3.f, 40.f, &in, &out) == false);
        CHECK(indoor::nearPlayerRing(0.f, 4.f, 3.f, 40.f, &in, &out));
        CHECK(in == 3.f && out == 4.f);
        // Zero avoid floors at 0.5 m, the old ring minimum.
        CHECK(indoor::nearPlayerRing(0.f, 1.5f, 0.f, 40.f, &in, &out));
        CHECK(in == 0.5f && out == 1.5f);
        // Centre far away, small ring: out is dCentre + maxR inside the cap.
        CHECK(indoor::nearPlayerRing(30.f, 5.f, 8.f, 40.f, &in, &out));
        CHECK(in == 8.f && out == 35.f);
    }

    // ---- simulation: empty rooms, many seeds, real sampling helpers ----
    {
        const int kSeeds = 4000;
        const SimResult sq = simulateRoom(3.f, 3.f, 1, kSeeds);      // 6 x 6 m, player in the centre
        const SimResult cor = simulateRoom(1.5f, 7.5f, 1, kSeeds);   // 3 x 15 m corridor, player in the centre
        const double sqPct = 100.0 * double(sq.hits) / double(sq.queries);
        const double corPct = 100.0 * double(cor.hits) / double(cor.queries);
        std::printf("sim 6x6 m room: %d of %d queries hit (%.1f%%)\n", sq.hits, sq.queries, sqPct);
        std::printf("sim 3x15 m corridor: %d of %d queries hit (%.1f%%)\n", cor.hits, cor.queries, corPct);
        CHECK(sq.hits * 100 >= sq.queries * 95);
        CHECK(cor.hits * 100 >= cor.queries * 95);
    }

    // ---- World API 1.20: additive flag bit, no field changes ----
    CHECK(KEROSENE_ADDON_ABI_MAJOR == 1u);
    CHECK(KEROSENE_ADDON_ABI_MINOR == 20u);
    CHECK(KEROSENE_SPAWN_PREFER_COVER == 32);
    CHECK(KEROSENE_SPAWN_NO_STREET_FALLBACK != 0);
    CHECK((KEROSENE_SPAWN_NO_STREET_FALLBACK & (KEROSENE_SPAWN_AVOID_ROAD | KEROSENE_SPAWN_AVOID_ROOF |
                                                KEROSENE_SPAWN_OUT_OF_SIGHT | KEROSENE_SPAWN_NEAR_COVER |
                                                KEROSENE_SPAWN_USE_PLACEMENT | KEROSENE_SPAWN_PREFER_COVER)) == 0);
    CHECK(KEROSENE_SPAWN_NO_STREET_FALLBACK == 64);

    if (g_fail == 0) {
        std::printf("indoor_spawn_test: %d passed, 0 failed\n", g_pass);
        return 0;
    }
    std::printf("indoor_spawn_test: %d passed, %d failed\n", g_pass, g_fail);
    return 1;
}
