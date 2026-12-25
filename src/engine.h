// Kerosene - engine: everything a feature needs from the game, in Kerosene's own words and types.
//
// The one rule: a feature that includes "core.h" + "engine.h" (and not "kerosene.h") cannot see the hook's
// natives, ids or types, so it keeps working when the hook or the game build changes. Only an engine adapter
// (engine_vicehook.cpp today) talks to the hook, and only the build tables (src/builds/) hold numbers that
// belong to one game build. See src/ENGINE.md for how to move a feature over, add a build or swap the hook.
//
// Threading: calls marked "worker" may wait, so make them only from a jobs::post job. Everything else is
// safe from either fiber.
#pragma once
#include <cmath>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace engine {

// A game entity (ped, vehicle, object, ped group). Opaque: compare it, store it, pass it back.
struct Handle {
    uint64_t a = 0, b = 0;
    bool valid() const { return a != 0 || b != 0; }
    bool operator==(const Handle& o) const { return a == o.a && b == o.b; }
    bool operator!=(const Handle& o) const { return !(*this == o); }
};

struct Vec3 {
    float x = 0, y = 0, z = 0;
};
inline float dist(Vec3 a, Vec3 b) {
    const float dx = a.x - b.x, dy = a.y - b.y, dz = a.z - b.z;
    return std::sqrt(dx * dx + dy * dy + dz * dz);
}
inline float dist2d(Vec3 a, Vec3 b) {
    const float dx = a.x - b.x, dy = a.y - b.y;
    return std::sqrt(dx * dx + dy * dy);
}

// ---- the running game build ------------------------------------------------------------------
namespace build {
uint32_t id();       // the game executable's build stamp
const char* name();  // "Xbox Series 1.0.2.1"
bool known();        // false: no table in src/builds/ for this build; the newest table is used instead
}  // namespace build

// ---- the player and the world around them ----------------------------------------------------
namespace world {
Handle player();                                    // the ped you control
Handle playerVehicle();                             // the vehicle you're using, or none
int wantedLevel();
int wantedScore();                                 // LAW::GET_WANTED_SCORE (fault-guarded; ped first, index fallback)
bool clearWanted();                                // CLEAR_PLAYER_WANTED_LEVEL (fault-guarded)
bool playerShooting();
Handle aimedEntity();                               // what you're free-aiming at right now (any entity)
Handle aimedPed();                                  // the ped you aim at now: free aim, else lock-on / aim assist
Handle recentAimedPed(double maxAgeSeconds);        // the ped you aim at, or aimed at within that time
void aimDiagnostics(int* free, int* lock, int* cone, int* how);  // flags from the last aim probe
std::vector<Handle> nearbyPeds(float radius, int max);  // not you, not other players; nearest first
std::vector<Handle> nearbyVehicles(float radius, int max);  // not the one you're in; nearest first
std::vector<Handle> pedsNear(Handle ped, int max);       // the game's nearby list of any ped (yours is short, ~16)
std::vector<Handle> vehiclesNear(Handle ped, int max);   // the vehicles in that ped's nearby list
bool groundZ(Vec3 at, float* z);                      // GET_GROUND_Z_AND_NORMAL_FOR_3D_COORD from z=1000 (answers the roof indoors)
// The same downward ground probe started at fromZ instead of z=1000 (at.x/at.y are used, at.z is ignored): with
// fromZ just above a player's feet it can find the floor of an interior. Read-only, fault-guarded like waterHeight.
// Whether this game build honours the start height is unverified in game; a probe that ignores it answers the roof.
bool groundZFrom(Vec3 at, float fromZ, float* z);
bool waterHeight(Vec3 at, float* surface);          // GET_WATER_HEIGHT; false when there is no water there (fault-guarded)
// Placement probes (used by the World API's find_spawn_point; all fault-guarded). collisionLoaded also requests the
// collision; call it in a loop with a frame wait. The vehicle-node pair fills a point and its road heading.
bool collisionLoaded(Vec3 at);
bool safeCoordForPed(Vec3 at, bool onGround, int flags, Vec3* out);       // GET_SAFE_COORD_FOR_PED
bool closestVehicleNode(Vec3 at, Vec3* out, float* heading);              // GET_CLOSEST_VEHICLE_NODE_WITH_HEADING
bool vehicleNodeFavourDirection(Vec3 at, Vec3 dir, int nth, Vec3* out, float* heading);
int nthVehicleNodeIdWithHeading(Vec3 at, int nth, Vec3* out, float* heading);  // nth node's id; -1: none/off
bool vehicleNodePosition(int id, Vec3* out);                              // GET_VEHICLE_NODE_POSITION
int interiorFromCollision(Vec3 at);                                       // GET_INTERIOR_FROM_COLLISION
bool sphereVisible(Vec3 at, float radius);                               // IS_SPHERE_VISIBLE
// Is the player inside? Four probes: the interior id/room/scene natives (unverified in this game, so each one is
// fault-guarded) and a roof test: groundZ always probes from z=1000, so a ground above the player means cover.
// A positive native sample needs 2 of 3 probes to agree. If the natives fault or disagree with the outdoors roof
// test, fallback is set and positive follows the roof test. Neither probe answering leaves positive false and
// nativeAnswered/roofKnown false; a caller can then keep doing what it was doing.
struct Inside {
    int id = 0;               // GET_INTERIOR_FROM_ENTITY (0: none)
    int valid = 0;            // IS_VALID_INTERIOR(id)
    uint64_t room = 0;        // GET_ROOM_KEY_FROM_ENTITY
    int scene = 0;            // IS_INTERIOR_SCENE
    float roofZ = 0;          // ground probe from z=1000
    bool roof = false;        // roofZ > player z + 2.5 m
    bool roofKnown = false;   // the ground probe answered
    bool nativeAnswered = false;  // at least one of the three interior natives answered
    bool fallback = false;    // natives faulted or were outvoted by the outdoor roof test
    bool positive = false;    // inside by the 2-of-3 vote, or by the roof test in fallback
};
bool inside(Inside* out);
// One LOS shape probe. Raw result cells are kept for the lab: only the SDK's status==2 hit bit and the
// reported end point are interpreted beyond logging.
struct ShapeResult {
    int status = 0;
    bool answered = false;
    bool hit = false;
    alignas(16) uint64_t hitRaw[2] = {}, endRaw[2] = {}, normalRaw[2] = {}, entityRaw[2] = {};
    Vec3 point;
    float distance = -1.f;
};
// ignore: the entity the ray starts inside and must not hit. Default is the player, which is right for the aim
// probe; climb probes start at a guard, so they pass that guard.
bool losProbe(Vec3 from, Vec3 to, ShapeResult* out, Handle ignore = {});
// Placement probes have their own budget, so they never steal the shared climb probe throttle. Begin a fresh budget
// (maxProbes) at the start of a placement query; losProbeBudgeted spends from it and shares the session
// fault kill switch: one fault turns both paths off. Worker fiber only.
void beginPlacementProbes(int maxProbes);
bool losProbeBudgeted(Vec3 from, Vec3 to, ShapeResult* out, Handle ignore = {});
bool waypoint(Vec3* out);                           // false: no waypoint set (z may be 0: not loaded yet)
void clock(int* hours, int* minutes);               // the game's time of day
bool playerAiming();                                // free aiming with a weapon (corroborated, not verified)
Handle storyCharacter();                            // Jason or Lucia, even while you're another ped (then hidden nearby)
// A line through the world (buildings, vehicles, peds; `ignore` isn't hit). Unknown: the game gave no answer.
enum class Probe : uint8_t { Unknown, Clear, Hit };
Probe probe(Vec3 from, Vec3 to, Handle ignore, Vec3* hitAt, Handle* hitEntity);
}  // namespace world

// ---- the screen and the camera that renders it ----------------------------------------------
namespace screen {
bool project(Vec3 w, float* x, float* y);           // window fractions 0..1 (origin top left); false: off screen
Vec3 cameraPosition();                              // the camera the game rendered this frame
Vec3 gameplayCameraPosition();                      // the gameplay camera: where the crosshair's line starts
float cameraYaw();                                  // radians; forward = (-sin yaw, cos yaw, 0)
}  // namespace screen

// ---- any entity ------------------------------------------------------------------------------
namespace entity {
bool exists(Handle e);
bool isPed(Handle e);
bool isDead(Handle e);
Vec3 position(Handle e);
float heading(Handle e);                            // the game's own unit (radians in GTA VI)
void setHeading(Handle e, float h);
Vec3 offset(Handle e, float right, float forward, float up);  // a point relative to the entity
float speed(Handle e);                              // m/s
float heightAboveGround(Handle e);                  // GET_ENTITY_HEIGHT_ABOVE_GROUND; -1 when it faults
bool inAir(Handle e);
int health(Handle e);
int maxHealth(Handle e);
void setHealth(Handle e, int value);                // sets the maximum too
void setHealthBy(Handle e, int value, Handle source);  // health only, the loss counted as source's doing (a kill too)
void push(Handle e, Vec3 force);                    // a shove in world directions (an impulse, as Super Jump's)
void setInvincible(Handle e, bool on);              // no damage at all
void keep(Handle e);                                // never streamed out or cleaned up by the game
bool isMissionEntity(Handle e);                     // IS_ENTITY_A_MISSION_ENTITY, fault-guarded; false when off
bool noLongerNeeded(Handle e);                      // SET_ENTITY_AS_NO_LONGER_NEEDED, fault-guarded; the game's again
void teleport(Handle e, Vec3 at);
bool remove(Handle& e);                             // true when it is gone
uint64_t model(Handle e);                           // the game's 64-bit model key
bool damagedByAnyPed(Handle e);
bool damagedBy(Handle victim, Handle attacker);
bool damagedByGuarded(Handle victim, Handle attacker, int& out);  // 1 hurt by attacker, 0 not, false when unavailable or faulted (read-only)
void clearDamage(Handle e);                         // forget who last hurt it
void shieldFrom(Handle e, uint32_t side);           // nobody in that relationship group can hurt it
bool setCanClimb(Handle e, bool on);                // SET_CAN_CLIMB_ON_ENTITY (fault-guarded)
bool setCanAutoVault(Handle e, bool on);            // SET_CAN_AUTO_VAULT_ON_ENTITY (fault-guarded)
}  // namespace entity

// ---- peds ------------------------------------------------------------------------------------
namespace ped {
bool isPlayer(Handle p);
bool isHuman(Handle p);                             // false for animals (the Animations page filters on it)
bool isRagdoll(Handle p);
bool isFalling(Handle p);
bool isClimbing(Handle p);                          // IS_PED_CLIMBING (fault-guarded)
bool isVaulting(Handle p);                          // IS_PED_VAULTING (fault-guarded)
bool inWater(Handle p);                             // IS_ENTITY_IN_WATER (fault-guarded)
bool isSwimming(Handle p);                          // IS_PED_SWIMMING (fault-guarded)
float heightAboveGround(Handle p);                  // GET_ENTITY_HEIGHT_ABOVE_GROUND; -1 when it faults
bool isShooting(Handle p);
bool isFleeing(Handle p);
bool inCombatWith(Handle p, Handle target);
int inCombatWithGuarded(Handle p, Handle target);  // 1 in combat, 0 not, -1 on a native fault (ped_targets_player)
bool isDown(Handle p);                              // dead or out of a fight (this build's rules: builds/)
Handle vehicleUsing(Handle p);                      // in it, or getting in or out
bool isKilled(Handle p);                            // dead as this build leaves them: flagged dead, or at or below down health
bool inAnyVehicle(Handle p);                        // sitting in one now (IS_PED_IN_ANY_VEHICLE, as Freeze World uses it)

// Behaviour
void ignoreEvents(Handle p);                        // no reacting to fear and shock events; keep our task
void setAim(Handle p, int accuracy, int shootRate);
bool setAccuracyGuarded(Handle p, int accuracy);    // SET_PED_ACCURACY 0-100, fault-guarded
void setRagdoll(Handle p, bool allowed);            // from anything, the player's bumps included
void resistKnockdown(Handle p);                     // bullet hits and bumps don't knock it over
void giveWeaponSet(Handle p, int index);            // the game's loadouts, see weaponSetNames()
const char* const* weaponSetNames();
int weaponSetCount();
bool hasWeapon(Handle p, uint32_t hash);            // guarded HAS_PED_GOT_WEAPON
uint32_t heldWeapon(Handle p);                      // guarded _GET_PED_CURRENT_HELD_WEAPON; 0 if it faults
bool setCurrentWeapon(Handle p, uint32_t hash);     // guarded SET_CURRENT_PED_WEAPON
bool setInfiniteClipGuarded(Handle p, bool on);     // guarded SET_PED_INFINITE_AMMO_CLIP (TRUE = bottomless clip)
bool isShootingGuarded(Handle p);                   // guarded IS_PED_SHOOTING; false if it faults or is off
bool isDoingDriveByGuarded(Handle p);               // guarded IS_PED_DOING_DRIVEBY; false if it faults or is off
bool removeWeaponsOfTypeGuarded(Handle p, int carryClass);  // guarded _REMOVE_PED_WEAPONS_OF_TYPE; worker fiber only
int carryingWeaponStateGuarded(Handle p, uint32_t hash);  // guarded IS_PED_CARRYING_WEAPON: 1 on the body, 0 not, -1 unreadable
int hasWeaponStateGuarded(Handle p, uint32_t hash);       // guarded HAS_PED_GOT_WEAPON: 1 has it (body or stored), 0 not, -1 unreadable
void setCombatAbility(Handle p, int ability);       // guarded SET_PED_COMBAT_ABILITY
void setCombatRange(Handle p, int range);           // guarded SET_PED_COMBAT_RANGE
bool giveWeaponItem(Handle p, uint32_t hash);       // worker fiber only: item-async give with ammo, may wait
bool giveWeaponItemAmmo(Handle p, uint32_t hash, int ammo);  // worker fiber only: same, with a count
bool rappelFromHeli(Handle p);                      // TASK_RAPPEL_FROM_HELI(ped, 10.0) (fault-guarded)
bool parachute(Handle p);                           // TASK_PARACHUTE + FORCE_PED_TO_OPEN_PARACHUTE (fault-guarded)
int parachuteState(Handle p);                       // GET_PED_PARACHUTE_STATE; -1 when off or faulted

// Tasks
void clearTasks(Handle p, bool immediately);
bool clearTasksGuarded(Handle p);                   // CLEAR_PED_TASKS, fault-guarded; false when it faults or is off
int forgetPlayerGuarded(Handle p, Handle player);   // 0 ok; 1..3 the guarded native that failed (clear, forget, clear damage)
void fight(Handle p, Handle target);
bool fightGuarded(Handle p, Handle target);         // TASK_COMBAT_PED, fault-guarded; false when refused or off
void follow(Handle p, Handle leader, Vec3 offset, float pace);  // pace: 1 walk, 2 run, 3 sprint
void standStill(Handle p);
bool goToCoord(Handle p, Vec3 at, float speed, Handle veh = Handle{}, bool stopRange = false, uint32_t hash = 0, float stopDistance = 0.f);
bool faceCoord(Handle p, Vec3 at, int ms);
bool taskClimb(Handle p, bool force);               // TASK_CLIMB (fault-guarded); needs a climbable surface
void leaveVehicle(Handle p);
bool leaveVehicleGuarded(Handle p);                 // TASK_LEAVE_ANY_VEHICLE, fault-guarded
bool putInVehicle(Handle p, Handle vehicle, int seat);
bool putInVehicleGuarded(Handle p, Handle vehicle, int seat);  // SET_PED_INTO_VEHICLE, fault-guarded
void registerTarget(Handle p, Handle target);       // tells a fighting ped about another enemy
Handle currentTarget(Handle p);                     // who it is after right now (combat or the law's chase), or none
void forgetTarget(Handle p, Handle target);         // takes target off its list of enemies
bool facing(Handle p, Handle other, float degrees); // other is within that cone in front of it
void clearDefensiveArea(Handle p);

// Sides and groups
uint32_t side(Handle p);                            // relationship group hash
uint32_t sideGuarded(Handle p);                     // the same read, fault-guarded (0 when refused or off)
void setSide(Handle p, uint32_t side);
bool setSideGuarded(Handle p, uint32_t side);       // the same write, fault-guarded; false when refused or off
void setHomeSide(Handle p, uint32_t side);          // the group the game puts it back in (default: the model's own)
void stripLaw(Handle p);                            // no police, guard or bounty role: it reports, arrests and chases no one
uint32_t homeSide(Handle p);
uint32_t homeSideGuarded(Handle p);                 // the same read, fault-guarded (0 when refused or off)
bool canSee(Handle p, Handle target);               // in its fight, it can see that target
int relationTo(Handle p, Handle other);
Handle groupOf(Handle leader);                      // none while the game has taken the group away
bool inGroup(Handle p, Handle group);
void joinGroup(Handle p, Handle group);
void leaveGroup(Handle p);
void setGroupTeleport(Handle p, Handle group, bool allowed);  // the game's "pop to the leader"
// Relationship groups. createSide makes a group you own; removeSide frees it. All fault-guarded: a native that
// faults is off for the session and the call reads as 0 / false.
uint32_t createSide(const char* name);              // the group hash, or 0
bool setSideRelation(uint32_t a, uint32_t b, int level);
bool removeSide(uint32_t side);
}  // namespace ped

// ---- weapons ---------------------------------------------------------------------------------
namespace weapon {
uint32_t held(Handle p);                            // the weapon in its hands (the unarmed hash with none)
bool isGun(uint32_t weapon);                        // fires bullets: not unarmed, melee, a throwable or a tool
bool isMelee(uint32_t weapon);                      // a blade, bat or club (the game's melee group), not fists
bool isLongGun(uint32_t weapon);                    // carried as a long gun, not a handgun (Kerosene's weapon list)
bool carries(Handle p, uint32_t weapon);            // on its body (what its weapon wheel would show)
std::vector<uint32_t> carried(Handle p);            // every weapon on its body, from Kerosene's weapon list
// Worker fiber only (these wait): one weapon, as the Weapons page gives it (with ammo); one it carries into its hands,
// waiting until it's there (false: it isn't); and every gun taken off.
bool equip(Handle p, uint32_t weapon);
bool clearGuns(Handle p);                           // every gun on its body taken off, nothing dropped; false: some stayed
bool give(Handle p, uint32_t weapon);
void fireBullet(Vec3 from, Vec3 to, int damage, uint32_t weapon, Handle owner);  // one bullet of it, owner's shot
}  // namespace weapon
// ---- ped tags ---------------------------------------------------------------------------------
// Reads the World API needs to describe a ped. Fault-guarded like the other probes: a fault turns that read off
// for the session with a single log line, and it reads as false.
namespace tags {
bool pedArmed(Handle p, int type);  // IS_PED_ARMED (type 1 melee, 2 gun: the split is unverified)
}  // namespace tags

namespace vehicle {
bool seatFree(Handle v, int seat);
Handle pedInSeat(Handle v, int seat);
bool driveTo(Handle v, Vec3 at, float speed, int style);  // TASK_VEHICLE_DRIVE_TO_COORD (fault-guarded)
// Field-tested World API vehicle calls. All fault-guarded; a fault switches that native off for the session.
bool prepare(Handle v);                                  // unfreeze + engine on (no wait)
bool driveToEx(Handle v, Vec3 at, float speed, int style, float stopRange);  // TASK_VEHICLE_DRIVE_TO_COORD, -1 tail
bool wander(Handle v, float speed, int style);           // TASK_VEHICLE_DRIVE_WANDER
bool onGroundProperly(Handle v);                         // SET_VEHICLE_ON_GROUND_PROPERLY
void missionEntity(Handle e);                            // SET_ENTITY_AS_MISSION_ENTITY
int frozen(Handle v);                                    // _IS_ENTITY_FROZEN; -1 when unknown
int driveTaskStatus(Handle driver);                      // raw GET_SCRIPT_TASK_STATUS of the drive-to task; -1 unknown
int unload(Handle v, int flags);                         // TASK_LEAVE_VEHICLE on every occupant; ordered out, or -1
// Aircraft (by model key, from the model list and the mixed-category name list; not the running game).
enum class AirKind : uint8_t { None, Heli, Plane };
AirKind airKind(uint64_t modelKey);
// The air calls. All fault-guarded; a fault switches that native off for the session.
bool engineOn(Handle v);                                 // SET_VEHICLE_ENGINE_ON(v, TRUE, TRUE, FALSE)
bool setVelocity(Handle v, Vec3 vel);                    // SET_ENTITY_VELOCITY
bool taskHeliMission(Handle pilot, Handle v, Handle target, Vec3 at, int mission, float speed, float radius,
                     float heading, int maxHeight, float minHeight);
bool taskPlaneMission(Handle pilot, Handle v, Handle target, Vec3 at, int mission, float speed, float radius,
                      int maxHeight);
bool taskHeliChase(Handle pilot, Handle target, Vec3 offset);
// Boats: fault-guarded wrappers for IS_THIS_MODEL_A_BOAT, TASK_BOAT_MISSION, SET_BOAT_ANCHOR,
// SET_BOAT_IGNORE_LAND_PROBES and SET_BOAT_DISABLE_AVOIDANCE.
bool isBoat(uint64_t modelKey);
bool taskBoatMission(Handle driver, Handle boat, Vec3 at, float speed, int mission, int beach);
bool setBoatAnchor(Handle v, bool on);
bool setBoatIgnoreLandProbes(Handle v, bool on);
bool setBoatDisableAvoidance(Handle v, bool on);
// Experimental trains: SET_MISSION_TRAIN_COORDS, _HAS_TRAIN_LOADED, _IS_ENTITY_ON_TRAIN_TRACK, SET_TRAIN_SPEED,
// SET_TRAIN_CRUISE_SPEED and DELETE_MISSION_TRAIN (with an out cell, as the native expects a pointer).
bool setMissionTrainCoords(Handle t, Vec3 at, float heading);
bool hasTrainLoaded(Handle t);
bool isOnTrainTrack(Handle e);
bool setTrainSpeed(Handle t, float speed);
bool setTrainCruiseSpeed(Handle t, float speed);
bool deleteMissionTrain(Handle t);
}  // namespace vehicle

// ---- the game's own map blips (minimap and pause map) ----------------------------------------
// A blip is an int handle, 0 for none. Styles, icons and modifiers are the game's names as util::joaat hashes
// (blip_style_enemy, blip_npc, blip_modifier_pulse_forever ...: research/map/BLIPS.md). The game checks every
// handle, so a stale one is harmless; it removes a blip that follows an entity when that entity goes.
namespace blips {
bool available();                                   // every native below is in the running game
int addAt(Vec3 at, uint32_t style);                 // a blip at a point (tested in game)
bool attach(int& blip, Handle e);                   // make it follow e (tested); the handle may change
void setIcon(int blip, uint32_t icon);              // the icon drawn (tested); 0 is ignored
bool setScale(int blip, float scale);               // 1 = the style's size (not yet tested)
bool addModifier(int blip, uint32_t modifier);      // pulse, hidden ... (not yet tested)
void setPriority(int blip, int priority);           // draw order on the map, higher on top (queued by the game; any int)
bool moveTo(int blip, Vec3 at);                     // SET_BLIP_COORDS (tested): for blips that aren't pinned
bool exists(int blip);
Vec3 position(int blip);
void remove(int& blip);                             // and sets it to 0 (tested)
// The same calls behind SEH, for callers that make many blips. A fault turns that native off for the session
// (one log line) and the call returns as refused; guardOff() says any of the three has faulted.
bool guardOff();
int addGuarded(Vec3 at, uint32_t style);            // 0: refused, or off
bool existsGuarded(int blip);                       // false when off
void removeGuarded(int& blip);                      // sets it to 0; skipped (and zeroed) when remove is off
bool setScaleGuarded(int blip, float scale);        // false: refused or off (an experimental blip size)
bool setColourGuarded(int blip, uint32_t colour);   // _BLIP_OVERRIDE_COLOUR (0xB8122E322D15FD34); colour is a hash
}  // namespace blips

// ---- models (worker) -------------------------------------------------------------------------
namespace assets {
bool loadModel(uint64_t key, int timeoutMs);        // worker
void releaseModel(uint64_t key);
bool createPed(uint64_t key, Vec3 at, float heading, Handle* out);  // worker
}  // namespace assets

// ---- combat settings -------------------------------------------------------------------------
// Kerosene's names for the game's combat settings. Each build table maps them to that build's ids;
// a setting the running build has no id for is skipped, never guessed.
namespace combat {
enum class Flag : uint8_t {
    AlwaysFight, AlwaysFlee, CanBeOverwhelmed, CanCharge, CanChaseTargetOnFoot, CanCommandeerVehicles,
    CanFightArmedPedsWhenNotArmed, CanInvestigate, DisableBulletReactions, DisableEntryReactions,
    DisableFleeFromCombat, DisablePinnedDown, DisableReactToBuddyShot, DisableSeekDueToLineOfSight, DoDrivebys,
    FleeIfVehicleDamaged, FleeWhilstInVehicle, LeaveVehicles, MaintainMinDistanceToTarget,
    OpenCombatWhenDefensiveAreaIsReached, PermitChargeBeyondDefensiveArea, QuitWhenTargetFleesInteractionFight,
    SwitchToAdvanceIfCantFindCover, UseCover, UseVehicle, FleeIfAnyPassengerDamagedByTarget, WaitToFleeUntilSiege,
    WaitToFleeUntilBreach, CanShootFromBoat, AllowFleeAsAmbientBoatOwner,
    FleeIfAmbientAndInDifferentInteriorThanTarget, IntimidatedWhenDisarmed, CanArrest, CanExecuteTarget,
    UseSweptSphereFriendlyBlockingDetection,
    Count
};
enum class Float : uint8_t {
    BulletReactionChance, ChanceOfLastManFleeFromCombat, DisarmWhenShotChance, MaxShootingDistance,
    MinimumDistanceToTarget, PinnedDownHeavilySuppressedAmount, PinnedDownModeratelySuppressedAmount,
    StartStandAndFireDistance, TriggerChargeTimeFar, TriggerChargeTimeNear, StumbleOnShotAtChance,
    Count
};
enum class Movement : uint8_t { Stationary, Defensive, WillAdvance, WillRetreat, Count };
enum class Ability : uint8_t { Poor, Average, Professional, Count };
enum class Range : uint8_t { Near, Medium, Far, VeryFar, Count };
enum class TargetLoss : uint8_t { ExitTask, NeverLoseTarget, SearchForTarget, Count };

struct Style {
    Ability ability = Ability::Professional;
    Movement movement = Movement::Stationary;
    Range range = Range::Far;
    TargetLoss targetLoss = TargetLoss::NeverLoseTarget;
    std::vector<Flag> on, off;
    std::vector<std::pair<Float, float>> floats;
};
void apply(Handle p, const Style& s);
bool attributes(Handle p, const std::vector<Flag>& on, const std::vector<Flag>& off);  // only these flags via SET_PED_COMBAT_ATTRIBUTES (fault-guarded); false when the native is unusable or faults
void attribute(Handle p, int attribute, bool on);  // SET_PED_COMBAT_ATTRIBUTES (fault-guarded)
void sphereDefensiveArea(Handle p, Vec3 at, float radius, bool p3, bool p4, bool p5);  // fault-guarded
int flag(Handle p, Flag f);       // 1 or 0 as the game holds it; -1: this build has no id for it
float value(Handle p, Float f);   // NAN: this build has no id for it
int movement(Handle p);           // the game's movement id as it holds it
}  // namespace combat

}  // namespace engine
