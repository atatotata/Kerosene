# Kerosene changelog

Kerosene was called Vice VI up to 0.4.2-alpha; entries before 0.5.0 use the old names.

Versions follow MAJOR.MINOR.PATCH with a tag while in development (`-alpha`, `-beta`). The version lives in
`src/version.h`; bump it and add an entry here for every build you hand out.

## 0.15.0-alpha (2026-12-25)

**KERO Radio with your own songs, a Handling Tuner, a better Police Siren, your own license plate, a screenshot button, police heat that
clears again, more launchers, and addon API 1.4.**

<!-- highlights: KERO Radio: your own songs as a station on the car radio (the idea: akarakalp, #166) | Handling Tuner: weight, grip, brakes, steering and gears for each car, with a Drift setup. Surface Grip (Daniel210191, #302) | Police Siren: your plate stays, you can take it off again, and traffic stops for you (Zenitharr-git, #270, #271, #458, #459) | Your own license plate on every car you spawn, and Take Screenshot with a hotkey (lschievenin, #305) | Clear Heat, Clear Wanted Level and Clear Identification work again, at once (Bungeetaco, #394; #225, #368) | More launchers: DarlingLucia, Nerr 7, SHADDER 12, VIctory Bogdy, Vodka Continued, Tequila, and ones with a native 1.0.2.1 game such as LarpSandwich (0x000NULL, #532; #538) | Twelve body presets (akarakalp, #165), Weight Tier and Clothes Only outfits (Syarx, #311, #313), Always Shoeless (mokkamokacaffe, #374) | Never Hungry (selebate, #328), Heal Bodyguards (mokkamokacaffe, #373), Clean Up and Always Clean (SixEyedVixen, #399, #401) | Skip Cutscenes and Auto-Skip When You Fail (SixEyedVixen, #400), Open Nearest Vault (Syarx, #226) | One-button controller hotkeys (Syarx, #283), noclip speed keys (akarakalp, #171), and smoother cameras | Fixed: saved guns keep every attachment (#413), boosted planes slow down (#404, #353), hair colours show on other models (#407, #155) | Fixed: Everyone Ignores You when you shoot (#409), wheels that went missing (#395), stuck on the Hotkeys page (#411), only 16 people found (#162) | Export Diagnostic Log (Yannam-Builds, #381), Delete This Theme (Maksim1235678901, #315), 924 more Chinese texts (Coalmeow, #402) -->
<!-- addon highlights: Change how one car drives, set its plate, and make traffic stop for it | Markers on the game's map, and the game's own hints, objectives and pop-ups | Sounds in the world, radio stations, and the picture's light | Bodies, clothes, weapons and live game values | Apps on the in-game phone, and screenshots | What an addon changed goes back when it stops, and Addon Details shows it | Street Race, a whole example addon to learn from -->

Twenty-one pull requests from twelve people are in it, and the idea for KERO Radio came from one more. They're all listed at the end with who made them,
and so is every issue. Thanks also to everyone whose reports and logs found the bugs fixed here ([docs/CREDITS.md](docs/CREDITS.md)).

What's below **works in game** (Vodka), unless a line says otherwise. "Not checked" means not tried in the game yet.

### Added

- **KERO Radio** (the idea: akarakalp, #166): Vehicle > KERO Radio puts the songs you drop in `mods\Kerosene\radio` on a station of the
  car's radio, with its own icon, volume and shuffle.
- **Handling Tuner**: Vehicle > Performance changes weight, grip, brakes, steering, handbrake and gears, kept for each model. Stock, Drift,
  Grip and Heavy are ready-made. Not for boats, aircraft or trains.
- **Surface Grip** (Daniel210191, #302): asphalt, dirt track or grass grip on every surface.
- **Remove Police Siren** (Zenitharr-git, #271, #458): takes the siren off again. A horn it had replaced comes back.
- **My License Plate**: up to 8 letters and numbers of yours on every vehicle you spawn, from Saved Vehicles too.
- **Take Screenshot** (lschievenin, #305): Visuals > Recording & Capture saves the picture without the menu, with a hotkey if you want one.
  Its key in Photo Mode: not checked.
- **More launchers in `install.bat` and `update.bat`**: DarlingLucia (menu on F9), Nerr 7 (F11), and VIctory Bogdy, Vodka Continued and
  Tequila (F4; these three not checked). It puts the files in the right place and switches Kerosene on there.
- **The Kerosene Installer app, and a signed Kerosene.asi**: option A in both files opens the app's [download
  page](https://github.com/ACDevkit/Kerosene-Installer/releases/latest). The signature's publisher is Ethan Aldrich, who makes ViceHook.
- **Body Presets, Weight Tier and Update Body Now** (akarakalp, #165; Syarx, #311; #235): twelve ready-made bodies, a weight from 1 to 4
  that can be locked, and both show without a reload.
- **Clothes Only outfits and Always Shoeless** (Syarx, #313; mokkamokacaffe, #374; #194): saved outfits that leave hair, makeup and body
  alone, and no shoes with the rest of the outfit on.
- **Never Hungry, and Heal Bodyguards** (selebate, #328; #274; mokkamokacaffe, #373; #299): Jason and Lucia stay fed, and every hurt guard
  gets full health back.
- **Clean Up and Always Clean** (SixEyedVixen, #399, #401): blood and water off you (Heal does it too now), and no dirt on your vehicle.
- **Skip Cutscenes and Auto-Skip When You Fail** (SixEyedVixen, #400): two switches on the Mission page. Auto-Skip: not checked.
- **Open Nearest Vault** (Syarx, #226; #387): the World page opens the nearest bank vault door within 10 m.
- **One-button controller hotkeys, and noclip speed keys** (Syarx, #283; akarakalp, #171): X, Y, LB, RB, LS, RS, View or the d-pad alone can
  be a hotkey; `.` is faster and `,` slower while you fly, or Num + and Num -.
- **Delete This Theme** (Maksim1235678901, #315): the Theme Studio deletes a theme you made, after a second press.
- **Chinese filled in** (Coalmeow, #402): 924 more texts, 11 corrected, and more texts that can be translated.
- **Export Diagnostic Log** (Yannam-Builds, #381): Settings > Advanced > Diagnostics saves one text file for bug reports. It names folders
  on your PC, so look through it before you share it.
- **Rows that say why they're off**: on an older ViceHook, a row shows N/A with the version it needs. Diagnostics > ViceHook Features lists
  them all.

### Fixed

- **The police heat clears again** (Bungeetaco, #394; #225, #368): Clear Heat, Clear Wanted Level and Clear Identification work at once.
- **"Needs game build 1.0.2.1" on the right game build** (0x000NULL, #532; #538; York2016, [ViceHook issue
  102](https://github.com/0x000NULL/vicehook/issues/102)): cash, items, clothes, looks and car parts were off on launchers with a native
  game, such as LarpSandwich and CoinTosser. Not checked on one of them.
- **Saved loadouts and weapons keep their attachments** (#413; #432): with three or more customized guns the last ones lost theirs, and
  Lucia's could come from Jason's locker. Save a loadout that was cut once more. Parts also show on a gun that wore a unique look.
- **Boosted planes slow down and land** (#404, #353): the brake takes Engine Power and Top Speed Boost off until you press the throttle
  again.
- **Everyone Ignores You holds when you shoot** (#409): passers-by don't react, and anyone already running calms down.
- **Everyone around you, not just 16** (#162): ESP, NPC Inspector, Aim Assist, the World page and more find everyone who's loaded.
- **Hair colour shows on other models** (#407, #155, #423) and in Wear Their Look. A saved outfit's hair colour (#423): not checked.
- **Wardrobe pieces stay and come back** (#406, #407): a jacket you pick stays on instead of the hoodie it replaced. Award clothes such as
  Andy's Biker Jacket can be added, and Restore Original Character brings bike shorts back: these two not checked.
- **Rims and Wheels have no Remove any more** (#395, #363): it could leave a car without wheels. Back to Stock puts back parts the game took
  off.
- **No more getting stuck on the Hotkeys page** (#411): Back always leads to the Main Menu. A key on Open / Close Menu opens the menu now:
  not checked.
- **Turn Everything Off stays off right after a start** (SixEyedVixen, #410), and Experimental Options no longer erases what was remembered
  for EXP rows.
- **Smooth cameras in Spooner Mode, the Detached Freecam and Noclip**, with Mouse Speed, Stick Speed and Camera Smoothing. Spooner's clicks
  can't get lost on Vodka any more. The freecam and Noclip: not checked.
- **A crash when another overlay hooks the game's window** (#385), most likely the crash after the loading screen. Not checked in game.
- **SHADDER 12, the newest darner and larp-more-better 0.8.1**: SHADDER's launcher no longer deletes Kerosene, darner's d-pad moves only the
  menu, and larp-more-better is recognised. Keys that clashed moved: Noclip (End) and Reload Plugins (Pause) on SHADDER; Clean Recording
  (F8), Ghost Observer (Home) and Spooner Mode (End) on darner. Most of those keys weren't checked.
- **The installer says when a file is missing** (#408), instead of calling the larp / Vodka zip darner's.
- **The menu's sounds no longer stay in memory** after they've played. Not checked in game.

### Changed

- **Police Siren keeps your license plate, and traffic stops for you** (Zenitharr-git, #270, #459). The traffic: not checked.
- **Grip is part of the Handling Tuner now**, in percent and for each model. What you had set isn't taken along: set it again there.
- **Coming Soon in the Wardrobe and Vehicle pages** (D-E-N-U, #446): Clothes, Barber, Nails, Tattoo and Mod Shop Anywhere are grayed out,
  for a later version. Wardrobe Anywhere is on top now, with Kerosene's own pages under Classic Wardrobe.
- **ViceHook 0.33.0** in both zips (0.14.5 had 0.29.2). It keeps the last 10 copies of your saves in `%LOCALAPPDATA%\ViceHook\save-backups`;
  `backup=0` under `[saves]` in `ViceHook.ini` turns that off.
- **Page titles use the Pricedown font from your own game**, with accents and Russian letters too. ViceHook reads it, thanks to 0x000NULL.
- **New weapon descriptions**: 73 weapons have a short line in Kerosene's own words, in all 11 languages. The Item Spawner's rows no longer
  show the game's descriptions.
- **No Spread and the Gunplay sliders say that enemies with the same gun get them too.**

### Addon API 1.4

For addon makers. Addons made for API 1.0 to 1.3 keep working. Every call, and what hasn't been tried in game: the [addons
guide](https://kerosene.gg/docs/addons/), or [docs/ADDONS.md](docs/ADDONS.md).

- **Cars**: one car's weight, grip, brakes, steering and gears (`vehicle_handling_*`), a new car's plate (`vehicle_plate_*`), and traffic
  that stops for it (`vehicle_siren_traffic`).
- **Map and messages**: markers on the game's own map (`marker_*`), and the game's objectives, hints, subtitles, notices, button prompts and
  pop-ups, with the button the player pressed (`game_show`, `game_poll`).
- **Sound and radio**: sounds at a place or on something that moves (`sound_*`), and a folder of songs as a radio station
  (`radio_station_*`). The player sets Addon Sound Volume.
- **World and picture**: everything that's loaded and which mod it belongs to (`world_list`, `entity_owner_*`, `spawn_budget`), and
  exposure, sunlight and the game's looks over any weather (`picture_*`).
- **Bodies and clothes**: anyone fat, thin or strong, single bones, and what people wear (`ped_body_*`, `ped_bone_*`, `ped_worn_*`). The
  player's own settings win, and children can't be changed.
- **Weapons and live game values**: give weapons, ammo, how a weapon shoots and one in the wheel (`weapon_*`, `wheel_item_*`), and 41
  numbers of the running game, four of which can be changed (`game_value_*`).
- **Phone, screenshots and drawing**: apps on the in-game phone (`phone_app_*`), PNGs of the screen (`screenshot`), `draw_gradient` and
  `draw_image_part`.
- **Three new events, and `has_feature`**: the wheel, the phone and a ped the game dressed (events not checked), and whether a group of
  calls works on this PC, with the reason.
- **Folders and `addon.json`** (Yannam-Builds, #381): `get_game_dir`, `get_tools_dir` and `kerosene.paths`. An `addon.json` can say what an
  addon needs changed outside the game.
- **It goes back when the addon stops**: switched off, removed, updated, crashed too often, or with Turn Everything Off. Plates, given
  weapons and ammo stay.
- **Addon Details and Shared Limits**: players see what each addon is changing right now, and one addon can't use up the cars, peds, markers
  and sounds that all share. Not every share was tried in game.
- **Street Race and API Test**: `examples\street-race` is a whole race in small files with comments for beginners, and API Test tries all
  171 calls with bad input.
- **Fixed for addons**: odd values can't break a row or a list, spawned cars and peds are never made twice, busy moments no longer lose
  events, and Lua mods always get an answer. Mostly checked by tests.

### Known limits

The ones you're most likely to meet. All of them: [docs/KNOWN-LIMITS.md](docs/KNOWN-LIMITS.md).

- **No menu after a crash?** ViceHook leaves a plugin out of the next start when its own code crashed the game, Kerosene too. To turn it back on,
  open ViceHook's console (the key left of 1) and type `mods on Kerosene.asi`.
- **Nerr 7**: 0.14.5's `update.bat` can say FAILED at the end although Kerosene was installed. Run `update.bat` once more to check.
- **SHADDER 12 without ray tracing** most likely doesn't load Kerosene: that mode has another mods folder.
- **DarlingLucia from its portable zip**: ViceHook doesn't copy your saves there. Back them up yourself.
- **Saved police cars** (#412): the paint doesn't come back, and can't be set on that car.
- **A car that already lost its wheels** (#363, #395): Back to Stock may not bring them back. Spawn the car again.
- **Clear Identification** (#394): the clothing icon can stay while your character is in underwear.
- **Skip Cutscenes** (#400): some can't be skipped; it gives up after 10 seconds.
- **Always Shoeless** (#374): change clothes while it's on, and your save keeps the outfit without shoes until you put some on.
- **A plate** can only be set in the first second after a car is made, so a car that's already there keeps its own.
- **New texts**: Chinese has all but 82. The other languages show about 1,000 in English.

### Developer notes

- **No image size check** (#532): the build stamp and the bytes at each address decide. The log names every address that differs.
- **Undo list** (`src/undo.h`, `src/undo.cpp`): to ViceHook all addons are one plugin, so Kerosene keeps what each one changed. The last one wins, and
  the earlier value comes back when it stops. The Handling Tuner and KERO Radio go through it too.
- **Addon calls**: `src/addon_*.inl` (parts of `addons.cpp`), with their way back in `src/undo_*.inl`. Shares are `undo::Pool` and `kShare`; past one,
  a call returns `KEROSENE_LIMIT` at once.
- **ViceHook's newer calls** (`src/vhx.h`, `src/vhx_calls.inc`): 120 calls in 46 features, looked up once and never imported, so Kerosene.asi loads
  on every ViceHook since 0.3.1.
- **Built with ViceHook 0.33.0's SDK**: 45 new calls since 0.29.2, none gone.
- **Titles** (`src/gamefont.cpp`): `gameAtlasSdf` and `drawImagePartSdf`. `data/pricedown` is gone.
- **Heat** (#394, `src/heat.cpp`): through ViceHook's `gameField` calls; the memory search only runs when those can't.
- **Cameras** (`src/camera_motion.h`, `src/camera_feel.cpp`, `src/mouse_turn.h`): one core for the Spooner, the Detached Freecam and Noclip.
- **Window procedures** (#385, `src/window_chain.h`): a message that goes round between Kerosene and an overlay is handed to the game.
- **Saved loadouts** (#413): `util::fmt` cut lines at 1,024 bytes; it takes any length now. `src/saved_lines.h` reads the lines older versions cut.
- **Hair colour** (#407): a colour goes through the look's own build. `hair_colour_build=0` in `settings.ini` turns that off.
- **Planes** (`src/plane_boost.h`), **Everyone Ignores You** (`src/ignore_you.h`), **the menu's pages** (`src/menu_stack.h`) and **wardrobe rules**
  (`src/wardrobe_rules.h`) each have a test of their own in `tests/`.
- **On top of the pull requests**: theme files still in use go at the next start (#315), Surface Grip's hook goes off before its code is freed (#302),
  Always Clean also works on foot (#401), and Lock Current Weight switches itself off when another mod keeps changing it (#311).
- **Workshop** (#381): `.lsix` and `.bc1` files are allowed, and an optional `addon.json` says what an addon needs changed outside the game. Kerosene
  writes that to `Kerosene\workshop\pending-actions.json` and never changes game files itself.
- **Signing**: `release.bat`'s own zips are for testing. The release script gets `Kerosene.asi` built and signed on GitHub, and nothing unsigned can be
  published (`docs/DEVELOPING.md`).
- **Raw game tables and texts are out of the repo**: `npc_kit_items.json`, `flags.json` and the game's item and weapon descriptions.
- **Tests**: `tests/old_vicehook` loads the built .asi with stand-ins for twelve ViceHook versions, 0.3.1 to 0.33.0; `tools/check_vicehook_calls.py`
  checks the call lists. API Test in game (Vodka): 733 passed, 0 failed, 1 skipped, with the first 135 calls.

### Pull requests in this release

- [#532](https://github.com/ACDevkit/Kerosene/pull/532), [0x000NULL](https://github.com/0x000NULL), "Dropped the exact image size check": every part of the menu on launchers with a native 1.0.2.1 game (ViceHook issue 102). Thank you!
- [#381](https://github.com/ACDevkit/Kerosene/pull/381), [Yannam-Builds](https://github.com/Yannam-Builds), "Addon API 1.4 (paths), Diagnostic Log Exporter, and Workshop addon.json launcher contract": addon API 1.4's folders, `addon.json`, `.lsix` and `.bc1` files, and Export Diagnostic Log. Thank you!
- [#394](https://github.com/ACDevkit/Kerosene/pull/394), [Bungeetaco](https://github.com/Bungeetaco), "Heat: clear through the ViceHook 0.29.0 heat fields, memory search as the fallback": the heat cleared through ViceHook (#225, #368). Thank you!
- [#410](https://github.com/ACDevkit/Kerosene/pull/410), [SixEyedVixen](https://github.com/SixEyedVixen), "Turn Everything Off stays off when pressed before Remember Options restores": Turn Everything Off stays off right after a start. Thank you!
- [#401](https://github.com/ACDevkit/Kerosene/pull/401), [SixEyedVixen](https://github.com/SixEyedVixen), "Vehicle > Protection & Repair: Always Clean": Always Clean. Thank you!
- [#399](https://github.com/ACDevkit/Kerosene/pull/399), [SixEyedVixen](https://github.com/SixEyedVixen), "Player: Heal also cleans you up, and a Clean Up row": Clean Up, and Heal cleans you up too. Thank you!
- [#373](https://github.com/ACDevkit/Kerosene/pull/373), [mokkamokacaffe](https://github.com/mokkamokacaffe), "Bodyguards: Heal injured squad members on demand": Heal Bodyguards (#299). Thank you!
- [#283](https://github.com/ACDevkit/Kerosene/pull/283), [Syarx](https://github.com/Syarx), "Pad hotkeys: one button alone can be a hotkey": one controller button as a hotkey. Thank you!
- [#315](https://github.com/ACDevkit/Kerosene/pull/315), [Maksim1235678901](https://github.com/Maksim1235678901), "Theme Studio: permanently delete local themes with confirmation": Delete This Theme. Thank you!
- [#328](https://github.com/ACDevkit/Kerosene/pull/328), [selebate](https://github.com/selebate), "Add Never Hungry to Player > Health & Abilities": Never Hungry (#274). Thank you!
- [#165](https://github.com/ACDevkit/Kerosene/pull/165), [akarakalp](https://github.com/akarakalp), "Body Shape: add twelve presets and mark the active one": twelve body presets. Thank you!
- [#311](https://github.com/ACDevkit/Kerosene/pull/311), [Syarx](https://github.com/Syarx), "Training Levels: Weight Tier, Lock Current Weight and Update Body Now (no reload needed)": Weight Tier, Lock Current Weight and Update Body Now. Thank you!
- [#302](https://github.com/ACDevkit/Kerosene/pull/302), [Daniel210191](https://github.com/Daniel210191), "Add Surface Grip to use asphalt, dirt track or grass grip everywhere": Surface Grip. Thank you!
- [#226](https://github.com/ACDevkit/Kerosene/pull/226), [Syarx](https://github.com/Syarx), "World > Open Nearest Vault: the nearest bank vault door within 10 m swings open": Open Nearest Vault. Thank you!
- [#400](https://github.com/ACDevkit/Kerosene/pull/400), [SixEyedVixen](https://github.com/SixEyedVixen), "Mission: Auto-Skip When You Fail and Skip Cutscenes": Auto-Skip When You Fail and Skip Cutscenes. Thank you!
- [#313](https://github.com/ACDevkit/Kerosene/pull/313), [Syarx](https://github.com/Syarx), "Saved outfits: Clothes Only, outfits with clothing and accessories only": Clothes Only outfits. Thank you!
- [#374](https://github.com/ACDevkit/Kerosene/pull/374), [mokkamokacaffe](https://github.com/mokkamokacaffe), "Wardrobe: Add Always Shoeless": Always Shoeless (#194). Thank you!
- [#171](https://github.com/ACDevkit/Kerosene/pull/171), [akarakalp](https://github.com/akarakalp), "Noclip: Num + / Num - change the speed while flying": the noclip speed keys. Thank you!
- [#402](https://github.com/ACDevkit/Kerosene/pull/402), [Coalmeow](https://github.com/Coalmeow), "zh-CN: complete missing translations and fix runtime i18n lookups": the Chinese translation filled in, and more texts that can be translated. Thank you!
- [#458](https://github.com/ACDevkit/Kerosene/pull/458), [Zenitharr-git](https://github.com/Zenitharr-git), "Remove Police Siren: the siren, its sound and its lights off with the game's own remove call (#70 follow-up)": Remove Police Siren (#271), with the game call it found. Thank you!
- [#459](https://github.com/ACDevkit/Kerosene/pull/459), [Zenitharr-git](https://github.com/Zenitharr-git), "Remove Police Siren: the car's plate stays; Police Siren no longer puts Plate 6 on (#70 follow-up)": the car keeps its own plate (#270). Thank you!

One more gave the idea. Kerosene has its own version, so its code isn't in it:

- [#166](https://github.com/ACDevkit/Kerosene/pull/166), [akarakalp](https://github.com/akarakalp), "Radio: play local music or control Spotify and browser playback": the idea behind KERO Radio. Spotify and browser playback aren't in it. Thank you!

One is planned for a later version, and only its grayed-out rows are in:

- [#446](https://github.com/ACDevkit/Kerosene/pull/446), [D-E-N-U](https://github.com/D-E-N-U), "The game's own shop menus where you stand: Barber, Nails, Tattoo, Clothes and Mod Shop Here": they say Coming Soon. Thank you!

Issues, and who opened them:

- [#155](https://github.com/ACDevkit/Kerosene/issues/155), [maxim2007m](https://github.com/maxim2007m): hair colour on an NPC. Fixed.
- [#162](https://github.com/ACDevkit/Kerosene/issues/162), [ayoubelachiqi](https://github.com/ayoubelachiqi): only about 16 people found around you. Fixed.
- [#194](https://github.com/ACDevkit/Kerosene/issues/194), [seaways0hdude](https://github.com/seaways0hdude): Always Shoeless. Added (#374).
- [#225](https://github.com/ACDevkit/Kerosene/issues/225), [Randomx6hype](https://github.com/Randomx6hype): the police heat that never cleared on Vodka. Fixed (#394).
- [#235](https://github.com/ACDevkit/Kerosene/issues/235), [Hadrix420](https://github.com/Hadrix420): weight in Training Levels. Added: Weight Tier (#311).
- [#270](https://github.com/ACDevkit/Kerosene/issues/270), [Zenitharr-git](https://github.com/Zenitharr-git): Police Siren keeps your plate. Added.
- [#271](https://github.com/ACDevkit/Kerosene/issues/271), [Zenitharr-git](https://github.com/Zenitharr-git): Remove Police Siren. Added.
- [#274](https://github.com/ACDevkit/Kerosene/issues/274), [3DCreeper](https://github.com/3DCreeper): hunger that stays satisfied. Added: Never Hungry (#328).
- [#299](https://github.com/ACDevkit/Kerosene/issues/299), [realmanX1](https://github.com/realmanX1): healing the bodyguards. Added (#373); the rest of the issue isn't.
- [#305](https://github.com/ACDevkit/Kerosene/issues/305), [lschievenin](https://github.com/lschievenin): a screenshot button. Added; its key in Photo Mode is still to be checked.
- [#353](https://github.com/ACDevkit/Kerosene/issues/353), [nowonderwhyy](https://github.com/nowonderwhyy): planes that didn't slow down. Fixed.
- [#363](https://github.com/ACDevkit/Kerosene/issues/363), [Vektor010](https://github.com/Vektor010): wheels gone after the Mod Shop's Random Look. Partly: a car that already lost them may have to be spawned again.
- [#368](https://github.com/ACDevkit/Kerosene/issues/368), [Vektor010](https://github.com/Vektor010): the police heat that didn't clear. Fixed (#394); its freeze was fixed in 0.14.2.
- [#385](https://github.com/ACDevkit/Kerosene/issues/385), [Leyovertheskies](https://github.com/Leyovertheskies): a crash after the loading screen. A likely cause is fixed; still to be checked in game.
- [#387](https://github.com/ACDevkit/Kerosene/issues/387), [Al-Rashed](https://github.com/Al-Rashed): a list of wishes. Opening vaults is in (#226); the rest isn't.
- [#395](https://github.com/ACDevkit/Kerosene/issues/395), [nuubcake11](https://github.com/nuubcake11): rims that didn't come back. Fixed.
- [#404](https://github.com/ACDevkit/Kerosene/issues/404), [Aveum5635](https://github.com/Aveum5635): boosted planes that couldn't brake. Fixed.
- [#406](https://github.com/ACDevkit/Kerosene/issues/406), [TheShadowAge](https://github.com/TheShadowAge): Andy's Jacket in the wardrobe. Changed; still to be checked in game.
- [#407](https://github.com/ACDevkit/Kerosene/issues/407), [LynxFTG](https://github.com/LynxFTG): hair colour on other models. Fixed.
- [#408](https://github.com/ACDevkit/Kerosene/issues/408), [Dedwait](https://github.com/Dedwait): the installer calling the Vodka zip darner's. Its message is fixed.
- [#409](https://github.com/ACDevkit/Kerosene/issues/409), [p0nx77](https://github.com/p0nx77): Everyone Ignores You when you shoot. Fixed.
- [#411](https://github.com/ACDevkit/Kerosene/issues/411), [H8DCarnifeX](https://github.com/H8DCarnifeX): stuck on the Hotkeys page. Fixed.
- [#412](https://github.com/ACDevkit/Kerosene/issues/412), [kongshan1109](https://github.com/kongshan1109): a saved police car's paint. Not fixed yet.
- [#413](https://github.com/ACDevkit/Kerosene/issues/413), [kongshan1109](https://github.com/kongshan1109): saved guns losing their attachments. Fixed.
- [#423](https://github.com/ACDevkit/Kerosene/issues/423), [qq1317552601](https://github.com/qq1317552601): a saved outfit's hair colour. Changed; still to be checked in game.
- [#432](https://github.com/ACDevkit/Kerosene/issues/432), [esurfing-BYG](https://github.com/esurfing-BYG): Lucia's guns read from the wrong locker. That part is fixed; the rest is open.
- [#538](https://github.com/ACDevkit/Kerosene/issues/538), [KlTlK](https://github.com/KlTlK): NPC clothes that asked for game version 1.0.2.1 on LarpSandwich. Fixed (#532); still to be checked there.

## Unreleased

**Fork: this branch merges official Kerosene 0.15.0-alpha (2026-12-25) and keeps the fork World API. Official addon API 1.4 fields come first in `KeroseneApiV1`; the fork World API follows, ABI minor 21. `KEROSENE_UNSUPPORTED` moved from 11 to 12 (`KEROSENE_BUSY` is official 11). The host refuses addons declaring ABI minor 5 to 20 (old fork layouts); addons built against an old fork header that declare minor 4 or less cannot be detected. Rebuild addons against this header. Official features replace matching fork code: police heat clearing and the game-field path (`heat.cpp`), finding more than 16 nearby peds, Body Shape and presets, bodyguards, jobs worker check (`jobs::here`), and the shared spawned-entity list.**

**World API ABI minor 19 on top of upstream v0.14.5-alpha (all official 1.2 and 1.3 fields precede the fork tail): waited removal of one ped weapon hash by carry class (`ped_remove_weapon_wait`, the guarded `_REMOVE_PED_WEAPONS_OF_TYPE` transaction), crew spawning with an explicit crew model (`spawn_vehicle_crew_model`, `spawn_air_crew_model`, `spawn_boat_crew_model`), the wanted state (`wanted_state_get`: the wanted stars, the law's wanted score and the red heat stars, with an on-demand look for the police records while it is polled), the Model Changer ped catalog with body-copy state (`body_shape_model_count`, `body_shape_model_info`) and exact body-control copying from the nearest live NPC of a chosen catalog model onto the story character (`body_shape_copy_from_model`), a configurable per-addon owned-ped cap (`world_ped_limit`, default 48, 8..512 in Addon Settings > Limits > Max World Peds), exact absolute body-control copying from another living human ped onto the story character being played (`body_shape_copy_*`), per-model Body Shape profiles for non-story human player models (`body_shape_*`) and a remembered Model Changer takeover with Auto-Resume (`takeover_*`).**

**Crew spawning with a chosen crew model for addons; Wanted state for addons (stars, law wanted score, red heat stars); Model catalog body copy onto the story character; exact body copy onto Jason/Lucia; Body Shape for non-story models; remembered takeover and Auto-Resume.**

### Added

- **`ped_remove_weapon_wait`** (World API fork ABI minor 19; appended after `heat_area_get`;
  `KEROSENE_ADDON_ABI_MINOR` is 19, existing fields and their layout untouched): `ped_remove_weapon_wait(ctx, ped,
  weapon_hash)` removes the ped's `weapon_hash` through the game's carry-class remove transaction (the same guarded
  `_REMOVE_PED_WEAPONS_OF_TYPE` call, `engine::ped::removeWeaponsOfTypeGuarded`, that pedammo's strip uses; no new
  native) and waits, bounded, until the hash reads back gone. `_REMOVE_PED_WEAPONS_OF_TYPE` takes only the FIRST
  body-carried weapon of the class (3 long gun, 2 handgun, 1 one-of-a-kind), which may be another weapon of the same
  class, and its transaction lands some frames later, so the call loops like core's `clearKind` (at most 6 calls, at
  most 45 frames each; worst case 270 frames, about 4.5 s at 60 fps), stops when a call takes nothing away, and
  returns `OK` only when `weapon_hash` is gone from both guarded reads, `IS_PED_CARRYING_WEAPON` and
  `HAS_PED_GOT_WEAPON` (two new fault-guarded helpers: 1/0/-1 so a fault never reads as gone). Other weapons of the
  same class may also be taken; a stored-only copy is not removed and counts as still there. After every wait it
  re-checks that the addon is still active and the ped is still taskable and owned before touching it. Returns `OK`;
  `NOT_FOUND` (the ped did not have `weapon_hash`; nothing removed); `BAD_ARG` (`weapon_hash` 0 or a carry class other
  than the three; nothing removed); `BAD_HANDLE`; `WRONG_FIBER` outside the worker fiber; `ERROR` (not confirmed gone:
  reads unavailable/faulted, native unusable/faulted, the call took nothing away, still read on the ped when the bound
  ran out, or the wait stopped because the addon or ped stopped qualifying); `NOT_ACTIVE`. Whether the game's own
  removal behaves for every NPC ped is **unverified in game**; added for Ped War's tier upgrade.
- **`heat_area_get`** (World API fork ABI minor 18; appended after `ped_vehicle_combat`; `KEROSENE_ADDON_ABI_MINOR` is
  18, existing fields and their layout untouched): `heat_area_get(ctx, &out)` returns the police search area from the
  heat records the `wanted_state_get` watch already knows (no new scan, no writes, no memory search; the records are
  re-checked with the same record test and read with the existing fault-guarded `peek`). `KeroHeatAreaV1` holds
  `centre`, `radius`, `tier`, `records`, `valid_records`, `player_inside` (2D distance to the centre), `player_distance`
  and `flags`. **The centre (record+0x100 x, y, z) and radius (record+0x110) are a hypothesis from one heat in
  research/heat/NOTES.md: expected to match the search circle the minimap draws, unverified in game**; z is only
  range-checked and not used for the inside test. Records with non-finite values, out-of-world coordinates, a centre at
  (0,0) or a radius outside 20..2000 m are ignored; with several usable records the one containing the player wins,
  else the nearest centre. Returns `OK`; `NOT_FOUND` when no usable area is known (`records` and `valid_records` are still
  filled; `KEROSENE_HEAT_AREA_LOOKING` while a look is running or will start); `UNSUPPORTED` off game build 1.0.2.1;
  `BAD_ARG` (null out or too-small size, nothing written);
  `NOT_ACTIVE`. UI fiber only. One log report (a changed one at most every 2 s, judged without the player's distance
  so a moving player does not force a log; an unchanged one every 10 s) shows the chosen area and how many usable
  records disagree; the log shows the chosen area (x/y/z, radius, tier, player distance, inside yes/no) and the raw
  values of the first 4 validated records, used or rejected, with each field's reject reason (`unreadable` when the
  guarded read fails, plus
  non-finite / out of world bounds / centre at (0,0) / radius outside 20..2000) so wrong offsets and disagreeing
  records appear in the log; when every record is rejected it also dumps the first record's bytes 0xE0..0x12F as
  32-bit hex words with their float value (one word per guarded read, once per distinct record per session, at most
  4 records), to find the real offsets from one game log and compare against the minimap.
- **`ped_vehicle_combat`** (World API fork ABI minor 17; appended after `freecam_pos`; `KEROSENE_ADDON_ABI_MINOR` is
  17, existing fields and their layout untouched): `ped_vehicle_combat(ctx, ped, on)` sets the game's combat
  attributes behind firing from a vehicle on a living ped that is not the player's own: `on != 0` turns `DoDrivebys`
  and `UseVehicle` on and `LeaveVehicles` off; `on == 0` reverses that. Only those three
  `SET_PED_COMBAT_ATTRIBUTES` flags are written (this build's ids: DoDrivebys 61, LeaveVehicles 75, UseVehicle 115;
  one fault-guarded native call each), so the `ped_combat_style` preset is not disturbed and either call order
  works. UI fiber. `OK`; `BAD_HANDLE` (gone, dead, not a ped); `BAD_ARG` (player's ped); `NOT_ACTIVE`; `ERROR`
  (attribute native unusable or faulted). This was added because Ped War's armed air crews and vehicle crews fight
  from their seats, but whether the game actually fires from a vehicle seat — a helicopter passenger seat in
  particular — is **unverified in game**. `TASK_DRIVE_BY` is not exposed: its argument meanings have no evidence in
  this repo.
- **`freecam_pos`** (World API fork ABI minor 16; appended after `ped_forget_player`;
  `KEROSENE_ADDON_ABI_MINOR` is 16, existing fields and their layout untouched): `freecam_pos(ctx, &out)` gives the
  position of the active creator / free camera so an addon can follow the view instead of the player — the Spooner
  Mode camera (`spooner.cpp` `g_cam.pos`) while Spooner Mode is on, otherwise Detached Freecam / Ghost Observer
  (`freecam::position`; the character's own position while its no-clip fallback is in use). Both are positions the
  host already holds in memory: no natives; UI fiber, read-only. `OK` with `*out` = that position; `NOT_FOUND`
  when no free camera is active (a non-error: the player is on the gameplay camera); `BAD_ARG` (null out, nothing
  written); `NOT_ACTIVE`. `*out` is zeroed on every failure when out is not null.
- **`ped_clear_tasks`, `player_ped`, `ped_hurt_by_player`, `player_side_relation_ex`, `ped_forget_player`** (World API fork ABI minor 15;
  appended after `ped_targets_player`; `KEROSENE_ADDON_ABI_MINOR` is 15, existing fields and their layout untouched):
  - `ped_clear_tasks(ped)`: guarded `CLEAR_PED_TASKS` (not the immediate variant) for a living ped the addon can
    task, so a combat task left on a fighter can be dropped without touching relationship groups. Refuses the
    player's own ped and any ped sitting in a vehicle (`KEROSENE_BAD_ARG`), so it cannot empty a vehicle; `OK`,
    `BAD_HANDLE` (gone, dead, not a ped), `NOT_ACTIVE`, `ERROR` (native faulted or unavailable).
  - `player_ped(out)`: the player's ped handle (`*out` zeroed first). The table had no player-ped accessor before
    (only `player_pos`). `OK`, `BAD_ARG` (null out), `BAD_HANDLE` (no living player ped), `NOT_ACTIVE`. `ped_fight`
    still accepts any taskable target and refuses only dying/gone ones, so an addon can task the player's ped as a
    target; the addon must not.
  - `ped_hurt_by_player(ped, out)`: read-only; 1 when the game records damage on the ped from the player's ped
    (guarded `HAS_ENTITY_BEEN_DAMAGED_BY_ENTITY(ped, player, TRUE, FALSE)`, the native core's Super Punch and
    punch-rules code already call), else 0; zero on every failure. It does not say when the hit happened; Kerosene
    never clears the record itself, but core code (the guard reclaim in Bodyguards, sandbox helpers) and
    `ped_forget_player` do clear damage records, and dead or downed peds give `BAD_HANDLE`, so a lethal hit cannot
    be read back; near misses or splash the game does not attribute to the player may not count. `OK`, `BAD_ARG`
    (null out), `BAD_HANDLE` (gone, dead, not a
    ped or the player's ped), `NOT_ACTIVE`, `ERROR` (no player ped, or the native faulted / is unavailable).
  - `player_side_relation_ex(side, side_to_player, player_to_side)`: same validation and ownership as
    `player_side_relation` (unchanged), but each direction is written separately: the side's attitude to the
    player's relationship group and the player's group's attitude to the side. `OK` when both writes succeed,
    `ERROR` when either fails (`BAD_ARG` for a bad level, an unowned side or the player's own group). Writing the
    player's side `NEUTRAL` while the side stays `RESPECT`/`COMPANION` is intended to keep the player able to aim at
    and shoot the side's peds while they stay friendly towards the player; that crosshair effect is intended but
    untested in game. On addon stop/reload both directions with the player's group are reset to `NEUTRAL` before the
    side is removed.
  - `ped_forget_player(ped)`: core's reclaim sequence for a guard that turned on the player (`bodyguards.cpp`
    reclaim) without the side reset: guarded `CLEAR_PED_TASKS_IMMEDIATELY`, guarded `PED::_REMOVE_TARGET(ped, player)`
    and guarded `CLEAR_ENTITY_LAST_DAMAGE_ENTITY(ped)`. Living, non-player, on-foot ped only; `BAD_ARG` for the
    player's ped, a ped in a vehicle or getting in or out of one, or an unsafe immediate clear
    (climbing, vaulting, downed, ragdolling or in the air); `BAD_HANDLE` gone/dead/not a ped; `ERROR` no living player ped or a native fault. An order may follow in
    the same tick; `ped_hurt_by_player` reads 0 afterwards.
- **`ped_targets_player`** (World API fork ABI minor 14; appended after `peds_near_wide`): `ped_targets_player(ped,
  out)` sets `*out` to 1 when the ped is in combat with the player's ped and 0 otherwise (UI fiber, read-only), using
  the guarded `IS_PED_IN_COMBAT(ped, playerPed)` route core already uses (Bodyguards defence, `ped_info` IN_COMBAT);
  `GET_CURRENT_TARGET_FOR_PED` is never called. Returns `KEROSENE_OK`, `KEROSENE_BAD_ARG` (null out),
  `KEROSENE_BAD_HANDLE` (gone, dead or not a ped), `KEROSENE_NOT_ACTIVE`, `KEROSENE_ERROR` (no player ped); `*out` is
  zero on every failure. `KEROSENE_ADDON_ABI_MINOR` is 14 (15 from the next round); existing fields are untouched.
- **`peds_near_wide`** (World API fork ABI minor 13; appended after `spawn_boat_crew_model`): a wider
  `peds_near(pos, radius, out, cap)` with the same arguments, UI-fiber rule and output rules (an all-zero `pos`
  means the player, entries within `radius` of `pos`, nearest first, at most `cap`). `peds_near` only reads the
  player's own nearby list (about 16 entries), which a crowd beside the player fills; `peds_near_wide` runs a cached
  incremental walk: the player's list, then the nearby lists of the peds found (farthest from the player first, so
  the walk reaches outward), then the occupants of nearby vehicles. The list reads use loose helpers (the same
  managed arrays as `pedsNear`/`vehiclesNear`, without the per-entry native checks), and validity and positions are
  cached per ped: `world::tick` expands 1 ped list (a `GET_PED_NEARBY_PEDS` and a `GET_PED_NEARBY_VEHICLES` call,
  no per-entry natives), reads the seats of 1 vehicle, and re-checks a bounded slice of entries (at most 8, or
  0.5 ms wall-clock, resuming next tick) while an addon has called within the last 1.5 s; idle cost is zero. A call
  does no native work per ped: it filters and sorts the cached entries and costs about two natives. Cached positions
  are therefore about one refresh pass old (roughly 1-2 s for ~90 peds at 20 ticks/s, and up to 5 s for the last
  completed walk), and handles were valid when last refreshed, so callers must still validate them (`ped_info`). The refresh slice is strictly bounded (at most 8 turns; every visited entry counts whether kept or dropped, and the cursor is corrected after dead entries are erased, so a list that vanishes in one slice cannot hang it or starve the rest); the finished walk is snapshotted again just before it is replaced so late-found peds stay served from the last walk; hop and seat handles are checked with the is-a-ped / is-a-vehicle helpers before any list or seat native, and ped_targets_player guards its native with the existing fault guard (`ERROR`, `*out` 0). A walk expands at most 48 lists and finds at most 256 peds and 48 vehicles. It
  completes when every list is expanded and every found vehicle's seats are read, or when it reaches 256 peds (with
  seats still pending, it completes once they are read); candidate handles are checked with the is-a-ped helper. A call
  that seeds a new walk does not expand in the same frame. A completed walk is kept for at most 5 s and served,
  merged with the walk in progress, while the next one runs, so a 1 Hz caller does not alternate shallow results; a
  walk in progress is not restarted at 1.5 s and completes across frames. A moving or driving player does not
  restart the walk: it is recentred and keeps its discoveries. Everything is cleared on `world::reset()`, when the
  player ped changes, or when the world time goes backwards. Every call filters the cached entries by `radius` of
  `pos` (no natives per ped) and sorts nearest first. A rate-limited diagnostic line (at most every 10 s,
  only while addons call it) logs the slowest call and slowest tick step in microseconds. Best effort: a dense crowd
  can keep distant peds out. `peds_near` and `KeroseneApiV1`'s existing fields are unchanged;
  `KEROSENE_ADDON_ABI_MINOR` is 13. Sim test: `tests/sim/addons_test.cpp` (a ped absent from the player's list but
  present in another ped's list is returned; radius and dedupe hold; `peds_near` is unchanged; 1 Hz calls keep the
  last completed walk; expiry and a moving player).
- **`spawn_vehicle_crew_model`, `spawn_air_crew_model`, `spawn_boat_crew_model`** (World API fork ABI minor 12;
  appended after `wanted_state_get`): worker-only forms of `spawn_vehicle_crew`, `spawn_air_crew` and
  `spawn_boat_crew` that take `crew_model` (a model key, not a category) instead of the crew category, and make
  every crew ped of the call with that one model. `crew_model` is resolved like the vehicle/aircraft/boat `model`
  argument; a 0 or unknown `crew_model` is `KEROSENE_BAD_ARG` and a crew model that does not load in 5 s is
  `KEROSENE_ERROR`, both before anything is spawned (the crew model is loaded first and released after the crew is
  seated). In every other respect identical to the category calls: same checks, return codes, vehicle/ped caps
  (`KEROSENE_LIMIT`), out pointers, `peds_cap`, placement, mission entity / engine / velocity setup, ownership in
  the addon's world peds and vehicles, and post-spawn behaviour. The category calls are unchanged.
  `KEROSENE_ADDON_ABI_MINOR` is 12; existing fields and their layout are untouched.
- **`wanted_state_get`** (World API fork ABI minor 11; appended after `body_shape_copy_from_model`): `wanted_state_get(ctx, &state)`
  fills the new `KeroWantedStateV1` (`size`, `wanted`, `score`, `heat`, `flags`): `wanted` is the wanted stars the game
  shows now (`PLAYER::GET_PLAYER_WANTED_LEVEL`, the player ped asked first and the player index as fallback: white,
  flashing, grey and hollow white wanted states), `score` is the law's wanted score (`LAW::GET_WANTED_SCORE`, asked the
  same way: the backup signal while the stars are hollow white and the wanted level still reads 0) and `heat` is the
  highest red heat tier in Kerosene's police records known now (0..6; 0 none known; -1 not known yet or not
  supported). `flags` is `KEROSENE_WANTED_HEAT_LOOKING` (1) and `KEROSENE_WANTED_HEAT_UNSUPPORTED` (2). UI fiber or a
  worker job, read-only, never waits; out contract as the other sized structs (`KEROSENE_NOT_ACTIVE` first with `out`
  untouched, a null or short `out` returns `KEROSENE_BAD_ARG` untouched, otherwise `out` is zeroed with `size` set and
  filled on `KEROSENE_OK`). While an addon keeps calling it, the heat subsystem looks for the police records on its
  own: the existing low-priority resident-pages search on its thread, started at most every 4 s while `wanted` or
  `score` is above 0 and for 15 s after they drop to 0, never on the caller's fiber, and it stops when nobody asks or
  there is nothing to find. Once the records are known `heat` is read live on every call and drops to 0 when the game
  ends the heat. Automatic searches that find no records are logged at most once a minute (Clear Heat, the icon
  switches and their logs are unchanged). On a game build other than 1.0.2.1 `heat` is -1 with
  `KEROSENE_WANTED_HEAT_UNSUPPORTED` and nothing is searched. `KEROSENE_ADDON_ABI_MINOR` is 12; existing fields and
  their layout are untouched.
- **Model catalog and `body_shape_copy_from_model`** (World API fork ABI minor 10; appended after `world_ped_limit`):
  `body_shape_model_count(ctx, filter, &count)` and `body_shape_model_info(ctx, filter, index, &info)` enumerate the
  Model Changer's ped catalog (`models::list(PEDS)`) deterministically: each model key once, key 0 skipped, rejected
  models (`state -1`) never listed, ordered by lowercased internal name then label then key; `filter` null/empty is
  all, otherwise a case-insensitive substring of internal name, display label (`peds::nameOf`) or category. New
  `KeroBodyModelInfoV1` (`size`, `index`, `total`, `reserved`, `model`, `state` 1 accepted / 0 unchecked, `name[64]`,
  `label[96]`, `category[64]`, text cut at a UTF-8 boundary). `body_shape_model_count` returns `KEROSENE_NOT_ACTIVE`
  before touching `out_count`, `KEROSENE_BAD_ARG` untouched for null `out_count`; `body_shape_model_info` returns
  `KEROSENE_NOT_ACTIVE` before touching `out`, leaves a null/short `out` untouched with `KEROSENE_BAD_ARG`, and
  otherwise always writes a valid zeroed `KeroBodyModelInfoV1` with `size`, `index` and `total` filled (index out of
  range: `KEROSENE_BAD_ARG`). `body_shape_copy_from_model(ctx, model, radius, out)` is a UI-fiber call (no waits,
  nothing spawned) that copies onto the story character played now (Jason/Lucia only) the live absolute
  body-control values of the **nearest live human NPC of that model already within `radius` metres** (0 = default
  50 m, else finite 1..100 m; model 0 or bad radius `KEROSENE_BAD_ARG`), skipping the player, hidden story ped,
  bodyguards, dead, dying, ragdolling and non-human peds; matching peds are tried nearest first through the same
  core copy as `body_shape_copy_from_ped` and one without shared controls is skipped for the next, returning
  `KEROSENE_ERROR` when none is nearby or none has controls the character has, `KEROSENE_UNSUPPORTED` when the
  runtime is unavailable, the model isn't a ped model in this build or the player isn't the story character. The
  `KeroBodyCopyV1` out contract (NOT_ACTIVE untouched, valid out zeroed on later returns, success filled with
  `source_model` = model and `source_label` = `peds::nameOf(model)`), throttling, no-op polling and storage match
  the other copy calls. `KEROSENE_ADDON_ABI_MINOR` is now `10u`; `docs/ADDONS.md` describes the calls.
- **Configurable per-addon World API ped cap; `world_ped_limit(ctx)` getter** (World API fork ABI minor 9; appended
  after `body_shape_copy_clear`): the hard-coded 48 owned-ped cap is now the setting `addon_max_world_peds` (default
  48, clamped 8..512) in **Settings > Advanced > Addon Settings > Limits > Max World Peds**, saved in `settings.ini`
  with the other Addon Settings and applied immediately. Every owned ped counts against it alike (spawned peds,
  vehicle/boat/air crews and adopted peds) and over it the call returns `KEROSENE_LIMIT`; the ped-limit diagnostic
  now logs the active cap. `world_ped_limit(ctx)` returns the active cap (8..512) from the UI fiber or a worker job,
  or 0 when `ctx` isn't an active addon; no out pointer, no waits, never returns `KEROSENE_LIMIT`. Check
  `KEROSENE_API_HAS(api, world_ped_limit)` first. `KEROSENE_MAX_WORLD_PEDS` stays 48 as the legacy compiled default;
  `KEROSENE_WORLD_PEDS_MIN`/`_MAX`/`_DEFAULT` (8/512/48) are added. `KEROSENE_ADDON_ABI_MINOR` is now `9u`.
- **`body_shape_copy_from_ped` / `body_shape_copy_nearest` / `body_shape_copy_info` / `body_shape_copy_clear`** (World
  API fork ABI minor 8; appended after `takeover_resume_now`): copy another living human ped's absolute body-control
  values (`kControls`, the 35 body controls only) onto the story character played now (Jason or Lucia only;
  `KEROSENE_UNSUPPORTED` when transformed, loading, switching, screen faded or dead). Source peds are validated
  (own `KeroHandle`, living human, not the player, the hidden story ped or a bodyguard for `_nearest`, not
  ragdolling, has a body store and at least one control the character's store also has; otherwise nothing is
  written and `KEROSENE_ERROR` / `KEROSENE_BAD_ARG` is returned). Values are the source's live raw frame values at
  call time, not a rest-pose snapshot (mid-animation values are copied as seen; dead, dying and ragdolling peds are
  refused, and `_nearest(radius, out)` scans 1-50 m, `KEROSENE_BAD_ARG` outside, skipping them). The copy stores
  exact raw targets clamped to -0.5..1.5 per control id in the character's `Shape::abs` map, zeroes all body
  percent sliders so it replaces them, keeps `base`/`own` (restore target), records the source model key and
  display label, and is saved under the existing `jason.*`/`lucia.*` keys: `jason.abs.<8-hex id>=<float>`,
  `jason.copy_source`, `jason.copy_model` (same for `lucia`, 128-entry cap, exact 8-hex ids and 16-hex model
  validated, values clamped on load, no keys written when empty). The copy is a setting per story character like
  the sliders: it persists across relaunch, save load, death/respawn/rebuild and Jason<->Lucia switches (the ped or
  lead tracked before gets its own base back when it is still the same live ped, including the hidden lead; the new
  ped re-reads its base and gets its character's stored copy; a copy call syncs that per-ped tracking first so a
  fresh copy is never dropped against a stale ped, and stored copies are never dropped on switches). It is cleared
  only by Reset Body / Reset Everything, `bodyshape::resetAll()` (Reset Kerosene) or moving a slider for a control
  (a Body macro / Random Body drops the controls it sets); `bodyshape::off()` (Unload) restores the ped's own body
  but keeps the stored copy/sliders/profiles like other settings. Applied every tick as absolute targets for the
  controls present on the ped with the same fight/let-go/restore handling (a control the game keeps resetting is
  let go, remains stored and counted in `copied`). Repeating the identical copy is a no-op (`KEROSENE_OK`, no
  save/touch/guard reset/log); a changed copy is stored at most once per 0.25 s (`KEROSENE_ERROR` inside the gap);
  failure logs are throttled to one per 2 s per call. Buffers: `KEROSENE_NOT_ACTIVE` is returned first, before
  `out` is read or written (`out` left untouched, even a null or stale one); on every other return any valid `out`
  (non-null, size 0 or >= struct) is left a zeroed `KeroBodyCopyV1` with size set, including BAD_ARG / BAD_HANDLE;
  a null or short `out` is `KEROSENE_BAD_ARG` and unwritten. `_info` and `_clear` are state-only (no live target: they
  work while dead, loading, transformed, faded or switching) and name the character played now, else the known
  story ped (`game::basePed`), else the last story character identified this session (`_clear` clears both when
  none can be named). `_info` fills `KeroBodyCopyV1` (`size`, `flags` `KEROSENE_BODYCOPY_*`
  SUPPORTED/READY/ACTIVE/EXACT, `copied`, `clamped`, `skipped`, `source_model`, `source_label[64]`). Menu note:
  while a copy is active its controls ignore the body percent sliders; the open menu is not refreshed and may show
  those sliders at 0 or their previous position until reopened, while `_info` reports ACTIVE/EXACT. UI-fiber
  calls, guarded SEH core (`g_coreFault`), no waits; return codes `KEROSENE_OK`, `KEROSENE_BAD_ARG`,
  `KEROSENE_BAD_HANDLE`, `KEROSENE_NOT_ACTIVE`, `KEROSENE_UNSUPPORTED`, `KEROSENE_ERROR`.

- **`body_shape_info` / `body_shape_control` / `body_shape_set` / `body_shape_reset`** (World API fork ABI 1.7, minor
  7; appended after `world_timers_reset`): a per-model Body Shape profile of the 35 body controls (`kControls`, no face,
  fit, bounce, size, standing or pose hooks) for each non-story human model the player becomes. Stored in `bodyshape.ini`
  as `model.<16-hex key>.name` / `model.<16-hex key>.body.<control key>`, never colliding with `jason.*`/`lucia.*`;
  zero or absent is no profile, at most 256 models (a 257th is refused with `KEROSENE_ERROR` and logged; the file load
  skips extras the same way). The ped's own body is read fresh from its body-control store before the first write
  (waiting up to 2 s for a new ped's store values to fill in, e.g. right after `setPlayerModel`; the base is never
  saved), the ped is identified by pointer, Entity Component Store id and handle (a new ped at a reused address gets
  its own base and writes), only controls that ped's store has are changed, and the game's resets are handled like
  Jason and Lucia (fight counter and let-go list start over when a profile value is set or reset). The base is
  restored on reset, model/ped change, or unload. Profiles are settings: `bodyshape::off()` (Unload / Reset
  Settings) keeps and saves them like `jason.*`/`lucia.*`; `body_shape_reset(all=1)`, `resetAll()` (Reset Characters
  / Reset Kerosene) and Reset Kerosene moving `bodyshape.ini` aside clear them. `body_shape_control` reports
  `has_less`/`lo` for the clamp the player's ped actually gets (paired -100..150 only when its store carries that
  control's "less" pair, else single -50..150), and the saved-file load clamps by the same rule. UI-fiber calls; on
  the story character the info flags `KEROSENE_BODYSHAPE_STORY` and the setters return `KEROSENE_UNSUPPORTED`;
  `KEROSENE_ERROR` for no ped, the 256-model cap or a core fault. No core menu rows: the addon draws the UI.
- **`takeover_info` / `takeover_remember` / `takeover_forget` / `takeover_set_auto` / `takeover_resume_now`** (fork ABI
  1.7; appended after the `body_shape_*` calls): remembers the non-story model and exact outfit the player became in
  its own `Kerosene\takeover.ini` (not a Saved NPC slot; model, label, encoded outfit, pieces, `auto=0` default).
  `takeover_remember` is worker-fiber only (captures the outfit, may learn looks; re-checks the ped, life, model and
  transformation after the capture before keeping anything); the others work on the UI fiber. `takeover_set_auto`
  rolls back and returns `KEROSENE_ERROR` if `takeover.ini` can't be written. Auto-Resume runs **at most once per
  save load** (a loading-screen fade with the player ped gone or replaced, or the first player ped of a Kerosene
  start; death/respawn fades and Kerosene's own restores with no load fade — Phone Guard, death, Failsafe, recovery,
  swap — don't count, so internal restores never re-fire). It fires once the story character has been in control for
  4 s with no busy job, fade/switch, cutscene (`IS_CUTSCENE_PLAYING`), mission/activity or unreadable mission
  (`weatherfix::missionNow()` must be 0), or phone task; the worker job re-checks that predicate at its top before
  switching. Enabling auto mid-session applies from the next save load only (the tick with auto off, `set_auto(true)`,
  `remember` and `resume_now` mark the current load handled); manual `resume_now` always works. It brings the model
  (and outfit through the Model Changer's `becomeIn` path) back. Automatic resumes that fail, or are undone right
  after (back on the story character within 15 s, e.g. Failsafe), count; 3 consecutive failures switch Auto-Resume
  off (saved, logged, notified); a stable resume or turning auto on resets the count; manual resumes don't count.
  Explicit Model Changer > Restore Original Character clears the remembered takeover; the Phone Guard, death,
  Failsafe and the story's own restores do not. Reset Kerosene (Reset Settings) moves `takeover.ini` aside with the
  other settings files. `takeover.ini` format: `remember.model`, `remember.label`, `remember.outfit`,
  `remember.pieces`, `auto`.
- **`world_timers_reset`** (World API fork ABI 1.6, minor 6; appended after `item_give`): an addon can ask Kerosene
  to reset open-world cooldown timers with a `mask` of `1` gang hideouts, `2` vehicle fences (sale cooldown and
  daily cap), `4` vendor restock timers and `8` all groups (any non-zero combination of those bits is accepted;
  anything else is `KEROSENE_BAD_ARG`). It returns the number of timers/counters reset (0 or more) or a negated
  `KEROSENE_*` code on error (`-KEROSENE_NOT_ACTIVE`, `-KEROSENE_BAD_ARG`, `-KEROSENE_NOT_IN_JOB`,
  `-KEROSENE_ERROR`), like `vehicle_unload`. Worker-fiber only. **The backend behind it (`src/worldtimers.cpp`) is
  inert for now:** no timer address, offset or signature is mapped for game build 1.0.2.1 (`1794606036`), so it
  checks the build and the worker fiber, logs one throttled `worldtimers:` line per second, reads and writes
  nothing and answers `-KEROSENE_ERROR` until a live-session discovery pass fills in the table (slots are cleared
  under SEH, this build's table only). The fork's ABI minor is 6; upstream's official 1.2 and 1.3 fields come first
  and every fork field keeps its relative order after them in the table.
- **`item_give`** (World API in this fork, appended after `ped_ammo_set`; fork ABI minor 6): an addon can give `count` (1..99)
  of a game item hash to your inventory through the same transaction as the Item Spawner, and it is marked found in
  the game's collection. Worker-fiber only (`KEROSENE_NOT_IN_JOB` outside a `post_job` job); `KEROSENE_BAD_ARG` for
  a count out of range or an unknown item, `KEROSENE_ERROR` when the game refused. The fork's ABI minor is 6;
  upstream's official 1.2 and 1.3 fields keep their place before the fork tail in the table.
- **`ped_ammo_get` / `ped_ammo_set`** (fork ABI 1.6, minor 6; appended after `ped_release`): finite ammo for one of your peds,
  counted by Kerosene. No native on game 1.0.2.1 reads or sets a ped's rounds (the read is stale, the empty-all does
  nothing, the set-by-type ignores lower values, `SET_AMMO_IN_CLIP` crashes, #115), so `ped_ammo_set` with
  `KEROSENE_AMMO_FINITE` tracks the ped with `total` rounds for a weapon (0 = the gun in hand) and Kerosene takes a
  round off per shot it sees, at a typical fire rate per weapon class. The count is an **estimate**, and `ped_ammo_get`
  returns it for a tracked ped and `KEROSENE_UNSUPPORTED` (return code 11 in this fork) for an untracked one. The ped's infinite clip
  is switched off; with `KEROSENE_AMMO_STRIP_WHEN_EMPTY` (flag 2) the gun's carry class is removed from the ped at 0
  rounds so it falls back to its other guns, melee or unarmed, and without the flag the count just sits at 0. The
  tracker keeps one entry per ped: a new set replaces the ped's earlier one, and a spent (stripped) entry is not
  refilled for that same gun. Resupply by untracking (a set without `KEROSENE_AMMO_FINITE`, which needs no weapon and
  works on an unarmed ped too), giving the gun again and setting with `KEROSENE_AMMO_FINITE`. `ped_ammo_set` is
  worker-fiber only (`KEROSENE_WRONG_FIBER` otherwise); up to
  64 tracked peds per addon (`KEROSENE_LIMIT` beyond, nothing changed).
- **Riot Mode gained a "Riot: Finite Ammo" sub-option**: each rioter's gun is estimated to hold 90 rounds; the rioter
  is tracked the same way, and when the estimate runs out the gun's carry class is removed so the rioter falls back
  to its other weapons, or to melee. A rioter is never given a fresh budget for a gun that was stripped from them.
  The counting stops when the option is switched off or the riot ends.
- **Lab-only NPC line-of-sight diagnostic** (developer lab builds, `KEROSENE_LAB`; no menu, no addon API, no ped
  touched): `lab.run` commands `see probe on [RADIUS]` / `see probe off`, `see nearest` and `see target`. While on,
  one `see:` log line every 0.5 s for the nearest hostile-ish ped within the radius (default 60 m, 5..150) with
  `CAN_PED_IN_COMBAT_SEE_TARGET`, `HAS_ENTITY_CLEAR_LOS_TO_ENTITY`, a budgeted shape probe from its head to the
  player's chest, its seeing range, its combat flags, and the player's crouch, speed and the clock; `off` logs a
  summary of the samples. Read-only: it changes no ped's behaviour.

### Changed

- **`ped_info` cheapens and `perf_log=1` names the addon that took the time** (unverified in game; no ABI, header or
  version change): `ped_info` no longer asks `DOES_ENTITY_EXIST` twice (the `IS_ENTITY_A_PED` check already checks
  existence) or `IS_PED_HUMAN` twice (the answer is reused for `kind` and `category`), and `models::find` now uses a
  per-kind first-index hash map rebuilt on catalogue load/reload (same first match for duplicate keys, same pointer
  into the model list). Both vehicle reads stay: `vehicleUsing` can still name the car while getting in or out when
  `inAnyVehicle` is false, so skipping it would change `vehicle`. No alive, position, health, side, combat or armed
  state is cached; dead peds still short-circuit before the vehicle/armed reads, and every guard and `nativeUsable`
  check stays. `perf_log=1`'s 10 s `perf:` line now adds a bounded per-addon breakdown of `addons::tick` (up to 8
  addons by id, the rest summed as `+other addons`; average and worst ms a frame over the window; ids copied so a
  retired addon's name cannot dangle; UI-fiber tick only, so worker-fiber time spent in `WAIT` is not counted) and
  `ped_info`'s call count and total ms (every call, including early returns; timed only while `perf_log=1` is on).
- **Indoor spawn placement** (World API fork ABI minor 20; no new field or table entry; `KEROSENE_ADDON_ABI_MINOR`
  is 20; unverified in game). With `AVOID_ROOF` and the player under a roof, a foot `find_spawn_point` /
  `spawn_ped_placed` query looks for the player's own floor inside the building: a ground probe started 1.5 m above
  his feet (never z=1000, which answers the roof indoors; new guarded `engine::world::groundZFrom`), within 1.5 m of
  his feet; same-building evidence from the player's trusted interior id or a clear chest-height line plus an interior
  id or a roof overhead at the candidate (only finished shape probes count); standing room from a headroom probe and
  four 0.5 m wall rays; separation from live nearby peds and placements of the last 5 s on that floor instead of the
  64-point outdoor memory. Phases: the requested ring (at most 24 of 60 probes), then near steps around the player,
  each with a guaranteed probe share (12/12/6/6, unspent probes carry forward), outer bound (40/14/8/14 m) and sample offsets, clear distance relaxed
  8 -> 5 -> 3 m (never under 3 m); a step that runs out of its probes moves on to the next. Only for the
  roof-but-not-inside gate with `NO_STREET`, a fourth step (`level floor in view`) also accepts a confirmed floor at
  the player's level with a finished clear chest line and normal standing-room checks, no roof needed (never when the
  interior id is trusted). Then, for war queries, confirmed street-level points outside within 60 m (AVOID_ROAD,
  `OUT_OF_SIGHT` and hard `NEAR_COVER` honoured; the vehicle node must be within 10 m horizontally and 1.5 m
  vertically of the surface, so a low roof cannot pass; `PREFER_COVER` is not scored there). Under a roof with a
  trusted interior id the old pavement ring, ring fallback and scatter no longer accept anything; with a roof but the
  interior vote saying outside (bridges, trees, awnings, id-0 buildings) the old search runs first and the indoor
  search follows it when it failed (ally calls skip the old paths); for that gate an
  old-path point within 60 m whose surface is at least 2.2 m above a floor at the player's level found just under it
  is rejected as `roof` (the ring-fallback nudge checks it too), the indoor steps also reject `AVOID_ROAD` points
  within 4 m of a vehicle node, and the old ring re-checks that the addon is still active after its collision waits.
  `KEROSENE_SPAWN_NO_STREET_FALLBACK` (bit 64; Ped War ally calls set it) skips the street
  fallback: indoor floor or `KEROSENE_NOT_FOUND`. Frames: one wait before every second full candidate and after
  every 8 indoor candidates checked without a shape probe (4 in the street fallback); a walking player re-bases the
  snapshot (silently within 1.5 m, at most twice for larger jumps), while a floor/building change or addon
  deactivation stops the search without placing or remembering (no cover scoring after a stop, no ped created after a
  stop: `KEROSENE_NOT_ACTIVE` for deactivation, else `KEROSENE_NOT_FOUND` with an "interrupted" log line). The
  street fallback takes the player's position after any re-base; a candidate rejected only as `near` does not
  count toward the frame yield.
  60 probes plus the 12-probe cover budget; indoor work stops 0.25 s before the 0.8 s cap when a
  street fallback may follow. Outdoor, road and water queries unchanged (the old-path roof check never runs for
  them); hosts without the change ignore the bit. Reject tally now splits `height`, `interior`, `no floor`,
  `blocked`; methods "indoor floor", "indoor floor+cover", "indoor floor (open)",
  "indoor floor (near player, N m clear)", "level floor in view", "street fallback", "street fallback (open)".
  `tests/indoor_spawn_test.cpp` checks the pure rules and a sampling simulation with the real helpers (empty 6x6 m
  room and 3x15 m corridor, 4000 seeds each: 4000/4000 queries hit in both); not yet
  tested in game.
- **`ped_give_weapon` equip on a ped seated in a vehicle now logs what the game really holds**: the equip step is the
  same `SET_CURRENT_PED_WEAPON` as on foot (nothing else is used or documented for a seat; on foot unchanged). For a
  seated ped, one log line per requested weapon hash per 1 s (8 round-robin slots) records the ped, vehicle,
  requested hash, the held hash before and after the equip (polled at most 8 frames; the ped is re-checked after
  each wait and a ped gone during the wait returns `KEROSENE_BAD_HANDLE`) and a fault-guarded `IS_PED_DOING_DRIVEBY`
  read. Diagnostic only, not yet tested in game; no ABI or header change.
- **`ped_give_weapon` accepts a ped the addon itself spawned with `spawn_ped`**: besides the World API peds and
  adopted peds it already accepted, a living ped from the addon's own `spawned` list is accepted too, so an addon
  can arm peds it created with the simple spawn calls. Every other ownership check is unchanged.
- **`Kerosene.asi` addon API table grew by nine World API fields** (`body_shape_*` four, `takeover_*` five);
  `KEROSENE_ADDON_ABI_MINOR` is now `7u`. Everything before them (stock 1.3 and the fork's 1.6 tail) keeps its
  exact place and layout.
- **Model Changer > Restore Original Character** now also forgets a remembered non-story takeover (one log line).

### Fixed

- **Finite ped ammo: a set of 0 rounds with `KEROSENE_AMMO_STRIP_WHEN_EMPTY` now strips the gun**: `ped_ammo_set`
  with FINITE|STRIP at 0 used to leave the entry unstripped at 0 (only a poll after firing the last round marked it
  spent). It is now marked spent at once and the next poll removes the gun's carry class through the same strip job
  (also when the set named no gun hash and a gun appears in hand later), but only while the ped still has that
  weapon hash (guarded `HAS_PED_GOT_WEAPON` check before queueing and when the job runs: no longer has it ends the
  attempt without removing anything, an unreadable check strips nothing and retries once a second, and a read of -1
  when the job runs ends the one-shot job without stripping). A set for a spent, stripped entry of the
  same gun still does not revive it (it answers `KEROSENE_OK` and leaves the entry unchanged); sets without STRIP,
  untracking and the one entry per (owner, ped) rule are unchanged. Not verified in game.
- **Seated `ped_give_weapon` diagnostic wait runs only when it logs**: `api_ped_give_weapon` waited up to 8 frames on
  every in-vehicle equip give even when its seated-equip log line was rate-limited. The wait now runs only when a
  line will really be logged; the equip call and the on-foot path are unchanged, and a ped deleted during the wait
  still returns `KEROSENE_BAD_HANDLE`. Not verified in game.
- **`ped_give_weapon`: a ped deleted during the give is not a failed weapon**: when `giveWeaponItemAmmo` fails and
  the ped is no longer taskable (deleted or dead during the give), `api_ped_give_weapon` now returns
  `KEROSENE_BAD_HANDLE` instead of `KEROSENE_ERROR`, so addons do not count it against that weapon hash (a live ped
  with a failed give still returns `KEROSENE_ERROR`). Not verified in game.
- **World API placement checked `AVOID_ROOF` on the ring fallback near the player**: when the ring search found no
  valid candidate, the fallback (including the 1.5-4 m scatter and `spawn_ped_placed`'s nudge) skipped the roof /
  interior check and could return a point over 6 m above or below the player or in another interior when the player
  was indoors. With `AVOID_ROOF` and a known player, fallback points within 60 m of the player now pass the same
  check and need a ground Z answer: the ring tries up to 8 points, the last-resort scatter tries up to 8 (with the
  remembered-point/player separation checks near the player), and `spawn_ped_placed`'s nudge uses the search's
  player snapshot and checks even when the nudge would cross 60 m. If none passes, `find_spawn_point` and
  `spawn_ped_placed` return `KEROSENE_NOT_FOUND` (10) without spawning or remembering a point, and the host logs a
  rate-limited `world: no safe spawn point` line with the reject tally. Far fallbacks (accepted as before) and
  queries without `AVOID_ROOF` are unchanged. Not yet tested in game.
- **World API: `wanted_get` reports the player's wanted level again and `wanted_clear` clears it**: both now pass the
  player ped (the form the game's watch uses), with the player index as fallback, so `wanted_get` no longer reports 0
  while the player is wanted.
