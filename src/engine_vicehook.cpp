// Kerosene - the engine on ViceHook: the only place engine:: calls become ViceHook natives.
//
// A new hook gets its own engine_<hook>.cpp with these same functions; features don't change.
// Numbers that belong to one game build come from src/builds/, never from here.
#include "kerosene.h"
#include "builds/builds.h"

#include <algorithm>
#include <cstring>

// A fault guard for natives no one has checked in game yet (#90's interior, climb and shape-test calls): a fault leaves
// that answer out instead of taking the game down. SEH in the game build; the simulator has no faults to catch.
#if defined(_WIN32) && defined(_MSC_VER)
#define KEROSENE_TRY __try
#define KEROSENE_EXCEPT __except (EXCEPTION_EXECUTE_HANDLER)
#else
#define KEROSENE_TRY if (true)
#define KEROSENE_EXCEPT else
#endif

namespace engine {
namespace {
using H = Handle;
Entity E(H h) { return toEntity(h); }
H Hd(const Entity& e) { return toHandle(e); }

const builds::BuildData& table() {
    static bool known = false;
    static const builds::BuildData& d = [] () -> const builds::BuildData& {
        const builds::BuildData& t = builds::find(getGameVersion(), &known);
        if (!known)
            util::log("engine: game build %u has no table in src/builds/; using %u (%s). Check the numbers before trusting them.",
                      getGameVersion(), t.build, t.name);
        return t;
    }();
    return d;
}
// A guard for the World API wrappers below. game::nativeOk says whether this build has the native at all; the
// fault list makes the answer sticky for the session, so a wrapper that faulted once is never invoked again and
// the fault is logged once, keyed by native id.
std::vector<uint64_t> g_faulted;
bool nativeUsable(uint64_t id) {
    if (!game::nativeOk(id)) return false;
    for (uint64_t f : g_faulted)
        if (f == id) return false;
    return true;
}
void nativeFaulted(uint64_t id, const char* name) {
    for (uint64_t f : g_faulted)
        if (f == id) return;
    g_faulted.push_back(id);
    util::log("engine: native %016llX (%s) faulted; it is off for the rest of the session",
              static_cast<unsigned long long>(id), name);
}
}  // namespace

// ---- build -----------------------------------------------------------------------------------
namespace build {
uint32_t id() { return getGameVersion(); }
const char* name() { return table().name; }
bool known() { return table().build == getGameVersion(); }
}  // namespace build

// ---- world -----------------------------------------------------------------------------------
namespace world {
H player() { return Hd(game::me()); }
H playerVehicle() { return Hd(game::vehicle()); }
int wantedLevel() {
    const uint64_t id = table().vicehook.getPlayerWantedLevel;
    if (!id || !nativeUsable(id)) return 0;
    // This build's SDK wrapper names an Entity, and the game's own watch (addons.cpp) asks with the player ped;
    // player.cpp's natives were found to want a ped too, while the index form may be the one a build answers.
    // Ask the player ped first, then the player index if that gave nothing (they are different forms), and take the
    // larger answer. A fault switches the native off for the session and answers 0.
    const Ped ped = game::me();
    int best = 0;
    KEROSENE_TRY {
        best = vh::invoke<int>(id, ped);
    } KEROSENE_EXCEPT {
        nativeFaulted(id, "GET_PLAYER_WANTED_LEVEL");
        return 0;
    }
    if (best > 0) return best;
    KEROSENE_TRY {
        const int lv = vh::invoke<int>(id, game::player());
        if (lv > best) best = lv;
    } KEROSENE_EXCEPT {
        nativeFaulted(id, "GET_PLAYER_WANTED_LEVEL");
        return 0;
    }
    return best > 0 ? best : 0;
}
int wantedScore() {
    constexpr uint64_t kGetWantedScore = 0xB7E09B7422A029FEull;  // LAW::GET_WANTED_SCORE
    if (!nativeUsable(kGetWantedScore)) return 0;
    // The law's points against you now. They can be above 0 while GET_PLAYER_WANTED_LEVEL is still 0 (a crime
    // reported, the suspect unknown, police on the way: the hollow white stars), and while the stars are up. The
    // SDK wrapper names an Entity like GET_PLAYER_WANTED_LEVEL, so ask the same way: the player ped first, then the
    // player index if that gave nothing, and take the larger answer. A fault switches it off for the session.
    const Ped ped = game::me();
    int best = 0;
    KEROSENE_TRY {
        best = vh::invoke<int>(kGetWantedScore, ped);
    } KEROSENE_EXCEPT {
        nativeFaulted(kGetWantedScore, "GET_WANTED_SCORE");
        return 0;
    }
    if (best > 0) return best;
    KEROSENE_TRY {
        const int sc = vh::invoke<int>(kGetWantedScore, game::player());
        if (sc > best) best = sc;
    } KEROSENE_EXCEPT {
        nativeFaulted(kGetWantedScore, "GET_WANTED_SCORE");
        return 0;
    }
    return best > 0 ? best : 0;
}
bool clearWanted() {
    constexpr uint64_t kClearWanted = 0x6D738559B1B46693ull;
    if (!nativeUsable(kClearWanted)) return false;
    // Both forms, as player::setIgnore sends its two PLAYER natives: the player ped (the form the game's watch
    // uses) and the player index; the wrong one names no ped or player and does nothing. True if either call ran.
    bool ok = false;
    KEROSENE_TRY {
        vh::invoke<void>(kClearWanted, game::me());
        ok = true;
    } KEROSENE_EXCEPT {
        nativeFaulted(kClearWanted, "CLEAR_PLAYER_WANTED_LEVEL");
    }
    KEROSENE_TRY {
        vh::invoke<void>(kClearWanted, game::player());
        ok = true;
    } KEROSENE_EXCEPT {
        nativeFaulted(kClearWanted, "CLEAR_PLAYER_WANTED_LEVEL");
    }
    return ok;
}
bool playerShooting() { return PED::IS_PED_SHOOTING(game::me()) != FALSE; }
H aimedEntity() { return Hd(game::aimedEntity()); }
H aimedPed() { return Hd(game::aimedPed(nullptr, false)); }
H recentAimedPed(double maxAge) { return Hd(game::recentAimedPed(maxAge)); }
void aimDiagnostics(int* free, int* lock, int* cone, int* how) {
    const game::AimInfo& a = game::lastAim();
    if (free) *free = a.free ? 1 : 0;
    if (lock) *lock = a.lock ? 1 : 0;
    if (cone) *cone = a.cone ? 1 : 0;
    if (how) *how = a.how;
}
std::vector<H> nearbyPeds(float radius, int max) {
    std::vector<H> out;
    for (const Ped& p : game::nearbyPeds(radius, max)) out.push_back(Hd(p));
    return out;
}
std::vector<H> nearbyVehicles(float radius, int max) {
    std::vector<H> out;
    const Vector3 c = game::coords(game::me());
    std::vector<std::pair<float, H>> byDist;
    for (const Vehicle& v : game::nearbyVehicles(radius, max)) byDist.push_back({game::dist(game::coords(v), c), Hd(v)});
    std::sort(byDist.begin(), byDist.end(), [](const std::pair<float, H>& a, const std::pair<float, H>& b) { return a.first < b.first; });
    for (const auto& d : byDist) out.push_back(d.second);
    return out;
}
std::vector<H> pedsNear(H ped, int max) {
    std::vector<H> out;
    for (const Ped& p : game::pedsNear(E(ped), max)) out.push_back(Hd(p));
    return out;
}
std::vector<H> vehiclesNear(H ped, int max) {
    std::vector<H> out;
    for (const Vehicle& v : game::vehiclesNear(E(ped), max)) out.push_back(Hd(v));
    return out;
}
bool groundZ(Vec3 at, float* z) { return game::groundZ(toVector3(at), z); }
bool groundZFrom(Vec3 at, float fromZ, float* z) {
    // Same native game::groundZ calls (GET_GROUND_Z_AND_NORMAL_FOR_3D_COORD), but the caller picks the height the
    // downward probe starts from; game::groundZ always overwrites it with z=1000. Guarded like waterHeight below.
    constexpr uint64_t kGroundZNormal = 0x9CE61954D5D63565ull;  // MISC::GET_GROUND_Z_AND_NORMAL_FOR_3D_COORD
    if (!nativeUsable(kGroundZNormal)) return false;
    alignas(16) float found[4] = {};
    alignas(16) float normal[4] = {};
    const Vector3 q = toVector3(Vec3{at.x, at.y, fromZ});
    KEROSENE_TRY {
        const bool ok = vh::invoke<BOOL>(kGroundZNormal, q, found, normal) != FALSE;
        if (!ok || !std::isfinite(found[0])) return false;
        if (z) *z = found[0];
        return true;
    } KEROSENE_EXCEPT {
        nativeFaulted(kGroundZNormal, "GET_GROUND_Z_AND_NORMAL_FOR_3D_COORD");
        return false;
    }
}
bool waterHeight(Vec3 at, float* surface) {
    constexpr uint64_t kWaterHeight = 0xD77EC09603574DC0ull;  // GET_WATER_HEIGHT(Vector3, float* out)
    if (!nativeUsable(kWaterHeight)) return false;
    alignas(16) float cell[4] = {};
    __try {
        const bool ok = vh::invoke<BOOL>(kWaterHeight, toVector3(at), cell) != FALSE;
        if (ok && surface) *surface = cell[0];
        return ok;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        nativeFaulted(kWaterHeight, "GET_WATER_HEIGHT");
        return false;
    }
}
// Interior natives: none of these has been confirmed in this game's SDK. Every call is individually guarded, and
// a fault switches just that hash off for the session.
namespace {
constexpr uint64_t kInterior = 0xA89B909E4BE89767ull, kValidInterior = 0xA6086093FE83E4CEull,
                   kRoomKey = 0x14AD5039F891B91Full, kInteriorScene = 0xAF04EFE13F20E9E6ull;
constexpr uint64_t kShapeStart = 0x5CE1AA79C886F927ull, kShapeResult = 0xAEF704E212175383ull;
bool g_insideValidated = false;
bool g_losFaulted = false;  // any fault in a LOS probe turns every probe path off for the rest of the session
double g_losProbeAt = -1.0e9;  // last plain probe, shared by every caller: at most one per 250 ms
// Placement probes have their own budget: a spawn query may spend up to maxProbes without touching the plain
// probe throttle above, and a fault here still sets g_losFaulted (all probes off).
int g_placementProbesLeft = 0;
}  // namespace
bool inside(Inside* out) {
    Inside r;
    const H me = player();
    const Entity e = E(me);
    if (nativeUsable(kInterior)) {
        KEROSENE_TRY {
            r.id = vh::invoke<int>(kInterior, e);
            r.nativeAnswered = true;
        } KEROSENE_EXCEPT {
            nativeFaulted(kInterior, "GET_INTERIOR_FROM_ENTITY");
            r.fallback = true;
        }
    } else {
        r.fallback = true;
    }
    if (r.id > 0 && nativeUsable(kValidInterior)) {
        KEROSENE_TRY {
            r.valid = vh::invoke<BOOL>(kValidInterior, r.id) != FALSE ? 1 : 0;
            r.nativeAnswered = true;
        } KEROSENE_EXCEPT {
            nativeFaulted(kValidInterior, "IS_VALID_INTERIOR");
            r.fallback = true;
        }
    }
    if (nativeUsable(kRoomKey)) {
        KEROSENE_TRY {
            r.room = vh::invoke<uint64_t>(kRoomKey, e);
            r.nativeAnswered = true;
        } KEROSENE_EXCEPT {
            nativeFaulted(kRoomKey, "GET_ROOM_KEY_FROM_ENTITY");
            r.fallback = true;
        }
    } else {
        r.fallback = true;
    }
    if (nativeUsable(kInteriorScene)) {
        KEROSENE_TRY {
            r.scene = vh::invoke<BOOL>(kInteriorScene, e) != FALSE ? 1 : 0;
            r.nativeAnswered = true;
        } KEROSENE_EXCEPT {
            nativeFaulted(kInteriorScene, "IS_INTERIOR_SCENE");
            r.fallback = true;
        }
    } else {
        r.fallback = true;
    }

    const Vector3 p = game::coords(e);
    float gz = 0.f;
    if (groundZ(toVec3(p), &gz)) {
        r.roofKnown = true;
        r.roofZ = gz;
        r.roof = gz > p.z + 2.5f;
    }

    if (!g_insideValidated && r.roofKnown && !r.roof) {
        g_insideValidated = true;
        if (r.id != 0) {
            // Clearly outdoors and ground-level: an interior id here means the native's ids are not this game's.
            util::log("engine: interior natives disagree outdoors (id %d); using the roof test", r.id);
            nativeFaulted(kInterior, "GET_INTERIOR_FROM_ENTITY (outdoor check)");
            nativeFaulted(kValidInterior, "IS_VALID_INTERIOR (outdoor check)");
            nativeFaulted(kRoomKey, "GET_ROOM_KEY_FROM_ENTITY (outdoor check)");
            nativeFaulted(kInteriorScene, "IS_INTERIOR_SCENE (outdoor check)");
            r.fallback = true;
        }
    }

    if (!r.fallback) {
        const int yes = (r.id > 0 && r.valid ? 1 : 0) + (r.room != 0 ? 1 : 0) + (r.scene != 0 ? 1 : 0);
        r.positive = yes >= 2;
    } else {
        r.positive = r.roof;
    }
    if (out) *out = r;
    return r.positive;
}
// The probe itself, after a caller has checked its own throttle/budget. Keeps every SEH guard and the session kill
// switch in one place, so a fault in either path turns all probes off.
static bool losProbeCore(Vec3 from, Vec3 to, ShapeResult* out, Handle ignore) {
    ShapeResult r;
    const H ign = ignore.valid() ? ignore : player();
    int h = -1;
    KEROSENE_TRY {
        h = vh::invoke<int>(kShapeStart, toVector3(from), toVector3(to), -1, E(ign), 7);
    } KEROSENE_EXCEPT {
        nativeFaulted(kShapeStart, "START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE");
        g_losFaulted = true;
        util::log("engine: los probe faulted (start); every probe is off for this session, straight go-to only");
        return false;
    }
    // A failed start has no handle to query: never call GET_SHAPE_TEST_RESULT with it.
    if (h <= 0 || !nativeUsable(kShapeResult)) return false;
    // The result native writes four 16-byte cells. They must be 16-byte aligned: a plain uint64_t[2] local is only
    // 8-byte aligned (ShapeResult's arrays used to be handed over directly, which is the crash this fixes).
    alignas(16) uint64_t hit[2] = {}, end[2] = {}, normal[2] = {}, entity[2] = {};
    KEROSENE_TRY {
        r.status = int(vh::invoke<uint32_t>(kShapeResult, h, hit, end, normal, entity, FALSE));
        r.answered = true;
    } KEROSENE_EXCEPT {
        nativeFaulted(kShapeResult, "GET_SHAPE_TEST_RESULT");
        g_losFaulted = true;
        util::log("engine: los probe faulted (result); every probe is off for this session, straight go-to only");
        return false;
    }
    std::memcpy(r.hitRaw, hit, sizeof(hit));
    std::memcpy(r.endRaw, end, sizeof(end));
    std::memcpy(r.normalRaw, normal, sizeof(normal));
    std::memcpy(r.entityRaw, entity, sizeof(entity));
    r.hit = r.status == 2 && (r.hitRaw[0] & 0xFF) != 0;
    if (r.hit) {
        std::memcpy(&r.point, r.endRaw, sizeof(Vec3));
        r.distance = dist(from, r.point);
    }
    if (out) *out = r;
    return r.answered;
}
bool losProbe(Vec3 from, Vec3 to, ShapeResult* out, Handle ignore) {
    if (g_losFaulted || !nativeUsable(kShapeStart)) return false;
    // Global throttle: callers probe from one queue, so they cannot all fire shape tests together.
    const double now = util::now();
    if (now - g_losProbeAt < 0.25) return false;
    g_losProbeAt = now;
    return losProbeCore(from, to, out, ignore);
}
void beginPlacementProbes(int maxProbes) { g_placementProbesLeft = maxProbes > 0 ? maxProbes : 0; }
bool losProbeBudgeted(Vec3 from, Vec3 to, ShapeResult* out, Handle ignore) {
    if (g_losFaulted || !nativeUsable(kShapeStart)) return false;
    if (g_placementProbesLeft <= 0) return false;
    // Own counter only: a spawn query may spend its budget in one frame, and the plain throttle at g_losProbeAt is
    // neither read nor written here.
    --g_placementProbesLeft;
    return losProbeCore(from, to, out, ignore);
}
bool waypoint(Vec3* out) {
    if (!HUD::IS_WAYPOINT_ACTIVE()) return false;  // the pair Teleport to Waypoint uses (tested in game)
    *out = toVec3(MAP::_GET_WAYPOINT_COORDS());
    return true;
}
void clock(int* h, int* m) {
    *h = CLOCK::GET_CLOCK_HOURS();
    *m = CLOCK::GET_CLOCK_MINUTES();
}
bool playerAiming() { return PLAYER::IS_PLAYER_FREE_AIMING(game::player()) != FALSE; }
H storyCharacter() { return Hd(game::basePed()); }
Probe probe(Vec3 from, Vec3 to, H ignore, Vec3* hitAt, H* hitEntity) {
    // The pair weapons.cpp's gun modes use (tested in game): everything (-1), the ignored entity, options 7.
    const int h = SHAPETEST::START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE(toVector3(from), toVector3(to), -1, E(ignore), 7);
    alignas(16) uint64_t hit[2] = {}, end[2] = {}, normal[2] = {}, ent[2] = {};
    const uint32_t st = vh::invoke<uint32_t>(0xAEF704E212175383ull, h, hit, end, normal, ent, FALSE);  // GET_SHAPE_TEST_RESULT
    if (st != 2) return Probe::Unknown;
    if (!(hit[0] & 0xFF)) return Probe::Clear;
    Vector3 at;
    std::memcpy(&at, end, sizeof(at));
    if (hitAt) *hitAt = toVec3(at);
    if (hitEntity) *hitEntity = H{ent[0], ent[1]};
    return Probe::Hit;
}
bool collisionLoaded(Vec3 at) {
    constexpr uint64_t kRequest = 0x9D5FCC36F5C8DF0Eull;  // REQUEST_COLLISION_AT_COORD
    constexpr uint64_t kLoaded = 0xEC63BA54940423B9ull;   // HAS_COLLISION_LOADED_AROUND_POSITION
    if (!nativeUsable(kRequest) || !nativeUsable(kLoaded)) return false;
    KEROSENE_TRY {
        vh::invoke<void>(kRequest, toVector3(at));
    } KEROSENE_EXCEPT {
        nativeFaulted(kRequest, "REQUEST_COLLISION_AT_COORD");
        return false;
    }
    KEROSENE_TRY {
        return vh::invoke<BOOL>(kLoaded, toVector3(at)) != FALSE;
    } KEROSENE_EXCEPT {
        nativeFaulted(kLoaded, "HAS_COLLISION_LOADED_AROUND_POSITION");
        return false;
    }
}
bool safeCoordForPed(Vec3 at, bool onGround, int flags, Vec3* out) {
    constexpr uint64_t kSafeCoord = 0x75BE663549E37178ull;  // GET_SAFE_COORD_FOR_PED
    if (!out || !nativeUsable(kSafeCoord)) return false;
    alignas(16) float cell[4] = {};
    KEROSENE_TRY {
        if (!vh::invoke<BOOL>(kSafeCoord, toVector3(at), onGround ? TRUE : FALSE, cell, flags)) return false;
    } KEROSENE_EXCEPT {
        nativeFaulted(kSafeCoord, "GET_SAFE_COORD_FOR_PED");
        return false;
    }
    out->x = cell[0]; out->y = cell[1]; out->z = cell[2];
    return true;
}
bool closestVehicleNode(Vec3 at, Vec3* out, float* heading) {
    constexpr uint64_t kClosest = 0x34DBCCABDC3002B3ull;  // GET_CLOSEST_VEHICLE_NODE_WITH_HEADING
    if (!out || !nativeUsable(kClosest)) return false;
    alignas(16) float pos[4] = {}, hdg[4] = {};
    KEROSENE_TRY {
        if (!vh::invoke<BOOL>(kClosest, toVector3(at), pos, hdg, 1, 3.f, FALSE)) return false;
    } KEROSENE_EXCEPT {
        nativeFaulted(kClosest, "GET_CLOSEST_VEHICLE_NODE_WITH_HEADING");
        return false;
    }
    out->x = pos[0]; out->y = pos[1]; out->z = pos[2];
    if (heading) *heading = hdg[0];
    return true;
}
bool vehicleNodeFavourDirection(Vec3 at, Vec3 dir, int nth, Vec3* out, float* heading) {
    constexpr uint64_t kFavour = 0x9F9D0EB5D053DCA5ull;  // GET_NTH_CLOSEST_VEHICLE_NODE_FAVOUR_DIRECTION
    if (!out || !nativeUsable(kFavour)) return false;
    alignas(16) float pos[4] = {}, hdg[4] = {};
    KEROSENE_TRY {
        if (!vh::invoke<BOOL>(kFavour, toVector3(at), toVector3(dir), nth, pos, hdg, 0)) return false;
    } KEROSENE_EXCEPT {
        nativeFaulted(kFavour, "GET_NTH_CLOSEST_VEHICLE_NODE_FAVOUR_DIRECTION");
        return false;
    }
    out->x = pos[0]; out->y = pos[1]; out->z = pos[2];
    if (heading) *heading = hdg[0];
    return true;
}
// GET_NTH_CLOSEST_VEHICLE_NODE_ID_WITH_HEADING: the node's id (above 0) and its position/heading, or -1.
int nthVehicleNodeIdWithHeading(Vec3 at, int nth, Vec3* out, float* heading) {
    constexpr uint64_t kNth = 0x58088992BEEB1557ull;
    if (!out || !nativeUsable(kNth)) return -1;
    alignas(16) float pos[4] = {}, hdg[4] = {};
    KEROSENE_TRY {
        const int id = vh::invoke<int>(kNth, toVector3(at), nth, pos, hdg, 1, 0.f, FALSE);
        if (id <= 0) return -1;
        out->x = pos[0]; out->y = pos[1]; out->z = pos[2];
        if (heading) *heading = hdg[0];
        return id;
    } KEROSENE_EXCEPT {
        nativeFaulted(kNth, "GET_NTH_CLOSEST_VEHICLE_NODE_ID_WITH_HEADING");
        return -1;
    }
}
// GET_VEHICLE_NODE_POSITION: fills the position of a node id.
bool vehicleNodePosition(int id, Vec3* out) {
    constexpr uint64_t kNodePos = 0xDB211E0471728D00ull;
    if (!out || id <= 0 || !nativeUsable(kNodePos)) return false;
    alignas(16) float pos[4] = {};
    KEROSENE_TRY {
        vh::invoke<void>(kNodePos, id, pos);
    } KEROSENE_EXCEPT {
        nativeFaulted(kNodePos, "GET_VEHICLE_NODE_POSITION");
        return false;
    }
    out->x = pos[0]; out->y = pos[1]; out->z = pos[2];
    return true;
}
int interiorFromCollision(Vec3 at) {
    constexpr uint64_t kInterior = 0xDE705969AFAB2E5Aull;  // GET_INTERIOR_FROM_COLLISION
    if (!nativeUsable(kInterior)) return 0;
    KEROSENE_TRY {
        return vh::invoke<int>(kInterior, toVector3(at));
    } KEROSENE_EXCEPT {
        nativeFaulted(kInterior, "GET_INTERIOR_FROM_COLLISION");
        return 0;
    }
}
bool sphereVisible(Vec3 at, float radius) {
    constexpr uint64_t kVisible = 0x05D67639D16BE4A0ull;  // IS_SPHERE_VISIBLE
    if (!nativeUsable(kVisible)) return false;
    KEROSENE_TRY {
        return vh::invoke<BOOL>(kVisible, toVector3(at), radius) != FALSE;
    } KEROSENE_EXCEPT {
        nativeFaulted(kVisible, "IS_SPHERE_VISIBLE");
        return false;
    }
}
}  // namespace world

// ---- screen ----------------------------------------------------------------------------------
namespace screen {
bool project(Vec3 w, float* x, float* y) { return game::worldToScreen(toVector3(w), x, y); }
Vec3 cameraPosition() { return toVec3(CAM::GET_FINAL_RENDERED_CAM_COORD()); }
Vec3 gameplayCameraPosition() { return toVec3(CAM::GET_GAMEPLAY_CAM_COORD()); }
float cameraYaw() {
    const Vector3 r = CAM::GET_FINAL_RENDERED_CAM_ROT(2);
    return game::rotIsDegrees() ? r.z * 0.01745329252f : r.z;  // the units game.cpp learns in game
}
}  // namespace screen

// ---- entity ----------------------------------------------------------------------------------
namespace entity {
bool exists(H e) { return game::exists(E(e)); }
bool isPed(H e) { return game::isPed(E(e)); }
bool isDead(H e) { return ENTITY::IS_ENTITY_DEAD(E(e)) != FALSE; }
Vec3 position(H e) { return toVec3(game::coords(E(e))); }
float heading(H e) { return game::heading(E(e)); }
void setHeading(H e, float h) { ENTITY::SET_ENTITY_HEADING(E(e), h); }
Vec3 offset(H e, float r, float f, float u) { return toVec3(game::offset(E(e), r, f, u)); }
float speed(H e) { return ENTITY::GET_ENTITY_SPEED(E(e)); }
float heightAboveGround(H e) {
    constexpr uint64_t kHeight = 0x5F709C16F2C4A451ull;  // GET_ENTITY_HEIGHT_ABOVE_GROUND
    if (!e.valid() || !nativeUsable(kHeight) || !game::nativeOk(kHeight)) return -1.f;
    __try {
        return vh::invoke<float>(kHeight, E(e), FALSE);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        nativeFaulted(kHeight, "GET_ENTITY_HEIGHT_ABOVE_GROUND");
        return -1.f;
    }
}
bool inAir(H e) { return ENTITY::IS_ENTITY_IN_AIR(E(e)) != FALSE; }
int health(H e) { return ENTITY::GET_ENTITY_HEALTH(E(e)); }
int maxHealth(H e) { return ENTITY::GET_ENTITY_MAX_HEALTH(E(e), FALSE); }
void setHealth(H e, int v) {
    ENTITY::SET_ENTITY_MAX_HEALTH(E(e), v);
    ENTITY::SET_ENTITY_HEALTH(E(e), v, Entity{}, FALSE, FALSE);
}
bool setCanClimb(H e, bool on) {
    if (!game::nativeOk(0xF706C3B3DB512D59ull)) return false;
    KEROSENE_TRY {
        ENTITY::SET_CAN_CLIMB_ON_ENTITY(E(e), on ? TRUE : FALSE);
        return true;
    } KEROSENE_EXCEPT {
        return false;
    }
}
bool setCanAutoVault(H e, bool on) {
    if (!game::nativeOk(0x057706287F9B98BBull)) return false;
    KEROSENE_TRY {
        ENTITY::SET_CAN_AUTO_VAULT_ON_ENTITY(E(e), on ? TRUE : FALSE);
        return true;
    } KEROSENE_EXCEPT {
        return false;
    }
}
void setHealthBy(H e, int v, H source) { ENTITY::SET_ENTITY_HEALTH(E(e), v, E(source), FALSE, FALSE); }
void push(H e, Vec3 f) {
    ENTITY::APPLY_FORCE_TO_ENTITY(E(e), 1, toVector3(f), game::vec(0, 0, 0), 0, FALSE, TRUE, TRUE, FALSE, TRUE);
}
void setInvincible(H e, bool on) {
    ENTITY::SET_ENTITY_INVINCIBLE(E(e), on ? TRUE : FALSE);
    ENTITY::SET_ENTITY_CAN_BE_DAMAGED(E(e), on ? FALSE : TRUE);
}
void keep(H e) { ENTITY::SET_ENTITY_AS_MISSION_ENTITY(E(e), TRUE, TRUE); }
bool isMissionEntity(H e) {
    constexpr uint64_t kId = 0xB24B442EEC7E6F09ull;  // IS_ENTITY_A_MISSION_ENTITY
    if (!e.valid() || !nativeUsable(kId)) return false;
    __try {
        return vh::invoke<BOOL>(kId, E(e)) != FALSE;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        nativeFaulted(kId, "IS_ENTITY_A_MISSION_ENTITY");
        return false;
    }
}
// Hands an entity back to the game: it may stream out or be cleaned up as the game sees fit. Takes a reference cell,
// as the native does.
bool noLongerNeeded(H e) {
    constexpr uint64_t kId = 0xE9D4698BB68E2D07ull;  // SET_ENTITY_AS_NO_LONGER_NEEDED
    if (!e.valid() || !nativeUsable(kId)) return false;
    __try {
        Entity ref = E(e);
        vh::invoke<void>(kId, reinterpret_cast<Any>(&ref));
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        nativeFaulted(kId, "SET_ENTITY_AS_NO_LONGER_NEEDED");
        return false;
    }
}
void teleport(H e, Vec3 at) { game::teleport(E(e), toVector3(at)); }
bool remove(H& e) {
    Entity x = E(e);
    const bool gone = game::deleteEntity(x);
    e = Hd(x);
    return gone;
}
uint64_t model(H e) { return game::modelOf(E(e)); }
bool damagedByAnyPed(H e) { return ENTITY::HAS_ENTITY_BEEN_DAMAGED_BY_ANY_PED(E(e)) != FALSE; }
bool damagedBy(H v, H a) { return ENTITY::HAS_ENTITY_BEEN_DAMAGED_BY_ENTITY(E(v), E(a), TRUE, FALSE) != FALSE; }
// 1.15 ped_hurt_by_player: same read, fault-guarded and read-only (never clears the game's record). out = 0 on failure.
bool damagedByGuarded(H v, H a, int& out) {
    constexpr uint64_t kId = 0xEEBC537984918413ull;  // HAS_ENTITY_BEEN_DAMAGED_BY_ENTITY
    out = 0;
    if (!nativeUsable(kId)) return false;
    KEROSENE_TRY {
        out = ENTITY::HAS_ENTITY_BEEN_DAMAGED_BY_ENTITY(E(v), E(a), TRUE, FALSE) != FALSE ? 1 : 0;
        return true;
    } KEROSENE_EXCEPT {
        nativeFaulted(kId, "HAS_ENTITY_BEEN_DAMAGED_BY_ENTITY");
        return false;
    }
}
void clearDamage(H e) { ENTITY::CLEAR_ENTITY_LAST_DAMAGE_ENTITY(E(e)); }
void shieldFrom(H e, uint32_t side) { ENTITY::SET_ENTITY_CAN_BE_DAMAGED_BY_RELATIONSHIP_GROUP(E(e), FALSE, side); }
}  // namespace entity

// ---- ped -------------------------------------------------------------------------------------
namespace ped {
namespace {
constexpr uint64_t kHasWeapon = 0x770BD74372134FD0ull, kHeldWeapon = 0xA8FED2547BDA3A0Full,
                   kSetCurrentWeapon = 0xAB6883F352096D4Dull, kCombatAbility = 0xC94D0257389DD3F2ull,
                   kCombatRange = 0x4DC1B684C39F98B8ull;
}  // namespace
bool isPlayer(H p) { return PED::IS_PED_A_PLAYER(E(p)) != FALSE; }
bool isHuman(H p) { return PED::IS_PED_HUMAN(E(p)) != FALSE; }
bool isRagdoll(H p) { return PED::IS_PED_RAGDOLL(E(p)) != FALSE; }
bool isFalling(H p) { return PED::IS_PED_FALLING(E(p)) != FALSE; }
bool isClimbing(H p) {
    if (!game::nativeOk(0xB74019DCAC1734B0ull)) return false;
    KEROSENE_TRY {
        return PED::IS_PED_CLIMBING(E(p)) != FALSE;
    } KEROSENE_EXCEPT {
        return false;
    }
}
bool isVaulting(H p) {
    if (!game::nativeOk(0x0A8CF4A1EE838F2Eull)) return false;
    KEROSENE_TRY {
        return PED::IS_PED_VAULTING(E(p)) != FALSE;
    } KEROSENE_EXCEPT {
        return false;
    }
}
bool inWater(H p) {
    if (!game::nativeOk(0x53BB98DC221A3EDAull)) return false;
    KEROSENE_TRY {
        return ENTITY::IS_ENTITY_IN_WATER(E(p)) != FALSE;
    } KEROSENE_EXCEPT {
        return false;
    }
}
bool isSwimming(H p) {
    if (!game::nativeOk(0xED6A4B3D621CD89Cull)) return false;
    KEROSENE_TRY {
        return PED::IS_PED_SWIMMING(E(p)) != FALSE;
    } KEROSENE_EXCEPT {
        return false;
    }
}
float heightAboveGround(H p) {
    if (!game::nativeOk(0x5F709C16F2C4A451ull)) return -1.f;
    KEROSENE_TRY {
        return ENTITY::GET_ENTITY_HEIGHT_ABOVE_GROUND(E(p), FALSE);
    } KEROSENE_EXCEPT {
        return -1.f;
    }
}
bool isShooting(H p) { return PED::IS_PED_SHOOTING(E(p)) != FALSE; }
bool isFleeing(H p) { return PED::IS_PED_FLEEING(E(p)) != FALSE; }
bool inCombatWith(H p, H t) { return PED::IS_PED_IN_COMBAT(E(p), E(t)) != FALSE; }
// Guarded form for the addon API (ped_targets_player): 1 in combat, 0 not, -1 when the native faulted.
int inCombatWithGuarded(H p, H t) {
    KEROSENE_TRY {
        return PED::IS_PED_IN_COMBAT(E(p), E(t)) != FALSE ? 1 : 0;
    } KEROSENE_EXCEPT {
        return -1;
    }
}
// Never IS_PED_DEAD_OR_DYING / IS_PED_FATALLY_INJURED / IS_PED_IN_WRITHE here: called on every nearby ped
// each tick they hung the game. Health and ragdoll answer the same question safely.
bool isDown(H p) {
    if (!entity::exists(p) || entity::isDead(p)) return true;
    const builds::BuildData& t = table();
    const int hp = entity::health(p);
    if (hp <= t.downHealth) return true;
    return hp <= t.downRagdollHealth && isRagdoll(p);
}
H vehicleUsing(H p) { return Hd(PED::GET_VEHICLE_PED_IS_USING(E(p), FALSE)); }
// Killed peds are often left at 6-10 health and not flagged dead (see isDown); no ragdoll rule here, so a ped
// knocked over but alive isn't counted.
bool isKilled(H p) {
    const int down = table().downHealth;
    // Health only for peds that have plenty to lose: a small animal's full health can be under the line.
    if (entity::health(p) <= down && entity::maxHealth(p) > down * 3) return true;
    return entity::isDead(p);
}
bool inAnyVehicle(H p) { return PED::IS_PED_IN_ANY_VEHICLE(E(p), FALSE, FALSE, FALSE) != FALSE; }

void ignoreEvents(H p) {
    PED::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS(E(p), TRUE);
    PED::SET_PED_KEEP_TASK(E(p), TRUE);
}
void setAim(H p, int accuracy, int shootRate) {
    PED::SET_PED_ACCURACY(E(p), accuracy);
    PED::SET_PED_SHOOT_RATE(E(p), shootRate);
}
bool setAccuracyGuarded(H p, int accuracy) {
    constexpr uint64_t kSetAccuracy = 0xE2B62149851047A3ull;  // SET_PED_ACCURACY
    if (!p.valid() || !nativeUsable(kSetAccuracy)) return false;
    __try {
        PED::SET_PED_ACCURACY(E(p), accuracy);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        nativeFaulted(kSetAccuracy, "SET_PED_ACCURACY");
        return false;
    }
}
void setRagdoll(H p, bool allowed) {
    PED::SET_PED_CAN_RAGDOLL(E(p), allowed ? TRUE : FALSE);
    PED::SET_PED_CAN_RAGDOLL_FROM_PLAYER_IMPACT(E(p), allowed ? TRUE : FALSE);
}
void resistKnockdown(H p) {
    PED::SET_RAGDOLL_BLOCKING_FLAGS(E(p), 1 | 16);  // bullet impacts, bumps
    PED::SET_PED_CAN_BE_KNOCKED_OFF_VEHICLE(E(p), 1);
}
void giveWeaponSet(H p, int index) { game::giveWeaponSet(E(p), index); }
const char* const* weaponSetNames() { return game::kWeaponSetNames; }
int weaponSetCount() { return game::kWeaponSetCount; }
bool hasWeapon(H p, uint32_t hash) {
    if (!nativeUsable(kHasWeapon)) return false;
    __try { return vh::invoke<BOOL>(kHasWeapon, E(p), hash, 0, FALSE) != FALSE; }
    __except (EXCEPTION_EXECUTE_HANDLER) { nativeFaulted(kHasWeapon, "HAS_PED_GOT_WEAPON"); return false; }
}
uint32_t heldWeapon(H p) {
    if (!nativeUsable(kHeldWeapon)) return 0;
    __try { return uint32_t(vh::invoke<Hash>(kHeldWeapon, E(p))); }
    __except (EXCEPTION_EXECUTE_HANDLER) { nativeFaulted(kHeldWeapon, "_GET_PED_CURRENT_HELD_WEAPON"); return 0; }
}
bool setCurrentWeapon(H p, uint32_t hash) {
    if (!nativeUsable(kSetCurrentWeapon)) return false;
    __try { vh::invoke<void>(kSetCurrentWeapon, E(p), hash, TRUE, 0, FALSE, FALSE, 0); return true; }
    __except (EXCEPTION_EXECUTE_HANDLER) { nativeFaulted(kSetCurrentWeapon, "SET_CURRENT_PED_WEAPON"); return false; }
}
// Finite ped ammo (ABI 1.3). Evidence for game 1.0.2.1 is research/ammo/NOTES.md:
//   SET_AMMO_IN_CLIP (0x29A34B68232D56CB) faults and crashes the game (#115) - never called here.
//   _REMOVE_ALL_PED_AMMO does nothing, SET_PED_AMMO_BY_TYPE 0/1 is ignored and GET_PED_AMMO_BY_TYPE is recorded stale
//   (25 while the HUD said 26, 11), so no native here reads or writes a ped's rounds. Kerosene counts them itself
//   (pedammo.cpp) from the two guarded reads below and the clip switch; the record-writing in ammo.cpp is player-only.
// SET_PED_INFINITE_AMMO_CLIP (0x494358BE0455E1F9): the Weapons menu drives the player's No Reload with it (TRUE =
// bottomless magazine, FALSE = normal). A ped is normally FALSE; the tracker only ever passes FALSE while it counts.
constexpr uint64_t kSetInfiniteAmmoClip = 0x494358BE0455E1F9ull;  // SET_PED_INFINITE_AMMO_CLIP
bool setInfiniteClipGuarded(H p, bool on) {
    if (!nativeUsable(kSetInfiniteAmmoClip)) return false;
    __try { vh::invoke<void>(kSetInfiniteAmmoClip, E(p), on ? TRUE : FALSE); return true; }
    __except (EXCEPTION_EXECUTE_HANDLER) { nativeFaulted(kSetInfiniteAmmoClip, "SET_PED_INFINITE_AMMO_CLIP"); return false; }
}
// IS_PED_SHOOTING as this build's natives.h has it (0x32F80E5ECB9E97D7; the same native isShooting above calls).
bool isShootingGuarded(H p) {
    constexpr uint64_t kId = 0x32F80E5ECB9E97D7ull;  // IS_PED_SHOOTING, this build's hash
    if (!p.valid() || !nativeUsable(kId)) return false;
    __try { return vh::invoke<BOOL>(kId, E(p)) != FALSE; }
    __except (EXCEPTION_EXECUTE_HANDLER) { nativeFaulted(kId, "IS_PED_SHOOTING"); return false; }
}
// IS_PED_DOING_DRIVEBY as the SDK's natives.h has it (0xE4070D404D3F7933). Read-only, fault-guarded like
// isShootingGuarded: false when the ped is invalid, the native is unusable, or the call faults.
bool isDoingDriveByGuarded(H p) {
    constexpr uint64_t kId = 0xE4070D404D3F7933ull;  // IS_PED_DOING_DRIVEBY, SDK natives.h
    if (!p.valid() || !nativeUsable(kId)) return false;
    __try { return vh::invoke<BOOL>(kId, E(p)) != FALSE; }
    __except (EXCEPTION_EXECUTE_HANDLER) { nativeFaulted(kId, "IS_PED_DOING_DRIVEBY"); return false; }
}
// _REMOVE_PED_WEAPONS_OF_TYPE(ped, carry class): the game's own remove for everything a ped carries of one class
// (3 long gun, 2 handgun, 1 one-of-a-kind), as weapons.cpp clearKind calls it. Worker fiber only, as clearKind is.
bool removeWeaponsOfTypeGuarded(H p, int carryClass) {
    constexpr uint64_t kId = 0xEA2BB98924C11E6Cull;  // _REMOVE_PED_WEAPONS_OF_TYPE
    if (!p.valid() || carryClass < 1 || carryClass > 3 || !nativeUsable(kId)) return false;
    __try { vh::invoke<uint64_t>(kId, E(p), carryClass); return true; }
    __except (EXCEPTION_EXECUTE_HANDLER) { nativeFaulted(kId, "_REMOVE_PED_WEAPONS_OF_TYPE"); return false; }
}
// Guarded two-state reads for ped_remove_weapon_wait's confirmation (ABI 1.19): 1 the ped has it, 0 it does not, -1 the
// read is unavailable (native unusable or faulted: nothing can be confirmed from it, so a fault never reads as "gone").
// carrying = IS_PED_CARRYING_WEAPON, the body-carried set (what the wheel shows, the set weapons.cpp carried() reads and
// _REMOVE_PED_WEAPONS_OF_TYPE takes from; a stored weapon is not in it). got = HAS_PED_GOT_WEAPON, "has it at all"
// (body or stored in the inventory; the read engine::ped::hasWeapon wraps as a bool).
int carryingWeaponStateGuarded(H p, uint32_t hash) {
    constexpr uint64_t kId = 0x2BD74AAD0D65E791ull;  // IS_PED_CARRYING_WEAPON, this build's hash (sdk natives.h)
    if (!p.valid() || !hash || !nativeUsable(kId)) return -1;
    __try { return vh::invoke<BOOL>(kId, E(p), hash) != FALSE ? 1 : 0; }
    __except (EXCEPTION_EXECUTE_HANDLER) { nativeFaulted(kId, "IS_PED_CARRYING_WEAPON"); return -1; }
}
int hasWeaponStateGuarded(H p, uint32_t hash) {
    if (!p.valid() || !hash || !nativeUsable(kHasWeapon)) return -1;
    __try { return vh::invoke<BOOL>(kHasWeapon, E(p), hash, 0, FALSE) != FALSE ? 1 : 0; }
    __except (EXCEPTION_EXECUTE_HANDLER) { nativeFaulted(kHasWeapon, "HAS_PED_GOT_WEAPON"); return -1; }
}
void setCombatAbility(H p, int ability) {
    if (!nativeUsable(kCombatAbility)) return;
    __try { vh::invoke<void>(kCombatAbility, E(p), ability); }
    __except (EXCEPTION_EXECUTE_HANDLER) { nativeFaulted(kCombatAbility, "SET_PED_COMBAT_ABILITY"); }
}
void setCombatRange(H p, int range) {
    if (!nativeUsable(kCombatRange)) return;
    __try { vh::invoke<void>(kCombatRange, E(p), range); }
    __except (EXCEPTION_EXECUTE_HANDLER) { nativeFaulted(kCombatRange, "SET_PED_COMBAT_RANGE"); }
}
bool giveWeaponItem(H p, uint32_t hash) {
    std::string why;
    const bool ok = vspawn::giveItem(toEntity(p), hash, 1, &why);
    if (!ok) util::log("world: give item %08X failed: %s", hash, why.c_str());
    return ok;
}
bool giveWeaponItemAmmo(H p, uint32_t hash, int ammo) {
    std::string why;
    const bool ok = vspawn::giveItem(toEntity(p), hash, ammo > 0 ? ammo : 1, &why);
    if (!ok) util::log("world: give item %08X x%d failed: %s", hash, ammo, why.c_str());
    return ok;
}
bool rappelFromHeli(H p) {
    constexpr uint64_t kRappel = 0xED06E9B6F696C4FCull;  // TASK_RAPPEL_FROM_HELI
    if (!p.valid() || !nativeUsable(kRappel) || !game::nativeOk(kRappel)) return false;
    __try {
        vh::invoke<void>(kRappel, E(p), 10.0f);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        nativeFaulted(kRappel, "TASK_RAPPEL_FROM_HELI");
        return false;
    }
}
bool parachute(H p) {
    constexpr uint64_t kTaskParachute = 0x68117E542D0E3AC3ull;  // TASK_PARACHUTE(Entity, BOOL, BOOL)
    constexpr uint64_t kOpenParachute = 0xF4B8DDDEE91BD17Full;  // FORCE_PED_TO_OPEN_PARACHUTE(Entity)
    if (!p.valid()) return false;
    bool tasked = false;
    if (nativeUsable(kTaskParachute)) {
        __try {
            vh::invoke<void>(kTaskParachute, E(p), TRUE, TRUE);
            tasked = true;
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            nativeFaulted(kTaskParachute, "TASK_PARACHUTE");
        }
    }
    if (nativeUsable(kOpenParachute)) {
        __try {
            vh::invoke<void>(kOpenParachute, E(p));
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            nativeFaulted(kOpenParachute, "FORCE_PED_TO_OPEN_PARACHUTE");
        }
    }
    return tasked;
}
int parachuteState(H p) {
    constexpr uint64_t kState = 0x833686498630267Dull;  // GET_PED_PARACHUTE_STATE(Entity)
    if (!p.valid() || !nativeUsable(kState)) return -1;
    __try {
        return vh::invoke<int>(kState, E(p));
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        nativeFaulted(kState, "GET_PED_PARACHUTE_STATE");
        return -1;
    }
}

void clearTasks(H p, bool immediately) {
    if (immediately) TASK::CLEAR_PED_TASKS_IMMEDIATELY(E(p), FALSE, FALSE);
    else TASK::CLEAR_PED_TASKS(E(p), FALSE, FALSE);
}
bool clearTasksGuarded(H p) {
    constexpr uint64_t kId = 0xE9500D321E10C3EDull;  // CLEAR_PED_TASKS
    if (!p.valid() || !nativeUsable(kId)) return false;
    __try {
        vh::invoke<void>(kId, E(p), FALSE, FALSE);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        nativeFaulted(kId, "CLEAR_PED_TASKS");
        return false;
    }
}
// 1.15 ped_forget_player: the reclaim sequence core uses for a guard that turned on the player
// (bodyguards.cpp reclaim), minus the side reset (the addon owns its sides): CLEAR_PED_TASKS_IMMEDIATELY (on foot),
// PED::_REMOVE_TARGET(ped, player), CLEAR_ENTITY_LAST_DAMAGE_ENTITY. Every native is fault-guarded.
// Returns 0 when all three ran, otherwise the step that failed (1 clear, 2 forget target, 3 clear damage).
int forgetPlayerGuarded(H p, H m) {
    constexpr uint64_t kClear = 0x834CDF67555CB075ull;   // CLEAR_PED_TASKS_IMMEDIATELY
    constexpr uint64_t kForget = 0xC2735C01B8F8163Dull;  // PED::_REMOVE_TARGET
    constexpr uint64_t kDamage = 0xB23102F044E65382ull;  // CLEAR_ENTITY_LAST_DAMAGE_ENTITY
    if (!p.valid() || !m.valid()) return 1;
    if (!nativeUsable(kClear) || !nativeUsable(kForget) || !nativeUsable(kDamage)) return 1;
    KEROSENE_TRY { vh::invoke<void>(kClear, E(p), FALSE, FALSE); }
    KEROSENE_EXCEPT { nativeFaulted(kClear, "CLEAR_PED_TASKS_IMMEDIATELY"); return 1; }
    KEROSENE_TRY { vh::invoke<void>(kForget, E(p), E(m)); }
    KEROSENE_EXCEPT { nativeFaulted(kForget, "_REMOVE_TARGET"); return 2; }
    KEROSENE_TRY { vh::invoke<void>(kDamage, E(p)); }
    KEROSENE_EXCEPT { nativeFaulted(kDamage, "CLEAR_ENTITY_LAST_DAMAGE_ENTITY"); return 3; }
    return 0;
}
void fight(H p, H target) { TASK::TASK_COMBAT_PED(E(p), E(target), 0, 0, 0, 0); }
bool fightGuarded(H p, H target) {
    constexpr uint64_t kCombat = 0xF8453B7B0E991B7Bull;  // TASK_COMBAT_PED
    if (!p.valid() || !target.valid() || !nativeUsable(kCombat)) return false;
    __try {
        vh::invoke<void>(kCombat, E(p), E(target), 0, 0, 0, 0);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        nativeFaulted(kCombat, "TASK_COMBAT_PED");
        return false;
    }
}
void follow(H p, H leader, Vec3 off, float pace) {
    TASK::TASK_FOLLOW_TO_OFFSET_OF_ENTITY(E(p), E(leader), toVector3(off), pace, -1, 0.75f, TRUE, FALSE, FALSE, FALSE, FALSE);
}
void standStill(H p) { TASK::TASK_STAND_STILL(E(p), -1); }
namespace {
constexpr uint64_t kGoToCoord = 0x8705C177A43BB734ull, kFaceCoord = 0xF53C7A8EE2256CF5ull;
}  // namespace
bool goToCoord(H p, Vec3 at, float speed, H veh, bool stopRange, uint32_t hash, float stopDistance) {
    if (!game::nativeOk(kGoToCoord)) return false;
    KEROSENE_TRY {
        TASK::TASK_GO_TO_COORD_ANY_MEANS(E(p), toVector3(at), speed, E(veh), stopRange ? TRUE : FALSE,
                                         static_cast<Hash>(hash), stopDistance);
        return true;
    } KEROSENE_EXCEPT {
        return false;
    }
}
bool faceCoord(H p, Vec3 at, int ms) {
    if (!game::nativeOk(kFaceCoord)) return false;
    KEROSENE_TRY {
        TASK::TASK_TURN_PED_TO_FACE_COORD(E(p), toVector3(at), ms);
        return true;
    } KEROSENE_EXCEPT {
        return false;
    }
}
bool taskClimb(H p, bool force) {
    if (!game::nativeOk(0xBCAEED0E7626033Dull)) return false;
    KEROSENE_TRY {
        TASK::TASK_CLIMB(E(p), force ? TRUE : FALSE);
        return true;
    } KEROSENE_EXCEPT {
        return false;
    }
}
void leaveVehicle(H p) { TASK::TASK_LEAVE_ANY_VEHICLE(E(p), 0, 0); }
bool leaveVehicleGuarded(H p) {
    constexpr uint64_t kLeave = 0xC090DDB8AFB2AB20ull;  // TASK_LEAVE_ANY_VEHICLE
    if (!p.valid() || !nativeUsable(kLeave)) return false;
    __try {
        vh::invoke<void>(kLeave, E(p), 0, 0);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        nativeFaulted(kLeave, "TASK_LEAVE_ANY_VEHICLE");
        return false;
    }
}
bool putInVehicle(H p, H v, int seat) {
    PED::SET_PED_INTO_VEHICLE(E(p), E(v), seat);
    return VEHICLE::GET_PED_IN_VEHICLE_SEAT(E(v), seat) == E(p);
}
bool putInVehicleGuarded(H p, H v, int seat) {
    constexpr uint64_t kIntoVehicle = 0x61E3F9C208A4F29Dull;  // SET_PED_INTO_VEHICLE
    constexpr uint64_t kSeat = 0x8F49AC9944BF22DDull;         // GET_PED_IN_VEHICLE_SEAT
    if (!p.valid() || !v.valid() || !nativeUsable(kIntoVehicle)) return false;
    __try {
        vh::invoke<void>(kIntoVehicle, E(p), E(v), seat);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        nativeFaulted(kIntoVehicle, "SET_PED_INTO_VEHICLE");
        return false;
    }
    if (!nativeUsable(kSeat)) return true;  // seated; the read-back is a check, not the action
    __try {
        return vh::invoke<Entity>(kSeat, E(v), seat) == E(p);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        nativeFaulted(kSeat, "GET_PED_IN_VEHICLE_SEAT");
        return false;
    }
}
void registerTarget(H p, H t) { PED::REGISTER_TARGET(E(p), E(t), TRUE); }
H currentTarget(H p) { return Hd(PED::GET_CURRENT_TARGET_FOR_PED(E(p))); }
void forgetTarget(H p, H t) { PED::_REMOVE_TARGET(E(p), E(t)); }  // guide name; RDR2's _REMOVE_TARGET(ped, targetPed)
bool facing(H p, H o, float deg) { return PED::IS_PED_FACING_PED(E(p), E(o), deg) != FALSE; }
void clearDefensiveArea(H p) { PED::REMOVE_PED_DEFENSIVE_AREA(E(p), FALSE); }

uint32_t side(H p) { return PED::GET_PED_RELATIONSHIP_GROUP_HASH(E(p)); }
uint32_t sideGuarded(H p) {
    constexpr uint64_t kGetGroup = 0x9D26A0FB82422FB7ull;  // GET_PED_RELATIONSHIP_GROUP_HASH
    if (!p.valid() || !nativeUsable(kGetGroup)) return 0;
    __try {
        return PED::GET_PED_RELATIONSHIP_GROUP_HASH(E(p));
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        nativeFaulted(kGetGroup, "GET_PED_RELATIONSHIP_GROUP_HASH");
        return 0;
    }
}
void setSide(H p, uint32_t s) { PED::SET_PED_RELATIONSHIP_GROUP_HASH(E(p), s); }
bool setSideGuarded(H p, uint32_t s) {
    constexpr uint64_t kSetGroup = 0x7D62226D37F58B53ull;  // SET_PED_RELATIONSHIP_GROUP_HASH
    if (!p.valid() || !nativeUsable(kSetGroup)) return false;
    __try {
        vh::invoke<void>(kSetGroup, E(p), static_cast<Hash>(s));
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        nativeFaulted(kSetGroup, "SET_PED_RELATIONSHIP_GROUP_HASH");
        return false;
    }
}
void setHomeSide(H p, uint32_t s) { PED::SET_PED_RELATIONSHIP_GROUP_DEFAULT_HASH(E(p), s); }
// The ped's law flags (RDR2's CLawBehavior: IsLaw, IsCop, CanReportSpottedPlayers, IsGuard, IsPolice, ... as bits),
// all cleared. Police and security models carry them from their model: with them the game's law system runs the
// ped (it answers crimes, arrests, goes after a wanted player) over our tasks.
void stripLaw(H p) { LAW::_SET_PED_LAW_BEHAVIOUR(E(p), 0); }
uint32_t homeSide(H p) { return PED::GET_PED_RELATIONSHIP_GROUP_DEFAULT_HASH(E(p)); }
uint32_t homeSideGuarded(H p) {
    constexpr uint64_t kGetDefaultGroup = 0x0C7926025A185B32ull;  // GET_PED_RELATIONSHIP_GROUP_DEFAULT_HASH
    if (!p.valid() || !nativeUsable(kGetDefaultGroup)) return 0;
    __try {
        return PED::GET_PED_RELATIONSHIP_GROUP_DEFAULT_HASH(E(p));
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        nativeFaulted(kGetDefaultGroup, "GET_PED_RELATIONSHIP_GROUP_DEFAULT_HASH");
        return 0;
    }
}
bool canSee(H p, H t) { return PED::CAN_PED_IN_COMBAT_SEE_TARGET(E(p), E(t)) != FALSE; }
int relationTo(H p, H o) { return int(PED::GET_RELATIONSHIP_BETWEEN_PEDS(E(p), E(o))); }
H groupOf(H leader) { return Hd(PED::GET_PED_GROUP_INDEX(E(leader))); }
bool inGroup(H p, H g) { return PED::IS_PED_GROUP_MEMBER(E(p), E(g), FALSE) != FALSE; }
void joinGroup(H p, H g) { PED::SET_PED_AS_GROUP_MEMBER(E(p), E(g)); }
void leaveGroup(H p) { PED::REMOVE_PED_FROM_GROUP(E(p)); }
void setGroupTeleport(H p, H g, bool allowed) { PED::SET_PED_CAN_TELEPORT_TO_GROUP_LEADER(E(p), E(g), allowed ? TRUE : FALSE); }

uint32_t createSide(const char* name) {
    constexpr uint64_t kAddGroup = 0xD6A6DBC9C781CF9Aull;
    if (!name || !*name || !nativeUsable(kAddGroup)) return 0;
    alignas(16) uint32_t cell[4] = {};
    KEROSENE_TRY {
        vh::invoke<BOOL>(kAddGroup, name, cell);
    } KEROSENE_EXCEPT {
        nativeFaulted(kAddGroup, "ADD_RELATIONSHIP_GROUP");
        return 0;
    }
    const uint32_t hash = cell[0] ? cell[0] : util::joaat(name);
    util::log("engine: side %08X (%s) created", hash, name);
    return hash;
}
bool setSideRelation(uint32_t a, uint32_t b, int level) {
    constexpr uint64_t kSetRelation = 0xC8A5C85240DA1476ull;
    if (!a || !b || !nativeUsable(kSetRelation)) return false;
    KEROSENE_TRY {
        vh::invoke<void>(kSetRelation, level, a, b);
        return true;
    } KEROSENE_EXCEPT {
        nativeFaulted(kSetRelation, "SET_RELATIONSHIP_BETWEEN_GROUPS");
        return false;
    }
}
bool removeSide(uint32_t side) {
    constexpr uint64_t kRemoveGroup = 0x54C6C25D4945DBBBull;
    if (!side || !nativeUsable(kRemoveGroup)) return false;
    KEROSENE_TRY {
        vh::invoke<void>(kRemoveGroup, side);
        return true;
    } KEROSENE_EXCEPT {
        nativeFaulted(kRemoveGroup, "REMOVE_RELATIONSHIP_GROUP");
        return false;
    }
}
}  // namespace ped

// ---- ped tags --------------------------------------------------------------------------------
namespace tags {
namespace {
constexpr uint64_t kArmed = 0xF5C1568E3496F097ull;
}  // namespace
bool pedArmed(H p, int type) {
    if (!nativeUsable(kArmed)) return false;
    KEROSENE_TRY {
        return WEAPON::IS_PED_ARMED(E(p), type) != FALSE;
    } KEROSENE_EXCEPT {
        nativeFaulted(kArmed, "IS_PED_ARMED");
        return false;
    }
}
}  // namespace tags

// ---- vehicle ---------------------------------------------------------------------------------
// ---- weapon ----------------------------------------------------------------------------------
namespace weapon {
uint32_t held(H p) {
    alignas(16) uint64_t out[2] = {};
    vh::invoke<uint64_t>(0x465FE2ABC5781BB4ull, E(p), out, 0, FALSE);  // GET_CURRENT_PED_WEAPON(ped, Hash*, int, bool)
    return uint32_t(out[0]);
}
bool isGun(uint32_t w) {
    if (!w || w == 0x5595784Fu) return false;  // nothing, or unarmed
    static std::vector<std::pair<uint32_t, bool>> known;  // a weapon's group never changes: asked once per weapon
    for (const auto& k : known)
        if (k.first == w) return k.second;
    const uint32_t g = WEAPON::GET_WEAPONTYPE_GROUP(w);
    bool gun = true;
    for (const char* no : {"GROUP_UNARMED", "GROUP_MELEE", "GROUP_THROWN", "GROUP_PETROLCAN", "GROUP_FIREEXTINGUISHER", "GROUP_PARACHUTE"})
        if (g == util::joaat(no)) gun = false;
    if (known.size() < 256) known.push_back({w, gun});
    return gun;
}
bool isMelee(uint32_t w) {
    if (!w || w == 0x5595784Fu) return false;
    static std::vector<std::pair<uint32_t, bool>> known;
    for (const auto& k : known)
        if (k.first == w) return k.second;
    const bool melee = WEAPON::GET_WEAPONTYPE_GROUP(w) == util::joaat("GROUP_MELEE");
    if (known.size() < 256) known.push_back({w, melee});
    return melee;
}
bool isLongGun(uint32_t w) { return weapons::longGun(w); }
bool carries(H p, uint32_t w) { return w && WEAPON::IS_PED_CARRYING_WEAPON(E(p), w) != FALSE; }
std::vector<uint32_t> carried(H p) { return weapons::carriedList(E(p)); }
bool equip(H p, uint32_t w) { return weapons::equip(E(p), w); }
bool give(H p, uint32_t w) { return weapons::giveTo(E(p), w); }
bool clearGuns(H p) { return weapons::clearGuns(E(p)); }
void fireBullet(Vec3 from, Vec3 to, int damage, uint32_t w, H owner) {
    // As selebate's #29 tested it in game: a perfectly accurate, audible bullet of that weapon.
    MISC::SHOOT_SINGLE_BULLET_BETWEEN_COORDS(toVector3(from), toVector3(to), damage, TRUE, w, E(owner), TRUE, 300.f, FALSE);
}
}  // namespace weapon

namespace vehicle {
bool seatFree(H v, int seat) { return VEHICLE::IS_VEHICLE_SEAT_FREE(E(v), seat) != FALSE; }
H pedInSeat(H v, int seat) { return Hd(VEHICLE::GET_PED_IN_VEHICLE_SEAT(E(v), seat)); }
bool driveTo(H v, Vec3 at, float speed, int style) {
    constexpr uint64_t kDriveTo = 0x9A6288581D5D55D0ull;
    if (!entity::exists(v) || !nativeUsable(kDriveTo)) return false;
    H driver = pedInSeat(v, -1);
    if (!driver.valid()) driver = world::player();
    if (!driver.valid()) return false;
    KEROSENE_TRY {
        vh::invoke<void>(kDriveTo, E(driver), E(v), toVector3(at), speed, 0, 0, style, 1.f, 0.f);
        return true;
    } KEROSENE_EXCEPT {
        nativeFaulted(kDriveTo, "TASK_VEHICLE_DRIVE_TO_COORD");
        return false;
    }
}
namespace {
// The 32-bit model hash the drive tasks want: joaat of the model name (the engine's keys are 64-bit Murmur hashes).
uint32_t modelHash32(H v) {
    const uint64_t key = game::modelOf(E(v));
    const models::Model* m = models::find(models::VEHICLES, key);
    const std::string name = m ? m->name : peds::nameOf(key);
    return util::joaat(name.c_str());
}
constexpr uint64_t kFreezePos = 0x294E68AB82610485ull;      // FREEZE_ENTITY_POSITION
constexpr uint64_t kEngineOn = 0x3465D18749B305EBull;       // SET_VEHICLE_ENGINE_ON
constexpr uint64_t kDriveToCoord = 0x9A6288581D5D55D0ull;  // TASK_VEHICLE_DRIVE_TO_COORD
constexpr uint64_t kDriveWander = 0x62CC82FFB7FEBD6Aull;   // TASK_VEHICLE_DRIVE_WANDER
constexpr uint64_t kLeaveVehicle = 0x5B6F41FD2C24319Eull;  // TASK_LEAVE_VEHICLE
constexpr uint64_t kOnGroundProperly = 0xFE1F80AD8D9CCCDAull;  // SET_VEHICLE_ON_GROUND_PROPERLY
constexpr uint64_t kMissionEntity = 0xF7D1A79123E63D77ull;     // SET_ENTITY_AS_MISSION_ENTITY
constexpr uint64_t kIsFrozen = 0xA848BFF0F7C2B682ull;          // _IS_ENTITY_FROZEN
constexpr uint64_t kScriptTaskStatus = 0x79CD772A880E4147ull;  // GET_SCRIPT_TASK_STATUS
}  // namespace
bool prepare(H v) {
    if (!entity::exists(v)) return false;
    if (!!nativeUsable(kFreezePos)) {
        KEROSENE_TRY {
            vh::invoke<void>(kFreezePos, E(v), FALSE);
        } KEROSENE_EXCEPT {
            nativeFaulted(kFreezePos, "FREEZE_ENTITY_POSITION");
        }
    }
    if (!!nativeUsable(kEngineOn)) {
        KEROSENE_TRY {
            vh::invoke<void>(kEngineOn, E(v), TRUE, TRUE, FALSE);
        } KEROSENE_EXCEPT {
            nativeFaulted(kEngineOn, "SET_VEHICLE_ENGINE_ON");
        }
    }
    return true;
}
bool driveToEx(H v, Vec3 at, float speed, int style, float stopRange) {
    if (!entity::exists(v) || !nativeUsable(kDriveToCoord)) return false;
    const H driver = pedInSeat(v, -1);
    if (!driver.valid()) return false;
    const uint32_t mh = modelHash32(v);
    KEROSENE_TRY {
        vh::invoke<void>(kDriveToCoord, E(driver), E(v), toVector3(at), speed, 0, mh, style, stopRange, -1.f);
        return true;
    } KEROSENE_EXCEPT {
        nativeFaulted(kDriveToCoord, "TASK_VEHICLE_DRIVE_TO_COORD");
        return false;
    }
}
bool wander(H v, float speed, int style) {
    if (!entity::exists(v) || !nativeUsable(kDriveWander)) return false;
    const H driver = pedInSeat(v, -1);
    if (!driver.valid()) return false;
    KEROSENE_TRY {
        vh::invoke<void>(kDriveWander, E(driver), E(v), speed, uint32_t(style), FALSE);
        return true;
    } KEROSENE_EXCEPT {
        nativeFaulted(kDriveWander, "TASK_VEHICLE_DRIVE_WANDER");
        return false;
    }
}
bool onGroundProperly(H v) {
    if (!entity::exists(v) || !nativeUsable(kOnGroundProperly)) return false;
    KEROSENE_TRY {
        return vh::invoke<BOOL>(kOnGroundProperly, E(v), TRUE, 0, FALSE) != FALSE;
    } KEROSENE_EXCEPT {
        nativeFaulted(kOnGroundProperly, "SET_VEHICLE_ON_GROUND_PROPERLY");
        return false;
    }
}
void missionEntity(H e) {
    if (!e.valid() || !nativeUsable(kMissionEntity)) return;
    KEROSENE_TRY {
        vh::invoke<void>(kMissionEntity, E(e), TRUE, TRUE);
    } KEROSENE_EXCEPT {
        nativeFaulted(kMissionEntity, "SET_ENTITY_AS_MISSION_ENTITY");
    }
}
AirKind airKind(uint64_t key) {
    if (!key) return AirKind::None;
    const models::Model* m = models::find(models::VEHICLES, key);
    const std::string category = m ? m->category : std::string();
    const std::string name = m ? m->name : std::string();
    if (category == "Helicopters") return AirKind::Heli;
    if (category == "Planes") return AirKind::Plane;
    // Aircraft filed under Emergency & Military (the same list vehicles.cpp keeps out of Grip / Vehicle Jump).
    static const char* const kHelis[] = {"buzzard", "cargobob", "maverick", "polmav", "valkyrie", "supervolito",
                                         "swift", "volatus", "seasparrow"};
    static const char* const kPlanes[] = {"crake", "lazer", "jet", "jet2", "dodo", "duster", "duster2", "nimbus",
                                          "shamal", "mallard", "mammatus", "luxor", "titan", "velum", "miljet",
                                          "strikeforce"};
    for (const char* n : kHelis)
        if (name == n) return AirKind::Heli;
    for (const char* n : kPlanes)
        if (name == n) return AirKind::Plane;
    return AirKind::None;
}
bool engineOn(H v) {
    if (!entity::exists(v) || !nativeUsable(kEngineOn) || !game::nativeOk(kEngineOn)) return false;
    __try {
        vh::invoke<void>(kEngineOn, E(v), TRUE, TRUE, FALSE);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        nativeFaulted(kEngineOn, "SET_VEHICLE_ENGINE_ON");
        return false;
    }
}
bool setVelocity(H v, Vec3 vel) {
    constexpr uint64_t kVelocity = 0x91692E90E3664484ull;  // SET_ENTITY_VELOCITY
    if (!entity::exists(v) || !nativeUsable(kVelocity) || !game::nativeOk(kVelocity)) return false;
    __try {
        vh::invoke<void>(kVelocity, E(v), toVector3(vel));
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        nativeFaulted(kVelocity, "SET_ENTITY_VELOCITY");
        return false;
    }
}
bool taskHeliMission(H pilot, H v, H target, Vec3 at, int mission, float speed, float radius, float heading,
                     int maxHeight, float minHeight) {
    constexpr uint64_t kHeliMission = 0x785D414B252FD61Eull;  // TASK_HELI_MISSION
    if (!pilot.valid() || !entity::exists(v) || !nativeUsable(kHeliMission) || !game::nativeOk(kHeliMission))
        return false;
    __try {
        vh::invoke<void>(kHeliMission, E(pilot), E(v), Entity{}, E(target), toVector3(at), mission, speed, radius,
                         heading, maxHeight, minHeight, 0, Vector3{}, Vector3{});
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        nativeFaulted(kHeliMission, "TASK_HELI_MISSION");
        return false;
    }
}
bool taskPlaneMission(H pilot, H v, H target, Vec3 at, int mission, float speed, float radius, int maxHeight) {
    constexpr uint64_t kPlaneMission = 0xAB17C477DC8FC32Eull;  // TASK_PLANE_MISSION
    if (!pilot.valid() || !entity::exists(v) || !nativeUsable(kPlaneMission) || !game::nativeOk(kPlaneMission))
        return false;
    __try {
        vh::invoke<void>(kPlaneMission, E(pilot), E(v), Entity{}, E(target), toVector3(at), mission, speed, radius,
                         -1.f, maxHeight, Vector3{}, Vector3{});
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        nativeFaulted(kPlaneMission, "TASK_PLANE_MISSION");
        return false;
    }
}
bool taskHeliChase(H pilot, H target, Vec3 offset) {
    constexpr uint64_t kHeliChase = 0xC72F525F537C4E24ull;  // TASK_HELI_CHASE
    if (!pilot.valid() || !target.valid() || !nativeUsable(kHeliChase) || !game::nativeOk(kHeliChase)) return false;
    __try {
        vh::invoke<void>(kHeliChase, E(pilot), E(target), toVector3(offset));
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        nativeFaulted(kHeliChase, "TASK_HELI_CHASE");
        return false;
    }
}
int frozen(H v) {
    if (!entity::exists(v) || !nativeUsable(kIsFrozen)) return -1;
    KEROSENE_TRY {
        return vh::invoke<BOOL>(kIsFrozen, E(v)) != FALSE ? 1 : 0;
    } KEROSENE_EXCEPT {
        nativeFaulted(kIsFrozen, "_IS_ENTITY_FROZEN");
        return -1;
    }
}
int driveTaskStatus(H driver) {
    if (!driver.valid() || !nativeUsable(kScriptTaskStatus)) return -1;
    const uint32_t task = util::joaat("TASK_VEHICLE_DRIVE_TO_COORD");
    KEROSENE_TRY {
        return vh::invoke<int>(kScriptTaskStatus, E(driver), task, FALSE);
    } KEROSENE_EXCEPT {
        nativeFaulted(kScriptTaskStatus, "GET_SCRIPT_TASK_STATUS");
        return -1;
    }
}
int unload(H v, int flags) {
    if (!entity::exists(v) || !nativeUsable(kLeaveVehicle)) return -1;
    int ordered = 0;
    for (int seat = -1; seat <= 10; ++seat) {
        const H p = pedInSeat(v, seat);
        if (!p.valid()) continue;
        KEROSENE_TRY {
            vh::invoke<void>(kLeaveVehicle, E(p), E(v), flags, Entity{}, Any(0), 0);
            ++ordered;
        } KEROSENE_EXCEPT {
            nativeFaulted(kLeaveVehicle, "TASK_LEAVE_VEHICLE");
            return -1;
        }
    }
    return ordered;
}
bool isBoat(uint64_t modelKey) {
    constexpr uint64_t kIsBoat = 0xA48BC4EA86630383ull;  // IS_THIS_MODEL_A_BOAT
    if (!modelKey || !nativeUsable(kIsBoat)) return false;
    __try {
        return vh::invoke<BOOL>(kIsBoat, static_cast<unsigned long long>(modelKey)) != FALSE;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        nativeFaulted(kIsBoat, "IS_THIS_MODEL_A_BOAT");
        return false;
    }
}
bool taskBoatMission(H driver, H boat, Vec3 at, float speed, int mission, int beach) {
    constexpr uint64_t kBoatMission = 0xED8319C0EA379FECull;  // TASK_BOAT_MISSION
    if (!driver.valid() || !boat.valid() || !nativeUsable(kBoatMission)) return false;
    __try {
        // driver, boat, no target vehicle/ped, destination, mission, speed, driving style, stop range, 0.
        vh::invoke<void>(kBoatMission, E(driver), E(boat), Entity{}, Entity{}, toVector3(at), mission, speed,
                         beach ? 786603 : 786603, 6.0f, 0);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        nativeFaulted(kBoatMission, "TASK_BOAT_MISSION");
        return false;
    }
}
bool setBoatAnchor(H v, bool on) {
    constexpr uint64_t kAnchor = 0xFA46D9A65154FBB0ull;  // SET_BOAT_ANCHOR
    if (!entity::exists(v) || !nativeUsable(kAnchor)) return false;
    __try {
        vh::invoke<void>(kAnchor, E(v), on ? TRUE : FALSE);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        nativeFaulted(kAnchor, "SET_BOAT_ANCHOR");
        return false;
    }
}
bool setBoatIgnoreLandProbes(H v, bool on) {
    constexpr uint64_t kIgnore = 0x5CFCF7E3AD0088EDull;  // SET_BOAT_IGNORE_LAND_PROBES
    if (!entity::exists(v) || !nativeUsable(kIgnore)) return false;
    __try {
        vh::invoke<void>(kIgnore, E(v), on ? TRUE : FALSE);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        nativeFaulted(kIgnore, "SET_BOAT_IGNORE_LAND_PROBES");
        return false;
    }
}
bool setBoatDisableAvoidance(H v, bool on) {
    constexpr uint64_t kAvoid = 0xC680D1B468E61AB3ull;  // SET_BOAT_DISABLE_AVOIDANCE
    if (!entity::exists(v) || !nativeUsable(kAvoid)) return false;
    __try {
        vh::invoke<void>(kAvoid, E(v), on ? TRUE : FALSE);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        nativeFaulted(kAvoid, "SET_BOAT_DISABLE_AVOIDANCE");
        return false;
    }
}
bool setMissionTrainCoords(H t, Vec3 at, float heading) {
    constexpr uint64_t kCoords = 0xADCBB200795B4854ull;  // SET_MISSION_TRAIN_COORDS(Entity, Vector3, float)
    if (!entity::exists(t) || !nativeUsable(kCoords)) return false;
    __try {
        vh::invoke<void>(kCoords, E(t), toVector3(at), heading);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        nativeFaulted(kCoords, "SET_MISSION_TRAIN_COORDS");
        return false;
    }
}
bool hasTrainLoaded(H t) {
    constexpr uint64_t kLoaded = 0x2AF6DFA142C3B5D1ull;  // _HAS_TRAIN_LOADED
    if (!entity::exists(t) || !nativeUsable(kLoaded)) return false;
    __try {
        return vh::invoke<BOOL>(kLoaded, E(t)) != FALSE;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        nativeFaulted(kLoaded, "_HAS_TRAIN_LOADED");
        return false;
    }
}
bool isOnTrainTrack(H e) {
    constexpr uint64_t kOnTrack = 0x4B42F2AA7A8534F5ull;  // _IS_ENTITY_ON_TRAIN_TRACK
    if (!entity::exists(e) || !nativeUsable(kOnTrack)) return false;
    __try {
        return vh::invoke<BOOL>(kOnTrack, E(e)) != FALSE;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        nativeFaulted(kOnTrack, "_IS_ENTITY_ON_TRAIN_TRACK");
        return false;
    }
}
bool setTrainSpeed(H t, float speed) {
    constexpr uint64_t kSpeed = 0x0833504420459440ull;  // SET_TRAIN_SPEED
    if (!entity::exists(t) || !nativeUsable(kSpeed)) return false;
    __try {
        vh::invoke<void>(kSpeed, E(t), speed);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        nativeFaulted(kSpeed, "SET_TRAIN_SPEED");
        return false;
    }
}
bool setTrainCruiseSpeed(H t, float speed) {
    constexpr uint64_t kCruise = 0x169486C3FEFDE14Dull;  // SET_TRAIN_CRUISE_SPEED
    if (!entity::exists(t) || !nativeUsable(kCruise)) return false;
    __try {
        vh::invoke<void>(kCruise, E(t), speed);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        nativeFaulted(kCruise, "SET_TRAIN_CRUISE_SPEED");
        return false;
    }
}
bool deleteMissionTrain(H t) {
    constexpr uint64_t kDelete = 0xF8174A8FF2C9CF04ull;  // DELETE_MISSION_TRAIN(Any: entity out cell)
    if (!entity::exists(t) || !nativeUsable(kDelete)) return false;
    alignas(16) uint64_t cell[2] = {t.a, t.b};
    __try {
        vh::invoke<void>(kDelete, cell);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        nativeFaulted(kDelete, "DELETE_MISSION_TRAIN");
        return false;
    }
}
}  // namespace vehicle

// ---- map blips -------------------------------------------------------------------------------
// GTA VI's blip natives are RDR2-style (a style hash first). Arguments as the game's own scripts pass them,
// from openrage's NativeDB for 1.0.2.1 (research/map/BLIPS.md); tested with the lab's blip commands.
namespace blips {
namespace {
constexpr uint64_t kAddForCoords = 0x09692FFDAAB262ACull, kSetAttached = 0x62918CED7CBC0752ull,
                   kSetSprite = 0xF812ADA38B08B2CDull, kRemove = 0xB8555AB50D3C3625ull, kExists = 0xBF7F4C4E327D05E8ull,
                   kSetScale = 0x84D05DA82C78BBE9ull;  // optional: one extra blip size
constexpr uint32_t kAttachHash = 0x48C76438u;  // the hash the game's scripts pass to _BLIP_SET_ATTACHED_ENTITY
}  // namespace
bool available() {
    for (uint64_t id : {kAddForCoords, kSetAttached, kSetSprite, kRemove, kExists})
        if (!game::nativeOk(id)) return false;
    return true;
}
int addAt(Vec3 at, uint32_t style) { return MAP::BLIP_ADD_FOR_COORDS(style, toVector3(at)); }
bool attach(int& blip, H e) {
    if (!blip || !entity::exists(e)) return false;
    const int got = _UNNAMED::_0x62918CED7CBC0752(blip, E(e), int(kAttachHash), 0, TRUE);
    if (got != 0 && got != -1) blip = got;
    return HUD::DOES_BLIP_EXIST(blip) != FALSE;
}
void setIcon(int blip, uint32_t icon) {
    if (blip && icon) HUD::SET_BLIP_SPRITE(blip, icon, FALSE);
}
bool setScale(int blip, float scale) { return blip && HUD::SET_BLIP_SCALE(blip, scale) != FALSE; }
bool addModifier(int blip, uint32_t modifier) { return blip && modifier && MAP::BLIP_ADD_MODIFIER(blip, modifier) != FALSE; }
// SET_BLIP_PRIORITY (0x028F05B3DB4CB0FA, 169 script calls): the handler only queues {blip, priority} for the map.
void setPriority(int blip, int priority) {
    if (blip) TASK::_0x028F05B3DB4CB0FA(blip, priority);
}
bool moveTo(int blip, Vec3 at) { return blip && HUD::SET_BLIP_COORDS(blip, toVector3(at)) != FALSE; }
bool exists(int blip) { return blip && HUD::DOES_BLIP_EXIST(blip) != FALSE; }
Vec3 position(int blip) { return blip ? toVec3(HUD::GET_BLIP_COORDS(blip)) : Vec3{}; }
void remove(int& blip) {
    if (!blip) return;
    // By pointer, as GTA V and RDR2 take it (a bare id read as an address would crash); a 16-byte cell.
    alignas(16) uint64_t cell[2] = {uint64_t(uint32_t(blip)), 0};
    HUD::REMOVE_BLIP(Any(reinterpret_cast<uintptr_t>(cell)));
    blip = 0;
}
// Guarded copies: one fault turns that native off for the session, with one log line.
// A SET_BLIP_SCALE fault only turns off "bigger blips" (setScaleGuarded checks its own flag); it doesn't stop the blips.
bool guardOff() { return !nativeUsable(kAddForCoords) || !nativeUsable(kExists) || !nativeUsable(kRemove); }
int addGuarded(Vec3 at, uint32_t style) {
    if (!nativeUsable(kAddForCoords)) return 0;
    __try {
        return addAt(at, style);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        nativeFaulted(kAddForCoords, "BLIP_ADD_FOR_COORDS");
        return 0;
    }
}
bool existsGuarded(int blip) {
    if (!nativeUsable(kExists)) return false;
    __try {
        return exists(blip);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        nativeFaulted(kExists, "DOES_BLIP_EXIST");
        return false;
    }
}
void removeGuarded(int& blip) {
    if (!nativeUsable(kRemove)) { blip = 0; return; }
    __try {
        remove(blip);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        nativeFaulted(kRemove, "REMOVE_BLIP");
        blip = 0;
    }
}
bool setScaleGuarded(int blip, float scale) {
    if (!nativeUsable(kSetScale)) return false;
    __try {
        return setScale(blip, scale);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        nativeFaulted(kSetScale, "SET_BLIP_SCALE");
        return false;
    }
}
bool setColourGuarded(int blip, uint32_t colour) {
    constexpr uint64_t kOverrideColour = 0xB8122E322D15FD34ull;  // _BLIP_OVERRIDE_COLOUR(blip, on, colour)
    if (!blip || !nativeUsable(kOverrideColour)) return false;
    __try {
        return vh::invoke<BOOL>(kOverrideColour, blip, TRUE, int(colour)) != FALSE;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        nativeFaulted(kOverrideColour, "_BLIP_OVERRIDE_COLOUR");
        return false;
    }
}
}  // namespace blips

// ---- assets ----------------------------------------------------------------------------------
namespace assets {
bool loadModel(uint64_t key, int timeoutMs) { return game::loadModel(key, timeoutMs); }
void releaseModel(uint64_t key) { game::releaseModel(key); }
bool createPed(uint64_t key, Vec3 at, float heading, H* out) {
    Ped p;
    const bool ok = game::createPed(key, toVector3(at), heading, &p);
    *out = Hd(p);
    return ok;
}
}  // namespace assets

// ---- combat ----------------------------------------------------------------------------------
namespace combat {
void apply(H h, const Style& s) {    const builds::BuildData& t = table();
    const Entity p = E(h);
    if (int v = t.ability[int(s.ability)]; v >= 0) PED::SET_PED_COMBAT_ABILITY(p, v);
    if (int v = t.movement[int(s.movement)]; v >= 0) PED::SET_PED_COMBAT_MOVEMENT(p, v);
    if (int v = t.range[int(s.range)]; v >= 0) PED::SET_PED_COMBAT_RANGE(p, v);
    if (int v = t.targetLoss[int(s.targetLoss)]; v >= 0) PED::SET_PED_TARGET_LOSS_RESPONSE(p, v);
    for (Flag f : s.on)
        if (int id = t.flag[int(f)]; id >= 0) PED::SET_PED_COMBAT_ATTRIBUTES(p, id, TRUE);
    for (Flag f : s.off)
        if (int id = t.flag[int(f)]; id >= 0) PED::SET_PED_COMBAT_ATTRIBUTES(p, id, FALSE);
    for (const auto& fv : s.floats)
        if (int id = t.fl[int(fv.first)]; id >= 0) PED::SET_COMBAT_FLOAT(p, id, fv.second);
}
bool attributes(H h, const std::vector<Flag>& on, const std::vector<Flag>& off) {
    // 1.17 (ped_vehicle_combat): only the named combat-attribute flags, through this build's own ids; nothing else
    // in the ped's combat style is touched. Fault-guarded as a whole: a fault leaves the remaining flags unwritten.
    constexpr uint64_t kAttribute = 0xF86A1FE660886B8Cull;  // SET_PED_COMBAT_ATTRIBUTES
    if (!nativeUsable(kAttribute)) return false;
    const builds::BuildData& t = table();
    KEROSENE_TRY {
        for (Flag f : on) { const int id = t.flag[int(f)]; if (id >= 0) vh::invoke<void>(kAttribute, E(h), id, TRUE); }
        for (Flag f : off) { const int id = t.flag[int(f)]; if (id >= 0) vh::invoke<void>(kAttribute, E(h), id, FALSE); }
        return true;
    }
    KEROSENE_EXCEPT {
        nativeFaulted(kAttribute, "SET_PED_COMBAT_ATTRIBUTES");
        return false;
    }
}
int flag(H p, Flag f) {
    const int id = table().flag[int(f)];
    if (id < 0) return -1;
    return PED::_GET_PED_COMBAT_ATTRIBUTE(E(p), id) ? 1 : 0;
}
float value(H p, Float f) {
    const int id = table().fl[int(f)];
    if (id < 0) return NAN;
    return PED::GET_COMBAT_FLOAT(E(p), id);
}
int movement(H p) { return PED::GET_PED_COMBAT_MOVEMENT(E(p)); }
void attribute(H h, int a, bool on) {
    constexpr uint64_t kAttribute = 0xF86A1FE660886B8Cull;  // SET_PED_COMBAT_ATTRIBUTES
    if (!nativeUsable(kAttribute)) return;
    KEROSENE_TRY { vh::invoke<void>(kAttribute, E(h), a, on ? TRUE : FALSE); }
    KEROSENE_EXCEPT { nativeFaulted(kAttribute, "SET_PED_COMBAT_ATTRIBUTES"); }
}
void sphereDefensiveArea(H h, Vec3 at, float radius, bool p3, bool p4, bool p5) {
    constexpr uint64_t kSphere = 0x8C68B7FB62CEAE5Cull;  // SET_PED_SPHERE_DEFENSIVE_AREA
    if (!nativeUsable(kSphere)) return;
    KEROSENE_TRY { vh::invoke<void>(kSphere, E(h), toVector3(at), radius, p3 ? TRUE : FALSE, p4 ? TRUE : FALSE, p5 ? TRUE : FALSE); }
    KEROSENE_EXCEPT { nativeFaulted(kSphere, "SET_PED_SPHERE_DEFENSIVE_AREA"); }
}
}  // namespace combat

}  // namespace engine
