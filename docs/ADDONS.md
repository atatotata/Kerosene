# Kerosene addons

> **Addon API 1.3**, in Kerosene 0.13.5 and later, is the current one. New in 1.3:
> [the Workshop](#the-workshop-api-13), [drawing on the screen](#drawing-on-the-screen-hud-widgets-api-13),
> [hotkeys and input](#hotkeys-and-input-api-13), [the game's events and named events](#events) between addons,
> ViceHook plugins and Lua mods, and [services and dependencies](#services-and-dependencies-api-13): addons that offer
> functions to others and need each other. [What each version added](#api-versions).

An **addon** adds its own pages and options to Kerosene's menu. It's a separate `.asi` file, made by you or someone
else, that sits next to `Kerosene.asi`; its pages show under **Addons** on the main menu (above Settings, once an addon
is loaded), beside Kerosene's own. Addons work in Kerosene 0.10.0 and later: an addon asks for the oldest API it needs,
and every newer Kerosene runs it. The addon API, its examples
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

The easiest way: **Main Menu > Workshop > Addons** installs, updates and removes the addons on
[kerosene.gg/workshop](https://kerosene.gg/workshop/) for you; only releases the Kerosene team checked and that scanned
clean are listed there ([WORKSHOP.md](WORKSHOP.md)). By hand:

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

Some addons need another addon to work (a library, or the addon they add to). The Workshop installs what's needed
along with them; by hand, install that one too: the addon's own page says which, and until it's there the addon waits
(*Addon Settings* says what for). To remove an addon, delete its `.asi`. Whatever it saved is in `mods\Kerosene\addons\<its id>\`: delete that folder too
to forget its settings. Updating Kerosene (with `install.bat` or by hand) leaves your addons and their folders alone.

### Addon Settings

**Settings > Advanced > Addon Settings** has everything about addons. Your choices are saved in `Kerosene\settings.ini`.

| Row | What it does |
|---|---|
| **Addons Enabled** | Master switch. Off: every addon is stopped, and none is started |
| **Save Addon Values** | Lets addons remember their settings between sessions (in their folder under `mods\Kerosene\addons`). Off: every addon starts from its own defaults |
| **Rescan Addons** | Looks for new addons now (Kerosene also looks at start, after 5 and 30 seconds, then every 2 minutes) |
| **Limits** | How much one addon may use: jobs, items, pages, events, notifications, log lines, list entries, spawned entities, HUD widgets, pictures, hotkeys, services |
| **Fault Limit**, **Fault Window** | How many crashes, in how many seconds, switch an addon off (3 in 30 s) |
| **Slow Callback Warning** | Writes a line to `ViceHook.log` when an addon takes longer than this (5 ms). Jobs aren't timed: they may wait for the game |
| one row per addon | Switches it on or off. **Status** below it says *Active*, *Off*, *Waiting* (something it needs isn't running), *Faulted* (switched off after crashing), *Failed* (it refused to start) or *Gone* (its file was unloaded). **Waiting** says what it waits for (*Needs Wallet, which is switched off*), and **Get ...** opens the Workshop page of an addon it needs that you don't have. **Requires** lists what it needs and what's here; **Services**, what it offers other addons and how often each was called; **Last error**, what went wrong |

An addon you switch off stays off, even after a restart, until you switch it on again. Switching it on starts it
fresh. Switching off an addon that others need stops those first (you're told which), and switching it on brings
them back too. *Settings > Turn Everything Off* tells addons to switch their effects off too.

An addon's on-screen widgets are placed in **Settings > HUD Widgets**, and its hotkeys are in **Settings > Hotkeys >
Addon Hotkeys**: press a row, then the key you want (Ctrl, Alt or Shift too) or hold one pad button and press another;
Esc leaves it with none, Right puts the addon's own back. A key or pad combo is never shared: Kerosene refuses one that's
already Kerosene's, a Key Binding's or another addon's, and says whose it is.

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
| `the limit for ... is reached` | It asked for more than *Addon Settings > Limits* allows (that call failed; the addon keeps running) |
| `hotkey ... starts with no key` | Its default key was already taken (by Kerosene, ViceHook, the emulator, a Key Binding or another addon) or can't be a hotkey: give it one in *Settings > Hotkeys > Addon Hotkeys* |
| `requires: ...` | The addons it needs (`KEROSENE_ADDON_REQUIRES`): they start first |
| `waiting. Needs ...` | It waits for another addon: not installed, switched off, too old, or waiting itself. It starts by itself once that's there; *Addon Settings* has a row to get it from the Workshop |
| `stopped, as ... is switched off` | An addon it needs stopped, so it did too; it starts again when that one's back |
| `call ...: no running addon offers it` | It called a service nobody offers (said once): an addon it uses is missing or off |
| `asked for mission events` | It listens for story missions: while it does, ViceHook looks for them every few seconds, which can show as a short hitch (the next line, `the mission check took ... ms`, says how long) |

## Try the examples

The Kerosene source has three example addons in `examples\`, and a test addon. Each folder has a `build.bat`: double-click it and it builds
The Kerosene source has three example addons in `examples\`. Each folder has a `build.bat`: double-click it and it builds
the `.asi` next to it. You need the same as for building Kerosene: Visual Studio 2022 or newer (Community is free) or
the Build Tools, with the **Desktop development with C++** workload. Then install the `.asi` as above.

- **Example Addon** (`examples\example-addon`, builds `ExampleAddon.asi`): one of each kind of row, a counter that
  runs every frame, settings that are kept between sessions (change *Speed*, wait a moment, press **Insert**: it's still there),
  an **Events** page that lists what Kerosene tells it (spawn a car or teleport, then look), a car added to the
  Vehicle Spawner (*Example Addon: Examples > buffalo*), a **Spawning** page (Kerosene 0.12.1 and later) that spawns a
  car, a ped and a prop in front of you and deletes them again, its counter on the screen as a HUD widget (Kerosene 0.13.5
  and later: *Settings > HUD Widgets* places it), two hotkeys (**Ctrl+K** or **LB + Y** pauses the counter; *Reset the
  Counter* waits for you to give it a key, in *Settings > Hotkeys > Addon Hotkeys* or on its own page), *Type a Name on
  Screen*, a typing box in the widget that keeps the keyboard from the game until Enter or Esc, and **More > Crash This Addon**, which crashes it on purpose:
  the third crash within 30 seconds switches it off, and *Addon Settings* shows the error and switches it back on.
- **Chaos Addon** (`examples\chaos-addon`, builds `ChaosAddon.asi`): while **Chaos Mod** is on, a random effect hits
  you every 30 seconds (low or zero gravity, slow motion or fast forward, a launch into the air, an explosion ahead,
  midnight or noon, invisibility, a full heal or low health); most last a short while and undo themselves. A bar at
  the top of the screen counts down to the next one. You can pick which effects are in, change the timing, or fire one
  by hand. *Turn Everything Off* stops it. Meant for offline story mode. It's the example of an addon that changes the
  game itself, so it builds against the ViceHook SDK that ships with Kerosene in `sdk\vicehook`.
- **API Test** (`examples\api-test-addon`, builds `APITest.asi` and `APITestPartner.asi`; Kerosene 0.13.5 and later):
  not an example to copy, but a test of addon API 1.3 to its limits. Install both, then *Addons > API Test > Run All
  Automatic Tests*: in a few seconds it checks every call with good and bad arguments, each limit, JSON, named events
  between the two addons (in order, never twice, a flood counted at the other end) and a widget's drawing, and writes
  every result to `Kerosene\addons\kerosene.apitest\results.txt` (failures are listed on its *Failures* page). Its other
  pages are for what only you can do: *Game Events* ticks off each event as it arrives (die, get into a car, get a
  wanted level...), *Drawing* has widgets with every drawing call, markers in the world and one you click, *Hotkeys and
  Input* shows keys, typing, the pad and the mouse live and keeps them from the game on request, *Named Events* lists
  what other addons, plugins and Lua mods send, and *Stress* draws up to 20,000 shapes a frame, floods events and churns
  hotkeys, widgets and pictures while showing the frame time. Its partner is a small library too, so it tests
  services and dependencies with it (calls, faults, an interface, services coming and going), and its *Services* page
  is for switching the partner off and on. `examples\api-test-addon\README.md` has the checklist.
- **Wallet and Bounties** (`examples\library-addon`, builds `Wallet.asi` and `Bounties.asi`; Kerosene 0.13.5 and
  later): the example of addons building on each other. Wallet is a library: it keeps your cash and offers it to every
  addon as services, an event and an interface, with a header (`wallet.h`) for the addons that use it. Bounties needs
  Wallet (`KEROSENE_ADDON_REQUIRES`): lose the police and it pays you through Wallet, *Buy a Snack* spends. Switch
  Wallet off and Bounties stops with it; take `Wallet.asi` out and Bounties waits and says why.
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
static void onDied(void*, const KeroEventV1*) { g_power = 1; }
static int32_t getPower(void*, const KeroCallV1* call) {          // a service: other addons call it (API 1.3)
    char reply[32];
    snprintf(reply, sizeof reply, "{\"power\":%d}", g_power);
    return g_api->call_reply(g_api->context, call, reply);
}
static void onMultiplayer(void*, const KeroEventV1* e) {          // "multiplayer.joined", "multiplayer.left", ...
    const KeroNamedEventV1* n = static_cast<const KeroNamedEventV1*>(e->data);
    char who[64];
    if (g_api->json_get(g_api->context, n->json, "name", who, sizeof who) == KEROSENE_JSON_STRING)
        g_api->notify(g_api->context, who);
}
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

// Be told when the player uses Settings > Turn Everything Off, or when the player dies (API 1.3).
api->subscribe(c, KEROSENE_EVENT_EFFECTS_OFF, onEffectsOff, nullptr);
api->subscribe(c, KEROSENE_EVENT_PLAYER_DIED, onDied, nullptr);

// Talk to other addons (API 1.3): send a named event with JSON, and listen for theirs.
api->emit_event(c, "myaddon.score", "{\"points\":10}");
api->subscribe_named(c, "multiplayer.*", onMultiplayer, nullptr);

// Offer a service to other addons, and call another addon's (API 1.3). An addon you can't do without goes in
// KEROSENE_ADDON_REQUIRES, at file scope: then it's running here already.
api->publish(c, "myaddon.power", getPower, nullptr);
api->call(c, "scores.add", "{\"points\":10}", nullptr);

// Add a car to Kerosene's Vehicle Spawner: it shows under "<your addon's name>: My Cars".
api->add_data(c, KEROSENE_DATA_VEHICLE, "My Cars", "buffalo", 0);
```

To change the game itself, call natives from the ViceHook SDK (`sdk\vicehook\inc\natives.h`, as Chaos Addon does) in
your tick or your jobs. `examples\example-addon\example_addon.cpp` uses nearly every call there is.

### Tips for a good addon

- Pick an `id` that is yours alone, such as `io.github.you.name`, and never change it: it names your data folder and
  your saved values, and two addons with the same id can't both load.
- Keep your `.asi`'s file name the same from one version to the next: the [Workshop](WORKSHOP.md) installs your release
  zip as it's laid out (the `.asi` beside Kerosene.asi, data in `Kerosene\addons\<folder>\` or a folder of its own) and
  knows your addon by that file.
- Add `KEROSENE_ADDON_MANIFEST` (API 1.3) with the same id and version as `kerosene_addon_info`.
- Set `abi_minor` to the oldest API your addon can't do without: Kerosene refuses an addon built for a newer one than it
  has. Anything newer you use goes behind `KEROSENE_API_HAS(api, field)`, so the addon still loads on an older Kerosene
  and just leaves that part out (the Example Addon says 1.1 and shows its Spawning page only where `spawn_vehicle` is there).
- Keep your state in your own variables, and show a change you make from code with `item_set_*` (those calls don't
  call your function back).
- Quick work goes in the tick, anything that must `WAIT` in a job. Never `WAIT` in a tick or a row's function.
- Put anything that changes the game behind a switch that starts off, and switch it off on
  `KEROSENE_EVENT_EFFECTS_OFF`.
- Draw on the screen with HUD widgets (API 1.3): Kerosene hides them in clean recording mode and lets the player place
  them. Anything you draw another way should draw nothing while `get_state` says clean recording mode is on.
- Give the player hotkeys with `register_hotkey` (API 1.3) rather than reading a fixed key: they can change it, and
  it can't collide with anything else. A default that's taken leaves your hotkey with no key, so show its current
  name (`hotkey_get_info`) rather than writing "Ctrl+R" into your text.
- Start your named events' names with your addon's name (`"multiplayer.joined"`), write their JSON with `json_quote`,
  and add fields rather than change old ones, so addons built against an older version keep working.
- Subscribe to `KEROSENE_EVENT_MISSION_STARTED` / `_ENDED` only while you need them, and unsubscribe after: while
  anyone listens, ViceHook searches the game's scripts for the mission state every few seconds.
- If your addon can't work without another, say so with `KEROSENE_ADDON_REQUIRES` (API 1.3) rather than checking in
  your init: Kerosene starts that one first, tells the player what's missing (and the Workshop installs it with
  yours), and stops yours first when it stops. Use `has_addon` for one that's only nice to have.
- Making something others build on? Offer it as services (and an interface for speed), ship a header that describes
  them, and never change what a service name means ([Making a library others can count
  on](#making-a-library-others-can-count-on)).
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
what it needs                   (1.3) KEROSENE_ADDON_REQUIRES: the addons it needs start first; it waits, saying
        |                       why, while one is missing, switched off or too old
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
  rows shown on a page (128), pages (32), event subscriptions (32, named ones included), events waiting for delivery
  (64; named events have their own queue of 4 times that, at least 256), one notification per 400 ms and 40 log lines
  per 10 s, 2,000 list entries of each kind, 64 spawned entities alive at once, 16 HUD widgets, 256 pictures, 32
  hotkeys and 64 services. Calls into services nest at most 16 deep, with up to 1 MiB of JSON each way, and an addon
  lists at most 32 requirement lines. A call over a limit fails (it returns 0, `KEROSENE_LIMIT`, or `KEROSENE_QUEUE_FULL` for jobs and named
  events) and a line is logged once.
- **Handles.** A page (`KeroMenu`) or row (`KeroItem`) handle is a number that is only valid for your addon, until it
  stops; build everything again in `kerosene_addon_init`. A removed row's handle is never reused.
- **Going away.** Switching an addon off calls its `kerosene_addon_shutdown` and hides its pages; switching it on
  calls `kerosene_addon_init` again (`api->init_reason` is `KEROSENE_INIT_REENABLED`). If its file is unloaded,
  Kerosene notices within a second. Addons that need it stop first and come back with it (`KEROSENE_INIT_DEPENDENCY`),
  and when Kerosene unloads, addons stop in the reverse order they started. Don't call Kerosene from `DllMain`: when you want to stop, call `unregister_addon`.

## Reference

The exact signature and limits of every call are in `include\kerosene_addon.h`.

### Exports

| Export | |
|---|---|
| `kerosene_addon_info` | Required. Fill in a unique `id` (letters, digits, `.`, `_` and `-`), a `name`, a `version`, and the API version you were built for |
| `kerosene_addon_init` | Required. Called on the menu fiber with the API table: build your pages here. Return `KEROSENE_OK`, or anything else to refuse to start |
| `kerosene_addon_shutdown` | Optional. Called before the addon is stopped: undo what it changed in the game |
| `kerosene_addon_manifest` | Optional (1.3). Made by `KEROSENE_ADDON_MANIFEST`: the id, name, version and API version, readable without running the addon ([the Workshop](#the-workshop-api-13)) |
| `kerosene_addon_requires` | Optional (1.3). Made by `KEROSENE_ADDON_REQUIRES`: the addons it needs, read before its init and by the Workshop ([services and dependencies](#services-and-dependencies-api-13)) |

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
| `subscribe`, `unsubscribe` | events: Kerosene's and the game's (see below) |
| `emit_event`, `subscribe_named` | (1.3) named events with JSON, between addons and with ViceHook plugins and Lua mods (see below) |
| `json_get`, `json_quote` | (1.3) one value out of JSON by its path (`"players.0.name"`); text quoted for JSON |
| `publish`, `unpublish`, `call`, `call_reply` | (1.3) services: a function of yours other addons call by name, with JSON in and out; calling another's (see below) |
| `publish_interface`, `get_interface` | (1.3) a table of functions offered under a name, for calls without JSON |
| `has_addon`, `addon_info`, `service_info` | (1.3) whether an addon matching a requirement runs; an addon's state and version; whose a service is |
| `get_state` | flags: `KEROSENE_STATE_MENU_OPEN`, `KEROSENE_STATE_CLEAN_MODE`, `KEROSENE_STATE_HIDDEN_FROM_CAPTURE` |
| `get_data_dir` | your own folder, `mods\Kerosene\addons\<id>\`, made if missing: keep your files there |
| `add_data`, `add_location` | add a vehicle, ped, scenario or location to Kerosene's lists (see below) |
| `notify`, `log` | a corner message; a line in `ViceHook.log`, tagged with your id |
| `spawn_vehicle`, `spawn_ped`, `spawn_object` | (1.2) make a vehicle, ped or prop through Kerosene's own spawner, from inside one of your jobs (see below) |
| `delete_spawned` | (1.2) delete something your spawn calls made, from anywhere |
| `model_key`, `model_kind` | (1.2) a model name's 64-bit key; whether a key is a vehicle, ped or object model |
| `get_player_position` | (1.2) where the ped you control stands, and its heading |
| `get_workshop_info` | (1.3) what the Workshop knows about your addon: installed by it, listed, an update out or ready, taken off (see below) |
| `open_workshop_page` | (1.3) opens the menu on a Workshop item's page: yours, or another (a theme made for your addon) |
| `hud_create`, `hud_remove` | (1.3) a HUD widget: your drawing on the screen, in a box the player places (see below) |
| `hud_set_visible`, `hud_set_size`, `hud_redraw`, `hud_get_info` | (1.3) your own show and hide, a new box size, draw again now, where the player put it |
| `draw_rect`, `draw_box`, `draw_line`, `draw_lines`, `draw_poly`, `draw_circle`, `draw_arc` | (1.3) shapes, inside a widget's draw function |
| `draw_text`, `draw_text_ex`, `measure_text` | (1.3) text in eight fonts or your own: alignment, wrapping, "...", shadow, outline |
| `draw_image`, `draw_image_glow`, `clip_begin`, `clip_end`, `world_to_screen` | (1.3) pictures, glows, clipping (a round minimap), a world point on the screen |
| `texture_load`, `texture_create`, `texture_update`, `texture_size`, `texture_release`, `font_load` | (1.3) pictures from files or from pixels, and fonts of pictures |
| `register_hotkey`, `hotkey_remove` | (1.3) a hotkey: a key (with Ctrl, Alt, Shift) or a pad combo the player can change in Settings > Hotkeys (see below) |
| `hotkey_state`, `hotkey_set_enabled`, `hotkey_get_info`, `add_hotkey_row` | (1.3) poll it instead of a callback, pause it, its key and its name now ("Ctrl+K", "RB + Y"), a row on your page that changes it |
| `key_state`, `key_modifiers`, `text_typed` | (1.3) any key: held, pressed, released, repeating; Ctrl / Alt / Shift; what was typed, in the player's keyboard layout |
| `pad_state`, `mouse_state`, `mouse_in_hud` | (1.3) the pad (buttons, sticks, triggers, which kind), the mouse (pointer, movement, buttons, wheel), the pointer in one of your widgets |
| `input_capture`, `block_key` | (1.3) keep the keyboard, the pad or the mouse from the game while your own screen is open; keep one key from it |
| `input_name` | (1.3) a key, combination, pad combo or pad button as text, for your prompts |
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
themes to *Settings > Appearance > Theme*, in two ways: files in its data folder (`mods\Kerosene\addons\<id>\`), or
`add_data` and `add_location` calls. The files use the same formats as Kerosene's own:

- `vehicles.txt` and `peds.txt`: `category|model name` or `category|model name|0xKEY`
- `scenarios.txt`: `Label|0xHASH` or `Label|scenario_name`
- `locations.txt`: `id|x|y|z|region|district|category|flags|name|area` (the format of Kerosene's own `locations.txt`).
  Ids are prefixed with your addon id, so they can't clash; `add_location` does the same from code.
- `themes\*.ini`: theme files as described in `themes\README.txt`, with their images next to them. They appear in
  *Settings > Appearance > Theme* as *`<addon name>: <theme name>`*; up to 50 per addon.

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

### The Workshop (API 1.3)

Kerosene 0.13.5 and later install addons from the [Workshop](WORKSHOP.md). Three things help an addon that's on it.

**The manifest.** One line at file scope, with the same id and version `kerosene_addon_info` gives:

```cpp
KEROSENE_ADDON_MANIFEST("io.github.you.hello", "Hello", "1.0.0", 0);  // the last value: the oldest API minor version it needs
```

It exports `kerosene_addon_manifest`, a constant tools read from the `.asi` without running it
(`node tools/workshop/kws.mjs inspect MyAddon.asi` shows it, with the addon's exports and imports). Kerosene compares it
with `kerosene_addon_info` when the addon loads and writes a line in `ViceHook.log` if they differ. An addon without a
manifest still loads everywhere, and still goes on the Workshop.

**Knowing about updates.** `get_workshop_info` fills a `KeroWorkshopInfoV1` (set its `size` first):

```cpp
if (KEROSENE_API_HAS(api, get_workshop_info)) {
    KeroWorkshopInfoV1 w = {sizeof w};
    if (api->get_workshop_info(api->context, &w) == KEROSENE_OK && (w.flags & KEROSENE_WORKSHOP_UPDATE_AVAILABLE))
        api->notify(api->context, "A new version is on the Workshop");
}
```

| Flag | |
|---|---|
| `KEROSENE_WORKSHOP_INSTALLED` | the Workshop installed this addon (`installed_version` says which) |
| `KEROSENE_WORKSHOP_LISTED` | the Workshop lists it (`latest_version` is the newest there) |
| `KEROSENE_WORKSHOP_UPDATE_AVAILABLE` | a newer version is on the Workshop |
| `KEROSENE_WORKSHOP_UPDATE_STAGED` | a newer version is in place and starts at the next plugin reload |
| `KEROSENE_WORKSHOP_REVOKED` | the version installed was taken off the Workshop (Kerosene switches it off) |

`KEROSENE_ERROR` means the Workshop has never heard of the addon (not listed, not installed by it). The call downloads
nothing: it answers from what the Workshop already has. `KEROSENE_EVENT_ADDON_UPDATE_READY` tells you when a new
version was put in place.

The Workshop knows your addon by its `.asi`'s file name: the item whose files include it.

**A link to its page.** `open_workshop_page(ctx, nullptr)` opens your addon's Workshop page (pictures, versions, Remove);
another id opens that item, for a theme made for your addon or an addon yours works with. If the player hasn't turned
the Workshop on, the menu opens on its first page, which asks, and the call returns `KEROSENE_NOT_ACTIVE`.

`examples\example-addon` has all three (*More > Workshop*). Don't download or install anything yourself: the Workshop
checks every file against a signed list, and an addon that fetches code is one the team won't mark checked.

### Drawing on the screen: HUD widgets (API 1.3)

Kerosene 0.13.5 and later let an addon draw on the screen: a speedometer, a minimap, a timer, markers over the world, a
whole HUD of its own. Each thing you draw is a **widget**: a box of yours that the player can show or hide, move, resize
and fade in **Settings > HUD Widgets**, and that Kerosene hides in clean recording mode (unless the player keeps it).

```cpp
KeroHud g_speedo = 0;

void drawSpeedo(void*, const KeroHudFrameV1* f) {
    void* c = api->context;
    KeroBoxStyleV1 panel = {sizeof panel};
    panel.fill = 0x14101CE6, panel.radius = 16, panel.border = 0xFFFFFF30, panel.border_width = 2;
    api->draw_box(c, 0, 0, f->width, f->height, &panel);           // a rounded panel the size of the widget
    api->draw_arc(c, 70, 74, 54, 8, -130, 130, 0xFFFFFF30);        // the dial: 8 units wide, -130 to 130 degrees
    api->draw_arc(c, 70, 74, 54, 8, -130, -130 + 260 * speed / 200, 0x4FC3FFFF);
    api->draw_text(c, f->width - 20, 70, "88", 56, 0xFFFFFFFF,
                   KEROSENE_TEXT_RIGHT | KEROSENE_TEXT_MIDDLE | KEROSENE_TEXT_SHADOW);
}

// in kerosene_addon_init:
if (KEROSENE_API_HAS(api, hud_create)) {
    KeroHudDescV1 d = {sizeof d};
    d.id = "speedo";                  // yours alone; the player's layout is saved under it
    d.name = "Speedometer";           // shown in Settings > HUD Widgets
    d.width = 280, d.height = 140;    // units
    d.anchor = KEROSENE_ANCHOR_BOTTOM_RIGHT, d.x = -40, d.y = -40;
    d.redraw_hz = 30;                 // draw 30 times a second; Kerosene shows the last drawing between
    d.draw = drawSpeedo;
    g_speedo = api->hud_create(api->context, &d);
}
// in your tick: only in a vehicle
api->hud_set_visible(api->context, g_speedo, inVehicle);
```

**Units.** You draw in units: one unit is one pixel of a 1080-pixel-tall window at 100% size, with the origin at the
box's top left, x to the right and y down. Kerosene scales and places the drawing, so a widget looks the same at 720p,
1440p and 4K, wherever the player puts it and at any size they pick. `KeroHudFrameV1` tells your draw function the box's
size (`width`, `height`), how many window pixels a unit is now (`scale`, for one-pixel lines), the time and the time
since the last draw. Colours are `0xRRGGBBAA` everywhere.

**When draw is called.** `redraw_hz` says how often: 0 every frame, 30 for something that moves, 10 for numbers, 2 for
text that rarely changes. Between two draws Kerosene keeps showing your last drawing, and ViceHook repaints the screen
only when the drawing changes, so a lower rate costs less. `KEROSENE_HUD_ON_DEMAND` draws only when you call
`hud_redraw` (a picture that changes when something happens). Kerosene also draws again whenever the player changes the
widget's size. While the player has the widget's settings open, the frame has `KEROSENE_FRAME_EDITING`: draw what it
looks like even if there's nothing to show (a speedometer on foot), and the widget is shown and framed so it can be
placed. The `draw_*` calls only draw inside your draw function (anywhere else they do nothing, and `ViceHook.log` says so
once). A draw that crashes counts as a fault of your addon, like any other call.

**Where it is.** `anchor` (`KEROSENE_ANCHOR_TOP_LEFT` ... `KEROSENE_ANCHOR_BOTTOM_RIGHT`, nine points) is the corner,
edge or middle the widget keeps to; `x` and `y` move it from there in units, + right and down. That's only where it
starts: the player can change all of it, and the size (25% to 400%) and opacity, per widget, and the size of all of them
together. `hud_get_info` says where it is now and whether it shows. `KEROSENE_HUD_FULLSCREEN` makes a widget the whole
window (never moved or resized): for markers over the world, with `world_to_screen`, which turns a game position into a
point in your box. `KEROSENE_HUD_HIDE_IN_MENU` hides it while the menu is open, `KEROSENE_HUD_OFF_BY_DEFAULT` leaves it
off until the player turns it on. `hud_set_visible` is your own switch (both yours and the player's must be on).

| Call | Draws |
|---|---|
| `draw_rect(x, y, w, h, color)` | a filled rectangle, on whole pixels |
| `draw_box(x, y, w, h, &style)` | a panel: `fill`, a gradient to `fill_to` (top to bottom, or `horizontal`), rounded corners (`radius`), a `border`, a soft `shadow` |
| `draw_line(x0, y0, x1, y1, width, color)` | a smooth line, flat ends (width 0: the thinnest) |
| `draw_lines(xy, count, width, color, closed)` | a line through many points, with round joins (a graph, a route) |
| `draw_poly(xy, count, color)` | a filled shape of 3 to 64 points (an arrow, a marker) |
| `draw_circle(cx, cy, radius, width, color)` | a disc (width 0) or a ring |
| `draw_arc(cx, cy, radius, width, start, end, color)` | part of a ring, degrees clockwise from 12 o'clock (a gauge); width 0: a pie slice |
| `draw_text(x, y, text, size, color, flags)` | text in the menu's font; `flags`: `KEROSENE_TEXT_LEFT` / `CENTER` / `RIGHT`, `TOP` / `MIDDLE` / `BASELINE` / `BOTTOM`, `SHADOW`, `OUTLINE` |
| `draw_text_ex(x, y, text, &style)` | the same with a `KeroTextStyleV1`: a font, `WRAP` within `max_width` (and `max_lines`), `ELLIPSIS`, line height, shadow or outline colour and size, letter spacing |
| `draw_image(texture, x, y, w, h, opacity)` | a picture; w or h 0 keeps its shape, both 0 its own size |
| `draw_image_glow(texture, x, y, w, h, color)` | a picture's light added to what's under it (a glow), tinted |
| `clip_begin(x, y, w, h, radius)`, `clip_end()` | what's drawn between shows only inside the box (rounded; a circle when w = h = 2 radius); the edge is soft |

`measure_text(text, &style, &height)` gives a text's width and height in units, anywhere, for layouts that fit their
text. `KEROSENE_TEXT_STYLE(size, color)` makes a style with everything else at its default.

**Fonts.** `KEROSENE_FONT_DEFAULT` (Segoe UI Semibold, the menu's), `IMPACT`, `CONDENSED` (Bahnschrift Bold Condensed:
numbers), `SEMICONDENSED`, `LIGHT`, `SERIF` (Georgia): Windows' own, any language. `KEROSENE_FONT_PRICEDOWN` and
`PRICEDOWN_GOLD`: Kerosene's heading font (Latin letters, drawn in their own colours). `font_load(folder)` loads a font
of your own made of pictures: a folder (in your data folder) with `metrics.txt` and one PNG per character, in the format
`tools\make_pricedown_glyphs.py` makes Kerosene's Pricedown (`font cap pad height baseline`, `c code advance width`,
`k a b adjust`; glyphs `065.png` or `w_065.png`).

**Pictures.** `texture_load(path)` takes a PNG, JPEG, BMP, GIF or TIFF (a relative path is in your data folder); it's
decoded the first time it's drawn. `texture_create(width, height, pixels)` makes one from pixels (`0xRRGGBBAA`, row after
row from the top, up to 4096 a side) and `texture_update` gives it new ones: a minimap you draw yourself, a chart. Your
widgets, pictures and fonts go when your addon stops. Limits (Addon Settings > Limits): 16 widgets and 256 pictures per
addon, and 8,192 things drawn per widget per draw.

`examples\example-addon` puts its counter on the screen this way (*Show on Screen*), with a ring that fills each minute.

### Hotkeys and input (API 1.3)

Kerosene 0.13.5 and later give an addon hotkeys of its own, and the player's keyboard, pad and mouse.

**Hotkeys.** `register_hotkey` gives your addon a key (with Ctrl, Alt or Shift if you like), a pad combo (two buttons:
the first held, the second pressed, as RB + d-pad left opens Kerosene's menu), or both. You pick the defaults; the
player sees it under **Settings > Hotkeys > Addon Hotkeys** and can change it, clear it, or put yours back, and their
choice is kept in `settings.ini`. Kerosene never lets two things share a key or a combo: a default that's already
Kerosene's, ViceHook's or the emulator's, a Key Binding's or another addon's leaves your hotkey with none (the log says
whose it was), and the player picks another. The same goes for a default that can't be a hotkey (a mouse button, a key
Kerosene has no name for, a pad combo that isn't exactly two buttons): the hotkey is made without it, and the log says
why. `register_hotkey` returns 0 only for a bad id or name, an id you already used, or past Max Hotkeys.

```cpp
KeroHotkey g_radar = 0;

void onHotkey(void*, KeroHotkey h, uint32_t event) {
    if (h == g_radar && event == KEROSENE_HOTKEY_DOWN) radarOn = !radarOn;
}

// in kerosene_addon_init:
if (KEROSENE_API_HAS(api, register_hotkey)) {
    KeroHotkeyDescV1 k = {sizeof k};
    k.id = "radar";                                  // yours alone; the player's key is kept under it
    k.name = "Toggle Radar";                         // its row in Settings > Hotkeys > Addon Hotkeys
    k.description = "Shows or hides the radar.";
    k.key = 'R', k.mods = KEROSENE_MOD_CTRL;         // Ctrl+R (a virtual-key code: 'A'..'Z', '0'..'9', 0x75 for F6)
    k.pad = KEROSENE_PAD_LB | KEROSENE_PAD_Y;        // hold LB, press Y
    k.callback = onHotkey;
    g_radar = api->register_hotkey(api->context, &k);
    api->add_hotkey_row(api->context, page, g_radar);  // the same row on your own page, if you like
}
```

The callback runs on the UI fiber when the key or combo is pressed (`KEROSENE_HOTKEY_DOWN`). With
`KEROSENE_HOTKEY_RELEASE` it's told when it's let go (`UP`), with `KEROSENE_HOTKEY_REPEAT` it runs again while held, as a
held key types (`REPEATED`): a hold-to-boost, a hold-to-zoom. No callback? Read `hotkey_state` in your tick instead:
`KEROSENE_INPUT_DOWN`, `PRESSED`, `RELEASED`, `REPEATED`, by the same rules.

| Flag | |
|---|---|
| `KEROSENE_HOTKEY_IN_MENU` | also while Kerosene's menu is open (by default a hotkey waits for the menu to close: the menu has the keys) |
| `KEROSENE_HOTKEY_KEEP_FROM_GAME` | its key doesn't reach the game (a combination: while its modifiers are held) |
| `KEROSENE_HOTKEY_ON_FOOT`, `KEROSENE_HOTKEY_IN_VEHICLE` | only on foot, only in a vehicle |
| `KEROSENE_HOTKEY_RELEASE`, `KEROSENE_HOTKEY_REPEAT` | told when it's let go; runs again while held |
| `KEROSENE_HOTKEY_OFF_BY_DEFAULT` | no key until the player gives it one (Right on its row puts your defaults on it) |

A hotkey with no modifiers still runs with Shift held (you can sprint and press it), unless Shift with that key is
something else's. Hotkeys wait while the player types in a text box or picks a key, and in Spooner Mode (it has the
keyboard). `hotkey_set_enabled(0)` pauses one (it keeps its key); `hotkey_get_info` says what the player has it on now and
its names (`key_text` "Ctrl+R", `pad_text` "LB + Y", or "L1 + Triangle" on a PlayStation pad), for a prompt such as
"Ctrl+R: radar". Up to 32 hotkeys per addon (Addon Settings > Limits).

**Reading input.** Any time on the UI fiber, this frame's state:

| Call | Gives |
|---|---|
| `key_state(vk)` | `KEROSENE_INPUT_DOWN` (held), `PRESSED` (went down this frame), `RELEASED` (came up), `REPEATED` (a held key's typing repeat). `VK_LBUTTON`, `VK_RBUTTON`, `VK_MBUTTON`: the mouse's buttons |
| `key_modifiers()` | `KEROSENE_MOD_CTRL`, `ALT`, `SHIFT` held now |
| `text_typed(out, capacity)` | the characters typed since the last frame, UTF-8, in the player's keyboard layout (Shift, AltGr); read Backspace, Enter and the arrows with `key_state` |
| `pad_state(&pad)` | `connected`, `kind` (Xbox, PlayStation, Nintendo: which labels to show), `in_use` (the last press was on the pad: show pad prompts), `buttons` / `pressed` / `released` (`KEROSENE_PAD_*`, LT and RT included), both sticks (-1..1, up positive, with a dead zone), both triggers (0..1) |
| `mouse_state(&mouse)` | `inside`, the pointer `x`, `y` (0..1 of the window), `dx`, `dy` (pixels moved since the last frame), `buttons` / `pressed` / `released`, `wheel` (notches this frame) |
| `mouse_in_hud(hud, xy)` | 1 when the pointer is over one of your widgets, with where in it (units): buttons you click |
| `input_name(key, mods, pad, out, capacity)` | "Ctrl+F6", "RB + Y", "Cross", "F6 / RB + Y" |

Nothing reads as held or pressed while Kerosene's own text box is open (the keys are its). With Kerosene's menu open,
its keys move the menu too: check `KEROSENE_STATE_MENU_OPEN` (`get_state`) to leave them alone then. Under larp, Vodka
and SHADDER the game holds the mouse pointer still in the middle of the window for looking around (their cursor lock,
F6, lets it go): x and y stay put, the buttons and the wheel still work.

**Your own screen.** While a screen of yours is open (a phone, a radial menu, a text box in a widget), keep the input
it uses from the game: call `input_capture` every tick while it's open, and simply stop when it closes (it lapses by
itself a moment later, so a crash or a forgotten call never leaves the game without its controls).

```cpp
void onTick(void*, double) {
    if (!phoneOpen) return;
    api->input_capture(api->context, KEROSENE_CAPTURE_KEYBOARD | KEROSENE_CAPTURE_PAD_NAV);
    char typed[32];
    if (api->text_typed(api->context, typed, sizeof typed)) appendToMessage(typed);
    if (api->key_state(api->context, 0x0D) & KEROSENE_INPUT_PRESSED) sendMessage();      // Enter
    if (api->key_state(api->context, 0x1B) & KEROSENE_INPUT_PRESSED) phoneOpen = false;  // Esc
}
```

| `input_capture` flag | Keeps from the game |
|---|---|
| `KEROSENE_CAPTURE_KEYBOARD` | every key. Key Bindings and other addons' hotkeys wait; your own hotkeys and Kerosene's still work, so the menu always opens |
| `KEROSENE_CAPTURE_PAD` | every pad button, both sticks and the triggers: the camera stays still |
| `KEROSENE_CAPTURE_PAD_NAV` | only the d-pad, A and B: the player can still look around and drive |
| `KEROSENE_CAPTURE_MOUSE` | clicks and the wheel over the game's window (ViceHook 0.12.0 and later) |

It returns the flags that took (with Kerosene's pad filter off, `PAD` comes back as `PAD_NAV`). `block_key(vk)` keeps a
single key from the game for this frame (call it every tick too), the rest still reach it.

`examples\example-addon` has two hotkeys (*Pause the Counter*, Ctrl+K or LB + Y, and *Reset the Counter*, off until the
player gives it a key) with their rows on its page, shows the pause key in its widget, and *Type a Name on Screen* opens a
typing box in the widget that keeps the keyboard until Enter or Esc.

### Events

An addon can be told when something happens, instead of checking every frame. `subscribe(ctx, type, fn, user)`
returns a handle (0 on failure), `unsubscribe(ctx, handle)` drops it. Your function gets a `KeroEventV1`: its `type`,
the `time` in seconds, and `data` / `data_size` (cast `data` to the struct the table names).

| Event | Data |
|---|---|
| `KEROSENE_EVENT_MENU_OPENED`, `_MENU_CLOSED` | none |
| `KEROSENE_EVENT_ENTITY_SPAWNED` | `KeroEntitySpawnedV1`: kind (ped or vehicle), model key, entity reference. Only for peds and vehicles Kerosene creates, other addons' spawn calls included (not your own; not the ped made for the player's own body on a model change: that is `PLAYER_MODEL_CHANGED`; never for props) |
| `KEROSENE_EVENT_PLAYER_MODEL_CHANGED` | `KeroModelChangedV1`: old and new model key (the model changer, and going back) |
| `KEROSENE_EVENT_EFFECTS_OFF` | none: *Turn Everything Off* was used; switch off what your addon applies |
| `KEROSENE_EVENT_DATA_RELOADED` | none: *Reload Data Files* finished |
| `KEROSENE_EVENT_TELEPORTED` | `KeroTeleportedV1`: where the player was put (x, y, z) and whether it is water |
| `KEROSENE_EVENT_CLEAN_MODE_CHANGED` | `KeroCleanModeV1`: clean recording mode switched on or off |
| `KEROSENE_EVENT_ADDON_UPDATE_READY` | (1.3) `KeroAddonUpdateV1`: the Workshop put a new version of an addon in place (its `id` and `version`: check it's yours); it starts at the next plugin reload, so save what you need |
| `KEROSENE_EVENT_PLAYER_SPAWNED`, `_PLAYER_DIED` | (1.3) `KeroPlayerEventV1`: the player's ped (`ped`, an entity reference like a spawn's) and its model key. Spawned is a new player ped (the game starting, a model change, switching character) or the player alive again after dying |
| `KEROSENE_EVENT_VEHICLE_ENTERED`, `_VEHICLE_EXITED` | (1.3) `KeroVehicleEventV1`: the vehicle (`vehicle`), its model key, and `driver` (1 in the driver's seat). Exited names the vehicle just left |
| `KEROSENE_EVENT_WANTED_CHANGED` | (1.3) `KeroWantedEventV1`: the new star count `level` (0 when it's gone) and the one it `was` |
| `KEROSENE_EVENT_MISSION_STARTED`, `_MISSION_ENDED` | (1.3) none. Only on game build 1.0.2.1 with ViceHook 0.14.1 or later, and they cost something: see below |
| `KEROSENE_EVENT_SAVE_STARTED`, `_SAVE_DONE` | (1.3) none: the game's autosave in free roam began, or finished. Manual saves and mission saves aren't seen |
| `KEROSENE_EVENT_NAMED` | (1.3) `KeroNamedEventV1`: a named event (below). Subscribing to this type is the same as `subscribe_named(ctx, "*", ...)` |
| `KEROSENE_EVENT_ADDON_STARTED`, `_ADDON_STOPPED` | (1.3) `KeroAddonEventV1`: another addon started (its services are there), or stopped, with why ([services and dependencies](#addons-and-services-coming-and-going)) |
| `KEROSENE_EVENT_SERVICE_ADDED`, `_SERVICE_REMOVED` | (1.3) `KeroServiceEventV1`: another addon's service can be called now, or can't any more |

Events are only news: an addon can't cancel or change what happened. They arrive on the menu fiber after the action
that caused them, in the order of the Addons page (an addon or service going away is told at once). The data is valid during the call only, so copy what you need; an
entity may stop existing later. A crash in an event function counts like any other.

Kerosene watches the game itself for the player, vehicle, wanted and save events: a few quick checks a frame, only
while some addon subscribes to one of them, on any ViceHook. They arrive at the next frame after the moment itself.
Saves need ViceHook's `autosaveRunning` (0.9.1 and later).

**Story missions cost something.** Only ViceHook knows when a mission starts or ends, and it finds out by searching the
game's script memory (up to 1 GB, a tenth to a third of a second on a long session). ViceHook 0.14.1 and later do this
only while someone subscribes to `mission_started` or `mission_ended`, at most 5% of the time: a short hitch every few
seconds. So subscribe to `KEROSENE_EVENT_MISSION_STARTED` / `_ENDED` only while your addon needs them, and unsubscribe
after. On ViceHook 0.14.0 and older, any subscription on ViceHook's bus made it search twice a second, which made the
game stutter, so there Kerosene never asks: mission events never arrive (the log says so once).

#### Named events: talking to other addons

`emit_event(ctx, name, json)` sends an event of your own, with any JSON you like, to every addon listening for that
name. `subscribe_named(ctx, pattern, fn, user)` listens: the exact name (`"multiplayer.joined"`), everything starting
with something (`"multiplayer.*"`), or every name (`"*"`). It returns a handle for `unsubscribe`, and counts against the
same limit as `subscribe`.

```c
// The sender: a multiplayer addon telling everyone who joined.
char name[96], json[160];
api->json_quote(api->context, playerName, name, sizeof name);  // "Jo \"Jay\"" -> valid JSON whatever the name holds
snprintf(json, sizeof json, "{\"name\":%s,\"slot\":%d}", name, slot);
api->emit_event(api->context, "multiplayer.joined", json);

// Anyone else: a scoreboard, a chat window, a welcome sound.
void KEROSENE_CALL onJoined(void* user, const KeroEventV1* e) {
    const KeroNamedEventV1* n = (const KeroNamedEventV1*)e->data;
    char who[64];
    if (api->json_get(api->context, n->json, "name", who, sizeof who) == KEROSENE_JSON_STRING)
        api->notify(api->context, who);  // n->sender is "multiplayer" (the sender's addon id)
}
api->subscribe_named(api->context, "multiplayer.joined", onJoined, NULL);
```

`KeroNamedEventV1` has the `name`, the `json` text (`json_length` bytes, and a 0 after it), and the `sender`: the
addon id that sent it, or `""` when it came from a ViceHook plugin or a Lua mod. A sender never gets its own event back.

- **Names** are 1 to 128 characters of letters, digits and `_ : . -`. Start yours with your addon's id or a short name
  of your own (`"multiplayer.joined"`, `"chaos.effect_started"`) so two addons don't pick the same one.
  `emit_event` refuses the game's names (`player_died` and the rest), ViceMenu's (`menu_opened`, `menu_closed`,
  `mod_loaded`, `mods_reloading`) and anything starting `kerosene.`.
- **JSON** must be valid (Kerosene checks it, and logs why when it isn't) and at most 32 KiB. NULL or `""` sends `null`.
  Agree on its shape with the addons that listen, and add fields rather than changing old ones.
- **When**: never inside the `emit_event` call. The other addons get it at the next frame, on the menu fiber, in the
  order of the Addons page, so `emit_event` is safe from anywhere, a job on the worker fiber included.
- **Limits**: up to `addon_max_events` x 4 named events (at least 256) wait for the next frame, apart from Kerosene's
  own; past that `emit_event` returns `KEROSENE_QUEUE_FULL` until the next frame. Send one event with an array rather
  than hundreds a frame.
- `emit_event` returns `KEROSENE_OK`, `KEROSENE_BAD_ARG` (the name or the JSON), `KEROSENE_QUEUE_FULL`, or
  `KEROSENE_NOT_ACTIVE` while your addon is stopped.

#### ViceHook plugins and Lua mods

Named events also go out on ViceHook's event bus, so an addon's `emit_event("chat.message", ...)` reaches a Lua mod's
`events.on("chat.message", ...)`. The other way, a Lua mod's `events.emit("chat.message", ...)` reaches every addon
listening (with `sender` `""`), needs ViceHook 0.14.1 or later: Kerosene listens on the bus only while an addon has a
named subscription, and never on 0.14.0, where listening made the game stutter. ViceMenu's `menu_opened`,
`menu_closed`, `mod_loaded` and `mods_reloading` come in as named events too. Events between addons never need the
bus, on any ViceHook.

Kerosene's own events go out on the bus as well, for plugins and mods that aren't addons. Addons use the typed events
for these, so they aren't handed to addons a second time as named ones.

| Name | JSON |
|---|---|
| `kerosene.menu_opened`, `kerosene.menu_closed` | `{}` |
| `kerosene.effects_off` | `{}`: *Turn Everything Off* was used |
| `kerosene.data_reloaded` | `{}` |
| `kerosene.teleported` | `{"x":..,"y":..,"z":..,"water":false}` |
| `kerosene.model_changed` | `{"old":"0x..","new":"0x.."}`: the model keys, as text (a 64-bit number doesn't fit in JSON's) |
| `kerosene.clean_mode` | `{"on":true}` |
| `kerosene.addon_update_ready` | `{"id":"..","version":".."}` |
| `kerosene.addon_started`, `kerosene.addon_stopped` | `{"id":"..","name":"..","version":".."}`; stopped adds `"reason":"off"` (or `faulted`, `waiting`, `gone`) |
| `kerosene.service_added`, `kerosene.service_removed` | `{"name":"..","provider":"..","kind":"function"}` (or `interface`) |

A plugin or Lua mod can also call an addon's service by sending `kerosene.call` (see [From ViceHook plugins and Lua
mods](#from-vicehook-plugins-and-lua-mods)).

#### Reading and writing JSON

Two calls save you a JSON library:

- `json_get(ctx, json, path, out, capacity)` puts one value into `out` and returns its kind: `KEROSENE_JSON_STRING`,
  `_NUMBER`, `_BOOL`, `_NULL`, `_ARRAY`, `_OBJECT`, or `KEROSENE_JSON_NONE` (-1) when it isn't there or the text isn't
  JSON (`out` is then empty). The path is keys and array positions joined by dots: `"name"`, `"players.0.name"`,
  `"pos.x"`; `""` is the whole thing (so a key with a dot in its name can't be reached). End it with `#` for a count:
  `"players.#"` is how many players, `"pos.#"` how many keys, `"name.#"` how many bytes a string has. JSON nested
  more than 64 levels deep isn't read (`KEROSENE_JSON_NONE`). A string comes out without its quotes, a number as text (`atof` / `atoi` it), a bool as `true` or
  `false`, an array or object as compact JSON (read it again with `json_get`). Reading many values from the same text
  in a row is fast: Kerosene keeps the last text it read.
- `json_quote(ctx, text, out, capacity)` writes `text` as a JSON string, quotes and escapes included, for building
  JSON with `snprintf`. It returns the length the whole result needs.

Both cut what they write to fit `capacity` at a whole character (and always end it with a 0).

### Services and dependencies (API 1.3)

Addons can build on each other. A **library** addon offers what it does to every other addon; an addon that **needs**
another says so, and Kerosene does the rest: it starts them in order, says what's missing, installs it from the
Workshop along with it, and stops and restarts them together. Frameworks, a shared wallet or inventory, a multiplayer
core with add-ons of its own, add-ons for add-ons: `examples\library-addon` (Wallet and Bounties) shows all of it in
two small files.

#### Needing another addon

Say what you need once, at file scope, beside `KEROSENE_ADDON_MANIFEST`:

```c
KEROSENE_ADDON_REQUIRES("io.github.you.multiplayer >= 1.2", "? io.github.you.voice", "! io.github.someone.oldchat");
```

One string each: the addon's id, then the versions it must match.

| Line | Means |
|---|---|
| `"io.x.lib"` | You need it, any version |
| `"io.x.lib >= 1.2"` | You need 1.2 or later. Also `> 1.2`, `<= 2.0`, `< 2` and `= 1.4.1`; several at once: `">= 1.2 < 2"` (a comma between them is fine) |
| `"io.x.lib 1.2"` | A version on its own: 1.2 or later |
| `"io.x.lib ^1.2"` | 1.2 or later, before 2.0 (the next version that may break it); `^0.3` is any 0.3.x |
| `"? io.x.lib"` | Optional: if it's installed you start after it, if not you start without it |
| `"! io.x.lib"` | You can't run beside it (with versions: only beside those versions) |
| `"kerosene >= 0.13.5"` | Kerosene itself (its `-alpha` tag doesn't count) |

Versions compare part by part, as numbers: 1.10 comes after 1.9, and 1.2 is 1.2.0. A pre-release comes before its
release (1.2.0-beta before 1.2.0), and a leading `v` or build metadata (`+...`) doesn't count. You can have up to 32
lines of up to 127 characters.

What Kerosene does with it:

- **Order.** Everything the module scan finds starts together at its end, what's needed first, whatever order the
  files were found in. An optional one that's installed starts before you too. So in your `kerosene_addon_init`, what
  you require is already running, with its services published: you can call them there.
- **Waiting.** While something you need isn't installed, is switched off, failed, is too old or is waiting itself,
  you don't start: you wait. *Addon Settings* shows *Waiting* with the reason in a row of its own (*Needs Kerosene
  Multiplayer 1.2 or later (1.0 is here)*), the log says it too, and the player is told once. You start the moment
  you can: when they switch it on, install it (a rescan or a reload finds it), or switch off the addon you can't run
  beside.
- **Getting it.** If the Workshop lists the addon that's missing, the waiting addon's rows include *Get ...*, which
  opens its page. Installing an addon from the Workshop installs what it needs too, and what that needs: each one the
  Workshop lists and the player doesn't have.
- **Stopping together.** When something you need stops (switched off, faulted, its file gone), you stop first, so your
  `kerosene_addon_shutdown` runs while it still works, and then you wait. When it's back you start again by yourself
  (`init_reason` is `KEROSENE_INIT_DEPENDENCY`), and the player is told what else stopped. An optional one stopping
  doesn't stop you: you hear about it (`KEROSENE_EVENT_ADDON_STOPPED`).
- **The end.** At a plugin reload, addons stop in the reverse order they started: you stop before what you need.
- **Loops.** Two addons that need each other never start; their rows say so.
- **A line that can't be read** stops the addon from starting (a dependency left out could crash it), and its row says
  which line. `kws inspect` and `kws pack` read your lines the same way, and refuse one Kerosene couldn't read.

#### Offering services

A service is a function of yours that other addons call by name, with JSON in and JSON out:

```c
static int32_t KEROSENE_CALL addScore(void* user, const KeroCallV1* call) {
    char points[16];
    if (api->json_get(api->context, call->json, "points", points, sizeof points) != KEROSENE_JSON_NUMBER)
        return KEROSENE_BAD_ARG;                            // called wrongly: the caller gets this code
    g_score += atoi(points);
    char reply[48];
    snprintf(reply, sizeof reply, "{\"score\":%d}", g_score);
    return api->call_reply(api->context, call, reply);      // the JSON that goes back to the caller
}

api->publish(api->context, "scores.add", addScore, NULL);   // in kerosene_addon_init
```

- **Names** follow the rules for named events: 1 to 128 letters, digits and `_ : . -`. Start yours with your addon's
  name. One name, one service: publishing a name that's taken (by anyone, you included) returns `KEROSENE_DUPLICATE_ID`,
  and `kerosene.*` is Kerosene's. `unpublish` takes one of yours away; all of them go when you stop.
- **The call** (`KeroCallV1`) has the service's `name`, its arguments (`json`, already checked to be valid JSON,
  `"null"` when there are none; Kerosene has already parsed them, so `json_get` reads them at once), and the `caller`'s
  addon id (`""` from a ViceHook plugin or Lua mod).
- **The answer.** Return `KEROSENE_OK`, a Kerosene code (`KEROSENE_BAD_ARG` for wrong arguments), or a code of your own
  from 100 up (Wallet's `WALLET_NOT_ENOUGH`). `call_reply` sends JSON back with any of them: valid JSON up to 1 MiB, and
  only inside that call (outside it: `KEROSENE_BAD_HANDLE`). If you call it twice, the last one counts.
- **It runs at once**, inside the caller's call, on whichever fiber they called from: return quickly and never `WAIT`.
  For slow work, post a job and send a named event when it's done. A fault in your service is yours: it counts against
  your addon, and the caller only gets `KEROSENE_ERROR`. The time it takes counts as yours too, not the caller's.
- **Publish in `kerosene_addon_init`**: the addons that need you start after it returns, and can call you from theirs.
- *Addon Settings* lists each addon's services under it, with how often each one was called.

#### Calling a service

```c
const char* reply = NULL;
int32_t r = api->call(api->context, "scores.add", "{\"points\":10}", &reply);
if (r == KEROSENE_OK) {
    char score[16];
    api->json_get(api->context, reply, "score", score, sizeof score);
}
```

`call` runs the service at once and returns its result:

| Result | Means |
|---|---|
| `KEROSENE_OK`, or the service's own code | It ran. `*reply` is its JSON (`"null"` if it sent none) |
| `KEROSENE_NOT_FOUND` | No running addon offers it (the log says so once, not on every call) |
| `KEROSENE_BAD_ARG` | The name or the JSON isn't right (more than 1 MiB too), or the name is an interface |
| `KEROSENE_ERROR` | The service faulted (its addon is blamed, not you) |
| `KEROSENE_LIMIT` | 16 calls were already running inside each other (two services calling each other in a loop) |

`*reply` stays valid until you call again or your function returns: copy what you want to keep. `reply` may be NULL.
You can call from anywhere on the game's thread, a job included, and a service may call others (yours too) while it
runs. A call costs about a microsecond: fine to make many times a frame. For thousands a frame, use an interface.

#### Interfaces: no JSON, no checks

When you need the speed of a plain function call, publish a table of functions:

```c
// In your header, for the addons that use you:
typedef struct WalletApiV1 {
    uint32_t size;                                   // first, and only ever add to the end: users check it
    int64_t(KEROSENE_CALL* balance)(void);
} WalletApiV1;

// In your addon:
static const WalletApiV1 kApi = {sizeof(WalletApiV1), balance};
api->publish_interface(api->context, "wallet.api", &kApi);

// In an addon that requires yours:
const WalletApiV1* w = (const WalletApiV1*)api->get_interface(api->context, "wallet.api");
if (w && w->size >= sizeof(WalletApiV1)) cash = w->balance();
```

`get_interface` returns the pointer, or NULL when there's nothing of that name, the name is a function, or its addon
isn't running. Calls through the pointer go straight into the other addon: Kerosene doesn't check or guard them, and a
fault in one counts as yours. Keep the pointer only while you **require** its addon (you stop before it does). For an
optional one, drop it when `KEROSENE_EVENT_ADDON_STOPPED` or `_SERVICE_REMOVED` names it (they come at once), or get it
again each time (it takes about 25 nanoseconds). The table must stay valid for as long as your addon runs.

#### Finding out what's there

- `has_addon(ctx, "io.x.voice >= 2")` is 1 when a running addon matches a requirement line, and 0 otherwise. That's the
  way to use an optional dependency: `if (api->has_addon(c, "io.x.voice >= 2")) ...`. `"kerosene >= 0.13.5"` works too.
- `addon_info(ctx, id, &status)` gives an addon's `state` (`KEROSENE_ADDON_RUNNING`, `_WAITING`, `_OFF` or `_FAILED`),
  `name` and `version`, or returns `KEROSENE_NOT_FOUND` when it isn't installed. `"kerosene"` is Kerosene itself.
- `service_info(ctx, name, &info)` tells whose a service is (`provider`, and its `version`) and what `kind` it is.
- Kerosene's own services, called like any other: `kerosene.version` (`{"kerosene":"0.14.1-alpha","api":"1.3",
  "game_build":...}`), `kerosene.addons` (every addon: `id`, `name`, `version`, `state`, `why` it waits, and its
  `requires` lines) and `kerosene.services` (every service: `name`, `provider` and `kind`).

#### Addons and services coming and going

| Event | When |
|---|---|
| `KEROSENE_EVENT_ADDON_STARTED` | another addon started (its init is done, so its services are there): on the next frame |
| `KEROSENE_EVENT_ADDON_STOPPED` | another addon stopped, with why (`KEROSENE_STOPPED_OFF`, `_FAULTED`, `_WAITING`, `_GONE`): at once |
| `KEROSENE_EVENT_SERVICE_ADDED` | another addon published a service: on the next frame |
| `KEROSENE_EVENT_SERVICE_REMOVED` | ... and it's gone: at once |

What goes away is told at once, before Kerosene does anything else, so you never use something that's gone. What
comes is told on the next frame (never inside the call that made it), and only if it's still there by then. You're
never told about yourself.

#### From ViceHook plugins and Lua mods

A plugin or Lua mod calls a service by sending `kerosene.call` on ViceHook's event bus. The answer comes back as an
event with the name it gave:

```lua
events.on("mymod.score", onScore)   -- gets {"service":"scores.add","result":0,"reply":{"score":10},"id":7}
events.emit("kerosene.call", '{"service":"scores.add","args":{"points":10},"reply":"mymod.score","id":7}')
```

`result` is the call's code (0 is `KEROSENE_OK`), `reply` is the service's JSON, and `id` is whatever you sent. The
service sees the caller `""`. This needs ViceHook 0.14.1 or later: Kerosene listens for `kerosene.call` only while
some addon offers a service, and never on 0.14.0. Plugins and mods also hear `kerosene.addon_started`,
`kerosene.addon_stopped`, `kerosene.service_added` and `kerosene.service_removed` ([ViceHook plugins and Lua
mods](#vicehook-plugins-and-lua-mods)).

#### Your first library, step by step

`examples\library-addon` is a finished one (Wallet, and Bounties, which needs it). To make your own:

1. **Pick what it offers, and its names.** One id for the addon (`io.github.you.wallet`), and a short prefix for
   everything it publishes (`wallet.`): `wallet.balance`, `wallet.give`, `wallet.take`, the event `wallet.changed`,
   the interface `wallet.api`. Write down what JSON each service takes and what it answers.
2. **Write its header** (`wallet.h`): the id, those names, the JSON in a comment, your own codes (from 100:
   `WALLET_NOT_ENOUGH = 100`), and the interface's struct if you have one. Other addons include it; it's also the
   documentation you'll be held to.
3. **Publish in `kerosene_addon_init`**, after checking the API has what you need:
   `if (!KEROSENE_API_HAS(api, publish)) return KEROSENE_UNSUPPORTED_ABI;`, then one `publish` per service. Check
   every argument in each one, and answer with `call_reply`.
4. **Write an addon that uses it.** At file scope, `KEROSENE_ADDON_REQUIRES("kerosene >= 0.13.5",
   "io.github.you.wallet >= 1.2")`; in its init, call the library straight away (it's running), keep its interface if
   you use one, and subscribe to its event.
5. **Build both and install both.** In *Addon Settings*: the library's **Services** row counts what it offers, the
   other addon's **Requires** row lists the library as running. In `ViceHook.log`: the other addon's `requires: ...` line, then the
   library's `loaded, ... service(s)` before the other one's `loaded`.
6. **Try what players will do.** Switch the library off: the other addon stops first and says *Needs Wallet, which is
   switched off*; switch it on: both come back. Take the library's `.asi` out and reload: the other addon waits and
   says it isn't installed. Call your services wrongly on purpose (no arguments, wrong types, huge numbers).
7. **Share both.** List the library on the Workshop under its own id: an addon that needs it then installs it too.

#### Patterns for bigger creations

**A framework others plug into.** The core offers a service to register with; each add-on registers a service of its
own, and the core calls it back. A radio with stations, a phone with apps, a mission system with missions, a HUD with
panels: the core never needs to know its add-ons in advance.

```c
// The core ("radio"): add-ons register stations; the core calls each station's own service for its next song.
static int32_t KEROSENE_CALL addStation(void* user, const KeroCallV1* call) {
    char name[64], service[129];
    if (api->json_get(api->context, call->json, "name", name, sizeof name) != KEROSENE_JSON_STRING ||
        api->json_get(api->context, call->json, "service", service, sizeof service) != KEROSENE_JSON_STRING)
        return KEROSENE_BAD_ARG;
    addStationRow(name, service, call->caller);   // keep the caller's id: drop its stations when it stops
    return KEROSENE_OK;
}
api->publish(api->context, "radio.add_station", addStation, NULL);

// ... later, when the player tunes in:
const char* song = NULL;
if (api->call(api->context, station->service, "{}", &song) == KEROSENE_NOT_FOUND) removeStation(station);  // its addon left

// An add-on, with KEROSENE_ADDON_REQUIRES("io.github.you.radio >= 1.0"), so the core is there in its init:
static int32_t KEROSENE_CALL nextSong(void* user, const KeroCallV1* call) {
    return api->call_reply(api->context, call, "{\"title\":\"Vice Nights\",\"file\":\"songs\\\\vice.mp3\"}");
}
api->publish(api->context, "jazzfm.next_song", nextSong, NULL);
api->call(api->context, "radio.add_station", "{\"name\":\"Jazz FM\",\"service\":\"jazzfm.next_song\"}", NULL);
```

The core subscribes to `KEROSENE_EVENT_ADDON_STOPPED` and drops the stations of the addon it names (it kept
`call->caller`), so a station never outlives its addon. Add-ons can add pages of their own beside the core's, or give
it data (a station's song list in their own folder) through the JSON.

**Slow work, with an answer later.** A service must return quickly, so for anything that waits (loading, spawning,
searching the world) it posts a job and answers with a ticket; the job sends a named event when it's done.

```c
static int g_nextTicket = 1;
static void KEROSENE_CALL scanJob(void* user) {           // on the worker fiber: it may WAIT
    const int ticket = (int)(intptr_t)user;
    int found = scanTheStreet();                           // waits for the game as long as it needs
    char done[64];
    snprintf(done, sizeof done, "{\"ticket\":%d,\"found\":%d}", ticket, found);
    api->emit_event(api->context, "scanner.done", done);              // fine from a job
}
static int32_t KEROSENE_CALL startScan(void* user, const KeroCallV1* call) {
    const int ticket = g_nextTicket++;
    if (api->post_job(api->context, "Street scan", scanJob, (void*)(intptr_t)ticket) != KEROSENE_OK) return KEROSENE_QUEUE_FULL;
    char reply[32];
    snprintf(reply, sizeof reply, "{\"ticket\":%d}", ticket);
    return api->call_reply(api->context, call, reply);
}
// The caller: call "scanner.start", keep the ticket, subscribe_named("scanner.done") and match it.
```

**Shared state.** One addon owns something (cash, an inventory, a reputation, a save slot) and is the only one that
changes it: services to change it, a named event when it changed, and an interface or a cheap service to read it.
Everyone sees the same value, and nobody's files fight over it. Wallet is this.

**Better together, fine alone.** An optional dependency (`"? io.x.voice"`) starts first when it's installed; use it
only when it's there, and notice when it comes or goes:

```c
KEROSENE_ADDON_REQUIRES("kerosene >= 0.13.5", "? io.github.someone.voice");

static int g_voice;
static void KEROSENE_CALL onAddon(void* user, const KeroEventV1* e) {
    const KeroAddonEventV1* a = (const KeroAddonEventV1*)e->data;
    if (!strcmp(a->id, "io.github.someone.voice")) g_voice = api->has_addon(api->context, "io.github.someone.voice >= 2");
}
// in kerosene_addon_init:
g_voice = api->has_addon(api->context, "io.github.someone.voice >= 2");
api->subscribe(api->context, KEROSENE_EVENT_ADDON_STARTED, onAddon, NULL);   // installed later, or switched on
api->subscribe(api->context, KEROSENE_EVENT_ADDON_STOPPED, onAddon, NULL);   // switched off (has_addon is 0 by then)
// using it:
if (g_voice) api->call(api->context, "voice.say", "{\"text\":\"Welcome back\"}", NULL);
```

**A Lua front end.** A Lua mod can be the face of an addon: it draws or reacts in Lua and calls the addon's services
through `kerosene.call` (ViceHook 0.14.1 or later). The addon keeps the state and the native work; the Lua side stays
small and easy for others to change.

**Replacing an old addon.** If yours supersedes another, say so: `"! io.github.someone.oldchat"` keeps the two from
running at once, and the player is told to switch one off. With versions, only the versions you clash with:
`"! io.github.someone.oldchat < 2"`.

**Many add-ons, one game.** A multiplayer core can publish `multiplayer.players`, `multiplayer.send` and the events
`multiplayer.joined` / `.left`; a scoreboard, a chat window, voice and a minimap of other players are then separate
addons that each require it, and players pick the ones they want from the Workshop, which installs the core with
whichever they pick first.

#### When something goes wrong

| What you see | Why | What to do |
|---|---|---|
| Your addon waits: *Needs io.x.lib, which isn't installed*, but it is | The id in your requirement line isn't that addon's id (an id, not a file name or display name) | `kerosene.addons`, `kws inspect` or the log's `loaded` line shows its real id |
| *Its requirement "..." can't be read* | A typo in a line (`>= banana`, no id first) | Fix the line; `kws inspect` checks it the same way |
| *Needs X, which needs it too* | Two addons require each other | Make one of the lines optional (`?`), or move what both need into a third library |
| *Can't run beside X* | A `!` line, yours or the other addon's | Working as meant: the player switches one off |
| `call` returns `KEROSENE_NOT_FOUND` in your init | You didn't require that addon (it may start after you), or it publishes after its init | Require it, or call later (on `KEROSENE_EVENT_ADDON_STARTED`) |
| `publish` returns `KEROSENE_DUPLICATE_ID` | Another addon has that name (the log says which) | Start your names with your own prefix |
| `call_reply` returns `KEROSENE_BAD_HANDLE` | It was called outside your service, or with a `call` pointer kept from an earlier call | Reply inside the service; for slow work, use the ticket pattern above |
| `call` returns `KEROSENE_LIMIT` | Services calling each other in a loop (16 deep) | Break the loop: one of them shouldn't call back |
| A reply you kept changed or broke | `*reply` is only valid until your next call | Copy it (or the values you need) before calling again |
| The game crashes in your code after a library was switched off | You kept its interface pointer without requiring it | Require it, or drop the pointer on `KEROSENE_EVENT_ADDON_STOPPED` / `_SERVICE_REMOVED` |
| `took ... ms` lines naming `service ...` | That service is slow (it's timed as its own addon's) | Move the slow part into a job (ticket pattern) |
| A Lua mod's `kerosene.call` gets no answer | ViceHook older than 0.14.1, no addon offers a service yet, or the `reply` name can't be used (the log says why) | Update ViceHook; check `kerosene.services`; pick a plain reply name of your own |
| An addon you need was updated and now yours waits (*Needs X 1.2 or later (2.0 is here)*... or the reverse) | Your line's versions don't include the one installed | Widen the line (`>= 1.2`), or update yours for the new version |

Everything Kerosene knows is one call away while you work: `kerosene.addons` (every addon, its state, why it waits,
its lines) and `kerosene.services` (every service and whose it is), from your addon or from a Lua mod.

#### Making a library others can count on

- Ship a header with your `.asi`, as Wallet's `wallet.h` does: your id, each service's name, the JSON it takes and
  gives back, your own codes, and your interface's struct.
- Never change what a service name means. Add fields to its JSON rather than change old ones, add new services for new
  things, and add to the end of your interface's struct (users check `size`). Then `"io.x.lib >= 1.2"` keeps working
  for every 1.x.
- Raise your version when you add something, so others can ask for it (`>= 1.3`), and the major version only when you
  break something (anyone asking for `^1.2` won't start against a 2.0 that could break them).
- Check every argument: anyone can call you. Return `KEROSENE_BAD_ARG` for wrong ones, and your own codes for the rest.
- Keep services quick. Anything that has to wait goes in a job, with a named event when it's done.
- List your library on the Workshop under its own id (its manifest's): addons that need it then get it installed
  along with them.
- Before each release: build against the newest `kerosene_addon.h`; try it with the addons that use it, and with an
  older one of theirs; switch it off and on while they run; run it once without the things it needs (an optional
  dependency missing, Kerosene's Workshop off); and read `ViceHook.log` for `took`, refusals and faults.

### Return codes

| Value | Name | Means |
|---|---|---|
| 0 | `KEROSENE_OK` | It worked |
| 1 | `KEROSENE_ERROR` | Something failed: `ViceHook.log` says what |
| 2 | `KEROSENE_BAD_ARG` | A null or out-of-range argument (a model of the wrong kind, a name or JSON `emit_event` or `call` won't take, a struct whose `size` isn't set) |
| 3 | `KEROSENE_BAD_HANDLE` | That page, row, widget, picture, hotkey or entity isn't yours, or is gone (`call_reply`: not inside that call) |
| 4 | `KEROSENE_QUEUE_FULL` | Too many of your jobs, or too many named events, wait: try again next frame |
| 5 | `KEROSENE_UNSUPPORTED_ABI` | Return it from `kerosene_addon_init` when the API is one you weren't built for |
| 6 | `KEROSENE_DUPLICATE_ID` | Another loaded addon already uses this id, or (1.3) a service of that name is published already |
| 7 | `KEROSENE_LIMIT` | A limit was reached (Addon Settings > Limits), a buffer was too small (`get_data_dir`), or (1.3) 16 calls ran inside each other |
| 8 | `KEROSENE_NOT_ACTIVE` | Your addon is off, faulted or going away (`open_workshop_page`: the Workshop is off) |
| 9 | `KEROSENE_NOT_IN_JOB` | (1.2) A spawn call made outside one of your jobs |
| 10 | `KEROSENE_NOT_FOUND` | (1.3) No running addon offers that service, or no such addon is installed |
| 100+ | (yours) | (1.3) A service's own answer: anything from 100 up is the service's to mean (its header says what) |

### Types, flags and constants

Everything else `kerosene_addon.h` defines, grouped. The header itself has a comment on every one.

#### Handles

Numbers Kerosene gives you for the things you make. 0 means none (or the call failed). They are only valid for your addon, until it stops.

| Type | Is |
|---|---|
| `KeroMenu` | a page (`menu_create`) |
| `KeroItem` | a row (`add_*`); a removed row's handle is never reused |
| `KeroHud` | (1.3) a HUD widget (`hud_create`) |
| `KeroTexture` | (1.3) a picture (`texture_load`, `texture_create`) |
| `KeroFont` | (1.3) a font: a `KEROSENE_FONT_*` or one `font_load` gave |
| `KeroHotkey` | (1.3) a hotkey (`register_hotkey`) |

#### Your functions

The functions you hand Kerosene. Every one gets your `user` pointer back first. All run on the menu fiber and must return quickly, except a job, which runs on the worker fiber and may `WAIT`. In C, declare them `KEROSENE_CALL` (on 64-bit Windows a plain function is the same).

| Type | Called | With |
|---|---|---|
| `KeroActionFn` | a button is pressed (`add_action`) | `(user)` |
| `KeroToggleFn` | a switch changes (`add_toggle`) | `(user, value)`: 0 or 1 |
| `KeroIntFn` | a whole number or a list changes (`add_int`, `add_list`) | `(user, value)`: the number, or the list's index |
| `KeroFloatFn` | a decimal number changes (`add_float`) | `(user, value)` |
| `KeroStringFn` | text is typed and confirmed (`add_text_input`) | `(user, text)`: UTF-8, up to 128 characters |
| `KeroTextFn` | a live row is drawn (`add_info`) | `(user, out, capacity)`: write its text into `out`, UTF-8, ending in a 0 |
| `KeroTickFn` | every frame (`register_tick`) | `(user, dt_seconds)`: seconds since the last frame |
| `KeroJobFn` | on the worker fiber (`post_job`) | `(user)`: may `WAIT` |
| `KeroEventFn` | an event arrives (`subscribe`, `subscribe_named`) | `(user, event)`: a `KeroEventV1` |
| `KeroHudDrawFn` | (1.3) a widget draws (`hud_create`) | `(user, frame)`: a `KeroHudFrameV1` |
| `KeroHotkeyFn` | (1.3) a hotkey is pressed (`register_hotkey`) | `(user, hotkey, event)`: `KEROSENE_HOTKEY_DOWN`, `_UP` (with `RELEASE`) or `_REPEATED` (with `REPEAT`) |
| `KeroServiceFn` | (1.3) another addon calls your service (`publish`) | `(user, call)`: a `KeroCallV1`; return `KEROSENE_OK`, an error, or a code of your own of 100 or more |

#### What Kerosene tells you

Fields of the API table (`KeroseneApiV1`) besides its calls, and of your `KeroseneAddonInfoV1`.

| Field | Means |
|---|---|
| `api->size` | how big this Kerosene's table is: `KEROSENE_API_HAS(api, call)` checks it for you |
| `api->abi_major`, `abi_minor` | the addon API this Kerosene has (1.3 in 0.13.5) |
| `KEROSENE_ADDON_ABI_MAJOR`, `KEROSENE_ADDON_ABI_MINOR` | the API your copy of `kerosene_addon.h` describes |
| `api->init_reason` | `KEROSENE_INIT_FIRST_START`; `KEROSENE_INIT_REENABLED` when the player switched your addon (or all addons) back on; (1.3) `KEROSENE_INIT_DEPENDENCY` when an addon you require stopped and is back. `KEROSENE_INIT_KEROSENE_RELOAD` and `KEROSENE_INIT_OWNERSHIP_CHANGE` are reserved: not sent yet |
| `api->kerosene_version` | Kerosene's version as text, such as `"0.14.1-alpha"` |
| `api->kerosene_major`, `kerosene_minor`, `kerosene_patch` | the same as numbers |
| `api->game_build` | the game's build number |
| `api->context` | pass it first to every call |
| `KeroseneAddonInfoV1`: `abi_major`, `abi_minor` | the API you were built for: `abi_minor` is the oldest you need |
| `KeroseneAddonInfoV1`: `id`, `name`, `version` | yours (up to 64, 96 and 32 characters) |
| `KeroseneAddonInfoV1`: `flags` | leave it 0 |

#### Text and count limits

Longer text is cut. The page, row and subscription counts are the defaults of limits the player can change in Addon Settings > Limits.

| Constant | Value |
|---|---|
| `KEROSENE_MAX_ID` | 64 characters (your id, a widget's or hotkey's id) |
| `KEROSENE_MAX_LABEL` | 96 (labels, names) |
| `KEROSENE_MAX_DESCRIPTION` | 512 |
| `KEROSENE_MAX_OPTION`, `KEROSENE_MAX_OPTIONS` | 96 per list option, 128 options per list |
| `KEROSENE_MAX_TEXT` | 128 (typed text) |
| `KEROSENE_MAX_MENUS`, `KEROSENE_MAX_ITEMS_PER_MENU` | 32 pages, 128 rows shown per page |
| `KEROSENE_MAX_SUBSCRIPTIONS` | 32 event subscriptions |
| `KEROSENE_MAX_REQUIRE`, `KEROSENE_MAX_REQUIRES` | (1.3) 128 bytes a requirement line (127 characters), 32 lines |

#### Small sets

| Constants | For |
|---|---|
| `KEROSENE_BADGE_NONE`, `KEROSENE_BADGE_EXP`, `KEROSENE_BADGE_NA` | `item_set_badge`: no badge, EXP, N/A |
| `KEROSENE_LOG_INFO`, `KEROSENE_LOG_WARNING`, `KEROSENE_LOG_ERROR` | `log` |
| `KEROSENE_DATA_VEHICLE`, `KEROSENE_DATA_PED`, `KEROSENE_DATA_SCENARIO` | `add_data` |
| `KEROSENE_ENTITY_PED`, `KEROSENE_ENTITY_VEHICLE`, `KEROSENE_ENTITY_OBJECT` | `model_kind` (or -1: no such model), `KeroEntitySpawnedV1.kind` (never an object) |
| `KEROSENE_STATE_MENU_OPEN`, `KEROSENE_STATE_CLEAN_MODE`, `KEROSENE_STATE_HIDDEN_FROM_CAPTURE` | `get_state`: the menu is open; clean recording mode is on (draw nothing of your own); Kerosene is hidden from screen capture |

#### Events and their data

Your event function gets a `KeroEventV1`: `type` (a `KEROSENE_EVENT_*`), `time` (seconds, Kerosene's clock), and `data` / `data_size`: cast `data` to the struct below. It is valid only during the call.

| Struct | Fields |
|---|---|
| `KeroEntitySpawnedV1` | `kind` (`KEROSENE_ENTITY_PED` or `_VEHICLE`), `model` (its key), `entity[2]` (the game's 16-byte reference) |
| `KeroModelChangedV1` | `old_model`, `new_model` |
| `KeroTeleportedV1` | `x`, `y`, `z`, `water` (1 on a water surface) |
| `KeroCleanModeV1` | `on` (1: clean recording mode is on) |
| `KeroAddonUpdateV1` | (1.3) `id`, `version`: whose update is in place (check it's yours) |
| `KeroPlayerEventV1` | (1.3) `ped[2]`, `model` |
| `KeroVehicleEventV1` | (1.3) `vehicle[2]` (left: it may be gone already), `model` (0 if not known), `driver` (1 in, or leaving, the driver's seat) |
| `KeroWantedEventV1` | (1.3) `level` (stars now, 0 to 6), `was` |
| `KeroNamedEventV1` | (1.3) `name`, `json` (`json_length` bytes, then a 0), `sender` (an addon id, or `""` from a ViceHook plugin or Lua mod) |
| `KeroAddonEventV1` | (1.3) `ADDON_STARTED`, `_STOPPED`: `id`, `name`, `version`, `reason` (stopped: a `KEROSENE_STOPPED_*`) |
| `KeroServiceEventV1` | (1.3) `SERVICE_ADDED`, `_REMOVED`: `name`, `provider` (its addon id), `kind` (a `KEROSENE_SERVICE_*`) |

#### JSON kinds

`json_get` returns one of these.

| Constant | Value | out holds |
|---|---|---|
| `KEROSENE_JSON_NONE` | -1 | nothing: no such path, or the text isn't JSON |
| `KEROSENE_JSON_NULL` | 0 | `null` |
| `KEROSENE_JSON_BOOL` | 1 | `true` or `false` |
| `KEROSENE_JSON_NUMBER` | 2 | the number as text (`12`, `0.5`), or a count from a path ending in `#` |
| `KEROSENE_JSON_STRING` | 3 | the string, unescaped, without its quotes |
| `KEROSENE_JSON_ARRAY` | 4 | the array as compact JSON |
| `KEROSENE_JSON_OBJECT` | 5 | the object as compact JSON |

#### Widgets: KeroHudDescV1

What you give `hud_create`. Set `size` to `sizeof` it first.

| Field | Means |
|---|---|
| `id` | yours alone among your widgets (letters, digits, `.` `_` `-`, up to 64): the player's layout is saved under it, so don't change it |
| `name`, `description` | its row in Settings > HUD Widgets (`description` may be NULL) |
| `width`, `height` | the box, in units (ignored with `KEROSENE_HUD_FULLSCREEN`) |
| `anchor`, `x`, `y` | where it starts: a `KEROSENE_ANCHOR_*`, then moved by `x`, `y` units (+ right, + down) |
| `scale` | its size at first: 0 or 1 is 100% (the player can pick 25% to 400%) |
| `redraw_hz` | draws a second: 0 every frame, 30 smooth, 10 for numbers (ignored with `ON_DEMAND`) |
| `flags` | `KEROSENE_HUD_*`, below |
| `draw`, `user` | your `KeroHudDrawFn`, and what it gets back |

#### Widgets: flags and anchors

| Constant | Means |
|---|---|
| `KEROSENE_HUD_FULLSCREEN` | the whole window, never moved or resized: for markers over the world |
| `KEROSENE_HUD_OFF_BY_DEFAULT` | hidden until the player turns it on |
| `KEROSENE_HUD_HIDE_IN_MENU` | hidden while Kerosene's menu is open (the player can change it) |
| `KEROSENE_HUD_ON_DEMAND` | drawn only after `hud_redraw` (and when the player resizes it) |
| `KEROSENE_ANCHOR_TOP_LEFT`, `_TOP`, `_TOP_RIGHT` | 0, 1, 2 |
| `KEROSENE_ANCHOR_LEFT`, `_CENTER`, `_RIGHT` | 3, 4, 5 |
| `KEROSENE_ANCHOR_BOTTOM_LEFT`, `_BOTTOM`, `_BOTTOM_RIGHT` | 6, 7, 8 (any other value starts at the top left, and is logged) |

#### Widgets: KeroHudFrameV1 and KeroHudInfoV1

Your draw function gets a frame; `hud_get_info` fills an info (set its `size` first).

| Field | Means |
|---|---|
| frame `hud` | which widget |
| frame `flags` | `KEROSENE_FRAME_EDITING` (the player has its settings open: draw it even with nothing to show), `KEROSENE_FRAME_MENU_OPEN`, `KEROSENE_FRAME_RECORDING` (clean recording mode, and the player chose to keep this widget) |
| frame `width`, `height` | your box in units (a full-screen widget: the window, 1080 tall) |
| frame `scale` | window pixels per unit now, the player's size included (for one-pixel lines) |
| frame `window_width`, `window_height` | the game window, pixels |
| frame `time`, `dt` | Kerosene's clock, and seconds since this widget last drew |
| info `enabled`, `on_screen` | the player's switch is on; it was drawn on the last frame |
| info `x`, `y`, `width`, `height` | where it is, in fractions of the window (0 to 1) |
| info `scale`, `opacity` | the player's size (1 is 100%) and opacity (0 to 1) |

#### Text: KeroTextStyleV1, flags and fonts

`KEROSENE_TEXT_STYLE(size, color)` makes a style with everything else at its default.

| Name | Means |
|---|---|
| `font` | a `KEROSENE_FONT_*` or one `font_load` gave |
| `font_size`, `color` | units (24 is a menu row's text), `0xRRGGBBAA` |
| `flags` | one horizontal and one vertical alignment, then any effects (below) |
| `max_width`, `max_lines` | for `WRAP` and `ELLIPSIS`: the width in units (0: no limit); at most this many lines, the last cut with "..." (0: no limit) |
| `line_height` | line to line, times `font_size` (0: 1.25) |
| `effect_color`, `effect_size` | the shadow's or outline's colour (0: black) and offset or width in units (0: `font_size` / 14, at least 1) |
| `letter_spacing` | units between letters (Pricedown and `font_load` fonts) |
| `KEROSENE_TEXT_LEFT`, `_CENTER`, `_RIGHT` | x is the text's left edge, middle or right edge |
| `KEROSENE_TEXT_TOP`, `_MIDDLE`, `_BASELINE`, `_BOTTOM` | y is the top of the line, the middle of the capitals (centre text in a box), the line letters sit on, or the bottom of the last line |
| `KEROSENE_TEXT_SHADOW`, `_OUTLINE` | a soft drop shadow; an outline all round (reads on anything) |
| `KEROSENE_TEXT_WRAP`, `_ELLIPSIS` | broken into lines within `max_width`; cut to fit with "..." (`draw_text_ex` and `measure_text`) |
| `KEROSENE_FONT_DEFAULT` | Segoe UI Semibold, the menu's (any language) |
| `KEROSENE_FONT_IMPACT`, `_CONDENSED`, `_SEMICONDENSED`, `_LIGHT`, `_SERIF` | Impact; Bahnschrift Bold Condensed (numbers, speedometers), SemiBold SemiCondensed, Light; Georgia |
| `KEROSENE_FONT_PRICEDOWN`, `_PRICEDOWN_GOLD` | Kerosene's heading font, white or gold (Latin letters, drawn in their own colours: alpha still fades them) |

#### Panels: KeroBoxStyleV1

For `draw_box`. Every field but `size` may be 0: nothing of that part.

| Field | Means |
|---|---|
| `fill`, `fill_to`, `horizontal` | the inside; not 0: a gradient to `fill_to`, top to bottom (or left to right with `horizontal`) |
| `radius` | rounded corners, units |
| `border`, `border_width` | the border's colour, and width in units (0 with a border: 1) |
| `shadow`, `shadow_size` | a soft shadow under the box, and how far it spreads in units (0 with a shadow: 8) |
| `shadow_x`, `shadow_y` | the shadow's offset, units |

#### Hotkeys: KeroHotkeyDescV1, KeroHotkeyInfoV1 and flags

Set `size` to `sizeof` the struct first.

| Name | Means |
|---|---|
| desc `id` | yours alone among your hotkeys: the player's choice is kept under it |
| desc `name`, `description` | its row in Settings > Hotkeys > Addon Hotkeys (`description` may be NULL) |
| desc `key`, `mods` | the default key, a virtual-key code (0: none), with `KEROSENE_MOD_CTRL`, `KEROSENE_MOD_ALT`, `KEROSENE_MOD_SHIFT` held (0: the key alone) |
| desc `pad` | the default pad combo: two `KEROSENE_PAD_*` (0: none) |
| desc `flags` | `KEROSENE_HOTKEY_*`, below |
| desc `callback`, `user` | your `KeroHotkeyFn` (may be NULL: then read `hotkey_state`) |
| `KEROSENE_HOTKEY_IN_MENU` | also while Kerosene's menu is open |
| `KEROSENE_HOTKEY_KEEP_FROM_GAME` | its key doesn't reach the game (a combination: while its modifiers are held) |
| `KEROSENE_HOTKEY_ON_FOOT`, `_IN_VEHICLE` | only on foot, only in a vehicle (neither: both) |
| `KEROSENE_HOTKEY_RELEASE`, `_REPEAT` | your callback is also told `KEROSENE_HOTKEY_UP`; it runs again while held (`KEROSENE_HOTKEY_REPEATED`) |
| `KEROSENE_HOTKEY_OFF_BY_DEFAULT` | no key and no combo until the player picks one (Right on its row puts yours on it) |
| `KEROSENE_HOTKEY_DOWN`, `_UP`, `_REPEATED` | what your callback is told |
| info `key`, `mods`, `pad` | what the player has it on now (0: none) |
| info `enabled` | your own switch (`hotkey_set_enabled`) |
| info `key_text`, `pad_text` | their names to show: "Ctrl+F6", "RB + Left" (in the labels of the pad in use: "R1 + Left"); "" for none |

#### Input: state bits, pad and mouse

`key_state` and `hotkey_state` return the `KEROSENE_INPUT_*` bits; `pad_state` fills a `KeroPadStateV1` ("pad" below) and `mouse_state` a `KeroMouseStateV1` ("mouse"): set its `size` first.

| Name | Means |
|---|---|
| `KEROSENE_INPUT_DOWN` | held |
| `KEROSENE_INPUT_PRESSED`, `_RELEASED` | went down, came up, this frame (both: pressed and let go within one frame) |
| `KEROSENE_INPUT_REPEATED` | a held key's typing repeat |
| `KEROSENE_PAD_UP`, `_DOWN`, `_LEFT`, `_RIGHT` | the d-pad |
| `KEROSENE_PAD_A`, `_B`, `_X`, `_Y` | the face buttons (Cross, Circle, Square, Triangle on PlayStation) |
| `KEROSENE_PAD_LB`, `_RB`, `_LT`, `_RT` | bumpers, and triggers pulled past half way |
| `KEROSENE_PAD_START`, `_BACK`, `_L3`, `_R3` | Start, Back (View), the sticks pressed in |
| `KEROSENE_PAD_KIND_NONE`, `_XBOX`, `_PLAYSTATION`, `_NINTENDO` | which labels to show |
| pad `connected`, `kind`, `in_use` | a pad is read (and the game is in front); its kind; the player's last press was on it (show pad prompts) |
| pad `buttons`, `pressed`, `released` | `KEROSENE_PAD_*` held, went down this frame, came up |
| pad `left_x`, `left_y`, `right_x`, `right_y` | the sticks, -1 to 1, right and up positive, small movements (the dead zone) read as 0 |
| pad `left_trigger`, `right_trigger` | 0 to 1 |
| `KEROSENE_MOUSE_LEFT`, `_RIGHT`, `_MIDDLE` | mouse buttons |
| mouse `inside` | the game's window is in front and the pointer is over it |
| mouse `x`, `y` | the pointer, 0 to 1 of the window (outside: past those) |
| mouse `dx`, `dy` | how far it moved since the last frame, window pixels |
| mouse `buttons`, `pressed`, `released`, `wheel` | `KEROSENE_MOUSE_*` held, went down, came up; wheel notches this frame (+ away from you) |
| `KEROSENE_CAPTURE_KEYBOARD` | `input_capture`: every key (Key Bindings and other addons' hotkeys wait; yours and Kerosene's work) |
| `KEROSENE_CAPTURE_PAD`, `_PAD_NAV` | every pad button, both sticks and the triggers; or only the d-pad, A and B |
| `KEROSENE_CAPTURE_MOUSE` | clicks and the wheel over the game's window |

#### Services and dependencies

What one addon offers another, and what it needs. Set a struct's `size` to `sizeof` it first.

| Name | Means |
|---|---|
| `KEROSENE_ADDON_REQUIRES(...)` | the addons you need: one string each (`"io.x.lib >= 1.2"`, `"? id"` optional, `"! id"` can't run beside it), at file scope |
| `KeroCallV1` | what your service gets: `size`, `name` (the service called), `json` (its arguments, `json_length` bytes), `caller` (an addon id, or `""` from a ViceHook plugin or Lua mod) |
| `KeroServiceInfoV1` | `service_info` fills it: `kind`, `provider` (its addon id), `version` (that addon's) |
| `KEROSENE_SERVICE_FUNCTION`, `KEROSENE_SERVICE_INTERFACE` | what a service is: called with `call`, or a pointer from `get_interface` |
| `KeroAddonStatusV1` | `addon_info` fills it: `state`, `name`, `version` |
| `KEROSENE_ADDON_RUNNING`, `KEROSENE_ADDON_WAITING`, `KEROSENE_ADDON_OFF`, `KEROSENE_ADDON_FAILED` | an addon's state: running; on, but waiting for what it needs; switched off; faulted, or its init failed |
| `KEROSENE_STOPPED_OFF`, `KEROSENE_STOPPED_FAULTED`, `KEROSENE_STOPPED_WAITING`, `KEROSENE_STOPPED_GONE` | why an addon stopped (`KeroAddonEventV1.reason`): switched off (or removed); too many faults; something it needs stopped (it comes back with it); its .asi was unloaded |
| `KEROSENE_INIT_DEPENDENCY` | `init_reason`: started again because an addon you require is back |

#### The Workshop: KeroWorkshopInfoV1

`get_workshop_info` fills it (set its `size` first).

| Name | Means |
|---|---|
| `flags` | `KEROSENE_WORKSHOP_*`, below |
| `installed_version` | what the Workshop installed ("" if it didn't) |
| `latest_version` | the newest on the Workshop ("" if it isn't listed, or the list hasn't loaded) |
| `KEROSENE_WORKSHOP_INSTALLED` | the Workshop installed this addon (not copied in by hand) |
| `KEROSENE_WORKSHOP_LISTED` | the Workshop lists it |
| `KEROSENE_WORKSHOP_UPDATE_AVAILABLE` | a newer version is on the Workshop |
| `KEROSENE_WORKSHOP_UPDATE_STAGED` | a newer version is in place: it starts at the next plugin reload |
| `KEROSENE_WORKSHOP_REVOKED` | the installed version was taken off the Workshop (Kerosene switches it off) |
### World API (ABI 1.20 in this fork)

A small, generic set of game-world calls for addons that need peds, vehicles, sides and blips. These fields follow
all of upstream's official 1.2 and 1.3 fields in the API table and structs, so stock 1.2 and 1.3 addons (including the
Workshop, drawing/HUD, hotkeys/input, events and services/dependencies APIs) keep working unchanged on this fork.
The current fork ABI is minor 20 (minor 20 adds no field or table entry: indoor floor placement behind `AVOID_ROOF` for foot queries while the player is under a roof, and the `KEROSENE_SPAWN_NO_STREET_FALLBACK` flag bit 64; minor 19 appends `ped_remove_weapon_wait`, the guarded class-removal transaction for one weapon hash, waited on and confirmed gone by read-back, after `heat_area_get`; minor 18 appends `heat_area_get`, the police search area read from the heat records, after `ped_vehicle_combat`): the World API tail starts at minor 6 (everything from `player_pos` through
`world_timers_reset`), the minor-7 Body Shape and Remembered Takeover calls follow, the minor-8 exact body copy
calls (`body_shape_copy_from_ped`, `body_shape_copy_nearest`, `body_shape_copy_info`, `body_shape_copy_clear`) are
appended after `takeover_resume_now`, the minor-9 `world_ped_limit` is appended after `body_shape_copy_clear`, the
minor-10 model-catalog body copy calls (`body_shape_model_count`, `body_shape_model_info`,
`body_shape_copy_from_model`) are appended after `world_ped_limit`, the minor-11 `wanted_state_get` is appended
after `body_shape_copy_from_model`, and the minor-12 crew calls with an explicit crew model
(`spawn_vehicle_crew_model`, `spawn_air_crew_model`, `spawn_boat_crew_model`) are appended after `wanted_state_get`,
and the minor-13 `peds_near_wide` (a wider `peds_near` from a cached incremental walk over the game's short nearby
lists; UI fiber, same arguments and rules as `peds_near`, best effort) is appended after `spawn_boat_crew_model`, and
the minor-15 calls `ped_clear_tasks` (guarded CLEAR_PED_TASKS; never the player's ped, never a ped in a vehicle), `player_ped` (the player's ped handle), `ped_hurt_by_player` (read-only, guarded HAS_ENTITY_BEEN_DAMAGED_BY_ENTITY; the game's record is sticky and never cleared by Kerosene) and `player_side_relation_ex` (the two directions of the player-side relation written separately; the NEUTRAL player-to-side crosshair effect is intended, untested in game) and `ped_forget_player` (core's guard reclaim sequence minus the side reset: guarded immediate clear, `_REMOVE_TARGET`, clear damage record) are appended after `ped_targets_player`, and the minor-14 `ped_targets_player` (is this ped in combat with the player's ped; read-only, UI fiber) is appended after
`peds_near_wide`.
This fork's `spawn_ped` placement form is `spawn_ped_placed` below. Every call takes
`ctx` first and returns `KEROSENE_OK` or one of the error codes; reads return the value (a count, level or hash)
instead. Feature-detect each one with `KEROSENE_API_HAS(api, name)` so the same binary still loads on an older
Kerosene.

| Call | Fiber | |
|---|---|---|
| `player_pos`, `wanted_get`, `wanted_clear` | UI | where the player is; the wanted level; clear it |
| `peds_near(pos, radius, out, cap)` | UI | peds near a point (an all-zero `pos` means the player), nearest first |
| `peds_near_wide(pos, radius, out, cap)` | UI | fork minor 13: like `peds_near`, but from a cached walk (the player's list, then the lists of the peds found farthest first, then vehicle occupants; the loose list reads do no per-entry native checks; `world::tick` does 1 ped list and 1 vehicle's seats per tick plus a bounded slice — at most 8 entries or 0.5 ms — of re-checking cached handles/positions while callers keep asking; a call that seeds a walk does not expand in the same tick; the last completed walk is kept 5 s and served with the walk in progress so a 1 Hz caller does not alternate shallow results; a moving player recentres it instead of resetting; the call itself filters and sorts the cached entries only, about two natives). Cached positions are about one refresh pass old (roughly 1-2 s for ~90 peds at 20 ticks/s, up to 5 s for the last completed walk) and handles were valid when last refreshed: callers must still validate them (`ped_info`). Best effort: a dense crowd can keep distant peds out; slow calls and tick steps are logged at most every 10 s while in use. The slice visits at most 8 entries or 0.5 ms and every visited entry counts (kept or dropped); the last completed walk is re-snapshotted just before it is replaced (checked positions only); hop and seat handles are checked with the is-a-ped / is-a-vehicle helpers before any list or seat native |
| `ped_targets_player(ped, out)` | UI | fork minor 14: `*out` = 1 when the ped is in combat with the player's ped (`IS_PED_IN_COMBAT(ped, player)`), else 0; `*out` is zero on every failure. `KEROSENE_OK`, `BAD_ARG` (null out), `BAD_HANDLE` (gone, dead, not a ped), `NOT_ACTIVE`, `ERROR` (no player ped). Never reads a target handle |
| `ped_clear_tasks(ped)` | UI | fork minor 15: clears the ped's tasks (guarded `CLEAR_PED_TASKS`, not the immediate variant). Same taskable rules as `ped_fight`; refuses the player's own ped and any ped in a vehicle (`BAD_ARG`), so it cannot empty a vehicle. `OK`, `BAD_ARG`, `BAD_HANDLE` (gone, dead, not a ped), `NOT_ACTIVE`, `ERROR` (native faulted or unavailable). |
| `player_ped(out)` | UI | fork minor 15: `*out` = the player's ped handle (zeroed first). `OK`, `BAD_ARG` (null out), `BAD_HANDLE` (no living player ped), `NOT_ACTIVE`. The handle is what `ped_info`/`ped_targets_player` take; `ped_fight` accepts it as a target like any living ped (the host does not refuse it — addons must not task the player). |
| `ped_hurt_by_player(ped, out)` | UI | fork minor 15: read-only; `*out` = 1 when the game records damage on the ped from the player's ped (guarded `HAS_ENTITY_BEEN_DAMAGED_BY_ENTITY(ped, player, TRUE, FALSE)`), else 0; zero on every failure. Sticky; Kerosene never clears the record here, but core code does clear damage records itself (the guard reclaim in Bodyguards, sandbox helpers) and dead or downed peds give `BAD_HANDLE`, so a lethal hit cannot be read back; may miss near misses or splash. `OK`, `BAD_ARG` (null out), `BAD_HANDLE` (gone, dead, not a ped, or the player's ped), `NOT_ACTIVE`, `ERROR` (no player ped, or the native faulted / is unavailable). |
| `ped_info(ped, &info)` | UI | alive, health, position, human/animal, vehicle, side, home side, category, flags |
| `side_create(name)` | UI | a relationship group (side) hash of your own |
| `side_relation(a, b, level)` | UI | set how two of *your* sides feel (0 Companion .. 5 Hate) |
| `player_side_relation(side, level)` | UI | set how one of your sides and the player feel about each other, both ways |
| `player_side_relation_ex(side, side_to_player, player_to_side)` | UI | fork minor 15: same rules as `player_side_relation`, but each direction gets its own level: your side's attitude to the player's group, and the player's group's attitude to your side. Writing the player's side `NEUTRAL` while your side stays `RESPECT`/`COMPANION` is intended to keep the player able to aim at and shoot the side's peds while they stay friendly towards the player; that crosshair effect is intended but untested in game. `OK` when both writes succeed, `ERROR` when either fails; `BAD_ARG` for a bad level, a side you do not own or the player's own group. On addon stop/reload both directions with the player's group are reset to `NEUTRAL`. |
| `ped_forget_player(ped)` | UI | fork minor 15: core's reclaim sequence for a guard that turned on the player (`bodyguards.cpp` reclaim), without the side reset: guarded `CLEAR_PED_TASKS_IMMEDIATELY`, guarded `PED::_REMOVE_TARGET(ped, player)`, guarded `CLEAR_ENTITY_LAST_DAMAGE_ENTITY(ped)`. Living, non-player, on-foot ped only; `BAD_ARG` for the player's ped, a ped in a vehicle or using one (getting in or out), or an unsafe immediate clear (climbing, vaulting, downed, ragdoll, in the air; no height rule — `GET_ENTITY_HEIGHT_ABOVE_GROUND` is not proven to measure the surface underfoot); `BAD_HANDLE` gone/dead/not a ped; `NOT_ACTIVE`; `ERROR` (no living player ped, or a native faulted/unavailable). Drops the current task at once (animation snaps, weapon in hand stays); an order may follow in the same tick; clears the ped's damage record, so `ped_hurt_by_player` reads 0 afterwards. |
| `freecam_pos(out)` | UI | fork minor 16: `*out` = position of the active creator / free camera — the Spooner Mode camera when Spooner Mode is on, otherwise Detached Freecam / Ghost Observer (the character's own position while its no-clip fallback is in use). Reads positions the host already holds: no natives. `OK`; `NOT_FOUND` when no free camera is active right now (a non-error: the player is on the gameplay camera; `*out` zeroed); `BAD_ARG` (null out, nothing written); `NOT_ACTIVE`. `*out` is zeroed on every failure when out is not null. |
| `ped_vehicle_combat(ped, on)` | UI | fork minor 17: set the combat attributes behind firing from a vehicle on an owned-style ped that is not the player's own. `on` != 0 sets DoDrivebys + UseVehicle and clears LeaveVehicles; `on` == 0 reverses that. Only those three `SET_PED_COMBAT_ATTRIBUTES` flags are written (through this build's ids, fault-guarded); the `ped_combat_style` preset is not touched, either call order works. Whether the game then really fires from a vehicle seat (a helicopter passenger seat in particular) is unverified. `OK`; `BAD_HANDLE` (gone, dead, not a ped); `BAD_ARG` (player's ped); `NOT_ACTIVE`; `ERROR` (attribute native unusable or faulted) |
| `heat_area_get(out)` | UI | fork minor 18: the police search area from the heat records the `wanted_state_get` watch already knows (no new scan, no writes, no memory search; same record look kept going). **Expected to match the search circle the minimap draws, unverified in game** (hypothesis: centre = record+0x100 x, y, z, radius = record+0x110; z only range-checked, not used for the inside test). `KeroHeatAreaV1 { size, centre, radius, tier, records, valid_records, player_inside, player_distance, flags }`; `player_inside` is the 2D distance test. Implausible records are ignored (non-finite, out-of-world coordinates, centre at (0,0), radius outside 20..2000 m); with several usable records the one containing the player wins, else the nearest centre. `OK`; `NOT_FOUND` when no usable area is known (`records` and `valid_records` are still filled, as are `flags`, which say whether a look is running or will start: `KEROSENE_HEAT_AREA_LOOKING = 1`); `UNSUPPORTED` off game build 1.0.2.1 (flag `KEROSENE_HEAT_AREA_UNSUPPORTED = 2`); `BAD_ARG` (null out or non-zero size smaller than the struct, nothing written); `NOT_ACTIVE`. Logs at most every 2 s when the report changes (records, raw values to 1 m, reject reasons, chosen record, inside/outside; the player's distance is not part of the change check) and every 10 s unchanged; it prints the chosen area (x/y/z, radius, tier, player distance, inside yes/no, and how many usable records disagree) and the raw x/y/z (+0x100..+0x10B) and radius (+0x110) of the first 4 validated records, used or rejected with the reject reason (`unreadable` if the guarded read fails); when every record is rejected it also dumps the first record's bytes 0xE0..0x12F as 32-bit hex words with floats (once per distinct record per session, at most 4), to find the real offsets from a game log and compare with the minimap |
| `ped_remove_weapon_wait(ped, weapon_hash)` | worker | fork minor 19: removes the ped's `weapon_hash` through the game's own carry-class remove transaction (guarded `_REMOVE_PED_WEAPONS_OF_TYPE`, the call core's pedammo strip already uses; no new native) and waits, bounded, until the hash reads back gone. One call takes the FIRST body-carried weapon of the class (3 long gun, 2 handgun, 1 one-of-a-kind), which may be another weapon of the same class: it loops like core's `clearKind` (at most 6 calls, at most 45 frames each, worst case 270 frames / about 4.5 s at 60 fps) and returns `OK` only when `weapon_hash` is gone from both guarded reads, `IS_PED_CARRYING_WEAPON` (body) and `HAS_PED_GOT_WEAPON` (body or stored), so other weapons of that class may also have been taken while a sidearm of another class stays. Body-carried weapons only; nothing is dropped or stored; a stored-only copy is not removed and counts as still there. After every wait it re-checks that the addon is still active and the ped is still taskable and owned before touching it. Worker fiber only (like `ped_give_weapon`). The ped must be alive, a ped, and owned or spawned by the calling addon. `OK` (confirmed gone); `NOT_FOUND` (the ped did not have `weapon_hash` before any call; nothing removed); `BAD_ARG` (`weapon_hash` 0, or a carry class not one of the three: not limited such as melee/throwables, or unknown; nothing removed); `BAD_HANDLE` (gone, dead, not a ped, or not this addon's ped); `WRONG_FIBER` outside the worker fiber; `ERROR` (not confirmed gone: reads unavailable/faulted, removal native unusable or faulted, a call took nothing away, still read on the ped when the bound ran out, or stopped because the addon or the ped stopped qualifying during a wait); `NOT_ACTIVE`. The wrapping `carried` scan is core's weapon catalog read, unguarded like the Weapons page; the confirmation reads are fault-guarded. If a call took another weapon of the class, that one is not given back. Whether the game's own removal behaves for every NPC ped in game is unverified. |
| `ped_set_side`, `ped_get_side` | UI | put a ped on one of your sides; read any ped's side |
| `ped_accuracy(ped, accuracy)` | UI | accuracy 0-100 for one of your peds |
| `ped_fight`, `ped_go_to`, `ped_combat_style` | UI | fight a target, walk to a point, combat preset (0 stand, 1 chase, 2 cover hold, 3 cover advance) |
| `ped_arm_set(ped, set)` | UI | give one of Kerosene's weapon sets (`giveWeaponSet` index) |
| `spawn_vehicle_crew`, `despawn` | worker | make and remove your own vehicles: call from `post_job` (peds: `spawn_ped_placed` below; upstream's simple `spawn_ped` is in the 1.2 table above) |
| `find_spawn_point`, `spawn_ped_placed` | worker | place a ped on pavement/road or the player's floor indoors instead of mid-street or a roof (fork minor 20: AVOID_ROOF indoor floor placement; `KEROSENE_SPAWN_NO_STREET_FALLBACK` bit 64 = never fall back to the street; unverified in game) |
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
| `item_give(item, count)` | worker | give `count` (1..99) of a game item hash to your inventory through the Item Spawner's transaction and mark it found in the game's collection; `KEROSENE_BAD_ARG` for an unknown item or count out of range, `KEROSENE_ERROR` if the game refused |
| `world_timers_reset(mask)` | worker | reset open-world cooldown timers: `1` gang hideouts, `2` vehicle fences (sale cooldown + daily cap), `4` vendor restock, `8` all; returns the number reset (0 or more) or a negated `KEROSENE_*` on error; `-KEROSENE_ERROR` until the timer map exists for this build |
| `body_shape_info(&info)` | UI | the player's non-story model, its Body Shape profile and whether the ped has body controls: `KeroBodyShapeInfoV1` |
| `body_shape_control(index, &ctl)` | UI | one of the 35 body controls: id, group, kind, label, range, `present`, the profile's percent value (`KeroBodyControlV1`) |
| `body_shape_set(index, percent)` | UI | set and save the current non-story model's profile value (clamped; all zero drops the profile) |
| `body_shape_reset(all)` | UI | clear the current model's profile (`all` 0) or every model's (`all` 1); story-body settings are not touched |
| `takeover_info(&info)` | UI | the remembered Model Changer takeover (model, label, pieces, Auto-Resume): `KeroTakeoverInfoV1` |
| `takeover_remember()` | worker | remember the player's current non-story model and exact outfit in `takeover.ini` (captures the outfit: post it) |
| `takeover_forget()` | UI | forget the remembered model and outfit (Auto-Resume setting kept) |
| `takeover_set_auto(on)` | UI | turn Auto-Resume (0/1) on or off; it applies from the next save load |
| `takeover_resume_now()` | UI | queue a worker job that brings the remembered model and outfit back now |
| `body_shape_copy_from_ped(source, &info)` | UI | copy another living human ped's absolute body controls onto the story character played now (`KeroBodyCopyV1`) |
| `body_shape_copy_nearest(radius, &info)` | UI | copy the nearest living human ped within 1-50 m (not you, your story character or a bodyguard) |
| `body_shape_copy_info(&info)` | UI | the story character's stored exact body copy (flags, copied count, source model/label): `KeroBodyCopyV1` |
| `body_shape_copy_clear()` | UI | drop the story character's exact body copy and its source; their own body goes back |
| `world_ped_limit()` | UI or worker | the active per-addon owned-ped cap (default 48, configurable 8..512); 0 when `ctx` isn't an active addon |
| `body_shape_model_count(filter, &count)` | UI or worker | how many Model Changer ped catalog entries match `filter` (null/empty: all; rejected and duplicate models excluded) |
| `body_shape_model_info(filter, index, &info)` | UI or worker | one catalog entry: model key, state, name, label, category, index and filtered total (`KeroBodyModelInfoV1`) |
| `body_shape_copy_from_model(model, radius, &info)` | UI | copy the absolute body controls of the nearest live NPC of that catalog model within `radius` m (0 = 50 m) onto the story character (`KeroBodyCopyV1`) |
| `wanted_state_get(&state)` | UI or worker | the player's wanted state: the wanted stars, the law's wanted score and the red heat stars (`KeroWantedStateV1`); keeps a low-priority look for the heat records going while it is called |
| `spawn_vehicle_crew_model(model, at, heading, crew, crew_model, &vehicle, peds, peds_cap)` | worker | `spawn_vehicle_crew` with every crew ped made with the explicit model `crew_model` (a model key, not a category) |
| `spawn_air_crew_model(model, at, heading, crew, crew_model, &vehicle, peds, peds_cap)` | worker | `spawn_air_crew` with every crew ped made with the explicit model `crew_model` (a model key, not a category) |
| `spawn_boat_crew_model(model, at, heading, crew, crew_model, &vehicle, peds, peds_cap)` | worker | `spawn_boat_crew` with every crew ped made with the explicit model `crew_model` (a model key, not a category) |

`world_ped_limit()` takes no out pointer and never waits (`KEROSENE_OK`-style codes are not used: it returns the
cap itself, 8..512, default 48, or 0 when `ctx` isn't an active addon). It reports the value set in
Settings > Advanced > Addon Settings > Limits > Max World Peds (`addon_max_world_peds`): how many peds one addon
may own at once through the World API (spawned peds, vehicle, boat and air crews, and adopted peds). Over the cap
the calls return `KEROSENE_LIMIT`.

**Model catalog body copy (fork ABI minor 10).** `body_shape_model_count`, `body_shape_model_info` and
`body_shape_copy_from_model` (appended after `world_ped_limit`) let an addon show the Model Changer's ped catalog
and copy one chosen model's body controls onto the story character. The catalog is `models::list(PEDS)` read live
(`peds.txt`, its built-in copy and ped lines active addons added): key 0 is skipped, each model key is listed once
(first occurrence wins), and models the game rejected (`state -1`) are never enumerated; order is deterministic,
lowercased internal name, then lowercased label, then model key. `filter` is null or empty for every model,
otherwise a case-insensitive substring matched against the internal model name, its display label (`peds::nameOf`)
and its category. `KeroBodyModelInfoV1` carries `size`, `index` (0-based place in the filtered list), `total` (how
many entries the filter matches), `reserved` (0), `model`, `state` (1 the game accepts the model, 0 not checked
yet), `name[64]` (internal name), `label[96]` (display name, the game language's when one exists) and `category[64]`;
text that doesn't fit is cut at a UTF-8 character boundary and NUL-terminated. These two calls are UI-fiber (also
fine from a worker job) and read-only: `body_shape_model_count(filter, &count)` returns `KEROSENE_NOT_ACTIVE` before
`out_count` is read or written, `KEROSENE_BAD_ARG` (untouched) for a null `out_count`, else `KEROSENE_OK` with the
count; `body_shape_model_info(filter, index, &out)` returns `KEROSENE_NOT_ACTIVE` before `out` is touched, leaves a
null or short `out` untouched with `KEROSENE_BAD_ARG`, and otherwise writes a valid zeroed `KeroBodyModelInfoV1`
with `size`, `index` and `total` filled on every later return: `KEROSENE_BAD_ARG` when `index` is outside
`0..total-1`, else `KEROSENE_OK` with `model`, `state`, `name`, `label` and `category`.

`body_shape_copy_from_model(model, radius, out)` is a UI-fiber call (like `body_shape_copy_from_ped`, no waits; no
helper ped is spawned) that copies onto the story character played now (Jason or Lucia only) the absolute
body-control values of the **nearest live NPC of that catalog model already standing within `radius` metres** of
the player: `radius` 0 means the default 50 m, otherwise it must be finite and 1..100 m (`KEROSENE_BAD_ARG`), and
model 0 is `KEROSENE_BAD_ARG`. Candidates come from `game::nearbyPeds` (at most 128 scanned): only peds whose model
is `model`, excluding you, your hidden story character, bodyguards, dead or dying peds, ragdolling peds and
non-human peds. Matching peds are tried nearest first through the same core copy as `body_shape_copy_from_ped`; a
matching ped with no body-control store or no control the character's store also has is skipped and the next
matching ped is tried; the first success wins and fills `KeroBodyCopyV1` (`copied` > 0, `clamped`, `skipped`,
`source_model` = the chosen model key, `source_label` = `peds::nameOf(model)`). `KEROSENE_ERROR` when no live human
NPC of that model is within `radius` ("no live NPC with that model nearby") or none had body controls this
character also has; `KEROSENE_UNSUPPORTED` when the body-shape runtime isn't available, the model key isn't a ped
model in this game build, or the player isn't the story character now (transformed, loading, switching,
cutscene-faded, dead); throttling, identical-copy no-ops, failure log rate limiting and the storage/persistence
are exactly those of `body_shape_copy_from_ped`. The values copied are that live NPC's current raw control values
at the moment of the call (not a fresh model's defaults or rest pose), so an animation moving those controls is
copied as seen; an animal or other model without usable body controls fails with `KEROSENE_UNSUPPORTED` (not a ped
model) or `KEROSENE_ERROR` (no shared controls). Output buffer contract is the same as the other copy calls:
`KEROSENE_NOT_ACTIVE` first with `out` untouched, `KEROSENE_BAD_ARG` untouched for a null or short `out`, otherwise
a valid zeroed `KeroBodyCopyV1` (size set) on every return, filled on `KEROSENE_OK`.

**Wanted state (fork ABI minor 11).** `wanted_state_get(ctx, &state)` (appended after `body_shape_copy_from_model`)
fills `KeroWantedStateV1`: `size`, `wanted`, `score`, `heat`, `flags`. `wanted` is the wanted stars the game shows
now (`PLAYER::GET_PLAYER_WANTED_LEVEL`; the player ped is asked first, the player index as a fallback), 0 none:
this counts the white, flashing, grey and hollow white wanted stars. `score` is the law's wanted score
(`LAW::GET_WANTED_SCORE`, asked the same way), 0 none: it can be above 0 while `wanted` is still 0 (a crime
reported, the suspect unknown, police on the way, the stars still hollow white) and while the stars are up, so an
addon can react to those states before the wanted level counts them. `heat` is the highest red heat tier in
Kerosene's police records known now, 0..6 (up to 6: the red heat stars under the minimap while the stars are on,
solid, and while the heat drains, hollow; the same records Clear Heat and the icon switches use), 0 none known, -1
not known yet or not supported. `flags` is `KEROSENE_WANTED_HEAT_LOOKING` (1: the heat records are not known yet and
a look for them is under way or comes next; `heat` is -1) and/or `KEROSENE_WANTED_HEAT_UNSUPPORTED` (2: heat is not
available on this game build, not 1.0.2.1; `heat` is -1 and no look is started). With neither flag set `heat` is
known (0..6). The call is UI fiber or a worker job, is read-only and never waits. While an addon keeps calling it,
Kerosene looks for the police records on its own (the same search Clear Heat uses: the game's pages in memory, on a
low-priority thread of its own, never on the call): a search is started at most every 4 s while `wanted` or `score`
is above 0 and for 15 s after they drop to 0 (the records appear as the stars turn red); with no known records and
no heat to look for it stops until the wanted level or score comes back. Automatic searches that find no records
are logged at most once a minute; Clear Heat and the icon switches and their logs are unchanged. Once records are
known `heat` is read live on every call and falls back to 0 (dropping the records) when the game ends the heat.
A worker job gets the last state the UI fiber read (at most a frame or two old) and still stamps the watch. On a
build other than 1.0.2.1 `heat` is -1 with `KEROSENE_WANTED_HEAT_UNSUPPORTED` and nothing is searched. Out contract
as the other sized structs: `KEROSENE_NOT_ACTIVE` first with `out` untouched (even null); otherwise a null `out` or
`out->size` below `sizeof(KeroWantedStateV1)` (and not 0) returns `KEROSENE_BAD_ARG` untouched; otherwise `out` is
zeroed with `size` set and filled, returning `KEROSENE_OK`.

**Crew with an explicit crew model (fork ABI minor 12).** `spawn_vehicle_crew_model`, `spawn_air_crew_model` and
`spawn_boat_crew_model` (appended after `wanted_state_get`) are worker-only forms of `spawn_vehicle_crew`,
`spawn_air_crew` and `spawn_boat_crew` that take `crew_model` instead of the crew `category`: a model key (resolved
like the vehicle/aircraft/boat `model` argument) used for every crew ped of that call. A 0 or unknown `crew_model`
returns `KEROSENE_BAD_ARG`, and a crew model that does not load in 5 s returns
`KEROSENE_ERROR`, both before anything is spawned (the crew model is loaded first and released once the crew is
seated). Everything else is the category calls: same worker and context checks, vehicle and owned-ped caps
(`KEROSENE_LIMIT`), argument and out-pointer rules, `peds_cap`, placement (ground snap, altitude or water surface),
mission entity / engine / velocity setup, `out_vehicle` and `out_peds` handles, ownership and post-spawn behaviour.
The category calls are unchanged.

`spawn_ped` takes a model key, or `1..KEROSENE_CATEGORY_ANIMAL` to use a default model for that category.
`spawn_vehicle_crew` makes a vehicle and puts crew in its seats; its `category` picks the crew model. Handles are
opaque 16-byte entity references (`KeroHandle`): compare and pass them back, never store them across a reload.

Everything an addon creates is owned by it and is capped at **48 peds (the default; configurable 8..512 in
Settings > Advanced > Addon Settings > Limits > Max World Peds), 12 vehicles, 16 sides and 64 blips**. Over a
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
on the World API `world.peds` / adopted peds), as long as that ped is alive and yours. These five calls were appended to the end of the table; `KEROSENE_API_HAS`
finds them and the fork's ABI minor is 6.

**Item giving.** `item_give(item, count)` (appended after `ped_ammo_set`; fork ABI minor 6) gives `count` (1..99) of the
game item hash `item` into the player's inventory (Jason or Lucia) through the same purchase transaction the Item
Spawner uses, and marks it found in the game's collection. It returns `KEROSENE_OK`, `KEROSENE_BAD_ARG` for a count
outside 1..99 or an item not in Kerosene's item list, `KEROSENE_NOT_IN_JOB` outside a `post_job` worker, and
`KEROSENE_ERROR` when the game refused (or keeps no inventory for the current character). It waits on the game, so
post it; do not call it from the UI fiber or a tick.

**World timers.** `world_timers_reset(mask)` (appended after `item_give`; fork ABI minor 6) resets open-world cooldown
timers. `mask` is a non-zero combination of `1` (gang hideout respawn timers), `2` (the vehicle-fence sale cooldown
and its daily cap), `4` (vendor restock timers) and `8` (all groups, the same as `1|2|4`); a mask of 0 or with any
other bit set is `KEROSENE_BAD_ARG`. It returns the number of timers and counters reset (0 or more); on an error it
returns the `KEROSENE_*` code **negated** like `vehicle_unload` (`-KEROSENE_NOT_ACTIVE`, `-KEROSENE_BAD_ARG`,
`-KEROSENE_NOT_IN_JOB`, `-KEROSENE_ERROR`), so test for a negative value. Worker fiber only (`-KEROSENE_NOT_IN_JOB`
from the UI fiber or a tick): post it. **Not mapped yet:** no timer address has been found for game build 1.0.2.1
(`1794606036`), so `src\worldtimers.cpp` has an empty timer table, logs one throttled `worldtimers:` line per second,
touches nothing and returns `-KEROSENE_ERROR` for every mask. A live-session discovery pass fills the table; the
addon side (`kerosene-worldtimers`) already calls it and reports "not available" until then.

**Body Shape for non-story models (fork ABI minor 7).** Body Shape (Wardrobe > Body Shape) keeps working on Jason and
Lucia only; for the other human ped models the player can become through Model Changer > Become Them, `body_shape_*`
(four calls appended after `world_timers_reset`) keeps a per-model profile of the 35 body controls (`kControls` in
`src\bodyshape.cpp`: no face, fit, bounce, size or standing, and no pose hooks). Profiles live in `bodyshape.ini`
under `model.<16-hex model key>.name` and `model.<16-hex model key>.body.<control key>` (a distinct key scheme that
never collides with `jason.*` / `lucia.*`; zero or absent means no profile and nothing is written), at most 256
models (a new model beyond that is refused with `KEROSENE_ERROR` and logged; the saved file skips extra keys the
same way). Profiles are settings like `jason.*`/`lucia.*`: `bodyshape::off()` (Unload Kerosene) puts the current
ped's own body back but keeps them, and only `body_shape_reset(all=1)`, `bodyshape::resetAll()` (Reset Characters /
Reset Kerosene) and Reset Kerosene's move of `bodyshape.ini` aside clear them. When the player is a transformed
non-story human ped (`PED::IS_PED_HUMAN`, not an animal model, not a lead model) with a non-zero profile, the ped's
own body values are read fresh from its body-control store before the first write (never saved) and only controls
that ped's store actually has (male/female differences) are changed. The base read waits for a newly created ped's
store values to fill in (up to 2 s after the ped was first seen, e.g. right after `setPlayerModel` / Become Them),
so nothing is written before the ped's own base is captured. The ped is identified by its pointer, its Entity
Component Store id and its handle, so a new ped at a reused address or handle (same model) gets its own base read
and its own writes instead of inheriting the old ped's. The same game-reset handling as Jason and Lucia applies
(values the game keeps resetting are left to the game after 45 fights in 3 s; a held value is written back when it
changes: the fight counter and let-go list start over when a profile value is set, a model's profile is reset, or
Reset Kerosene runs), and the ped's own base is restored when the profile is reset or emptied, the model or ped
changes, or the player is unloaded (`bodyshape::off()`). A profile is not shared with the story Shape. All four calls
are UI-fiber only (no waits; the setting is applied on the next frame) and return `KEROSENE_OK`, `KEROSENE_BAD_ARG`,
`KEROSENE_UNSUPPORTED` or `KEROSENE_ERROR` (no body-shape runtime, core fault): `body_shape_info(out)` fills
`KeroBodyShapeInfoV1` (`size`, `flags` `KEROSENE_BODYSHAPE_*`, `model`, `model_name`, `controls` 35,
`controls_present`, `active`, `body_fat`, `body_muscle`); on the story character `flags` has
`KEROSENE_BODYSHAPE_STORY` and the setter calls return `KEROSENE_UNSUPPORTED` (tell the player to use Wardrobe >
Body Shape). `body_shape_control(index, out)` fills `KeroBodyControlV1` (`size`, `index`, `game_id` the control's
"more" id, `group` 0-5, `kind` 0 shape / 1 fat / 2 muscle, `has_less`, `present`, `value`, `lo`, `hi`, `label`);
`has_less`/`lo` describe the actual single/paired clamp for the player's ped now (`has_less` 1 and `lo` -100 only
when the control has a "less" pair and the ped's store carries it; otherwise 0 and -50), and `present` and `value`
describe the player's ped and profile now (0 on the story character or with no profile) while the descriptor is
always filled. `body_shape_set(index, percent)` clamps to `lo..hi` (paired -100..150, single -50..150, same rule on
the saved-file load), remembers and saves it (about a second later, or on Unload); all controls zero drops the
profile and the ped's own body goes back. `body_shape_reset(all)` clears the current model's profile (`all` 0) or
every model's (`all` 1). `KEROSENE_UNSUPPORTED` also covers an ineligible model or a ped whose store lacks the
control; `KEROSENE_ERROR` means no player ped yet, 256 profiles already kept, or a core fault. The UI for these is
the addon's own (Kerosene's core menus have no model-profile rows; StatEditor 0.2.0 calls them for "Remembered
Takeover").

**Remembered Model Changer takeover (fork ABI minor 7).** `takeover_*` (five calls appended after the `body_shape_*`
four) remembers the non-story model and exact outfit the player became (the Saved NPCs capture and `Outfit` encoding,
in its own file `Kerosene\takeover.ini`: `remember.model`, `remember.label`, `remember.outfit`, `remember.pieces`,
`auto`; it never occupies a Saved NPC slot). The player must be a transformed non-story human ped model: on Jason or
Lucia `takeover_remember` returns `KEROSENE_UNSUPPORTED` and changes nothing. Auto-Resume is off by default
(`auto=0`). `takeover_remember` is a worker-fiber call only (`KEROSENE_NOT_IN_JOB` outside a `post_job` job: the
capture may learn the model's looks and takes a few seconds); it re-checks after the capture that the player is
still the same ped, alive, transformed and in that model before keeping anything (`KEROSENE_UNSUPPORTED` /
`KEROSENE_ERROR` with nothing changed otherwise). `takeover_forget`, `takeover_set_auto`, `takeover_resume_now` and
`takeover_info` may be called from the UI fiber (or a worker job) and do not wait. `takeover_info(out)` fills
`KeroTakeoverInfoV1` (`size`, `flags` `KEROSENE_TAKEOVER_REMEMBERED`, `_AUTO`, `_TRANSFORMED`, `_PLAYING`, `model`,
`model_label`, `outfit_pieces`, `auto_resume`). `takeover_forget` clears the remembered record and keeps the
Auto-Resume setting (it notifies the player only when a record was actually remembered; a no-op forget only saves);
`takeover_set_auto(on)` saves `auto` (0/1, anything else is `KEROSENE_BAD_ARG`), rolls the change back and returns
`KEROSENE_ERROR` if `takeover.ini` couldn't be written, and applies from the next save load only; `takeover_resume_now`
queues a worker job that brings the remembered model (and outfit through the Model Changer's own
`wardrobe::becomeIn` path; model only when the outfit is empty) back now, and returns `KEROSENE_ERROR` when nothing
is remembered, the model is not a ped model in this build, or the job queue is full; its message points at the
caller's Remember action (no core menu has such a row).

**Auto-Resume** runs at most once per save load. A load is a loading-screen fade during which the player ped is gone
or which ends with another player ped (the in-place Jason/Lucia lead swap has no fade), or the first player ped of a
Kerosene start; a fade during which the player was dead/dying (a death and respawn) is not a load, and Kerosene's own
restores (Phone Guard, death, Failsafe, recovery, consensual swap) happen in the world without a load fade, so they
never start a second automatic resume. While `remember` and `auto` are on and the current load has not been
handled: the story character is in control (`!game::transformed()`, `game::lead() >= 0`, a live non-dead non-dying
player ped), the game has been settled for 4 s, no worker job is running, the screen is not faded or switching, no
cutscene is playing (`IS_CUTSCENE_PLAYING`, hash `0x991549DE4D64762A`, when the game has the native), no
mission/activity is running or missions can't be read (`weatherfix::missionNow()` must be 0; 1 and -1 both mean not
now), and the Phone Guard phone task is not active, the tick queues the resume once for that load (marking it
handled). The worker job re-checks that same predicate at its top before switching (and still waits up to 10 s for a
load/switch to end), so a mission, cutscene, phone or death that began in between skips it (not counted as a
failure). Turning Auto-Resume on in `takeover_set_auto`, `takeover_remember`, `takeover_resume_now`, or having it off
during a load's tick, marks the current load handled: enabling it mid-session applies from the next save load only.
A manual `takeover_resume_now` is never blocked by this (and consumes the current load's automatic try). Failures:
an automatic resume that fails (switch refused, model not a ped, player became another model) or that is undone
right after (back on the story character within 15 s, e.g. Failsafe or the game) counts; 3 consecutive failures
switch Auto-Resume off (saved to `takeover.ini`, logged and notified) so such a model isn't retried on every load.
An automatic resume that sticks for 15 s, or turning Auto-Resume on again, resets the count. Manual resumes and
skipped (not-now) tries don't count. **Explicit Restore Original Character** clears the remembered takeover (and
exact outfit) so it does not come back on the next load; the game's own restores (Phone Guard, death, Failsafe, the
story's switches) do not clear it. **Reset Kerosene** (Reset Settings to Defaults / Reset Everything) moves
`takeover.ini` aside with the other settings files, clearing the remembered record and Auto-Resume.

**Exact body copy onto the story character (fork ABI minor 8).** `body_shape_copy_from_ped`,
`body_shape_copy_nearest`, `body_shape_copy_info` and `body_shape_copy_clear` (appended after
`takeover_resume_now`) copy another living human ped's absolute body-control values onto the story character the
player is playing now (Jason or Lucia only; `copy_from_ped` and `copy_nearest`: `KEROSENE_UNSUPPORTED` when
transformed, loading, switching, a cutscene-faded screen, or dead; `copy_info` and `copy_clear` work then). They
are UI-fiber calls (no waits; `KEROSENE_NOT_ACTIVE` when the addon is not running) and all memory reads go through
the Body Shape core's SEH-guarded paths (`g_coreFault`, same as the other `body_shape_*` calls).

Output buffers: `out` must be non-null with `out->size` 0 or at least `sizeof(KeroBodyCopyV1)`; otherwise the call
returns `KEROSENE_BAD_ARG` and does not write `out` (`copy_from_ped` checks this before the source).
`KeroBodyCopyV1`: `size`, `flags` `KEROSENE_BODYCOPY_*` (`SUPPORTED` 1 runtime works, `READY` 2 the player is the
story character and can be copied onto now, `ACTIVE` 4 an exact copy is stored for the story character, `EXACT` 8
stored as absolute control targets), `copied` (stored controls in `copy_info`; controls set by this call in the
copy calls), `clamped` (source values clamped into -0.5..1.5; copy calls only), `skipped` (source controls the
character's body store lacks; copy calls only), `reserved` (0), `source_model`, `source_label[64]` (display name, at
most 63 chars). `KEROSENE_NOT_ACTIVE` is returned first, before `out` is read or written (a null or stale `out`
is left untouched). Otherwise, whenever `out` is valid (non-null, `out->size` 0 or large enough) it is left a
valid zeroed `KeroBodyCopyV1` with `size = sizeof` on every other return, `KEROSENE_BAD_ARG` (bad radius) and
`KEROSENE_BAD_HANDLE` included; only the success paths fill the fields above.

`body_shape_copy_from_ped(source, out)` validates `source` through its `KeroHandle` (`KEROSENE_BAD_HANDLE` when it
is not a live ped now) and refuses (`KEROSENE_ERROR`) the player ped, the hidden story ped, a dead or dying ped, a
ragdolling ped, a non-human ped, or a ped with no body-control store / no controls the story character's store also
has ("nothing to copy"); the source is left untouched. It reads both ped body stores live at the moment of the call
(raw control values, only the 35 `kControls` ids), copies every source control the character's store has and is
finite, clamps values to -0.5..1.5, counts the rest as `skipped`. The values are the source's live frame values,
not a rest-pose snapshot: a living ped in an animation that moves these controls (stumbling, climbing, falling) is
copied as seen; dead, dying and ragdolling sources are refused. On success the character's stored exact copy
(`Shape::abs` + source) is replaced, every body percent slider (`body[]`) is zeroed so the copy replaces them, the
character's `base` and `own` size are kept (they are the restore target), and the settings are saved to
`bodyshape.ini` with the usual debounce and marked dirty (`failsafe::beforeChange("Body Shape")`); the core first
syncs its per-ped tracking to the ped played now, so a freshly made copy is never judged against a stale ped on the
next tick. `body_shape_copy_nearest(radius, out)` does the same with the nearest living, non-ragdolling human ped
within `radius` metres (`KEROSENE_BAD_ARG` unless finite 1..50), skipping the player, the hidden story character,
bodyguards, dead and ragdolling peds (`KEROSENE_ERROR` when nobody qualifies); it then calls the same core copy.

Polling and limits: a copy identical to what is already stored (same values, source label and model, no body
slider set) is a no-op returning `KEROSENE_OK` with no save, no touch, no fight/let-go reset and no log, so an
addon may poll it every frame. A copy that changes what is stored is written at most once per 0.25 s: a changed
copy arriving within 0.25 s of the previous changed one is refused with `KEROSENE_ERROR` ("try again") and nothing
is touched; manual calls and the first copy are unaffected. Failure logs from these calls are written at most once
per 2 s per call and no notification is raised.

Storage: `<who>.abs.<8-hex control id>=<float>` per copied control id (both `more` and `less` ids of the 35
controls), `<who>.copy_source>=<label>` and `<who>.copy_model>=<16-hex model key>`, under the same
`jason.*`/`lucia.*` scheme as body/face/fit/bounce/base in `bodyshape.ini`. On load only exact 8-hex known control
ids are accepted, values are clamped to -0.5..1.5 and non-finite ones skipped (128 entries cap); `copy_source` is
cut at 63 chars and `copy_model` must be exactly 16 hex digits (else 0); an empty `abs` drops the source fields,
and saving writes no copy keys when none is stored.

Persistence and lifecycle: the exact copy is a setting per story character, like the body sliders and non-story
model profiles. It survives relaunch, save load, death/respawn/rebuild and Jason<->Lucia switches; coming back to a
character applies its stored copy again, and no character switch or ped change drops a stored copy. The runtime
tracking (what was written to which ped, fight/let-go state, base-read flag) is reset when the ped or character
changes: the ped tracked before gets its own body back first when it is still the same live ped (the shared ped
now, or the hidden lead resolved through its saved ped handle and Entity Component Store id), and the new ped then
re-reads its own base and gets its character's stored copy, sliders and profile applied. A copy is cleared only by
Reset Body or Reset Everything in Wardrobe > Body Shape, `bodyshape::resetAll()` (Reset Kerosene, which also moves
`bodyshape.ini` aside), or per control by moving a body slider for that control (Wardrobe > Body Shape; a Body
Fat/Muscle macro or Random Body drops the controls it sets), where both the `more` and `less` ids go and the
source label/model are cleared when no copied controls remain. `bodyshape::off()` (Unload, Reset Kerosene) puts the
ped's own body back as before but keeps the stored sliders, exact copies and model profiles saved in
`bodyshape.ini`; it does not erase the exact copy.

Applying: the copy values are absolute raw targets (`[-0.5, 1.5]`) written to the ped's body-control store every
tick through the existing apply path (same fight counter, 45-in-3 s let-go and dirty reset, base restore and
failsafe handling); controls not in the copy keep the existing slider/base behavior. A copied control that the game
keeps setting back and Body Shape leaves to the game (let-go) is no longer forced each tick but stays stored and is
still counted in `copied` (and `copy_info` keeps reporting `ACTIVE` | `EXACT`), because the stored copy itself is
unchanged; moving a slider on that control, Reset or a re-copy replaces it. While transformed the copy stays stored
(not applied on the hidden ped) and is applied again when the same story character is played again.

`body_shape_copy_info(out)` fills `out` with the stored state and changes nothing; it needs no live target, so it
works while dead, loading, transformed, during a cutscene fade or while switching. Its subject is the story
character the player is playing now (`SUPPORTED` | `READY`); when the player is not the story character now,
`READY` is clear and the subject is the story ped known (`game::basePed()`), else the last story character
identified this session. `ACTIVE` | `EXACT` with `copied`, `source_model` and `source_label` are reported when that
character has a stored copy (after a fault, only the last known character is used). `body_shape_copy_clear()` is
state-only too and needs no live target (works while dead, loading, transformed, faded or switching); it drops the
stored copy and source of the same character `copy_info` names, and the character's own body returns on the next
tick. When no story character can be named at all (never identified this session, e.g. transformed with no story
ped), it clears both characters' stored copies. `KEROSENE_OK` is also returned when nothing was stored;
`KEROSENE_UNSUPPORTED` only when the Body Shape runtime is not available on this build.

Menu note: while a copy is active the Body Shape percent sliders for the copied controls have no effect on the body
(the copy's exact absolute targets win and the stored percents were zeroed); the open menu is not refreshed and
may show those sliders at 0 or their previous position until it is reopened, while `body_shape_copy_info` reports
`ACTIVE` | `EXACT` throughout and is the reliable poll for "a copy is active". Reset Body, Reset Everything or moving a slider on that control ends the copy.

**Ped ammo (emulated).** `ped_ammo_get` and `ped_ammo_set` (appended after `ped_release`) are the finite-ammo pair
for an owned ped (World API, adopted, or one spawned with `spawn_ped`). No native on game build 1.0.2.1 reads or sets
a ped's rounds: the read (`GET_PED_AMMO_BY_TYPE`) is recorded stale, the empty-all native does nothing, the set-by-type
native ignores lower values, and `SET_AMMO_IN_CLIP` crashes the game (issue #115). So Kerosene counts the rounds
itself, and the number is an **estimate**: after `ped_ammo_set(..., KEROSENE_AMMO_FINITE)` puts the ped "on the books"
with `total` rounds for one weapon hash (0 = the gun in hand at set time, or the first gun it draws), Kerosene polls
that ped every ~0.1 s, reads two guarded things (IS_PED_SHOOTING and the weapon in hand), and takes off one round per
shot edge plus a typical fire rate while the ped keeps shooting (handgun 3/s, SMG/rifle/MG 8/s, shotgun 1.2/s, sniper
0.7/s, launcher one per shot, anything else 4/s). `ped_ammo_get` returns that estimate while the ped/weapon is tracked
and `KEROSENE_UNSUPPORTED` (return code 11 in this fork) when it is not. The ped also gets `SET_PED_INFINITE_AMMO_CLIP FALSE`
(a ped's normal setting). With `KEROSENE_AMMO_STRIP_WHEN_EMPTY` (flag 2) the ped's carry class for that gun is removed
once the estimate reaches 0, so it falls back to his other guns, melee or unarmed; without the flag the count just
sits at 0. A `ped_ammo_set` of 0 rounds with `KEROSENE_AMMO_STRIP_WHEN_EMPTY` is spent for that gun at once: the next
poll (about 0.1 s) removes the ped's carry class for that gun through the strip job, which runs only while the ped
still has that weapon hash (a guarded HAS_PED_GOT_WEAPON check: when the ped no longer has the hash nothing is
removed; when the read is unavailable nothing is removed and the strip is retried once a second). The tracker keeps one entry per ped: a new `ped_ammo_set` for the same ped replaces its earlier entry,
whatever gun that counted. A spent entry (0 rounds, stripped) is not refilled by a set for that same gun: any later
`ped_ammo_set` for that same hash answers `KEROSENE_OK` and leaves the spent entry unchanged (the total and flags
given are ignored and the entry stays spent at 0); to resupply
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
something to hide behind within 3 m (`NEAR_COVER`, hard). With `AVOID_ROOF` and a known player, every ring fallback
point and every one of up to 8 random 1.5-4 m scatters within 60 m of the player must pass the same roof/interior
check and have a ground Z answer (a failed ground snap is rejected there, not left at the query's Z); near the
player the scatter also keeps apart from remembered points and the player. When none does, `find_spawn_point` and
`spawn_ped_placed` return `KEROSENE_NOT_FOUND`, place and remember nothing, and log a rate-limited `world: no safe
spawn point` line with the reject tally. Fallbacks beyond 60 m (accepted as before) and queries without `AVOID_ROOF`
keep the old fallback. `PREFER_COVER` (32, soft, foot only) instead scores up to six
valid candidates: a candidate is covered when a chest-height (~1.0 m) line-of-sight probe toward `cover_from` hits
something 0.5-4 m away, with partial credit when a second crouch-height (~0.5 m) probe hits within 4 m. The best covered
candidate wins (`pavement+cover` in the log, with its cover distance and probes used); with none covered, `PREFER_COVER`
returns the best normal candidate (`pavement (open)`) and never fails the query, while `NEAR_COVER` alone keeps its hard
rejection. Placement probes have their own budget of twelve per query (six candidates, chest plus crouch), separate
from the climb LOS throttle, are SEH-guarded, and share the session fault kill switch. Each addon keeps running covered
and open result counters.

**Indoor floor placement (fork minor 20; unverified in game).** For an `AVOID_ROOF` foot query with a known player
under a roof (the host's roof test: the z=1000 ground probe is above the player's origin by more than 2.5 m) the street
ring would only find the roof, so the host looks for the player's own floor instead. The decisions live in
`src/indoor_spawn.h` (pure logic, checked by `tests/indoor_spawn_test.cpp`).

- **Gate.** Roof overhead and the interior vote says inside (`positive`): only the indoor search and, for war queries,
  the street fallback run; the old ring, ring fallback and scatter accept nothing, because their roof/interior check
  cannot tell outdoor pavement from an indoor point when the player's id is 0 or came from the roof fallback. Roof
  overhead and the interior vote says outside (a bridge, a tree, an awning, a building with no interior id): the old
  search runs first exactly as before; if it fails, the indoor search follows, then the war street fallback, before
  `KEROSENE_NOT_FOUND`. With `KEROSENE_SPAWN_NO_STREET_FALLBACK` that case also goes straight to the indoor search (the
  old ring would accept unconfirmed pavement). Outdoor, road and water queries never enter any of this; far points
  beyond 60 m keep the old acceptance for war queries.
- **Changes during a search.** A walking player does not abort: after each frame wait the player's new position is
  taken over (silently up to 1.5 m, at most twice for a larger jump, the floor and the building being unchanged),
  collected cover candidates are dropped on any move. If the addon is deactivated, the host unloaded, the player
  killed or replaced, or the player's floor/building verdict changed, the search stops at once: nothing is placed,
  remembered or logged as "no safe spawn point"; `KEROSENE_NOT_ACTIVE` is returned for deactivation, otherwise
  `KEROSENE_NOT_FOUND` with a rate-limited "placement search ... interrupted" line. After the search returns,
  `spawn_ped_placed` checks the addon is still active before creating the ped. Nothing is created after a cover
  scoring pass of a stopped search. The street fallback uses the player's current position and feet height after
  any re-base. Each phase-1 candidate missed as `near` spends no game call and does not count toward the frame
  yield.
- **No phase-1 miss memory.** Each search samples its own ring; nothing remembered from an earlier search (another
  faction's, an ally call's) skips sampling.
- **Feet.** A ped's origin is 1.0 m above its soles. The player's floor is a ground probe started 1.5 m above the feet
  under the player when it answers within 1.5 m, otherwise the sole height. Every candidate floor comes from
  `engine::world::groundZFrom` (the ground native started at feet + 1.5 m instead of z=1000; read-only, fault-guarded)
  and must be within 1.5 m of the player's feet (`no floor` when unanswered, `height` when another level).
- **Separation.** Indoors the outdoor 64-point memory is not used. A candidate is `near` when a live nearby ped or an
  indoor placement of the last 5 s stands on the same level (its origin within 1.5 m of the candidate floor) nearer
  than min(max(`min_separation`, 1.2 m), 2 m).
- **Evidence** that the candidate is in the player's building: the player's own interior id reported at the candidate
  (a trusted id only, no shape test); or a clear chest-height line from the player together with either an interior id
  at the candidate (another room with its own id) or a roof overhead there (z=1000 probe at least 2.2 m above the
  candidate floor: id 0 under a roof, or interior natives that faulted). Otherwise `interior`. Only a finished shape
  probe (status 2) counts; a pending one (0 or 1) is never clear and shows as `blocked` or as an unfinished ray.
- **Standing room:** one vertical headroom probe (0.35..1.85 m) and four horizontal chest-height wall rays 0.5 m long;
  a headroom hit or an unanswered headroom probe is `blocked`, and so are three of four rays touching within 0.4 m (an
  unanswered ray counts as touching). `OUT_OF_SIGHT` and the hard `NEAR_COVER` check still apply. Under the
  roof-but-not-inside gate an `AVOID_ROAD` query also rejects near and level-floor steps within 4 m of a vehicle
  node (allies on a road under a bridge); with a trusted interior id the node is not checked.
- **Phases.** 1. The requested ring around `centre` (same golden-angle geometry; `PREFER_COVER` scores up to six
  candidates with the 12-probe cover budget, after which the engine probe counter is re-armed to what is left). Phase
  1 may spend at most 24 of the 60 probes (36 are reserved for the near steps). Methods "indoor floor",
  "indoor floor+cover", "indoor floor (open)". 2. Near steps around the player, each with a guaranteed probe share
  (12/12/6/6, unspent probes carry forward), its own outer bound around the player (40/14/8/14 m; the line samples stay inside that bound too) and
  its own angle and radius offsets (radius biased toward the inner edge); a step that runs out of its share moves on
  to the next one. Three clearance steps: `avoid_player`, then at most 5 m, then at most 3 m (never under 3 m); eight
  samples along the line toward `centre` and 16-24 around the player per step. Method
  "indoor floor (near player, N m clear)". A fourth step exists only for the roof-but-not-inside gate (bridge,
  awning, tree, building with no interior id) with `KEROSENE_SPAWN_NO_STREET_FALLBACK`: a confirmed floor at the
  player's level with a finished clear chest-height line from the player and the normal headroom and wall checks, no
  roof or interior id needed. Method "level floor in view"; it never applies when the interior id is trusted. In the
  roof-but-not-inside gate the old search also rejects, as `roof`, a point within 60 m whose z=1000 surface lies at
  least 2.2 m above a floor at the player's level found just under it. 3. Street fallback, war queries only: 16 ring
  samples and 8 scatters within 60 m of the player on confirmed street-level ground (z=1000 probe and a probe started
  at feet + 1.5 m agree within 0.75 m, a nearest vehicle node within 10 m horizontally and 1.5 m vertically of that
  surface -- a low roof cannot pass as street even if the ground native ignored the lower probe's start height --
  collision reports no interior there, not in the player's own interior, and with `AVOID_ROAD` not within 4 m of a
  vehicle node, so the AVOID_ROAD band is 4..10 m), respecting `min_separation` and `avoid_player`. `OUT_OF_SIGHT`
  and the hard `NEAR_COVER` check are honoured here too; `PREFER_COVER` is not scored on this fallback, which is then
  named with "(open)". Method "street fallback" or "street fallback (open)". With
  `KEROSENE_SPAWN_NO_STREET_FALLBACK` (bit 64) phase 3 is skipped and the answer is `KEROSENE_NOT_FOUND`. Older hosts
  ignore the bit.

Cost indoors: 60 placement probes plus the 12-probe cover budget; the indoor phases stop 0.25 s before the 0.8 s query
budget when a street fallback may follow; one `WAIT(0)` before every second full candidate, and one after 8 indoor
candidates checked without a shape probe (0..13 frame waits for 48 candidates, at most 14 with the existing collision
waits and the cheap-candidate yields; 4 street-fallback candidates per frame), with the addon, the player and the
building re-checked after each wait and the search stopping without placing if they changed (see Changes during a
search); no collision waits in the indoor phases. The reject tally adds `height`, `interior`, `no floor` and
`blocked` beside the old counts. The ring-fallback nudge applies the roof-but-not-inside gate's roof check to the
nudged point as well. Nothing is placed on a roof, in a wall or on an unconfirmed floor as far as the probes can
tell. Unverified in game.
`KeroSpawnQuery` appends four optional fields for spreading spawns and aiming cover; an older, shorter struct still
works and gets the defaults, each field only read when its struct size covers it. `seed` (0 = Kerosene rotates a
per-addon counter) rotates the golden-angle start and radius fraction so identical queries do not try the same point or
road node first. `min_separation` (0 = 2 m) rejects a point close to one of the addon's last 64 results; `avoid_player`
(0 = 5 m) rejects a point close to the player. Both rejections count as `near` in the log. `cover_from` is the point
cover should face (for example the enemy area); a zero vector uses the `enemy` handle position when set, otherwise the
player. The log line names the method, the final `x y z`, the distance from the centre and from
the player, elapsed time, cover distance/probes and rejection counts, up to four lines a second. `spawn_ped_placed` is
`spawn_ped` with a query; `KEROSENE_SPAWN_USE_PLACEMENT` makes it find a point first, otherwise it spawns at
`query->centre`. When the search falls back to its ring point, `spawn_ped_placed` adds a random 0.5-1.5 m nudge
(checked against the remembered points, the player and, with `AVOID_ROOF`, the roof/interior check and a ground Z
answer whenever the checked point or its nudge is within 60 m, using the same player snapshot the search took)
before creating the ped.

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
calls work on it, and it counts toward the owned-ped cap (default 48; `world_ped_limit()` reports the active value,
`KEROSENE_LIMIT` when full). `despawn` refuses it
(`KEROSENE_BAD_ARG`): use `ped_release`, which restores the original group, clears its tasks, lets go of the mission
flag if you set it, and drops it from your list. A ped that died meanwhile is simply dropped.

Kerosene never deletes an adopted ped. When your addon stops, faults off or reloads, `ped_adopt`ed peds are
released — before your sides are removed — and go back to the world as they were.

### Transport and places

The transport calls append after `entity_height_above_ground`; the World API ABI in this fork is 1.6 (minor 6). As before, an addon finds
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
`addon_log_lines`, `addon_max_data`, `addon_max_spawns` (1-512), `addon_max_world_peds` (8-512, default 48: peds one
addon may own at once through the World API; Limits > Max World Peds), `addon_max_huds` (1-64), `addon_max_textures`
(16-4096), `addon_max_hotkeys` (1-128), `addon_max_services` (1-512), and `addon_disabled=id,id` (the addons you switched off). Values outside the
allowed range are brought back into it when the file is read. Settings > HUD Widgets keeps `hud_enabled`, `hud_scale`
and a `hud_widget.<addon>.<widget>` line per widget the player moved; Settings > Hotkeys > Addon Hotkeys keeps an
`addon_hotkey.<addon>.<hotkey>=Ctrl+R|LB+Y` line per hotkey the player changed (`none` for nothing). Lines of an addon
that isn't installed now stay, for when it's back.

### API versions

The current addon API is **1.3** (`KEROSENE_ADDON_ABI_MAJOR` 1, `KEROSENE_ADDON_ABI_MINOR` 3 in `kerosene_addon.h`).
An addon built for an older API works on every newer Kerosene. Set `abi_minor` to the oldest version you need, and put
anything newer behind `KEROSENE_API_HAS(api, field)`; Kerosene refuses an addon that needs a newer API than it has.

| API | Kerosene | Added |
|---|---|---|
| 1.0 | 0.10.0 | Pages and rows (buttons, switches, numbers, lists, links, live text), changing rows from code, a tick, jobs on the worker fiber, notifications and the log |
| 1.1 | 0.10.0 | Events (`subscribe`), `menu_clear` for lists that change, headings, text prompts, saved values (`item_set_saved`), your data folder, `get_state`, adding vehicles, peds, scenarios and locations to Kerosene's lists |
| 1.2 | 0.12.1 | Spawning vehicles, peds and props through Kerosene's spawner (`spawn_*`, `delete_spawned`), `model_key`, `model_kind`, `get_player_position` (Kyuhl, #102) |
| 1.3 | 0.13.5 | The Workshop (`KEROSENE_ADDON_MANIFEST`, `get_workshop_info`, `open_workshop_page`, `KEROSENE_EVENT_ADDON_UPDATE_READY`). Drawing on the screen: HUD widgets the player places, shapes, panels, text in eight fonts or your own, pictures from files or pixels, clipping, world-to-screen (`hud_*`, `draw_*`, `texture_*`, `font_load`). Hotkeys the player rebinds, reading keys, typed text, the pad and the mouse, and keeping input from the game (`register_hotkey`, `hotkey_*`, `key_state`, `text_typed`, `pad_state`, `mouse_state`, `mouse_in_hud`, `input_capture`, `block_key`). The game's events (player spawned or died, vehicle entered or left, wanted level, missions, saves) and named events with JSON between addons, ViceHook plugins and Lua mods (`emit_event`, `subscribe_named`, `json_get`, `json_quote`, `KEROSENE_EVENT_NAMED`). Services and dependencies: addons that need others, started in order and held back with the reason (`KEROSENE_ADDON_REQUIRES`), functions one addon offers and others call (`publish`, `call`, `call_reply`, `publish_interface`, `get_interface`), finding addons and services (`has_addon`, `addon_info`, `service_info`, `kerosene.addons`), and addons and services coming and going (`KEROSENE_EVENT_ADDON_STARTED`, `_STOPPED`, `_SERVICE_ADDED`, `_REMOVED`) |
| 1.3 + fork minor 6 | 0.14.2-alpha fork | The World API tail after upstream's 1.3 fields: `player_pos` through `world_timers_reset` (see "World API (ABI 1.8 in this fork)") |
| 1.3 + fork minor 7 | 0.14.2-alpha fork | Appended after `world_timers_reset`: `body_shape_info`, `body_shape_control`, `body_shape_set`, `body_shape_reset`, `takeover_info`, `takeover_remember`, `takeover_forget`, `takeover_set_auto`, `takeover_resume_now` |
| 1.3 + fork minor 8 | 0.14.2-alpha fork | Appended after `takeover_resume_now`: `body_shape_copy_from_ped`, `body_shape_copy_nearest`, `body_shape_copy_info`, `body_shape_copy_clear` (exact body copy onto the story character; `KeroBodyCopyV1`, `KEROSENE_BODYCOPY_*`) |
| 1.3 + fork minor 9 | 0.14.2-alpha fork | Appended after `body_shape_copy_clear`: `world_ped_limit` (the active per-addon owned-ped cap; default 48, configurable 8..512 in Addon Settings > Limits > Max World Peds; `KEROSENE_WORLD_PEDS_MIN`/`_MAX`/`_DEFAULT`) |
| 1.3 + fork minor 10 | 0.14.2-alpha fork | Appended after `world_ped_limit`: `body_shape_model_count`, `body_shape_model_info`, `body_shape_copy_from_model` (Model Changer ped catalog with body-copy state and exact body copy from the nearest live NPC of a chosen model; `KeroBodyModelInfoV1`) |
| 1.3 + fork minor 11 | 0.14.2-alpha fork | Appended after `body_shape_copy_from_model`: `wanted_state_get` with `KeroWantedStateV1` (the wanted stars, the law's wanted score and the red heat stars, with an on-demand look for the police records; `KEROSENE_WANTED_HEAT_*`) |
| 1.3 + fork minor 12 | 0.14.2-alpha fork | Appended after `wanted_state_get`: `spawn_vehicle_crew_model`, `spawn_air_crew_model`, `spawn_boat_crew_model` (the crew spawns with an explicit `crew_model` model key instead of a crew category) |
| 1.3 + fork minor 13 | 0.14.5-alpha fork | Appended after `spawn_boat_crew_model`: `peds_near_wide` (like `peds_near`, but from a cached incremental walk over the game's short nearby lists; loose list reads without per-entry native checks, cached positions and validity refreshed a bounded slice per tick, the call filters cached data only; 1 list and 1 vehicle's seats per tick; the last completed walk is served with the walk in progress for up to 5 s; handles were valid when last refreshed, so callers must still validate them; best effort) |
| 1.3 + fork minor 14 | 0.14.5-alpha fork | Appended after `peds_near_wide`: `ped_targets_player` (is this ped in combat with the player's ped, via the guarded `IS_PED_IN_COMBAT(ped, player)` route; read-only, UI fiber) |
| 1.3 + fork minor 15 | 0.14.5-alpha fork | Appended after `ped_targets_player`: `ped_clear_tasks` (guarded `CLEAR_PED_TASKS`; never the player's ped or a ped in a vehicle), `player_ped` (the player's ped handle), `ped_hurt_by_player` (read-only guarded `HAS_ENTITY_BEEN_DAMAGED_BY_ENTITY`; sticky, Kerosene never clears the record here, but `ped_forget_player` and core code such as the guard reclaim and sandbox helpers do clear damage records, and dead/downed peds give `BAD_HANDLE`), `player_side_relation_ex` (each direction of the player-side relation written separately; the NEUTRAL player-to-side crosshair effect is intended, untested in game), `ped_forget_player` (core's guard reclaim sequence minus the side reset: guarded immediate clear, `_REMOVE_TARGET`, clears the damage record) |
| 1.3 + fork minor 16 | 0.14.5-alpha fork | Appended after `ped_forget_player`: `freecam_pos` (position of the active creator / free camera: Spooner Mode camera first, else Detached Freecam / Ghost Observer; no natives; `KEROSENE_NOT_FOUND` is a non-error meaning no free camera is active) |
| 1.3 + fork minor 17 | 0.14.5-alpha fork | Appended after `freecam_pos`: `ped_vehicle_combat` (DoDrivebys + UseVehicle on, LeaveVehicles off, or reversed; only those three combat-attribute flags; in-game firing unverified) |
| 1.3 + fork minor 18 | 0.14.5-alpha fork | Appended after `ped_vehicle_combat`: `heat_area_get` (`KeroHeatAreaV1`: centre, radius, tier, record counts, player inside via 2D distance, flags; read from the heat records, expected to match the search circle, unverified in game) |
| 1.3 + fork minor 19 | 0.14.5-alpha fork | Appended after `heat_area_get`: `ped_remove_weapon_wait` (worker fiber; removes a ped's weapon hash through the guarded `_REMOVE_PED_WEAPONS_OF_TYPE` transaction and waits, bounded, until it reads back gone from `IS_PED_CARRYING_WEAPON` and `HAS_PED_GOT_WEAPON`; may take another weapon of the same class; unverified in game for NPC peds) |
| 1.3 + fork minor 20 | 0.14.5-alpha fork | No new field or table entry: `find_spawn_point` / `spawn_ped_placed` with `AVOID_ROOF` place on the player's own floor indoors when the player is under a roof (interior id or roof test, chest-height line of sight, headroom and wall probes, a ground probe started above the player), then at confirmed street-level points outside for a war; `KEROSENE_SPAWN_NO_STREET_FALLBACK` (flag bit 64) skips the street fallback (ally calls); reject tally split into `height`, `interior`, `no floor`, `blocked`; outdoor, road and water queries unchanged; unverified in game |

