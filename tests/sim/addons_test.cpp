// Kerosene - simulator test for the addon API (addons.cpp). Built with sim.cpp by run_sim.sh.
// By NaVAWU (github.com/NaVAWU), pull request #30; checks for the 0.10.0 merge fixes added on merge. The API 1.2 spawning
// checks are from Kyuhl's pull request #102 (github.com/Kyuhl), with more for what 0.12.1 added on merge.
#include "kerosene.h"

// A fake addon: what an addon author's code looks like from the other side of the C API.
struct FakeAddon {
    const KeroseneApiV1* api = nullptr;
    int ticks = 0, actions = 0, toggle = -1, jobs = 0, inits = 0, shutdowns = 0, lateInits = 0;
    uint32_t reason = 99;
    bool boomTick = false, slowTick = false;
    int opened = 0, closed = 0, spawned = 0, modelChanges = 0, unsubHandle = 0;
    uint32_t spawnKind = 99;
    uint64_t spawnModel = 0, oldModel = 0, newModel = 0;
    KeroItem actionItem = 0, toggleItem = 0;
};
static FakeAddon gA;
static int32_t KEROSENE_CALL fakeInfo(KeroseneAddonInfoV1* o) {
    o->abi_major = 1; o->abi_minor = 1;
    strcpy(o->id, "test.fake"); strcpy(o->name, "Fake Addon"); strcpy(o->version, "1.2");
    return KEROSENE_OK;
}
static int32_t KEROSENE_CALL fakeInfoBadAbi(KeroseneAddonInfoV1* o) { fakeInfo(o); strcpy(o->id, "test.bad"); o->abi_major = 2; return KEROSENE_OK; }
static void KEROSENE_CALL fakeTick(void*, double) {
    ++gA.ticks;
    if (gA.boomTick) throw 1;
    if (gA.slowTick) g_simTime += 0.02;  // the simulated clock: this call takes 20 ms
}
static void KEROSENE_CALL fakeAction(void*) { ++gA.actions; }
static void KEROSENE_CALL fakeToggle(void*, int32_t v) { gA.toggle = v; }
static void KEROSENE_CALL fakeInt(void*, int32_t) {}
static void KEROSENE_CALL fakeText(void*, char* out, uint32_t cap) { snprintf(out, cap, "ok"); }
static void KEROSENE_CALL fakeJob(void*) { ++gA.jobs; }
static int gOff = 0, gReload = 0, gTele = 0, gClean = -1; static float gTeleX = 0;
static void KEROSENE_CALL fakeEvent(void*, const KeroEventV1* e) {
    if (e->type == KEROSENE_EVENT_EFFECTS_OFF) ++gOff;
    else if (e->type == KEROSENE_EVENT_DATA_RELOADED) ++gReload;
    else if (e->type == KEROSENE_EVENT_TELEPORTED) { ++gTele; gTeleX = static_cast<const KeroTeleportedV1*>(e->data)->x; }
    else if (e->type == KEROSENE_EVENT_CLEAN_MODE_CHANGED) gClean = int(static_cast<const KeroCleanModeV1*>(e->data)->on);
    if (e->type == KEROSENE_EVENT_MENU_OPENED) ++gA.opened;
    else if (e->type == KEROSENE_EVENT_MENU_CLOSED) ++gA.closed;
    else if (e->type == KEROSENE_EVENT_ENTITY_SPAWNED) {
        const KeroEntitySpawnedV1* d = static_cast<const KeroEntitySpawnedV1*>(e->data);
        ++gA.spawned; gA.spawnKind = d->kind; gA.spawnModel = d->model;
    } else if (e->type == KEROSENE_EVENT_PLAYER_MODEL_CHANGED) {
        const KeroModelChangedV1* d = static_cast<const KeroModelChangedV1*>(e->data);
        ++gA.modelChanges; gA.oldModel = d->old_model; gA.newModel = d->new_model;
    }
}
static int32_t KEROSENE_CALL fakeInit(const KeroseneApiV1* a) {
    gA.api = a;
    ++gA.inits;
    gA.reason = a->init_reason;
    void* c = a->context;
    a->register_tick(c, fakeTick, nullptr);
    if (KEROSENE_API_HAS(a, subscribe)) {
        gA.unsubHandle = a->subscribe(c, KEROSENE_EVENT_MENU_OPENED, fakeEvent, nullptr);
        a->subscribe(c, KEROSENE_EVENT_MENU_CLOSED, fakeEvent, nullptr);
        a->subscribe(c, KEROSENE_EVENT_ENTITY_SPAWNED, fakeEvent, nullptr);
        a->subscribe(c, KEROSENE_EVENT_PLAYER_MODEL_CHANGED, fakeEvent, nullptr);
        for (int t = KEROSENE_EVENT_EFFECTS_OFF; t <= KEROSENE_EVENT_CLEAN_MODE_CHANGED; ++t) a->subscribe(c, t, fakeEvent, nullptr);
    }
    KeroMenu m = a->menu_create(c, "Fake");
    gA.actionItem = a->add_action(c, m, "Do It", "does it", fakeAction, nullptr);
    gA.toggleItem = a->add_toggle(c, m, "Flag", "a flag", 0, fakeToggle, nullptr);
    a->add_int(c, m, "Level", "", 5, 0, 10, 1, "%s %n", fakeInt, nullptr);
    const char* opts[] = {"One", "Two"};
    a->add_list(c, m, "Mode", "", opts, 2, 0, fakeInt, nullptr);
    a->add_info(c, m, "Status", "", fakeText, nullptr);
    return KEROSENE_OK;
}
static void KEROSENE_CALL fakeShutdown() { ++gA.shutdowns; }
static int32_t KEROSENE_CALL lateInfo(KeroseneAddonInfoV1* o) { fakeInfo(o); strcpy(o->id, "test.late"); strcpy(o->name, "Late Addon"); return KEROSENE_OK; }
static int32_t KEROSENE_CALL lateInit(const KeroseneApiV1*) { ++gA.lateInits; return KEROSENE_OK; }


// A second fake that exercises the corners of the API: bad formats, long text, limits, hidden pages, unregister.
struct Misc {
    const KeroseneApiV1* api = nullptr;
    KeroMenu m1 = 0, m2 = 0, many = 0;
    KeroItem fl = 0;
    int unregisterResult = -1, bigList = -1, okList = -1, menus33 = -1;
};
static Misc gM;
static int32_t KEROSENE_CALL miscInfo(KeroseneAddonInfoV1* o) { fakeInfo(o); strcpy(o->id, "test.misc"); strcpy(o->name, "Misc Addon"); return KEROSENE_OK; }
static int32_t KEROSENE_CALL miscInit(const KeroseneApiV1* a) {
    gM.api = a;
    void* c = a->context;
    gM.m1 = a->menu_create(c, "Misc");
    gM.m2 = a->menu_create(c, "Second");
    std::string longLabel(200, 'L'), longDesc(600, 'D');
    a->add_action(c, gM.m1, longLabel.c_str(), longDesc.c_str(), nullptr, nullptr);
    gM.fl = a->add_float(c, gM.m1, "Float", "", 0.5f, 0.f, 1.f, 0.25f, "%s", nullptr, nullptr);
    a->add_int(c, gM.m1, "Int %n", "", 1, 0, 9, 1, "%n", nullptr, nullptr);
    a->add_int(c, gM.m1, "Int meters", "", 1, 0, 9, 1, "%d m", nullptr, nullptr);
    a->add_int(c, gM.m1, "Int two", "", 1, 0, 9, 1, "%d%d", nullptr, nullptr);
    a->add_int(c, gM.m1, "Int wide", "", 1, 0, 9, 1, "%5d", nullptr, nullptr);
    a->add_int(c, gM.m1, "Int percent", "", 1, 0, 9, 1, "%d%%", nullptr, nullptr);
    a->add_int(c, gM.m1, "Int huge width", "", 1, 0, 9, 1, "%999d", nullptr, nullptr);
    a->add_int(c, gM.m1, "Int star", "", 1, 0, 9, 1, "%*d", nullptr, nullptr);
    a->add_int(c, gM.m1, "Int backwards", "", 1, 9, 0, 1, "%d", nullptr, nullptr);
    std::vector<const char*> opts(129, "x");
    gM.bigList = int(a->add_list(c, gM.m1, "Too many", "", opts.data(), 129, 0, nullptr, nullptr));
    gM.okList = int(a->add_list(c, gM.m1, "Many", "", opts.data(), 128, 500, nullptr, nullptr));
    a->add_link(c, gM.m1, "To second", "", gM.m2);
    gM.many = a->menu_create(c, "Many items");
    gM.menus33 = 0;
    for (int i = 0; i < 40; ++i) gM.menus33 += a->menu_create(c, "extra") != 0;
    return KEROSENE_OK;
}
static int32_t KEROSENE_CALL dotsInfo(KeroseneAddonInfoV1* o) { fakeInfo(o); strcpy(o->id, ".."); return KEROSENE_OK; }
static int32_t KEROSENE_CALL dotsInfo2(KeroseneAddonInfoV1* o) { fakeInfo(o); strcpy(o->id, "a..b"); return KEROSENE_OK; }
static const KeroseneApiV1* gD = nullptr;
static int32_t KEROSENE_CALL dataInfo(KeroseneAddonInfoV1* o) { fakeInfo(o); strcpy(o->id, "test.data"); strcpy(o->name, "Data Addon"); return KEROSENE_OK; }
static int32_t KEROSENE_CALL dataInit(const KeroseneApiV1* a) { gD = a; return KEROSENE_OK; }
struct Saved { const KeroseneApiV1* api = nullptr; KeroItem t = 0, i = 0, f = 0, l = 0, x = 0, act = 0; int gotT = -1, gotI = -1, gotL = -1, calls = 0; float gotF = -1; std::string gotX; };
static Saved gS;
static int32_t KEROSENE_CALL savedInfo(KeroseneAddonInfoV1* o) { fakeInfo(o); strcpy(o->id, "test.saved"); strcpy(o->name, "Saved Addon"); return KEROSENE_OK; }
static void KEROSENE_CALL svT(void*, int32_t v) { gS.gotT = v; ++gS.calls; }
static void KEROSENE_CALL svI(void*, int32_t v) { gS.gotI = v; ++gS.calls; }
static void KEROSENE_CALL svL(void*, int32_t v) { gS.gotL = v; ++gS.calls; }
static void KEROSENE_CALL svF(void*, float v) { gS.gotF = v; ++gS.calls; }
static void KEROSENE_CALL svX(void*, const char* v) { gS.gotX = v; ++gS.calls; }
static int32_t KEROSENE_CALL savedInit(const KeroseneApiV1* a) {
    gS.api = a;
    void* c = a->context;
    const KeroMenu m = a->menu_create(c, "Saved Page");
    gS.t = a->add_toggle(c, m, "Saved Toggle", "", 0, svT, nullptr);
    gS.i = a->add_int(c, m, "Saved Int", "", 5, 0, 10, 1, "%d", svI, nullptr);
    gS.f = a->add_float(c, m, "Saved Float", "", 0.5f, 0.f, 1.f, 0.1f, "%.2f", svF, nullptr);
    const char* o[] = {"A", "B", "C"};
    gS.l = a->add_list(c, m, "Saved List", "", o, 3, 0, svL, nullptr);
    gS.x = a->add_text_input(c, m, "Saved Text", "", "Type:", "default", svX, nullptr);
    gS.act = a->add_action(c, m, "Not Saved", "", nullptr, nullptr);
    const KeroItem all[] = {gS.t, gS.i, gS.f, gS.l, gS.x};
    for (KeroItem h : all) a->item_set_saved(c, h, 1);
    if (a->item_set_saved(c, gS.act, 1) == KEROSENE_OK) return KEROSENE_ERROR;  // an action has no value to keep
    return KEROSENE_OK;
}
static int32_t KEROSENE_CALL failInfo(KeroseneAddonInfoV1* o) { fakeInfo(o); strcpy(o->id, "test.failing"); strcpy(o->name, "Failing Addon"); return KEROSENE_OK; }
static int gFailInits = 0;
static int32_t KEROSENE_CALL failInit(const KeroseneApiV1*) { ++gFailInits; return KEROSENE_ERROR; }

// An addon that spawns through Kerosene (ABI 1.2, Kyuhl's #102): only from inside its own job.
struct Spawner {
    const KeroseneApiV1* api = nullptr;
    uint64_t vkey = 0, pkey = 0, okey = 0, lazy = 0;
    uint64_t veh[2] = {}, ped[2] = {}, obj[2] = {}, lz[2] = {}, extra[2] = {};
    int32_t rv = -1, rp = -1, ro = -1, rl = -1, rBad = -1, rNan = -1, rWrong = -1, rExtra = -1;
    double wrongTook = -1;
    int told = 0, jobsDone = 0, tickTries = 0, tickRefused = 0, inits = 0;
    bool tickTry = false, badZeroed = false;
};
static Spawner gP;
extern double g_simTime;
static int32_t KEROSENE_CALL spInfo(KeroseneAddonInfoV1* o) { fakeInfo(o); strcpy(o->id, "test.spawner"); strcpy(o->name, "Spawner Addon"); o->abi_minor = 2; return KEROSENE_OK; }
static void KEROSENE_CALL spEvent(void*, const KeroEventV1* e) { if (e->type == KEROSENE_EVENT_ENTITY_SPAWNED) ++gP.told; }
static void KEROSENE_CALL spTick(void*, double) {
    if (!gP.tickTry) return;
    uint64_t h[2];
    ++gP.tickTries;
    gP.tickRefused += gP.api->spawn_vehicle(gP.api->context, gP.vkey, 1.f, 2.f, 3.f, 0.f, h) == KEROSENE_NOT_IN_JOB;
}
static int32_t KEROSENE_CALL spInit(const KeroseneApiV1* a) {
    gP.api = a;
    ++gP.inits;
    if (!KEROSENE_API_HAS(a, spawn_vehicle) || !KEROSENE_API_HAS(a, get_player_position)) return KEROSENE_UNSUPPORTED_ABI;
    a->subscribe(a->context, KEROSENE_EVENT_ENTITY_SPAWNED, spEvent, nullptr);
    a->register_tick(a->context, spTick, nullptr);
    a->menu_create(a->context, "Spawner");
    return KEROSENE_OK;
}
static void KEROSENE_CALL spAll(void*) {
    const KeroseneApiV1* a = gP.api;
    float at[4] = {};
    a->get_player_position(a->context, at);
    gP.rv = a->spawn_vehicle(a->context, gP.vkey, at[0] + 6.f, at[1], at[2], 0.5f, gP.veh);
    gP.rp = a->spawn_ped(a->context, gP.pkey, at[0] + 3.f, at[1], at[2], 1.5f, gP.ped);
    gP.ro = a->spawn_object(a->context, gP.okey, at[0], at[1] + 3.f, at[2], 2.5f, gP.obj);
    gP.rl = a->spawn_ped(a->context, gP.lazy, at[0] - 3.f, at[1], at[2], 0.f, gP.lz);
    uint64_t h[2] = {7, 7};
    gP.rBad = a->spawn_vehicle(a->context, 0, 1.f, 2.f, 3.f, 0.f, h);
    gP.badZeroed = h[0] == 0 && h[1] == 0;
    gP.rNan = a->spawn_ped(a->context, gP.pkey, NAN, 2.f, 3.f, 0.f, h);
    const double t0 = g_simTime;
    gP.rWrong = a->spawn_vehicle(a->context, gP.pkey, 1.f, 2.f, 3.f, 0.f, h);  // a ped model
    gP.wrongTook = g_simTime - t0;
    ++gP.jobsDone;
}
static void KEROSENE_CALL spExtra(void*) {
    float at[4] = {};
    gP.api->get_player_position(gP.api->context, at);
    gP.rExtra = gP.api->spawn_vehicle(gP.api->context, gP.vkey, at[0] + 9.f, at[1], at[2], 0.f, gP.extra);
    ++gP.jobsDone;
}
void simAddObjectModel(uint64_t key);
void simAddLazyPed(uint64_t key);

void simTap(int vk);
void simType(const char* s);
// World API 1.13 peds_near_wide test: a ped's own nearby list, a ped placed in the world, the player's place.
void simWideNearby(uint64_t who, const std::vector<uint64_t>& list);
uint64_t simAddPedAt(float x, float y, float z);
uint64_t simPlayerPed();
void simPlayerXYZ(float* out);
void simMovePlayer(float dx, float dy, float dz);
void simWideNearbyNone(uint64_t who);
void simWideNearbyClear();
uint64_t simAddVehicleAt(float x, float y, float z);
void simSeatDriver(uint64_t veh, uint64_t ped);
void simOnlyVehicle(uint64_t veh);
void simCombatSet(uint64_t ped, uint64_t target, bool on);
int simCombatAttr(uint64_t ped, int id);
// World API 1.15 test helpers (sim.cpp): combat state read, damage record, "in a vehicle", group relations.
bool simInCombat(uint64_t ped, uint64_t target);
void simHurtBy(uint64_t victim, uint64_t attacker);
void simHurtClear(uint64_t victim);
void simSetInVehicle(uint64_t ped, bool on);
int simSideToPlayer(uint32_t side);
int simPlayerToSide(uint32_t side);
void simGroupRelationClear();
static uint32_t gRelSideCleanup = 0;  // 1.15: side left related both ways for the addon-cleanup test after addons::reap
void simVanish(uint64_t id);
void simSetRagdoll(uint64_t ped, bool on);
void simUsingVehicle(uint64_t ped, uint64_t veh);
static char gTyped[200] = "";
static void KEROSENE_CALL onTyped(void*, const char* v) { snprintf(gTyped, sizeof gTyped, "%s", v); }

void addonsTest(int& pass, int& fail, void (*frames)(int), const std::vector<std::string>& logs, const std::vector<std::string>& notes) {
#define CHECK(cond, ...) do { if (cond) { ++pass; printf("  PASS  "); } else { ++fail; printf("  FAIL  "); } printf(__VA_ARGS__); printf("\n"); } while (0)
    {
        gA.ticks = 0;
        addons::Module fake{fakeInfo, fakeInit, fakeShutdown, 0x7000, "fake.asi"};
        auto homeHas = [](const char* label) { for (auto& it : ui::get(0).items) if (it.label == label) return true; return false; };
        ui::rebuildMenu(0);
        CHECK(!homeHas("Addons") && homeHas("Settings"), "no addon yet: the main menu has no Addons row (0.11.0)");
        CHECK(addons::load(fake), "a well-formed addon loads");
        CHECK(!addons::load(fake), "a second addon with the same id is rejected");
        addons::Module bad{fakeInfoBadAbi, fakeInit, nullptr, 0x7100, "bad.asi"};
        CHECK(!addons::load(bad), "an addon built for another major ABI is rejected");
        frames(3);
        CHECK(gA.ticks >= 3, "the addon's tick runs every frame (%d)", gA.ticks);
        auto rowOf2 = [](int menu, const char* label) -> int {
            auto& it = ui::get(menu).items;
            for (size_t i = 0; i < it.size(); ++i) if (it[i].label == label) return int(i);
            return -1;
        };
        auto find = [](int menu, const char* label) -> int {
            auto& it = ui::get(menu).items;
            for (size_t i = 0; i < it.size(); ++i) if (it[i].label == label) return int(i);
            return -1;
        };
        ui::rebuildMenu(0);  // as opening the menu, or going back to it, does
        const int home = find(0, "Addons");
        CHECK(home >= 0 && find(0, "Settings") == home + 1, "with an addon loaded the main menu links to Addons, just above Settings");
        const int pageId = ui::get(0).items[home].target;
        ui::push(pageId);
        const int row = find(pageId, "Fake Addon");
        CHECK(row >= 0, "the Addons page lists the addon by name");
        const int page = ui::get(pageId).items[row].target;
        ui::push(page);
        CHECK(find(page, "Do It") >= 0 && find(page, "Flag") >= 0 && find(page, "Level") >= 0 && find(page, "Mode") >= 0 && find(page, "Status") >= 0,
              "the addon's items are on its page");
        ui::get(page).items[find(page, "Do It")].fn();
        CHECK(gA.actions == 1, "an action calls the addon once");
        bool* flag = ui::get(page).items[find(page, "Flag")].b;
        *flag = true; ui::get(page).items[find(page, "Flag")].fn();
        CHECK(gA.toggle == 1, "a toggle reports the new value to the addon");
        CHECK(*ui::get(page).items[find(page, "Level")].i == 5, "an int starts at its initial value");
        CHECK(ui::get(page).items[find(page, "Level")].fmt && std::string(ui::get(page).items[find(page, "Level")].fmt) == "%d", "a bad number format falls back to %%d");
        CHECK(ui::get(page).items[find(page, "Status")].value() == "ok", "an info row shows the addon's text");
        gA.api->item_set_label(gA.api->context, gA.actionItem, "Done It");
        frames(2);
        CHECK(find(page, "Done It") >= 0 && find(page, "Do It") < 0, "a changed label shows without leaving the page");
        gA.api->item_remove(gA.api->context, gA.toggleItem);
        frames(2);
        CHECK(find(page, "Flag") < 0, "a removed item disappears");
        CHECK(gA.api->item_set_toggle(gA.api->context, gA.toggleItem, 1) == KEROSENE_BAD_HANDLE, "a removed item's handle is refused");
        KeroseneApiV1 other = *gA.api; other.context = nullptr;
        CHECK(other.add_action(other.context, 1, "x", "", nullptr, nullptr) == 0, "a call with a context that isn't an addon does nothing");
        int queued = 0, full = 0;
        for (int i = 0; i < 12; ++i) { int r = gA.api->post_job(gA.api->context, "job", fakeJob, nullptr); queued += r == KEROSENE_OK; full += r == KEROSENE_QUEUE_FULL; }
        CHECK(queued == 8 && full == 4, "an addon can queue 8 jobs, then gets QUEUE_FULL (%d queued, %d refused)", queued, full);
        frames(30);
        CHECK(gA.jobs == 8, "the queued jobs run on the worker fiber (%d)", gA.jobs);
        ui::pop(); ui::pop();
        // Events.
        CHECK(gA.opened == 0 && gA.closed == 0, "no event before anything happens");
        ui::close(); frames(2);  // the menu was left open by the tests before
        const int closed0 = gA.closed;
        ui::open(); frames(2);
        CHECK(gA.opened == 1 && gA.closed == closed0, "opening the menu is reported once (%d)", gA.opened);
        ui::close(); frames(2);
        CHECK(gA.opened == 1 && gA.closed == closed0 + 1, "closing the menu is reported once (%d)", gA.closed);
        { const auto& veh = models::list(models::VEHICLES);
          jobs::post("event test", [&] { Vehicle v; game::createVehicle(veh[0].key, Vector3{100.f, 200.f, 30.f}, 0.f, &v); });
          frames(40);
          CHECK(gA.spawned == 1 && gA.spawnKind == KEROSENE_ENTITY_VEHICLE && gA.spawnModel == veh[0].key, "a vehicle Kerosene spawns is reported with its model (%d)", gA.spawned); }
        { const auto& peds = models::list(models::PEDS);
          uint64_t key = 0;  // an accepted model that isn't the one the player has (player_story000_00 comes first in peds.txt)
          for (const auto& m : peds) if (m.state == 1 && m.key != game::modelOf(game::me())) { key = m.key; break; }
          const int before = gA.spawned;
          jobs::post("event test", [&] { Ped p; game::createPed(key, Vector3{101.f, 200.f, 30.f}, 0.f, &p); });
          frames(40);
          CHECK(gA.spawned == before + 1 && gA.spawnKind == KEROSENE_ENTITY_PED, "a ped is reported as a ped");
          const uint64_t was = game::modelOf(game::me());
          const int spawned0 = gA.spawned;
          jobs::post("event test", [&] { game::setPlayerModel(key); });
          frames(200);
          CHECK(gA.modelChanges == 1 && gA.oldModel == was && gA.newModel == key, "a model change is reported once, old and new (%d)", gA.modelChanges);
          CHECK(gA.spawned == spawned0, "the ped made for the player's new body is not reported as spawned (%d)", gA.spawned - spawned0);
          jobs::post("event test", [&] { game::restoreOriginal(); });
          frames(200);
          CHECK(gA.modelChanges == 2 && gA.oldModel == key && gA.newModel == was, "going back is reported too (%d)", gA.modelChanges); }
        CHECK(gA.api->unsubscribe(gA.api->context, gA.unsubHandle) == KEROSENE_OK, "unsubscribe works");
        CHECK(gA.api->unsubscribe(gA.api->context, gA.unsubHandle) == KEROSENE_BAD_HANDLE, "a second unsubscribe is refused");
        ui::open(); frames(2); ui::close(); frames(2);
        CHECK(gA.opened == 1 && gA.closed == closed0 + 2, "after unsubscribing, no more events of that type (%d opened, %d closed)", gA.opened, gA.closed);
        CHECK(gA.api->subscribe(gA.api->context, 99, fakeEvent, nullptr) == 0 && gA.api->subscribe(gA.api->context, KEROSENE_EVENT_MENU_OPENED, nullptr, nullptr) == 0,
              "an unknown event or a missing function is refused");
        // Addon Settings: switches, saved settings, job cap.
        auto rowOf = [&](int menu, const char* label) -> int {
            auto& it = ui::get(menu).items;
            for (size_t i = 0; i < it.size(); ++i) if (it[i].label == label) return int(i);
            return -1;
        };
        ui::push(pageId);
        const int setId = addons::settingsMenu();
        { const int settingsPage = ui::get(0).items[find(0, "Settings")].target;
          const int adv = ui::get(settingsPage).items[rowOf(settingsPage, "Advanced")].target;
          CHECK(rowOf(adv, "Addon Settings") >= 0 && ui::get(adv).items[rowOf(adv, "Addon Settings")].target == setId &&
                rowOf(pageId, "Addon Settings") < 0, "Addon Settings is in Settings > Advanced, not on the Addons page"); }
        ui::push(setId);
        CHECK(rowOf(setId, "Addons Enabled") >= 0 && rowOf(setId, "Rescan Addons") >= 0 && rowOf(setId, "Limits") >= 0 && rowOf(setId, "Fake Addon") >= 0,
              "Addon Settings has the master switch, rescan, a link to Limits and one row per addon");
        auto flip = [&](const char* label, bool v) { auto& it = ui::get(setId).items[rowOf(setId, label)]; *it.b = v; it.fn(); frames(2); };
        const int ticks0 = gA.ticks;
        flip("Fake Addon", false);
        CHECK(gA.shutdowns == 1, "switching an addon off calls its shutdown (%d)", gA.shutdowns);
        const int ticksOff = gA.ticks;
        frames(3);
        CHECK(gA.ticks == ticksOff && ticksOff >= ticks0, "a switched-off addon is not ticked");
        util::Ini ini; addons::writeSettings(ini);
        CHECK(ini.get("addon_disabled") == "test.fake", "the switched-off addon is saved by id (%s)", ini.get("addon_disabled").c_str());
        CHECK(ui::get(setId).items[rowOf(setId, "    Status") ].value() == "Off", "its status reads Off");
        flip("Fake Addon", true);
        CHECK(gA.inits == 2 && gA.reason == KEROSENE_INIT_REENABLED, "switching it on runs init again with the re-enabled reason (%d, %u)", gA.inits, gA.reason);
        const int ticksOn = gA.ticks;
        frames(3);
        CHECK(gA.ticks > ticksOn, "and it is ticked again");
        { int n = 0; for (auto& it : ui::get(setId).items) n += it.label == "Fake Addon"; CHECK(n == 1, "it is listed once, not twice (%d)", n); }
        flip("Addons Enabled", false);
        CHECK(gA.shutdowns == 2, "the master switch off stops every addon");
        const int ticksM = gA.ticks;
        frames(3);
        CHECK(gA.ticks == ticksM, "no addon is ticked while the master switch is off");
        addons::Module late{lateInfo, lateInit, nullptr, 0x7200, "late.asi"};
        CHECK(addons::load(late) && gA.lateInits == 0, "an addon found while the switch is off is listed but not started");
        flip("Addons Enabled", true);
        CHECK(gA.inits == 3 && gA.lateInits == 1, "master switch on starts the addons again (%d, %d)", gA.inits, gA.lateInits);
        util::Ini saved; saved.set("addons_enabled", "1"); saved.set("addon_disabled", "test.later"); addons::readSettings(saved);
        addons::Module later{[](KeroseneAddonInfoV1* o) -> int32_t { fakeInfo(o); strcpy(o->id, "test.later"); return KEROSENE_OK; }, lateInit, nullptr, 0x7300, "later.asi"};
        CHECK(addons::load(later) && gA.lateInits == 1, "an id saved as switched off stays off when it is found");
        saved.set("addon_disabled", ""); saved.set("addon_job_cap", "99"); addons::readSettings(saved);
        addons::writeSettings(ini);
        CHECK(ini.get("addon_job_cap") == "16", "the job cap is clamped to 16 (%s)", ini.get("addon_job_cap").c_str());
        { const int lim = ui::get(setId).items[rowOf(setId, "Limits")].target; ui::push(lim); auto& it = ui::get(lim).items[rowOf(lim, "Max Pending Jobs")]; *it.i = 2; it.fn(); ui::pop(); }
        { int q = 0; for (int i = 0; i < 5; ++i) q += gA.api->post_job(gA.api->context, "job", fakeJob, nullptr) == KEROSENE_OK; CHECK(q == 2, "a job cap of 2 allows 2 jobs (%d)", q); }
        frames(10);
        ui::pop(); ui::pop();
        // Fault guard: a faulting addon is counted, then switched off.
        ui::push(pageId); ui::push(setId);
        auto statusOf = [&](const char* name) { return ui::get(setId).items[rowOf(setId, name) + 1].value(); };
        auto logHas = [&](const char* text) { for (auto& l : logs) if (l.find(text) != std::string::npos) return true; return false; };
        gA.boomTick = true;
        const size_t notes0 = notes.size();
        frames(1);
        CHECK(statusOf("Fake Addon") == "Active" && logHas("addon test.fake faulted in tick"), "one fault is logged and the addon keeps running");
        frames(1);
        CHECK(statusOf("Fake Addon") == "Active", "two faults inside the window are still fine");
        const int shutdowns0 = gA.shutdowns;
        frames(1);
        CHECK(statusOf("Fake Addon") == "Faulted", "the third fault switches it off");
        CHECK(gA.shutdowns == shutdowns0, "a faulted addon is not asked to shut down");
        CHECK(notes.size() > notes0 && notes.back().find("switched off after 3 faults") != std::string::npos, "the user is told once");
        { const int t = gA.ticks; frames(3); CHECK(gA.ticks == t, "a faulted addon is not ticked"); }
        { util::Ini f; addons::writeSettings(f); CHECK(f.get("addon_disabled").find("test.fake") != std::string::npos, "it stays off after a restart (saved by id)"); }
        { const int r = rowOf(setId, "Fake Addon"); CHECK(r >= 0 && ui::get(setId).items[r + 2].label == "    Last error" && ui::get(setId).items[r + 2].value().find("tick") == 0, "its last error is shown (%s)", ui::get(setId).items[r + 2].value().c_str()); }
        { addons::Module twin{fakeInfo, fakeInit, nullptr, 0x7050, "fake-copy.asi"};
          const int inits0 = gA.inits;
          CHECK(!addons::load(twin) && gA.inits == inits0, "a second copy with a faulted addon's id is refused too"); }
        gA.boomTick = false;
        flip("Fake Addon", true);
        CHECK(statusOf("Fake Addon") == "Active", "switching it on again starts it fresh");
        { const int t = gA.ticks; frames(3); CHECK(gA.ticks > t, "and it is ticked again"); }
        gA.slowTick = true;
        frames(2);
        CHECK(logHas("addon test.fake: tick took 20.0 ms (limit 5 ms)"), "a slow callback is logged");
        { int n = 0; for (auto& l : logs) n += l.find("tick took") != std::string::npos; CHECK(n == 1, "and only once in 10 seconds (%d lines)", n); }
        gA.slowTick = false;
        { util::Ini lim; lim.set("addon_fault_limit", "99"); lim.set("addon_fault_window", "1"); lim.set("addon_slow_ms", "-3"); addons::readSettings(lim);
          util::Ini out; addons::writeSettings(out);
          CHECK(out.get("addon_fault_limit") == "10" && out.get("addon_fault_window") == "5" && out.get("addon_slow_ms") == "0", "the fault settings are clamped (%s, %s, %s)", out.get("addon_fault_limit").c_str(), out.get("addon_fault_window").c_str(), out.get("addon_slow_ms").c_str()); }
        { util::Ini d; addons::readSettings(d); }
        ui::pop(); ui::pop();
        // The corners of the API.
        {
            addons::Module misc{miscInfo, miscInit, nullptr, 0x7400, "misc.asi"};
            CHECK(addons::load(misc), "a second addon loads next to the first");
            frames(2);
            ui::push(pageId);
            const int mpage = ui::get(pageId).items[rowOf2(pageId, "Misc Addon")].target;
            ui::push(mpage);
            auto& it = ui::get(mpage).items;
            CHECK(it[0].label.size() == 96 && it[0].desc.size() == 512, "a long label and description are cut to 96 and 512 (%zu, %zu)", it[0].label.size(), it[0].desc.size());
            CHECK(std::string(it[rowOf2(mpage, "Float")].fmt) == "%.2f", "a float format that isn't a float conversion falls back");
            CHECK(std::string(it[rowOf2(mpage, "Int %n")].fmt) == "%d", "a %%n format is refused");
            CHECK(std::string(it[rowOf2(mpage, "Int meters")].fmt) == "%d m", "a format with text around the number is kept");
            CHECK(std::string(it[rowOf2(mpage, "Int two")].fmt) == "%d", "two conversions fall back to one");
            CHECK(std::string(it[rowOf2(mpage, "Int wide")].fmt) == "%5d", "a width is kept");
            CHECK(std::string(it[rowOf2(mpage, "Int percent")].fmt) == "%d%%", "a literal %%%% next to the number is kept");
            CHECK(std::string(it[rowOf2(mpage, "Int huge width")].fmt) == "%d" && std::string(it[rowOf2(mpage, "Int star")].fmt) == "%d", "a width over two digits or a * width falls back");
            CHECK(rowOf2(mpage, "Int backwards") < 0, "an int with min above max is refused");
            CHECK(gM.bigList == 0 && gM.okList != 0, "a list of 129 options is refused, 128 is fine");
            CHECK(*it[rowOf2(mpage, "Many")].i == 127, "a list's initial index is clamped");
            CHECK(gM.menus33 == 29, "an addon can have 32 pages (%d more made)", gM.menus33);
            CHECK(gM.api->item_set_float(gM.api->context, gM.fl, 5.f) == KEROSENE_OK && *ui::get(mpage).items[rowOf2(mpage, "Float")].f == 1.f, "a float set from code is clamped");
            CHECK(gM.api->item_set_toggle(gM.api->context, gM.fl, 1) == KEROSENE_BAD_HANDLE, "setting the wrong kind of value is refused");
            ui::pop(); ui::pop();
            // 128 items shown at once; removing one frees a place (a list that changes often must not run out).
            KeroItem first = 0; int added = 0;
            for (int i = 0; i < 140; ++i) { KeroItem h = gM.api->add_action(gM.api->context, gM.many, "row", "", nullptr, nullptr); if (!first) first = h; added += h != 0; }
            CHECK(added == 128, "128 items fit on a page, then no more (%d)", added);
            CHECK(gM.api->item_remove(gM.api->context, first) == KEROSENE_OK && gM.api->add_action(gM.api->context, gM.many, "again", "", nullptr, nullptr) != 0, "a removed item frees a place");
            int cycles = 0;
            for (int i = 0; i < 5000; ++i) { KeroItem h = gM.api->add_action(gM.api->context, gM.m2, "cycle", "", nullptr, nullptr); if (!h) break; gM.api->item_remove(gM.api->context, h); ++cycles; }
            CHECK(cycles == 4096, "adding and removing an item works 4096 times on a page, then it must be reused (%d)", cycles);
            // Dynamic pages: a full page is emptied with menu_clear, items can be hidden, described again.
            CHECK(gM.api->add_action(gM.api->context, gM.m2, "full", "", nullptr, nullptr) == 0, "a page with every slot used takes no more");
            const KeroItem keep = gM.api->add_action(gM.api->context, gM.many, "x", "", nullptr, nullptr);
            CHECK(gM.api->menu_clear(gM.api->context, gM.m2) == KEROSENE_OK, "menu_clear works");
            const KeroItem a1 = gM.api->add_action(gM.api->context, gM.m2, "Alpha", "first", nullptr, nullptr);
            const KeroItem a2 = gM.api->add_action(gM.api->context, gM.m2, "Beta", "second", nullptr, nullptr);
            CHECK(a1 != 0 && a2 != 0, "and the page takes items again");
            gM.api->menu_clear(gM.api->context, gM.m2);
            CHECK(gM.api->item_remove(gM.api->context, a1) == KEROSENE_BAD_HANDLE && gM.api->item_set_label(gM.api->context, a2, "no") == KEROSENE_BAD_HANDLE, "the handles of cleared items stop working");
            CHECK(gM.api->add_action(gM.api->context, gM.m2, "again", "", nullptr, nullptr) != a1, "and a new item doesn't get an old handle");
            (void)keep;
            ui::push(pageId);
            const int mp = ui::get(pageId).items[rowOf2(pageId, "Misc Addon")].target;
            ui::push(mp);
            const int second = ui::get(mp).items[rowOf2(mp, "To second")].target;
            ui::push(second);
            const KeroItem row1 = gM.api->add_action(gM.api->context, gM.m2, "Row One", "one", nullptr, nullptr);
            const KeroItem row2 = gM.api->add_toggle(gM.api->context, gM.m2, "Row Two", "two", 0, nullptr, nullptr);
            frames(2);
            CHECK(rowOf2(second, "Row One") >= 0 && rowOf2(second, "Row Two") >= 0 && rowOf2(second, "again") >= 0, "new items show on the page that is open");
            gM.api->item_set_visible(gM.api->context, row1, 0);
            frames(2);
            CHECK(rowOf2(second, "Row One") < 0 && rowOf2(second, "Row Two") >= 0, "a hidden item is not shown");
            gM.api->item_set_visible(gM.api->context, row1, 1);
            frames(2);
            CHECK(rowOf2(second, "Row One") >= 0, "and shows again");
            gM.api->item_set_description(gM.api->context, row2, "changed");
            frames(2);
            CHECK(ui::get(second).items[rowOf2(second, "Row Two")].desc == "changed", "a description can change");
            gM.api->menu_clear(gM.api->context, gM.m2);
            frames(2);
            CHECK(ui::get(second).items.empty(), "clearing the open page empties it at once");
            ui::pop(); ui::pop(); ui::pop();
            // Notifications and log lines are rate limited.
            const size_t n0 = notes.size();
            for (int i = 0; i < 10; ++i) gM.api->notify(gM.api->context, "spam");
            CHECK(notes.size() == n0 + 1, "ten notifications in one go show one (%zu)", notes.size() - n0);
            frames(40);
            gM.api->notify(gM.api->context, "later");
            CHECK(notes.size() == n0 + 2, "and the next one a moment later shows");
            for (int i = 0; i < 100; ++i) gM.api->log(gM.api->context, KEROSENE_LOG_INFO, "spam line");
            { int n = 0; for (auto& l : logs) n += l.find("addon test.misc: spam line") != std::string::npos; CHECK(n == 40, "100 log lines in one go write 40 (%d)", n); }
            // A hidden first page leaves the Addons page without a link; unregistering stops everything.
            ui::push(pageId);
            CHECK(ui::get(pageId).items[rowOf2(pageId, "Misc Addon")].type == ui::Type::Link, "the Addons page links to the addon's first page");
            gM.api->menu_set_visible(gM.api->context, gM.m1, 0);
            ui::refresh();
            CHECK(ui::get(pageId).items[rowOf2(pageId, "Misc Addon")].type == ui::Type::Info, "a hidden first page is not linked");
            ui::pop();
            gM.unregisterResult = gM.api->unregister_addon(gM.api->context);
            CHECK(gM.unregisterResult == KEROSENE_OK && gM.api->add_action(gM.api->context, gM.m2, "x", "", nullptr, nullptr) == 0, "after unregister_addon nothing is accepted");
            ui::push(pageId);
            CHECK(ui::get(pageId).items[rowOf2(pageId, "Misc Addon")].value() == "gone", "and the Addons page says it is gone");
            ui::pop();
        }
        // An addon whose init fails stays listed, says why, and can be tried again.
        {
            addons::Module bad{failInfo, failInit, nullptr, 0x7500, "failing.asi"};
            CHECK(!addons::load(bad) && gFailInits == 1, "an addon whose init fails is not loaded");
            ui::push(pageId);
            const int setId2 = addons::settingsMenu();
            ui::push(setId2);
            const int r = rowOf2(setId2, "Failing Addon");
            CHECK(r >= 0 && ui::get(setId2).items[r + 1].value() == "Failed" && ui::get(setId2).items[r + 2].value() == "init returned 1", "it is listed as Failed with the reason");
            { auto& t = ui::get(setId2).items[r]; *t.b = false; t.fn(); frames(2); }
            { auto& t = ui::get(setId2).items[rowOf2(setId2, "Failing Addon")]; *t.b = true; t.fn(); frames(2); }
            CHECK(gFailInits == 2, "switching it on tries again (%d)", gFailInits);
            ui::pop(); ui::pop();
        }
        // The limits are settings: the Limits page changes them at once, and they are saved clamped.
        {
            ui::push(pageId);
            const int setId3 = addons::settingsMenu();
            ui::push(setId3);
            const int limId = ui::get(setId3).items[rowOf2(setId3, "Limits")].target;
            ui::push(limId);
            auto setLimit = [&](const char* label, int v) { auto& t = ui::get(limId).items[rowOf2(limId, label)]; *t.i = v; t.fn(); };
            CHECK(rowOf2(limId, "Max Pending Jobs") >= 0 && rowOf2(limId, "Max Items Per Page") >= 0 && rowOf2(limId, "Max Pages Per Addon") >= 0 &&
                  rowOf2(limId, "Max Event Subscriptions") >= 0 && rowOf2(limId, "Max Queued Events") >= 0 && rowOf2(limId, "Notification Interval") >= 0 && rowOf2(limId, "Log Lines Per 10 s") >= 0,
                  "Addon Settings > Limits has every limit");
            setLimit("Max Items Per Page", 8);
            const KeroMenu lm = gA.api->menu_create(gA.api->context, "Limit test");
            int made = 0;
            for (int i = 0; i < 12; ++i) made += gA.api->add_action(gA.api->context, lm, "row", "", nullptr, nullptr) != 0;
            CHECK(made == 8, "Max Items Per Page 8: eight items fit (%d)", made);
            { int n = 0; for (auto& l : logs) n += l.find("addon test.fake: the limit for items per page is reached") != std::string::npos; CHECK(n == 1, "and the limit is logged once (%d)", n); }
            setLimit("Max Pages Per Addon", 1);
            CHECK(gA.api->menu_create(gA.api->context, "one more") == 0, "Max Pages Per Addon 1: no more pages");
            setLimit("Max Event Subscriptions", 1);
            CHECK(gA.api->subscribe(gA.api->context, KEROSENE_EVENT_MENU_OPENED, fakeEvent, nullptr) == 0, "Max Event Subscriptions 1: no more subscriptions");
            setLimit("Notification Interval", 0);
            const size_t n0 = notes.size();
            for (int i = 0; i < 10; ++i) gA.api->notify(gA.api->context, "free");
            CHECK(notes.size() == n0 + 10, "Notification Interval 0: every notification shows (%zu)", notes.size() - n0);
            setLimit("Log Lines Per 10 s", 5);
            for (int i = 0; i < 50; ++i) gA.api->log(gA.api->context, KEROSENE_LOG_INFO, "limited line");
            { int n = 0; for (auto& l : logs) n += l.find("addon test.fake: limited line") != std::string::npos; CHECK(n == 5, "Log Lines Per 10 s 5: five lines written (%d)", n); }
            { util::Ini x; x.set("addon_max_items", "99999"); x.set("addon_max_pages", "0"); x.set("addon_max_subscriptions", "-4"); x.set("addon_max_events", "1"); x.set("addon_notify_ms", "999999"); x.set("addon_log_lines", "0");
              addons::readSettings(x); util::Ini o; addons::writeSettings(o);
              CHECK(o.get("addon_max_items") == "512" && o.get("addon_max_pages") == "1" && o.get("addon_max_subscriptions") == "1" && o.get("addon_max_events") == "16" && o.get("addon_notify_ms") == "5000" && o.get("addon_log_lines") == "5",
                    "the limits are clamped when read"); }
            { util::Ini d; addons::readSettings(d); }  // back to the defaults
            ui::pop(); ui::pop(); ui::pop();
        }
        // Saved values: kept in values.ini, restored after a restart (switched off and on), and the user can turn it off.
        {
            addons::Module sm{savedInfo, savedInit, nullptr, 0x7900, "saved.asi"};
            CHECK(addons::load(sm), "an addon with saved items loads (an action can't be saved)");
            frames(2);
            CHECK(gS.calls == 0, "nothing saved yet: no callback at start");
            ui::push(pageId);
            const int sp = ui::get(pageId).items[rowOf2(pageId, "Saved Addon")].target;
            ui::push(sp);
            { auto& t = ui::get(sp).items[rowOf2(sp, "Saved Toggle")]; *t.b = true; t.fn(); }
            { auto& t = ui::get(sp).items[rowOf2(sp, "Saved Int")]; *t.i = 8; t.fn(); }
            { auto& t = ui::get(sp).items[rowOf2(sp, "Saved Float")]; *t.f = 0.25f; t.fn(); }
            gS.api->item_set_list(gS.api->context, gS.l, 2);
            gS.api->item_set_text(gS.api->context, gS.x, "kept text");
            frames(200);
            std::string file;
            { char dir[512] = {}; gS.api->get_data_dir(gS.api->context, dir, sizeof dir);
              std::string path = std::string(dir) + "values.ini"; for (char& c : path) if (c == '\\') c = '/';
              if (FILE* f = fopen(path.c_str(), "rb")) { char buf[2000]; size_t n = fread(buf, 1, sizeof buf - 1, f); buf[n] = 0; file = buf; fclose(f); } }
            CHECK(file.find("Saved Page/Saved Toggle=1") != std::string::npos && file.find("Saved Page/Saved Int=8") != std::string::npos &&
                  file.find("Saved Page/Saved List=2") != std::string::npos && file.find("Saved Page/Saved Text=kept text") != std::string::npos &&
                  file.find("Saved Page/Saved Float=0.25") != std::string::npos && file.find("Not Saved") == std::string::npos, "changed values are written to values.ini");
            ui::pop(); ui::pop();
            // "Restart": switch it off and on (a fresh record runs init again).
            ui::push(pageId);
            const int setId5 = addons::settingsMenu();
            ui::push(setId5);
            auto toggle = [&](const char* name, bool on) { auto& t = ui::get(setId5).items[rowOf2(setId5, name)]; *t.b = on; t.fn(); frames(3); };
            toggle("Saved Addon", false);
            gS.calls = 0; gS.gotT = gS.gotI = gS.gotL = -1; gS.gotX.clear();
            toggle("Saved Addon", true);
            frames(2);
            CHECK(gS.gotT == 1 && gS.gotI == 8 && gS.gotL == 2 && gS.gotF == 0.25f && gS.gotX == "kept text" && gS.calls == 5, "saved values are given back to the addon's callbacks (%d calls)", gS.calls);
            ui::pop();
            ui::push(pageId);
            const int sp2 = ui::get(pageId).items[rowOf2(pageId, "Saved Addon")].target;
            ui::push(sp2);
            CHECK(*ui::get(sp2).items[rowOf2(sp2, "Saved Int")].i == 8 && ui::get(sp2).items[rowOf2(sp2, "Saved Text")].value() == "kept text", "and shown on the page");
            ui::pop(); ui::pop();
            // The user's switch: off means the addon's own defaults and nothing written.
            toggle("Save Addon Values", false);
            toggle("Saved Addon", false);
            gS.calls = 0;
            toggle("Saved Addon", true);
            frames(2);
            CHECK(gS.calls == 0, "with Save Addon Values off nothing is restored");
            toggle("Save Addon Values", true);
            ui::pop(); ui::pop();
        }
        // The data folder.
        {
            char dir[512] = {};
            CHECK(gA.api->get_data_dir(gA.api->context, dir, sizeof dir) == KEROSENE_OK, "get_data_dir answers");
            const std::string d = dir;
            CHECK(d.find("addons\\test.fake\\") != std::string::npos && d.back() == '\\', "it is the addon's own folder (%s)", dir);
            char tiny[6] = "zzzzz";
            CHECK(gA.api->get_data_dir(gA.api->context, tiny, sizeof tiny) == KEROSENE_LIMIT && tiny[0] == 0, "a buffer that is too small is refused");
            CHECK(gA.api->get_data_dir(gA.api->context, nullptr, 10) == KEROSENE_BAD_ARG, "no buffer is refused");
            // (API 1.4, #381) the shared tools folder, and the game's
            CHECK(gA.api->get_tools_dir(gA.api->context, dir, sizeof dir) == KEROSENE_OK && std::string(dir).find("Kerosene\\tools\\") != std::string::npos,
                  "get_tools_dir answers (%s)", dir);
            CHECK(gA.api->get_tools_dir(gA.api->context, tiny, sizeof tiny) == KEROSENE_LIMIT && tiny[0] == 0, "get_tools_dir: too small a buffer is refused");
            CHECK(gA.api->get_game_dir(gA.api->context, nullptr, 10) == KEROSENE_BAD_ARG, "get_game_dir: no buffer is refused");
            const int32_t gd = gA.api->get_game_dir(gA.api->context, dir, sizeof dir);
            CHECK(gd == KEROSENE_OK || (gd == KEROSENE_NOT_FOUND && dir[0] == 0), "get_game_dir answers, or isn't known yet (%d)", gd);
            addons::Module dots{dotsInfo, fakeInit, nullptr, 0x7600, "dots.asi"}, dots2{dotsInfo2, fakeInit, nullptr, 0x7700, "dots2.asi"};
            CHECK(!addons::load(dots) && !addons::load(dots2), "an id that could leave the folder (.. or a..b) is refused");
        }
        // More events and the state query.
        {
            addons::event(KEROSENE_EVENT_EFFECTS_OFF); addons::event(KEROSENE_EVENT_DATA_RELOADED);
            addons::teleported(Vector3{12.f, 3.f, 4.f}, false);
            frames(2);
            CHECK(gOff == 1 && gReload == 1 && gTele == 1 && gTeleX == 12.f, "effects off, data reloaded and teleported events arrive (%d %d %d)", gOff, gReload, gTele);
            ui::settings.cleanMode = true; frames(2);
            CHECK(gClean == 1 && (gA.api->get_state(gA.api->context) & KEROSENE_STATE_CLEAN_MODE), "clean mode on: event and state flag");
            ui::settings.cleanMode = false; frames(2);
            CHECK(gClean == 0 && !(gA.api->get_state(gA.api->context) & KEROSENE_STATE_CLEAN_MODE), "clean mode off: event and flag cleared");
            ui::close(); frames(2);
            CHECK(!(gA.api->get_state(gA.api->context) & KEROSENE_STATE_MENU_OPEN), "the state says the menu is closed");
            ui::open(); frames(2);
            CHECK(gA.api->get_state(gA.api->context) & KEROSENE_STATE_MENU_OPEN, "and open");
        }
        // Spawning through Kerosene (ABI 1.2, Kyuhl's #102, and what 0.12.1 added on merge).
        {
            addons::Module sp{spInfo, spInit, nullptr, 0x7A00, "spawner.asi"};
            CHECK(addons::load(sp), "an addon built for API 1.2 loads and finds the spawn calls");
            CHECK(gA.api->abi_minor == KEROSENE_ADDON_ABI_MINOR && KEROSENE_API_HAS(gA.api, get_player_position) && gA.api->spawn_object &&
                      KEROSENE_API_HAS(gA.api, get_workshop_info) && gA.api->open_workshop_page, "an addon built for 1.1 gets the newest table (1.3) too");
            const KeroseneApiV1* a = gP.api;
            void* c = a->context;
            for (const auto& m : models::list(models::VEHICLES)) if (m.state == 1) { gP.vkey = m.key; break; }
            for (const auto& m : models::list(models::PEDS)) if (m.state == 1) { gP.pkey = m.key; break; }
            gP.okey = util::modelKey("prop_am_parasol_beach_01a");
            simAddObjectModel(gP.okey);
            gP.lazy = util::modelKey("test_lazy_ped_for_addons");
            simAddLazyPed(gP.lazy);
            // model_key and model_kind
            const models::Model* over = nullptr;
            for (const auto& m : models::list(models::VEHICLES)) if (m.key != util::modelKey(m.name)) { over = &m; break; }
            CHECK(a->model_key(c, "BUFFALO") == util::modelKey("buffalo") && a->model_key(c, "prop_am_parasol_beach_01a") == gP.okey,
                  "model_key: a name, any case, gives the model's 64-bit key");
            CHECK(!over || a->model_key(c, over->name.c_str()) == over->key, "model_key: a key Kerosene's lists give a model (a 0x column) wins over the hash (%s)",
                  over ? over->name.c_str() : "none listed");
            CHECK(a->model_key(c, "") == 0 && a->model_key(c, nullptr) == 0 && a->model_key(c, std::string(100, 'x').c_str()) == 0, "model_key: empty, null or over-long: 0");
            CHECK(a->model_kind(c, gP.vkey) == KEROSENE_ENTITY_VEHICLE && a->model_kind(c, gP.pkey) == KEROSENE_ENTITY_PED &&
                  a->model_kind(c, gP.okey) == KEROSENE_ENTITY_OBJECT && a->model_kind(c, 0x1234ull) == -1, "model_kind: vehicle, ped, object, none");
            float at[4] = {};
            const Vector3 me = game::coords(game::me());
            CHECK(a->get_player_position(c, at) == KEROSENE_OK && at[0] == me.x && at[1] == me.y && at[2] == me.z && at[3] == game::heading(game::me()),
                  "get_player_position: where the player stands and their heading");
            // Not from outside a job.
            uint64_t h[2] = {7, 7};
            CHECK(a->spawn_vehicle(c, gP.vkey, 1.f, 2.f, 3.f, 0.f, h) == KEROSENE_NOT_IN_JOB && h[0] == 0 && h[1] == 0,
                  "outside a job a spawn is refused with NOT_IN_JOB and the handle zeroed");
            CHECK(gA.api->spawn_vehicle(gA.api->context, gP.vkey, 1.f, 2.f, 3.f, 0.f, h) == KEROSENE_NOT_IN_JOB, "so is a call from another addon (outside its own job)");
            const int others0 = gA.spawned;
            gP.tickTry = true;
            CHECK(a->post_job(c, "spawn test", spAll, nullptr) == KEROSENE_OK, "a spawn job is posted");
            frames(200);
            gP.tickTry = false;
            CHECK(gP.jobsDone == 1 && gP.rv == KEROSENE_OK && gP.rp == KEROSENE_OK && gP.ro == KEROSENE_OK,
                  "inside its job spawn_vehicle, spawn_ped and spawn_object work (%d, %d, %d)", gP.rv, gP.rp, gP.ro);
            const Entity v{gP.veh[0], gP.veh[1]}, p{gP.ped[0], gP.ped[1]}, o{gP.obj[0], gP.obj[1]}, l{gP.lz[0], gP.lz[1]};
            CHECK(game::exists(v) && game::exists(p) && game::exists(o), "and hand back handles of entities that exist");
            CHECK(game::spawnedByKerosene(v) && game::spawnedByKerosene(p) && game::spawnedByKerosene(o), "they count as Kerosene's (Clear Area removes them)");
            CHECK(std::fabs(game::heading(p) - 1.5f) < 0.01f && std::fabs(game::heading(o) - 2.5f) < 0.01f, "a ped and an object face the heading given (%.2f, %.2f)",
                  game::heading(p), game::heading(o));
            CHECK(gP.rl == KEROSENE_OK && game::exists(l), "a ped model the game only knows once requested is loaded and made (%d)", gP.rl);
            CHECK(gP.rBad == KEROSENE_BAD_ARG && gP.badZeroed && gP.rNan == KEROSENE_BAD_ARG, "a model key of 0 or a coordinate that isn't a number: BAD_ARG");
            CHECK(gP.rWrong == KEROSENE_BAD_ARG && gP.wrongTook < 0.05, "a ped model to spawn_vehicle: BAD_ARG at once, nothing loaded (%.2f s)", gP.wrongTook);
            CHECK(gP.tickTries > 0 && gP.tickRefused == gP.tickTries, "while the job waits for the game, the addon's tick still can't spawn (%d of %d refused)", gP.tickRefused, gP.tickTries);
            CHECK(gA.spawned == others0 + 3 && gP.told == 0, "other addons are told of the vehicle and both peds, not the object; the one that spawned is not (%d, %d)",
                  gA.spawned - others0, gP.told);
            // delete_spawned: from a tick or a row too, its own spawns only.
            const uint64_t player[2] = {game::me().a, game::me().b};
            CHECK(a->delete_spawned(c, player) == KEROSENE_BAD_HANDLE && game::exists(game::me()), "delete_spawned: the player isn't one of its spawns (BAD_HANDLE)");
            CHECK(gA.api->delete_spawned(gA.api->context, gP.ped) == KEROSENE_BAD_HANDLE && game::exists(p), "nor is another addon's spawn");
            CHECK(a->delete_spawned(c, gP.ped) == KEROSENE_OK && !game::exists(p), "its own ped: deleted, outside any job");
            CHECK(a->delete_spawned(c, gP.ped) == KEROSENE_BAD_HANDLE, "a second time: no longer one of its spawns");
            // The limit: spawns alive per addon (vehicle, object and lazy ped now). Deleted ones stop counting.
            { util::Ini x; x.set("addon_max_spawns", "3"); addons::readSettings(x); }
            gP.api->post_job(c, "spawn test", spExtra, nullptr);
            frames(120);
            CHECK(gP.rExtra == KEROSENE_LIMIT && gP.extra[0] == 0 && gP.extra[1] == 0, "Max Spawned Entities 3: a fourth is refused with LIMIT (%d)", gP.rExtra);
            { int n = 0; for (auto& ln : logs) n += ln.find("addon test.spawner: the limit for spawned entities is reached") != std::string::npos; CHECK(n == 1, "and the limit is logged once (%d)", n); }
            // Switched off and on: a new record, its spawns still count.
            ui::push(pageId);
            const int setSp = addons::settingsMenu();
            ui::push(setSp);
            auto toggleSp = [&](bool on) { auto& t = ui::get(setSp).items[rowOf2(setSp, "Spawner Addon")]; *t.b = on; t.fn(); frames(3); };
            toggleSp(false);
            toggleSp(true);
            ui::pop(); ui::pop();
            gP.api->post_job(gP.api->context, "spawn test", spExtra, nullptr);
            frames(120);
            CHECK(gP.inits == 2 && gP.rExtra == KEROSENE_LIMIT, "switched off and on, its spawns still alive still count (%d)", gP.rExtra);
            CHECK(gP.api->delete_spawned(gP.api->context, gP.lz) == KEROSENE_OK && !game::exists(l), "and can still be deleted");
            gP.api->post_job(gP.api->context, "spawn test", spExtra, nullptr);
            frames(120);
            CHECK(gP.rExtra == KEROSENE_OK, "after one is deleted there is room again (%d)", gP.rExtra);
            { util::Ini x; x.set("addon_max_spawns", "99999"); addons::readSettings(x); util::Ini w; addons::writeSettings(w);
              CHECK(w.get("addon_max_spawns") == "512", "the spawn limit is clamped when read (%s)", w.get("addon_max_spawns").c_str()); }
            { util::Ini d; addons::readSettings(d); }  // back to the defaults
            for (uint64_t* e : {gP.veh, gP.obj, gP.extra}) gP.api->delete_spawned(gP.api->context, e);
        }
        // Vehicles, peds and scenarios from addons.
        {
            auto count = [](models::Kind k, const char* cat, const char* name) {
                int n = 0;
                for (auto& m : models::list(k)) n += m.category == cat && m.name == name;
                return n;
            };
            addons::Module dm{dataInfo, dataInit, nullptr, 0x7800, "data.asi"};
            addons::load(dm);
            char dir[512] = {};
            gD->get_data_dir(gD->context, dir, sizeof dir);
            {   // World API 1.13: peds_near_wide sees past the player's own short nearby list; peds_near is unchanged.
                CHECK(KEROSENE_API_HAS(gD, peds_near_wide), "the API table has peds_near_wide (ABI 1.%u)", gD->abi_minor);
                if (KEROSENE_API_HAS(gD, peds_near_wide)) {
                    const uint64_t me = simPlayerPed();
                    float p3[3]; simPlayerXYZ(p3);
                    const uint64_t nearA = simAddPedAt(p3[0] + 6.f, p3[1], p3[2]);
                    const uint64_t nearB = simAddPedAt(p3[0] - 4.f, p3[1], p3[2]);
                    const uint64_t far = simAddPedAt(p3[0] + 150.f, p3[1], p3[2]);
                    simWideNearby(me, {nearA, nearB});                // your own list: only the two beside you
                    simWideNearby(nearB, {far, nearA, far, nearB});  // another ped's list: the far ped (twice) and peds already known
                    simWideNearbyNone(nearA);                         // empty list: leftover sim peds cannot take the first hop
                    const KeroVec3 zero{0.f, 0.f, 0.f};              // all-zero pos = the player
                    KeroHandle h[16] = {};
                    const uint32_t n0 = gD->peds_near_wide(gD->context, zero, 200.f, h, 16);
                    bool seedFar = false, seedA = false, seedB = false;
                    for (uint32_t i = 0; i < n0 && i < 16; ++i) { if (h[i].a == far) seedFar = true; if (h[i].a == nearA) seedA = true; if (h[i].a == nearB) seedB = true; }
                    CHECK(!seedFar && seedA && seedB, "peds_near_wide's first call only seeds the walk (own list: %u found, near A %d, near B %d, far %d)", n0, seedA, seedB, seedFar);
                    frames(120);  // the walk expands the ped lists in world::tick (the first call did not expand)
                    const uint32_t n = gD->peds_near_wide(gD->context, zero, 200.f, h, 16);
                    bool sawFar = false, sawA = false, sawB = false, dup = false; uint32_t farAt = 999, aAt = 999;
                    for (uint32_t i = 0; i < n && i < 16; ++i) {
                        if (h[i].a == far) { sawFar = true; farAt = i; }
                        else if (h[i].a == nearA) { if (sawA) dup = true; sawA = true; aAt = i; }
                        else if (h[i].a == nearB) { if (sawB) dup = true; sawB = true; }
                    }
                    CHECK(sawFar && sawA && sawB && !dup, "peds_near_wide returns a ped from another ped's list too, once each (%u: far %d, near A %d, near B %d, dup %d)", n, sawFar, sawA, sawB, dup);
                    CHECK(aAt < farAt, "peds_near_wide returns nearest first (near A at %u, far at %u)", aAt, farAt);
                    KeroHandle s[16] = {};
                    const uint32_t ns = gD->peds_near(gD->context, zero, 200.f, s, 16);
                    bool oldFar = false; for (uint32_t i = 0; i < ns && i < 16; ++i) if (s[i].a == far) oldFar = true;
                    CHECK(ns == 2 && !oldFar, "peds_near is unchanged: only the player's own list (%u found, far ped %d)", ns, oldFar);
                    KeroHandle r[16] = {};
                    const uint32_t nr = gD->peds_near_wide(gD->context, zero, 100.f, r, 16);
                    bool rFar = false, rA = false; for (uint32_t i = 0; i < nr && i < 16; ++i) { if (r[i].a == far) rFar = true; if (r[i].a == nearA) rA = true; }
                    CHECK(!rFar && rA, "peds_near_wide keeps its radius (100 m: far ped %d, near A %d)", rFar, rA);
                    // A 1 Hz caller must not alternate shallow results: while a new walk runs, the last completed one
                    // (which knows the far ped) is served too; the first call of a fresh walk can only show the seed.
                    int farSeen = 0, aSeen = 0;
                    for (int i = 0; i < 8; ++i) {
                        frames(60);  // ~1 s: the walk advances in world::tick; the caller asks once a second
                        KeroHandle w[16] = {};
                        const uint32_t nw = gD->peds_near_wide(gD->context, zero, 200.f, w, 16);
                        bool f = false, a = false; for (uint32_t j = 0; j < nw && j < 16; ++j) { if (w[j].a == far) f = true; if (w[j].a == nearA) a = true; }
                        if (f) ++farSeen;
                        if (a) ++aSeen;
                    }
                    CHECK(farSeen >= 5 && aSeen == 8, "peds_near_wide at 1 Hz keeps the last completed walk (far ped in %d/8 calls, near A in %d/8)", farSeen, aSeen);
                    // Expiry: after more than 5 s with no caller, an old completed walk is no longer served.
                    frames(400);
                    KeroHandle x[16] = {};
                    const uint32_t nx = gD->peds_near_wide(gD->context, zero, 200.f, x, 16);
                    bool xFar = false, xA = false; for (uint32_t j = 0; j < nx && j < 16; ++j) { if (x[j].a == far) xFar = true; if (x[j].a == nearA) xA = true; }
                    CHECK(!xFar && xA, "peds_near_wide drops a walk older than 5 s when no one asked (far ped %d, near A %d)", xFar, xA);
                    // Moving player: a 40 m move recentres the walk and keeps its discoveries. If the walk were reset
                    // instead, the far ped - known only from another ped's list - would be gone. The expiry call above
                    // only seeded a new walk and the old completed one is past 5 s, so let the seeded walk expand first.
                    frames(60);  // 1 hop per frame: nearA's empty list, then nearB's list (adds the far ped)
                    simMovePlayer(40.f, 0.f, 0.f);
                    KeroHandle m[16] = {};
                    const uint32_t nm = gD->peds_near_wide(gD->context, zero, 200.f, m, 16);
                    bool mA = false, mFar = false; for (uint32_t j = 0; j < nm && j < 16; ++j) { if (m[j].a == nearA) mA = true; if (m[j].a == far) mFar = true; }
                    CHECK(nm >= 1 && mA && mFar, "peds_near_wide recentres on a 40 m move, keeping the walk (near A %d, far %d)", mA, mFar);
                    frames(30);
                    KeroHandle m2[16] = {};
                    const uint32_t nm2 = gD->peds_near_wide(gD->context, zero, 200.f, m2, 16);
                    bool mA2 = false, mFar2 = false; for (uint32_t j = 0; j < nm2 && j < 16; ++j) { if (m2[j].a == nearA) mA2 = true; if (m2[j].a == far) mFar2 = true; }
                    CHECK(mA2 && mFar2, "peds_near_wide still serves the walk's discoveries a little later after moving (near A %d, far %d)", mA2, mFar2);
                    simMovePlayer(-40.f, 0.f, 0.f);
                    simWideNearby(me, {});
                    simWideNearby(nearB, {});
                    // 256-ped cap: a walk filled to the cap must still complete (so it refreshes later); peds come from
                    // several lists of 63 peds each (the hook returns at most 64 per list). A new ped added afterwards
                    // is picked up by a later walk.
                    {
                        simWideNearbyClear();
                        float pz[3]; simPlayerXYZ(pz);
                        uint64_t bridge[6] = {};
                        simWideNearby(me, {nearA, nearB});  // the player sees both, so the chain is reached from the seed
                        simWideNearbyNone(nearA);           // nearA's list is empty: the first hop adds nothing
                        for (int b = 0; b < 6; ++b) {
                            std::vector<uint64_t> lst;
                            lst.reserve(64);
                            for (int k = 0; k < 62; ++k) lst.push_back(simAddPedAt(pz[0] + 2.f + 0.1f * k, pz[1] + 2.f, pz[2]));
                            bridge[b] = simAddPedAt(pz[0] + 30.f + 5.f * b, pz[1], pz[2]);
                            lst.push_back(bridge[b]);
                            simWideNearby(b == 0 ? nearB : bridge[b - 1], lst);
                        }
                        simWideNearbyNone(bridge[5]);
                        // Call at 1 Hz (frames(60) between calls) until the walk has filled to the 256-ped cap.
                        KeroHandle big[300] = {};
                        uint32_t ncap = 0;
                        for (int i = 0; i < 12; ++i) {
                            frames(60);
                            ncap = gD->peds_near_wide(gD->context, zero, 200.f, big, 300);
                            if (ncap >= 200) break;  // the walk is at the 256-ped cap
                        }
                        // A new ped added to the player's list afterwards must show up through a refreshed walk: a walk
                        // that never completes at the cap (the old bug) never restarts, so the new ped never appears.
                        const uint64_t pick = simAddPedAt(pz[0] + 8.f, pz[1], pz[2]);
                        simWideNearby(me, {nearA, nearB, pick});
                        bool sawPick = false; uint32_t nc = 0;
                        for (int i = 0; i < 10 && !sawPick; ++i) {
                            frames(60);
                            KeroHandle c[16] = {};
                            nc = gD->peds_near_wide(gD->context, zero, 200.f, c, 16);
                            for (uint32_t j = 0; j < nc && j < 16; ++j) if (c[j].a == pick) sawPick = true;
                        }
                        CHECK(ncap >= 200 && sawPick, "a walk filled to the 256-ped cap completes and a later walk picks up a new ped (walk returned %u, new ped seen %d)", ncap, sawPick);
                    }
                    // Vehicle occupant: a ped sitting in a vehicle near the player is found through the vehicle's seats
                    // with the player's own nearby list deliberately empty.
                    {
                        simWideNearbyClear();
                        float pz[3]; simPlayerXYZ(pz);
                        const uint64_t veh = simAddVehicleAt(pz[0] + 12.f, pz[1] + 3.f, pz[2]);
                        const uint64_t rider = simAddPedAt(pz[0] + 12.f, pz[1] + 3.f, pz[2]);
                        simSeatDriver(veh, rider);
                        simOnlyVehicle(veh);  // the vehicle list holds only this car, whatever older sim vehicles exist
                        simWideNearbyNone(me);
                        frames(150);
                        KeroHandle v0[16] = {};
                        (void)gD->peds_near_wide(gD->context, zero, 200.f, v0, 16);  // seed: empty ped list + nearby vehicles
                        frames(30);                                                 // ticks read the vehicle's seats
                        KeroHandle v[16] = {};
                        const uint32_t nv = gD->peds_near_wide(gD->context, zero, 200.f, v, 16);
                        bool sawRider = false; for (uint32_t j = 0; j < nv && j < 16; ++j) if (v[j].a == rider) sawRider = true;
                        CHECK(sawRider, "peds_near_wide finds a vehicle occupant through the vehicle's seats (%u found, rider %d)", nv, sawRider);
                        simOnlyVehicle(0);
                    }
                    simWideNearbyClear();
                    {   // Every entry of a small list vanishing in one refresh slice: the slice must end (bounded turn
                        // count) and later walks must still find new peds.
                        frames(150);  // age the previous case's completed walk past 1.5 s so the call below starts a new walk
                        simWideNearbyClear();
                        simOnlyVehicle(0xDEADBEEF01ull);  // not a real vehicle: no old sim vehicle is seeded and none of its drivers added
                        float p3w[3]; simPlayerXYZ(p3w);
                        const uint64_t va = simAddPedAt(p3w[0] + 20.f, p3w[1] + 20.f, p3w[2]);
                        const uint64_t vb = simAddPedAt(p3w[0] + 22.f, p3w[1] + 20.f, p3w[2]);
                        simWideNearby(me, {va, vb});
                        simWideNearbyNone(va); simWideNearbyNone(vb);
                        KeroHandle q[8] = {};
                        gD->peds_near_wide(gD->context, zero, 200.f, q, 8);  // starts a new walk with a seed of va, vb only
                        frames(4);                                           // hops read va/vb's empty lists; 2 slices check va and vb
                        KeroHandle q0[8] = {};
                        const uint32_t q0n = gD->peds_near_wide(gD->context, zero, 200.f, q0, 8);
                        bool foundA = false, foundB = false;
                        for (uint32_t i = 0; i < q0n && i < 8; ++i) { if (q0[i].a == va) foundA = true; if (q0[i].a == vb) foundB = true; }
                        CHECK(foundA && foundB, "the test peds were discovered and checked before they vanish (%u: va %d, vb %d)", q0n, foundA, foundB);
                        simVanish(va); simVanish(vb);
                        frames(40);                                          // slices find both gone: must still return
                        KeroHandle q1[8] = {};
                        const uint32_t q1n = gD->peds_near_wide(gD->context, zero, 200.f, q1, 8);
                        bool goneSeen = false;
                        for (uint32_t i = 0; i < q1n && i < 8; ++i) if (q1[i].a == va || q1[i].a == vb) goneSeen = true;
                        const uint64_t vc = simAddPedAt(p3w[0] + 24.f, p3w[1] + 20.f, p3w[2]);
                        simWideNearby(me, {vc});
                        bool sawNew = false;
                        for (int i = 0; i < 6 && !sawNew; ++i) {
                            frames(60);
                            KeroHandle q2[8] = {};
                            const uint32_t q2n = gD->peds_near_wide(gD->context, zero, 200.f, q2, 8);
                            for (uint32_t j = 0; j < q2n && j < 8; ++j) if (q2[j].a == vc) sawNew = true;
                        }
                        CHECK(!goneSeen && sawNew, "vanished entries are dropped and the walk keeps going (%u after drop, gone seen %d, new seen %d)", q1n, goneSeen, sawNew);
                        simOnlyVehicle(0);
                    }
                    {   // World API 1.16: freecam_pos reports the active creator / free camera position; none is on here.
                CHECK(KEROSENE_API_HAS(gD, freecam_pos), "the API table has freecam_pos (ABI 1.%u)", gD->abi_minor);
                if (KEROSENE_API_HAS(gD, freecam_pos)) {
                    KeroVec3 fp{9.f, 9.f, 9.f};
                    int32_t rc = gD->freecam_pos(gD->context, &fp);
                    // Spooner Mode and Detached Freecam are both off in this sim state: the documented non-error
                    // "no free camera" result, with *out zeroed rather than left as it was.
                    CHECK(rc == KEROSENE_NOT_FOUND && fp.x == 0.f && fp.y == 0.f && fp.z == 0.f, "freecam_pos with no free camera says NOT_FOUND and zeroes out (rc %d, %.1f %.1f %.1f)", rc, fp.x, fp.y, fp.z);
                    rc = gD->freecam_pos(gD->context, nullptr);
                    CHECK(rc == KEROSENE_BAD_ARG, "freecam_pos without out is BAD_ARG (rc %d)", rc);
                }
            }
            {   // World API 1.17: ped_vehicle_combat sets / clears the drive-by attributes (build 1794606036 ids:
                // DoDrivebys 61, LeaveVehicles 75, UseVehicle 115) and refuses the player's own ped.
                CHECK(KEROSENE_API_HAS(gD, ped_vehicle_combat), "the API table has ped_vehicle_combat (ABI 1.%u)", gD->abi_minor);
                if (KEROSENE_API_HAS(gD, ped_vehicle_combat)) {
                    const uint64_t shooter = simAddPedAt(5.f, 0.f, 101.f);
                    KeroHandle sh{}; sh.a = shooter; sh.b = 0xBEEF;
                    int32_t rc = gD->ped_vehicle_combat(gD->context, sh, 1);
                    CHECK(rc == KEROSENE_OK && simCombatAttr(shooter, 61) == 1 && simCombatAttr(shooter, 115) == 1 && simCombatAttr(shooter, 75) == 0,
                          "ped_vehicle_combat(on) turns DoDrivebys and UseVehicle on, LeaveVehicles off (rc %d, 61 %d, 115 %d, 75 %d)", rc, simCombatAttr(shooter, 61), simCombatAttr(shooter, 115), simCombatAttr(shooter, 75));
                    rc = gD->ped_vehicle_combat(gD->context, sh, 0);
                    CHECK(rc == KEROSENE_OK && simCombatAttr(shooter, 61) == 0 && simCombatAttr(shooter, 115) == 0 && simCombatAttr(shooter, 75) == 1,
                          "ped_vehicle_combat(off) turns DoDrivebys and UseVehicle off, LeaveVehicles on (rc %d, 61 %d, 115 %d, 75 %d)", rc, simCombatAttr(shooter, 61), simCombatAttr(shooter, 115), simCombatAttr(shooter, 75));
                    KeroHandle meH{}; meH.a = simPlayerPed(); meH.b = 0xBEEF;
                    rc = gD->ped_vehicle_combat(gD->context, meH, 1);
                    CHECK(rc == KEROSENE_BAD_ARG && simCombatAttr(simPlayerPed(), 61) < 0, "ped_vehicle_combat refuses the player's ped and writes nothing (rc %d, attr %d)", rc, simCombatAttr(simPlayerPed(), 61));
                    KeroHandle gone{}; gone.a = 0xDEADBEEF00ull; gone.b = 0xBEEF;
                    rc = gD->ped_vehicle_combat(gD->context, gone, 1);
                    CHECK(rc == KEROSENE_BAD_HANDLE, "ped_vehicle_combat on a gone ped is BAD_HANDLE (rc %d)", rc);
                }
            }
            {   // World API 1.18: heat_area_get. The heat record search is not stubbed in the sim (no records in its
                // memory), so this checks the contract: bad arguments, and "no usable area" with the flags.
                CHECK(KEROSENE_API_HAS(gD, heat_area_get), "the API table has heat_area_get (ABI 1.%u)", gD->abi_minor);
                if (KEROSENE_API_HAS(gD, heat_area_get)) {
                    int32_t rc = gD->heat_area_get(gD->context, nullptr);
                    CHECK(rc == KEROSENE_BAD_ARG, "heat_area_get without out is BAD_ARG (rc %d)", rc);
                    KeroHeatAreaV1 ha{};
                    ha.size = 4;
                    rc = gD->heat_area_get(gD->context, &ha);
                    CHECK(rc == KEROSENE_BAD_ARG && ha.size == 4, "heat_area_get with a too-small size is BAD_ARG and writes nothing (rc %d, size %u)", rc, ha.size);
                    KeroHeatAreaV1 hb{};
                    rc = gD->heat_area_get(gD->context, &hb);
                    CHECK((rc == KEROSENE_NOT_FOUND || rc == KEROSENE_UNSUPPORTED) && hb.size == sizeof(KeroHeatAreaV1) && hb.player_inside == 0,
                          "heat_area_get with no police records is NOT_FOUND (or UNSUPPORTED) and zeroes the area (rc %d, size %u, flags %u)", rc, hb.size, hb.flags);
                    if (rc == KEROSENE_NOT_FOUND)
                        CHECK((hb.flags & KEROSENE_HEAT_AREA_LOOKING) != 0 || hb.records == 0, "heat_area_get NOT_FOUND says whether a look is under way (flags %u, records %d)", hb.flags, hb.records);
                    else
                        CHECK((hb.flags & KEROSENE_HEAT_AREA_UNSUPPORTED) != 0, "heat_area_get UNSUPPORTED sets the flag (flags %u)", hb.flags);
                }
            }
            {   // World API 1.19: ped_remove_weapon_wait. The carry class lookup is a Windows-only game read (the sim's
                // carry stub returns -1), so OK / NOT_FOUND are not observable here; this checks the table, the handle
                // contract and that the fiber check does not come before the handle check. Not run on this machine
                // (the sim is Linux-only); see the lane report.
                CHECK(KEROSENE_API_HAS(gD, ped_remove_weapon_wait), "the API table has ped_remove_weapon_wait (ABI 1.%u)", gD->abi_minor);
                if (KEROSENE_API_HAS(gD, ped_remove_weapon_wait)) {
                    KeroHandle gone{}; gone.a = 0xDEADBEEF00ull; gone.b = 0xBEEF;
                    int32_t rc = gD->ped_remove_weapon_wait(gD->context, gone, 0x5DD5E66Du);
                    CHECK(rc == KEROSENE_BAD_HANDLE, "ped_remove_weapon_wait on a gone ped is BAD_HANDLE (rc %d)", rc);
                    rc = gD->ped_remove_weapon_wait(nullptr, gone, 0x5DD5E66Du);
                    CHECK(rc == KEROSENE_NOT_ACTIVE, "ped_remove_weapon_wait with no active addon context is NOT_ACTIVE (rc %d)", rc);
                }
            }
            {   // World API 1.14: ped_targets_player reports whether a ped is in combat with the player's ped.
                        CHECK(KEROSENE_API_HAS(gD, ped_targets_player), "the API table has ped_targets_player (ABI 1.%u)", gD->abi_minor);
                        if (KEROSENE_API_HAS(gD, ped_targets_player)) {
                            const uint64_t me2 = simPlayerPed();
                            const uint64_t foe = simAddPedAt(3.f, 0.f, 100.f);
                            KeroHandle fh{}; fh.a = foe; fh.b = 0xBEEF;
                            int32_t out = -1;
                            int32_t rc = gD->ped_targets_player(gD->context, fh, &out);
                            CHECK(rc == KEROSENE_OK && out == 0, "a calm ped is not in combat with the player (rc %d, out %d)", rc, out);
                            simCombatSet(foe, me2, true);
                            out = -1; rc = gD->ped_targets_player(gD->context, fh, &out);
                            CHECK(rc == KEROSENE_OK && out == 1, "a ped fighting the player reports it (rc %d, out %d)", rc, out);
                            simCombatSet(foe, me2, false);
                            out = 7; rc = gD->ped_targets_player(gD->context, fh, nullptr);
                            CHECK(rc == KEROSENE_BAD_ARG && out == 7, "a null out is BAD_ARG (rc %d)", rc);
                            KeroHandle gone{}; gone.a = 0xDEADBEEF00ull; gone.b = 0xBEEF;
                            out = 5; rc = gD->ped_targets_player(gD->context, gone, &out);
                            CHECK(rc == KEROSENE_BAD_HANDLE && out == 0, "a gone handle is BAD_HANDLE and *out is zeroed (rc %d, out %d)", rc, out);
                        }
                    {   // World API 1.15: ped_clear_tasks, player_ped, ped_hurt_by_player, player_side_relation_ex.
                        const uint64_t me3 = simPlayerPed();
                        const uint64_t pal = simAddPedAt(5.f, 0.f, 100.f);
                        const uint64_t other = simAddPedAt(6.f, 0.f, 100.f);
                        KeroHandle ph{}; ph.a = me3; ph.b = 0xBEEF;
                        KeroHandle ah{}; ah.a = pal; ah.b = 0xBEEF;
                        KeroHandle oh{}; oh.a = other; oh.b = 0xBEEF;
                        KeroHandle gone{}; gone.a = 0xDEADBEEF11ull; gone.b = 0xBEEF;
                        CHECK(KEROSENE_API_HAS(gD, ped_clear_tasks) && KEROSENE_API_HAS(gD, player_ped) && KEROSENE_API_HAS(gD, ped_hurt_by_player) && KEROSENE_API_HAS(gD, player_side_relation_ex), "the API table has the 1.15 calls (ABI 1.%u)", gD->abi_minor);
                        if (KEROSENE_API_HAS(gD, player_ped)) {
                            KeroHandle pp{}; pp.a = 123; pp.b = 456;
                            int32_t rc = gD->player_ped(gD->context, &pp);
                            CHECK(rc == KEROSENE_OK && pp.a == me3, "player_ped returns the player's ped (rc %d, handle %llX, player %llX)", rc, (unsigned long long)pp.a, (unsigned long long)me3);
                            rc = gD->player_ped(gD->context, nullptr);
                            CHECK(rc == KEROSENE_BAD_ARG, "player_ped with a null out is BAD_ARG (rc %d)", rc);
                        }
                        if (KEROSENE_API_HAS(gD, ped_clear_tasks)) {
                            simCombatSet(other, pal, true);
                            int32_t rc = gD->ped_clear_tasks(gD->context, oh);
                            CHECK(rc == KEROSENE_OK && !simInCombat(other, pal), "ped_clear_tasks clears a ped's combat task (rc %d, in combat %d)", rc, simInCombat(other, pal));
                            rc = gD->ped_clear_tasks(gD->context, ph);
                            CHECK(rc == KEROSENE_BAD_ARG, "ped_clear_tasks refuses the player's own ped (rc %d)", rc);
                            rc = gD->ped_clear_tasks(gD->context, gone);
                            CHECK(rc == KEROSENE_BAD_HANDLE, "ped_clear_tasks on a gone ped is BAD_HANDLE (rc %d)", rc);
                            simCombatSet(pal, other, true);
                            simSetInVehicle(pal, true);
                            rc = gD->ped_clear_tasks(gD->context, ah);
                            CHECK(rc == KEROSENE_BAD_ARG && simInCombat(pal, other), "ped_clear_tasks refuses a ped sitting in a vehicle and leaves its task alone (rc %d)", rc);
                            simSetInVehicle(pal, false);
                            simCombatSet(pal, other, false);
                        }
                        if (KEROSENE_API_HAS(gD, ped_hurt_by_player)) {
                            simHurtClear(pal);
                            int32_t out = -1; int32_t rc = gD->ped_hurt_by_player(gD->context, ah, &out);
                            CHECK(rc == KEROSENE_OK && out == 0, "an untouched ped is not reported as hurt by the player (rc %d, out %d)", rc, out);
                            simHurtBy(pal, me3);
                            out = -1; rc = gD->ped_hurt_by_player(gD->context, ah, &out);
                            CHECK(rc == KEROSENE_OK && out == 1, "a ped damaged by the player reports it (rc %d, out %d)", rc, out);
                            out = 3; rc = gD->ped_hurt_by_player(gD->context, ah, nullptr);
                            CHECK(rc == KEROSENE_BAD_ARG, "ped_hurt_by_player with a null out is BAD_ARG (rc %d)", rc);
                            out = 6; rc = gD->ped_hurt_by_player(gD->context, gone, &out);
                            CHECK(rc == KEROSENE_BAD_HANDLE && out == 0, "ped_hurt_by_player on a gone ped is BAD_HANDLE and *out zeroed (rc %d, out %d)", rc, out);
                            out = 6; rc = gD->ped_hurt_by_player(gD->context, ph, &out);
                            CHECK(rc == KEROSENE_BAD_HANDLE && out == 0, "ped_hurt_by_player on the player's ped is BAD_HANDLE and *out zeroed (rc %d, out %d)", rc, out);
                            simHurtClear(pal);
                        }
                        if (KEROSENE_API_HAS(gD, player_side_relation_ex)) {
                            simGroupRelationClear();
                            const uint32_t side = gD->side_create(gD->context, "pwrel15");
                            CHECK(side != 0, "side_create gives a side for the relation test (%08X)", side);
                            if (side) {
                                int32_t rc = gD->player_side_relation_ex(gD->context, side, KEROSENE_REL_RESPECT, KEROSENE_REL_NEUTRAL);
                                CHECK(rc == KEROSENE_OK, "player_side_relation_ex accepts two separate levels (rc %d)", rc);
                                CHECK(simSideToPlayer(side) == KEROSENE_REL_RESPECT && simPlayerToSide(side) == KEROSENE_REL_NEUTRAL, "the side is RESPECT towards the player while the player's group is NEUTRAL towards the side (%d, %d)", simSideToPlayer(side), simPlayerToSide(side));
                                rc = gD->player_side_relation_ex(gD->context, side, KEROSENE_REL_COMPANION, KEROSENE_REL_NEUTRAL);
                                CHECK(rc == KEROSENE_OK && simSideToPlayer(side) == KEROSENE_REL_COMPANION && simPlayerToSide(side) == KEROSENE_REL_NEUTRAL, "the two directions are written independently (%d, %d)", simSideToPlayer(side), simPlayerToSide(side));
                                rc = gD->player_side_relation_ex(gD->context, side, 9, KEROSENE_REL_NEUTRAL);
                                CHECK(rc == KEROSENE_BAD_ARG, "a bad side-to-player level is BAD_ARG (rc %d)", rc);
                                rc = gD->player_side_relation_ex(gD->context, side, KEROSENE_REL_RESPECT, -1);
                                CHECK(rc == KEROSENE_BAD_ARG, "a bad player-to-side level is BAD_ARG (rc %d)", rc);
                                rc = gD->player_side_relation_ex(gD->context, 0x1234u, KEROSENE_REL_RESPECT, KEROSENE_REL_NEUTRAL);
                                CHECK(rc == KEROSENE_BAD_ARG, "a side the addon does not own is BAD_ARG (rc %d)", rc);
                                // Leave a both-ways relation set: the cleanup test after addons::reap checks it is reset.
                                simGroupRelationClear();
                                rc = gD->player_side_relation_ex(gD->context, side, KEROSENE_REL_RESPECT, KEROSENE_REL_COMPANION);
                                CHECK(rc == KEROSENE_OK && simSideToPlayer(side) == KEROSENE_REL_RESPECT && simPlayerToSide(side) == KEROSENE_REL_COMPANION, "a both-way relation is set for the cleanup check (%d, %d)", simSideToPlayer(side), simPlayerToSide(side));
                                gRelSideCleanup = side;
                            }
                        }
                        if (KEROSENE_API_HAS(gD, ped_forget_player)) {
                            const uint64_t foe2 = simAddPedAt(7.f, 0.f, 100.f);
                            KeroHandle f2{}; f2.a = foe2; f2.b = 0xBEEF;
                            simCombatSet(foe2, me3, true);
                            simHurtBy(foe2, me3);
                            int32_t rc = gD->ped_forget_player(gD->context, f2);
                            int32_t hurt = -1; gD->ped_hurt_by_player(gD->context, f2, &hurt);
                            CHECK(rc == KEROSENE_OK && !simInCombat(foe2, me3) && hurt == 0, "ped_forget_player clears the fight on the player and the damage record (rc %d, in combat %d, hurt %d)", rc, simInCombat(foe2, me3), hurt);
                            rc = gD->ped_forget_player(gD->context, ph);
                            CHECK(rc == KEROSENE_BAD_ARG, "ped_forget_player refuses the player's own ped (rc %d)", rc);
                            rc = gD->ped_forget_player(gD->context, gone);
                            CHECK(rc == KEROSENE_BAD_HANDLE, "ped_forget_player on a gone ped is BAD_HANDLE (rc %d)", rc);
                            simSetInVehicle(foe2, true);
                            rc = gD->ped_forget_player(gD->context, f2);
                            CHECK(rc == KEROSENE_BAD_ARG, "ped_forget_player refuses a ped in a vehicle (rc %d)", rc);
                            simSetInVehicle(foe2, false);
                            simSetRagdoll(foe2, true);
                            rc = gD->ped_forget_player(gD->context, f2);
                            CHECK(rc == KEROSENE_BAD_ARG, "ped_forget_player refuses a ragdoll ped (rc %d)", rc);
                            simSetRagdoll(foe2, false);
                            const uint64_t car2 = simAddVehicleAt(7.f, 12.f, 100.f);
                            simUsingVehicle(foe2, car2);
                            rc = gD->ped_forget_player(gD->context, f2);
                            CHECK(rc == KEROSENE_BAD_ARG, "ped_forget_player refuses a ped using a vehicle (getting in or out, rc %d)", rc);
                            simUsingVehicle(foe2, 0);
                        } else {
                            simGroupRelationClear();
                        }
                    }
                }
            }
            {
                const KeroMenu hm = gD->menu_create(gD->context, "Heading test");
                gD->add_header(gD->context, hm, "Section");
                gD->add_header(gD->context, hm, "");
                gD->add_header(gD->context, hm, nullptr);
                gD->add_action(gD->context, hm, "Item", "", nullptr, nullptr);
                const KeroItem nameItem = gD->add_text_input(gD->context, hm, "Name", "A name.", "Type a name:", "", onTyped, nullptr);
                ui::push(pageId);
                const int pg = ui::get(pageId).items[rowOf2(pageId, "Data Addon")].target;
                ui::push(pg);
                auto& it = ui::get(pg).items;
                CHECK(it.size() == 5 && it[0].label == "---- Section ----" && it[1].label == "--------" && it[2].label == "--------" && it[3].label == "Item", "headings and separators are shown");

                // A text input: selecting it opens the prompt, confirming calls the addon and shows the value.
                const int nr = rowOf2(pg, "Name");
                CHECK(nr >= 0 && ui::get(pg).items[nr].value() == "(empty)", "a text input shows (empty) before anything is typed");
                ui::get(pg).items[nr].fn();
                CHECK(ui::textInputActive(), "selecting it opens the text prompt");
                simType("ab"); simTap(VK_RETURN); frames(2);
                CHECK(std::string(gTyped) == "ab" && ui::get(pg).items[rowOf2(pg, "Name")].value() == "ab", "the typed text reaches the addon and is shown (%s)", gTyped);
                gTyped[0] = 0;
                CHECK(gD->item_set_text(gD->context, nameItem, "set by code") == KEROSENE_OK && gD->item_set_text(gD->context, nameItem, nullptr) == KEROSENE_BAD_HANDLE, "item_set_text changes the text");
                frames(2);
                CHECK(ui::get(pg).items[rowOf2(pg, "Name")].value() == "set by code" && gTyped[0] == 0, "and doesn't call the addon");
                ui::get(pg).items[rowOf2(pg, "Name")].fn();
                simTap(VK_ESCAPE); frames(2);
                CHECK(!ui::textInputActive() && ui::get(pg).items[rowOf2(pg, "Name")].value() == "set by code", "cancelling changes nothing");
                ui::pop(); ui::pop();
            }
            {   // A text input far down a long page (past the first block of the item list) still reaches the addon.
                const KeroMenu lp = gD->menu_create(gD->context, "Long page");
                for (int i = 0; i < 70; ++i) gD->add_action(gD->context, lp, "filler", "", nullptr, nullptr);
                gD->add_text_input(gD->context, lp, "Deep Name", "", nullptr, "", onTyped, nullptr);
                gD->add_link(gD->context, gD->menu_create(gD->context, "unused"), "x", "", lp);
                ui::push(pageId);
                const int pg = ui::get(pageId).items[rowOf2(pageId, "Data Addon")].target;
                int lpUi = -1;
                for (int id = pg; id < pg + 8 && lpUi < 0; ++id) if (ui::get(id).title == "Long page") lpUi = id;
                CHECK(lpUi >= 0, "the long page exists");
                ui::push(lpUi);
                const int r = rowOf2(lpUi, "Deep Name");
                gTyped[0] = 0;
                ui::get(lpUi).items[r].fn();
                simType("deep"); simTap(VK_RETURN); frames(2);
                CHECK(std::string(gTyped) == "deep" && ui::get(lpUi).items[rowOf2(lpUi, "Deep Name")].value() == "deep", "a text input after 70 items works (%s)", gTyped);
                gTyped[0] = 0;
                ui::pop(); ui::pop();
            }
            auto write = [&](const char* file, const char* text) { std::string path = std::string(dir) + file; for (char& c : path) if (c == '\\') c = '/'; FILE* f = fopen(path.c_str(), "wb"); if (f) { fputs(text, f); fclose(f); } };
            // The sim maps backslashes itself; make sure the folder exists on disk the same way.
            write("vehicles.txt", "# mine\nShowroom|filecar|0x1111\nplaincar\nBad|evil|0x2222|preset=1\n");
            write("peds.txt", "Crowd|fileped\n");
            write("scenarios.txt", "File Scenario|0x4242\n");
            write("locations.txt", "P1|100|200|0|Leonida|Vice|Cafes||\"File Cafe\"|Downtown\nbroken|1|2\n");
            CHECK(gD->add_location(gD->context, "Api Spot", 10.f, 20.f, 0.f, "Leonida", nullptr, "Spots") == KEROSENE_OK, "add_location accepts a place");
            CHECK(gD->add_location(gD->context, "bad|name", 1.f, 2.f, 3.f, nullptr, nullptr, nullptr) == KEROSENE_BAD_ARG && gD->add_location(gD->context, "Nan", NAN, 2.f, 3.f, nullptr, nullptr, nullptr) == KEROSENE_BAD_ARG, "a bad name or a NaN position is refused");
            CHECK(gD->add_data(gD->context, KEROSENE_DATA_VEHICLE, "Garage", "apicar", 0) == KEROSENE_OK, "add_data accepts a vehicle");
            CHECK(gD->add_data(gD->context, KEROSENE_DATA_PED, nullptr, "apiped", 0xAB) == KEROSENE_OK, "a ped without a category");
            CHECK(gD->add_data(gD->context, KEROSENE_DATA_SCENARIO, nullptr, "Api Scenario", 0x77) == KEROSENE_OK, "a scenario");
            CHECK(gD->add_data(gD->context, 9, "x", "y", 0) == KEROSENE_BAD_ARG && gD->add_data(gD->context, 0, "a|b", "y", 0) == KEROSENE_BAD_ARG &&
                  gD->add_data(gD->context, 0, "c", "bad|name", 0) == KEROSENE_BAD_ARG && gD->add_data(gD->context, 0, "c", "", 0) == KEROSENE_BAD_ARG &&
                  gD->add_data(gD->context, 0, "c", nullptr, 0) == KEROSENE_BAD_ARG, "a bad kind, a | in a name or no name is refused");
            frames(2);
            CHECK(count(models::VEHICLES, "Data Addon: Garage", "apicar") == 1, "a vehicle shows under \"Addon: Category\"");
            CHECK(count(models::PEDS, "Data Addon: Other", "apiped") == 1, "a ped without a category goes to Other");
            CHECK(count(models::VEHICLES, "Data Addon: Garage", "apicar") == 1 && addons::dataLines(2).size() >= 1, "scenarios are listed too");
            // Files are read when the addon starts, so switch it off and on again.
            ui::push(pageId);
            const int setId4 = addons::settingsMenu();
            ui::push(setId4);
            CHECK(locations::ids("Data Addon: Spots").size() == 1, "a place added with add_location is listed");
            { auto& t = ui::get(setId4).items[rowOf2(setId4, "Data Addon")]; *t.b = false; t.fn(); frames(2); }
            CHECK(count(models::VEHICLES, "Data Addon: Garage", "apicar") == 0 && addons::dataLines(0).empty(), "a switched off addon's vehicles are gone");
            CHECK(locations::ids("Data Addon:").empty(), "and so are its locations");
            { auto& t = ui::get(setId4).items[rowOf2(setId4, "Data Addon")]; *t.b = true; t.fn(); frames(2); }
            CHECK(count(models::VEHICLES, "Data Addon: Showroom", "filecar") == 1 && count(models::VEHICLES, "Data Addon: Other", "plaincar") == 1, "vehicles.txt in the addon's folder is read");
            CHECK(count(models::VEHICLES, "Data Addon: Bad", "evil") == 1, "a vehicle line with a 4th column is kept without it");
            for (auto& m : models::list(models::VEHICLES)) if (m.name == "evil") CHECK(m.setup.empty(), "and its setup is not applied");
            CHECK(count(models::PEDS, "Data Addon: Crowd", "fileped") == 1, "peds.txt is read");
            bool scen = false;
            for (auto& l : addons::dataLines(2)) scen |= l == "File Scenario|0x4242";
            CHECK(scen, "scenarios.txt is read");
            { auto all = locations::ids("Data Addon:");
              CHECK(all.size() == 1 && all[0] == "test.data:P1", "locations.txt is read, a broken line skipped, the id is prefixed with the addon (%zu)", all.size());
              CHECK(locations::ids("Data Addon: Cafes").size() == 1, "its category shows as \"Addon: Category\""); }
            ui::pop(); ui::pop(); ui::pop();
            // A built-in model can't be replaced: only categories with the addon's name are added.
            bool clash = false;
            for (auto& m : models::list(models::VEHICLES)) if (m.category.rfind("Data Addon: ", 0) != 0 && m.name == "filecar") clash = true;
            CHECK(!clash, "the addon's models never land in a built-in category");
        }
        std::vector<uint64_t> present;
        addons::reap(present);
        CHECK(true, "reap with the module gone does not crash");
        if (gRelSideCleanup) {   // 1.15: worldCleanup resets BOTH relation directions with the player's group.
            CHECK(simSideToPlayer(gRelSideCleanup) == KEROSENE_REL_NEUTRAL && simPlayerToSide(gRelSideCleanup) == KEROSENE_REL_NEUTRAL,
                  "addon cleanup resets both directions with the player's group to NEUTRAL (side->player %d, player->side %d)", simSideToPlayer(gRelSideCleanup), simPlayerToSide(gRelSideCleanup));
            gRelSideCleanup = 0;
            simGroupRelationClear();
        }
        const int before = gA.ticks;
        frames(3);
        CHECK(gA.ticks == before, "a gone addon is no longer ticked");
        ui::push(pageId);
        CHECK(find(pageId, "Fake Addon") >= 0 && ui::get(pageId).items[find(pageId, "Fake Addon")].value() == "gone", "the Addons page shows it as gone");
        ui::pop();
    }

#undef CHECK
}
