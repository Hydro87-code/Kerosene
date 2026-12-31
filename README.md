# Kerosene, Hydro87's fork (PC): 0.15.6 PC beta 16

<p align="center">
  <img src="https://github.com/user-attachments/assets/eb4a60bf-39e7-4843-a749-6da4acd803c0" alt="Kerosene.gg" width="55%">
</p>

<p align="center">
  <img src="https://github.com/user-attachments/assets/aadce566-5bf6-4934-87b0-90f92bcfca14" alt="Kerosene menu: Main Menu, Search All, Favorites, Give Weapons and Item Spawner" width="100%">
</p>

<p align="center">Everything in <b>Kerosene 0.15.6-alpha</b>, the free, open-source story-mode menu for <b>GTA VI</b>, plus the features below.</p>

> **This is an unofficial fork.** The original is [ACDevkit/Kerosene](https://github.com/ACDevkit/Kerosene) ([kerosene.gg](https://kerosene.gg)).
> Please don't report this fork's bugs there. It's a beta: most of what's below was checked in a simulator, and not every
> part has been confirmed in the game. **Make a separate save before you use anything that changes your garage.**

## New in beta 16

**Flying Car:** fly the vehicle you drive with Noclip's controls, but solid. It points where you look, hits things without taking
damage, and keeps its speed when you switch it off. Under **Vehicle > Flying Car**.

Since beta 14, **ViceHook comes with it:** on Tequila there is nothing else to install.

Since beta 13, everything the original Kerosene 0.15.6 brought:

- **Mod Shop Anywhere opens on Tequila 1.0**, and the Anywhere menus load without the big FPS drop
- **The weather you pick stays**, also on launchers with a weather fix of their own
- **Make It My Personal Vehicle** no longer makes the car disappear
- **Training locks** no longer wear out your health and stamina, and **KERO Radio with VISE** should no longer crash the game
- **Searches** find every Turkish i and accented capitals

Who made and reported each: the [changelog](CHANGELOG.md).

## What this fork adds

### Vehicles

- **Replace a Garage Vehicle:** the vehicle you're in takes the place of one in your garages, or goes in the next free spot, also
  when the shops refuse it. Vehicles that are out are listed too, and **Correct Its Name** puts the right name in the phone app.
  Save to a new slot and load it before you bring the vehicle out.
- **Variants & Presets:** switch the vehicle you're in between every factory version, mod kit and livery, with the active one marked
  and its colors and extras named where they can be read.
  - **Save Current as Variant** keeps the vehicle as it is now as a variant of your own, marked *Saved by You*.
  - **Rebuild Vehicle** builds the variant fresh, so turrets and bodies work. Your saved ones too.
  - **Find Missing Variants** looks through the running game for versions the lists don't have.
- **Previews that move with you:** the highlighted vehicle, person or animal shows see-through in front of you, on foot or while
  driving, and goes where you look. Set how solid it is with **Preview Opacity**.
- **Placement:** spawn a vehicle beside you, on the closest road, or **At the Preview**.
- **Get in Nearest Vehicle:** up to 100 m away, at the wheel or in a free seat. **Instant Repair** is the first row of the page.
- **Clearer categories:** *Police & Emergency* together, *Military* on its own, and *Not in the List* for models the lists lack.
- **Standout Vehicles and Liveries:** 286 one-of-a-kind vehicles, filtered by class and by the game's own categories (Ultra-Luxe,
  Street Racer, Stock Car, Mudder...). From [Xantoross](https://github.com/Xantoross)'s [#608](https://github.com/ACDevkit/Kerosene/pull/608); the category filter is this fork's.
- **3D Vehicle and Weapon Workshops, Mod Shop > Colors, Vehicle Stats and Settings > Units**, also from #608.

- **Flying Car:** Noclip's controls for the vehicle you drive, with its collision on. It climbs and dives with the camera like a plane,
  takes no damage, and keeps its speed when you switch it off. Its hotkey is **Delete** (Settings > Hotkeys, right under Noclip), and it can have a controller one.

### Player

- **Heal & Restore Vitals** also gives a meal's health, stamina and Focus buffs, for 24 game hours.

### Controller and Noclip

- **The open menu keeps the d-pad to itself**, and a button still held when the menu closes stays out of the game until you let go,
  so it doesn't open the phone camera.
- **Noclip has the whole controller.** Guns and turrets don't fire while you fly.

| In Noclip and Flying Car | PlayStation | Xbox |
|---|---|---|
| Fly | sticks | sticks |
| Down / up | L2 / R2 | LT / RT |
| Slow / fast | L1 / R1 | LB / RB |
| Change the speed | d-pad up / down | d-pad up / down |
| Stop | hold Circle | hold B |

### Menu

- **Text that doesn't fit slides past** on the row you're on, so nothing stays hidden behind "...".
- **Switched On** (bottom of the Main Menu): everything you've switched on, from every page, in one list.
- **Pictures on more pages** (Mod Shop parts, paint, clothes, weapon parts, saved vehicles, your garage), from
  [afkarxyz](https://github.com/afkarxyz)'s [#151](https://github.com/ACDevkit/Kerosene/pull/151) and [Hemmer-Zsy](https://github.com/Hemmer-Zsy)'s [#598](https://github.com/ACDevkit/Kerosene/pull/598).
  Vehicle pictures sit at the top right, clear of the preview.
- **Less work each frame** with the menu open and in Noclip.

### Fixed

- A crash when Freight Train was highlighted in the Vehicle Spawner.
- Previews that got stuck in a helicopter or plane and dropped real vehicles on you.

What changed in each beta: the [changelog](CHANGELOG.md).

## Download and install

This fork's build is made for **Tequila** and **larp-more-better**, on GTA VI 1.0.2.1 (the Xbox Series build).

1. Download the newest zip from [this fork's releases](https://github.com/Hydro87-code/Kerosene/releases/latest).
2. Extract the whole zip and close the game.
3. Double-click **`update-tequila.bat`** on Tequila, or **`update-larp-more-better.bat`** on larp-more-better. It keeps a copy of your
   previous `Kerosene.asi` in `Kerosene-backup`, and leaves your settings, saved vehicles, outfits and themes alone.
4. Start the game and press **F4**, or **R1 + d-pad left** (RB + left) on a controller.

**To update,** do the same with a newer zip. Don't use `update.bat` or the Kerosene Installer: they install the original
Kerosene over this fork. That's also how you go back to it.

Builds newer than the last release are under **Artifacts** in
[this fork's builds](https://github.com/Hydro87-code/Kerosene/actions/workflows/build-pc.yml?query=branch%3Apc-variants+is%3Asuccess) (sign in to GitHub first; each is kept for 30 days).

The zip brings the newest official [ViceHook](https://github.com/0x000NULL/vicehook), which runs Kerosene, and the updater puts it in. Never had Kerosene in
larp-more-better? Install the [original](https://kerosene.gg/docs/#install) there once first, so its loader is set up right.

## Branches

| Branch | What it is |
|---|---|
| `main` | This page and the newest PC version |
| `pc-variants` | Where the PC version is worked on and built |
| `ps5` | The separate PS5-only version (beta), based on Kerosene 0.15.0 |
| `kerosene-pr` | This fork's own features on plain 0.15.5-alpha, without the parts from #598 and #608 |

## Everything else in the menu

This comes from the original Kerosene:

- **Player:** God Mode, health regeneration, armour, consumables, Never Hungry, No Ragdoll, No Vehicle Ejection, Run Speed up to 5x,
  Sprint Indoors, Super Jump with Explosive Landing, Unlimited Focus, Clean Up, invisibility, wanted level (up to 6 stars, with a
  lock), Heat, Criminal Profile, Training Levels, Relationship, Swap Character, Noclip, First Person, cash and BuckMe
- **Model Changer:** become any of 2,540 peds, 304 animals among them (with controls to attack, jump, call and fly);
  Wear Their Look, Play as or Copy the Nearest NPC, Saved NPCs, Saved Character Looks, Restore Character
- **Wardrobe:** the game's whole 6,311-piece catalog for Jason, Lucia and any ped, plus 10,001 NPC pieces (police, SWAT
  and military gear, novelty masks, animal costumes); outfits saved 1:1, changes kept in your save, Add All to
  Wardrobe, Character Looks, Take Off Everything, Body Layers, Body Shape (EXP) with Body Presets, Clothes Only outfits, Always Shoeless, and the game's own
  Wardrobe, Clothes, Barber, Nails and Tattoo menus anywhere (EXP)
- **Weapons:** all 130 weapons and their 130 unique variants, with pictures; Customize Weapons (every part, finish,
  colour and camo, with stats and the game's own builds); Saved Weapons and Loadouts (200 each, saved 1:1); No Spread
  and No Recoil, infinite ammo, Aim Assist, explosive and incendiary rounds, one-hit kills
- **Vehicles:** all 327 models by their real names, each with its picture from the game, every version and preset
  (police, taxi, lifeguard...); a Mod Shop with every slot, part and rim style; Wheels & Tires, Saved Vehicles (up to
  200), Brake Power, repair and performance, Always Clean, custom paint, nitrous, Police Siren, KERO Radio, Auto Drive, Handling Tuner, your own license plate, Surface Grip, Vehicle Jump, fuel
  and keys, Mod Shop Anywhere (EXP) and Make It My Personal Vehicle (EXP). **Drivetrain & Sound:** manual gearbox and clutch, launch control, traction and stability control, exhaust
  pops and burble, and a tachometer
- **Spawner:** vehicles, peds and bodyguards who follow and fight for you, and Heal Bodyguards; Spawn by Hash for anything the game has, by
  hash or name; the Item Spawner's 1,627 items (STAKS cards, treasures, magazines, books, valuables, story items)
- **Teleport:** to the waypoint or 1,414 named places, saved spots, coordinates, and undo; always lands on the ground
- **World:** time and every weather, Match PC Clock, Faster Clock and Random Weather (EXP), falling snow (EXP), Fix Game Weather, No Restricted Areas (EXP), Clear Area, Reveal
  Map, Open Nearest Vault, traffic and ped density, riots, gravity
- **Mission:** Auto-Skip When You Fail, Skip Cutscenes, Pause Mission Timers (EXP), Force Mission Fail (EXP)
- **Director tools:** screenshots, freecam, Ghost Observer, Clean Recording Mode, slow motion, speedometer, ESP and minimap blips,
  1,424 animations, NPC Inspector
- **Spooner:** place, drag, rotate, freeze and attach objects, vehicles and peds from a free camera, with a searchable
  browser of about 4,800 objects and every vehicle and ped; works on a controller too
- **Sandbox:** 24 toys, from Tornado, Black Hole and Vehicle Gun to Super Punch, Telekinesis, Meteor Shower and Zombie
  Mode
- **Menu:** Search All (type to find anything in the menu), Favorites, Remember Options, Key Bindings, hotkeys on
  keyboard or pad, 11 languages, themes, addons, the Workshop, Export Diagnostic Log, and Reset Kerosene

What was new in 0.15.6, 0.15.5 and 0.15.0 is in the [changelog](CHANGELOG.md). The original's features and their status: [docs/FEATURES.md](docs/FEATURES.md) and [kerosene.gg](https://kerosene.gg/#status).
No badge means checked in game; **EXP** means built on game functions not yet confirmed in game (Settings >
Experimental Options can lock them); **N/A** means the game has no function for it yet in 1.0.2.1. *Settings > Advanced
> Diagnostics* checks them live.

## Languages

English, 简体中文, 한국어, Français, Deutsch, Italiano, Polski, Español (Latinoamérica), Português (Brasil), Русский and
Türkçe. Choose one in **Settings > Language**, then reload the plugins. Newer texts still show in English: about 200 in Chinese, Korean and Turkish, about 1,250 in the others.
Item, weapon, vehicle and clothing names are the game's own in each language where Kerosene has them; people's and
places' names stay in English. To translate or fix a translation: [docs/TRANSLATING.md](docs/TRANSLATING.md).

## Controls

| | Keyboard | Pad (Xbox / PlayStation) |
|---|---|---|
| Open / close | F4 on Tequila and larp-more-better* | RB + d-pad left (R1 + left)* |
| Move / change a value | Arrows (or Num 8 2 4 6) | d-pad |
| Select / back | Enter (Num 5) / Backspace or - (Num 0) | A / B (cross / circle) |
| Search All / Favorites | / on any page / = on any row (Shift+= for the page) | Main Menu > Search All / Favorites |
| Noclip, Flying Car and freecam | WASD; Space or E up, Ctrl or Q down; Shift fast, Alt slow; in the first two . is faster and , slower | sticks and triggers |
| Take Screenshot | none until you pick one in Settings > Hotkeys | the same |
| Hotkeys and Key Bindings | keys you choose* | one or two buttons you choose* |

\* Change them in **Settings > Hotkeys** (addons' own: **Settings > Hotkeys > Addon Hotkeys**). The default keys avoid
your emulator's own. The full list, and the Spooner's controls: the [hotkey docs](https://kerosene.gg/docs/#hotkeys).
Xbox, PlayStation and Switch Pro pads work over USB or Bluetooth with nothing extra to install, and WASD still drives
while the menu is open.

## Workshop, themes and addons

- **Workshop:** Main Menu > Workshop installs and updates themes and addons from
  [kerosene.gg/workshop](https://kerosene.gg/workshop/). Every file is checked against a list kerosene.gg signs, and
  your addon settings survive updates. To publish something there: [docs/WORKSHOP.md](docs/WORKSHOP.md).
- **Themes:** pick one in Settings > Appearance > Theme, make your own in the Theme Studio, or write a `.ini` by hand
  (the [themes guide](https://kerosene.gg/docs/themes/), also `Kerosene\themes\README.txt`).
- **Addons:** plugins that add pages, spawn things, draw on screen and have hotkeys. Put the addon's `.asi` next to
  `Kerosene.asi`, or install it from the Workshop; only install addons you trust. Making one takes one C header and two
  functions. **Addons > Addon Details** shows what each one is changing. Since 0.15.0 what an addon changed
  through Kerosene goes back when it stops; what it spawned, and plates it set, stay. For makers: the [addons guide](https://kerosene.gg/docs/addons/), [docs/ADDONS.md](docs/ADDONS.md) and `examples\`, where **[Street Race](examples/street-race/README.md)** is a whole game made with addon API 1.4
  (addon API by [NaVAWU](https://github.com/NaVAWU), #30; spawning by [Kyuhl](https://github.com/Kyuhl), #102).

## Building from source

Install Visual Studio 2022 or newer (or the Build Tools) with **Desktop development with C++**, then double-click
`build.bat`: it writes `build\Kerosene.asi` (the ViceHook SDK is in `sdk\vicehook`). `release.bat` makes the two zips
and their SHA-256 list in `dist\`. On Linux or macOS, `make` builds the same `Kerosene.asi` with clang-cl and
[xwin](https://github.com/Jake-Shadle/xwin) (saucecode's #118). The first build downloads the pinned SafetyHook 0.7.0
source zip that Drivetrain & Sound uses (hash-checked; put it in `build\` to build offline). The code layout and research
notes: [docs/DEVELOPING.md](docs/DEVELOPING.md).

## Credits

- [Kerosene](https://github.com/ACDevkit/Kerosene) by ACDevkit and its contributors (MIT): the menu this fork is built on. Its community:
  [Discord](https://discord.gg/sDN7XhsYy7), [YouTube](https://www.youtube.com/@GetKerosene), [X](https://x.com/KEROSENEGG).
- This fork's additions were written with the help of AI (Claude Code).
- [ViceHook](https://github.com/0x000NULL/vicehook) (MIT): the script hook Kerosene runs on (the zips include it).
- ScriptHook VI's GTA VI NativeDB (CC BY 4.0): native names. ViceViewerVI / OpenVI-CE name list (MIT): model names.
  [vicerpf](https://github.com/0x000NULL/vicerpf) by Ethan Aldrich (MIT): the archive tool behind the data scripts.
- [bcpack-rs](https://github.com/Ahmet-Dedeler/bcpack-rs) by Ahmet Dedeler (MIT OR Apache-2.0): the reader of the
  game's picture store behind Vehicle Pictures (`src/ttpf.cpp` is a C++ port), with Microsoft's
  [silicon-rans](https://github.com/microsoft/silicon-rans) (MIT) rANS tables.
- [GTA VI Landmarks Data](https://map.gtadb.org) (CC BY 4.0) by gtadb.org and contributors: the positions in
  `locations.txt` (reformatted, with regions and categories added).
- [SafetyHook](https://github.com/cursey/safetyhook) by cursey (BSL-1.0), with
  [Zydis](https://github.com/zyantific/zydis) and [Zycore](https://github.com/zyantific/zycore-c) (MIT): Drivetrain &
  Sound's game callbacks.
- [VIper Manual Transmission](https://github.com/viper-mods/mod-manual-transmission) by viper-community
  (GPL-3.0-or-later): the research Drivetrain & Sound's gearbox, clutch, truck equipment and exhaust build on (none of
  its code is in Kerosene); it credits bobinson for the request, tuning and playtesting.
- Everyone who sent code, research, translations and reports: **[docs/CREDITS.md](docs/CREDITS.md)**. Thank you.

`release\THIRD-PARTY.txt` has the details and licences. Kerosene is not affiliated with Rockstar Games or Take-Two. It
is for story mode only and never touches online play. This repository contains no game archives
or executables. The names and IDs of items, weapons, vehicles, people and clothing were read from the game; the scripts
in `tools/` read your own copy.

## Licence

Kerosene is MIT-licensed (`LICENSE`), copyright (c) 2026 ACDevkit and the Kerosene contributors. The official source is
[github.com/ACDevkit/Kerosene](https://github.com/ACDevkit/Kerosene) (mirrored at
[git.kerosene.gg/ACDevKit/Kerosene](https://git.kerosene.gg/ACDevKit/Kerosene)), and the official site is
[kerosene.gg](https://kerosene.gg). Forks and rebuilds are welcome under the MIT terms: keep the copyright and
permission notice in `LICENSE`, and keep the third-party credits above and in `release\THIRD-PARTY.txt`, which carry
their own terms (the NativeDB and the landmarks data need attribution under CC BY 4.0). Third-party parts keep their own
licences.
