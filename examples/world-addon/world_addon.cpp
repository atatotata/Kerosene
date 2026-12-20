// World Addon: lists the peds near you and spawns one guard. It shows the World API (ABI 1.2): reads on the UI
// fiber, a spawn posted to the worker fiber, and handles/caps from the addon table.
// Build with build.bat (it needs the ViceHook SDK), then copy WorldAddon.asi next to Kerosene.asi.
#include "kerosene_addon.h"

#include <stdio.h>
#include <string.h>

namespace {
const KeroseneApiV1* g_api = nullptr;
char g_line[128] = "Not scanned yet.";

bool hasWorld(const KeroseneApiV1* api) {
    return KEROSENE_API_HAS(api, player_pos) && KEROSENE_API_HAS(api, peds_near) &&
           KEROSENE_API_HAS(api, ped_info) && KEROSENE_API_HAS(api, spawn_ped);
}

void setInfo(const char* text) {
    snprintf(g_line, sizeof g_line, "%s", text);
}

void onInfo(void*, char* out, uint32_t capacity) {
    snprintf(out, capacity, "%s", g_line);
}

void onList(void*) {
    KeroVec3 at{};
    if (g_api->player_pos(g_api->context, &at) != KEROSENE_OK) {
        setInfo("No player yet.");
        return;
    }
    KeroHandle peds[KEROSENE_MAX_WORLD_PEDS];
    const uint32_t n = g_api->peds_near(g_api->context, at, 40.f, peds, KEROSENE_MAX_WORLD_PEDS);
    int alive = 0, animals = 0, armed = 0;
    for (uint32_t i = 0; i < n; ++i) {
        KeroPedInfoV1 info{};
        info.size = sizeof info;
        if (g_api->ped_info(g_api->context, peds[i], &info) != KEROSENE_OK) continue;
        if (info.alive) ++alive;
        if (info.kind == KEROSENE_KIND_ANIMAL) ++animals;
        if (info.flags & KEROSENE_PEDFLAG_ARMED) ++armed;
    }
    char line[128];
    snprintf(line, sizeof line, "%u within 40 m: %d alive, %d animals, %d armed.", n, alive, animals, armed);
    setInfo(line);
}

void guardJob(void*) {
    KeroVec3 at{};
    if (g_api->player_pos(g_api->context, &at) != KEROSENE_OK) return;
    KeroHandle ped = KEROSENE_HANDLE_NONE;
    int32_t rc;
    if (KEROSENE_API_HAS(g_api, spawn_ped_placed) && KEROSENE_API_HAS(g_api, find_spawn_point)) {
        // Ask for pavement out of the road and off roofs; the query's USE_PLACEMENT flag turns placement on.
        KeroSpawnQuery q{};
        q.size = sizeof q;
        q.mode = KEROSENE_SPAWN_FOOT;
        q.flags = KEROSENE_SPAWN_USE_PLACEMENT | KEROSENE_SPAWN_AVOID_ROAD | KEROSENE_SPAWN_AVOID_ROOF;
        q.centre = at;
        q.min_radius = 3.f;
        q.max_radius = 15.f;
        rc = g_api->spawn_ped_placed(g_api->context, KEROSENE_CATEGORY_GANG, &q, 0.f, &ped);
    } else {
        at.x += 1.5f;
        uint64_t out[2];
        rc = g_api->spawn_ped(g_api->context, KEROSENE_CATEGORY_GANG, at.x, at.y, at.z, 0.f, out);
        ped.a = out[0];
        ped.b = out[1];
    }
    if (rc == KEROSENE_OK) {
        g_api->notify(g_api->context, "World: guard spawned.");
    } else {
        char line[64];
        snprintf(line, sizeof line, "World: spawn failed (%d).", int(rc));
        g_api->notify(g_api->context, line);
    }
}

void onSpawn(void*) {
    if (!g_api->post_job(g_api->context, "Spawn guard", guardJob, nullptr))
        g_api->notify(g_api->context, "World: busy, try again.");
}

int32_t KEROSENE_CALL init(void* ctx, const KeroseneApiV1* api) {
    g_api = api;
    if (!hasWorld(api)) return KEROSENE_ERROR;  // an older Kerosene: no World API in the table
    const KeroMenu page = api->menu_create(ctx, "World");
    if (!page) return KEROSENE_ERROR;
    api->add_action(ctx, page, "List Nearby Peds", "Count the peds within 40 m of you.", onList, nullptr);
    api->add_action(ctx, page, "Spawn Guard", "Spawn one guard next to you (worker fiber).", onSpawn, nullptr);
    api->add_info(ctx, page, "Last scan", "What the last scan found.", onInfo, nullptr);
    return KEROSENE_OK;
}

void KEROSENE_CALL shutdown(void*) {
    snprintf(g_line, sizeof g_line, "Addon stopped; Kerosene removed its peds.");
}
}  // namespace

KEROSENE_EXPORT const KeroseneAddonInfoV1* KEROSENE_CALL kerosene_addon_info() {
    static const KeroseneAddonInfoV1 info = {
        sizeof(KeroseneAddonInfoV1), KEROSENE_ADDON_ABI_MAJOR, KEROSENE_ADDON_ABI_MINOR, 0u,
        "world-addon", "World Addon", "1.0.0",
    };
    return &info;
}

KEROSENE_EXPORT int32_t KEROSENE_CALL kerosene_addon_init(void* ctx, const KeroseneApiV1* api) { return init(ctx, api); }
KEROSENE_EXPORT void KEROSENE_CALL kerosene_addon_shutdown(void* ctx) { shutdown(ctx); }
