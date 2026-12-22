<div align="center">

![Dova Stash](presskit/nexus/dovastash-header-card.png)

**Auto-sorting loot storage for *any* Skyrim player home — vanilla, Creation Club, or mod-added.**

*Point at a chest, press **K**, and your haul goes where it belongs.*

[![Version](https://img.shields.io/badge/version-2.0.0-d4a84b?style=flat-square)](CHANGELOG.md)
[![Skyrim](https://img.shields.io/badge/Skyrim-SE%201.5.97%20%7C%20AE%201.6.x%20%7C%20VR*-4a6fa5?style=flat-square)](#compatibility)
[![Plugin](https://img.shields.io/badge/ESP-None%20(SKSE%20DLL)-3b8c52?style=flat-square)](#requirements--installation)
[![C++23](https://img.shields.io/badge/C%2B%2B23-CommonLibSSE--NG-5c5c5c?style=flat-square)](#building-from-source)
[![License](https://img.shields.io/badge/license-GPL--3.0--or--later-7a5c8f?style=flat-square)](LICENSE)

[Features](#features) · [Quick Start](#quick-start) · [Controls](#controls--quick-keys) · [Requirements](#requirements--installation) · [Templates](#included-templates-19-homes) · [Compatibility](#compatibility) · [Building](#building-from-source) · [Documentation](#documentation)

</div>

---

## Overview

**Dova Stash** is a native C++23 SKSE plugin built on [CommonLibSSE-NG](https://github.com/alandtse/CommonLibVR) and Address Library. One DLL covers **Skyrim SE 1.5.97**, **AE 1.6.x**, and **VR** *(experimental: keyboard hotkey)* — with **no ESP/ESL**, **no Papyrus overhead**, and **nothing baked into your save file**.

- **Zero setup in the official homes:** 19 JSON templates cover every vanilla, Hearthfire, Dragonborn, and Creation Club home, including cellars, galleries, and exterior grounds.
- **Works in any home:** No whitelist. Runtime safety checks (ownership and non-respawning containers) qualify any player home. You set up a home added by a mod by hand with **K**, and can save the result as a template.
- **One skin-aware interface:** Powered by [Prisma UI](https://www.nexusmods.com/skyrimspecialedition/mods/148718), adapting its colors, font, and scale to your UI skin (stock SkyUI, Nordic UI, etc.), alongside native activate prompts and [QuickLoot IE](https://www.nexusmods.com/skyrimspecialedition/mods/120075) integration.

## Screenshots

Hendraheim, set up from its included template. Select an image for full size.

<p>
  <a href="presskit/in-game-examples/dovastash-ingame-home-1920x1080.png"><img src="presskit/in-game-examples/dovastash-ingame-home-1920x1080.png" width="49%" alt="One chest for everything"></a>
  <a href="presskit/in-game-examples/dovastash-ingame-menu-1920x1080.png"><img src="presskit/in-game-examples/dovastash-ingame-menu-1920x1080.png" width="49%" alt="One key"></a>
  <a href="presskit/in-game-examples/dovastash-ingame-container-1920x1080.png"><img src="presskit/in-game-examples/dovastash-ingame-container-1920x1080.png" width="49%" alt="Any container"></a>
  <a href="presskit/in-game-examples/dovastash-ingame-picker-1920x1080.png"><img src="presskit/in-game-examples/dovastash-ingame-picker-1920x1080.png" width="49%" alt="Choose a category"></a>
  <a href="presskit/in-game-examples/dovastash-ingame-quickloot-1920x1080.png"><img src="presskit/in-game-examples/dovastash-ingame-quickloot-1920x1080.png" width="49%" alt="Works with QuickLoot IE"></a>
  <a href="presskit/in-game-examples/dovastash-ingame-filled-1920x1080.png"><img src="presskit/in-game-examples/dovastash-ingame-filled-1920x1080.png" width="49%" alt="Displays fill themselves"></a>
  <a href="presskit/in-game-examples/dovastash-ingame-mannequin-1920x1080.png"><img src="presskit/in-game-examples/dovastash-ingame-mannequin-1920x1080.png" width="49%" alt="Mannequins"></a>
  <a href="presskit/in-game-examples/dovastash-ingame-rack-1920x1080.png"><img src="presskit/in-game-examples/dovastash-ingame-rack-1920x1080.png" width="49%" alt="Racks and plaques"></a>
  <a href="presskit/in-game-examples/dovastash-ingame-manager-1920x1080.png"><img src="presskit/in-game-examples/dovastash-ingame-manager-1920x1080.png" width="49%" alt="The whole home"></a>
  <a href="presskit/in-game-examples/dovastash-ingame-keep-1920x1080.png"><img src="presskit/in-game-examples/dovastash-ingame-keep-1920x1080.png" width="49%" alt="Keep and restock"></a>
  <a href="presskit/in-game-examples/dovastash-ingame-search-1920x1080.png"><img src="presskit/in-game-examples/dovastash-ingame-search-1920x1080.png" width="49%" alt="Find anything"></a>
  <a href="presskit/in-game-examples/dovastash-ingame-settings-1920x1080.png"><img src="presskit/in-game-examples/dovastash-ingame-settings-1920x1080.png" width="49%" alt="Every setting in game"></a>
</p>

<details>
<summary><strong>Feature overview</strong></summary>

![Dova Stash features](presskit/nexus/dovastash-features-card.png)
![How Dova Stash works](presskit/nexus/dovastash-how-it-works-card.png)

</details>

---

## Features

### Sorting, Categories & Custom Filters
- **Keyword-driven JSON categories:** Ships with **39 default categories** (`00_Default.json`) in seven groups, plus Scrolls and Keys, so items tagged by Keyword Item Distributor (KID) sort automatically.
- **Object Categorization Framework (OCF) ready:** When [OCF](https://www.nexusmods.com/skyrimspecialedition/mods/81469) is installed, **79 finer categories** (`50_OCF.json` — spell tomes by school, journals, letters, maps, etc.) activate automatically.
- **Missing-mod warnings:** If a layout or template references categories from an uninstalled mod (such as OCF or KIT) or a missing custom filter, Dova Stash surfaces an unfocused HUD warning banner (acknowledged with your hotkey), flags affected category chips with explanatory tooltips, and confirms before applying a template that needs missing packs.
- **In-game custom filter builder:** Build rule-based filters directly inside the category picker matching by category, name, keyword, source plugin, value, weight, enchantment state, and more — with live item-count backtesting against your home.
- **One-click Retrieve:** Pull a specific category or your entire stash back out from the master container in **Manage home**.

### Smart Learning & Multi-Area Homes
- **Learns as you go:** Place an item into a managed container by hand once and Dova Stash remembers its destination (enchanted variants follow their base item). Press **K** within 5 seconds to undo, and after 3 learned items of the same category, Dova Stash offers to bind the whole category.
- **Multi-cell homes as one setup:** Link cellars, galleries, or exterior grounds (press `K` there → *Add to* the home) so crafting outside draws from indoor storage and **Deposit** works across every area. The Hearthfire homes, Myrwatch, and Tundra Homestead ship as one template each.

### Displays, Mannequins & Bookshelves
- **Auto-fill displays by default:** Weapon racks, shield plaques, mannequins, item plaques, glass display cases, bookshelves, and dedicated **Uniques** (dragon priest masks, claws, Elder Scrolls, artifacts, and custom home plaques) fill automatically during sorting. Turn each kind off, or set it to *Auto-fill during sorting* or *Fill now only*, globally or per home, or change a single display with **K**.
- **Smarter bookshelves:** Uncategorized shelves skip notes and journals, yield to more specific storage containers or custom filters, feed empty dedicated book plaques, and never lock when you take books off by hand.
- **Mannequin dressing & Outfits:** Dress mannequins *By category*, pick any armor set from a searchable index of **every set in your load order** (modded sets included), or save and reuse named **Outfits**.
- **Hand-placed display learning & world markers:** Dressing a rack, mannequin, or shelf by hand learns your arrangement (single-item uniques stay on auto-fill), with **Put back** to restore it later. Toggle **Mark in the world** to float a display's icon through walls when locating a slot.

### Restock, Workbench Supply & Sell Chest
- **Automatic Restock:** Define keep/restock targets (e.g., *10 health potions*, *50 arrows*). **Deposit**, leaving the home, or taking a marked exit door (including auto-load exterior exits) tops you back up from storage — highest-value copies first, never exceeding your quota.
- **Zero-lag materials at the workbench:** At a home's forge, smelter, tanning rack, sharpening wheel, armor bench, cooking pot, or alchemy lab, craft directly from stored materials without moving stacks when sitting down or standing up — each craft consumes only what you lack. Enchanters pull your filled soul gems and return unused ones. Works with modded recipes and auto-disables if a competing crafting-from-storage mod is detected.
- **Sell chest with Buy back:** Designate any container as a sell chest (starts blank — assign categories/filters or drop junk by hand). Nothing sells until you confirm **Sell now** (or enable optional timed selling) at merchant prices. Stolen, tempered, quest, equipped, favorited, player-crafted, gold, and kept items never sell, and **Buy back** undoes your last sale.

### Item Safety & Load-Order Resilience
- **Never lose an item:** Preserves tempering, player enchantments, custom names, stolen flags, and soul charges across every move; never touches quest, equipped, or favorited items, script tokens, respawning containers, or Legacy of the Dragonborn museum shipment crates.
- **Load-order safe FormRefs:** Runtime FormIDs are never saved to disk. All layouts, templates, filters, and outfits store `"Plugin.esm|0x00LocalID"` pairs (supporting full and ESL light plugins), safely skipping unresolvable references from removed mods without corrupting data.
- **Stored safely outside `Data/`:** Setups, saved templates, custom filters, outfits, and warning acknowledgements live in `Documents/My Games/Skyrim Special Edition/SKSE/DovaStash/` (or `Skyrim VR` / `Skyrim Special Edition GOG`) with rolling 5-version backups — safe from MO2 overwrite wipes, mod updates, and mid-playthrough uninstalls.

---

## Quick Start

1. **Install** Dova Stash and its requirements with your mod manager (MO2 or Vortex) and launch via SKSE. There is no ESP, so it uses no load order slot.
2. **Walk into a vanilla, Hearthfire, Dragonborn, or Creation Club home** — its template applies automatically. In any other home, mod-added ones included, look at the chest nearest the door, press **K**, and set it as the **Master**.
3. **Return with loot**, press **K**, and choose **Deposit** (or drop items straight into the master chest and close it).

> **Tip:** To be asked before a template auto-applies, turn off **Set up homes from templates** under *Settings → Templates*.

---

## Controls & Quick Keys

Default keyboard hotkey is **K** (DirectInput scan code `37`). Every key and modifier can be customized or disabled under **Settings → Hotkey** or in `Data/SKSE/Plugins/DovaStash.ini`.

| Input | Context | Action |
|---|---|---|
| **Tap `K`** | Looking at container / display / door / home | Open the context card for what you are looking at (outside a home: opens **Settings**) |
| **Hold `K`** | Inside a set-up home | Open **Manage home** (`Containers`, `Displays`, `Home`, `Settings`) |
| **`K + 1`** | Inside a set-up home | **Deposit** (no menu) |
| **`K + 2`** | Inside a set-up home | **Sort all** (no menu) |
| **`K + 3`** | Inside a set-up home | **Restock** (no menu) |
| **`K + 4`** | Inside a set-up home | **Open master** (no menu) |
| **`K + 5`** | Inside a set-up home | **Sell** (confirms unless disabled) |
| **`K + F`** | Anywhere | **Spotlight search** across containers, displays, categories, learned items, keep rules, and settings |
| **`K + C / D / H / S`** | Inside a set-up home | Jump straight to the **Containers**, **Displays**, **Home**, or **Settings** tab |
| **`Esc`** | Menu open | Back out one layer (picker / confirm / rename) or close the menu |

- **Gamepad:** Unbound by default (every controller button has a vanilla binding). Bind a gamepad button under **Settings → Hotkey → Gamepad**.
- **Settings live-reload:** Changes in the Settings tab apply immediately without restarting Skyrim. The release package ships `DovaStash.ini.default` and generates `DovaStash.ini` on first launch so updates never overwrite your settings.

---

## Requirements & Installation

| Requirement | Status | Notes |
|---|---|---|
| [SKSE64](https://skse.silverlock.org/) / SKSEVR | **Required** | Match your exact Skyrim runtime version |
| [Address Library for SKSE Plugins](https://www.nexusmods.com/skyrimspecialedition/mods/32444) | **Required (SE / AE)** | All-in-one SE or AE build; VR uses [VR Address Library](https://www.nexusmods.com/skyrimspecialedition/mods/58101) |
| [Prisma UI](https://www.nexusmods.com/skyrimspecialedition/mods/148718) | **Required** | Renders all in-game cards and the Home Manager (without it, quick keys and sorting still function) |
| [QuickLoot IE](https://www.nexusmods.com/skyrimspecialedition/mods/120075) | *Optional* | Shows SkyUI category icons, the master logo, destination tags, and a **Stash** button in QuickLoot |
| [Object Categorization Framework](https://www.nexusmods.com/skyrimspecialedition/mods/81469) | *Optional* | Automatically unlocks 79 finer item categories (`50_OCF.json` is already bundled) |

**Not required:** PapyrusUtil, KID, or compatibility patches.

**Updating & Uninstalling:** Install updates directly over the previous version (`DovaStash.ini` and all player setups are preserved). Safe to uninstall mid-playthrough — sorted items simply stay in their containers.

---

## Included Templates (19 Homes)

Applying a template copies it into your personal setup so future mod updates never overwrite your edits. Switching or removing a template preserves learned items, keep rules, and ignored containers without moving items.

<details>
<summary><strong>View all 19 bundled home templates</strong></summary>

- **Vanilla & DLC (10):** Breezehome, Honeyside, Hjerim, Proudspire Manor, Vlindrel Hall, Arch-Mage's Quarters, Severin Manor, Lakeview Manor *(with cellar & grounds)*, Heljarchen Hall *(with cellar & grounds)*, Windstad Manor *(with cellar & grounds)*.
- **Creation Club (9):** Bloodchill Manor, Dead Man's Dread, Gallows Hall, Goldenhills Plantation, Hendraheim, Myrwatch *(with gallery)*, Nchuanthumz, Shadowfoot Sanctum, Tundra Homestead *(with cellar)*. *(Offered only if owned.)*

</details>

Homes added by mods have no bundled template: set them up by hand, or use a template shared by another player or the home's author.

### Sharing and installing templates

- **Share:** *Manage home → Home → Templates → Save as template* writes one JSON file to `Documents/My Games/Skyrim Special Edition/SKSE/DovaStash/Templates/User/`. Zip it as `SKSE/Plugins/DovaStash/Templates/YourName/MyHome.json`, so that mod managers can install it, and upload the zip as its own mod. Your own folder name keeps two templates for the same home from overwriting each other.
- **Install:** add it with your mod manager like any other mod, then start the game. A home you haven't set up yet uses it on your first visit. If you already have a setup, yours stays: switch in *Manage home → Home → Templates*.

### Authoring Templates
Set up any home in game and choose **Manage home → Home → Templates → Save as template** to export a single standalone JSON file (categories, custom filters, displays, mannequin sets, and optionally learned items). Mod authors can bundle templates inside their own archive at `Data/SKSE/Plugins/DovaStash/Templates/<YourMod>/<Home>.json` with zero dependencies or scripts. For offline authoring and load-order validation, see [`tools/README.md`](tools/README.md) (`tools/esm_dump.py`).

---

## Compatibility

- **Game runtimes:** Skyrim SE 1.5.97, AE 1.6.x (tested in game on 1.6.1170), and VR *(experimental: keyboard hotkey)*.
- **Skyrim Souls & UI skins:** Supports unpaused menus (Skyrim Souls) and adapts to any SkyUI / QuickLoot IE skin (tested with stock menus and Nordic UI).
- **Typing Mode & mod hotkeys:** Honors [Typing Mode](https://www.nexusmods.com/skyrimspecialedition/mods/164851), and captures keyboard input while a Dova Stash menu or search field is focused so typing never triggers other mods' hotkeys.
- **Self-sorting homes & LotD:** Automatically skips self-sorting homes (Clockwork, Legacy of the Dragonborn, Riverside Lodge, Skyfall Estate, etc., configurable via JSON) and protects LotD Museum Shipments crates, Artificer's Dwarven Spider, and Display Drop-off containers in every home.
- **Rebuilt homes:** Suppresses conflicting shipped templates for major overhauls (e.g., *Wynter's Breezehome Redux*, *Player houses overhaul*) and refuses to auto-apply any template whose containers are largely missing.
- **Crafting-from-storage mods:** Automatically detects *Crafting Pulls Resources From Containers*, *Skyrim Crafting Inventory Extender*, *Smart Crafting Storage*, *Linked Crafting Storage*, and *Workbench Containers*, disabling Dova Stash's workbench supply to avoid double-counting.

---

## Building from Source

### Repository Layout

| Path | Description |
|---|---|
| [`src/core/`](src/core/) | Engine-independent C++23 core (`dova::core`): `FormRef`, category engine, category issue analysis, layout/template schema, keep rules, outfits, sort planner. No CommonLib/game headers. |
| [`src/plugin/`](src/plugin/) | SKSE plugin (`dova`): CommonLibSSE-NG adapters, event sinks, hooks, item mover, display filler, crafting storage, QuickLoot IE & Prisma UI bridges. |
| [`tests/`](tests/) | Catch2 v3 unit test suite for `src/core` (runs without Skyrim or CommonLib) plus unattended in-game AutoTest plans (`tests/ingame/`). |
| [`dist/Data/`](dist/Data/) | Shipped JSON categories, 19 home templates, world/UI icons, and the Prisma UI web app (`PrismaUI/views/DovaStash/`, Preact + htm, no build step). |
| [`tools/`](tools/) | Python helpers (`esm_dump.py`, `logo_icon_dds.py`), AutoTest runner (`tools/autotest/`), and browser Prisma UI preview & council linter (`tools/prisma-preview/`). |
| [`presskit/`](presskit/) | Nexus Mods page copy, branding, and rendered graphics (`presskit/src/render.py`). |
| [`editor/`](editor/) | *Dova Stash Editor* (`DovaStashEditor.exe`) — standalone Win32 + Dear ImGui + D3D11 template editor (**paused / archived; not shipped in 2.0.0**). |

### Prerequisites
- **Visual Studio 2022** (MSVC v143, *Desktop development with C++*)
- **CMake ≥ 3.25** on `PATH`
- **vcpkg** with `VCPKG_ROOT` set in your shell environment
- **Git submodules** initialized recursively (CommonLibSSE-NG + nested `openvr`)

### Build & Test Commands

```powershell
git clone --recursive https://github.com/Kexodus/DovaStash.git
cd DovaStash
$env:VCPKG_ROOT = 'E:\vcpkg'

# 1. Core unit tests (fast — no CommonLib or Skyrim needed)
cmake --workflow --preset core-tests

# 2. Release SKSE plugin DLL (SE + AE + VR)
cmake --workflow --preset plugin

# 3. Package release zip -> build/release/DovaStash-<version>.zip
cmake --build --preset plugin-release --target DovaStash_package
```

Additional developer checks (see [`docs/BUILDING.md`](docs/BUILDING.md) for deployment options, Debug builds, and AutoTest setup):

```powershell
# Validate shipped categories & templates against MO2 game data (Python stdlib only)
python -I tools/esm_dump.py --profile "Dova Stash AutoTest" check dist/Data/SKSE/Plugins/DovaStash

# Run automated in-game test suite
pwsh -NoProfile -File tools/autotest/run.ps1 -WaitMinutes 30
```

---

## Documentation

| Document | Covers |
|---|---|
| [`docs/DESIGN.md`](docs/DESIGN.md) | Full specification, architecture, schemas, and design principles |
| [`docs/PRISMA-UI.md`](docs/PRISMA-UI.md) | Prisma UI protocol, cards, Home Manager, spotlight search, and skin theming |
| [`docs/DESIGN-RULES.md`](docs/DESIGN-RULES.md) | UI design checklist enforced by the Prisma UI linter |
| [`docs/BUILDING.md`](docs/BUILDING.md) | Detailed build, MO2 deployment, packaging, and AutoTest instructions |
| [`docs/TESTING.md`](docs/TESTING.md) | Unit test, data validation, and in-game testing guide |
| [`tools/README.md`](tools/README.md) | Template authoring and validation with `esm_dump.py` |
| [`docs/EDITOR.md`](docs/EDITOR.md) | Standalone Dova Stash Editor design *(paused / not shipped)* |
| [`CHANGELOG.md`](CHANGELOG.md) | Release history and detailed changes |

---

## Troubleshooting & Bug Reports

Please open an issue on [GitHub Issues](https://github.com/Kexodus/DovaStash/issues) and include:
1. Your Skyrim version (**SE**, **AE**, or **VR**) and storefront (**Steam** or **GOG**).
2. `Documents/My Games/Skyrim Special Edition/SKSE/DovaStash.log` (first set **Log** to *Trace* under *Settings → Troubleshooting*, or `iLogLevel = 0` in `DovaStash.ini`, and reproduce the issue).
3. The home, container/display involved, and any relevant home or UI mods.

---

## Credits

- **SKSE Team** — [SKSE64](https://skse.silverlock.org/)
- **meh321** — [Address Library for SKSE Plugins](https://www.nexusmods.com/skyrimspecialedition/mods/32444)
- **Ryan McKenzie, CharmedBaryon, alandtse & contributors** — [CommonLibSSE-NG](https://github.com/alandtse/CommonLibVR)
- **PrismaUI-SKSE** — [Prisma UI](https://www.nexusmods.com/skyrimspecialedition/mods/148718)
- **QuickLoot IE Team** — [QuickLoot IE](https://www.nexusmods.com/skyrimspecialedition/mods/120075) and its open API
- **Eddoursul** — *Stash Organizer* for Fallout: New Vegas, which inspired the concept (no shared code)

## License

Licensed under **GPL-3.0-or-later** (see [`LICENSE`](LICENSE)), as required by CommonLibSSE-NG.
