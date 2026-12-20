# Kerosene addons

An **addon** adds its own pages and options to Kerosene's menu. It's a separate `.asi` file, made by you or someone
else, that sits next to `Kerosene.asi`; its pages show under **Addons** on the main menu (above Settings, once an addon is loaded), beside Kerosene's own. Addons
work in Kerosene 0.10.0 and later (addon API 1.1; API 1.2, with spawning, in 0.12.1 and later). The addon API, its examples
and its test are by [NaVAWU](https://github.com/NaVAWU) ([pull request #30](https://github.com/ACDevkit/Kerosene/pull/30));
spawning vehicles and peds through Kerosene (API 1.2) is by [Kyuhl](https://github.com/Kyuhl)
([pull request #102](https://github.com/ACDevkit/Kerosene/pull/102)).

This page has three parts: [using addons](#using-addons) (installing one, switching it on and off),
[making one](#make-your-first-addon) (a complete first addon in a few minutes, then the common building blocks), and
[how it works](#how-it-works) with the full reference. For Kerosene itself, see the [README](../README.md).

> **Only install addons you trust.** An addon is native code running inside the game, like any other plugin in your mods
> folder. Kerosene catches an addon that crashes and switches it off, but it can't stop an addon that sets out to do harm.

## Using addons

### Install an addon

1. Copy the addon's `.asi` file into your **mods folder**, next to `Kerosene.asi` and `ViceHook.dll`:
   - VIctory, foxhound and Ocean Drive: `%LOCALAPPDATA%\victory\mods`
   - darner: `%LOCALAPPDATA%\darner\mods`
   - larp (CNF), GIMZZY's build, larp-amd and larp-more-better: the `mods` folder in larp's own folder
   - Nerr: `Nerr-Windows-x64\runtime\mods` (not Nerr's `runtime\mods\Menyoo` folder)
   - Vodka and vodka-rdna: the `mods` folder beside `vodka.exe`
   - SHADDER: `engine\mods` in SHADDER's folder (beside its `worldsmith.dll`)
   - MiniXS: `%LOCALAPPDATA%\larp\mods`
2. Start the game, or press **Insert** in game (ViceHook's reload key, unless you moved it in Kerosene's Settings > Hotkeys >
   Reload Plugins): ViceHook reloads every plugin, the new one included. (ViceHook only
   loads plugins at those two moments, so a file copied in while the game runs waits until then.)
3. Open the menu and go to **Addons**. Each addon is listed by name: select it to open its pages. A corner message
   (*Addon loaded: ...*) also says when one starts.

To remove an addon, delete its `.asi`. Whatever it saved is in `mods\Kerosene\addons\<its id>\`: delete that folder too
to forget its settings. Updating Kerosene (with `install.bat` or by hand) leaves your addons and their folders alone.

### Addon Settings

**Settings > Advanced > Addon Settings** has everything about addons. Your choices are saved in `Kerosene\settings.ini`.

| Row | What it does |
|---|---|
| **Addons Enabled** | Master switch. Off: every addon is stopped, and none is started |
| **Save Addon Values** | Lets addons remember their settings between sessions (in their folder under `mods\Kerosene\addons`). Off: every addon starts from its own defaults |
| **Rescan Addons** | Looks for new addons now (Kerosene also looks at start, after 5 and 30 seconds, then every 2 minutes) |
| **Limits** | How much one addon may use: jobs, items, pages, events, notifications, log lines, list entries, spawned entities |
| **Fault Limit**, **Fault Window** | How many crashes, in how many seconds, switch an addon off (3 in 30 s) |
| **Slow Callback Warning** | Writes a line to `ViceHook.log` when an addon takes longer than this (5 ms). Jobs aren't timed: they may wait for the game |
| one row per addon | Switches it on or off. **Status** below it says *Active*, *Off*, *Faulted* (switched off after crashing), *Failed* (it refused to start) or *Gone* (its file was unloaded); **Last error** says what went wrong |

An addon you switch off stays off, even after a restart, until you switch it on again. Switching it on starts it
fresh. *Settings > Turn Everything Off* tells addons to switch their effects off too.

### If an addon doesn't show up

Open `ViceHook.log` (next to `ViceHook.dll`) and look for lines starting with `addon `.

| You see | Meaning |
|---|---|
| nothing | The file isn't in the same folder as `Kerosene.asi`, the game hasn't been restarted (or **Insert** pressed) since you copied it, it's a 32-bit build, or it isn't a Kerosene addon (it doesn't export `kerosene_addon_info` and `kerosene_addon_init`) |
| `exports kerosene_addon_init but not kerosene_addon_info` | The addon is broken: the second export is missing (in C++ both must be inside `extern "C"`) |
| `rejected` | It was made for an addon API this Kerosene doesn't have, its `id` is empty or invalid, or another loaded addon already uses that id |
| `found, switched off` | You (or the master switch) switched it off: switch it on in *Addon Settings* |
| `kerosene_addon_init returned N, so it is switched off` | It refused to start (or crashed while starting): *Addon Settings* shows it as *Failed* |
| `loaded, N page(s)` | It works; its pages are under **Addons** |
| `faulted in <call> (access violation)` | It crashed in that call; three crashes in 30 seconds switch it off |
| `took ... ms` | One of its calls was slow (the addon keeps running) |

## Try the examples

The Kerosene source has three example addons in `examples\`. Each folder has a `build.bat`: double-click it and it builds
the `.asi` next to it. You need the same as for building Kerosene: Visual Studio 2022 or newer (Community is free) or
the Build Tools, with the **Desktop development with C++** workload. Then install the `.asi` as above.

- **Example Addon** (`examples\example-addon`, builds `ExampleAddon.asi`): one of each kind of row, a counter that
  runs every frame, settings that are kept between sessions (change *Speed*, wait a moment, press **Insert**: it's still there),
  an **Events** page that lists what Kerosene tells it (spawn a car or teleport, then look), a car added to the
  Vehicle Spawner (*Example Addon: Examples > buffalo*), a **Spawning** page (Kerosene 0.12.1 and later) that spawns a
  car, a ped and a prop in front of you and deletes them again, and **More > Crash This Addon**, which crashes it on purpose:
  the third crash within 30 seconds switches it off, and *Addon Settings* shows the error and switches it back on.
- **Chaos Addon** (`examples\chaos-addon`, builds `ChaosAddon.asi`): while **Chaos Mod** is on, a random effect hits
  you every 30 seconds (low or zero gravity, slow motion or fast forward, a launch into the air, an explosion ahead,
  midnight or noon, invisibility, a full heal or low health); most last a short while and undo themselves. A bar at
  the top of the screen counts down to the next one. You can pick which effects are in, change the timing, or fire one
  by hand. *Turn Everything Off* stops it. Meant for offline story mode. It's the example of an addon that changes the
  game itself, so it builds against the ViceHook SDK that ships with Kerosene in `sdk\vicehook`.
- **World Addon** (`examples\world-addon`, builds `WorldAddon.asi`): the World API in a few calls. **List Nearby Peds**
  counts the peds within 40 m (alive, animals, armed) with `peds_near` and `ped_info`; **Spawn Guard** posts a job and
  spawns one gang guard next to you, using `find_spawn_point` so it lands on pavement rather than in the road. It feature-detects the calls, so it refuses to start on an older Kerosene.

## Make your first addon

### 1. Write it

You need one file from Kerosene: `include\kerosene_addon.h`. Make a folder with a copy of it and a file `hello.cpp`:

```cpp
#include "kerosene_addon.h"

#include <stdio.h>

static const KeroseneApiV1* g_api;
static int g_count;

static void onPress(void*) {
    char text[64];
    snprintf(text, sizeof text, "Pressed %d time(s)", ++g_count);
    g_api->notify(g_api->context, text);
}

extern "C" {
KEROSENE_EXPORT int32_t KEROSENE_CALL kerosene_addon_info(KeroseneAddonInfoV1* out) {
    out->abi_major = KEROSENE_ADDON_ABI_MAJOR;
    out->abi_minor = 0;  // the oldest addon API this needs: 1.0 (so it loads on every Kerosene since 0.10.0)
    snprintf(out->id, sizeof out->id, "example.hello");
    snprintf(out->name, sizeof out->name, "Hello");
    snprintf(out->version, sizeof out->version, "1.0");
    return KEROSENE_OK;
}

KEROSENE_EXPORT int32_t KEROSENE_CALL kerosene_addon_init(const KeroseneApiV1* api) {
    if (api->abi_major != KEROSENE_ADDON_ABI_MAJOR) return KEROSENE_UNSUPPORTED_ABI;
    g_api = api;
    const KeroMenu page = api->menu_create(api->context, "Hello");
    api->add_action(api->context, page, "Press Me", "Shows a message.", onPress, nullptr);
    return KEROSENE_OK;
}
}
```

That is a whole addon. `kerosene_addon_info` says who it is (the `id` must be yours alone, for example
`io.github.you.hello`), and `kerosene_addon_init` builds its page: the first page an addon makes is its entry under
**Addons**.

### 2. Build it

Open the **x64 Native Tools Command Prompt for VS** (in the Start menu), go to your folder and run:

    cl /nologo /std:c++17 /O2 /EHsc /MT /LD hello.cpp /Fe:Hello.asi /link /NOLOGO

This makes `Hello.asi`, a 64-bit DLL. `/MT` puts the C runtime inside it, so players don't need to install anything.
Easier still: copy `examples\example-addon\build.bat` into your folder and replace `example_addon` and `ExampleAddon`
in it with your own names (`hello`, `Hello`); then double-clicking it builds your addon. The addon links to nothing from
Kerosene or ViceHook: the header is all it needs. Any compiler that makes a 64-bit Windows DLL works, and so does C.

### 3. Run it

Copy `Hello.asi` next to `Kerosene.asi`, start the game (or press **Insert**), and open **Addons > Hello > Press Me**.
While you work on it, change the code, build, and press **Insert** in game to load the new version.

### 4. Add more

Every call takes `api->context` first (`c` below). Rows take a function Kerosene calls when the row is used, and a
`user` pointer it passes back to that function. Kerosene keeps the value of a switch, number or list itself and calls
your function whenever it changes, so your function only has to react. The functions go at the top of your file:

```cpp
static bool g_glow;
static int g_power = 3, g_mode;
static double g_seconds;

static void onGlow(void*, int32_t on) { g_glow = on != 0; }
static void onPower(void*, int32_t v) { g_power = v; }
static void onMode(void*, int32_t i) { g_mode = i; }
static void showTime(void*, char* out, uint32_t cap) { snprintf(out, cap, "%.0f s", g_seconds); }
static void onTick(void*, double dt) { g_seconds += dt; }        // every frame: quick work only, never WAIT
static void spawnThings(void*) { /* natives and WAIT are fine here */ }
static void onSpawnPress(void*) { g_api->post_job(g_api->context, "Spawning things", spawnThings, nullptr); }
static void onEffectsOff(void*, const KeroEventV1*) { g_glow = false; }
```

and the rows go in `kerosene_addon_init`:

```cpp
void* c = api->context;
const KeroMenu page = api->menu_create(c, "My Addon");

// A switch (starts off).
api->add_toggle(c, page, "Glow", "Makes things glow.", 0, onGlow, nullptr);

// A number from 1 to 10 in steps of 1, shown as "3 x", kept between sessions.
const KeroItem power = api->add_int(c, page, "Power", "How strong.", 3, 1, 10, 1, "%d x", onPower, nullptr);
api->item_set_saved(c, power, 1);

// A list of choices.
static const char* const kModes[] = {"Calm", "Wild"};
api->add_list(c, page, "Mode", "Pick one.", kModes, 2, 0, onMode, nullptr);

// A button whose work has to wait for the game (loading a model, spawning): it runs as a job on Kerosene's worker.
api->add_action(c, page, "Spawn Things", "Spawns things.", onSpawnPress, nullptr);

// A second page, linked from the first, with a heading and a row of live text (keep that function fast: it runs
// every frame while the row is on screen).
const KeroMenu more = api->menu_create(c, "More");
api->add_link(c, page, "More", "Everything else.", more);
api->add_header(c, more, "Status");
api->add_info(c, more, "Running For", "How long the addon has run.", showTime, nullptr);

// A function that runs every frame.
api->register_tick(c, onTick, nullptr);

// Be told when the player uses Settings > Turn Everything Off.
api->subscribe(c, KEROSENE_EVENT_EFFECTS_OFF, onEffectsOff, nullptr);

// Add a car to Kerosene's Vehicle Spawner: it shows under "<your addon's name>: My Cars".
api->add_data(c, KEROSENE_DATA_VEHICLE, "My Cars", "buffalo", 0);
```

To change the game itself, call natives from the ViceHook SDK (`sdk\vicehook\inc\natives.h`, as Chaos Addon does) in
your tick or your jobs. `examples\example-addon\example_addon.cpp` uses nearly every call there is.

### Tips for a good addon

- Pick an `id` that is yours alone, such as `io.github.you.name`, and never change it: it names your data folder and
  your saved values, and two addons with the same id can't both load.
- Set `abi_minor` to the oldest API your addon can't do without: Kerosene refuses an addon built for a newer one than it
  has. Anything newer you use goes behind `KEROSENE_API_HAS(api, field)`, so the addon still loads on an older Kerosene
  and just leaves that part out (the Example Addon says 1.1 and shows its Spawning page only where `spawn_vehicle` is there).
- Keep your state in your own variables, and show a change you make from code with `item_set_*` (those calls don't
  call your function back).
- Quick work goes in the tick, anything that must `WAIT` in a job. Never `WAIT` in a tick or a row's function.
- Put anything that changes the game behind a switch that starts off, and switch it off on
  `KEROSENE_EVENT_EFFECTS_OFF`.
- An overlay you draw yourself should draw nothing while `get_state` says clean recording mode is on.
- Write files only in your own data folder (`get_data_dir`), nowhere else in `mods\Kerosene`.
- Labels, descriptions and list options go through Kerosene's translation lookup like its own: with a language other
  than English, text that is exactly one of Kerosene's own strings ("Status", "Speed") shows translated, anything else
  as you wrote it.
- Don't build Kerosene's own source into an addon: a plugin that contains Kerosene's code is taken for a second copy of
  Kerosene and stopped. To make vehicles, peds or props, use the spawn calls (API 1.2) instead of a copy of its spawner.

## How it works

```
ViceHook loads your .asi        (game start, or Insert)
        |
Kerosene finds it               its module scan: plugins in Kerosene's folder that export kerosene_addon_info
        |                       and kerosene_addon_init (at start, after 5 s and 30 s, then every 2 minutes)
        v
kerosene_addon_info             your id, name, version and API version; checked (API, a valid id nobody else uses)
        |
        v
kerosene_addon_init(api)        you get the table of functions and build your pages; your first page is listed
        |                       under Addons
        v
running                         Kerosene draws your rows and keeps their values; on a change it calls your
        |                       function. Your tick runs every frame, jobs on the worker, events as they happen
        v
kerosene_addon_shutdown         when it's switched off or Kerosene is unloaded; switched on again, init runs again
```

- **Who does what.** Kerosene owns the menu: it draws your pages with its own look and theme, handles keys and the pad,
  and remembers each row's value. Your addon owns its behaviour: Kerosene calls your functions and you do the work.
  Nothing on a page points into your addon's memory, so a page can change while it is open.
- **Where your code runs.** Every function Kerosene calls (`kerosene_addon_info` and `_init`, row functions, the tick,
  events) runs on Kerosene's menu fiber and must return quickly. A job runs on Kerosene's worker fiber, where
  it may `WAIT` for the game. Both are ViceHook script fibers, so natives can be called from either.
- **The guard.** Every call into an addon is guarded. A crash or exception is caught and logged, and the addon keeps
  running; the third one within 30 seconds switches it off and saves it as off, and the player is told. A slow call is
  logged but never stopped.
- **Limits.** Everything an addon can pile up is limited, and the player can change each limit in *Addon Settings >
  Limits*: pending jobs (8; addons together never take the last 8 of the worker's 32 places, which stay Kerosene's),
  rows shown on a page (128), pages (32), event subscriptions (32), events waiting for delivery (64), one notification
  per 400 ms and 40 log lines per 10 s, 2,000 list entries of each kind, and 64 spawned entities alive at once. A call over a limit fails (it returns 0,
  or `KEROSENE_QUEUE_FULL` for jobs) and a line is logged once.
- **Handles.** A page (`KeroMenu`) or row (`KeroItem`) handle is a number that is only valid for your addon, until it
  stops; build everything again in `kerosene_addon_init`. A removed row's handle is never reused.
- **Going away.** Switching an addon off calls its `kerosene_addon_shutdown` and hides its pages; switching it on
  calls `kerosene_addon_init` again (`api->init_reason` is `KEROSENE_INIT_REENABLED`). If its file is unloaded,
  Kerosene notices within a second. Don't call Kerosene from `DllMain`: when you want to stop, call `unregister_addon`.

## Reference

The exact signature and limits of every call are in `include\kerosene_addon.h`.

### Exports

| Export | |
|---|---|
| `kerosene_addon_info` | Required. Fill in a unique `id` (letters, digits, `.`, `_` and `-`), a `name`, a `version`, and the API version you were built for |
| `kerosene_addon_init` | Required. Called on the menu fiber with the API table: build your pages here. Return `KEROSENE_OK`, or anything else to refuse to start |
| `kerosene_addon_shutdown` | Optional. Called before the addon is stopped: undo what it changed in the game |

### Calls

| Call | |
|---|---|
| `menu_create`, `menu_set_visible` | a page of yours; hide or show one (a hidden first page leaves you without an entry under Addons) |
| `add_action`, `add_toggle`, `add_int`, `add_float`, `add_list`, `add_link`, `add_info` | the rows: a button, a switch, numbers, a list of choices, a link to another of your pages, live text |
| `add_header` | a heading on a page (an empty label gives a separator line) |
| `add_text_input`, `item_set_text` | a row that opens a text prompt; your function gets what the player typed |
| `item_set_label`, `item_set_description`, `item_set_badge` | change a row's text, or mark it EXP or N/A |
| `item_set_toggle`, `item_set_int`, `item_set_float`, `item_set_list` | change a row's value from code (your function isn't called) |
| `item_set_visible`, `item_remove` | hide or remove a row |
| `menu_clear` | removes every row of a page at once: rebuild a list that changes (nearby peds, say) with it. Old row handles stop working |
| `item_set_saved` | keeps a row's value between sessions (see below) |
| `register_tick` | a function that runs every frame (one per addon; null removes it) |
| `post_job` | runs a function on the worker fiber, where it may `WAIT` |
| `subscribe`, `unsubscribe` | events (see below) |
| `get_state` | flags: `KEROSENE_STATE_MENU_OPEN`, `KEROSENE_STATE_CLEAN_MODE`, `KEROSENE_STATE_HIDDEN_FROM_CAPTURE` |
| `get_data_dir` | your own folder, `mods\Kerosene\addons\<id>\`, made if missing: keep your files there |
| `add_data`, `add_location` | add a vehicle, ped, scenario or location to Kerosene's lists (see below) |
| `notify`, `log` | a corner message; a line in `ViceHook.log`, tagged with your id |
| `spawn_vehicle`, `spawn_ped`, `spawn_object` | (1.2) make a vehicle, ped or prop through Kerosene's own spawner, from inside one of your jobs (see below) |
| `delete_spawned` | (1.2) delete something your spawn calls made, from anywhere |
| `model_key`, `model_kind` | (1.2) a model name's 64-bit key; whether a key is a vehicle, ped or object model |
| `get_player_position` | (1.2) where the ped you control stands, and its heading |
| `unregister_addon` | stop being called, now |

A number's `fmt` is one printf conversion (`%d` or `%i`; for a float `%f`, `%g` or `%e`) with flags, a width and a
precision of up to two digits each, and any text or `%%` around it: `"%d s"`, `"%d%%"`, `"x%.1f"`. Anything else shows
as `%d` / `%.2f`. Text is cut at fixed lengths: ids 64 characters, labels and list options 96, descriptions 512, typed
text 128; a list has at most 128 options. A page takes 4,096 rows between two `menu_clear` calls, removed ones included.

### Saved values

Call `item_set_saved(ctx, item, 1)` right after creating a switch, number, list or text row and Kerosene keeps its
value in `values.ini` in your data folder. Next session the saved value replaces the one you created the row with, and
your function is called with it on the next frame (not inside `kerosene_addon_init`). Rows are saved under
"page title/label", so give saved rows labels that are unique on their page and don't rename them. The player can turn
this off with *Addon Settings > Save Addon Values*; then every row starts from your own default.

### Vehicles, peds, scenarios, locations and themes

An addon can add models to the spawner and the model changer, scenarios to the NPC Inspector, places to Locations and
themes to *Settings > Appearance > Accent Color*, in two ways: files in its data folder (`mods\Kerosene\addons\<id>\`), or
`add_data` and `add_location` calls. The files use the same formats as Kerosene's own:

- `vehicles.txt` and `peds.txt`: `category|model name` or `category|model name|0xKEY`
- `scenarios.txt`: `Label|0xHASH` or `Label|scenario_name`
- `locations.txt`: `id|x|y|z|region|district|category|flags|name|area` (the format of Kerosene's own `locations.txt`).
  Ids are prefixed with your addon id, so they can't clash; `add_location` does the same from code.
- `themes\*.ini`: theme files as described in `themes\README.txt`, with their images next to them. They appear in
  *Settings > Appearance > Accent Color* as *`<addon name>: <theme name>`*; up to 50 per addon.

Models and places appear under the category *`<addon name>: <category>`* (*Other* when there is none), so they never
mix with Kerosene's own or replace them. Kerosene checks every added model like its own and hides the ones the game
rejects. A 4th column (a vehicle setup) is ignored in addon files. Everything an addon added goes away when it is
switched off or stops. At most 2,000 of each kind per addon (*Addon Settings > Limits > Max Data Entries*).

### Spawning vehicles, peds and props (API 1.2)

Kerosene 0.12.1 and later make vehicles, peds and props for an addon with its own spawner, the one its Vehicle Spawner,
Ped Spawner and Spawn by Hash use, so an addon doesn't need a copy of it (which Kerosene would stop as a second copy of
itself). Check `KEROSENE_API_HAS(api, spawn_vehicle)` first.

```cpp
static uint64_t g_car[2];  // the entity reference a spawn call hands back

static void spawnCar(void*) {  // a job: the spawn calls wait for the game
    void* c = g_api->context;
    float at[4];  // x, y, z and heading (radians)
    if (g_api->get_player_position(c, at) != KEROSENE_OK) return;
    const float x = at[0] - sinf(at[3]) * 7.f, y = at[1] + cosf(at[3]) * 7.f;  // 7 m ahead
    if (g_api->spawn_vehicle(c, g_api->model_key(c, "buffalo"), x, y, at[2], at[3], g_car) != KEROSENE_OK)
        g_api->notify(c, "Couldn't spawn it");
}
static void onSpawnCar(void*) { g_api->post_job(g_api->context, "Spawning a car", spawnCar, nullptr); }
static void onDeleteCar(void*) { g_api->delete_spawned(g_api->context, g_car); }  // no job needed
```

- **Only from a job.** `spawn_vehicle`, `spawn_ped` and `spawn_object` wait for the game, so they work only from inside a
  job you posted with `post_job`. Called from a tick, a row's function or an event they return `KEROSENE_NOT_IN_JOB` and
  do nothing. Each returns once the entity exists, or with `KEROSENE_ERROR` if the game wouldn't make it.
- **What you pass:** the model's 64-bit key (`model_key("buffalo")` gives it for a name; a name Kerosene's lists don't
  have is hashed the way the game hashes model names), a position in game coordinates and a heading in radians, GTA VI's
  unit: facing heading `h`, ahead is `(-sin h, cos h)`. A ped or prop is placed exactly where you say (find the ground
  yourself if you need to), and faces the heading. A key that isn't a model of that kind is refused with
  `KEROSENE_BAD_ARG` (see the log for why); `model_kind` tells you a key's kind first.
- **What you get:** the game's 16-byte entity reference in `out_handle` (`{a, b}`, the same as in
  `KeroEntitySpawnedV1`), zeroed when the call fails. Pass it to the game's natives if you build with the ViceHook SDK.
- **It's yours:** the entity is a mission entity, so the game doesn't despawn it. Kerosene's World > Clear Area removes
  it like Kerosene's own spawns, and `delete_spawned` deletes it (from anywhere, no job needed; only entities your own
  spawn calls made). Kerosene doesn't delete them when your addon stops.
- **Limit:** 64 of one addon's spawns alive at once (*Addon Settings > Limits > Max Spawned Entities*); deleted ones stop
  counting. Above it a spawn call returns `KEROSENE_LIMIT`. They keep counting when your addon is switched off and on.
- **Events:** other addons get `KEROSENE_EVENT_ENTITY_SPAWNED` for your vehicles and peds; your own addon isn't told (it
  has the handle, and a spawn can't set off another). There is no event for props.

### Events

An addon can be told when something happens, instead of checking every frame. `subscribe(ctx, type, fn, user)`
returns a handle (0 on failure), `unsubscribe(ctx, handle)` drops it.

| Event | Data |
|---|---|
| `KEROSENE_EVENT_MENU_OPENED`, `_MENU_CLOSED` | none |
| `KEROSENE_EVENT_ENTITY_SPAWNED` | `KeroEntitySpawnedV1`: kind (ped or vehicle), model key, entity reference. Only for peds and vehicles Kerosene creates, other addons' spawn calls included (not your own; not the ped made for the player's own body on a model change: that is `PLAYER_MODEL_CHANGED`; never for props) |
| `KEROSENE_EVENT_PLAYER_MODEL_CHANGED` | `KeroModelChangedV1`: old and new model key (the model changer, and going back) |
| `KEROSENE_EVENT_EFFECTS_OFF` | none: *Turn Everything Off* was used; switch off what your addon applies |
| `KEROSENE_EVENT_DATA_RELOADED` | none: *Reload Data Files* finished |
| `KEROSENE_EVENT_TELEPORTED` | `KeroTeleportedV1`: where the player was put (x, y, z) and whether it is water |
| `KEROSENE_EVENT_CLEAN_MODE_CHANGED` | `KeroCleanModeV1`: clean recording mode switched on or off |

Events are only news: an addon can't cancel or change what happened. They arrive on the menu fiber after the action
that caused them, in the order of the Addons page. The data is valid during the call only, so copy what you need; an
entity may stop existing later. A crash in an event function counts like any other.

### World API (ABI 1.3 in this fork)

A small, generic set of game-world calls for addons that need peds, vehicles, sides and blips. These fields follow
upstream's seven official 1.2 fields (`spawn_vehicle`, `spawn_ped`, `spawn_object`, `delete_spawned`, `model_key`,
`model_kind`, `get_player_position`) in the API table, so a stock 1.2 addon keeps working unchanged on this fork
(ABI minor 3); this fork's `spawn_ped` placement form is `spawn_ped_placed` below. Every call takes
`ctx` first and returns `KEROSENE_OK` or one of the error codes; reads return the value (a count, level or hash)
instead. Feature-detect each one with `KEROSENE_API_HAS(api, name)` so the same binary still loads on an older
Kerosene.

| Call | Fiber | |
|---|---|---|
| `player_pos`, `wanted_get`, `wanted_clear` | UI | where the player is; the wanted level; clear it |
| `peds_near(pos, radius, out, cap)` | UI | peds near a point (an all-zero `pos` means the player), nearest first |
| `ped_info(ped, &info)` | UI | alive, health, position, human/animal, vehicle, side, home side, category, flags |
| `side_create(name)` | UI | a relationship group (side) hash of your own |
| `side_relation(a, b, level)` | UI | set how two of *your* sides feel (0 Companion .. 5 Hate) |
| `player_side_relation(side, level)` | UI | set how one of your sides and the player feel about each other, both ways |
| `ped_set_side`, `ped_get_side` | UI | put a ped on one of your sides; read any ped's side |
| `ped_accuracy(ped, accuracy)` | UI | accuracy 0-100 for one of your peds |
| `ped_fight`, `ped_go_to`, `ped_combat_style` | UI | fight a target, walk to a point, combat preset (0 stand, 1 chase, 2 cover hold, 3 cover advance) |
| `ped_arm_set(ped, set)` | UI | give one of Kerosene's weapon sets (`giveWeaponSet` index) |
| `spawn_vehicle_crew`, `despawn` | worker | make and remove your own vehicles: call from `post_job` (peds: `spawn_ped_placed` below; upstream's simple `spawn_ped` is in the 1.2 table above) |
| `find_spawn_point`, `spawn_ped_placed` | worker | place a ped or vehicle on pavement/road instead of mid-street or a roof |
| `vehicle_drive_to`, `ped_leave_vehicle` | UI | drive to a point; get out |
| `blip_attach`, `blip_remove` | UI | a blip on an entity; remove it |
| `blip_colour(blip, colour)` | UI | override the colour of one of your blips (`blip_colour_red`, a hash) |
| `find_road_spawn(query, &pos, &heading)` | worker | a road node near the query centre, between `min_radius` and `max_radius`, obeying `OUT_OF_SIGHT` |
| `road_node_toward(from, toward, min_d, max_d, &pos, &heading)` | worker | a road node `min_d..max_d` from `from` in the direction of `toward`; nearest node as fallback. `heading` may be `NULL` |
| `vehicle_prepare(vehicle)` | UI | your vehicle: unfreeze and switch the engine on (it does not wait; wait 600 ms before driving) |
| `vehicle_drive_to_ex(vehicle, at, speed, style, stop_range)` | UI | your vehicle: drive to `at` with a `KEROSENE_DRIVE_*` style and stop range |
| `vehicle_wander(vehicle, speed, style)` | UI | your vehicle: wander |
| `vehicle_info(vehicle, &info)` | UI | read-only on **any** vehicle: `KeroVehicleInfoV1` (exists, pos, heading, speed, health, driver, occupants, frozen, drive task status) |
| `vehicle_unload(vehicle, flags)` | UI | your vehicle: order every occupant out; returns the number ordered out |
| `ped_give_weapon(ped, hash, ammo, equip)` | worker | your ped (also one you spawned with `spawn_ped`): give a weapon item (32-bit joaat hash); `equip` also selects it. Waits, so post it |
| `spawn_air_crew(model, at, heading, crew, category, &vehicle, &peds, cap)` | worker | an aircraft 30 m or more above the ground with crew seated at once |
| `air_task(vehicle, mode, at, target, speed, radius, altitude)` | UI | your aircraft's pilot: `KEROSENE_AIR_GOTO`, `_CIRCLE`, `_CHASE`, `_LAND` |
| `ped_rappel(ped)` | UI | your ped in one of your helicopters: `TASK_RAPPEL_FROM_HELI` |
| `entity_height_above_ground(entity)` | UI | `GET_ENTITY_HEIGHT_ABOVE_GROUND` for any ped or vehicle; -1 when unavailable |
| `ped_adopt(ped, flags)` | UI | adopt an existing ambient ped; `KEROSENE_ADOPT_MISSION` makes it a mission entity while you hold it |
| `ped_release(ped)` | UI | give an adopted ped back: its group and tasks restored, never deleted |
| `ped_ammo_get(ped, weapon, &total)` | UI | estimated rounds your tracked ped has left for `weapon` (0 = the weapon in hand), worker too; `KEROSENE_UNSUPPORTED` if not tracked |
| `ped_ammo_set(ped, weapon, total, flags)` | worker | track your ped with `total` rounds for `weapon` (0 = in hand), replacing any earlier entry for it: `KEROSENE_AMMO_FINITE` counts them down, `KEROSENE_AMMO_STRIP_WHEN_EMPTY` removes the gun at 0; without FINITE the ped is untracked, no weapon needed (64 tracked peds per addon) |

`spawn_ped` takes a model key, or `1..KEROSENE_CATEGORY_ANIMAL` to use a default model for that category.
`spawn_vehicle_crew` makes a vehicle and puts crew in its seats; its `category` picks the crew model. Handles are
opaque 16-byte entity references (`KeroHandle`): compare and pass them back, never store them across a reload.

Everything an addon creates is owned by it and is capped at **48 peds, 12 vehicles, 16 sides and 64 blips**. Over a
cap the call returns `KEROSENE_LIMIT`. Owned peds, vehicles (occupants first), sides and blips are removed when the
addon stops, is faulted off, or reloads. Spawns made outside a `post_job` worker return `KEROSENE_WRONG_FIBER`.

**Vehicle commands.** `vehicle_drive_to_ex` and `vehicle_wander` need a driver in seat -1; they issue the task and
return at once (`KEROSENE_BAD_HANDLE` when the vehicle is not yours, `KEROSENE_BAD_ARG` for a speed of 0 or less).
`vehicle_prepare` unfreezes and starts the engine; give it about 600 ms before the drive order. The styles are
`KEROSENE_DRIVE_NORMAL` (786603), `KEROSENE_DRIVE_RUSH` (1074528293) and `KEROSENE_DRIVE_AVOID` (6).
`vehicle_unload` returns the number of occupants ordered out, **0 or more**; on an error it returns the
`KEROSENE_*` code **negated**, so test for a negative value. `vehicle_info` sets `info.size = sizeof(KeroVehicleInfoV1)`
before the call and works on any vehicle, not only yours. `spawn_vehicle_crew` keeps its signature and return value
(crew made), but now loads the model (5 s), waits up to 1 s for collision at the spot, snaps to the ground, calls
`SET_VEHICLE_ON_GROUND_PROPERLY` and makes the vehicle a mission entity; if the vehicle itself fails it returns
`KEROSENE_ERROR` and `out_vehicle` is 0.

**Air.** `spawn_air_crew` takes a helicopter or plane model (a non-aircraft model is `KEROSENE_BAD_ARG`)
and spawns it `at.z` metres above the ground, never below 30 m. It skips the collision wait, ground snap and
`SET_VEHICLE_ON_GROUND_PROPERLY`: the aircraft is a mission entity, its engine is switched on at once, and a plane gets
about 40 m/s of forward velocity so it does not stall. Crew is seated directly with `SET_PED_INTO_VEHICLE` (seat -1,
then 0, 1, ...). The usual vehicle and ped caps and ownership apply; the return value is the crew made.
`air_task` needs a pilot in seat -1 and picks the task by model: helicopters use `TASK_HELI_MISSION` (goto 4, circle 9,
land 20) or `TASK_HELI_CHASE` for `_CHASE` with `altitude` as the height offset; planes use `TASK_PLANE_MISSION`
(goto 4, circle 9, attack 6 for `_CHASE`). `radius` is the circle radius (0 means 60 m) and `altitude` is the
minimum/maximum cruise height (chase: the offset). `_LAND` is a helicopter only (`KEROSENE_ERROR` otherwise). The
mission ids are GTA V's, as in `src\autodrive.cpp`; this build has no blades-full-speed native, so the game's pilot AI
spins the rotor. `ped_rappel` tasks one of your peds in one of your helicopters to `TASK_RAPPEL_FROM_HELI(ped, 10.0)`.
`ped_give_weapon` uses the inventory item give (`VI_GIVE_ITEM_TO_PED_ASYNC`), which waits, and returns `KEROSENE_ERROR`
unless `HAS_PED_GOT_WEAPON` is true afterwards. It also works on a ped the addon spawned with `spawn_ped` (not only
on the World API `world.peds` / adopted peds), as long as that ped is alive and yours. These five calls append to the end of the table; `KEROSENE_API_HAS`
finds them and the minor stays 3 in this fork.

**Ped ammo (emulated).** `ped_ammo_get` and `ped_ammo_set` (appended after `ped_release`) are the finite-ammo pair
for an owned ped (World API, adopted, or one spawned with `spawn_ped`). No native on game build 1.0.2.1 reads or sets
a ped's rounds: the read (`GET_PED_AMMO_BY_TYPE`) is recorded stale, the empty-all native does nothing, the set-by-type
native ignores lower values, and `SET_AMMO_IN_CLIP` crashes the game (issue #115). So Kerosene counts the rounds
itself, and the number is an **estimate**: after `ped_ammo_set(..., KEROSENE_AMMO_FINITE)` puts the ped "on the books"
with `total` rounds for one weapon hash (0 = the gun in hand at set time, or the first gun it draws), Kerosene polls
that ped every ~0.1 s, reads two guarded things (IS_PED_SHOOTING and the weapon in hand), and takes off one round per
shot edge plus a typical fire rate while the ped keeps shooting (handgun 3/s, SMG/rifle/MG 8/s, shotgun 1.2/s, sniper
0.7/s, launcher one per shot, anything else 4/s). `ped_ammo_get` returns that estimate while the ped/weapon is tracked
and `KEROSENE_UNSUPPORTED` (new return code 10) when it is not. The ped also gets `SET_PED_INFINITE_AMMO_CLIP FALSE`
(a ped's normal setting). With `KEROSENE_AMMO_STRIP_WHEN_EMPTY` (flag 2) the ped's carry class for that gun is removed
once the estimate reaches 0, so it falls back to its other guns, melee or unarmed; without the flag the count just
sits at 0. The tracker keeps one entry per ped: a new `ped_ammo_set` for the same ped replaces its earlier entry,
whatever gun that counted. A spent entry (0 rounds, stripped) is not refilled by a set for that same gun: to resupply
it, call `ped_ammo_set` without `KEROSENE_AMMO_FINITE` (which just untracks the ped and is worker-fiber only like the
rest, `KEROSENE_WRONG_FIBER` from the UI fiber; a weapon is not needed for it, so an unarmed or empty-handed ped can
be untracked too — it always answers `KEROSENE_OK` once the handle and arguments check out), give the gun again with
`ped_give_weapon`, then set again with `KEROSENE_AMMO_FINITE`. At most 64 tracked peds per addon (`KEROSENE_LIMIT` beyond that, nothing changed). An entry
goes when its ped dies or disappears, when the ped is no longer the addon's (checked on the poll), when the addon's
world is cleaned up or it retires, and when an adopted ped is released. The core menu's **Riot Mode > Riot: Finite
Ammo** option uses the same tracker: each rioter's gun gets a fixed budget of 90 estimated rounds with strip when
empty, a rioter whose gun was stripped is not given a fresh budget for that same gun, and the rioters are untracked
when the option is switched off or the riot stops.

**Placement.** `find_spawn_point` samples rings around `query->centre` (a zero centre means the player) and asks the
game where it is safe to stand: it requests collision once for the whole ring and waits at most two frames per
candidate, then uses `GET_SAFE_COORD_FOR_PED` for foot or a vehicle node for road mode. A candidate whose ground Z
already answers is accepted without waiting. The sample count grows with the ring: 12 at the old 80 m cap, up to 40
at the new **300 m** radius cap (`max_radius` is clamped to 300 m). Collision waits share a **0.8 s per-call budget**
(1 s for road spawns); when it runs out the search stops and falls back to a ring point at a rotated angle rather than
the centre, so a burst of spawns does not stack. Flags reject points in the road (`AVOID_ROAD`), more than 6 m above
or below the player or in a different interior (`AVOID_ROOF`), in the player's view (`OUT_OF_SIGHT`), or without
something to hide behind within 3 m (`NEAR_COVER`, hard). `PREFER_COVER` (32, soft, foot only) instead scores up to six
valid candidates: a candidate is covered when a chest-height (~1.0 m) line-of-sight probe toward `cover_from` hits
something 0.5-4 m away, with partial credit when a second crouch-height (~0.5 m) probe hits within 4 m. The best covered
candidate wins (`pavement+cover` in the log, with its cover distance and probes used); with none covered, `PREFER_COVER`
returns the best normal candidate (`pavement (open)`) and never fails the query, while `NEAR_COVER` alone keeps its hard
rejection. Placement probes have their own budget of twelve per query (six candidates, chest plus crouch), separate
from the climb LOS throttle, are SEH-guarded, and share the session fault kill switch. Each addon keeps running covered
and open result counters.

`KeroSpawnQuery` appends four optional fields for spreading spawns and aiming cover; an older, shorter struct still
works and gets the defaults, each field only read when its struct size covers it. `seed` (0 = Kerosene rotates a
per-addon counter) rotates the golden-angle start and radius fraction so identical queries do not try the same point or
road node first. `min_separation` (0 = 2 m) rejects a point close to one of the addon's last 64 results; `avoid_player`
(0 = 5 m) rejects a point close to the player. Both rejections count as `near` in the log. `cover_from` is the point
cover should face (for example the enemy area); a zero vector uses the `enemy` handle position when set, otherwise the
player. The log line names the method, the final `x y z`, the distance from the centre and from
the player, elapsed time, cover distance/probes and rejection counts, up to four lines a second. `spawn_ped_placed` is
`spawn_ped` with a query; `KEROSENE_SPAWN_USE_PLACEMENT` makes it find a point first, otherwise it spawns at
`query->centre`. When the search falls back to its ring point, `spawn_ped_placed` adds a random 0.5-1.5 m nudge (still
checked against the remembered points and the player) before creating the ped.

**Cover presets.** `KEROSENE_COMBAT_COVER_HOLD` (2) turns on cover use, sets Defensive movement and a 10 m sphere
defensive area around the ped; `KEROSENE_COMBAT_COVER_ADVANCE` (3) turns on cover use and WillAdvance. Neither sets
AlwaysFight or Stationary. Cover use and AlwaysFight go through the build's own behaviour-flag table
(`engine::combat::Flag::UseCover` -> 102 on build 1794606036, read from the executable and verified in game), as do the
rest of the preset's flags; the sphere defensive area native is only signature-checked on this game build. The old extra
`SET_PED_COMBAT_ATTRIBUTES(ped, 0)` used GTA V's `CanUseCover` id from a guide, which is not this game's id, and is gone.

**Sides are the safety rule.** `side_relation` only accepts two sides returned by your own `side_create`. A game-owned
group (`CIVMALE`, `COP`, a gang …) is refused with `KEROSENE_BAD_ARG`: those groups are shared by the whole game, and
changing them was suspected of a field crash. Give your peds a side of your own instead.

`player_side_relation` follows the same rule for the player: `side` must be one of yours, and only your side and the
player's relationship group are written (both directions, so fights and help are mutual). `KEROSENE_BAD_ARG` when the
side is not yours or the level is outside 0-5, `KEROSENE_BAD_HANDLE` when there is no player. When the side is removed
(including when the addon stops or reloads) its relation to the player is set back to `KEROSENE_REL_NEUTRAL` (3).

### Adopting ambient peds

`ped_adopt` takes a ped that already exists in the world — traffic, a pedestrian, a gang member — and makes it one
of yours for the World API. It accepts only a ped that exists, is alive, is not the player, is not in the player's
group or a bodyguard, and is not owned by any addon: otherwise it returns `KEROSENE_BAD_HANDLE` (gone, dead, the
player, another addon's) or `KEROSENE_BAD_ARG` (the player's group, a bodyguard). It records the ped's relationship
group and mission state, and `KEROSENE_ADOPT_MISSION` (1) makes it a mission entity so the game does not stream it
out. An adopted ped joins your owned list, so `ped_accuracy`, `ped_set_side`, `ped_fight` and the other owned-ped
calls work on it, and it counts toward the 48-ped cap (`KEROSENE_LIMIT` when full). `despawn` refuses it
(`KEROSENE_BAD_ARG`): use `ped_release`, which restores the original group, clears its tasks, lets go of the mission
flag if you set it, and drops it from your list. A ped that died meanwhile is simply dropped.

Kerosene never deletes an adopted ped. When your addon stops, faults off or reloads, `ped_adopt`ed peds are
released — before your sides are removed — and go back to the world as they were.

### Transport and places

The transport calls append after `entity_height_above_ground`; the World API ABI in this fork is 1.3 (minor 3). As before, an addon finds
them with `KEROSENE_API_HAS` and an older, shorter API table still works. Worker-only calls return
`KEROSENE_WRONG_FIBER` when called from the UI fiber.

- `spawn_boat_crew` mirrors `spawn_vehicle_crew` for boats: it preloads the model, checks `IS_THIS_MODEL_A_BOAT`
  (`KEROSENE_BAD_ARG` otherwise), creates the boat at `at` with `z = water surface + 0.3` (`at.z + 0.3` on dry land),
  marks it a mission entity and switches the engine on, but never ground-snaps it. Crew go straight into the seats.
  It returns the crew made, or `KEROSENE_ERROR` with `*out_vehicle = 0`.
- `find_water_spawn` takes the same `KeroSpawnQuery` as the other finders (seed, `min_separation`, `avoid_player`,
  `OUT_OF_SIGHT`) and walks a golden-angle ring around `centre`; a point qualifies when `GET_WATER_HEIGHT` is more
  than 1.5 m above the ground there, and `out_pos.z` is the water surface. `KEROSENE_ERROR` when the ring has no water.
- `find_shore` looks for land within 6 m of water, nearest to `toward` and within `max_d` of `from`, and returns the
  landing point plus the approach point on the water.
- `boat_drive_to` only accepts your own boat. `beach != 0` sets `SET_BOAT_IGNORE_LAND_PROBES` and
  `SET_BOAT_DISABLE_AVOIDANCE` so the boat can run aground; otherwise it drives normally. `boat_anchor` sets
  `SET_BOAT_ANCHOR`.
- `KEROSENE_AIR_LAND_RUNWAY` (4) lets a plane land on a runway through `TASK_PLANE_MISSION` with mission 20;
  `KEROSENE_AIR_LAND` (3) stays the helicopter case. A runway point can come from `places_near` (airport entries carry
  the runway heading when the data has one, else 0).
- `ped_parachute` makes one of your peds leave the vehicle it is seated in, then runs `TASK_PARACHUTE` with
  `FORCE_PED_TO_OPEN_PARACHUTE`. If the build has a parachute inventory item, it is given first.
  `ped_parachute_state` reports `GET_PED_PARACHUTE_STATE`: -1 none, 0 free fall, 1 deploying, 2 gliding, 3 landing.
- `places_near(kind, from, max_d, out, cap)` returns known airports (0), marinas (1), helipads (2) and train stations
  (3) within `max_d`, nearest first. Places come from `data\mapmarkers.txt` and `data\locations.txt`, loaded once and
  cached. `KeroPlace` has `size`, `kind`, `pos`, `heading` and a 48-byte `name`. Ground Z is filled on the worker;
  on the UI fiber it is 0.
- **Trains are disabled in this build.** `spawn_train_crew` and `train_speed` stay in the API table for ABI
  compatibility but now return `KEROSENE_ERROR` (there is no `UNSUPPORTED` code). This build has no
  `CREATE_MISSION_TRAIN` wrapper or hash, and calling `SET_MISSION_TRAIN_COORDS` on a vehicle made by
  `game::createVehicle` faults a game native that can break the script thread even when the exception is caught.
  Neither call invokes a train native; `spawn_train_crew` sets `*out_train` to none and logs the reason.

### Settings in settings.ini

Everything in *Addon Settings* is saved in `Kerosene\settings.ini`: `addons_enabled`, `addon_save_values`,
`addon_fault_limit` (1-10), `addon_fault_window` (5-120 s), `addon_slow_ms` (0-50, 0 is off), `addon_job_cap`,
`addon_max_items`, `addon_max_pages`, `addon_max_subscriptions`, `addon_max_events`, `addon_notify_ms`,
`addon_log_lines`, `addon_max_data`, `addon_max_spawns` (1-512), and `addon_disabled=id,id` (the addons you switched off). Values outside the
allowed range are brought back into it when the file is read.
