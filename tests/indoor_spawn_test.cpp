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
using indoor::RoomVerdict;

static EvidenceIn base() {
    EvidenceIn in;
    in.playerId = 1234;
    in.playerIdTrusted = true;
    in.candId = 0;
    in.losAnswered = true;
    in.losClear = true;
    in.roofKnown = true;
    in.roofZ = 15.f;
    in.floorZ = 13.f;
    return in;
}

int main() {
    // ---- floor verdicts: the low probe must find the player's own floor ----
    CHECK(indoor::floorVerdict(true, 13.2f, 13.f) == FloorVerdict::Ok);
    CHECK(indoor::floorVerdict(true, 11.8f, 13.f) == FloorVerdict::Ok);   // within kFloorTol below
    CHECK(indoor::floorVerdict(true, 18.f, 13.f) == FloorVerdict::Height); // the roof
    CHECK(indoor::floorVerdict(true, 9.f, 13.f) == FloorVerdict::Height);  // the street below, another floor
    CHECK(indoor::floorVerdict(false, 13.f, 13.f) == FloorVerdict::NoFloor);
    CHECK(indoor::floorVerdict(true, NAN, 13.f) == FloorVerdict::NoFloor);
    CHECK(indoor::floorVerdict(true, INFINITY, 13.f) == FloorVerdict::NoFloor);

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
        CHECK(indoor::needsLineOfSight(in));
        CHECK(indoor::evidence(in) == Evidence::LineOfSight);  // reported id + clear line, id match not used
    }
    // Player reports no id (id 0, interior natives faulted or id 0 under a roof): clear line + roof overhead at the
    // candidate is accepted, whatever the candidate reports.
    {
        EvidenceIn in = base();
        in.playerId = 0;
        in.playerIdTrusted = false;
        in.roofZ = 16.f;  // just over kRoofClear above the floor
        CHECK(indoor::evidence(in) == Evidence::RoofAndLineOfSight);
    }
    // Neighbouring room with a different id: clear line + its own reported id is accepted even without a roof probe.
    {
        EvidenceIn in = base();
        in.candId = 4321;
        in.roofKnown = false;
        CHECK(indoor::evidence(in) == Evidence::LineOfSight);
    }
    // The player's own reported id matches the candidate's when the id is trusted, with a different candidate id no.
    {
        EvidenceIn in = base();
        in.candId = 0;
        in.roofZ = 13.f;  // no roof overhead (street seen through a door, open yard)
        CHECK(indoor::evidence(in) == Evidence::Rejected);
        in.roofKnown = false;
        CHECK(indoor::evidence(in) == Evidence::Rejected);
    }
    // A wall between player and candidate with different ids: rejected.
    {
        EvidenceIn in = base();
        in.candId = 4321;
        in.losClear = false;
        CHECK(indoor::evidence(in) == Evidence::Rejected);
        in.losClear = true;
        in.losAnswered = false;
        in.candId = 0;
        CHECK(indoor::evidence(in) == Evidence::Rejected);
    }
    // Roof exactly at the kRoofClear threshold counts; just under does not.
    {
        EvidenceIn in = base();
        in.playerId = 0;
        in.playerIdTrusted = false;
        in.candId = 0;
        in.floorZ = 13.f;
        in.roofZ = 13.f + indoor::kRoofClear;
        CHECK(indoor::evidence(in) == Evidence::RoofAndLineOfSight);
        in.roofZ = 13.f + indoor::kRoofClear - 0.01f;
        CHECK(indoor::evidence(in) == Evidence::Rejected);
    }

    // ---- standing room ----
    CHECK(indoor::roomVerdict(true, false, 4, 0) == RoomVerdict::Ok);      // open room: no ray touches
    CHECK(indoor::roomVerdict(true, false, 4, 1) == RoomVerdict::Ok);      // one wall side (against the wall)
    CHECK(indoor::roomVerdict(true, false, 4, 2) == RoomVerdict::Ok);      // corner
    CHECK(indoor::roomVerdict(true, false, 4, 3) == RoomVerdict::Blocked); // corridor thinner than a metre
    CHECK(indoor::roomVerdict(true, false, 4, 4) == RoomVerdict::Blocked); // inside a wall or prop
    CHECK(indoor::roomVerdict(true, true, 4, 0) == RoomVerdict::Headroom); // low ceiling
    CHECK(indoor::roomVerdict(false, false, 4, 0) == RoomVerdict::Blocked); // headroom probe unanswered
    // Unanswered wall rays count as touching (no answer is not a clear space).
    CHECK(indoor::roomVerdict(true, false, 0, 0) == RoomVerdict::Blocked);
    CHECK(indoor::roomVerdict(true, false, 1, 0) == RoomVerdict::Blocked);
    CHECK(indoor::roomVerdict(true, false, 2, 0) == RoomVerdict::Ok);       // two answered, two unanswered, none near
    CHECK(indoor::roomVerdict(true, false, 2, 1) == RoomVerdict::Blocked);  // one near + two unanswered
    CHECK(indoor::roomVerdict(true, false, 0, 7) == RoomVerdict::Blocked);  // out-of-range counts are clamped

    // ---- street-level confirmation for the war fallback ----
    CHECK(indoor::streetConfirmed(true, 12.f, true, 12.f, true, 12.1f, 0));
    CHECK(!indoor::streetConfirmed(true, 15.f, true, 12.f, true, 12.f, 0));   // an awning/roof over the point
    CHECK(!indoor::streetConfirmed(true, 12.f, true, 12.f, false, 0.f, 0));   // no vehicle node (not road level)
    CHECK(!indoor::streetConfirmed(true, 15.5f, true, 15.5f, true, 12.f, 0));  // a low roof, node is the street below
    CHECK(indoor::streetConfirmed(true, 15.f, true, 15.f, true, 12.f, 0));      // within kStreetLevelTol (marginal)
    CHECK(!indoor::streetConfirmed(true, 12.f, true, 12.f, true, 12.f, 77));  // an interior id there: not the street
    CHECK(!indoor::streetConfirmed(false, 12.f, true, 12.f, true, 12.f, 0));
    CHECK(!indoor::streetConfirmed(true, 12.f, false, 12.f, true, 12.f, 0));
    CHECK(!indoor::streetConfirmed(true, NAN, true, 12.f, true, 12.f, 0));

    // ---- "nearer the player" ring bounds ----
    // Ally call: anchor 16 m away, ring radius 5 m, default avoid_player 8 -> 8..21 m around the player.
    {
        float in = 0, out = 0;
        CHECK(indoor::nearPlayerRing(16.f, 5.f, 8.f, 40.f, &in, &out));
        CHECK(in == 8.f && out == 21.f);
    }
    // War: player at the zone centre, anchor 20 m, ring 25 m -> 8..40 m (capped).
    {
        float in = 0, out = 0;
        CHECK(indoor::nearPlayerRing(20.f, 25.f, 8.f, 40.f, &in, &out));
        CHECK(in == 8.f && out == 40.f);
    }
    // Cap smaller than the reach wins.
    {
        float in = 0, out = 0;
        CHECK(indoor::nearPlayerRing(20.f, 25.f, 8.f, 30.f, &in, &out));
        CHECK(in == 8.f && out == 30.f);
    }
    // Larger avoid_player than reach: no ring.
    {
        float in = 0, out = 0;
        CHECK(!indoor::nearPlayerRing(0.f, 5.f, 8.f, 40.f, &in, &out));
    }
    // avoid_player 0 behaves like 0.5 m.
    {
        float in = 0, out = 0;
        CHECK(indoor::nearPlayerRing(0.f, 5.f, 0.f, 40.f, &in, &out));
        CHECK(in == 0.5f && out == 5.f);
    }

    // ---- the flag bit does not collide with the others ----
    CHECK((KEROSENE_SPAWN_NO_STREET_FALLBACK & KEROSENE_SPAWN_AVOID_ROAD) == 0);
    CHECK((KEROSENE_SPAWN_NO_STREET_FALLBACK & KEROSENE_SPAWN_AVOID_ROOF) == 0);
    CHECK((KEROSENE_SPAWN_NO_STREET_FALLBACK & KEROSENE_SPAWN_OUT_OF_SIGHT) == 0);
    CHECK((KEROSENE_SPAWN_NO_STREET_FALLBACK & KEROSENE_SPAWN_NEAR_COVER) == 0);
    CHECK((KEROSENE_SPAWN_NO_STREET_FALLBACK & KEROSENE_SPAWN_USE_PLACEMENT) == 0);
    CHECK((KEROSENE_SPAWN_NO_STREET_FALLBACK & KEROSENE_SPAWN_PREFER_COVER) == 0);
    CHECK(KEROSENE_SPAWN_NO_STREET_FALLBACK == 64);
    CHECK(KEROSENE_ADDON_ABI_MAJOR == 1u && KEROSENE_ADDON_ABI_MINOR == 20u);

    std::printf("indoor_spawn_test: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
