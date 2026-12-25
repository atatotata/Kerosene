// Pure-logic checks for the indoor floor placement rules (src/indoor_spawn.h) and the World API 1.20 flag bit.
// MSVC: cl /nologo /std:c++17 /EHsc /W4 /WX tests\indoor_spawn_test.cpp /Fe:build\indoor_spawn_test.exe
// g++:  g++ -std=c++17 -Wall -Wextra -Werror tests/indoor_spawn_test.cpp -o build/indoor_spawn_test
#include "../src/indoor_spawn.h"
#include "../include/kerosene_addon.h"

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
    CHECK(indoor::indoorPhaseMaySpend(48, 24, 6));
    CHECK(indoor::indoorPhaseMaySpend(30, 24, 6));
    CHECK(!indoor::indoorPhaseMaySpend(29, 24, 6));
    CHECK(indoor::indoorPhaseMaySpend(6, 0, 6));
    CHECK(!indoor::indoorPhaseMaySpend(5, 0, 6));
    // A phase-1 ring of 48 probes: 24 probes / 6 per candidate = 4 candidates, the rest (24) is left for phase 2.
    CHECK(indoor::kIndoorProbeBudget == 48);
    CHECK(indoor::kIndoorNearReserve == 24);
    CHECK(indoor::kIndoorProbesPerCandidate == 6);
    CHECK(indoor::kSpawnBudgetS == 0.8);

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
    CHECK(indoor::streetConfirmed(true, 15.f, true, 15.f, true, 15.f, 0));
    CHECK(indoor::streetConfirmed(true, 15.f, true, 15.f, true, 12.f, 0));   // node 3 m lower: at tolerance
    CHECK(!indoor::streetConfirmed(true, 15.5f, true, 15.5f, true, 12.f, 0));
    CHECK(indoor::streetConfirmed(true, 15.f, true, 15.3f, true, 15.f, 0));   // probes agree within kStreetAgree
    CHECK(!indoor::streetConfirmed(true, 15.f, true, 15.8f, true, 15.f, 0));
    CHECK(!indoor::streetConfirmed(true, 15.f, true, 15.f, true, 15.f, 1234));  // inside some interior: not street
    CHECK(!indoor::streetConfirmed(false, 15.f, true, 15.f, true, 15.f, 0));
    CHECK(!indoor::streetConfirmed(true, 15.f, false, 15.f, true, 15.f, 0));
    CHECK(!indoor::streetConfirmed(true, 15.f, true, 15.f, false, 15.f, 0));
    CHECK(!indoor::streetConfirmed(true, NAN, true, 15.f, true, 15.f, 0));
    CHECK(!indoor::streetConfirmed(true, 15.f, true, INFINITY, true, 15.f, 0));

    // ---- AVOID_ROAD on the street fallback ----
    CHECK(indoor::streetBlockedByRoad(true, true, 3.9f));
    CHECK(!indoor::streetBlockedByRoad(true, true, 4.0f));
    CHECK(!indoor::streetBlockedByRoad(false, true, 1.0f));
    CHECK(!indoor::streetBlockedByRoad(true, false, 1.0f));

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
