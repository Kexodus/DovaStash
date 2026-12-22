# Dova Stash — Design Document

> Auto-sorting loot storage for **any** player home in Skyrim — vanilla, Creation Club, or mod-added —
> with shareable per-home templates so most players never have to set anything up.

Status: **Draft v0.1** · Target: SKSE plugin (CommonLibSSE-NG, Address Library) · Runtimes: SE 1.5.97, AE 1.6.x, VR

---

## 1. Goals & principles

**Core goal:** Let any player home have an auto-sorting loot mechanism, and let people author per-home
templates so that, for popular homes, setup is zero-touch.

Design principles, in priority order:

1. **Never lose an item.** Every move is a real `RemoveItem(... moveToRef)` that preserves extra data
   (enchantments, tempering, custom names, stolen flags, soul charge). If anything is ambiguous, the item
   stays where it is. The one place items leave the game is the sell chest (§8.8): a container the player
   marks, sold only after a trigger the player chose (a confirmed *Sell now*, or timed selling they turned
   on), every sale logged and the last one of the session bought back on request.
2. **Zero-config for the common case.** Drop-in install; homes with a template just work.
3. **Works anywhere it's safe.** Not limited to a hardcoded list of homes. Eligibility is decided by
   runtime safety checks (ownership, respawn), not by a whitelist.
4. **Data-driven.** Categories, keep rules, and home layouts are plain JSON. No ESP edits are needed to
   support a new home or a new item category.
5. **Minimal dependencies.** DLL-only, plus Prisma UI, which draws every menu (VR included; the user's decision of
   2026-12-08). Without it the plugin logs an error and shows *Dova Stash needs Prisma UI* when a game loads and on
   a hotkey tap; quick keys, sorting, QuickLoot IE and the world icons still work. QuickLoot IE stays optional.
6. **Menus are ours; everything else borrows the player's UI.** The menus are one Prisma UI page of our own in the
   brand's look (`docs/PRISMA-UI.md`; the user's decisions of 2026-12-04 and 2026-12-08), whose colours and font
   follow the player's UI skin (PRISMA-UI §3.3). Everything else the player sees in game is drawn by UI they already
   run: SkyUI and its ContainerMenu, whatever HUD skin they use (or none), their icon packs (I4 + I5, THICC...) and
   QuickLoot IE's info bar, with their fonts and sounds. QuickLoot IE and the world icon overlay show the player's
   SkyUI icon art, never ours, with one exception the user asked for: the Dova Stash logo as the master container's
   icon wherever a container icon shows (over it in the world, in QuickLoot's corner, on the manager's rail). Those
   icons use a 64 px copy of the logo (`tools/logo.dds`, not shipped) with mips (`logo-icon.dds`, made by
   `tools/logo_icon_dds.py`), drawn smoothed (`forceSmoothing`), since the 256 px logo aliases when Scaleform shrinks
   it. A second exception, also the user's (2026-12-10): a display marked with *Mark in the world* floats its kind's
   icon (a rack, a mannequin, a plaque, a case, a bookshelf), the menus' own `KIND_ICONS` drawn white with a dark edge
   (`Interface/DovaStash/mark-<kind>.dds`, 64 px with mips, made by `tools/prisma-preview/mark-icons.js`), since the
   game has no icon for a weapon rack or a mannequin. Every integration but Prisma UI is detected at runtime and
   optional. See §10.3.

### Non-goals (v1)

- Cross-home/central storage (planned for v2, see §12; the data model is designed for it).
- Moving items to or from non-persistent containers in unloaded cells. A home that spans several cells
  (§6.7) reaches its containers in another cell only while that cell is loaded or when the reference is
  persistent; anything else is skipped, never touched.
- A whole worldspace (a town, a hold) as a home: only the exterior cells a layout lists belong to it.
- Managing NPC/follower inventories (except possibly crafting-supply pulls in a later milestone).

---

## 2. Reference: Stash Organizer → Dova Stash mapping

Stash Organizer (FNV/TTW, by Eddoursul) is the model. Its v2 is per-cell; v3 is centralized.

| Stash Organizer                                        | Dova Stash (Skyrim)                                                                 |
|--------------------------------------------------------|-------------------------------------------------------------------------------------|
| Point at container + VATS key → mark **master**        | Look at a container + **Dova Stash hotkey** (VR: the keyboard hotkey; an activation gesture is a candidate, §11) |
| Master container menu: process / retrieve / settings   | **Hotkey card** and the **manager** of the whole home, on Prisma UI (`docs/PRISMA-UI.md`) |
| Secondary container → assign categories                | Same: any container in the cell can be bound to one or more categories             |
| Items put in a container become its default destination | Same: **learned destinations**, recorded from `TESContainerChangedEvent`           |
| Homeless items stay in master                          | Same                                                                                |
| Ignored containers                                     | Same: an `ignored` flag excludes a container from sorting and learning; **Remove from setup** forgets one instead |
| Keep / always-remove / quotas, per cell or global      | Same: keep rules with amounts ("10 Arrows") and restock targets, global defaults plus per-home overrides |
| Keeps equipped / hotkeyed / pinned gear                | Keeps equipped, favorited, and quest items, plus gold, lockpicks and torches by default |
| Retrieve by category / perk / repair / crafting list   | Retrieve by category; crafting materials come by themselves at a station (§8.5)   |
| Hotkey into the air → highlight managed containers     | Planned (§10.2): a timed effect shader on managed containers                       |
| `Stash Organizer.ini` + `[Cell ID].ini` override       | `Layouts/` (player) + `Templates/` (community), resolved by cell identity (§6)     |
| Settings persist across playthroughs                   | Same: layouts live in JSON, not in the save                                        |
| Crafting pulls from storage                            | Materials at the workbench (§8.5): the menu crafts from storage (or brings them)    |
| Mojave Express (send items between stashes)            | Superseded by central storage (v2)                                                 |

---

## 3. Locked decisions

| Topic         | Decision                                                                     |
|---------------|------------------------------------------------------------------------------|
| Storage model | Per-home in v1. The data model is designed so central storage can be added in v2 without migration pain |
| UI            | Prisma UI only, VR included (2026-12-08; `docs/PRISMA-UI.md`). The SKSE Menu Framework panel, UIExtensions lists and message boxes are retired |
| Plugin file   | **DLL-only** for v1. An ESL-flagged ESP is added later only if central storage requires it |
| Runtimes      | SE 1.5.97 + AE 1.6.x + VR, as one DLL via CommonLibSSE-NG                    |
| Library       | `alandtse/CommonLibVR` branch `ng` (actively maintained CommonLibSSE-NG)     |

---

## 4. Player experience

### 4.1 Zero-touch (template exists)

1. Player enters Breezehome (or any home with a template).
2. Dova Stash finds a matching template, applies it on entry and shows a one-time notification that says
   what to do: *"Dova Stash: Breezehome is set up (press [Hotkey])"* (the hotkey anywhere in the home opens
   the home card; where the master is never needs saying). Use template, Re-apply and the first visit word it
   the same way, with one parenthetical for the hotkey (first visit only) and the containers unavailable for now,
   joined by *;*: *Dova Stash: Lakeview Manor is set up (press [Hotkey]; 3 containers unavailable for now)*.
   (In-game text says *setup* for what the files and this document call a layout, §10.3.)
   Auto-enable on first entry is a config option (`bAutoEnableTemplates`), on by default. With it off,
   nothing is applied and the notification offers the template instead:
   *"Dova Stash: Breezehome setup available (press [Hotkey])"*; the template's author is named in the setup
   prompt. A template that does not fit the home as it is (another mod rebuilt it, §9.1) is never enabled on its
   own: *"Dova Stash: Breezehome setup may not fit (press [Hotkey])"*.
   Once a setup is in place, what the home's containers came with is sorted into them, once (§8.1a):
   *Dova Stash: moved 14 items the home came with into their containers*.
3. Player presses the hotkey: **Deposit** runs and loot flows into the right containers.

### 4.2 Manual setup (no template)

The hotkey opens a card for what the player looks at (`docs/PRISMA-UI.md` §4.1); *Manage home* opens the manager of
the whole home (§4.2 there).
1. Look at a container in a home with no setup and press the hotkey → the setup card: **Restore last setup** when a
   copy exists (§6.6), else the best template (**Use template**, §9.1); **Other ways** has the other templates,
   **Make &lt;container&gt; the master** and **Add to &lt;home&gt;** next to a home (§6.7).
2. The home card (the hotkey at nothing or at the master): **Deposit** (keep rules, then restock, §8.7), **Sort all**
   (redistribute everything in the master), **Restock** (muted with no restock target; it then opens the keep rules at Restock), **Sell** / **Buy back** (with a
   sell chest, §8.8), **Open &lt;master&gt;** and **Manage home**. Templates,
   save as template (§6.5), areas, backups and reset are the manager's Home tab; *Change master* moves the master.
   **Retrieve** (by category, or everything) is on the master's card in the manager's Containers tab.
3. Look at any other container and press the hotkey: its role (Sorted · Master · Sell · Off), its categories as
   chips (a pencil after its name renames it in place), **Open** and **Manage home**. *Master* is offered only while the home, or that container's
   area, has no master; after that only *Change master* moves it. The ones that lose something ask first.
4. Or skip binding entirely: just **put items into containers by hand**. Each placement teaches Dova Stash
   where that item belongs (learned destinations).

### 4.3 Day-to-day loop

- Come home and press the hotkey (from anywhere in the cell, or at the master) → **Deposit**.
- Dump things into the master and close it → items with a known destination move automatically.
- Need arrows? Press the hotkey → **Manage home** → the master → **Retrieve → Ammo**. Or give the arrows a restock target
  ("50 steel arrows"): every Deposit then tops you back up to 50 from storage (§8.7).

---

## 5. Architecture

```
┌─────────────────────────────── DovaStash.dll ───────────────────────────────┐
│                                                                             │
│  Plugin entry (SKSEPluginLoad) ── Logging (spdlog) ── Settings (INI/JSON)   │
│                                                                             │
│  ┌──────────── Input ────────────┐   ┌──────────── Events ───────────────┐  │
│  │ Hotkey sink (BSInputDevice)   │   │ CrosshairRefEvent (SKSE)          │  │
│  │ VR: activation gesture        │   │ MenuOpenCloseEvent (ContainerMenu)│  │
│  └──────────────┬────────────────┘   │ TESContainerChangedEvent          │  │
│                 │                    │ TESCellFullyLoadedEvent / PlayerCell│ │
│                 ▼                    └───────────────┬───────────────────┘  │
│        ┌──────────────── Controller ─────────────────┴──┐                   │
│        │ "what does the hotkey mean here?" state machine│                   │
│        └───────┬───────────────────┬────────────────────┘                   │
│                ▼                   ▼                                        │
│   ┌──── HomeRegistry ────┐   ┌──── SortEngine ─────────────┐                │
│   │ eligibility checks   │   │ deposit / distribute /      │                │
│   │ layout resolution    │   │ retrieve / learn            │                │
│   │ (Layouts>Templates)  │   │ KeepRules, ItemMover        │                │
│   └──────────┬───────────┘   └──────────┬──────────────────┘                │
│              ▼                          ▼                                   │
│   ┌──── Store (JSON I/O) ────┐   ┌──── CategoryEngine ─────┐                │
│   │ Layouts/, Templates/,    │   │ compiled predicates from│                │
│   │ Categories/, settings    │   │ Categories/*.json       │                │
│   └──────────────────────────┘   └─────────────────────────┘                │
│                                                                             │
│  UI facade ──► PrismaStashUI  (Prisma UI page; required, VR included)       │
└─────────────────────────────────────────────────────────────────────────────┘
```

### Threading

All inventory mutation and every layout edit run as SKSE tasks (`SKSE::GetTaskInterface()->AddTask`).
Event sinks and Prisma UI callbacks only enqueue work. Sorting is batched: one task per operation.
Chunking very large inventories across frames is still planned (M5).

**Two threads, not one.** On AE the task queue drains on engine worker threads, while the HUD and
other menus (our overlay, the activate prompt hook, QuickLoot's handlers, UI tasks) run on the UI
thread (confirmed from thread IDs in the log). Code on the UI thread therefore never touches the
live `Home`/`Layout` or settings:
- `HomeRegistry` publishes an immutable copy of the current home (`DisplayHome`, an
  `std::atomic<std::shared_ptr>`) after every change. Display code reads only that copy.
- `Settings` is an atomically swapped `shared_ptr<const Values>`; getters return copies.
- Craft from storage's hooks run on whatever thread the crafting menu uses, and its consumption moves items
  there (the one inventory mutation outside a task, as the engine's own menus do): they work from the storage
  session's own data and a copy of the home taken in a task, under a lock never held while calling into the
  game (§8.5, *Threads*).
- Category data never changes after `kDataLoaded` and is shared freely. Template data is read only
  from SKSE tasks (Controller, `HomeRegistry`, the manager's snapshot builder), never from the UI
  thread: saving a template rescans the list (`Store::ReloadTemplates`, which replaces it) and
  re-resolves the current home in the same task (§6.5).
- Loading a game or starting a new one (kPreLoadGame / kNewGame, `main.cpp`) resets every per-session
  state that belongs to the old game: `Controller::OnPreLoadGame` (the open container, deferred arrivals,
  the undo/suggestion window, pending `Later` callbacks and *wait for the container menu to close* chains,
  after flushing dirty learned destinations to the layout file), `crafting::Reset` (§8.5) and
  `display::Reset` (§8.4).

---

## 6. Data model & files

Settings live in `Data/SKSE/Plugins/DovaStash.ini` (hotkey, auto-enable, logging level, menu size), with a copy in the
player data folder (§6.6). The menu size is
`[UI] iMenuSize`, 85–190 %, where 100 is SkyUI's menu size; an older INI's `iMenuScale` (whose 80 drew that size) is
read once as `iMenuSize` × 1.25, to the step of 5, and written back at once (`core/MenuSize.h`).
Shipped and add-on data is read from `Data/SKSE/Plugins/DovaStash/`; Dova Stash never writes there.

```
Categories/
  00_Default.json             shipped category definitions
  50_<anything>.json          add-on packs (e.g. a Survival Mode or Requiem pack); loaded in name order
SelfSorting/
  00_Default.json             shipped list of homes that sort themselves (§9.1); add-ons/patches: any other name
Templates/                    community/shipped layouts — read-only from the mod's perspective
  Vanilla/Breezehome.json
  <AnyAuthor>/<AnyName>.json  file names are free-form; identity is inside the file
```

Everything the player makes lives outside Data, next to the log, in the **player data folder** (§6.6), so
clearing MO2's overwrite folder or reinstalling the mod loses nothing:

```
Documents/My Games/Skyrim Special Edition/SKSE/DovaStash/    (VR: My Games/Skyrim VR)
  Layouts/
    Skyrim.esm_000165A7.json                       a home's setup, named after its (main) cell (§6.7)
    Skyrim.esm_000165A7.json.20261012-140312.bak   history: an earlier version (newest 5)
  Templates/User/<Name>.json   the player's own saved templates ("Save as template", §6.5), listed as
                               `Templates/User/<Name>.json`
  Filters.json, Outfits.json   the player's filters (§7.3) and saved mannequin outfits, with their history
  Settings.json                the default keep rules (§8.3)
  DovaStash.ini                a copy of the INI, put back when Data's is missing
  Migration.json               which files under Data were brought over (§6.6)
  PrismaLayout.json, PrismaView.json   the menus' window and view state
```

### 6.1 Identity: how we refer to forms across load orders

Every form reference in JSON is written as **`"<PluginFile>|0x<LocalFormID>"`**, for example
`"Skyrim.esm|0x000165A7"`. This is stable across load-order changes and ESL compaction. It is resolved at
runtime via `TESDataHandler::LookupForm(localID, plugin)`.

- Keywords may also be referenced by **EditorID** (`"VendorItemGem"`), because keyword EditorIDs are kept in
  memory at runtime.
- `LocalFormID` is the id inside the plugin: drop the load-order byte xEdit and the console show
  (`0x0A0165A7` -> `0x000165A7`), or a light plugin's `FExxx` prefix (`0xFE001800` -> `0x00000800`). A bad
  reference is reported with the reason (`core::FormRefError`: *expected "Plugin.esm|0x00ABCDEF"*, *not a plugin
  file name (.esm, .esp or .esl)*, *form id above 0x00FFFFFF, drop the load-order byte* or *the light plugin
  prefix*, with the fixed id).
- An unresolvable reference (plugin removed) is logged and **skipped, never deleted**. User data
  survives a temporarily disabled mod.
- Plugin names are **UTF-8** in every file Dova Stash reads or writes (and in layout file names). The
  engine hands them over in the ANSI code page (Skyrim is not a Unicode application); `game::FormUtil`
  converts them once when the file tables are built, so a `Château.esp` round-trips instead of turning
  into `���.esp`.
- A second `containers` or `displays` entry for the same `ref` is a warning: the first entry is the
  binding everywhere (menus, prompts, the planner), the duplicate is kept verbatim and never used. A
  `name`, `author`, `version`, `priority` or `autoDraft` of the wrong type is an error kept verbatim as well:
  it is written back unchanged until the field gets a real value.

### 6.2 Layout resolution (per cell)

On entering an eligible cell:

1. `Layouts/<cell>.json` exists → use it (the player's own setup always wins).
   Without one, a home whose layout has a history (it was reset, or the file was deleted; §6.6) offers its
   last setup first: the setup card leads with *Restore last setup*, and no template is enabled automatically.
   Without one either, a player layout that lists the cell in `cells` makes it part of that home (§6.7):
   that layout is used, and the cell's own templates are not offered.
2. Otherwise, use every template in `Templates/**` whose `cell` matches:
   - With one match, offer it.
   - With several, templates someone made come before auto-drafts (`"autoDraft": true`, §6.8), whatever
     their `priority` or `version`: an auto-draft is bulk-generated, so it is offered (and enabled by
     `bAutoEnableTemplates`) only when the home has no eligible template someone made. Within each group,
     pick the highest `priority`, then the player's own saved templates (`Templates/User/`, §6.5) before
     the others, then the newest `version`, then the file path (`core::CompareTemplateRank`, the one
     ranking: the setup card's *Use template*, the first-visit notice, auto-enable and the
     manager all take `LayoutResolution::chosen` and its `alternatives`; the editor's template list sorts
     with it too). The UI lists the alternatives. A template is offered when its `cell` matches, every
     plugin in `requires` is loaded and none in `conflicts` is (`conflicts` names the mods that rebuild the
     home, so its references no longer fit: the shipped Breezehome lists `WynterBreezehomeRedux.esp`; the log
     says *template … not offered: … rebuilds this home (conflicts)*, the template catalogue
     (Settings › Templates), *conflicts: …*); player exports follow the same rules. Before a template is enabled on its own, the
     auto-enable guard (§9.1) checks that it fits the home as it is.
3. Applying a template **copies** it into `Layouts/`, with a `"basedOn"` back-reference. Later edits
   never touch the template, and updating a template pack never clobbers player tweaks. A
   "Reapply" action exists (the manager's Home tab › Templates: *Reapply* for the template the layout's
   `basedOn` names, *Use* for any other).
   **A newer version of the template.** When the template whose source `basedOn` names now has a higher
   `version` (`core::FindBasedOnSource`, `core::TemplateUpdated`), the setup is offered the update: applying the
   new version over it (`core::ApplyTemplate` with the existing layout: learned items, keep rules, ignored
   containers, explicit bindings and containers the player added stay). Core only so far: the UI's entry
   (*&lt;template&gt; updated (1.0.2 -&gt; 1.0.3)* with **Update**) is still to be wired, and until then switching treats
   such a setup as one with changes of its own (`core::HasOwnChanges`). A whole-home template already takes its cell
   in when nothing of the player's is in it (§6.7).
4. **Switching templates** (the manager's Home tab, `docs/PRISMA-UI.md` §4.2): an enabled home lists every eligible
   template in this order and switches to any of them. Switching is applying (`HomeRegistry::ApplyTemplate`,
   as *Use template*): unsaved changes are written and the layout file goes to its history (§6.6), so
   *Restore backup* can bring the old setup back; the template is merged over the layout (`core::ApplyTemplate`: the master, sell chest, category bindings
   and the entries of the displays it lists come from the template; learned items, keep rules, ignored containers, explicit item bindings, the
   player's own containers and displays stay; names (§6.3) merge, the player's winning for a reference both name; for a container the template makes the sell chest that was not one
   before, the player's learned items, explicit forms and declined suggestions are not carried over, since Deposit
   would sell those items, §8.8). Only the setup changes: no item is taken out of a container
   or off a display, and the next Deposit or Sort all follows the new setup. When the layout has changes of
   the player's own that the switch replaces (`core::HasOwnChanges`: a custom setup, a layout whose
   `basedOn` template is gone or has another version now, or one that applying its own template again
   would change, after the plugin's display step), the manager asks first; otherwise one click switches.
   Debug log: *&lt;home&gt;: template switched from &lt;basedOn or "a custom setup"&gt; to &lt;source@version&gt;*.
5. **Removing a template from a home** (the manager's Home tab, *Hide*): the player layout's `hiddenTemplates` lists template
   sources (case-insensitive) that this home never offers, chooses, auto-enables or applies
   (`core::ResolveLayout` puts them in `LayoutResolution::hidden`, ranked, whatever their requirements). The
   file stays on disk and other homes are unaffected. `core::HideTemplate` adds a source and clears `basedOn`
   when it names that template (the setup is unchanged, now custom); `core::UnhideTemplate` (*Add back*)
   removes it. `core::ApplyTemplate` keeps the list but takes out the template being applied;
   `ExportAsTemplate` drops it. `HomeRegistry::SetTemplateHidden` re-resolves and saves; log: *&lt;home&gt;:
   template &lt;source&gt; removed from this home* / *added back*. Without a setup there is no list (and Reset
   home drops it with the setup).

### 6.3 Layout / template schema (v1)

```jsonc
{
  "$schema": "dovastash-layout-1",
  // "autoDraft": true,                // only in files the editor's "Draft all homes" wrote and nobody saved since (§6.8)
  "name": "Breezehome",
  "note": "Each container takes the item categories listed...",  // optional, for people reading the file
  "author": "Dova Stash",
  "version": "1.0.0",
  "priority": 0,
  "requires": ["Skyrim.esm"],          // all must be loaded for the template to be offered
  "conflicts": ["WynterBreezehomeRedux.esp"],  // optional: not offered while any of these is loaded (mods that rebuild the home)
  "cell": "Skyrim.esm|0x000165A7",     // illustrative IDs; real ones come from xEdit or esm_dump.py
  "cells": [{"cell": "Skyrim.esm|0x00011111", "label": "Cellar", "master": "Skyrim.esm|0x00022222"}],  // optional: more cells of this home, each with its own catch-all (§6.7)
  "replaces": ["Templates/Vanilla/OldCellar.json"],  // optional: retired templates this one takes over (§6.7)
  "master": "Skyrim.esm|0x000AAAAA",   // a container reference (REFR), not the base CONT
  "containers": [
    {"ref": "Skyrim.esm|0x000BBBBB", "label": "Armory chest",    "categories": ["weapons.*", "armor.heavy", "armor.light", "armor.shields"]},
    {"ref": "Skyrim.esm|0x000CCCCC", "label": "Alchemy satchel", "categories": ["alchemy.ingredients", "alchemy.potions", "alchemy.poisons"]},
    {"ref": "Skyrim.esm|0x000DDDDD", "label": "Barrel",          "ignored": true, "note": "Respawns: what you store here can disappear."},
    {"ref": "Skyrim.esm|0x000DDDDE", "label": "Junk crate",      "categories": ["misc.clutter"], "sell": true}  // the sell chest (§8.8); optional
  ],
  "displays": [                        // optional: the displays this home fills (§8.4)
    {"ref": "Skyrim.esm|0x000EEEEE", "label": "Bow rack", "categories": ["weapons.bows"]},
    {"ref": "Skyrim.esm|0x000EEEF0", "label": "Sword rack", "items": ["MyArmory.esp|0x00000D62"], "only": true},  // only this sword; skipped without MyArmory.esp
    {"ref": "Skyrim.esm|0x000FFFFF", "kind": "item", "label": "Mask wall", "items": ["Skyrim.esm|0x00061CD6"]},  // what its script is made for
    {"ref": "Skyrim.esm|0x000EEEEF", "label": "Mannequin", "set": "Skyrim.esm|0x00013961"},  // wears the Ebony set
    {"ref": "Skyrim.esm|0x000EEEF1", "label": "Book Shelf", "categories": ["books.skill"]},  // skill books, as many as fit
    {"ref": "Skyrim.esm|0x000EEEF2", "label": "Book Shelf", "learned": ["Skyrim.esm|0x0001ACEF", "Skyrim.esm|0x000F1AB3"]}  // placed by hand: Auto-fill leaves it as it is
  ],
  "autoFill": ["unique", "rack", "bookshelf"],  // optional enabled display types, overriding Settings (§8.4)
  "manualFill": ["rack"],                       // optional types that wait for Fill now
  "doors": [{"ref": "Skyrim.esm|0x000166A9", "label": "Whiterun", "restock": true}],  // optional: doors marked to restock when used (true) or never (false), §8.7
  "keep": {
    "inherit": true,
    "always": ["Skyrim.esm|0x0000000A", {"category": "ammo.arrows", "count": 50}],  // lockpicks (all), 50 arrows (§8.3)
    "restock": [{"category": "alchemy.potions", "keywordsAny": ["MagicAlchRestoreHealth"], "count": 10}]  // §8.7
  },

  // Player layouts only (never in shipped templates):
  "learned": {"Skyrim.esm|0x0001397E": "Skyrim.esm|0x000BBBBB"},
  "declined": {"Skyrim.esm|0x000BBBBB": ["books.skill"]},   // category suggestions turned down, per container (§8.6); optional
  "names": {"Skyrim.esm|0x000AAAAA": "Master"},   // what the game calls renamed references, the master's too (§6.4); optional
  "hiddenTemplates": ["Templates/User/Old Breezehome.json"],   // templates removed from this home (§6.2 step 5); optional
  "categories": [{"id": "user.journals", "name": "Journals", "parent": "books", "priority": 150, "match": {"formTypes": ["BOOK"], "nameContains": ["journal"]}}],  // templates only: the player's filters it binds (§7.3)
  "outfits": [{"id": "dawnguard-heavy", "name": "Dawnguard Heavy", "pieces": ["Dawnguard.esm|0x0000F3F7"]}],  // templates only: the saved outfits its mannequins name (§8.4)
  "basedOn": "Templates/Vanilla/Breezehome.json@1.0.0"
}
```

`conflicts` (optional, templates) lists plugin files that rebuild the home: the template is not offered while
any of them is loaded (§6.2). It is the negative of `requires`; an older DLL keeps it as an unknown key and
offers the template as before. A player layout carries it from its template like `requires`, and it never
counts as a change of the player's own (switching templates, §6.2).

`categories` (templates only, optional field of schema 1; an older DLL keeps it as an unknown key) carries the
player's filters (§7.3) a template binds, in the categories schema (§7.1), ids `user.*` only. *Save as template*
writes the filters the layout binds; applying the template adds the ones missing from the player's `Filters.json`
(one with an id already there is left as the player has it), and the home's own layout never keeps the block.
Category validation counts its ids as known.

`hiddenTemplates` (player layouts only, optional field of schema 1; an older DLL keeps it as an unknown key) is
written only when it has entries; a value that is not a list of names is an error and is kept verbatim, and
nothing can be removed until it is fixed. A template carrying it gets a lint warning.

`names` (layouts and templates, optional field of schema 1; an older DLL keeps it as an unknown key) maps a reference
to the name the game shows for it, exact text ("master" and "Master" differ): any container, the master and area
masters included. It is the one store of a rename (§6.4). It is written only when it has entries; an entry that cannot
be read is an error and kept verbatim. A template's names come with it: applying one names what the player has not,
and a name the player gave a reference wins over the template's (Use, Switch and Reapply alike), so the player's
layout wins every conflict. *Save as template* writes the layout's names, so a shared setup carries them. A setup
whose names differ from its template's is never taken in as an untouched template setup (§6.7). A container's `label`
(below) is another thing: the manager's descriptive name for the entry, shown on the cards only when the reference
has no entry in `names`, and never in the game.

`doors` (optional field of schema 1; an older DLL keeps it as an unknown key) lists the doors the player marked
(§8.7 *Marked doors*): `ref` (the door reference, in any cell of the home), `label` (its name when it was marked,
where a load door leads: for people reading the file, and the manager's name for a door not in memory), `restock`
(`true`: Restock when used, `false`: never; absent: as if not listed) and `note`, in that order, written only when
there is one. Door refs are soft: a door whose plugin is not loaded is kept and does nothing, so its plugin never
belongs in `requires`. An entry that cannot be read is an error and kept verbatim; a `restock` that is not true or
false is a warning, kept, and the door follows the automatic rule. Templates may carry marks; applying one over a
setup keeps the player's (`MergeDoorMarks`: the player's entry wins for a door both list).

`label` is the manager's name for a container entry (the cards and the manager show it when `names` has none for
it; the game never does); `"sell": true` makes it the sell
chest (§8.8; written only when true, inert on the master, an area master or an ignored container, an optional field of schema
1 that an older DLL keeps as an unknown key); `note` (top level, containers,
displays) is free text for people reading the file. Dova Stash never acts on a note; the manager shows a
container's note under its name, so that is where a template says why it ignores a container.

A display entry has one shape in layouts and templates (§8.4, *Displays in templates*): `ref`, then the
optional `kind`, `label`, `categories` (racks, mannequins, bookshelves), `items`, `only` (racks, mannequins,
bookshelves), `set` (mannequins), `outfit` (mannequins), `ignored` and `note`, written in that order (`kind` is `rack`, `mannequin`,
`item`, `case` or `bookshelf`). `outfit` names the saved outfit (§8.4 *Saved outfits*) a mannequin's `items` with
`only` are: its name only, so the entry works without it; a template carries the outfits it names in a top-level
`outfits` list of the same entries as Outfits.json (`{"id", "name", "pieces"}`). `set` names the armor set the mannequin wears by
any one of its pieces (an ARMO form; Dova Stash writes the set's first body piece). Without it the mannequin
picks a set itself ("Auto"). `only` makes a rack, mannequin or bookshelf take nothing but its `items`. A rack's,
mannequin's or bookshelf's items and a set are soft references: one from a plugin that is not loaded is skipped (a template's
get one info line in the log), and their plugins never belong in `requires`. An item plaque's or case's
`items` are what its own script is made for, never a template's choice. `set` and `only` are optional fields
of schema 1: an older DLL keeps them as unknown keys (and an entry whose `kind` it does not know, such as
`bookshelf`, as it is).

Files are written to be read by people: tabs, one line per container (fields lined up in columns), short
lists on one line, anything longer than 200 columns spread over lines (`detail::Dump`). The shipped
templates use the same layout with two-space indents (`tools/datagen/jsonfmt.py`). Comments (`//`, `/* */`)
are accepted when reading but not kept when Dova Stash writes a file. The shipped templates label entries in sentence case
in one form: *&lt;Kind&gt; (by the &lt;landmark&gt;)*, *&lt;Kind&gt; (by the &lt;landmark&gt;, 2)* for repeats
(*Bookshelf (by the master chest, 2)*), *(second)* / *(third)* only where there is no landmark, and no *by the* /
*next to the* outside the parentheses. Each shipped template carries its own version, raised with every change to
it (a setup made from an older version is offered the update, §6.2); `tests/data/shipped_templates.txt` pins
each file's content (`ShippedTemplateTests`), so a change also updates that list.

**Checking files by hand.** JSON Schemas for editing in an editor are in `tools/schema/`
(`dovastash-layout-1`, `dovastash-categories-1`); the core tests validate the shipped data against them.
`tools/esm_dump.py check` validates a file against the load order: containers and displays (refs, kinds,
respawn flags, `cells`), marked doors (a door reference in one of the home's cells, `restock` true or false), category ids, `requires`, `keep` (tokens, form refs, counted entries and
restock targets with their `count`, older files' quotas, keywords) and container `forms` and keep form refs (they exist, are items, and their plugins are in
`requires`). It knows `autoDraft` and `hiddenTemplates` (player layouts only). A category keyword missing from
the load order is a warning (*KID?*); `--kid <path>` reads the keywords KID creates (a `*_KID.ini`, a folder of
them, or a keyword list). *Same category on several containers* is warned only when two of them start enabled.

Version-2 forward compatibility: a layout describes **bindings of categories to storage endpoints**.
In v2 an endpoint can also be `{"remote": "central"}`, so v1 files remain valid.

### 6.4 Save game vs. JSON

Layouts are global (cross-playthrough), as in Stash Organizer. v1 needs **no SKSE co-save**.
The manager remembers which containers this character could use (§9) separately from the shared setup.
On a game save, changed observations go to `Availability/<character ID>.json` in the player data folder.
The keys are placed references and the values are their last known cells, both in the form from §6.1.
History spans saves of that character, including an earlier save loaded later. Until Skyrim assigns a character
ID, observations stay in memory. Loading another game or starting a new one clears the in-memory record.
History controls the availability label and eligibility for manual recovery. It never changes automatic
sorting, templates or the contents of a save.

**A name** (the pencil after a card's title, `Controller::SetLabel`; an area's after its name, `RenameArea`, into
`cells[].label`) is kept in Dova Stash's JSON only: the home's layout (`Layouts/<cell>.json`, its `names`, §6.3), and
any template saved from it (§6.5). **Nothing goes into the game save.** A detour on
`TESObjectREFR::GetDisplayFullName` (`hooks::refnames`, `RELOCATION_ID(19354, 19781)`, installed at kDataLoaded)
answers the game with the layout's name, so every surface that asks a reference for its name shows it: the activate
prompt, the container menu's title, QuickLoot, the cards. `HomeRegistry::Publish` hands the detour an immutable
FormID → name table, swapped atomically each time a layout is loaded, saved, reset or renamed (the current home's and
the departed one's). Loading any save, one from before the rename included, shows the layout's name; a case-only
rename ("master" to "Master") needs nothing special, since the game's case-insensitive string pool (`BSFixedString`)
is never asked to hold it. Restore name (an empty name) takes the reference out of `names`; *Reset setup* deletes the
layout, names included (its `.bak` keeps them).

- **Without the detour** (VR, or the hook failed; the log says which at info): each name is put on its reference as
  `ExtraTextDisplayData` when the home loads, a cache rebuilt from the layout every time and never marked for the save
  (no `AddChange`). `game::SetRefName` takes the old name off before setting the new one, so a case-only rename takes;
  when the game still shows another spelling (something else in the pool holds it), the rename says so and the layout
  keeps the name asked for.
- **Names a save already carries** (renames from an older Dova Stash, or another mod's, as a player-set
  `ExtraTextDisplayData`): on arriving in the home, a master, area master, container or display without an entry in
  `names` whose saved name differs from its base object's is taken into the layout (debug log: *name "X" from the save
  taken into the layout*), once; the layout's name wins from then on. With the detour, a rename takes the save's name
  off the reference, so the save stops carrying it.

### 6.5 Saving a layout as a template

A player layout can be turned into a template from the game, to bring the setup back after a reset, or to
share it. The manager's Home tab › Templates has **Save as template**
(`docs/PRISMA-UI.md` §4.2): Name, pre-filled with the home's name, with Author and Version folded under Details (both
may stay empty) and **Include learned items**; it goes through one code path (`Controller::ExportTemplate`,
`exportTemplate`). Settings › Templates opens the same form in a home.

What is written:
- `Templates/User/<name>.json` in the player data folder (§6.6: `Documents/My Games/Skyrim Special
  Edition/SKSE/DovaStash/`), listed as `Templates/User/<name>.json`. To share it, copy it into a mod's
  `Data/SKSE/Plugins/DovaStash/Templates/<Author>/`. The file name keeps ASCII letters, digits, space, `-`, `_` and `.`; anything else becomes `_`
  (`core::TemplateFileStem`). A Windows device name before the first `.` (`con`, `con.txt`, `com1`) gets
  a `_` too, since Windows reserves it with any extension.
- `core::ExportAsTemplate` copies the layout and drops `basedOn`. Everything a template can hold is kept:
  master, containers (categories, explicit `forms`, label, note, ignored, unknown keys), displays (kind,
  label, note, categories, items, `only`, `set`, `outfit`, ignored), keep rules, the names given to references (`names`), the
  top-level note, unknown keys and unparsed entries. Containers that only learned items made known stay listed, without categories.
- **Filters** (§7.3) the layout binds (containers, displays, keep rules) go into the template's `categories` block
  (`core::CarryFilters`), so the template works for someone who doesn't have them.
- **Saved outfits** (§8.4) its mannequins name go into the template's `outfits` block (`core::CarryOutfits`); applying
  it adds the ones the player lacks to Outfits.json.
- **Learned items** (`core::ExportOptions::learnedAsForms`): a template has no `learned`, so each learned
  item becomes an explicit item binding instead, in the `forms` of the container it points at (a plain
  entry is added for a container the layout does not list). The items then go to the same containers for
  anyone who uses the template, which is what a personal backup wants. Skipped: items learned for the
  master or for an ignored container (the planner never uses those), and items some container already
  binds explicitly (that binding already wins, §7). On by default (HUD: *saved as template "Whitepeak Tower"
  (incl. 12 learned items)*): the form's **Include learned items** switch is on, with a tooltip saying that
  the items will go to the same containers for anyone using the template. Off, `learned` is dropped
  (item-by-item habits, often hundreds of entries: personal for a shared template). Unparsed learned
  pairs are always dropped.
- `requires` gets every plugin the template references (`core::ReferencedPlugins`: cell, master,
  containers and their forms, learned items kept as forms included, displays, keep forms; not the displays'
  items or sets, which are soft references, §8.4), so it passes the same lint as shipped templates (`ValidateTemplate`,
  which checks the same list, a container's explicit `forms` and the keep forms included, plus the category
  check); warnings are counted on the HUD and logged.
- `cell` is the home being edited; `author` defaults to the player character's name (else "Player");
  `version` defaults to 1.0.0.
- A file of that name already there: the form asks first in the question window (the file, its version and the
  version it becomes, and whether it belongs to another home). No writes nothing.
  Replacing puts the old file in its history first (as layouts, §6.6), and an
  automatic version is the old file's version with the patch number raised (`core::NextPatchVersion`).

Available at once: after writing, the templates are rescanned (`Store::ReloadTemplates`) and the home is
resolved again (`HomeRegistry::RefreshTemplates`), so the setup card and the manager offer it without a
restart. The player's own templates rank first among equal priorities (§6.2),
so after a **Reset home**, **Use template** brings the saved setup back (learned items as item bindings,
unless *Include learned items* was off).
If the layout still names forms of a plugin that is no longer loaded (kept, §6.1), the template requires
that plugin and is not offered in this game; the result says so. The player layout itself is not
changed. HUD: *Dova Stash: saved as template "&lt;name&gt;"* (plus *incl. N learned items* and the warning
count when there are any).

### 6.6 The player data folder

Under MO2 every file the game writes below `Data` lands in MO2's `overwrite` folder, and cleaning that
folder deleted the player's layouts together with their `.bak` files (it happened with a Whitepeak Tower
setup). Documents is not virtualised by MO2 (nor by Vortex, which deploys into Data), so everything the player
makes lives there, in the folder of the log (`SKSE::log::log_directory()`: `Documents/My Games/Skyrim Special
Edition/SKSE`, `Skyrim VR` and the GOG folder picked the same way; under Proton, the prefix's Documents) under
`DovaStash/`: `Store::PlayerDir()`, the file list in §6. Clearing overwrite, reinstalling or updating the mod, or
switching MO2 profiles loses nothing; the setups are the player's, across playthroughs and profiles, as before
(§6.4: a profile never had layouts of its own, since overwrite is shared by every profile of an instance).

- **What lives there.** Layouts, the player's own templates (`Templates/User/`, still listed by the source
  `Templates/User/<name>.json`, so `basedOn`, `hiddenTemplates` and the setup card's choices are unchanged),
  `Filters.json` (§7.3), `Outfits.json`, `Settings.json` (the default keep rules, §8.3), the menus' state
  (`PrismaLayout.json`, `PrismaView.json`) and a copy of the INI. Shipped and other mods' categories and templates
  stay in Data, read-only: nothing of the mod's writes there. `Templates/User/` under Data is not listed any more
  (its files were brought over, below); a template meant for a mod is copied from the player data folder into that
  mod's `Templates/<Author>/`.
- **The INI stays in Data** (`Data/SKSE/Plugins/DovaStash.ini`, where players and modlists expect it), and
  `Settings::KeepCopy` keeps `DovaStash/DovaStash.ini` the same (after each save, and at game start when they
  differ). When Data's INI is missing (overwrite cleared), the copy is put back before `.default` is used.
- **Writing.** `Store::SavePlayerLayout` is the one place layouts are written: on the main thread, as before
  (one file, temp file + rename, `core::TryWriteTextFileAtomic`). If a sync client holds the destination,
  Dova Stash schedules up to three more attempts after 250 ms, 1 s and 3 s, without sleeping the game thread.
  Each attempt uses the latest edits. A failed write leaves the home dirty. The latest edits
  stay in memory by main cell even after leaving. The next change, flush or return to that home retries the
  write. Saving or loading a game retries every pending home.
  Dova Stash warns once when a recovery copy was written to the legacy folder under Data (the next
  start brings it back as the newer file), reports an error if the changes are only in memory, and confirms
  when the primary file is saved again. Without a Documents folder the
  player data folder is `Data/SKSE/Plugins/DovaStash` itself (logged once at warn), as before this folder existed.
- **Busy filters and outfits.** If a reader temporarily blocks replacement of `Filters.json` or `Outfits.json`,
  Dova Stash first writes the new content to a dated recovery copy beside the file. Only then does the change
  take effect in memory. It retries the rename after 250 ms, 500 ms, 1 s and 2 s, stopping if a newer save
  supersedes the change or either file changes on disk. If recovery is still needed, the warning names the copy.
- **History.** Before a file is replaced for the first time in a session, before a reset, a restore, a switch
  of template or an overwritten template, the file goes to its history beside it:
  `<file>.json.<YYYYMMDD-HHMMSS>.bak` (`-n` when two fall in one second), the **newest 5** kept per file
  (`core::kHistoryKept`, `core::HistoryToPrune`). One set per file, in this folder only. An entry that has the
  same bytes as the newest one is not added (a session that changed nothing adds nothing). A copy keeps the
  time its content was saved, which is the date the menus show.
- **Removed files.** A reset or a hand-deleted layout leaves its history: that is what *Restore last setup*
  offers. When a file has been gone for more than **30 days** (`core::kRemovedHistoryDays`, by the stamp of its
  newest entry, `core::ExpiredHistory`), its history is deleted at the next start, and the home behaves as one
  never set up (its template is offered, and enabled by `bAutoEnableTemplates`). A file that exists keeps its 5.
  Worst case: 6 files a home (2–25 KB each: 30 homes, 180 files, under 5 MB), plus 6 for each template,
  `Filters.json` and `Outfits.json`.
- **Bringing the old files over** (`Store::MigrateLegacy`, at game start before anything is read). Under Data
  (`Layouts/`, `Templates/User/**`, `Filters.json`, `Outfits.json`, `Settings.json`) is the legacy folder; it is
  read, never changed or deleted, so an older Dova Stash still finds its files. `Migration.json` records each
  legacy file's write time once it has been looked at. A legacy file is brought over when it was not looked at
  yet, or changed since, **and** it is newer than both the file and its newest history entry
  (`core::DecideMigration`); a file already there goes to its history first. So a reset stays reset (its
  history entry is as new as the Data file), a deleted layout is not brought back, and an older DLL's newer
  save is. The earlier copies in `DovaStash/Backups/` (the previous scheme) are used when the Data file is
  gone and has no `.bak` beside it (MO2's overwrite folder was cleared; `core::PickLegacySource`), and the
  folder is then taken in: its `.bak` files join their file's history, a latest copy that differs from the
  file joins it too, and the folder goes when empty. Log: *Player data: &lt;file&gt; brought over from &lt;path&gt;*,
  and a one-line summary.
- **Offering it.** On entering a home without a layout file whose history has an entry (a reset or a lost
  file), `HomeRegistry` sets `Home::backup` to the newest one (one folder listing; again after a reset or a
  restore). Then `bAutoEnableTemplates` does not enable a template and there is no HUD notice; the setup card
  (hotkey at a container, or at nothing in such a home) leads with **Restore last setup** (its date on a second
  line), with the templates under *Other ways*. The manager's Home tab › Setup file lists the history,
  **Restore backup**, each entry by date; on an enabled home each asks first (*&lt;date&gt; · replaces your setup*;
  no items are moved). A broken layout file can be replaced the same way.
  - Only meaningful restores are offered: an entry that says the same as the home's setup as it is now
    (`core::SameSetup`: what both serialize to, formatting and `cell` aside; unsaved edits count) is not listed.
    Worked out when the snapshot is rebuilt or the home changes (`Store::HomeBackupMatches`, one file read),
    never per frame. Without a setup, or with a broken file, every entry is offered.
- **Restoring** (`Controller::RestoreBackup` → `HomeRegistry::RestoreBackup`). Only a file from
  `Store::HomeBackups` for this home is accepted. It is loaded with the layout loader first: an entry that
  does not parse is never used (HUD: *that saved setup is broken (see DovaStash.log)*; the file stays).
  Unsaved changes are written, the current layout file (if any, broken or not) goes to the history, then the
  entry becomes the layout and is saved (`cell` is always the home's). HUD: *Dova Stash: &lt;home&gt; restored*.
- **Several MO2 instances or modlists** on one Windows account share `Documents/My Games`, so they share the
  player data folder (and the log). A home's file is per cell, so two modlists with different setups for one home
  see the last one saved; the other is in its history.
- **Test runs** (§9.3 of `docs/TESTING.md`) point the player data folder and the legacy folder into the run's own
  folder (`Store::RedirectPlayerData`), so a run never reads or writes the player's files.

### 6.7 Homes that span several cells

A home can be more than one cell: the main hall plus a cellar behind a load door, an upper floor, or the
exterior cells outside it where the forge, smelter, tanning rack or garden stand (Hearthfire homes have
their smithing area outside, the supplies inside). Core rules in `core/HomeCells.h` (unit-tested), the game
side in `home::Areas` (`Home/Areas.*`), `HomeRegistry` and `Store`.

**Schema** (additive and optional; still `dovastash-layout-1`). Next to `cell`, a layout or template may list
more cells of the same home:

```jsonc
"cell": "HearthFires.esm|0x00002FEC",           // the main cell: the home's identity and its layout file
"cells": [                                      // optional: more cells that belong to this home
  "HearthFires.esm|0x00004849",                 // a cell by form ref (here the cellar)
  {"cell": "Skyrim.esm|0x00009BF7", "label": "Grounds", "note": "forge, smelter, tanning rack"}
],
```

- An entry is a CELL form ref, as a string or as `{"cell", "label", "master", "note"}` (unknown keys kept).
  Interior and exterior cells alike: an exterior cell is its own CELL record in the worldspace (`esm_dump.py
  cells` finds it, `esm_dump.py cell` shows its `grid`), so a whole worldspace is never a home, only the cells
  listed. The player's cell is compared by form id, so an exterior cell need not be in memory to be recognised.
- **Area master** (`master`, optional): the catch-all of that area while the home's master is out of reach.
  There Deposit, Sort all and Fill now put what has no container in reach into it. Like the master it is an
  inbox: what goes into it is passed on when its menu closes and sorted on arrival, and homeless items stay in
  it (Sort all leaves them there too). It is never learned into, never ignored and never a sell chest (*Off*
  and *Sell* are never offered for any master; one marked `sell` in a file is never sold from).
  The hotkey at it opens the home card. Example: `{"cell": "HearthFires.esm|0x00004849", "label": "Cellar",
  "master": "HearthFires.esm|0x0000BE8F"}`.
  - *Master of &lt;area&gt;* (`makeAreaMaster`): a container in an extra area offers it in place of *Master*,
    naming the area the container is in, not the one the player stands in: Heljarchen's Grounds chest seen from
    the Smelter yard is made master of Grounds. It asks *Make &lt;container&gt; the master of
    &lt;area&gt;? Any master the area had becomes an ordinary container. No items are moved.* (*Its categories and
    learned items are forgotten; any master ...* when it had any), sets that area's `cells[].master`, leaves the
    home's master alone and says *Dova Stash: &lt;container&gt; is now the master of &lt;area&gt;*. In the main
    cell it stays *Master*.
  - Shipped area masters: the Tundra cellar `0xF85`, the Myrwatch gallery `0xE5D`, Tel Jerdein's Foyer urn
    `0x75488` and Root Cellar chest `0x12708F`, one per Niflholm area (`0xE41EC`, `0x416F3`, `0xB6541`,
    `0x97CD8`, `0x1AA5A1`, `0x2483D9`), and Winter Cove's storage room chest `0x216D8` (its master is the
    main-hall chest `0x23D65`). Antennaria's Library has no containers, so it has no area master: a Deposit there
    leaves homeless items with the player. The Hearthfire cellars keep their old chest (`0xBE8F`, `0x15189`,
    `0x17489`) as area master, unused while the persistent hall master is in reach.
  - A master or area master also listed in `containers` (not ignored or sell) is a warning, in core and in
    `esm_dump.py check`: *... is also listed in "containers" (its categories are used, it stays the catch-all)*.
    Applying a template that makes a container an area master drops it from `containers`, `learned` and
    `declined`, and `ExportAsTemplate` never adds it back.
  - The data checker: `esm_dump.py check` warns when the master is not persistent and an area has no master in
    reach there (its own, or a persistent one): *cells[i] (&lt;label&gt;): no master in reach there; Deposit
    leaves homeless items with the player. Add "master" to this entry*. An area master that starts disabled while
    the home's persistent master covers the area (the Hearthfire cellar chests, built later) is the info
    `areaMastersBuiltLater`, not a warning; an area without containers is the info `areasWithoutContainers`.
  - *Implementation:* `SortPlanner` step 4 takes the home's master, else the area master of the player's area
    (set by the plugin with `SortPlanner::SetPlayerArea`), else the first available area master; one that is out
    of reach too leaves items with the player. Learning into any master returns `RejectedMaster`
    (`Layout::IsAnyMaster`). `Controller` takes any master as the source and `sort::Run` distributes from it
    (`SortPlanner::Distribute(contents, source)`, with `SetPlayerArea` set to its area); `SortPlanner::SortAll`
    skips a move to a master from an area master.
- Containers, displays and stations keep being listed by reference in `containers`/`displays`: a reference
  says which cell it is in. `master` may be in any of the home's cells.
- A file without `cells` loads, saves and resolves exactly as before (no key is written; `HomeCellsTests`
  checks the single-cell templates against that state). The 5 homes that had separate cellar or gallery templates
  now ship as one each; 9 shipped templates list `cells`.
- `replaces` (templates): `["Templates/Vanilla/LakeviewManorCellar.json"]`, retired templates this one takes over.
  An untouched setup whose `basedOn` names one of them (the file gone, its cell in this template's `cells`) is
  judged by structure against the replacing template, with the area master allowed as master
  (`core::FindReplacement`, `IsUntouchedTemplateSetup`), so applying the home's template takes in a cellar set up
  by the old cellar template. `ApplyTemplate` drops `replaces` from the player layout.
- Malformed entries are errors kept verbatim (`unparsedCells`); the main cell listed again and duplicates
  are warnings. Templates list the plugins of their cells in `requires` (`ReferencedPlugins`,
  `ValidateTemplate`). Applying a template over a layout keeps the player's extra cells next to the
  template's (`MergeHomeCells`); **Save as template** keeps them.

**Which home a cell belongs to** (`core::ResolveCellMembership`, `Store::MembershipOf`):
1. A cell with a layout file of its own (also a broken one) is its own home: the player's setup wins.
2. Otherwise a player layout that lists it in `cells` makes it part of that home (several: the first by
   main-cell form ref, the others logged once).
3. Otherwise it is its own home, and templates resolve by `cell` as before (§6.2).

Templates' `cells` take effect once the template is applied (copied into the player layout), never by
themselves. A cellar with its own setup stays its own home, and a home whose layout lists a cellar
that has a setup of its own leaves that cellar out (manager: *&lt;area name&gt; has its own setup; Reset it there to
make it part of this home.*, with the `cells` entry's label, else the cell's name, never a form ref).
**Taking in an untouched cell.** Applying a whole-home template takes in each listed cell whose own setup is an
untouched template setup (`core::AbsorbableCells` / `IsUntouchedTemplateSetup`, `Template.h`): exactly a fresh
application of the template its `basedOn` names (that template still there at that version; no learned, declined,
keep, ignored, item bindings, labels or added containers). A setup made from an older version of its template
joins too when nothing of the player's is in it, checked by structure because the old file is gone: nothing
learned or declined, no template removed, keep and master as the template has them, and every container and
display one of the template's with its label and ignored/sell flags and no explicit items. The plugin backs that
file up (to its history, the Reset path), removes it and
rebuilds the areas. Log: *&lt;home&gt;: took in &lt;area&gt; (untouched template setup)*. No item is moved.
Anything of the player's in it, or an unreadable file, keeps it a home of its own.
**Decided: each multi-cell home ships as one template whose `cells` lists its cellar, grounds or gallery.** A
cellar set up from the old separate template joins when untouched. The template is named after the home:
`Templates/Vanilla/{LakeviewManor,WindstadManor,HeljarchenHall}.json` (house, cellar, grounds and, at Heljarchen
Hall and Windstad Manor, the smelter yard; ingots go to the cellar forge's end table, building materials to the
grounds chest; v1.2.3), `CreationClub/TundraHomestead.json` (with its cellar; v1.1.1) and
`CreationClub/Myrwatch.json` (with its gallery, `0x92C`; v1.1.1), all at priority 0. The cellar and gallery
templates are retired; the data checker fails a cell that is in two shipped templates. Only official homes ship templates
(vanilla, Hearthfire, Dragonborn, Creation Club: 19). Mod-home templates are test fixtures (`tests/ingame/mod`), one
per home over its cells too (Niflholm, Tel Jerdein, Antennaria, Winter Cove). Players can still add areas with
the hotkey (TESTING §3.9). Notices name the setup *Lakeview Manor*; the gallery's containers are called so
(*Gallery armory cupboard*); the tower's keep their names (Myrwatch 1.1.1).

**The other cells of a merged template.** A merged template is offered only in its main cell; its other cells
have no template of their own. First visiting the cellar or gallery gives *Add this area to &lt;home&gt;* once the
main cell is set up. In core, with no setup and no template of its own, a cell that a template lists in `cells`
names that home's best template (`LayoutResolution::partOf`), and no separate setup is offered there. The first
visit says *Dova Stash: part of Lakeview Manor; set it up in &lt;main cell's name&gt;* (*...; set it up in its main
room* when the main cell has no name of its own or bears the home's). While the home has no setup anywhere, the
hotkey there offers *Use template "&lt;home&gt;"* (body *Dova Stash: part of &lt;home&gt;*): it sets up the whole
home from there and the cellar becomes an area of it; Cancel changes nothing. Once the home has a setup, the
hotkey gives the notice instead. In-game proof: plan 38 3.9-tundra-f, 3.9-tundra-h and 3.9-tundra-h2, and plan 31
1.1-gallery.

**Every wing choice.** The shipped Lakeview Manor, Windstad Manor and Heljarchen Hall templates also
bind the furniture of each wing's other two choices (Bedrooms, Greenhouse, Storage Room, Trophy Room, Kitchen),
so the template works whichever wing the player builds. Some of it takes a category over once built (clothing,
jewelry, raw materials, hides, food); the rest holds what the wing choice it replaces would have held. Furniture
that is not built is skipped (§9) and counts as there for the auto-enable guard (§9.1).

**A cell belongs to one home only.** Its own setup first, else the first layout that lists it (the others are
logged once). Entering a cell that is part of another home's setup is being in that home: nothing is offered
there (no *Add this area*, no template notice, no `bAutoEnableTemplates`: an extra cell has its home's layout,
so `OnCellMaybeChanged` has nothing to announce), and the hotkey opens that home's menus.

`Store` keeps an index of every player layout's `cells` (built at game start from `Layouts/*.json`, kept
current by every layout load, save and reset). The `Home` loaded for an extra cell is that layout's home
(`Home::cell` is the main cell and decides the file; `Home::extra` is set; `Home::cellId` stays the player's
cell, so menus captured in one cell stay valid there, as before).

**Eligibility.** The main cell is checked as in §9. An extra cell needs only to be nobody else's (not owned by
an NPC or a faction the player is not in, unless it is a player house); exterior cells included, as the
layout lists them on purpose. Containers anywhere keep every check of §9, against their own cell.

**What works across a loading screen** (`core::JudgeReach`, `home::CheckHomeContainer`). An operation run in
one cell can use a container of the home in:
- the player's cell: as always (a home with one cell takes exactly the old code path);
- another cell of the home that is loaded right now (attached: the neighbouring exterior cells of the loaded
  grid);
- another cell that is not loaded, only when the reference is **persistent**. Persistent references stay in
  memory with their cell unloaded and the save keeps the changes made to them; `RemoveItem` and the inventory
  reads the `ItemMover` uses work on `InventoryChanges`, without 3D (`GetInventoryChanges` initialises a
  container never opened). A non-persistent reference of an unloaded cell is not in memory, or is about to be
  dropped with its cell: never touched. It counts as unavailable from there (a debug line, never a warning:
  it is the normal state of a sack in another area; the manager shows it: *only reachable in
  &lt;area&gt;*, the log *only reachable in &lt;area&gt; (not a persistent reference)*), so the planner falls back as for unbuilt furniture: the next
  container for the category, then the master, else the item stays where it is.
- Exterior persistent references whose cell is not loaded sit in their worldspace's persistent cell: they are
  matched to an area by worldspace and grid position, once that exterior cell has been in memory this session
  (looked up when the home's areas are built, or loaded as the player walked near: `TESCellFullyLoadedEvent`
  → `home::RememberCell`). Until then, and for a persistent reference that has no cell at all right now, they
  count as out of reach (*not loaded here (its area has not been visited this session)*, debug), never as
  outside the home.
- Displays are filled only in the player's cell (they need their 3D and their cell's scripts). Each fill's debug
  line ends with that cell (`Display: Iron Sword from player on Weapon Rack (rack) in Lakeview Manor`).
- The hotkey aimed at a container just across the border of the next exterior cell works when that cell is a
  loaded area of the home (the grounds often straddle two cells); displays and fronts (activators that open a
  hidden chest) only in the player's own cell.

Hearthfire furniture containers are mostly persistent (their scripts point at them): Lakeview Manor's master
and main hall chests, cupboards, wardrobes, safes and end tables are; sacks, satchels, barrels and strong boxes
are not. `esm_dump.py cell` prints `reachableFromOtherCells` per container, and `check` lists the bound
containers of a multi-cell template that are `onlyReachableInTheirCell`.

**In practice:**
- *Deposit, Sort all, Retrieve* in any cell of the home use the containers of all its cells that are
  reachable from there (the master too). Stacks whose containers are not reachable stay with the player, and
  Deposit's HUD line says so: *(3 items left: visit Cellar first)* when a container they belong in stands in an
  area not visited this session, else *(3 items left: master not here)* or *(... no container here takes them)*. When
  every stack is stranded it reads *Dova Stash: nothing deposited (3 items left: master not here)* (or *(3
  items left: no container here takes them)*), not *nothing to deposit*.
- *Materials at the workbench* (§8.5): a forge, smelter or tanning rack outside crafts from the materials stored in
  the persistent containers inside (or, in Move mode, brings them and puts what is left back there when the menu closes).
- *Learn*, *Browse* and the container menus work on reachable containers (opening a remote container's menu
  is activation from afar; unverified in game).
- *Use template* on a multi-cell home does not count the containers of an unloaded area that are not in memory
  in *(N containers unavailable for now)*: they are logged at debug (*Template container … waits for its area:
  not in memory here*). Example: *Dova Stash: Tundra Homestead is set up*, with no count.

**Adding, naming and removing an area.** Walk from the home into the next cell (out of its door, into the next
exterior cell) and press the hotkey: a cell that belongs to no home, has no setup of its own and is nobody
else's is offered to the home just left (`HomeRegistry::OfferArea`; forgotten when a game is loaded). In a
cell that is no home the hotkey opens the area card, *Add to Lakeview Manor*; in a cell that could be a home of
its own the setup card's **Other ways** adds *Add to Lakeview Manor* (`docs/PRISMA-UI.md` §4.1).
- *Naming it* (`addArea {label}`): the name field starts with the cell's own name. An unnamed exterior uses
  its town or city name when available, otherwise *Outside*. Accepting the suggestion leaves the label unset. The player can type
  *Grounds* or *Cellar*. The name becomes the entry's `label` (`core::SetHomeCellLabel`); an empty text or the
  cell's own name typed back adds the area without a label (the cell's name shows).
- *Renaming later*: the manager's Home tab › **Areas** has a pencil after each extra area's name (the name becomes the
  field where it stands; ✓ / Enter, empty brings the cell's own name back: `Controller::RenameArea`, `HomeRegistry::RenameArea`). The main cell is named by the home. HUD:
  *Dova Stash: area renamed to "Grounds"*.
- The label is what every surface shows for the area: the HUD lines, the cards' meta line, the Areas list, the
  manager's rail groups, the remove question.
- *Removing*: the manager's **Areas** list has *Remove* for each extra one (asks first; its containers stay in the
  layout, out of reach).

HUD: *Dova Stash: Grounds is now part of Lakeview Manor* (*this area is now part of ...* when unnamed) /
*Dova Stash: Grounds is no longer part of Lakeview Manor*. No items are moved by any of these. A home's name in
HUD notices and in the *Add / Remove area* entries and questions is its setup's name (the template's), else the
cell's (*Grounds is now part of Lakeview Manor (with cellar and grounds)*, *Tel Jerdein reset (setup backed up)*);
menu titles keep the cell's name.

**Feedback.** The log names the home's areas and, per container, its area and whether the other areas reach it
(debug, once per load of the home). The manager's rail groups containers by area.

### 6.8 Auto-drafts (the editor's "Draft all homes")

The Dova Stash Editor (`docs/EDITOR.md` §3.4) can draft every home of a load order at once and save the
drafts as templates (*Save N drafts...* in the window, `--draft-all --save-to` on the command line). Those
files are machine-made, and a person may already have a template for the same home, so they carry a mark and
a bulk save never replaces anyone's work:

- **The mark.** A template written by the bulk save from a draft nobody changed has `"autoDraft": true` at
  the top (`core::Layout::autoDraft`; written right after `$schema`, only when true). A draft the author
  reviewed before the bulk save is theirs: it is saved without the mark.
- **Never over a person's template** (`core::CheckAutoDraftTarget`, given the destination's template files
  from `core::ScanTemplateFiles`): an auto-draft is written only where there is no file, or where the file is
  that home's own earlier auto-draft (its `cell` or `cells` among the home's cells), which it refreshes (old
  file kept as `.bak`, version raised, as any save; an auto-draft that already says the same, the version aside,
  is left as it is). The editor's home scan never reads an auto-draft as a fact about the home, so a refresh
  cannot change what the next draft finds. The file at the target is read again from disk just before
  writing. Left alone, and said so: a file without the mark (hand-made, downloaded, or an auto-draft someone
  has since saved), a file that cannot be read (in doubt, it is a person's), another home's auto-draft (two
  homes with the same name share a folder), and any home that already has a template someone made anywhere in
  the destination's `Templates/` (another author's file in the home's folder, or the older
  `Templates/<Author>/<Name>.json` layout). Homes with a template elsewhere in the load order are not
  drafted into files at all unless asked (`--include-templated`), and never over one.
- **Taking it over.** Saving the file as a person (the editor's *Save*, *Save as...*, a single home's draft)
  writes it without the mark: from then on no bulk draft touches it.
- **In game** an auto-draft loads like any template. It ranks below every template someone made for the home,
  whatever its priority or version (§6.2), so the hotkey, the first-visit notice and `bAutoEnableTemplates` use
  it only in a home without one; the manager lists it after them as a draft (§6.2 step 4).
  Applying it gives a player layout without the mark (`ApplyTemplate`; `ExportAsTemplate` never writes it
  either).

---

## 7. Category engine

Categories are hierarchical IDs (`weapons.swords`, `alchemy.potions`), matched by compiled predicates.
Bindings accept wildcards (`weapons.*`). Evaluation order for a given item:

1. Per-item **explicit binding** in the layout (rare; the escape hatch): the item's base form, else the
   item it is made from (its *family* root, below)
2. **Learned** destination for that exact base form, else for its family root (a filter with **Beats learned**,
   §7.3, comes before it)
3. **Filters and categories: the most specific claim wins** (§7.4). A filter of the player's that the item matches
   beats every shipped category. Among shipped categories the item's best one (priority, then deeper ids;
   `CategorySet::MatchAll`) decides the line, and on it the container whose pattern names the narrowest group wins
   (`books.notes` and `books.notes.*` over `books.*` over `*`; an exact id before a `.*` of the same depth; an exact
   parent binding the item also matches takes its deeper categories too). On an equal claim a sell chest beats
   storage (§8.8), then list order decides. A container that is unavailable (not built, not loaded, failed checks)
   is passed over and the next claim takes the item (§7.2 *Exact parent bindings*, §16). An item that matches no
   category is not caught by `"*"`: it is homeless
4. No match → item stays in / goes to **master** ("homeless")

**Item families.** An enchanted weapon or armor is its own base form, made from a plain one (WEAP `CNAM`,
ARMO `TNAM`: `TESObjectWEAP::templateWeapon`, `TESObjectARMO::templateArmor`). The plugin follows that
chain to the root item and hands it to core as `ItemInfo::family` (nullopt for an item that is its own
root; never a dynamic form). Core treats the family as one unit: a learned entry or a fixed item binding for
the root covers every variant, and learning a variant records the root (§8.6). An entry for the variant
itself (older data, or a deliberate exception) still wins over the family's. Player-made enchantments do not
change the base form, so they need none of this.

### 7.1 Category definition schema

```jsonc
{
  "$schema": "dovastash-categories-1",
  "categories": [
    {
      "id": "misc.gems",
      "name": "Gems",
      "priority": 100,
      "icon": "misc_gem",
      "match": {
        "formTypes": ["MISC"],
        "keywordsAny": ["VendorItemGem"]
      }
    },
    {
      "id": "weapons",
      "name": "Weapons",
      "icon": { "source": "skyui/icons_category_psychosteve.swf", "label": "inv_weapons" }
    },
    {
      "id": "weapons.bows",
      "name": "Bows",
      "icon": "weapon_bow",
      "match": { "formTypes": ["WEAP"], "weaponTypes": ["Bow"] }
    },
    {
      "id": "books.skill",
      "name": "Skill books",
      "match": { "formTypes": ["BOOK"], "bookTeaches": "skill" }
    }
  ]
}
```

Predicate vocabulary (v1): `formTypes`, `keywordsAny`, `keywordsAll`, `keywordsNone`, `forms` (explicit
list), `formLists`, `plugins` (source mod), `weaponTypes`, `armorTypes`, `bookTeaches`, `alchemy`, `soulGem`,
`enchanted` (bool), `ammo`, `nameContains` and `nameNone` (case-insensitive parts of the item's name), and the
nested `any`, `all` and `not` (each one match or a list of them: one of them, every one, none of them; §7.3), and
`categories` (filters only, below). Predicates combine with AND, and lists combine with OR. A category may also carry
`parent` (the group a player's filter is shown under), `overLearned` (§7.3) and `requires`. The enum values:

- `formTypes`: record signatures `WEAP`, `ARMO`, `AMMO`, `ALCH`, `INGR`, `BOOK`, `SCRL`, `SLGM`, `MISC`,
  `KEYM`, `LIGH` (scrolls are `SCRL`, soul gems `SLGM`, torches `LIGH`); `enchanted`: true or false
- `weaponTypes`: `HandToHand`, `OneHandSword`, `OneHandDagger`, `OneHandAxe`, `OneHandMace`, `TwoHandSword`,
  `TwoHandAxe`, `Bow`, `Staff`, `Crossbow` (warhammers are `TwoHandAxe` with the `WeapTypeWarhammer` keyword,
  maces `OneHandMace`)
- `armorTypes`: `Light`, `Heavy`, `Clothing`; `bookTeaches`: `None`, `Skill`, `Spell`;
  `alchemy`: `Potion`, `Poison`, `Food`; `soulGem`: `Empty`, `Filled`; `ammo`: `Arrow`, `Bolt`

Names are case-insensitive and a single value may replace a list. A wrong value is an error that lists the
valid ones.

A category without `match` (like `weapons` above) is a pure grouping node: it matches no item, but
gives the group a display name and an icon.

`categories` (a list of category ids, `"books.notes"`; a trailing `.*` is dropped) matches an item whose primary
category (`CategorySet::Classify`, the shipped one that takes it) is one of them or below one: `"books.notes"` takes
journals, letters and recipes. Only a player's filter (`user.*`) may use it, and it may not name a filter, so it never
recurses; anywhere else it is an error. The primary category is worked out once per item, only when a filter asks.

`requires` (a plugin file name or a list of them, `"OCF.esp"`) loads the category only when one of them is in the
load order (case-insensitive). The plugin drops the others before anything is compiled (`DropUnmetRequirements`,
log: *Categories: N left out (the plugins they require are not loaded)*), so they match nothing, show in no picker
and count nothing; their descendants go with them. A binding to a dropped id stays in the layout and moves nothing,
as any unresolvable category.

`icon` (optional, cosmetic) is the container icon for the category (§10.3). It is either a frame label
in SkyUI's item icon SWF (`"weapon_bow"`, i.e. `skyui/icons_item_psychosteve.swf`), or an object
`{ "label": "...", "source": "<SWF path relative to Data/Interface>", "color": "#RRGGBB" }` where
`source` and `color` are optional. SkyUI's category SWF (`skyui/icons_category_psychosteve.swf`:
`inv_weapons`, `inv_armor`, `inv_potions`, `inv_scrolls`, `inv_food`, `inv_ingredients`, `inv_books`,
`inv_keys`, `inv_misc`...) suits broad groups. A malformed icon is a warning and is ignored; the
category still loads. Dova Stash never ships the SWFs: they come from the player's SkyUI or icon mods.

The keyword-based approach automatically benefits from **KID (Keyword Item Distributor)**. Item packs
that are distributed with proper vendor keywords sort correctly with no Dova Stash patch.

### 7.2 Default category set (shipped)

`weapons.{swords, greatswords, daggers, axes, waraxes, maces, warhammers, bows, crossbows, staves}`
(`weapons.axes` is *Battleaxes*, two-handed; war axes are `weapons.waraxes`),
`armor.{heavy, light, clothing, shields, jewelry}`, `ammo.{arrows, bolts}`,
`alchemy.{potions, poisons, food, ingredients}`, `books.{skill, spelltomes, notes, other}`, `scrolls`,
`soulgems.{empty, filled}`,
`misc.{ores_ingots, gems, hides_pelts, animal_parts, dwemer, curios, clutter, building_materials, tools, lights}`, `keys`.
`books.other` is *Other books* (the books no other book category takes). `misc.lights` (*Torches*, `formTypes: LIGH`)
holds torches and modded lanterns; it is bindable like any category, and the default keep rules still keep the
vanilla Torch form (§8.3).
`misc.curios` (*Curios*, priority 220) holds the Creation Club items the game makes potions (Rare Curios'
Welkynd Stone, `ccBGSSSE067-DaedInv`'s drinkable one), so they stay out of `alchemy.potions` and Restock never
hands them out. Every shipped template binds `misc.curios` with `misc.gems` (the gem container takes both).

#### Object Categorization Framework (OCF) set

`Categories/50_OCF.json` (in the main install since 2026-12-10) holds 79 finer categories for users of OCF 6.1
(Nexus SSE 81469), which uses KID to put fine-grained `OCF_*` keywords on items, and of Kome's Inventory Tweaks
(KIT), which tags notes and journals by their mesh (`KIT_Book_Note`, `KIT_Book_Journal`). It is generated by
`tools/datagen/gen_ocf_categories.py` from OCF's `*_KID.ini` files (and KIT's keyword list).

- **Gone without OCF.** Every category in it carries `requires: "OCF.esp"` (§7.1), so without OCF it is dropped
  at load: no picker shows it, no leaf like `armor.jewelry` turns into a branch, no per-item error, no empty
  category. *Journals & diaries* and *Notes & letters* require `["OCF.esp", "KIT.esp"]` (either one), since KIT
  alone tags them. Every category's `keywordsAny` is made only of `OCF_*` and `KIT_*` keywords. It used to be a
  separate download for that reason (the branches); `requires` made that unnecessary.
- **Only new ids, never overrides.** A later file that reuses an id replaces the earlier definition (a
  warning, not an error, see §7.1 / `Category.h`), which would change behaviour for everyone. All ids sit
  below a default id or group, so wildcard bindings such as `armor.*` cover them:
  `weapons.{tools, throwing, polearms, katanas, rapiers, scythes, quarterstaffs, claws, whips}`,
  `armor.jewelry.{rings, necklaces, circlets, accessories}`, `armor.accessories` (*Cloaks, bags & belts*),
  `armor.{heavy,light}.{helmets, cuirasses, gauntlets, boots}`, `armor.clothing.{headwear, outfits, gloves, footwear}`,
  `alchemy.potions.drugs`, `alchemy.food.{raw, alcohol, drinks, bait, cooking, produce, baked, meals}`,
  `alchemy.ingredients.{mushrooms, flowers, insects, plants, creature_parts, minerals}`, `books.artifacts`
  (*Black Books & Elder Scrolls*), `books.spelltomes.{alteration, conjuration, destruction, illusion, restoration, other}`,
  `books.notes.{recipes, journals, letters, documents, maps}`, `books.other.{manuals, songs}`,
  `soulgems.{black, fragments}`, `keys.homes`, `misc.dwemer.{scrap, tableware}`,
  `misc.tools.{alchemy, exploration, camping, general}`, `misc.ores_ingots.{ingots, ores}`,
  `misc.hides_pelts.{leather, strips}`, `misc.animal_parts.dragon`,
  `misc.clutter.{valuables, tableware, empty_vessels, instruments, relics, fossils, crafting, paintings, games, bones}`.
  OCF has no gem keyword for MISC items, so `misc.gems` is not split.
- **Priorities.** A subcategory takes its parent's priority, and the deeper id wins the tie. When siblings
  overlap, it takes a little more (raw food 104 beats meals 101). It never outranks a different default
  category that should keep the item: gems (140) stay gems even when OCF calls them treasure.
- **Exact parent bindings keep working.** The planner tries `MatchAll` best-first (§8). If no container
  binds `armor.jewelry.rings`, a ring falls through to `armor.jewelry`, so templates that bind exact default
  ids still receive refined items. An item that matches only the OCF category falls through to the default
  category it matched before. A broader binding (`"*"`, `armor.*`) never takes the refined item ahead of the
  exact parent binding: the parent names the narrower group (§7.4; until 2026-12-11 a `"*"` did). Keep rules and
  Retrieve compare the *primary* category, so use `x.*` patterns there.
- `tests/OcfCategoryTests.cpp` checks that the file loads next to `00_Default.json` with no diagnostics,
  that every keyword is in `tests/data/ocf_keywords.txt` (or `kit_keywords.txt`) for the matched record type, and
  that without OCF.esp every category drops (with KIT alone, only journals and letters stay). It also checks
  that vanilla-keyword items classify identically with and without the file, and that exact parent
  bindings still catch refined items.

### 7.3 Custom categories: advanced filter (implemented 2026-12-08)

The user's ask: "If the item is a book AND its name contains 'Journal' THEN it goes into this container",
built in the category picker, shown only there behind **Advanced**, "easy to use but very customizable".

**Shape: a filter is a category of the player's own.** The builder does not add a second routing system beside
categories. It writes a category to the player's filter file, loaded after the shipped category files, with the
same schema:

```
Documents/My Games/<edition>/SKSE/DovaStash/Filters.json         written by the mod, in the player data folder (§6.6)
Documents/My Games/<edition>/SKSE/DovaStash/Filters.json.<stamp>.bak   its history, as for layouts
```

If `Filters.json` is missing or broken, the backup is offered, as a broken layout's is. A binding to a filter that
no longer loads is kept in the layout and skipped, like any unresolvable reference: nothing moves. The container then binds that category like any other. So everything
that knows categories gets it for free:
- the planner (§7, §8);
- Retrieve and its counts;
- keep rules;
- other homes' pickers;
- templates (an exported template names the id; the category travels in the template's own `categories`
  block, §6).

A filter made in one home is offered in every home.

**Matcher additions (core, §7.1):**
- `nameContains` / `nameNone`: case-insensitive substrings of the item's display name (`ItemInfo::name`).
  Scalar or list; a list is OR, like every other list.
- `any: [ {match}, {match} ]`: alternatives, so a group can be OR across different fields. A category matches when
  its `match` matches, or any entry of `any` does.

Example:

```jsonc
{ "id": "user.journals", "name": "Journals", "parent": "books", "priority": 150,
  "match": { "formTypes": "BOOK", "nameContains": ["journal", "diary"] } }
```

**Names.** The name is the base form's name. A copy the player renamed (`ItemInfo::customized`) keeps its own
name, and the rule reads that name. Tests cover both.

**Where it ranks.** A user category's id is `user.<slug>`. It shows under the group of its first type
(Books › Journals) and beats every shipped category the same item also matches, whatever their priorities (§7.4; until
2026-12-11 it ranked by its priority, 150, so *Dwemer* at 200 took a Dwemer filter's items). An explicit item binding (§7 step 1) always wins. A learned destination (step 2) wins unless the
filter has **Beats learned** on, a switch in the builder that is off by default (the user's choice): then the
planner checks that filter before learned destinations (`"overLearned": true` in the file).

**The builder (Prisma, the category picker only):**
- **Advanced** sits at the foot of the picker and expands in place (PRISMA-UI §2).
- It holds a name field ("Journals") and one or more groups of condition rows.
- Each row is three controls: field (dropdown: Category, Name, Keyword, Plugin, Enchanted, Weapon type, Armor type,
  Record type), operator (dropdown: is / is not for Category and the enum fields; contains / doesn't contain for
  Name), and value (the category tree for Category, dropdown for enums, text for Name and Keyword).
- Each group has one **All / Any** dropdown. **+ Condition** adds a row; × removes one.
- A live line shows what the filter takes in this home ("12 items") and the first few names.
- **Save** creates the category and binds it to this container. An existing user category opens in the builder from
  its chip, with **Delete** (only once nothing uses it: *A filter is an object*, below).
- Keyboard and gamepad work as in every picker. No helper text.

**Not in v1:** value ranges (weight, gold), regexes, per-home filters.

Settled by the user (2026-12-08): filters are reusable in every home, saved in a sensible place (above); a filter
beats learned destinations only when its own **Beats learned** switch is on.

**Everywhere a picker chooses items (2026-12-11).** The user: "Advanced filtering should be available everywhere when
relevant". Every picker that chooses what items a rule or a place takes lists the saved filters (each with its icon,
under its group) and has the same **Advanced** (the sliders), opening the builder in place of the list with **Back**;
**Save** makes the filter and the picker closes with it chosen, and a saved filter's row has its pencil:
- containers and the sell chest (the category picker, from the start);
- keep rules: Keep (all or a number), Never and Restock, a home's and every home's (§8.3, §8.7). A new filter is added
  once the plugin has saved it (it comes back in the next snapshot under its name);
- displays and mannequins (By category), §8.4: `core::DisplayCategoryChoices` offers the filters that fit what the
  display holds, after their group's categories. A filter fits by its own match as any category does and, when it
  tests categories (a Category row), only where one of those fits: "Books › name has journal" goes on a bookshelf,
  never on a rack. A new filter made from a display is added once its choices offer it; one that fits nothing there
  is saved and not added.

Not offered: Retrieve (a one-off verb; its tree lists the saved filters that hold items, and making a rule there would
be a side effect), the mannequin's category question while switching from a set or outfit (one step of a mode
change; the By category picker after it has Advanced), armor sets and outfits (they name pieces, not categories).

A rule or binding whose filter doesn't exist (`Filters.json` lost it, a hand edit, a shared layout, or a Delete by a
DLL before 2026-12-11) keeps its entry and is skipped: it matches nothing until a filter with that id is back (made
again under its name, restored, or carried by a template). The page shows it as "<words of its id> (missing filter)",
dimmed, its tip saying so; the layout check warns. The plugin never makes one itself any more: a filter is deleted
only once nothing uses it (below).

**A filter is an object (2026-12-11).** The user: "when creating a custom filter, it should be an object that can only
be fully removed once all instances of said object are no longer used. That way, if a custom filter is made, then used
somewhere else, then removed in some specific part of the mod, it doesn't break a bunch of random shit."
- **A use** is a filter's id (`user.<slug>`, or `user.<slug>.*`; any case) in: a container's categories (the sell
  chest's too), a display's categories (racks, mannequins, bookshelves, plaques), a home's keep block (`always`,
  `never`, a counted entry's or a restock target's `category`, an entry kept verbatim), the global keep rules
  (`Settings.json`), and any quoted `"user.<slug>"` in a layout file that does not parse (so a file the player will fix
  by hand keeps its filters). `user.*` names no one filter and is no use of any. A template is no use either: it carries
  the definitions it names and brings them back when applied. Learned displays hold items, never categories.
- **Where it is computed** (`core/FilterUsage.h`, pure, `tests/FilterUsageTests.cpp`): `FilterUsesOf(layout, home)`,
  `FilterUsesOf(keep, home?)`, `FilterUsesInText`, `UsesOf`, `CanDeleteFilter`. No counter is stored: the plugin keeps
  the uses each `Layouts/*.json` yields (`Store::FilterUsesByHome`, built at load from every home's file, loaded this
  session or not, and redone on every read, write and removal of a layout file), and `HomeRegistry::FilterUses` adds
  the homes in memory as they are now and the global keep rules each time it is asked (every snapshot, every Delete).
- **Removing a use never deletes the definition.** A chip's ×, a keep chip's ×, a display's choices, Clear categories,
  Remove from setup, Reset, a template applied over the setup and the builder's **Remove from here** take the filter off
  that place only; `Filters.json` keeps it. Remove from here (`Controller::RemoveFilterUse`, the `removeFilterUse`
  action) takes it off the container or display the builder was opened from, through the picker's own path.
- **Deleted only when unused.** `Controller::DeleteFilter` refuses while anything uses it (*Filter not deleted: used in
  3 places*) and unbinds nothing. In the builder the bin then shows where it is used (*Used in 3 places: End Table,
  Bookshelf, Strongbox in Whitepeak*), with **Remove from here** when the builder came from one of them; once nothing
  uses it, *Delete Journals? Nothing uses it.* Nothing is deleted when the last use goes: an unused filter stays in
  every picker, ready to use again, and is deleted from its builder.
- **Settings › Custom filters** (the user's ask, 2026-12-11): every saved filter with its mark, its name and how many
  places use it (*3 places*, *Unused*). One opens under its row into its places (this home's, and every home's keep
  rules, link to them; another home's are named, as it isn't loaded) and its builder, whose bin deletes it only once
  nothing uses it. Nothing of it shows elsewhere. PRISMA-UI §2.
- **The custom-filter badge**: wherever a filter shows beside the shipped categories, its mark (its own icon kept) wears
  two small sliders at its lower right, tip *Custom filter* (PRISMA-UI §3.2). A missing filter keeps its own look.
- **Templates never overwrite a player's filter** (`core::ImportFilters`, `RelinkFilters`, as outfits do): a carried
  filter with the same id and the same meaning (match, priority, Beats learned; name and group don't count) is the
  player's own and stays as the player has it; one whose meaning the player saved under another id links to that one;
  one whose id the player uses for a different filter comes in under a new id (`user.journals-2`), one whose name is
  taken under a new name (*Journals (2)*), and the template's containers, displays and keep rules follow the new id. A
  new filter comes in as it is. The player's filters are never changed or replaced. If `Filters.json` can't be written,
  the relinks still apply: the template's references then name filters that aren't there and match nothing (a warning
  in the log), never the player's different filter.
- **Migration.** Nothing changes meaning: references that are already missing (an older DLL's Delete left them) stay
  as they are, and the plugin logs each once at game start (*Filters: user.x is named (keep Skyrim.esm_000165A7.json)
  but no filter has that id; kept as written, it matches nothing*, `Store::LogMissingFilters`).

**Icons.** A filter wears what most of the items it takes wear (`sort::RefreshFilterIcons`), else its group's icon,
else (under no group) its first Category test's; with none, the page draws the sliders. A filter row always shows its
mark, its group's included (a colour dot repeating its group's is the only mark a tree row leaves out).

**As built (2026-12-08).** Core: `dova/core/Filter.h` (the builder's `FilterSpec`, its category form and back,
`Filters.json`, templates), the name and nested predicates in `Category.h`, tests in `tests/FilterTests.cpp`.
Plugin: `Home/Filters.cpp` (load, save, backup, restore), `SortEngine::PreviewFilter`, the Prisma actions
`saveFilter`, `deleteFilter`, `restoreFilters`, `previewFilter` (PRISMA-UI §3.1, §6). Where it differs from the
design above:
- **A filter is never an item's primary category.** `CategorySet::Classify` skips `user.*`, so keep rules,
  Retrieve and the counts by category still see the shipped one (a journal stays a Book). A filter reaches items
  through patterns that name it (`CategorySet::PatternTakes`, `MatchFilters`): only `user.<slug>` or `user.*`,
  never `*` or `books.*`. So a filter made in another home changes nothing in a home that doesn't bind it.
- **Precedence among filters** (§7.4): a priority written by hand in `Filters.json` first (the builder writes 150 for
  every filter), then the one built on the narrower category (*Category is Notes & recipes* before *Category is
  Books*), then the one with more conditions, then the id. Never the order of the file.
- **`all` and `not`** joined `any` as nested matches: the builder writes a group of All rows that can't merge into
  the flat match as `all`, and a negated row of a field with no negative predicate as `not`. The spec (`FilterSpec`)
  is groups ANDed, each All or Any of its rows.
- **The builder is one list of rows, All or Any** (after the user found the first one busy, 2026-12-08). No groups
  to add: a text value takes several, comma-separated ("journal, diary": any of them; with *excludes*, none of
  them), which the page sends as a group of its own. A filter whose groups don't fold back into one list (written
  by hand) shows its extra rows under a hairline.
- **Minimal controls:** **Advanced** is the sliders icon in the picker's search field, not a row at its foot; the name takes
  the search field's place (a tag icon) with the live count at its right ("3 items", the first names in its tooltip).
  Field and operator are quiet words, the value its box, a minus at the end. One line under the rows: + (add a row),
  All/Any (from two rows), a pin switch for **Beats learned**, the bin (**Delete**, asks in the card like every
  destructive verb) and **Save**. They are the menus' own icon buttons and verb (PRISMA-UI §2).
  Explanations live in tooltips. The operator for Name reads *contains* / *excludes*.
- **Values:** Keyword is a text field (an EditorID; *is* writes `keywordsAll`, *is not* `keywordsNone`); Plugin is
  text too.
- **The builder reads back** only what it can show: a filter with `forms`, `formLists`, `bookTeaches`, `alchemy`,
  `soulGem` or `ammo` (written by hand) shows in the tree and binds, but has no builder (no Edit).
- **The tree:** a filter sits under its `parent` group (set from the first positive Category row's root,
  `books.notes` › Books, else from the first positive Record type, Weapon type or Armor type row: Book › Books), else
  under one **Filters** group (`user`). Choosing Books doesn't choose its filters, and a filter is chosen alone.
  Each filter row has a pencil (shown on hover or focus) that opens it; display choices never list filters.
- **Delete** (until 2026-12-11) unbound the filter from the current home's containers only, leaving other homes' bindings
  and every keep rule and display on a missing id. Since then a filter is deleted only once nothing uses it (*A filter
  is an object*, above).
- **The file:** `Filters.json` accepts only `user.*` ids. Saving writes the file (temp file, then rename), and on
  the first write of a session the previous file goes to its history (newest 5). A broken file is never
  overwritten: saving is refused until **Restore** (in the builder) brings the newest history entry back; a
  missing file with a history is offered the same way.
- **Names** are case-folded for ASCII and two-byte UTF-8 (Latin-1, Latin Extended-A, Greek, Cyrillic); the
  game's names are compared as the bytes it hands over.
- **Preview** counts the movable stacks the filter takes in the player's inventory and, in the home's cell, its
  managed containers.

**Category first (2026-12-10).** The user asked why the builder said *Type* where the picker says categories.
- **Category** is the first field (is / is not), its value the shipped tree (filters left out), several ticks
  allowed (any of them). It writes the `categories` predicate (§7.1): the item's primary category or below.
  *Type* became **Record type** (WEAP, BOOK...), last in the list.
- **Seeded from the picker.** A new filter opened from the picker starts from what is ticked there, the unapplied
  draft included: one Category row listing the ticked categories (a ticked group is the group itself), then an empty
  Name row with the focus in it; the live count already counts them. With nothing ticked it starts with
  *Category is Books*. Editing a filter opens it as saved. **Save** binds the filter in place of the ticks it was
  seeded from that are still unapplied (the categories already saved stay bound), applies the picker's other ticks
  and closes the picker, as before.
- **A Save that can't run says why** (PRISMA-UI §2): dimmed, the reason in its tooltip; pressing it focuses the
  first thing missing, outlined in the warning colour with a short line under it until it is fixed: *Name the filter
  first*, *A filter named X already exists*, *Add a condition*, *Fill in the empty value*. An empty value row is
  ignored on Save, and flagged only when no condition is left.
- **Backtest.** The count ("5 items") unfolds, folded by default, a list of what Sort all and Deposit would bring to
  this container with the filter bound here: each stack's inventory icon, name, count and *from <container>* or
  *from you*. A stack that stays because a learned or hand-set route beats the filter is muted, the reason its
  tooltip (*Learned: stays in Bookshelf*); the pin's switch (**Beats learned**) brings those in. It scrolls past
  eight lines; the plugin sends the first 50 and *and N more*. Core: `BacktestFilter` (`Preview.h`) binds the
  filter on a copy of the layout and asks `SortPlanner::ResolveDestination` per stack; it never moves anything.
  Deposit's keep rules are not applied to the list.
- **Its icon is the items' own.** A filter's icon, wherever category icons show (QuickLoot badge, overlay, rail,
  chips, tree, notices), is the I4 icon (InventoryInjector rules, §10.3) that a strict majority (more than half) of
  the stacks it takes get. Worked out on arriving in the home, when the menu opens and after a filter is saved or deleted
  (`sort::RefreshFilterIcons`, `core::DominantIcon`), from the player's inventory and the home's containers (what the
  filter takes among what the player owns there: the items in its containers, so an empty filter shows its group's),
  logged at debug, never per frame. No majority (or no I4 icon): the icon of its group (`parent`), as before.
- **Chips edit.** A category chip shows a pencil (*Edit*) before its × on hover or focus, its room kept so nothing
  shifts: a filter's opens the builder, a shipped category's opens the picker scrolled to it, its groups unfolded.

### 7.4 Specificity: the more specific rule wins (2026-12-11)

The user's rule: *"ensure that custom/advanced/specific filters always beat the more generic 'use this entire category'
like filtering. More specific filters should always win"*. A Bookcase holds Books and a chest holds the filter
*Journals Only*: a journal goes to the chest, every time, whatever the container order, the master or the template says.

**The order**, most specific first (`core::Claim`, `core::ClaimOf`):
1. **The item itself**: a container's fixed items (`forms`), then its family root's (§7). Learned destinations come next
   (§8.6), unless a filter with **Beats learned** (§7.3) takes the item: that filter goes before them.
2. **A filter of the player's** that the item matches, bound by its id (or `user.*`). Of two such filters: a priority
   written by hand first, then the one built on the narrower category, then the one with more conditions, then the id
   (alphabetical). Never the order they were saved in.
3. **The deepest category**: the item's best shipped category (priority, as its primary category is chosen) decides
   which line counts, and on it the binding that names the narrowest group wins: *Journals & diaries* over *Notes &
   recipes* over *Books* over *Everything*. An exact id beats a group of the same depth (`books.notes` over
   `books.notes.*`). An exact binding of a parent the item also matches (`books.notes`) counts for its deeper
   categories, so a journal goes to *Notes & recipes*, not to *Books*.
4. **A broader category**, down to `*`; then the master (or the area's, §6.7).

**Between branches** priority still decides: a gem matches *Gems* and OCF's *Valuables*; Gems has the higher priority,
so the gem goes where Gems goes even when another container binds Valuables exactly.

**When the specific one can't take it**, the next does. A destination that is unavailable (not built, not loaded,
failed checks), ignored or not set up in this home is passed over, and the next most specific claim takes the item,
down to the master. With nothing available the item stays where it is: never left behind while a generic
destination exists, never lost. Equal claims: a sell chest over a storage container (§8.8), then the container listed
first.

**Where it applies.**
- Every planner decision (`SortPlanner::ResolveDestination`): Deposit, Sort all, Distribute (master close, sort on
  arrival), the home's own stock (§8.1a), the container Restock prefers (§8.7), QuickLoot's destination, Craft from
  storage, smart Learn (*already its destination*) and the filter builder's backtest.
- The sell chest competes like any container: its narrower route wins, an equal one wins the tie (§8.8).
- Keep rules (§8.3): in a layer the most specific rule decides (*Keep Arrows 10* beats *Never Ammo* for arrows; *Never
  Journals Only* beats *Keep Books* for journals). The home's block still comes before the global one.
- The page: the spotlight lands a category on the container the planner picks (`takerOf`), and the backtest's tip names
  a filter that ranks first (*Journals Only comes first: goes to Chest*).

- Displays (§8.4, `core::PlanDisplays`): when several racks, mannequins on Auto or bookshelves could take an item, the
  display with the greatest claim (`core::BindingClaim`: its own `items`, then a player filter, then the deepest
  category, then broader groups, then `*`, then a display without categories) gets it while it has room. Each fill pass
  runs twice: first a display leaves an item to a display of its kind that claims it more specifically and could still
  take it, then the room left takes what is left, so an item never stays off display only because a specific display
  had no room (a *Swords* rack gets the sword before a rack for any weapon listed first; the broader rack gets the next
  best weapon). Item plaques and display cases take only what they are made for, so they never compete; chosen sets
  and `only` displays keep their items as before. Unit-tested in `tests/DisplayCategoryTests.cpp` (*the most specific
  claim gets the item*).

Tests: `tests/SpecificityTests.cpp` (every rank pair, filter ties, fallback, all 720 container orders, the sell chest,
the backtest), `tests/KeepSpecificityTests.cpp`; in game, plan 10's 3.8g (TESTING §3.8g).

---

## 8. Sort engine

### 8.1 Operations

| Op             | Source → Target                       | Trigger                                                           |
|----------------|---------------------------------------|-------------------------------------------------------------------|
| **Deposit**    | Player → destinations (or master)     | The home card (also on the master's card in the manager) and the quick key |
| **Distribute** | Master (or an area master, §6.7) → destinations | The master's menu closes (`bDistributeOnMasterClose`), or about 0.4 s after an item is put into it (`bSortOnArrival`) |
| **Sort all**   | Master + bound containers → correct one (see §16); what the containers came with, a sell chest's gold (§8.1a) | Manual (e.g. after changing bindings)                             |
| **Retrieve**   | Destinations → player                 | Menu: by category, or everything                                  |
| **Restock**    | Managed containers → player, up to the restock targets (§8.7) | The home card and the quick key; after every Deposit (`bRestockAfterDeposit`); on leaving the home (`bRestockOnLeave`); taking a door marked *When used* (§8.7) |
| **Fill displays** | Player + managed containers → the empty displays in use (§8.4) | Deposit and Sort all fill enabled types set to automatic. *Fill now* and *Redress* also work for types set to manual. Learned displays use *Put back*. |
| **Crafting supply** | Craft from storage: the shortfall of each craft, managed containers → player, used up at once; Move: managed containers → player, the unused rest back (§8.5) | Crafting at a station in an enabled home (`iCraftingSupply`); Move: sitting down, back when the crafting menu closes |
| **Learn**      | Records item → container (§8.6)       | `TESContainerChangedEvent` (player → a managed container that is neither the master nor an area master) while `ContainerMenu` is open on that container |
| **Sell**       | Sell chest → gold for the player (§8.8) | *Sell* (the home card, a sell chest's card, the manager, the quick key) after a confirmation with the total; timed selling when `[Selling] iAutoSellHours` > 0 |

### 8.1a The home's own stock (`core::PlanHomeStock`, `sort::stock`)

A home comes with things in its containers: its record's items and leveled lists (a large sack's gold and garlic),
and whatever its author left in a cupboard. Once a container sorts categories or sells, that stock is in the wrong
place (a sell chest would hold gold and offer the rest for sale), so Dova Stash sorts it **once, when the home is set
up** (`core::StockScope::Setup`):

- **When.** A template or layout is put in place: the first visit's auto-enable, *Use template* (also switching
  templates), *Use part of a template* and *Restore* a setup sweep the whole home, after the notice and once the
  container menu is closed. The layout records it (`"setupSorted": true`, among its unknown keys, kept when a template
  is applied over it and left out of an exported template), so a re-apply moves nothing; a Reset clears it with the
  layout. One container is swept when it gets its first category (Storage on, a category from the card or the
  manager) and when it is made the sell chest.
- **What moves.** In a container that sorts categories and in a sell chest, each stack goes where Deposit would send
  it (its learned container, else the most specific category claim, else the master, §8.3), never into a sell chest.
  What the container's own role takes stays. A sell chest is emptied: at setup nothing in it is the player's.
- **What is never touched.** Masters and area masters (Distribute deals with them, and their stock is the player's
  starting pile), displays (racks, plaques, mannequins, cases, bookshelves), containers with no job, ignored or
  unavailable ones, containers that run a Papyrus script, stacks an NPC owns, and what never moves (quest items,
  nameless or non-playable items, §8.2). Skipped containers and owned stacks are logged.
- **Notice.** One line with Sort's icon: *Dova Stash: moved 14 items the home came with into their containers*
  (*Large Sack came with* for one container).
- **Homes set up earlier** move nothing on load. **Sort all** (`StockScope::SortAll`) fixes them: it moves the
  record's share of a stack (what `game::SubtractBaseStock` leaves out of its plan) that does not belong, and from a
  sell chest also gold and whatever that chest would not take itself. What the player put in a sell chest that its
  categories or learned items take stays.

**Gold** (`core::IsCurrency`: `Skyrim.esm|0x0000000F`) is never sold, counted or priced (§8.8), never routed to a sell
chest by Deposit, Distribute or Sort all (it goes where it would go without one: its category's container, else the
master) and never learned into one.

### 8.2 Moving items safely (`ItemMover`)

- Iterate `GetInventory()`. For each `InventoryEntryData`, move every `ExtraDataList` stack separately
  via `RemoveItem(obj, count, kStoreInContainer, extraList, target)`, then move the plain remainder.
  This preserves tempering, player enchantments, names, stolen ownership, and soul charge.
- **Always skip:** quest items (`IsQuestObject`), non-playable forms, equipped (`ExtraWorn`/`ExtraWornLeft`) and
  favorited (`ExtraHotkey`) stacks, whatever a keep block says (§8.3), and anything matched by keep rules. Gold,
  lockpicks and torches are kept by default (configurable).
- **Equipped ammo is equipped as a whole.** The game shows one equipped entry with every arrow of the type, but
  arrows picked up after equipping can sit beside the worn stack as plain copies, and a `RemoveItem` with no
  extra list takes from the worn stack first (that is how a shot arrow leaves the quiver). So while a worn copy
  of an ammo is there, its plain copies count as equipped (`ItemAdapter`: `equipped` in the snapshot,
  protected for the `ItemMover`'s live check): they stay with the player, and the quiver is never emptied by a
  plain move.
- Never sort *while* a `ContainerMenu` is open on an affected container if that menu pauses the game.
  Defer to the menu close to avoid UI desync. Sort on arrival (anything put into the master from any
  source) waits until neither QuickLoot IE nor `ContainerMenu` is active on the master chest (and no
  paused `ContainerMenu` is open), then sorts automatically. Explicit hotkeys (Deposit, Sort all, etc.)
  still run immediately.
- **Plain remainder:** the copies without extra data move with `RemoveItem` and no extra list, after the
  extra-data stacks. When an extra-data copy of the object stays in the source (worn, kept, tempered), the
  engine takes plain copies first, as the container menu does (ammo aside, above). Each such move is checked:
  every *distinct* extra-data stack of the source must still be there afterwards (`game::SpecialStacks`: a list
  that only carries a count, a unique id or an owner is how the engine keeps plain items next to a container's
  base-record stock, so its copies count as plain; an earlier build treated them as special and then refused every later move
  of that item out of such a container for the session). If one left anyway, it is moved back and
  logged (a warning when every special copy is back where it was, an error when not), and that object's plain
  copies next to an extra-data copy stay where they are for the rest of the session; other objects are not
  affected.
- **Items that come back:** when an object Dova Stash stored in a container goes from that container to the
  player within 5 seconds (a script hands it back, for example a token that opens a prompt when stored), it
  is marked for the session and never moved again (`ItemInfo::returns`; logged once at info). Taking it out
  by hand while that container's menu is open does not count.
- **Silent moves** (`hooks::quiet`, always on): Dova Stash's moves make no sound and no "Iron Sword added/removed"
  HUD line; its own one-line summary is the only feedback. `RemoveItem` / `AddObjectToContainer` called natively
  show no line; what speaks is what reacts. The item's pick-up / put-down sound and an actor's equip / unequip
  sound go through `Actor::PlayPickUpSound`, hooked on the `PlayerCharacter` and `Character` vtables (slot 0xA3,
  VR 0xA4): muted for the player while a move of ours runs (`ItemMover::Moving`: a batch, a display transfer, the
  sell chest, a mannequin stash), and for an actor and object a display fill expects a script to answer within
  10 seconds (a mannequin equipping the armor put in it, a plaque's script taking the item from the player, a
  case or bookshelf handing an item back). A script's non-silent `RemoveItem` / `AddItem` on the player also
  shows "<item> removed": `SendHUDMessage::ShowHUDMessage` (SE 52050 / AE 52933, MinHook; not on VR) drops
  that line for those items only, every other line passes. Unequipping a mannequin's armor for a stash passes
  `a_playSounds = false`. Nothing changes what moves where, and moves the player makes in a menu keep their
  sounds. Still audible: a weapon dropped for a rack landing (its collision, §8.4) and sounds a display's
  script plays itself.
- Every operation logs a summary (`moved 143 items in 9 stacks to 6 containers`). Deposit and Distribute
  also log a plan summary at info (`Deposit plan: 412 stacks (377 move, 20 kept, 3 quest item, ...)`), and at
  debug one line per stack: where it goes and why (category, learned, explicit, homeless), or why it stays
  (the keep rule, quest, non-playable, nameless, comes back when stored, no destination). Homeless stacks staying in the master
  log at trace.
- At debug, the inventory journal logs every change to the player's inventory that Dova Stash did not make
  (`Inventory: +1 Coinpurse [...] from nowhere (created: script or console)`). It shows items that scripts
  add, swap or remove, and items that come back after a Deposit.

### 8.3 Keep rules

```jsonc
"keep": {
  "always":  ["Skyrim.esm|0x0000000F" /* gold */, "Skyrim.esm|0x0000000A" /* lockpick */, {"category": "ammo.arrows", "count": 10}],
  "never":   ["misc.clutter"],
  "restock": [ { "category": "alchemy.potions", "keywordsAny": ["MagicAlchRestoreHealth"], "count": 5 } ]
}
```

"Keep gold, lockpicks and 10 arrows": one list, each entry a thing and an amount. A string keeps all of it; an object
(`category`, `keywordsAny`, `forms`, and `count`) keeps up to `count`. `never` lists what Deposit always takes.
`restock` lists the restock targets (§8.7): Restock brings the player up to `count`, and Deposit leaves at least that
many, so a target needs no keep entry of its own (the UI says *+ Restock targets* after the keep list).

Global defaults live in `DovaStash.ini`/`Settings.json`; built in (`core::DefaultKeepConfig`): gold, lockpicks
and torches (worn, favorited and quest items need no entry, below). A layout's `keep` block comes first; `inherit`
(default true): the global rules apply after this block; false: only this block. The first layer with a rule
that applies decides, so a layout can override a global keep with `never`. The rules (`KeepRules.h`):

- Quest, non-playable, worn and favorited stacks, and stacks that come back when stored (§8.2), are always kept
  (hard rules, whatever a keep block says; the
  `equipped`, `favorited` and `quest` tokens stay valid but are redundant, so the keep pickers do not offer
  them).
- Within a layer the most specific rule decides (§7.4): the item's form before a filter before a category pattern, the
  deeper pattern first, and keywords narrow a counted entry. So *Keep Arrows 10* beats *Never Ammo* for arrows, and
  *Never Arrows* beats *Keep Ammo*. Equally specific: `always` beats `never` (keeping is the safe side) and `never`
  beats counted entries and targets (until 2026-12-11 that held whatever the patterns).
- Entries are the tokens `equipped`, `favorited` and `quest`, category patterns, or form refs
  (`"Skyrim.esm|0x0000000F"`). Patterns test the item's *primary* category; an item without one only
  matches `"*"`. A player filter's id (`"user.journals"`, §7.3) takes what the filter matches, in every kind of
  entry (`always`, `never`, a counted entry's or a target's `category`); a filter that no longer loads matches
  nothing and its entry stays. Templates carry the filters their keep rules name (`core::CarryFilters`).
- A counted entry or a target selects stacks by every selector it has (`category` AND `keywordsAny` AND `forms`); the
  most specific one claims a stack (above), and of equals the layer's restock targets before its counted entries, each
  in file order. Stacks
  already kept whole (an `always` string) that match it count against N first; the rest of N goes to the most
  valuable copies. When a counted entry and a target name the same thing, Deposit leaves the larger of the two and
  Restock still brings only the target (`KeepRules::Quota::keep`). An entry may carry a `note` (a comment).
- **Older files** (before 2026-12-10) wrote `"quotas"` (or `"rules"`): `[{…, "quota": N, "restock": true}]`. They are
  read forever and saved only in the new form: a quota with `"restock": true` becomes a restock target, one without
  becomes a counted `always` entry, and both mean what they meant (`quota` is read as `count`). An entry that does not
  parse stays in the file verbatim under the key it came from.
- **Saving.** The page saves a home's whole keep block on each change (`setKeep`). A save that would leave a home
  without any of its own rules is applied only when the player removed the last one (`"clear": true`): otherwise
  `Controller::SetKeep` refuses it (`core::KeepDropsAllRules`), logs the rules it kept at warn and says *Dova Stash:
  keep rules not changed (see DovaStash.log)*. The same for the global block (`setGlobalKeep`). It closes the
  2026-12-10 loss: the old quota editor sent an empty block, which the plugin took as a reset to the defaults.
- Unknown tokens and malformed entries are ignored with a warning. A `keep.always`/`never` category pattern
  that matches no category gets a near-miss hint (`core::ValidateLayoutCategories`): *keep.always: category
  pattern "equiped" matches no known category; did you mean "equipped"?*. The global block in `Settings.json` is
  checked the same way (the plugin validates a layout holding only that block): a typo shows under *Diagnostics*
  (*Settings.json (default keep rules)*) and in the log.

A counted entry says "Deposit leaves up to N on you". A restock target also says "Restock brings you up to N" (§8.7);
a target of 0 brings nothing, so Restock isn't offered for it. An older DLL (1.0.0) cannot read an object in `always`:
it keeps that whole list verbatim and applies none of it (an error under *Diagnostics*), and keeps `restock` as an
unknown field, unused. Nothing is lost, and this DLL reads the file again as written.

---

### 8.4 Displays

Deposit and Sort all put gear and books on the displays the player uses, so the home looks as if the player had placed
it by hand. Dova Stash never takes anything off a display; the player takes things down as usual (or with *Take
down* at a full item plaque).

**Which displays fill** (`core::DisplayFill`, `core/DisplayKind.h`). Settings → Displays has six switches.
Each display follows one switch (`core::FillSwitchOf`). The types are **Uniques** (32),
**Weapon racks** (1; with shield plaques), **Mannequins** (2), **Item plaques** (4), **Display cases** (8; scripted cases
and the rack slots inside glass display cases, below), **Bookshelves** (16). A unique display (below) goes by Uniques
only. The INI stores enabled types in `[Sorting] iAutoFillDisplays` (63 by default). The separate
`iManualFillDisplays` uses the same numbers and defaults to 0. **Auto-fill during sorting** allows both automatic
and explicit filling. **Fill now only** reserves specific items during sorting and waits for a direct request
(*Redress* on a mannequin). Turning a type off keeps its timing for later. Hand-placed items retain their own
rules under *Learned displays* below. A rack slot inside a glass display case goes by **Display
cases**, not **Weapon racks** (`core::FillKindOf`, `game::FillKindOf`; in `display::Prepare` and *Fill now*): the player
sees it listed as a display case, so that switch governs it.

**Uniques** automate every display bound to specific items, whatever the other switches say: a player who dresses the
racks, mannequins and bookshelves by hand, and lets Dova Stash learn the containers, turns the kinds off and still gets
every mask, claw, Elder Scroll and artifact put up. A display is **unique** (`core::IsUniqueDisplay`,
`core::ExpectedItems`, unit-tested) when it is an item plaque or a scripted display case (the kinds filled with what they
expect) whose own script properties name 1 to 32 items (`core::kUniqueItemsMax`; more is a sorting chest or a
collection, not a showcase). **Item plaques** and **Display cases** cover the others: plaques and cases that take any of
many items, and the rack slots under glass lids. What a display expects is read
from the reference itself (`game::FindDisplays`, *Finding them*): the values of every property of every script bound to
it, inherited ones too, form lists opened (with the forms scripts added to them in game) and arrays of forms read, each
form resolved through the load order, so an item of another mod counts as a vanilla one and a property pointing at a
plugin that is not loaded (None) adds nothing. Only playable, named items count (`core::IsExpectedItem`: weapons,
armor, ammo, potions and food, ingredients, books, scrolls, soul gems, misc items; never a key, a torch or a leveled
list). No script, property, EditorID or display name decides whether a display is unique; script names only say how
it is filled. Racks (glass cases' slots and shield plaques too), mannequins and bookshelves never are unique: what their
scripts hold is state (the weapon on a rack, a shelf's books) or what they refuse (the Unofficial Patch's Forsworn
staves), and they take whatever fits. The log has `Display: <ref> (item, <script>) expects <item> [<FormRef>], ...
(unique)` once per scan (debug).

With Uniques on, in any home with a setup (a template or none), a unique display is **in use** without being in the
setup (`core::DisplayInUse`, `core::DisplayAutoUsed`): Deposit and Sort all plan it from the cell scan they make anyway
(`display::Prepare`; no extra look at the cell, one display at a time as always, so a first visit to a home of 50
plaques is one ordinary fill) and fill it with its item from the player or the stash, by form identity, with every
rule a listed one has: a plaque made for a list is skipped while the player carries another item of the list, a full one
(placed by hand) is left as it is, an item plaque only gets a plain copy. Nothing is written to the setup for it (the
log says `Displays: <n> unique displays not in the setup used (Uniques)`), so turning Uniques off leaves the setup as
the player made it. Its card and the Displays tab show it used (the ring's tooltip *Used by Uniques*); turning
Auto-fill off on it writes an `ignored` entry, so it stays off; *Use n more* leaves such displays out. The other kinds
fill the displays the setup uses.

A home's optional `"autoFill"` and `"manualFill"` override the corresponding global choices. Each accepts
`"All"`, `"Off"`, a switch name, or an array such as `["unique", "rack", "bookshelf"]`. Names ignore case.
Displays → *Fill* shows the same switches and timing choices for the types present in the home. Changing a
default copies both sets of values into the home. **Use the default** clears both overrides. Older layouts
without `"manualFill"` inherit global timing. Applying a template preserves the player's overrides.
A value that is neither a name nor a list of switch names is an error, kept
verbatim, and the global setting applies. Displays the switches leave out are not planned at all (they reserve nothing;
plaques never took a rack's items anyway). *Fill now* on one says why (*only uniques, racks and bookshelves are filled
in this home*; *... in the settings*; *putting gear on displays is off in the settings*), and the display card shows
that reason instead of Fill now. The log's `Displays in <home>` line names the
set (*(only uniques)*, *(only plaques and cases)*).

**Migration** (Uniques was "Uniques only" until 2026-12-11: a mode over the kinds, every unique used and filled and
nothing else, with the item plaque and display case switches covering the uniques too; `core::DisplayFillFromKinds`,
`core::DisplayFillFromLegacy`, unit-tested). Nothing a player chose fills more than before:

| Old value | New switches |
|---|---|
| `iFillDisplayKinds` / `"fillDisplays"` with 32 (Uniques only, whatever kinds were kept beside it); `"UniquesOnly"` | Uniques alone (32) |
| A set of kinds with both Item plaques (4) and Display cases (8), e.g. 31 (all), `"All"` | The same kinds plus Uniques (31 → 63) |
| A set of kinds without both of them, e.g. `["rack", "item"]` (5) | The same kinds, Uniques off (5) |
| `iFillDisplays` 0 / 1 / 2 (older); `bFillDisplays = false` (oldest) | Off / Uniques / All; Off |

The INI's older keys are read once when `iAutoFillDisplays` is missing, in that order (`iFillDisplayKinds`, then
`iFillDisplays`, then `bFillDisplays`; the log says `Settings: <key>=<n> (older INI) -> iAutoFillDisplays=<n>`), and dropped
when the settings are saved. A layout's or template's `"fillDisplays"` is read through the same mapping and written back
as `"autoFill"`; the checker (`tools/esm_dump.py`) still accepts it with a warning. An older DLL ignores `"autoFill"`
(its unknown keys are kept) and uses the global setting.

**Learned displays** (`core/DisplayLearn.h`, unit-tested; `Controller::LearnDisplayByHand`, `display::watch`; the
user's ask, 2026-12-11: "anytime a player redresses/places an item by hand on any display, we should consider it learned
and save it, disabling the auto fill and indicating in the UI that its 'learned'. The idea here being a player can
decorate however they see fit and the layout (or eventually a fully saved template) can respect it."). Racks and item
plaques learn what the player places or swaps by hand. Taking an item down leaves Auto-fill and any previous
placement alone, so *Put back* still knows what belongs there. Mannequins, bookshelves and scripted case inventories
learn the contents the player leaves in them, even when empty. A **learned** display's entry (made for it if
the setup has none) gets `"learned"`, the base forms it was left with, one per copy, sorted. It follows none of the
auto-fill switches (`core::DisplayRoleOf`), never takes any other item (`only`, `LearnedTakes`), and puts its learned
items back with priority over generic displays and storage containers during Deposit and Sort all (unless its kind is
set to *Fill now only*, in which case it reserves them until *Put back* or a template's `putBack`). Nothing else of the entry changes: its categories, preferred items, chosen set or
outfit stay for when Auto-fill is turned on again. Learning (`[Sorting] bLearn`) off learns nothing; a display turned off
(*Auto-fill* off, `ignored`) stays as it is, and storage containers and masters are never displays. HUD: *Dova Stash:
&lt;name&gt; learned (2 items). &lt;hotkey&gt;: undo* (or *(empty)*), undo for `learnUndoSeconds` like learned items; log
`Learn: <name> in <home> placed by hand: <n> items (Auto-fill leaves it as it is)`.
- *Telling the player's changes from Dova Stash's own* (`display::watch`, `Sort/DisplayWatch.h`). Mannequins, display
  cases and bookshelves opened as containers (their script's menu, Browse, Dress by hand) are read when the
  ContainerMenu opens and again when it closes. Racks (shield plaque slots and glass cases' slots too) and item plaques
  are read after the player activates one (the rack, the weapon on it, the plaque): once no menu is open and the scripts
  had 1.5 s, and again 3 s later, the displays within 1024 units are compared with a baseline read on entering the home,
  on setting it up without leaving, and after each check. A book taken off a shelf in the world is seen the same way.
  Dova Stash's own work (a fill,
  Redress, Return to stash) is never learned: activations are not watched while a fill runs
  (`display::Busy`) or right after its moves (`ItemMover::IsSuppressing`), and each of its changes drops the checks under
  way and reads the baseline again (`watch::Ours`). A reading that could not be made (a rack whose weapon can't be
  found) never counts as a change. Emptying a rack slot or plaque, including via *Take down* on its card, updates
  the baseline so the next placement can be learned even when the player puts the same item back.
- *Contents.* A rack: its weapon; a mannequin: what it wears; a case or bookshelf: what it holds; an item plaque: the
  items it is made for while it shows one (it shows a model, not a copy). A shield plaque learns its occupied slots.
- *The card* shows **Learned**: Auto-fill off with *Learned* beside it (tooltip *Off: it stays as you placed it
  (learned). On: Dova Stash fills it again with what fits, and forgets what you placed.*), the status ring's learned
  mark, and the pieces it holds (*Placed by hand*; a mannequin *Dressed by hand*), each on it, available (where) or
  missing. **Put back** (*Put back · 1 of 2 available*, greyed with the reason when none is) fills it with nothing but
  its missing learned items (`core::LearnedMissing`, `core::LearnedTakes`) from the player or the stash, whatever the
  switches say; what is not there stays missing, shown on its card, and nothing is deleted. *Fill now* on a learned
  display is Put back (*&lt;name&gt; holds everything you placed* when nothing is missing). Turning **Auto-fill** on
  forgets the contents (`core::ForgetLearnedDisplay`; HUD *&lt;name&gt; is auto-filled again*); nothing is taken off.
- *Templates.* `learned` is a display field like `items` (soft references, §6.1): *Save as template* keeps it, and
  applying the template marks each learned display `"putBack": true` (`core::ApplyTemplate`), so the next Deposit or
  Sort all puts the author's arrangement back where the items are (`core::SettlePutBack` clears it once the display holds
  every learned item). A display the player learned in their own setup stays as they left it (their entry wins, as
  their Auto-fill off does).

**Turning them on.** A display is filled only when the layout lists it (and it is not `ignored`), or, under Uniques
only, when it is unique and the layout does not list it as ignored (above). The player
aims the hotkey at a rack, a mannequin (or the activator in front of it), an item plaque, a display case or a
bookshelf (or a book on it), or at a weapon sitting on a rack, and gets the display card (`docs/PRISMA-UI.md` §4.1): turning **Auto-fill** on adds the entry (nothing goes up
until Deposit or Sort all). A mannequin no
Deposit can dress, a dead one or one that is not an actor, is refused (*can't use this mannequin (not active)*).
A disabled mannequin with an enable parent (a Hearthfire build marker, or a marker the home's mod switches on, as
Sicarius' Refuge's `EliNoKidsMarker`) is used ahead of time (*&lt;name&gt; is used now (not built yet)*) and filled
once enabled; a disabled one with no enable parent, or one xEdit undeleted (enable parent the player, opposite
state, or z below -29000), is refused: *can't use this mannequin (disabled)*. Once used:
*Add category* picks what a rack, mannequin or bookshelf takes, like a container's categories, offering only
the categories it can hold (*Categories on displays* below: a rack for any weapon All Weapons and each weapon
category, a shield rack the shields, a dagger display the daggers; mannequins the armor they wear; bookshelves
All Books and each book category); the armor set for a mannequin (see *Mannequins* below); *Fill now* while it is not full (`sort::FillDisplay`: what Deposit would move
plus what is stored; it also retries a display that failed earlier in the session, see *Filling*; a case is
full once it holds every item it is made for, a bookshelf once its script has no room left, a weapon rack once a
weapon or shield is on it: its script's `PlayersDroppedWeapon`, or one within its trigger's bounds, not merely a
disabled activator; marking a full display used says *&lt;name&gt; is used now (full)*, and White Lighthouse's rack
`0x000286A6` ships holding a Staff of Paralysis); *Take down* on an item plaque in use and full (it activates the
plaque for the player, which hands the item back, as taking it down by hand does); turning Auto-fill off marks the entry ignored (it stays, so re-applying a template
does not turn it back on). Templates list the displays that should look hand-placed from the start. A
display case or bookshelf the layout uses for storage opens the container card instead. The manager's *Displays* tab
(`docs/PRISMA-UI.md` §4.2) lists every display of the home with its state and offers the same actions, plus *Use all racks* (or
mannequins, plaques...): the displays not in the setup yet are added, ones turned off stay off
(`Controller::UseDisplays`).

**Finding them.** Displays are recognised from the scripts the game binds to them (read from the Papyrus VM;
only a rack's own bookkeeping is written, see the table), in any home, with or without a template (`game::FindDisplays`):

| Kind | Recognised by | Filled by |
|---|---|---|
| `rack` | An activator running `WeaponRackActivateSCRIPT`: weapon racks, wall plaques, dagger displays, coat-of-arms racks (the middle one takes a shield; the three are one display, *Shield plaques* below), and home mods' copies of them. `RackType` (1 any weapon, 2 shield, 3 or `Patch14COARacks` no dagger or bow, 4 daggers only, 5 the Unofficial Patch's large display case: any weapon) says what it takes. Crossbows carry `WeapTypeBow`; they only go on racks whose trigger has the Unofficial Patch's `CrossbowPivot01` node, and never on coat-of-arms racks. What the Unofficial Patch's script turns away is never put up: the Forsworn staves (its `USKPForswornStavesList`) on a rack whose trigger has `BogusPivot` (known before the drop, `game::RackFitOf`), and a long staff (one with the node `Staff3rdPerson:0` or `3rdPersonStaff04:1`) in a display case (trigger node `WRDisplayCase01`): that shows only once the dropped staff has its 3D, so it goes into the player's inventory, as the script hands it back, and that rack is not offered it again this session | What the script does with the equipped weapon, except where the copy is dropped: the script drops it in the open in front of the player; Dova Stash drops the very copy on the rack's pivot node (the drop's location, from the player or a container alike) and puts it exactly there in the same task (`game::MoveToNodeDirect`, whatever the drop did), before a frame is drawn, so it never exists anywhere near the player. Then, as the script does, it is made keyframed once its 3D is loaded and moved onto the node of the trigger the script picks with Papyrus' own `MoveToNode`, the call the script makes. The node goes by the weapon's first `WeapType*` keyword in the script's order (`SwordPivot01`, `WarAxePivot01`, `MacePivot01`, `GreatSwordPivot01`, `BattleAxePivot01`, `WarhammerPivot01`, `BowPivot01`, `StaffPivot01`, `DaggerPivot01`; `ShieldPivot01` for `ArmorShield`; `core::RackPivot`), and with the Unofficial Patch's script also by the item itself once its 3D is loaded (`game::RackNode`): crossbows on `CrossbowPivot01` (the Dwarven crossbow on `CrossbowPivot02`); staves on `StaffPivotCorruption`, `StaffPivotSanguine`, `StaffPivotFalmer`, `StaffPivotForsworn`, `StaffPivot01`/`02`/`03` by form and mesh node (on coat-of-arms racks `StaffPivotFalmer` or `StaffPivot01`); Ysgramor's, dwarven, daedric and dragonbone shields on their own `ShieldPivot*` nodes. A node the trigger lacks falls back to the plain one. If the VM has not run the move within 2 s, it is done directly (`game::MoveToNodeDirect`): CommonLib's `TESObjectREFR::MoveToNode` is not used, as its `NiMatrix3::ToEulerAnglesXYZ` goes through a `NiFastATan2` whose sign is wrong whenever |y| <= |x| (and its gimbal-lock branches are wrong too), which hung a mace sideways on a wall rack. Then, a tick later (the script's own short wait, so the trigger events of the move are past), the script's bookkeeping (`game::DisableRack`, `game::RecordRackItem`): the activator is disabled, the weapon is recorded in the script (`PlayersDroppedWeapon`; the Unofficial Patch's `PlacedItemInit`), and the trigger is put in its `WaitingForReference` state. A disabled activator is how the game knows the rack holds something; the player picks the weapon up by activating it, and the trigger then re-enables the activator. In the vanilla game the trigger disables the activator itself when the weapon enters it; the Unofficial Patch's trigger never does (its activator script disables itself, and it leaves an empty rack's trigger in a state that ignores items leaving), which is why waiting for the trigger is not enough. A dynamic weapon in the rack is pushed out by its collision, so it is held from the start: keyframed the moment it has 3D (right after the drop if it already has it, else in a task right after its `TESObjectLoadedEvent`), before the physics can move it. Unlike with the script, it is never seen on the way and can't be taken on the way: from the drop until the bookkeeping is done its 3D is hidden (culled, also whenever it loads) and activating it does nothing (a hook on `TESBoundObject::Activate` of weapons and armor refuses that one reference; nothing about it is saved, so a game saved meanwhile has a plain item on the rack), then it is shown and can be taken, so it appears on the rack (`game::HideDropped`/`ShowDropped`; collision and trigger events are untouched). The log has `Display: <item> for <rack> dropped on its <node> (<n> units from you)`, and a warning if it lies more than 5 units off the node after the drop. Every way out shows it again: placed, taken back (its count in the player's inventory is checked; an error names where it lies if the pick-up failed), the player leaving |
| `mannequin` | An actor running `MannequinActivatorSCRIPT`, or a `ManakinRace` actor whose own script defines `OnItemAdded` (a home mod's copy under another name; inherited empty events do not count). Many have no name (Whitepeak Tower's, home mods' copies of the vanilla one), so the game shows no prompt and SKSE's crosshair event names nothing: with nothing in the crosshair the hotkey takes the display the camera's line of sight passes through, within about 3.5 m of the player (`game::DisplayInView`), before falling back to the master menu; menus call an unnamed one "Mannequin" | Moving armor into its inventory; its script equips it |
| `item` | A reference whose script holds playable items in its properties (read by form, never by name: any property, inherited ones too; form lists, with what scripts added to them in game, and arrays of forms opened; see *Which displays fill*) and a "placed" flag: the `ClawToPlace` display script that home mods copy for masks, claws, Elder Scrolls, books, artifacts (a reference carrying two such scripts, a home mod's and a patch's, expects what both name; its other scripts add nothing). Or, without a flag, the Creation Club's display plaques (`defaultDisplayUniqueItemScript`, `defaultDisplayItemInListScript`, and copies): a `DisplayItem` function and a `LinkedMarkerKeyword` whose linked marker the item is shown on; one counts as filled while a copy of one of its items lies within 32 units of that marker (the script's own check), and a plaque made for a list is skipped while the player carries another item of the list (it would show that one). The fish plaques (a gift menu) are not displays | Bringing the item to the player and activating the plaque for the player, so the home's own script takes it and shows the model |
| `case` | A container whose script holds playable items in its properties (read as for `item`) and handles `OnItemAdded` (the same script: a container's other scripts, trackers and quests, hold items of their own) | Moving the items in; its script shows them |
| `bookshelf` | A container running `PlayerBookShelfContainerScript` (vanilla and Hearthfire homes, Creation Club homes), or a home mod's copy of it: a script with `MaxBooksAllowed`, `CurrentBookAmount`, `PlacedBook01` and an `UpdateBooks` function (the Unofficial Patch's and Skyrim Souls' versions keep all of these). Checked before `case` (its `PlacedBookNN` slots hold books too). The player reaches it through the activator in front of it (`PlayerBookShelfClickTrigger`, linked with `BookShelfContainer`, which only activates the shelf) or a book standing on it (`game::BookshelfAt`). How the vanilla script works: on its first cell load it counts the markers linked to it with `BookShelfBook01`, `02`... up to the first missing (`MaxBooksAllowed`: 18 in Breezehome's living room, 11 in Hearthfire's alchemy laboratories). `OnItemAdded` (from the player's menu or a script alike) accepts a book while `CurrentBookAmount + count <= MaxBooksAllowed` and writes it into the first empty `PlacedBookNN` slot; anything else, and a book over the limit, goes back to the player with a message. The books only appear on their markers in `UpdateBooks` (each slot's copy is deleted and a plain copy placed at its marker with `PlaceAtMe`), which the script runs from `OnActivate` once its menu closes, with its `BookShelfTrigger01Ref`... triggers in `IgnoreBooks` meanwhile: in `WaitForBooks` a trigger removes a book from the shelf's container when its copy leaves the shelf (the player took it; the container's copy is destroyed, the player keeps the placed one) | Never more books than its room (`core::BookshelfRoom`: the smallest of `MaxBooksAllowed - CurrentBookAmount`, its empty slots among the first `MaxBooksAllowed`, and `MaxBooksAllowed` minus the books inside; never more than its markers; 0 until its cell first loaded), read again just before: moving the books into its container one by one, as the player puts them in, so its `OnItemAdded` writes each into a slot; Dova Stash checks the slots for each book (3 s). Then what the script does when its menu closes, without the menu or its messages (`game::RefreshBookshelf`): its triggers go to `IgnoreBooks`, the script's own `UpdateBooks` places the books on the markers, and 250 ms after it returned the triggers go back to `WaitForBooks` (while `UpdateBooks` has not returned they stay in `IgnoreBooks`: a book taken then stays counted, never one destroyed because its copy was replaced). A shelf whose script is busy (`PlacingBooks`, the Unofficial Patch's `PickingUp`) or has no `UpdateBooks`, or whose triggers can't all be told to ignore books, keeps the books in their slots; they show the next time the player opens it. 2.5 s after the shelf's `UpdateBooks`, Dova Stash counts the shelf again: a book whose copy fell off its marker (its trigger then takes it out of the container) goes back where it came from and its loose copy is removed. A book the script hands back (it found no room after all) goes from the player back to where it came from; one it does not take within 3 s stays in the shelf's container, listed in its menu; in all three cases Deposit and Sort all leave that shelf alone for the session (*Fill now* tries again) |

**Glass display cases** (`game::FoundDisplay::caseRef`, `core::InCaseBounds`). The vanilla display cases
(`DisplayCaseLgAngled01`, `DisplayCaseSmAngled01`, and home mods' copies) are a glass lid, a DOOR, over one or more
rack slots: `WeaponRackActivateSCRIPT` activators, the large case's a `RackType` 5 rack, the small case's a dagger
display. The slots are racks in every way that fills them (what they take, their pivots, their layout entry, keyed by
the slot's own ref, so saves and templates keep working); the lid only groups them. A slot is in a lid when its
position lies in the lid's object bounds (OBND, in the lid's frame, turned by its Z angle, scaled with it), grown by 8
units (`core::kCaseMargin`). A lid is a DOOR whose model file name or EditorID contains "DisplayCase"; with a case's
own signs (`RackType` 4 or 5, a trigger node `WRDisplayCase01`) any DOOR holding the slot counts. Vanilla puts the slot
on the lid's own origin: in Whitepeak Tower every one of its 13 cases (6 large, 7 small) holds exactly its one slot at
offset 0, and none of its 64 wall racks lies in a case (the nearest is 99 units out; its back-to-back dagger cases
stand 28 units apart, Hjerim's stacked ones 48). `game::FindDisplays` works it out once per scan (it collects the
cell's doors in the same pass); `game::DisplayAt` and `DeclaredDisplay` look it up for one rack (`game::CaseOf`). The
hotkey at a lid opens its slot's display card (the first that is not full), named after the case; the manager lists
the case once under *Display cases* with its slots' cards inside it (`docs/PRISMA-UI.md` §4.2); *Mark in the world*
on a slot floats the display case's icon over the lid. A slot follows the **Display cases** fill switch (above).

**Shield plaques** (`game::FoundDisplay::plaqueRef`, `core::GroupPlaques`, `core::PlaqueName`). The coat-of-arms
plaque is three `WeaponRackActivateSCRIPT` activators ("Left Weapon Rack", "Shield Rack", "Right Weapon Rack":
`RackType` 3 or `Patch14COARacks` on the sides, 2 in the middle; models `WRPlaque{Left,Shield,Right}Trigger01`) and
one display. Nothing in the data ties them together: no linked ref, no enable parent, form IDs not always
consecutive (Become King of Skyrim's 0x6F608, 0x6F613, 0x6F8B1), and a patch can add the side racks (the Unofficial
CC Patch does in Bloodchill Manor). They share their origin: across a 1,800-plugin load order (3,524 rack refs, 245
left/shield/right groups) one plaque's slots lie 0 to 5.7 units apart (Hjalmar Manor's hand-placed one, turned up to
6° apart), separate plaques at least 48 (Relics of Hyrule's stacked ones), lone Creation Club shield racks 59 to 67.
So plaque slots (`RackType` 2, 3 or `Patch14COARacks`, not in a case) within 16 units of one another, transitively
(`core::kPlaqueReach`), are one plaque, keyed by its shield rack's form ID (else the lowest); when several shield
racks share the spot (vanilla cell 0x15277 places two plaques on one origin), each side rack goes with the shield rack
nearest by form ID. Plain racks (`RackType` 1, 4, 5) never join; a lone shield rack stays a rack. `game::FindDisplays`
groups them once per scan; `game::PlaqueSlots` finds a slot's siblings around it in the cell.

The layout is unchanged: every slot keeps its own entry, keyed by its own ref, so saves and templates keep working. A
plaque is used when any slot is listed and not ignored; an unlisted slot then follows it, taking the categories of
the listed slots' entry (the shield rack's first; `game::PlaqueBinding`), never its items or `only`. That is how
Bloodchill Manor's template, which lists only the shield rack, fills the patch's side racks. Acting on the plaque
writes every slot: Auto-fill on or off and the category set (the union of the slots') go to all three entries, a
missing one added with its game name. Each slot still takes only what it can hold (the sides any weapon but daggers
and bows, the middle a shield), so the picker offers what any slot takes and the template check warns only of a
category no slot can hold. Its name is the player's own label on a slot, else "Shield Plaque (&lt;place&gt;)" from a slot
label "&lt;slot name&gt; (&lt;place&gt;)", else "Shield Plaque". The hotkey at any slot, or a weapon on one, opens the plaque's card;
*Fill now* fills every slot not yet full; the plaque is full when every built slot is; the manager lists it once
under *Weapon racks* with pills for everything it holds (left, shield, right), and counts it once for *Use n more*;
*Mark in the world* marks the shield rack with the weapon rack's icon. `esm_dump.py cell` gives each slot a `plaque` key.

Furniture and harvestables (chopping blocks list firewood and axes) are never displays. A container the
layout uses for storage is not a case or a bookshelf (templates keep bookshelves in `containers` as `ignored`, so
they are never storage, and list them in `displays` too, so Deposit fills them with books). `esm_dump.py cell` lists the displays it can see in the plugin files.

**Categories on displays** (`core/DisplayCategories.h`, unit-tested; the one rule behind every picker, the
editor's Checks, the plugin's log and `esm_dump.py check`). A category can go on a display when it can match at
least one item the display holds:

| Display | Holds |
|---|---|
| rack, `RackType` 1 (any weapon) or 5 (large display case) | weapons; crossbows only where the trigger has `CrossbowPivot01` |
| rack, `RackType` 2 | shields |
| rack, `RackType` 3 / `Patch14COARacks` | weapons but daggers, bows and crossbows |
| rack, `RackType` 4 | daggers |
| mannequin | the armor it wears: no shields, rings or necklaces (circlets yes) |
| bookshelf | books |
| item plaque, display case | nothing: they are made for their own items |

What a category can match comes from its `match`, not its id, so user and OCF categories work too: its
`formTypes` (absent: any type), narrowed by the predicates only some types have (`weaponTypes`: weapons,
`armorTypes`: armor, `bookTeaches`: books; `alchemy`, `soulGem`, `ammo`: nothing a display holds). Weapons by
`weaponTypes` (and `keywordsAny` / `keywordsAll` made of `WeapType*` keywords). Armor: shields are heavy or light
armor (so *Heavy armor* fits a shield rack: heavy shields); a keyword with "shield" in its name marks a shield;
the slot keywords of the game and OCF (`ArmorHelmet`, `ArmorJewelry`, `ClothingRing`, `OCF_HandTypeRing`...) mark
pieces that are no shield, and rings and necklaces are no mannequin's. A predicate core can't see through
(`forms`, `plugins`, other keywords) does not narrow: when in doubt, it fits. A pattern (`weapons.*`, `*`) fits
when one of the categories it matches does. Pickers (`core::DisplayCategoryChoices`: per top-level group
`<root>.*`, then each category below it) offer only what fits: the card's and the manager's know the rack's type
and its crossbow node (`game::FitOf`); the editor knows the rack type, and offers crossbows on any weapon rack.
A category that does not fit and is already in a layout or template (written by hand, or by an older version) is
kept in the file and ignored: the display only ever takes what it holds (`RackTakes`, `MannequinTakes`,
`BookshelfTakes`), so nothing of it goes up, and a display all of whose categories are such takes nothing. The
editor's Checks warn (`display Skyrim.esm|0x00102D37 (Weapon Plaque): Soul gems can't go on a weapon rack;
nothing goes on it`, `core::ValidateDisplayCategories`), and the plugin logs it once per session and display on
arrival (`Displays: Weapon Plaque [...]: Soul gems can't go on a weapon rack; ignored`).

**Layouts and templates** (`displays`, §6.3) list the displays in use, by `ref`. `categories` (patterns, as
for containers) limits what a rack, mannequin or bookshelf takes; without it, anything that fits (a bookshelf:
any book but notes). `items` names preferred items for a rack, mannequin or bookshelf (`only`: nothing else goes
on it), or what an item plaque or case is made for.
When an item plaque or case is turned on (the hotkey, a template, or an entry without `items` found on
arrival), Dova Stash writes the items its script is made for into `items`, so the entry shows, and keeps,
exactly what goes on it; in a player layout, edit the list to change that. `set` (mannequins) is the armor set
it wears, named by any of its pieces (see *Mannequins*). An entry for a display the scripts do not reveal needs
`kind` (racks still need their `WRackTrigger` linked ref, mannequins must be actors, cases containers; a
bookshelf is only ever recognised by its script, as how many books fit comes from it).
`ignored` turns a listed display off. Applying a template merges the entries like containers (the player's
`ignored` wins; the player's `kind`, `label`, `note`, `categories`, `items` (with their `only`) and `set` stay
where the template gives none; displays only the player lists stay as they are).

**Displays in templates** (`core/TemplateDisplays.h`, unit-tested; `home::RecordDisplayItems`). A template can
pre-define a home's displays completely: which racks, mannequins, item plaques and cases are used, and for
racks and mannequins what goes on them. The shipped templates list every bookshelf, named rack or plaque, and
mannequin of the home's own plugins. Those entries have no categories, so each takes what fits it (shelves take
no notes), and no set, so mannequins pick one (*Auto*). Item plaques and display cases are left to the player.
One entry shape, the same in layouts and templates, written in this
order (one line per entry, fields lined up, like containers):

| Field | Kinds | Meaning |
|---|---|---|
| `ref` | all | The display reference (rack activator, mannequin actor, plaque, case). Required |
| `kind` | all | `rack`, `mannequin`, `item`, `case`, `bookshelf`; only needed for a display the scripts do not reveal |
| `label`, `note` | all | The name players see; free text for people reading the file |
| `categories` | rack, mannequin, bookshelf | Category patterns it takes |
| `items` | all | Rack, mannequin, bookshelf: preferred items, chosen by the file. Item plaque, case: what its script is made for |
| `only` | rack, mannequin, bookshelf | `true`: nothing but its `items` goes on it, and no other display takes them |
| `set` | mannequin | The armor set it wears, by any one of its pieces |
| `outfit` | mannequin | The saved outfit its `items` (with `only`) are, by id: `"dawnguard-heavy"` (§8.4 *Saved outfits*) |
| `ignored` | all | Listed but never filled |

```jsonc
"displays": [
  {"ref": "MyHome.esp|0x00000810", "label": "Bow rack",          "categories": ["weapons.bows"]},
  {"ref": "MyHome.esp|0x00000811", "label": "Sword rack",        "items": ["MyArmory.esp|0x00000D62", "Skyrim.esm|0x0002ACD2"], "only": true},
  {"ref": "MyHome.esp|0x00000812", "label": "Mannequin (left)",  "set": "MyArmor.esp|0x00000D70"},
  {"ref": "MyHome.esp|0x00000813", "label": "Mannequin (right)", "categories": ["armor.light"]},
  {"ref": "MyHome.esp|0x00000814", "label": "Mask wall"},
  {"ref": "MyHome.esp|0x00000815", "label": "Study bookshelf",   "categories": ["books.skill", "books.spelltomes"]}
]
```

- **Soft references, only for what a template chose.** A rack's, mannequin's or bookshelf's `items` and a mannequin's `set`
  may name forms of mods the player may not have. One from a plugin that is not loaded (or a form its plugin
  does not have) is skipped and the rest of the template works: the other items, the other displays, the
  containers. Such plugins never go in `requires` (`ReferencedPlugins` leaves display items and sets out,
  `ValidateTemplate` does not ask for them, *Save as template* does not add them); listing one there makes the
  whole template depend on it. On arrival in the home (and after applying the template) the log gets one
  info line per display, once per session, for the template's choices that don't exist:
  `Template Whitepeak Tower: Sword rack: 1 item doesn't exist in this load order (MyArmory.esp|0x00000D62);
  skipped`. Not a warning, not repeated every sort. Only what the template chose and the layout entry still
  names counts (a set the player picked in game, items the player added, and ignored displays are not
  reported). The references stay in the template and the layout (§6.1). A display left with nothing it may
  take (an `only` rack none of whose items exist, a mannequin whose set does not) waits, as a chosen set does
  (*Mannequins*), and the line says so (`...; skipped, nothing else goes on it until it does`).
- **Never for displays whose items the game or the home mod defines.** An item plaque or a case is made for
  what its own script names (dragon priest masks, claws, Elder Scrolls, "only for this item" displays). A
  template turns it on and names it, but never decides its items: for a display whose script Dova Stash reads,
  the template's `items` are not used; the copy applying the template made in the layout is replaced with the
  script's items (`core::ItemsCopiedFromTemplate`, logged at debug). Its items are never reported missing, and
  `only`, `categories` and `set` mean nothing for it (the lint says so). A player's own edit of a plaque's
  `items` in their layout keeps working as before. Only for a display declared with `kind` whose script Dova
  Stash cannot read are the entry's `items` what it is made for.
- **Lint** (`core::ValidateDisplays`, run by `ValidateTemplate` and mirrored by `esm_dump.py check`, warnings
  only): `set` on a rack, plaque, case or bookshelf; `categories` or `only` on a plaque or case; `only` without
  `items`, or next to `set` (the set decides); a display that is also the master or a container in use (it is
  storage, never filled as a display). With the categories loaded, `ValidateDisplayCategories` (and `check`)
  also warn about a category the display can't take (*Categories on displays*). `esm_dump.py check` also warns about a bookshelf's `items` that are not
  books, and about a bookshelf bound as storage.
- Existing layouts and templates load and behave exactly as before (all fields optional; `only` is new and
  only written when set; `tests/ShippedTemplateTests.cpp` pins the shipped templates).

**What goes where** (`core::PlanDisplays`, unit-tested):
- Candidates (`sort::DepositStock`) are what Deposit would move from the player, what it would leave on the player
  because no container here takes it (a book with no shelf category and no bookcase container), less what keep rules
  keep (never kept, worn, favorited or quest items), and everything movable in the managed containers, less what each
  container's base record stocks it with (the home mod's own items: a pre-filled chest, an alchemy sack's salt;
  `sort::AddStock`), counted per base form, so only copies above that count are the player's. Of a stored item a
  restocking rule wants (§8.7), the last copy stays in storage. A home mod's test chest holding every plaque's item put
  them all up on a fresh game before this rule (2026-10-27). What goes on display is taken out of the deposit. Until
  2026-12-11 only what Deposit would move counted, so books with no container here never reached a shelf.
- One copy of each base form on display in the whole home, bookshelves aside (below). Forms already shown (loose
  weapons and armor in the cell, mannequin outfits, case contents) are not put up again.
- Items an item plaque or a case is made for are reserved for it: racks, mannequins and bookshelves never take
  them (a dragon priest mask waits for its plaque). So are the `items` of a rack, mannequin or bookshelf with
  `only` (`DisplaySpot::only`): it takes nothing else, and no other display takes them. *Fill now* on one
  display plans it among the others (`DisplaySpot::reserveOnly`): what the plaques, cases and pinned displays
  are made for stays reserved for them, and the display gets the best of the rest, as in a full Deposit.
- A rack, mannequin or bookshelf with categories only takes items whose categories (every category the item matches,
  `CategorySet::MatchAll`, as containers use) match one of its patterns.
- Item plaques swap the item for a model and recreate it when it is taken back, so they only get copies
  without extra data (`ItemInfo::customized`: tempered, renamed, enchanted by the player, poisoned). Their
  scripts remove "one of this item", so a plaque is also skipped while the player carries any such copy, or a
  worn or favorited one, that the script could take instead. Racks, mannequins and cases keep the very copy.
- Order: item plaques, cases, mannequins with a chosen set or `only`, the other mannequins, shield racks, dagger racks,
  racks without daggers or bows, large display cases, racks for any weapon, bookshelves. Within a kind, a display leaves
  an item to one that claims it more specifically and still has room (§7.4), then fills what room is left. Each takes the
  best remaining item: preferred items first, then Daedric artifacts, then (books) skill books, then spell tomes, then the highest
  value; the player's copy before a stored one.
- A bookshelf takes books only, up to its room (`DisplaySpot::room`, `core::BookshelfRoom`), and the books its script
  takes when the player places them (vanilla `PlayerBookShelfContainerScript.OnItemAdded` takes any `Book` while there
  is room) that are worth showing (`core::BookshelfRefusal`, `core::BookshelfTakes`): never a quest item, a nameless
  one (a script's token), a non-playable one or one that comes back when stored, never an Elder Scroll
  (`ItemInfo::elderScroll`: a model under `Clutter\ElderScroll\`), never a copy with extra data of its own
  (`customized`: the script shows a plain copy and destroys the stored one when the book is taken off the shelf), and
  never what an empty plaque or case is waiting for (a plaque or case already showing its book leaves the other copies
  to the shelves); without categories, no notes or letters (`bookIsNote`) unless it prefers them. Keep rules and
  restocking keep their copies (above). Every bookshelf takes its own preferred `items` before any shelf fills up with
  the rest, so a shelf filled first never takes another's. **One copy of each title per shelf**, not per home: a
  shelf never shows a title twice, and fills with titles not on display yet before it repeats one shown on another
  shelf, so *Fill now* on an empty shelf fills it even when every book the player has is already on another shelf
  (until 2026-12-11 the home-wide rule left it empty: *0 items*). "Rare" books are not known as such, their value
  stands for it. With debug logging, each book Deposit, Sort all or Fill now could offer and no shelf took is logged
  once per fill with the reason (`core::PlanDisplays`' `ShelfMiss`: `Display: no shelf takes <book> [<FormRef>] from
  <holder>: <why>`, e.g. *quest item*, *a copy is on this shelf; no room left*, one
  reason per kind of refusal).
- A book the player did not take that is missing from its shelf is put back where it came from. A loose copy
  that fell off is removed and a copy goes back; otherwise the put-back looks for it in the cell's containers
  first (the shelf's script may have moved it) and moves that copy back; only if it is found nowhere does a fresh
  copy go back (log *&lt;book&gt; was found nowhere in the cell; a copy goes back*). Deposit
  and Sort all then leave that shelf alone for the session.
- A mannequin gets one set (*Mannequins*), one piece per slot (head, hair, body, hands, forearms, feet,
  calves, circlet). Shields and jewelry other than circlets stay for other displays. A mannequin wearing
  anything is left alone, except one with a chosen set (or `only`) that wears only pieces of it (of its items).
- A rack takes what its script takes (`core::RackTakes`, by the same keywords as the node): crossbows only
  where the trigger has a crossbow node (`DisplaySpot::crossbows`), and never a form its script refuses there
  (`DisplaySpot::refuses`, filled by the plugin from the script and the trigger's nodes, see the table).
- A rack is taken while its activator is disabled; unbuilt racks (trigger disabled) are skipped.

**Mannequins** (`core/ArmorSets.h`, unit-tested; `game::ArmorIndex`). Approachable by default: turning
Auto-fill on is all it takes; more control is on the mannequin card, which also searches every set in the load order.
*Use* on a display whose 3D is loaded but that has no display script Dova Stash knows (and no fitting declared
`kind`) refuses: *Dova Stash: can't use this mannequin (no mannequin script)*, or *Dova Stash: can't use this
(no display script)*.
- *Armor sets.* A set is worked out from plain item data, so modded armor without vanilla keywords works too.
  Pieces are split by plugin (the file defining the form) and material keyword (the first one containing
  `ArmorMaterial`; none is fine), so a mod tagging its armor `ArmorMaterialEbony` still gets its own set.
  Within that, pieces sharing a name stem are a set: the name without piece words (`Ebony Cuirass` and
  `Ebony Boots` are `Ebony`; `Armor of the Old Gods` is `Old Gods`; `Ebony Armor of Major Health` is
  `Ebony`; bracketed parts are left out), and a longer stem joins a shorter one that starts it (`Steel
  Horned` joins `Steel`); with a material keyword, stems sharing their first word are one set (`Ebony Mail`).
  Pieces still alone are put together by what tempers them (the first ingredient of their
  `CraftingSmithingArmorTable` recipe), one per slot group, so a mod's `Knight Cuirass`, `Sallet` and
  `Sabatons` make a set. Names are made unique with the armor type, then the plugin. A set's id is its first
  body piece in FormRef order.
- *Auto* (no `set`): among the armor that may go up, the set with a body piece covering the most slot groups
  (head, body, hands, feet) wins, then the highest total value: **Auto prefers the most complete set** the
  player owns; the body piece first, then the rest, pieces of the body piece's armor type first. Preferred
  `items`, when any are here, are the only set; with `only`, the mannequin wears nothing but its `items`,
  filled like a chosen set as they arrive. **Auto groups only owned armor** (what is here, without the
  tempering hint), so it can differ from the index for unusual mods. Decided and kept: the mannequin card's set picker
  opens on the sets the player owns (below), and shows every set in the load order on request.
  A rack or mannequin pinned with `only` whose items are all missing stays empty (it waits, as above).
- *A chosen set* (`set`, `chooseSet`): the mannequin card's set picker lists `Auto` and the sets the player
  has (carried, not worn or favorited; stored in the home; or on this mannequin), most complete first, with the
  slot groups had out of the set's. Choosing one writes its id; `Auto` removes it. The mannequin then
  takes only pieces of that set (enchanted copies count as the armor they are made from), before the
  mannequins on Auto, and only on slots it leaves free: it fills up as the pieces arrive (*Fill now* stays
  offered while a piece could still go on). It never gets another set meanwhile, not even when the set's
  plugin is missing (the entry is kept). Nothing is taken off: a mannequin wearing armor of another set
  is left alone until the player takes it off (the HUD line says so when the set is chosen).
- *Every set in the load order* (the set picker's every-set list, `ArmorSetsModel`): built once, lazily, on the main thread, the first time a chosen set or a picker needs it,
  from every playable ARMO a mannequin can wear (`TESDataHandler`; enchanted copies, ARMO with a template, are
  left out); its size is logged once at debug. The picker searches set, plugin and piece names, the sets the
  player has first, complete ones first; choosing a set assigns it, also one the player does not have yet: it fills when the pieces arrive.
  The picker shows only for a mannequin in use (otherwise *Use it to choose its armor set.*); choosing a set for a
  mannequin turned off with *Stop using* is refused (*Dova Stash: &lt;name&gt; isn't used*).
- *Saved outfits* (`core/Outfit.h`, unit-tested; `Home/Outfits.cpp`; the user's ask, 2026-12-10: "like the advanced
  filters, these can be saved to be reused or applied within the template"). An outfit is armor the player dressed a
  mannequin in, kept by name in `Outfits.json` in the player data folder (§6.6; `dovastash-outfits-1`:
  `{"outfits": [{"id": "dawnguard-heavy", "name": "Dawnguard Heavy", "pieces": ["Dawnguard.esm|0x0000F3F7", ...]}]}`),
  kept exactly as Filters.json is: atomic writes, a history beside it, a broken file never written (its good entries
  still load; saving is refused until it is fixed or its copy restored), unreadable entries and unknown keys written
  back as they were. Pieces are soft references. A mannequin wears an outfit as before, its entry's `items` with
  `only`, plus `outfit` naming it; the pieces stay in the entry, so deleting an outfit (or a missing file) leaves every
  mannequin wearing its own copy, and nothing moves. A saved outfit's pieces never change (a taken name is refused),
  so the entry's copy and the list never disagree; renaming touches only the list. The outfit picker (PRISMA-UI) lists
  them for every mannequin in every home: *Use* writes the pieces and the id, then redresses with Redress's path (what
  it wore that the outfit lacks goes to the home's containers, arrival verified, then the outfit goes on); *New
  outfit* saves what it wears under a name and makes it its outfit, nothing moving; *Keep outfit* makes what it wears
  its outfit, named when a saved outfit has the same pieces. *Save as template* carries the outfits its mannequins name
  (`CarryOutfits`); applying a template adds the ones the player lacks (`ImportOutfits`): the same id and pieces are
  the same outfit, the same pieces under another id are relinked to the player's, and an id or name taken by other
  pieces comes in under a new id or "Name (2)"; the player's own entries are never changed.
- *Auto-fill and dressing by hand.* Auto-fill off leaves a mannequin as the player dressed it: Deposit and Sort all
  never touch it, Dress by hand never turns it on and teaches it nothing, and *Return to stash* is offered. With
  Auto-fill on, closing its inventory after Dress by hand (with learning on) learns it (*Learned displays*, above): what
  it wears is kept as its `learned` contents, Auto-fill goes off with *Learned* beside it, and *Put back* dresses it
  again in those pieces (undo with the hotkey for `learnUndoSeconds`). Until 2026-12-11 this made what it wore its
  outfit (`items` with `only`) and kept Auto-fill on; *Keep outfit* and *New outfit* still do that on purpose
  (*New outfit* on a mannequin wearing nothing saves what it learned, else its own outfit's pieces).
  *Custom* on the card marks a mannequin wearing what its set or outfit would not put on.
- *Its pieces on the card* (`DisplaysModel`, read when the page opens or the home changes; the user's ask, 2026-12-11:
  "I can only tell what said items are once mouse hovering over it. Find a better design"). A mannequin with an outfit,
  or a learned display of any kind, lists the pieces under it with their icon and full name, and where each is: *on
  it*, *on you* or the stash container holding it (by its label or name), or *missing* (calm, muted; nothing is
  wrong). A list longer than 5 folds to a one-line count (*2 on it · 4 available · 1 missing*); the fold is kept.
  **Redress** says what it will do (*Redress · 2 of 4 available*), and when no piece is on the player or in the stash
  it is greyed with the reason (*None of its pieces is on you or in your stash*). A mannequin wearing nothing with no
  outfit offers *Name this outfit* instead of an empty picker row.

**Filling** (`display::Fill`, over the next frames after the sort's own moves): mannequins and cases at once,
then racks one at a time (drop, out of sight until it is up, wait every 100 ms for 3D for at most 5 s, place, the script's bookkeeping a
tick later, then wait at most 2 s for the rack's activator to be disabled, then show it), then item plaques one at a time (their scripts take the item from the inventory and enable the model; nothing is seen moving), then bookshelves one at a time (see the table). A
rack whose activator stays enabled (one without `WeaponRackActivateSCRIPT`'s `PlayersDroppedWeapon`, whose
trigger did not disable it) gets nothing: the weapon goes into the player's inventory, the HUD line says so,
and Deposit and Sort all leave the rack alone for the session. A plaque that hands an item back (it was full)
is activated once more; one that takes nothing within 3 s gets its item back where it came from and Deposit
and Sort all leave it alone for the session. *Fill now* on such a display tries again. In a home that spans several cells (§6.7) only the displays in the player's cell are filled (stock may still come from the reachable containers of its other cells). Filling stops if the player leaves the cell (a weapon dropped for a rack and not up yet goes into
the player's inventory) and when a game is loaded (`display::Reset` at kPreLoadGame / kNewGame: the running
fill belongs to the old game and touches nothing more; what is up stays as the loaded game has it). The player gets one line at the end (`put 12 items on display`); the log has
a summary at info (`Displays in Whitepeak Tower: 77 rack (77 empty), 6 mannequin (6 empty), 50 item (50
empty); 41 items to put up`), the plan and each placement at debug.

### 8.5 Materials at the workbench (crafting supply)

At a crafting station in an enabled home, the materials stored in the home's containers count as the
player's. Two ways, one setting (`[Sorting] iCraftingSupply`, *Materials at the workbench* on the Settings
page, applied from the next station visit):
- **Craft from storage** (default on SE and AE): the crafting menu counts the stored materials where they are,
  and each craft takes what the player lacks from the containers. Nothing moves when the menu opens or closes,
  so a big store costs nothing when sitting down (moving every material is what makes transfer-based crafting
  mods lag in large hoards). See *Craft from storage* below.
- **Move**: sitting down brings the stored materials the station's recipes use into the player's inventory;
  when the crafting menu closes, what is left of them goes back to the container each came from. Nothing is
  lost either way, and everything brought goes back on its own. Enchanters always use Move (below).
- **Off**.

Which materials, from which containers and with what exclusions is the same in both modes (below, up to *The
ledger*). Core logic in `core/Crafting.h` and `core/CraftingStorage.h` (unit-tested), the plugin side in
`sort::crafting` (`Sort/CraftingSupply.*` for Move and the triggers, `Sort/CraftingStorage.*` for the mode and
the storage sessions, `Hooks/CraftingHooks.*`) and `game::Recipes` (`Game/RecipeIndex.*`).

**The mode** (`core::crafting::ResolveMode`, resolved at `kDataLoaded` and whenever the setting changes; one
log line when the result changes: `Materials at the workbench: craft from storage (auto, game data loaded)`):

| `iCraftingSupply` | Result |
|---|---|
| `0` auto (default) | Off when another crafting-from-storage mod is loaded (the log and Settings › Crafting name it: `Now off: Crafting Pulls Resources From Containers is loaded and already does this.`); else Craft from storage when the hooks are in; else Move (VR) |
| `1` off, `2` move | As chosen |
| `3` craft from storage | As chosen, also next to another crafting mod; Move when the hooks are not available (VR), with a log line |

An older INI's `bCraftingSupply = false` reads as `1` (off) once; `true` was the old default (written by every
save) and means nothing. The key is replaced by `iCraftingSupply` on the next save.

**Other crafting-from-storage mods** (`core::crafting::KnownCraftingStorageMods`; research in
`docs/research/SIMILAR-MODS.md`). Two of them in one home would both answer the same crafting menu: the hook
mods would count the same containers twice or take the same materials, and the transfer mods (Linked Crafting
Storage, Workbench Containers) move materials in and out on the same menu events as Move, so a stack can end up
in the other mod's container. Auto therefore steps aside:

| File | Mod | Kind | Name checked against |
|---|---|---|---|
| `CraftingPullFromContainer.dll` | Crafting Pulls Resources From Containers (Nexus 135613) | hooks | the mod's source (`JerryYOJ/CraftingPullFromContainer-SKSE`, CMake project name) |
| `CraftingInventoryExtender.dll` | Skyrim Crafting Inventory Extender (SCIE) | hooks | the mod's source (`ohfor/scie`, release workflow) |
| `SmartCraftingStorage.dll` | Smart Crafting Storage (Nexus 182056) | hooks | Nexus page |
| `LinkedCraftingStorage.esp` | Linked Crafting Storage (Nexus 64772) | transfer | Nexus page |
| `Workbench Containers.esp` | Workbench Containers (Nexus 130090) | transfer | Nexus page |

None of them is in the developer's MO2 list. DLLs are found with `GetModuleHandle` (SKSE has loaded every
plugin DLL by then), plugins in the load order, case-insensitively. Not detected: Handy Crafting and Spells
(v4 turns itself off in player homes), Dynamic Autosorting System, Crafting Containers and Auto Chests (their
file names are not confirmed), LOTD's craftloot (Dova Stash already leaves LOTD's cells alone, §9).

**Which station, which materials.** The station is the furniture the player sits at (`TESFurnitureEvent`), so
modded stations work like vanilla ones. Its materials come from the load order's own recipes, never from a
list of ours:
- **Recipes:** every constructible-object recipe (`COBJ`) is indexed once per session, on the first station
  used (`game::Recipes`; the counts are logged at debug), by its bench keyword (`BNAM`, by EditorID). A
  station's materials are every component (`CNTO`, form lists expanded) of every recipe whose bench keyword
  the furniture carries: forge, smelter, tanning rack, sharpening wheel, armor table, cooking pot, spit, oven,
  staff enchanter, and any modded bench. New materials and recipes that use unusual items are covered by
  the data itself. Recipe conditions (perks, quests) are not checked: every component of the station comes.
- **Alchemy labs** (workbench type alchemy) bring every ingredient (`INGR`); **enchanters** (enchanting) every
  filled soul gem. A station with no recipes of its own and neither type gets nothing.
- **Never brought** (`core::crafting::Judge`): what no operation moves (quest, non-playable, nameless, items
  that come back when stored); worn or favorited copies; customized copies (tempered, renamed, enchanted by
  the player, poisoned); copies with any extra data besides a soul, a stolen item's owner, a count or a unique
  id; forms without a load-order identity; and weapons, armor and ammo that recipes use as materials, unless
  `[Sorting] bCraftingSupplyGear` is on (off by default: with a breakdown mod the smelter would bring out
  every piece of stored gear).
- **From where:** the master and every non-ignored container of the layout that passes the safety checks
  (§9), whole stacks, through the `ItemMover` (so the moves are logged, never learned, and never sorted on
  arrival). Unavailable and ignored containers are never touched. In a home that spans several cells (§6.7)
  this includes the containers of its other cells that can be reached from the station's cell (persistent,
  or loaded), so a forge outside brings what is stored inside, and the rest goes back there.

**The ledger.** What really left each container is measured (counts before and after the pull, at most what
was planned) and recorded per base form and *stack key*: `""` for plain copies, otherwise the extra data that
travels with a copy (`owner=...;` for stolen items, `soul=N;` for soul gems). With it, the player's count of
each (form, key) before the pull.

**Going back** (`core::crafting::PlanReturn`), per (form, key): the copies the player has now that could move,
minus the copies that reached the player from anywhere but the pull while the station was in use (crafted, or
handed over by a script; counted against the plain copies first), minus the copies the player had before; at
most what was brought, never below zero. So:
- what was used up is not "returned", and the player keeps every copy they carried before (used-up copies
  count against the brought ones first);
- **what was just crafted always stays with the player**, also when it is the same form as a brought material
  (iron ingots smelted while iron ingots were brought, leather strips made at the tanning rack);
- tempering or enchanting turns a copy into a customized one, which never moves;
- a reusable soul gem that was used (Azura's Star) now has another key and stays with the player.

Each (form, key) is spread back over the containers it came from in pull order (`core::crafting::ReturnMoves`
picks the player's matching stacks). A container that is no longer available keeps its share with the player.

**Triggers.** `TESFurnitureEvent` kEnter (player) pulls, before the crafting menu builds its lists; if that was
missed, the `Crafting Menu` opening pulls for the player's occupied furniture (and refreshes the menus). The
`Crafting Menu` closing returns; so does getting up (kExit) without the menu open. Crafted copies are counted
from `TESContainerChangedEvent`s that reach the player from no container (or any container the pull did not
take from) while the station is in use.

**Saving, loading, leaving.** The ledger lives in memory only (no co-save, §6.4). Loading a game or starting a
new one forgets it, and leaving the home before getting up does the same: whatever was brought stays in the
player's inventory, never lost.

**Feedback.** One HUD line each way: `Dova Stash: 34 materials at hand` and `Dova Stash: put 20 back` (nothing
when nothing went back). The log has a line per stack brought and per (form, key) at the end at debug (`had 2,
brought 10, crafted 3, now 9 -> 6 back`), and a summary each way at info.

#### Craft from storage

How the existing crafting-from-storage SKSE mods do it was read in their sources before designing this:
Crafting Pulls Resources From Containers (`JerryYOJ/CraftingPullFromContainer-SKSE`), Skyrim Crafting
Inventory Extender (`ohfor/scie`, MIT; SE, AE and VR) and DavidJCobb's Skyrim LE original
(`DavidJCobb/skyrim-classic-crafting-containers`, which names the engine functions behind each patch). All
three answer the crafting menus' inventory questions for the player and take consumption off the containers;
the two SE mods hook the same four functions as Dova Stash. What Dova Stash does differently: only the home's
own containers under the same rules as Move (never tempered, enchanted, favorited, worn or quest copies; gear
only with `bCraftingSupplyGear`); counts cached for the whole session instead of scanning containers on every
query; the shortfall comes into the player's inventory through the `ItemMover` (exact stacks, every move
re-validated and logged) and the game then consumes it as usual, instead of removing copies from containers
directly; no container entry is ever handed to a menu.

**Session** (`sort::crafting::storage`). Starts when the player sits down at a station in an enabled home
(`TESFurnitureEvent` kEnter, the same trigger as Move, before the crafting menu builds its lists): the home's
reachable containers are snapshotted once (`detail::SnapshotStored`), and per material
`core::crafting::MakeSupply` keeps how many copies the containers can give (the stacks Move would bring,
`Judge`) and where, in take order: **the container the item is bound to first** (where Sort all would put it,
`SortPlanner::ResolveDestination`), then the others in layout order (master first). One info line
(`Crafting from storage at Forge in Breezehome: 340 materials (25 kinds) in 6 containers`), one per material at
debug, and the same HUD line as Move (`Dova Stash: 340 materials at hand`). The session ends when the crafting
menu closes, when the player gets up without it, on another station, and on loading a game (one info line:
`... 14 materials taken from storage at Forge (5 crafts; Chest, Ore Barrel)`). The menu opening without the
furniture event having been seen (its lists are already built) uses Move for that visit.

**The hooks** (`Hooks/CraftingHooks.*`; installed the first time the mode resolves to Craft from storage, never
on VR). Each calls the game first and only changes the answer while a session is active and the player sits at
the session's station, on whatever thread the engine calls it from (see *Threads* below), and never while Dova
Stash itself is counting or moving items on that thread (`storage::Busy`, so the engine never sees inflated
counts inside our moves or the game's own removal):

| Hook | ID (SE / AE) | How | Why |
|---|---|---|---|
| InventoryChanges' count of one object (with an item filter) | 15869 / 16109 | MinHook detour | The recipe lists, the requirement lines (`Iron Ingot (3/2)`), the craftable check right before a craft and recipe conditions ask it. For the player's inventory it returns the game's count plus the cached supply. |
| `TESObjectREFR::GetInventoryItemCount` | 19274 / 19700 | MinHook detour | How the alchemy menu counts the player's inventory entries before listing them. At an alchemy lab it adds one entry per stored ingredient the player does not carry. |
| `TESObjectREFR::GetInventoryItemAt` | 19273 / 19699 | MinHook detour | How the alchemy menu gets each entry (a copy the caller owns and deletes). Past the player's own entries: a new plain entry (object, stored count). The player's own entry of a stored ingredient becomes one plain entry with both counts, unless it holds a worn, favorited or quest copy (then it is left alone). Never an entry of a container's, so no container's extra data ever reaches the menu. |
| `PlayerCharacter::RemoveItem` | vtable slot 0x56 (`VTABLE_PlayerCharacter[0]`, `write_vfunc`) | vtable | How every crafting menu consumes materials: reason `kRemove`, no extra list, no target, no drop point, while the `Crafting Menu` is open. Anything else passes through untouched. |

The IDs: 19273/19699 and 19274/19700 are the ones CommonLibSSE-NG's own `GetInventoryItemAt` /
`GetInventoryItemCount` wrappers use, and the signatures are CommonLib's; 15869/16109 is the function after
CommonLib's `InventoryChanges::GetItemCount` (15868/16108), signature `int32 (InventoryChanges*,
TESBoundObject*, void* filter)` as both SE mods declare it; slot 0x56 is `TESObjectREFR::RemoveItem` in
CommonLib (`ObjectRefHandle` returned through a hidden pointer after `this`, as both SE mods hook it). That
`GetInventoryItemAt` hands out copies the caller deletes is how Exit-9B's StaffEnchanting uses it
(`std::unique_ptr`), and CommonLib's `InventoryEntryData` copy shares the `ExtraDataList` pointers and frees
only the list. Hook installation never throws into the game: a failed detour removes them all, logs, and the
mode resolves to Move. On VR the SE IDs are not all in the VR Address Library, and a missing ID ends the game
(CommonLib's `report_and_fail`), so they are never resolved there (SCIE has VR-specific offsets for these;
unverified here, so VR uses Move).

**Consumption** (`storage::Consume`, inside the `RemoveItem` hook, on the crafting menu's thread). The game asks
to remove *n* of an item:
1. The player carries *n* or more, or the item is not a stored material: the game removes as usual.
2. Else the shortfall (`core::crafting::Shortfall`) comes from the containers: the item's containers are
   snapshotted fresh (not the cache), `core::crafting::PlanTake` picks stacks in take order (bound container
   first; within a container plain copies before stolen or soul-keyed ones; partial stacks), and the
   `ItemMover` brings exactly those to the player (`kRemove`, logged, never learned).
3. The game's own `RemoveItem` runs on the player as it would have, and the crafted result goes to the player
   as normal.
4. If the craft took fewer copies than it asked for, the brought copies it did not use go straight back to the
   containers they came from (`core::crafting::Unused`, `ReturnMoves`).
5. The cache is updated from the fresh count (no rescan of the home).

**Threads.** On AE the engine has no single "main thread" for this: SKSE tasks drain on several engine worker
threads, and the crafting menu builds its lists, answers its counts and consumes materials on another one, which
changes from visit to visit (the automated tests log the thread IDs: a session begun on one thread, the menu's
event, its counts and its craft on others). So:
- the session starts and ends in SKSE tasks (`Begin`/`End`, under the crafting supply's lock, where the live
  `Home` may be read), and everything the hooks need is in the session: the cached counts, each material's
  containers in take order, the station's request, and a **copy of the home** (`std::shared_ptr<const Home>`),
  so the menu's thread never touches the live `Home` or `Layout` (§5, Threading);
- the session is shared under one mutex that is held only to copy or update its data, never while calling into
  the game (so it can never deadlock with the engine's own inventory locks); the hooks' first checks (a session
  is active, the station's handle) are atomics, so outside a session a hook costs two atomic loads;
- `storage::Busy` is `thread_local`: Dova Stash's own counts and moves on one thread see the game's plain answers,
  while the menu on another thread keeps seeing the stored materials;
- consumptions are serialized by a second mutex (one craft at a time) that the count hooks never take. The
  shortfall is moved on the menu's thread itself, inside the hooked `RemoveItem`, right before the game's own
  removal: the move has to be done before that removal returns, and the menu's thread is where the engine itself
  moves items between the player and a container (the container menu's transfers, the craft's own `RemoveItem`
  and the crafted item's `AddObjectToContainer`), which is also how Crafting Pulls Resources From Containers and
  SCIE do it (both remove from the containers inside the same hook, with no thread checks). The `ItemMover`'s
  state is atomics and mutexes;
- a session that starts after the crafting menu has already built its lists (the furniture event's task ran
  after the menu opened) has the open menu's recipe list built again in a UI task (`ConstructibleObjectMenu::
  UpdateConstructibleList`, what the menu does itself after every craft); the counts it asks for later are hooked
  anyway.

**Fallback.** Never lose an item: if the containers give fewer copies than the cache promised (a script took
some meanwhile, a stack failed the `ItemMover`'s checks), the game removes what the player has (as without
Dova Stash), the storage session stops answering at once, and a task switches the station to Move for the rest
of the visit (the storage session ends, the materials are brought, the menu refreshes). The same when the player
is no longer in the session's cell. Nothing else can make a craft half-done: the hooks never remove anything themselves.

**Enchanters use Move.** The enchanting menu reads a soul gem's soul from the copy's own extra data and hands
that exact copy back when it consumes it; offering container copies would mean handing a container's
`ExtraDataList` to the menu (SCIE does, and fixed "items disappearing at enchanting stations" bugs doing so).
Bringing the filled soul gems is a handful of items, so it costs nothing.

**Performance.** One snapshot of the home when sitting down; the hooks read a hash map. The alchemy list
counts the player's inventory once per list build. Each craft that needs the containers snapshots only the
containers that hold that material. Nothing per frame.

**Known limits.** Recipe conditions that test the player's inventory through another engine path than the
count above would still see only what the player carries (reported for Crafting Pulls Resources From
Containers with Legacy's vanilla leather recipe; SCIE reports its count hook covers recipe visibility;
unverified here). A mod that replaces a crafting menu with its own (not the vanilla menus) sees only the
player's inventory.

### 8.6 Learning

Putting an item into a managed container by hand teaches Dova Stash where it goes (§4.2, §8.1; the rules of
§16 *Learn*). Core: `core::Learn` / `UndoLearn` (`SortPlanner.h`) and `core/Learning.h`, all unit-tested;
the plugin side is `Controller::OnItemStored` and the pieces below. `[Sorting] bLearn` turns the whole of it
off.

**One item, one family.** The learned key is the item's base form, or its family root when it is a variant
(§7 *Item families*): an "Iron Sword of Burning" put into the end table records the Iron Sword, so plain and
enchanted iron swords all go there. A learned entry for the variant itself is dropped at the same time (the
family's entry takes over; undo brings it back). Existing `learned` data keeps working unchanged: entries are
looked up by the exact form first. Log: `Learn: Iron Sword of Burning -> End Table: recorded (as Iron Sword)`.
Except into the sell chest (§8.8): there only the very item is learned (one Glass Sword of Debilitation sold never
sends plain or other Glass Swords), and an item bound or learned there by its root does not send its variants.

**Undo** (`[Sorting] iLearnUndoSeconds`, 5; 0 = off). The HUD line for a learn ends with the offer: *Dova
Stash: Iron Sword now goes to End Table. K: undo*; several items at once: *3 items now go to End Table. K: undo*
(no item list, and at most one parenthetical, since a container's name may carry its own). Pressing the hotkey within the window takes back every
learn of that batch (`core::UndoLearn`, newest first): the entries go back to what they were, and a container
that only entered the setup with those learns leaves it again (unless it has gained a category, a fixed item
or another learned item meanwhile). HUD: *Dova Stash: undone, Iron Sword is not learned*. The hotkey is
blocked while the container menu is open, so the window starts with the HUD line and starts again when the
menu closes; outside the window the hotkey means what it always means (one clock comparison at the top of
`OnHotkey`). A learn in another home starts a new batch.

**Category suggestion** (`[Sorting] iSuggestCategoryAfter`, 3; 0 = never). When that many learned items of
one primary category point at the same container, Dova Stash asks once, in the Prisma question window (`ask`), after
the container has closed and the undo window has passed (never while a menu is open, never during a sort):
send all Books to End Table? **Yes** / **No**. A suggestion never shows on a card or the rail.
- *What is suggested* (`core::SuggestCategory`, from the counts `DisplayHome::learnedCategories` also uses):
  the category with the most learned items that the container does not cover yet with any of its patterns,
  that the player has not declined for it, and that no other non-ignored container binds by its exact id. A
  wider pattern elsewhere does not block it (`books.*` on the bookshelf; the exact `books.skill` on the end
  table wins by specificity, §16), so the question turns a habit into a clean exception. Never for the master
  or an ignored container.
- **Yes** (`core::AcceptSuggestion`): the exact category id is added to the container's `categories`, then
  the learned entries pointing at that container whose item would reach it anyway (its explicit or category
  destination without the entry, the rule the smart Learn applies to one item) are dropped
  (`core::PruneRedundantLearned`). Decided: the entries are cleaned up rather than kept, for the same reason
  the smart Learn keeps learned data minimal: a later re-binding of the category must take effect for those
  items, and hundreds of exact entries hide what the setup really says. Entries whose item cannot be looked up
  (plugin missing) stay. HUD: *Dova Stash: End Table now takes Other books*.
- **No** (`core::DeclineSuggestion`): remembered in the layout as `"declined": {"<container>": ["books.skill"]}`
  (§6.3; optional, only written when there is any; malformed entries kept verbatim in `unparsedDeclined`), so
  the pair is never asked again. Esc counts as No. The manager's container detail lists the declined categories
  with *Ask again* (`core::ClearDeclined`). Remove and Make master drop the container's entry; `Reset home`
  drops the file. Templates never carry `declined` (`ExportAsTemplate` keeps it out of the export; the
  template lint and `esm_dump.py check` warn about it like `learned`).

**Stale entries.** The manager's Learned tab marks entries the planner cannot use: the container is no longer
used (not in the setup, ignored, or the master, with *Forget unused* to drop them in one go,
`Controller::ForgetStaleLearned`) or fails the safety checks right now (not loaded, not built yet: kept;
they work again when it is). A container out of reach from the player's area of a multi-cell home (§6.7) is
not stale.

**Taking items out.** Taking a learned item out of its container is using it, not a correction, so nothing is
forgotten for it (putting it somewhere else by hand updates the entry, §16). A container → player transfer is
read for one thing only: an item a script hands back right after Dova Stash stored it (§8.2). Taken by hand
does not count: through the open ContainerMenu, or through QuickLoot IE's loot menu (`LootMenu` open at the
time of the event, decided in the sink), which has no ContainerMenu.

### 8.7 Restock

"Always carry 10 health potions, 50 steel arrows, 5 lockpicks." A restock target (`keep.restock`, §8.3) says both
halves: Deposit leaves at least that many on the player, and Restock brings the player *up to* that many from the
home's containers. The targets are a list of their own next to the keep list (the user's ask, 2026-12-10: "quotas
should probably be merged with keep rules ... give the whole restock [flow] its own proper option/ui"), so a counted
keep ("keep 10 arrows") never moves anything into the player's pockets. Core:
`KeepRules::RestockGoals` / `RestockRuleFor` and `SortPlanner::Restock` (pure, unit-tested,
`tests/RestockTests.cpp`); the plugin snapshots, plans and moves in one main-thread task (`sort::Run`) with
`ItemMover`, as every operation does.

**Per target.** Each entry of `restock` is one target. An older file's quota with `"restock": true` is one too, and
one without stays a counted keep (§8.3), so nothing starts moving after an update. (Before 2026-12-10 the Prisma page
added quotas with *Restock* off although this section said they started on: the page sent `{category, quota: 1}`
and only the editor set the flag. The separate list ends the question.) Targets in the home's keep block and in the
global defaults (Settings.json) both count, with the same layering as Deposit (the global ones only when the home's
block inherits).

**Where.** Manage home › Home › *Keep on player & restock* has, under Keep and Never, the **Restock** row ("Restock: 50 Arrows,
10 Health potions", each a chip whose number is edited in place; *Add restock target* picks a thing and opens its
count) and the **Doors** marked from their cards. Settings › *Keep on player & restock* has the same rows for every home, then the
switches *Restock after Deposit* and *Restock on leaving* (moved there from Sorting; the search finds them there).

**When.** *Restock* on the home card (always listed; with no restock target in force it is muted, says so, and opens
Manage home › Home › Keep on player & restock at the Restock row instead) and the Restock quick key (which then opens the keep rules
too). And after every Deposit, in the same pass, when `[Sorting] bRestockAfterDeposit` is on (the default; Settings ›
Keep on player & restock has it): it only acts on restock targets, so it moves nothing for anyone who did not set one. Not on entering
a home: moving items into the player's pockets without a key press is too surprising (Storehouse does it; an
option could come later).

**On leaving** (`[Sorting] bRestockOnLeave`, on by default, Settings › Keep on player & restock *Restock on leaving*; the user's ask,
2026-12-08). Leaving is when the targets are wanted, and like Restock after Deposit it only acts on restock targets, so
it is on by default. Leaving is the player's cell changing from a cell of the home (any of its cells, §6.7)
to one that is not: walking between the hall, the cellar and the grounds of one home is not leaving. Only after a real
visit (a loaded cell of the home; a coc or fast travel that passes through a cell before it loads is none, and a game
load forgets the visit): `core::DepartureWatch` (pure, `tests/DepartureTests.cpp`). Two moments, the first one doing
the work:
- **The load door, before the move.** `TESActivateEvent` with the player taking a door that has a teleport: the task
  queued from it runs while the player is still in the home's cell, so it is the quick key's Restock (`sort::Run`)
  with every container in reach. Only when the linked door stands outside the home (`core::JudgeDoorExit`: an
  interior the home does not list, or an exterior while every exterior cell of the home is placed; an exterior cell
  not yet seen this session leaves it undecided and the door does nothing), the door is not locked, and the player is
  still in that cell when the task runs.
- **The cell change, after the move** (`Controller::CheckDeparture` from the actor-cell, cell-loaded and load-game
  triggers): everything else, such as walking off a home's grounds, coc or a script. The registry keeps the home just
  left (`HomeRegistry::Departed`), and `sort::RestockLeft` restocks from what can still be reached from outside, by
  the multi-cell rules (`home::CheckHomeContainer`, §6.7): containers in a cell of the home that is still loaded (the
  grounds the player walked off) and persistent references. A non-persistent container of an interior just left is
  never touched: its cell is detached and is dropped from memory with whatever changed in it (skipped, debug). After a
  door this usually finds the targets met and does nothing.
Silent unless something moves: no restock target in force, nothing to take, or the setting off. Then one HUD line,
*Dova Stash: restocked 3 items*. Log: debug lines for the decision (`Leaving Breezehome through ...: Restock on
leaving`, `Left Breezehome: ...`, `Door ... in Breezehome may stay in the home: no restock at the door`), the info
lines of the Restock itself (`Restock on leaving Breezehome (...): 2 containers still in reach`).

**Marked doors** (the user's ask, 2026-12-10: "mark a door when activated to auto-trigger a restock. use case: player
exits home, but gets restocked beforehand"). The rule above skips a door it cannot place (a door to the home's own
grounds before they have loaded this session *may stay in the home*) and doors between parts of a home. A door can be
marked instead: the hotkey at a door of a set-up home opens its card (PRISMA-UI §4.1), whose *Restock* dropdown reads
**Automatic** (the rule above, the default), **When used** or **Never**. Three states, so one dropdown: a switch could
not tell *never* from *as Restock on leaving says*. A plain door (no teleport), where Automatic does nothing either,
offers Never only while it is set. Saved in the setup's `doors` (§6.3) with the door's name as its label; Automatic
takes the entry off. The decision is `core::DecideDoorRestock` (`Doors.h`, `tests/DoorTests.cpp`), in the same
activate-event task as the rule above (`Controller::OnDoorActivated`, queued for any door the player takes):
- a locked door: never (the player is not going through yet);
- **When used**: the quick key's Restock (`sort::Run`) right then, before the door moves the player, with every
  container of the home in reach, whatever the door leads to (out, another cell of the home, grounds not placed yet,
  nowhere: a cellar door inside one cell) and whether `bRestockOnLeave` is on or off;
- **Never**: nothing at the door;
- unmarked: the rule above (a load door it can tell leads out, the setting on, a real visit).

After a marked load door the cell change it makes does not restock again (`core::RestockAfterDoor`): When used did it
with everything in reach, and Never wants none. A plain door fires on every activation, opening and closing: a Restock
that finds the targets met moves nothing and says nothing. Feedback as above: one HUD line only when something moved;
debug `Door ... in Breezehome is marked Restock when used: Restock`, `Door ... is marked Never: no restock at the
door`, `Left Breezehome through a door marked never: no restock after the move`, and `Door ... (Whiterun) in
Breezehome: marked always` when it is marked. The manager's Home tab lists the marked doors, each with the same
dropdown, in a **Doors** section of *Keep on player & restock* under Restock, shown only when there is one.

**How many.** Per target: N minus what the player carries of it, counted exactly as Deposit counts
against the target (stacks kept whole by `always` or the hard rules that match the rule's selectors, plus the
stacks the rule claims). Never more than N. So a Deposit right after a Restock moves nothing back, and Restock
after Deposit only takes what Deposit could not have left (it never takes back what was just deposited).
Storage running short takes what there is; the debug log says so.

**Which stored stacks belong to a target.** The first counted entry or target that matches the stack (the home's,
then the global ones; within each, targets first, then counted entries, file order), as Deposit would claim it on the
player. If that is a counted keep, the stack is not restocked by a later target either (a home's "keep 5 health
potions" is not overridden by a global potions target). A `never` rule of that layer or an earlier
one that matches the stack blocks it (unless an `always` rule of the same layer matches too, as in Deposit);
`always` does not block (it only protects what you carry: the default `always` lockpicks plus a lockpick restock
target of 5 tops you up to 5). Never taken: quest, non-playable and nameless items, items that come back
when stored, and anything outside the managed, available containers: the master and the non-ignored
containers of the layout, with the same reachability rules as Retrieve in a multi-cell home (§6.7); ignored
containers, containers outside the layout and displays are never touched. Stolen, tempered or renamed copies
in storage are the player's own: they may come, with their extra data (§8.2).

**Picking order** (deterministic): the most valuable copies first (unit value; the same order Deposit keeps
copies in, so what you carry is the best of its kind and a later Deposit agrees with it), plain copies before
customized ones (tempered, renamed, enchanted by the player, poisoned), then the stack in the container the
item belongs in (its destination, §7) before other containers, then container order (master, then the
layout's containers in file order), then form, the larger stack, stack id. A stack may be taken in part.

**After Deposit with displays.** Deposit plans what goes on display first (§8.4); stored copies the display
plan takes are left out of the restock, and the restock moves run after the deposit's (different stacks:
stored ones, never the player's).

**Feedback.** One HUD line: *Dova Stash: restocked 10 items*; after a Deposit it is appended: *Dova Stash:
deposited 12 items into 3 containers, restocked 10*. Nothing to do: *Dova Stash: nothing to restock*; no
restock target: the card's Restock and the quick key both open the manager at the keep rules' Restock section, its add
control focused, and the quick key says *Dova Stash: no restock targets here; set one up in Keep on player & restock*. Log: one info line per run, and at
debug one line per target (`Restock: restock alchemy.potions magicalchrestorehealth 10 (layout): carried 3,
taking 7`) and one per stack taken.

### 8.8 The sell chest

A container the player marks as the **sell chest** turns what lands in it into gold, like the sell piles and
autosale chests of other home mods (Player houses overhaul's merchant chest, Handy Crafting, I.M.P.S. Autosale
Chests). It is the only feature that destroys items, so it is opt-in at every step: nothing is ever sold from any
other container, and nothing is sold before a trigger the player chose. Core: `core/Sell.h` (unit-tested:
`tests/SellTests.cpp`); plugin: `sort::selling` (`Sort/SellChest.*`) and `Controller::SetSellChest` / `SellNow` /
`SellConfirmed` / `BuyBack`.

**The role.** `"sell": true` on a container entry (§6.3; `ContainerBinding::sell`, `Layout::IsSellChest`). Set from
the container card's role (**Sell**, asking first what it means; another role turns it off), the manager's
container detail (the same control), a template, or the editor (*Sell chest* checkbox under the container's role). Inert on the master or an area master (a warning
when a file says so: *cells[i].master: an area master can't be the sell chest*) and on an ignored container; *Make master* and *Remove* drop it with the entry. A home may have
several; *Sell* from the home card or the manager covers all of them, from a sell chest's own card only that
one. Marking a container that has no categories, fixed items or learned items yet also binds the junk category
`misc.clutter` when the category set has it (HUD: *Dova Stash: Crate is now the sell chest (Clutter)*); no new
taxonomy. Names in game: *sell chest*; the activate prompt (*Crate (Sell: Clutter)*), the Browse list and
QuickLoot's info bar text say *Sell: ...*; the cards and the manager's rail read *Sell chest*.

**What reaches it.** The category engine, as for any container: its categories, fixed items, and learned items
(a copy put there by hand sends every later copy of that same item, not other items of its family: variants of
the same base, §8.6). Deposit and
Sort all route to it. When a storage container binds the same category with an equally specific pattern (many
shipped templates bind `misc.clutter` somewhere; the others leave it to the master), the sell chest wins the tie (`SortPlanner::ResolveDestination`):
otherwise the junk category it gets on creation would never reach it. Gold never goes there, and is never learned there (§8.1a). It is a **target only**: Sort all never empties it (`SortPlanner::IsSortSource`; it takes out only gold and what the chest would not take itself, §8.1a), Retrieve,
the Retrieve counts, display filling and the workbench never take from it (`SortPlanner::Retrieve`,
`SortEngine`'s `SnapshotManaged`, `crafting::SnapshotStored`). What the player put there stays until it is sold
or taken out by hand. The category question after a few learns (§8.6) is never asked for it: a *Yes* there would
sell a whole category.

**Triggers.**
- **Sell now** (the default and only trigger out of the box): the sell chest's card (*Sell 14 items*, shown when
  there is something to sell), the home card (every sell chest of the home), the manager's Home tab › Selling, and
  the Sell quick key (§11.1, every sell chest). They ask first, in the question window: *Sell 14 items for 862 gold?* with the items that bring the most gold (*Iron
  Dagger x5, Silver Goblet x2 +6 more*) and what stays (*3 stay: 2 stolen, 1 quest item*), and the buttons
  **Sell**, **Look inside** and **Cancel** (focus on Cancel).
  *Look inside* opens a sell chest that has something to sell (named, *Look inside Junk Barrel*, when there are
  several; the next one each time) and asks again, with the total worked out anew, when the player closes it;
  opening another container drops the question. *Sell* plans the sale again. Each source chest must still offer
  the same forms in the same quantities at the same unit prices, with the same total gold. Regrouping identical
  plain copies within a chest is harmless. Any mismatch stops the sale with *the sell chest changed; sell again*. *Cancel* goes back to
  the card it came from. `[Selling] bConfirmSell = false` (Settings › Selling › *Ask before selling*) skips the
  question: Sell sells at once, and the last sale can still be bought back.
  Waits for an open container menu to close.
- **Timed selling** (`[Selling] iAutoSellHours`, 0 = off by default, up to 168): what has been in a sell chest for
  that many game hours is sold by itself when the player comes home (`OnCellMaybeChanged`), closes a container in
  the home, or stops sleeping or waiting there (`TESSleepStopEvent`, `TESWaitStopEvent`). There is no co-save, so
  arrival times are not known: per chest, Dova Stash keeps in memory the sellable copies per item it first saw and
  when (game days), keeps the smaller count at each later look (taken out = gone; arrived since = not counted),
  and once the period has passed sells the copies still there (`core::sell::StepAging`). An item is therefore
  never sold sooner than the period after Dova Stash first saw it; after loading a game the period starts again.
  Never while a container menu is open. Making a container the sell chest says when timed selling is on.

**Never sold** (`core::sell::Judge`; they stay in the chest and the confirmation counts them): quest items,
non-playable and nameless items, items that come back when stored (§8.2), worn or favorited copies, gold itself (never counted or priced either; Sort all takes it out, §8.1a),
forms without a load-order identity (potions and poisons the player made), customized copies (tempered, enchanted
by the player, renamed, poisoned), soul-trapped gems and copies with any extra data besides a count or a unique id,
stolen copies (any owner), anything an `always` keep rule protects (`KeepRules::AlwaysKeeps`, the layers decide as
for Deposit: by default gold, lockpicks and torches; counted keeps and restock targets say how many to carry, not what
may be sold, so they do not protect), and items worth nothing. Only plain copies are sold, so a buy-back gives back exactly what went.

**Price** (`core::sell::UnitPrice`), the vanilla barter formula without a merchant:
`factor = fBarterMax - (fBarterMax - fBarterMin) × clamp(Speech, 0, 100) / 100` (3.3 at Speech 0, 2.0 at 100
with vanilla GMSTs), `mult = min(fBarterSellMax, perks × (1 + FortifyBarter / 100) / factor) × iSellPricePercent / 100`,
`price = floor(value × mult)`, at least 1 for an item worth anything. `value` is the game's own value of one item
(`InventoryEntryData::GetValue`: base value plus a base enchantment); `perks` is what the player's *Mod Sell
Prices* perk entries make of 1.0 for that item (`BGSEntryPoint::HandleEntryPoint`, with the player standing in for
the merchant, so a perk that needs a merchant of the other sex never applies); Fortify Barter is the
`SpeechcraftModifier` actor value. The GMSTs are read from the game (`fBarterSellMax` caps at the item's value when
absent or above 1; the values are logged once at info). `[Selling] iSellPricePercent` (100, 10-200) is the
player's own adjustment. Non-finite or out-of-range inputs fall back to vanilla.

**Selling** (main thread): the chest is snapshotted (`ItemAdapter`), planned (`core::sell::PlanSale`), and each
planned stack is checked against the live inventory (the same extra-data list, enough copies, not protected)
before `RemoveItem(..., kRemove, extraList, nullptr)` removes it; what really went is measured (counts before and
after). The gold for what went goes to the **player** (`AddObjectToContainer`; gold in the chest would be one more
thing to fetch and could itself be swept by Deposit rules), under `ItemMover::SuppressScope` so nothing is learned
or taken for a returning item. HUD: *Dova Stash: sold 14 items for 862 gold*. Log: one info line per stack (*Sell
chest: sold Iron Dagger [Skyrim.esm|0x0001397E] x5 for 40 gold (8 each) from Crate [...]*) and a summary.

**Sale log and buy-back.** The manager's Home tab › Selling › *Sales history* lists the session's sales, newest first (the last 20: game
time, chests, items, gold, *(timed)*, *(bought back)*; each opens to its items). The last sale of the session can
be **bought back** once, for the same gold, while the player is in that home and every chest it came from can be
used: *Buy back* on the sell chest's and the home card and in the manager, after a
confirmation. It takes the gold (the player must have it: *buying back takes 862 gold*) and puts the same items
back into the chests they came from (`AddObjectToContainer`; plain copies, so nothing is lost by recreating them).
Loading a game or starting a new one forgets the log, the buy-back and what timed selling saw.

**Templates.** A template may name a sell chest; applying or switching to a template takes the sell chest from
the template, like the master and the categories (`core::ApplyTemplate` drops the player's own `sell` flags, since
the template's categories could otherwise send other items to a container that sells). For a container that becomes
the sell chest and was not one before, the player's learned items, explicit forms and declined suggestions for it
are not carried over either: Deposit would sell those items. An area master marked `sell` is never sold from,
so it does not count as a new sell chest: the player's items bound to it are kept. The shipped templates have none. `ExportAsTemplate` keeps it. `esm_dump.py check` knows the key.

## 9. Home eligibility & safety

A cell can host a Dova Stash layout when **all** of the following hold:

- It is not a home that sorts and displays items itself (`game::SortsItself`, the list in §9.1: Clockwork,
  Legacy of the Dragonborn, ...). Dova Stash leaves those homes alone entirely, so the two systems never move
  the same items. The rejection says *&lt;plugin&gt; sorts items itself*.
- It is an interior cell, or an exterior cell that is player-owned.
- It is player-owned (`TESObjectCELL::GetOwner()` is the player or the player faction), **or** unowned, **or**
  the cell's **own** location has the `LocTypePlayerHouse` keyword. That keyword covers most vanilla, CC,
  and modded homes. Parent locations are not consulted: a mod tagging a whole town or hold must not open
  every cell below it. A player house still owned by its faction (Severin Manor before it is bought) is
  accepted; binding a container there logs a warning, *&lt;container&gt; is in a player house still owned by
  &lt;owner&gt;*. A rejection names the owner by name, else its editor ID (with powerofthree's Tweaks), else
  *a faction* / *someone*, never by form ID.

The other cells of a home that spans several cells (§6.7) only need to be nobody else's (unowned, the
player's, or a player house), exterior cells included: the layout lists each of them on purpose.

Per-container checks when binding (in a multi-cell home, against the container's own cell; containers in
another cell that is not loaded also need a persistent reference, §6.7):

- Reject containers whose base `TESObjectCONT` has the **`kRespawn`** flag, unless the cell's encounter zone
  is flagged *never resets*. Being a player house is not enough. Rejected containers show a clear
  warning. The Dova Stash Editor applies the same rule (`home::PlacedRef::respawns = respawnFlag &&
  !cell.neverResets`), so drafts and counts match the game. Respawning containers are the #1 way to lose items in Skyrim.
- Reject owned containers whose owner is not the player.
- Skip disabled references (for example, unbuilt Hearthfire furniture). They become valid automatically
  once built. A disabled container is refused as *not built yet* (log: *container is disabled (not built yet?)*)
  unless xEdit undeleted it: then the reason is *disabled* (log: *container is disabled (deleted reference)*).
  Hearthfire furniture has no enable parent: it starts disabled and its build script enables it. (Display *Use*
  for a mannequin still requires an enable parent.) Deposit logs them at debug, not as a warning each time; *Use template* lists each one once at
  warning (*Template container … unavailable: container is disabled (not built yet?)*). A display entry from
  another area is not judged (debug) until it is loaded in the player's cell.
- A remodel can disable furniture that was once in use. The manager shows *Previously available* for a
  managed container this character could use before it became disabled or went missing. Observations come
  from successful checks on entry, during setup, when sorting and when building the manager snapshot.
  A reference absent from memory only counts as missing in its last known, attached area or when its
  plugin or form ID no longer resolves. A remote container waiting for its area retains its ordinary reason.
  A disabled furnishing with no history still says *not built yet*. See [Hearthfire storage](HEARTHFIRE.md)
  for changes to the Small House, wings and children's rooms. The setup follows
  the placed reference. If it returns, its assignments work again. A replacement with a new reference needs its
  own assignments. An enabled chest hidden behind a wall can still pass these checks. Before remodeling, use
  *Remove from setup* → *Empty to master* and check for leftovers. Empty the master by hand before changing it.
  If the container has already been disabled, check for *Recover contents* before removing its assignment.
- *Recover contents* is a manual withdrawal to the player's inventory. The manager offers it for a
  disabled, managed container (including the master) with movable items. The character must have seen
  it usable in the same area. The reference must still exist in the player's attached cell, pass the
  ownership, respawn and self-sorting checks and have an active assignment. Ignored, deleted, marked for
  deletion and xEdit-undeleted references are excluded. No container is enabled or opened for recovery.
  While items can be recovered, the home card offers a shortcut for each affected container. Its name
  and item count lead to *Recover contents* in the manager. The count replaces *Previously available*
  in the list until no eligible items remain. Following the shortcut moves no items.
  The question shows the item count and defaults to Cancel. On confirmation, the plugin rechecks eligibility
  and the count. It subtracts base stock and skips protected, unplayable and inconsistent stacks. ItemMover
  validates each stack and checks the source and destination counts. Both successful and partial transfers
  keep the layout and learned destinations intact. Skyrim may already have moved everything.
- Reject containers another mod sorts itself or empties (a §9.1 entry's `containers`): *&lt;plugin&gt; sorts this
  container itself*, or the entry's `reason` (Legacy of the Dragonborn's Museum Shipments crate: *ships its contents
  to the museum*). Like any container that fails these checks, a bound one stays in the layout and is
  simply not used while that mod is loaded.

Templates bypass none of these checks. A template binding to a now-respawning container (because of a
mod conflict) is disabled with a warning.

A refusal has a short form for the HUD and the manager and a long one for the log (`game::Verdict`, `LogReason`):
*can't use Barrel (respawns, items would be lost)*, *owned by X*, *belongs to X*, *not in this home's cell*,
*only reachable in X*, and the manager's *not built yet*; the log says *this container restocks itself
when the area resets (items would be lost)*, *container is disabled (not built yet?)* and so on.

### 9.1 Other home mods: homes that sort themselves, rebuilt homes

**Homes that sort themselves.** Some home mods sort, display or craft from storage with their own scripts.
Two systems moving the same items undo each other (their sorting chest pushes items out, our Sort all pulls
them back), so Dova Stash leaves those homes alone. The list is data, not code: every `*.json` directly in
`SelfSorting/` is read at `kDataLoaded`, in file-name order like `Categories/` (`core::LoadSelfSortingDirectory`),
so a patch or a player adds a home by dropping a file next to `00_Default.json`, without a new DLL. Only the
entries whose plugin is loaded apply (`core::SelfSortingHomes`); the log lists them at startup.

```jsonc
{
  "$schema": "dovastash-selfsorting-1",
  "note": "...",                                          // optional, for people reading the file
  "homes": [
    {"plugin": "Clockwork.esp", "name": "Clockwork", "note": "..."},                    // every cell of the plugin
    {"plugin": "LSESD_TundraHomestead.esp",                                              // these cells, whoever owns them
     "cells": ["ccEEJSSE001-Hstead.esm|0x0000087F", "ccEEJSSE001-Hstead.esm|0x00000B06"]},
    {"plugin": "Carpenter Chests.esp", "containers": ["HearthFires.esm|0x00003055"]},    // only these containers
    {"plugin": "LegacyoftheDragonborn.esm", "containers": ["LegacyoftheDragonborn.esm|0x001772A7"],
     "reason": "ships its contents to the museum"}                                        // the refusal's text
  ]
}
```

- `plugin` (required): the entry applies while this plugin is loaded.
- Neither `cells` nor `containers`: every cell that comes from `plugin` itself is left alone (§9's first rule).
- `cells`: those cells are left alone, from whichever plugin. A patch that turns a Creation Club home into
  Legacy of the Dragonborn storage does not own the cell, so the check is "this plugin is loaded → these cells".
- `containers`: those containers are never used (§9's container rule) and the home stays usable. An entry is a
  reference, or a base container: then every reference of it (Carpenter Storage Chests sorts the Hearthfire
  building-supply chests, `BYOHHouseCraftingChest`). With `cells` as well, both apply.
- `reason` (optional): the short refusal for what the entry leaves alone, on the HUD and the panel (the log adds
  the entry's name), when *&lt;plugin&gt; sorts items itself* / *sorts this container itself* says the wrong thing.
- `name`, `note`: for the log and for people reading the file (the shipped entries say how the plugin name was
  verified). Several entries may name the same plugin: a whole-plugin entry and a `containers` entry both apply.
- A malformed entry is an error and skipped (a narrowed entry whose references are all bad never widens to the
  whole plugin); errors show in the log and under Settings › Troubleshooting › *Problems*. If no list loads at
  all, Clockwork and Legacy of the Dragonborn are still left alone, Legacy's containers below included (built in,
  `core::BuiltInSelfSorting`, with a warning; a unit test keeps it a subset of the shipped list).
- `esm_dump.py check` checks `cells` and `containers` against the load order when the plugin is loaded: a cell, and a
  base container or a placed reference of one.

The shipped list (`SelfSorting/00_Default.json`): Clockwork, Legacy of the Dragonborn, Mirele Bismath Reborn,
LUFTSHIP K747 (`DA_Skyship.esp`), Skyfall Estate, Riverside Lodge (plugin names checked in an MO2 install),
The Hoarder's Chest - Rebuilt, The Dovah Den (four plugin variants), Tundra Homestead - LotD Storage (the Tundra
Homestead cells), Player houses overhaul (`PlayerHouse.esp`: the five city homes) and Carpenter Storage Chests
for Hearthfire (the building-supply chests only) (names from the mods' Nexus file lists or pages). There is no
opt-in: a player who wants Dova Stash in such a home removes the entry.

**Legacy of the Dragonborn's containers in other homes.** Besides its own cells, two `containers` entries keep
Legacy's containers that take their contents away out of every home, by base container (so every reference counts,
the player's, LotD's and a patch's):

- *ships its contents to the museum*: Museum Shipments (`DBMMuseumShipmentsCrateOutgoing`,
  `LegacyoftheDragonborn.esm|0x001772A7`) and the Artificer's Dwarven Spider (`DBMArtificerSpiderCrate`, `0x000EFC72`).
  `DBM_MuseumShipmentsScript` moves everything in one to the museum five game hours after the first item goes in.
  Dropping the *Museum Shipment Crate* item (MISC `0x000A8B56`, `DBM_MuseumCratePlacementScript`) does not create a
  temporary (0xFF) reference: it moves one of five persistent crates LotD keeps in `DBMQA` (`ShipmentCrate001`-`005`,
  listed in `DBM_PlaceableShipmentCratesList`) next to the player, so it stands in a Dova Stash home's cell as a LotD
  reference of that base. Sneak-activating it hands its contents to the player and turns it back into the item. LotD
  also places such crates in towns, inns and field stations.
- *Legacy of the Dragonborn takes its contents*: Display Drop-off (`DBM_AutoSortDropOff`, `0x0007EEFD`: activated,
  it fills the museum's displays from it), Sorting Container (`DBM_SortContainer`, `0x00241099`: sorts into the
  Safehouse storage) and Sell Storage (`DBM_SellStorage`, `0x0011CC99`: the Safehouse sell pile, sold over time). In
  the museum they stand in LotD's own cells; storage patches (Legacy Storage Extension Util, Tundra Homestead - LotD
  Storage) put such objects in other homes.

Refused by the container check, such a container is never bound by the hotkey (*Dova Stash: can't use Museum
Shipments (ships its contents to the museum)*) or a template, never learned (putting an item in by hand teaches
nothing), and never used by Sort all, Deposit, Retrieve, Restock, crafting from storage or the sell chest; the panel
shows a bound one as unavailable with the reason. LotD's plain storage (chests, crates, cabinets in the Safehouse)
and its incoming shipments crate stay in LotD's cells, which the whole-plugin entry already covers. The *Museum Shipment
Crate* item itself is an ordinary misc item to Deposit: it goes to the container that takes it and comes back with
Retrieve; keep it on you with a keep rule (`"LegacyoftheDragonborn.esm|0x000A8B56"` in `keep.always`, §8.3).

**Rebuilt homes.** A mod that rebuilds a home (Wynter's Breezehome Redux, Player houses overhaul) takes out or
replaces the references a template for that home names. Two guards keep a template from being enabled there:

- `conflicts` in the template (§6.2, §6.3): it is not offered at all while one of those plugins is loaded. The
  shipped Breezehome lists `WynterBreezehomeRedux.esp` (its auto-sort strongroom is an optional install, so the
  home is not on the list above) and the five city homes `PlayerHouse.esp`.
- The auto-enable guard, for the mods nobody listed: before a template is enabled on its own (the first visit
  with `bAutoEnableTemplates`), the plugin looks up every reference it names (master, containers, ignored ones
  included, displays: `core::TemplateFitRefs`) in the attached cell (`home::CheckTemplateFit`) and core judges
  the share that is there (`core::JudgeTemplateFit`). Deleted, or taken out by xEdit's *undelete and disable*
  (enable parent the player, opposite; or moved below z -29000) counts as **disabled**; not found, a container
  entry that is no container any more, or found in a cell the template does not name counts as **missing**;
  disabled any other way counts as there, **not built yet** (Hearthfire furniture and cellars start disabled
  until built; the build script enables them); a reference in another of the template's cells that is not
  loaded is not counted. Under **60%** there (`kTemplateFitPercent`), the template is offered instead: the
  first-visit notice says *"&lt;name&gt; setup may not fit (press [Hotkey])"*, the setup card asks *May not fit this home* first, and the counts are logged once per session (info when it does
  not fit, debug when it does). The player can still use it from the setup card. The guard waits for the cell
  to be attached (an interior cell comes back with `TESCellFullyLoadedEvent`). Nothing is moved or deleted
  either way. The shipped templates are all 100% there in an unmodded game.

---

## 10. UI

> Prisma UI only (the user's decision of 2026-12-08): every menu is one Prisma UI page, VR included, specified in
> `docs/PRISMA-UI.md`. The UIExtensions lists and text box, the SKSE Menu Framework panel (*This home*, *Displays*,
> *Settings*, *About*) and its vendored header, the native message-box menus, and the `[UI] iMode` (*Style*) and
> `bCenterMenus` settings are retired; their specs are in git history (before 2026-12-08).

### 10.1 The menus

`ui::PrismaStashUI` (`UI/Prisma/PrismaStashUI.h`) is what the Controller opens: the hotkey's card for what it found
(container, home, setup, display, mannequin, area, part of a template, setup recovery), the manager on a tab (the
long press and the letter chords, §11.1), Settings outside a home, toasts (`Notify`) and questions. The Controller
decides which; the page's actions come back through the Controller, which re-validates the cell and the refs. The
models (`PanelModel`'s `HomeSnapshot`, `DisplaysModel`, `ArmorSetsModel`, `UI/Panel/`) are plain data built on the
main thread, which the page receives as JSON (`docs/PRISMA-UI.md` §3).

**Without Prisma UI.** `PrismaStashUI::Init` (at `kDataLoaded`) logs an error when Prisma UI is not installed or the
view cannot be made, and the plugin shows *Dova Stash needs Prisma UI* (`ui::kNeedsPrismaUI`) when a game loads and
on a hotkey tap; no card opens. Notices go to the HUD and the few questions to native message boxes. Quick keys,
auto-sorting, Distribute, learning, QuickLoot IE (§10.3) and the world icons keep working.

### 10.1a Live settings

The manager's Settings tab (`docs/PRISMA-UI.md` §4.2; the hotkey outside a home opens it) edits every INI key in place:
hotkeys by pressing them (key capture in the page, §11 *Binding*), switches, steppers, dropdowns and log level, then
the default keep rules, and *Reset settings* (keeps the hotkeys). `Controller::ApplySettings` validates, applies and
writes `DovaStash.ini` (SimpleIni, comments kept) on the main thread. Every consumer reads its setting when it needs
it, so nothing needs a restart.

### 10.1b The game keeps running

Dova Stash's menus do not pause the game by default (the user's ask, 2026-12-10): `[UI] bPauseGame = false`,
Settings › Menus › **Pause the game**. Every surface (the hotkey's cards, the manager, the spotlight, a question asked
with the page closed) is the one Prisma UI view, and `prisma::Host` takes the input with Prisma UI's
`Focus(view, pauseGame)` (`Host::TakeFocus`), the switch read at each open; switched with the page open, the next guard
tick takes the focus again the new way. Paused or not, the focus is Prisma UI's focus menu: the page takes the keys and
the cursor (no walking, mouse look, attacking or Favorites while a card, the manager or the spotlight is open), the
hotkey, quick keys and the world icons stand down while it is open (`Host::IsOpen`, §11.1), and a learning suggestion
waits for it to close.

With the world running, `Host::Guard` (every 250 ms while the page is open, on the main thread) closes the page as Esc
does (a question counts as not answered: its last, safe button) when, since the card opened:
- combat starts (a card opened in combat stays until the next fight);
- the player dies or changes cell (a script's move, a door), or a load screen, a dialogue or a script's message box
  opens over it;
- the card's target (`ctx.ref`: the container, display, mannequin or door) unloads, is disabled or deleted.

Loading a game closes it too (kPreLoadGame). Actions are unchanged: every page message runs as a task on the main
thread and the Controller re-validates the cell and the refs (§10.1), so Deposit and Sort still check the live
inventories item by item.

### 10.2 Container highlight (planned, not implemented)

A hotkey press with no crosshair target applies a timed `ApplyEffectShader` to managed containers in the
cell, using distinct shaders for the master, bound, and ignored containers. The shaders reuse vanilla
`EFSH` forms (no ESP).

### 10.3 Inheriting the player's UI stack (v0.2)

Principle 6 in practice. The menus are our Prisma UI page, which takes the skin's colours and font (PRISMA-UI
§3.3). Everything else the player touches in-world goes through Scaleform UI they already own.

| Surface | Drawn by | Picks up from the player's setup | Fallback |
|---|---|---|---|
| Container name/role ("Chest (Weapons)") | Vanilla HUD activate prompt. We hook `TESObjectCONT`'s `GetActivateText` (vtable), so nothing is written to the save | HUD skin, fonts; an interaction-icon mod's own lines around the name (Oblivion Interaction Icons) stay as it wrote them | Always available (VR included) |
| Container contents summary, where the selected item goes, hotkey button | **QuickLoot IE** API: `PopulateInfoBar` (V20), `ModifyButtonBar` (V21; legacy `PopulateButtonBar` on V20). Plain text only | Whatever QuickLoot skin is installed, the game's button art | Activate prompt plus K hotkey |
| Learning next to QuickLoot IE | Nothing to learn from a loot menu (it only takes). What it takes is a hand retrieval, not a script handing an item back: the container-changed sink checks `LootMenu` (§8.6) | — | Vanilla sink only |
| Retrieving items | **The real `ContainerMenu`** of the bound container, opened by us. We never draw our own item lists | SkyUI 6 lists, I4/I5 item icons, sorting and search | Same (vanilla menu) |
| Menus: cards, the manager, questions, toasts | **Prisma UI**, our page (`docs/PRISMA-UI.md`) | The skin's colours and font (PRISMA-UI §3.3); the player's SkyUI icon SWFs, converted to SVG | None: without Prisma UI, *Dova Stash needs Prisma UI* (§10.1) |
| Feedback | Toasts on the Prisma page, each led by the icon of the verb it reports (dimmed when nothing was done, the warning mark when it failed; PRISMA-UI §4.3); `RE::DebugNotification` without Prisma UI, plain text. No sounds: moves are silent (§8.2) | The skin's colours and font on the page; HUD skin without it | — |
| Floating container icons (off by default) | Empty clips on the vanilla HUD movie: `loadMovie` the player's icon SWF, `gotoAndStop` the label. No art of ours but the master's logo and a marked display's kind icon (§1 principle 6) | The player's SkyUI category/item icon SWFs (and packs replacing them) | Off on VR (activate prompt covers it) |
| Text | `Interface/Translations/DovaStash_<LANG>.txt` (`$DOVA_*` keys) | Game language, translations | English |

**Skin-agnostic contracts.** Dova Stash targets the *mod's* interface, never a particular skin:
- QuickLoot IE: only its public MIT API header.
- No colours, fonts, sizes, HTML or skin-specific features in any text we hand to the activate prompt or
  QuickLoot: plain text only, no font tags and no icon-font glyphs.

**Activate prompt** (`hooks::InstallActivatePrompt`, `ui::RoleSummary`). On the line that holds the container's
name, the prompt says what the container takes, in plain text: *Chest (Weapons, Armor +2)*, *Crate (Sell: Clutter)*,
*End Table (Books, learned)*, *Chest (Master)*. `[Integrations] bActivatePrompt` false leaves the container's own name.
An interaction-icon mod (Oblivion Interaction Icons) writes its own lines around the name, its verb glyph above and
*Empty* below; they stay exactly as it wrote them, and Dova Stash adds no glyph of its own: OII's icons alone (category
glyphs from its `$Iconographia` font were tried and dropped, 2026-12-11; an older INI's `iPromptIcons` is ignored and
removed on the next save). QuickLoot IE's title is the container's own name (not the activate text), so
nothing changes there; its corner already shows the category icons (`bQuickLootIcons`).

**Wording.** Players never need the word *layout*: in-game text (HUD lines, the cards and the manager,
INI comments) says *setup* ("Breezehome is set up", "Custom setup (not from a template)",
"this home's setup file is broken (see DovaStash.log)", "Your setup is backed up"), and explicit `forms`
are *fixed item bindings*. *Layout* stays in code, the JSON schema (`dovastash-layout-1`), file and
folder names (`Layouts/`), the log, and the documentation for template authors. Every HUD hint at the log
reads *(see DovaStash.log)*. Owners are named, never shown as a form ID (§9).

**Browse and *Open &lt;container&gt;*** (`Controller::Browse`). A container menu that just closed is let settle
first, up to 3 s (no container menu, the game not paused, activate controls on, 500 ms after the close and the
chest lid finished closing). When the same animated container is requested within 3 s of its close, Browse
allows a second of simulation time within that limit, uses the console's `activate player` once and watches
for the menu for up to 11 s without another activation. For other opens, Browse watches for the lid opening
throughout the first 3 s of activation. Once the lid starts
opening, Browse allows another 8 s for its menu to appear without a second activation. Otherwise
Browse tries the console's `activate player` once and waits 8 s. Only then does the HUD say
*Dova Stash: &lt;name&gt; did not open*.

**The hotkey at nothing** first looks for a display in view within reach (`game::DisplayInView`, for the unnamed
mannequins the crosshair does not report) and opens its card; AutoTest's *aim at nothing* turns this off.

**Container icons are stable.** The icon says what a container is *for*, so it comes from the layout
and never from its current contents (contents-based icons flipped with every deposit, per in-game
feedback).
- Master: the Dova Stash logo (`icons::MasterIcon`, an image loaded as is, no frame label) wherever a container icon
  shows: over it in the world, on the manager's rail, in QuickLoot's corner (the word "Master" there only with
  `bQuickLootIcons` off).
- Sell chest: SkyUI's "All" category icon with the gold icon as its badge, whatever it routes. **Composed icons**
  (the user's idea, 2026-12-08): an icon may carry a *badge*: a second icon drawn at half size in its bottom-right corner, both
  taken from the player's own stack, so whatever icon set they mix, the result matches it. The first use is the sell
  chest: the "All" icon with the gold icon as its badge. The gold icon is the item icon SWF's `misc_gold` frame in SkyUI's gold colour
  (`icons::SellIcon`; the plugin loads no I4 rules, so an I4 rule for `Gold001` does not change it).
  - `core::IconRef` gains `badgeSource` / `badgeLabel` / `badgeColor`; empty means no badge.
  - The overlay and QuickLoot's icon row place a sibling clip (`b0`..`b4`, above the icons) at 50 % scale on the
    icon's bottom-right, loaded from the badge's SWF; a badge that does not load is left off (logged).
  - The Prisma page gets one SVG with the badge nested at (50 %, 50 %, 50 %) (`core::ComposeBadgeSvg`).
  - Either half missing: the icon shows without it.
- Bound: the first bound pattern's category icon ("*" gives "All").
- Learned-only: the icon of the category most of its learned items belong to.
- Ignored or unmanaged: no icon.

**Where the icons come from.** Every category has an optional `icon` field (§7.1): a SkyUI icon label,
or `{label, source, color}`, falling back to the nearest ancestor category that has one. Labels that
name SkyUI's stock icon SWFs are pointed at the SWFs the player's SkyUI is configured with
(`Interface/skyui/config.txt`), and over those the choice made in game: SkyUI's MCM (or a mod using its API)
saves it in `SKI_SettingsManager`'s `_overrideKeys`/`_overrideValues` on SkyUI's configuration quest
(`SkyUI_SE.esp|0x80A`), which the plugin reads when a game loads, when the Journal Menu closes and when the inventory opens
(`icons::Refresh`). Icon packs that replace those SWFs therefore apply automatically.

The engine-independent I4 rule matcher (`core/Icons.h`, with tests) is kept in core, but the plugin no
longer loads I4's rule files (0.2.2). Container icons are category icons, so per-item icons were never
needed. I4/I5 keep doing what they do in the inventory menus.

**QuickLoot IE.** One icon per bound category, in binding order (at most 5, then "+N"), in the bottom-right
corner where the info bar text would be. It is placed from `_root.lootMenu.infoBar` and
`_root.lootMenu.weight`, which QuickLoot's own DLL drives, so every QuickLoot skin has them. The master
shows the Dova Stash logo (the word "Master" with `bQuickLootIcons` off).

**Overlay rules.**
- Only shown inside an enabled home.
- Only within a configurable radius, with distance fade and a cap on how many icons are drawn. The fade is the row's
  opacity and size only (100 % to 40 % and full to half size at `fRadius`; a marked display never fades): an icon is
  never greyed or recoloured to say anything.
- **Proper colours, always.** An icon is its art's own colours, or flat in the colour its icon names (an I4 rule's
  `iconColor`, SkyUI's gold on the sell chest's badge), the way SkyUI tints. The overlay's icon clips (one per slot,
  reused as containers come into and out of view) and QuickLoot's (kept while its loot menu stays open) keep their colour
  transform through `loadMovie` and `gotoAndStop`, so every icon change writes it, coloured or not (`icons::ApplyTint`,
  `core::TintFor`: identity for none), and reads it back: the log has `Overlay: <container> icon <n> shows '<label>' from
  <swf>, <#RRGGBB | own colours>` once per change and a warning when the clip reads back otherwise. Before, only coloured
  icons wrote it, and a clip that had shown a filter wearing KIT's `#CBBF9A` note drew the next container's orange book
  as a flat grey-beige silhouette (in game, 2026-12-11).
- Anchored at the top of the reference's bounds.
- Hidden while any menu is open, during combat, and on VR.
- Toggle in settings (`bEnabled`); a hold-hotkey toggle comes with the planned highlight (§10.2).

**Open risks.**
- **Build toolchain:** building the AS2 overlay SWF needs a toolchain in CI (e.g. MTASC + swfmill).
- **SWF formats:** QuickLoot IE 3.x vs 4.0 API versions need checking; we require V20 and use V21
  extras when present. SkyUI 6 icon SWF labels and paths also need checking.

---

## 11. Input

- **Flat:** one configurable hotkey (keyboard and gamepad), read via a `BSInputDeviceManager` event sink.
  The crosshair target comes from `SKSE::CrosshairRefEvent`.
  - Tap on a container opens its card; on a display (rack, mannequin, item plaque, display case, or a weapon on
    a rack) the display card (§8.4).
  - Tap on nothing in an enabled home opens the home card (§4.2); outside a home, Settings.
  - Without Prisma UI a tap says *Dova Stash needs Prisma UI* (§10.1).
  - Holding to highlight containers is planned (§10.2).
- **Quick keys (§11.1):** see below.
- **Binding:** the Settings tab binds the hotkeys by press (the page's own key capture, `app.js` `KeyBind`):
  keyboard keys and mouse buttons bind the keyboard hotkey, controller buttons the gamepad one; Off turns the
  gamepad hotkey off. Esc and gamepad B close and go back, so they cannot be bound. A key that also has a gameplay
  control is bound anyway, with a warning naming the control (*E is also Activate*). The clash is worked out on
  the main thread from the game's controls for the current hotkeys (`UI/Panel/KeyCapture`), so it also shows after
  a restart. While a binding waits, the page tells the plugin (`capture`) and the input sink hands it the next press
  (`Host::CaptureKey`, sent back as `captured`): Ultralight's key events may not name the physical key (`code`), and
  Typing Mode never holds the input sink. The page's own key, mouse and gamepad events still count; the first wins.

### 11.1 Quick keys

Verbs without a menu: hold the modifier (`[Input] iQuickModifier`; for Shift, Ctrl and Alt either side counts)
and press a verb's key: `iQuickDeposit` 1, `iQuickSortAll` 2, `iQuickRestock` 3, `iQuickOpenMaster` 4,
`iQuickSell` 5 (scan codes; -1 unbinds one, a modifier of -1 turns them all off). The home card numbers its verbs
with these keys and lays them out in that order, so a chord does what the card's same number does (a verb bound off the number row shows no number;
Buy back has none). Keyboard keys and mouse
buttons bind a verb, a keyboard key the modifier.

- **Keys stay where the player put them** (the user, 2026-12-11: "You should always be able to use deposit with
  one ... Why is it randomly switching?"). Nothing moves or unbinds a verb's key behind the player's back
  (`core/QuickKeys.h`). Binding a key the modifier or another verb has is refused: Settings › Hotkey says so under
  the row, *1 is Deposit's key* or *K is the modifier*, and both keep their keys. No swap, no steal. The same goes
  for the modifier (its own key, *Modifier same as hotkey*, or the hotkey while the modifier follows it). The
  plugin enforces it for every Settings change, whatever sent it (`Settings::Update` → `core::MergeQuickKeys`): a
  change that would leave two of them on one key keeps the key in use, and a verb is unbound (-1) only by a change
  that does nothing else, the row's **Off**. Each refusal is a debug line (*Settings: iQuickSortAll -> 2 refused:
  iQuickDeposit has that key*). **Default keys › Put back** (shown while any verb's key differs) restores all six at once,
  modifier untouched. Until 2026-12-11 a key pressed for one verb was taken from the verb that had it, which left
  Deposit and Sell unbound for a player whose captures went wrong.
- **Loading** keeps a verb the INI leaves at -1 off (the player may have cleared it). A verb on the modifier's key or
  on an earlier verb's is unbound with a warning; the first verb keeps a shared key (`core::DropSharedQuickKeys`).
  Shift, Ctrl and Alt count on either side here as everywhere.

- **The hotkey as modifier (default):** `iQuickModifier = -2` (`Settings::kHotkeyModifier`, *Modifier same as
  hotkey* in Settings › Hotkey) is whatever `iHotkey` is, and follows a rebind; `Settings::QuickModifierKey`
  resolves it (none while the hotkey is a mouse button). Turning the option off keeps the key it was until another
  is bound.
- **Tap, hold, chord:** the keyboard hotkey acts on its **release**, on what the crosshair was on at the press: a tap
  does its job; held 0.6 s it opens the manager on Containers (`Controller::OpenManager`; outside a set-up home, what a
  tap does); a quick key pressed while it is held does only that (the press arms it, the quick key disarms it). While
  a card is open the press closes it. The gamepad hotkey acts on its press.
- **Tab letters:** in a set-up home, the modifier with C, D, L, H or S opens the manager on Containers, Displays,
  Learned, Home or Settings, the letter each tab underlines (in the manager the letter alone switches tabs). A verb
  bound to one of those letters keeps it.

- **Where:** only in a set-up home, under the hotkey's conditions (no menu open, Dova Stash's own unpaused page included, not paused, no text entry). The
  verb runs on the whole home as its menu runs it (`Controller::OnQuickKey`): Deposit, Sort all, Restock (without a restock target: the
  manager at the keep rules' Restock section, its add control focused, and *no restock targets here; set one up in
  Keep on player & restock*), Open master (the
  area's own master where the player stands in an area that has one), Sell (every reachable sell chest, asking first unless `[Selling]
  bConfirmSell` is off).
- **The game never sees it there:** MenuControls' and PlayerControls' `ProcessEvent` are hooked (vtable), and
  the key's events are blanked (no value, no held time) from its press until its release, so Shift+1 does not also
  use favorite 1, and a key like E does not also activate. Outside a set-up home, or with a menu open, the key is
  left alone. A held modifier is read from the same event batch (held keys send an event every frame), so a
  modifier released while the game was in the background never sticks.
- **Search** (`iQuickSearch`, 33 = F): the modifier and this key open the search (docs/PRISMA-UI.md §4.5). Not a verb:
  it works wherever the hotkey does, in a home or not (`Controller::OpenSearch`): over the game it opens the spotlight
  (outside a set-up home it searches Settings alone), and with a Dova Stash menu open the page reads the chord itself
  and opens the manager's search. F (Favorites) is blanked only while the modifier is held, as the verbs' keys are.
- **Not on VR** (no keyboard).

### 11.2 VR

- **Pausing:** `bPauseGame` is passed to Prisma UI's VR path as on flat; Prisma VR has no focus menu (laser
  pointer), so unpaused the controllers may still move the player, and the guard (§10.1b) closes the page when the
  player leaves the cell or its target unloads. To be checked by a VR tester.
- **VR:** no keyboard. The candidate approach is "activate a container **while sneaking**" to open the
  Dova Stash card instead of the container (vtable hook on container activation), configurable. To be
  validated by a VR tester.

### 11.3 Typing Mode

[Typing Mode](https://www.nexusmods.com/skyrimspecialedition/mods/164851) (QTR) stops hotkey mods (Wheeler, SKSE Menu
Framework, dMenu...) from firing while the player types. It has no API: no exports beyond `aaaa_TypeMode.dll`'s
`GetVanillaFunctionPointer`, no SKSE message, no mod event. How it works (its sources, `vinymayan/0_Type-Mode` and
`Type-Mode`): `aaaa_TypeMode.dll` hooks the call in `BSInputDeviceManager::PollInputDevices` (ids 67315/68617, +0x7B,
VR +0x81) that sends each frame's input events to their sinks, at its load, keeping the game's function;
`zzzz_TypeMode.dll` hooks the same call last, at the first game load. While Typing Mode is on (its key, F4 by
default; a message box, if set; or a menu named in its list, *Menu Input Exceptions*, is open), the last hook calls the
game's function directly, so every hook in between is skipped. Input sinks still get every event: Dova Stash's sink and
its MenuControls/PlayerControls hooks did not wait for it, and Prisma UI's keyboard (a WndProc subclass) and mouse and
gamepad (input sinks) keep working. Its settings are `Data/SKSE/Plugins/TypeMode_Settings.json`.

`integrations::typingmode` (`Integrations/TypingMode.h`), only when both DLLs are loaded and not on VR, logged once at
debug:
- **Dova Stash's keys wait while it is on.** At kDataLoaded, between Typing Mode's two hooks, Dova Stash hooks the same
  call (the input handler hooks it with or without Typing Mode, for the page's keys, §11.4). A frame whose events reach the input sink without passing that hook is one Typing Mode held
  (`HoldsKeys`): the hotkey (tap, long press, gamepad) and the quick keys, the search chord included, do nothing then,
  as the other hotkey mods do. Esc still reaches an open page. The changes are logged at debug.
- **Typing Mode knows when Dova Stash is typing.** While a text field on the page has the keys (the spotlight, the
  searches, a rename, the filter builder, the template form...), the page sends `typing` (PRISMA-UI §3.1) and the
  plugin opens `DovaStash_Typing`, an empty menu (no flags but saving, a hidden movie as Prisma UI's focus menu has);
  it closes when the field loses the keys or the page closes. Typing Mode holds the other mods' hotkeys for it once
  the player adds **DovaStash_Typing** to its list (its SKSE Menu Framework page, *Menu name*, *Add menu*), and only
  while Dova Stash is typing. Adding `PrismaUI_FocusMenu` instead holds them whenever any Prisma UI page has the
  keys, typing or not.
- **List `DovaStash_Typing` only.** With `PrismaUI_FocusMenu` listed, other mods' hotkeys are blocked whenever any
  Prisma UI page has focus, Dova Stash's or another mod's, typing or not: a menu mod's own key (SKSE Menu Framework's)
  and any Prisma UI mod that reads its keys through that call stop working over a page. Prisma UI's own keyboard,
  mouse and gamepad input, and Dova Stash's Esc and key binding (§11 *Binding*), do not go through that call.
- **Without Typing Mode** nothing is registered or opened, and the page's `typing` changes nothing. Dova Stash's
  own keys already stand down while its page is open (§10.1b): the page reads tab letters, digits and F2 only outside
  a text field; only the search chord works inside one, and only on purpose: its key pressed and let go while the
  modifier is still held, so fast typing that rolls over ("breakfast") types (the modifier's own letter is taken back
  out of the field when it chords; PRISMA-UI §4.5).


### 11.4 The page's keys

While Dova Stash's page has the input (a card, the manager, the spotlight, a question; with `bPauseGame` on or off), a
keyboard key pressed is the page's alone until it is let go (the user, 2026-12-16: "keybind input blocker for dovastash
is broken menus keep popping up when typing in the spotlight search"). Prisma UI's focus menu holds the game's own
controls, but other mods' input sinks still read every key, and Typing Mode (§11.3) holds only the hooks on the input
call, and only while a field has the keys: typing a word fired other mods' hotkeys and opened their menus.
- **Blanked before anyone reads them** (`Input/InputHandler.cpp`, the page's keys): a key that goes down while the page
  has the input has its events blanked (no value, no held time: not down, held or up), down, held and up, until its
  release, also when the page closes first. Two places run it, each before the others: a hook on the input call
  (`BSInputDeviceManager::PollInputDevices`, the call Typing Mode hooks; before the hooks installed under it and every
  sink) and an input sink first in the list (`PrependEventSink`, again at each open, should a mod have put its own
  first since), which still runs when Typing Mode skips the hooks. The game's controls, other mods' sinks and the
  quick-key hooks see nothing of those keys.
- **The page misses nothing:** Prisma UI reads the keyboard from the game window's messages, not from these events. What
  Dova Stash's sink takes from a key for the page (Esc, a key binding's press, the hotkey and the modifier as `held`)
  runs before the blanking.
- **Left alone:** a key already down when the page took the input (its release still reaches the game: no stuck
  walking), mouse and gamepad (Prisma UI reads both from input sinks), Print Screen (screenshots). Not on VR.
- **On the page:** typing that loses its field (a render takes it away or moves the focus) is still typing: a letter
  or digit within 0.8 s of the last key typed into a text field is no tab letter or verb number; it goes on into that
  field while the field is there (`strayTyping`, PRISMA-UI §2). A click, Tab, an arrow, Enter or Esc ends it.
- The changes are logged at debug (*Input: keyboard presses are the page's alone*, *... reach the game and other mods
  again*).

---

## 12. Road to central storage (v2 preview)

- Introduce `DovaStash.esl` (ESL-flagged) holding one persistent storage container in a holding cell.
  Persistence is required because non-persistent refs in unloaded cells are not in memory. Multi-cell
  homes (§6.7) already move items to and from persistent containers in unloaded cells the same way.
- Layout endpoints gain `{"remote": "central"}`. Homes become *access points*, as in Stash Organizer v3.
- Deposit from any enabled home routes overflow or selected categories to central storage. Retrieve can
  pull from central storage anywhere a home is enabled.
- No change is needed to v1 layout or template files.

---

## 13. Milestones

| #      | Scope                                                                                                         | Exit criteria |
|--------|---------------------------------------------------------------------------------------------------------------|---------------|
| **M0** | Project scaffold: CMake + vcpkg + CommonLibSSE-NG submodule, SE/AE/VR DLL builds, logging, deploy to MO2      | DLL loads in 1.6.1170 and logs "Dova Stash loaded" |
| **M1** | Hotkey + crosshair → MessageBox: mark master, Deposit (all to master), keep defaults, ItemMover with extra data | Enchanted, tempered and renamed items survive round-trips |
| **M2** | Category engine + default categories; bind containers; Distribute on master close; Learn; Retrieve by category; JSON layouts | Full manual workflow in Breezehome |
| **M3** | Templates: loader, resolution, apply/re-apply, export; vanilla home template pack                               | All 9 vanilla homes zero-touch |
| **M4** | Menu Framework UI: panel, category tree, keep-rule editor, template catalogue (container highlight moved to planned, §10.2); replaced by Prisma UI, 2026-12-08 | Feature parity plus the editor |
| **M4b** | Borrowed-UI integration (§10.3), in order: QuickLoot IE; activate-prompt role + category `icon` + I4 rule matcher; Retrieve via real ContainerMenu; UIExtensions list menus (retired 2026-12-08); floating icons; translations; optional OCF-keyword category set | Every in-world surface themed by the player's own UI mods; nothing drawn with Dova Stash art |
| **M5** | Crafting supply pulls (any crafting station in an enabled home, §8.5: done), quotas, polish, Nexus release     | Release candidate |
| **v2** | Central storage (ESL), cross-home access                                                                      | — |

---

## 14. Build & repository layout

```
DovaStash/
  CMakeLists.txt
  CMakePresets.json            presets: release / debug; ENABLE_SKYRIM_SE, _AE, _VR = ON
  vcpkg.json                   spdlog, nlohmann-json (or glaze), simpleini
  extern/CommonLibSSE-NG/      git submodule → alandtse/CommonLibVR @ ng
  extern/PrismaUI/             vendored Prisma UI API header (the menus)
  extern/QuickLootIE/          vendored QuickLoot IE API header (MIT)
  src/
    main.cpp                   SKSEPluginLoad, messaging listener
    Input/  Events/  Home/  Sort/  Categories/  Store/  UI/
  dist/Data/SKSE/Plugins/DovaStash/{Categories,Templates}/   shipped data
  docs/DESIGN.md  docs/TEMPLATE_AUTHORING.md
  tests/                       pure-logic unit tests (category matching, JSON round-trip, ID parsing)
```

Toolchain on this machine: VS 2022 Build Tools (MSVC v143) and CMake are present. **vcpkg needs to be
installed** (clone, bootstrap, and set `VCPKG_ROOT`). Post-build copies the DLL and PDB into the MO2 instance
`E:\modding\Kexodus Skyrim\mods\Dova Stash\`.

Engine-independent logic (category predicates operating on a thin `ItemView` interface, JSON schemas, ID
parsing, keep-rule math) is kept separate from CommonLib calls so it can be unit-tested without the game.

---

## 15. Open questions & risks

| #  | Question / risk                                                                     | Proposed handling |
|----|-------------------------------------------------------------------------------------|-------------------|
| 1  | Default hotkey choice (avoid vanilla and common-mod conflicts)                      | Pick during M1; always rebindable |
| 2  | VR input gesture (sneak+activate hook) is untested by us                            | Ship as experimental; recruit a VR tester |
| 3  | `RemoveItem` HUD spam / sounds during large deposits                                | Closed: moves are silent (§8.2, Silent moves). To verify in game: a large Deposit and a mannequin fill make no item sounds |
| 4  | Interaction with QuickLoot IE / other container-UI mods                             | Our hotkey is independent of activation. Reviewed (§8.6): a loot menu only takes, so there is nothing to learn from it; what it takes is not mistaken for a script handing an item back. To verify in game: take a just-deposited item through QuickLoot, then Deposit again |
| 5  | Multi-cell homes (Hearthfire homes + cellar, a forge outside)                       | §6.7: optional `cells` list; a cell with its own setup stays its own home and belongs to one home only; other cells reached only when loaded or through persistent references; players add and name areas with the hotkey; each multi-cell home ships as one template (closed). To verify in game: remote `RemoveItem`/activation, exterior persistent refs while their cell is unloaded |
| 6  | Template trust: templates are data only (no code), but bad IDs could bind wrong refs | Validate that the ref's base form is a `CONT` and lives in the declared cell; reject otherwise |
| 7  | JSON library: nlohmann-json (ubiquitous) vs glaze (fast, compile-time)              | nlohmann-json for readability; layouts are small |
| 8  | Mod name collisions on Nexus                                                        | Check before release |

---

## 16. Decisions resolved during implementation (v0.1)

- **Category priority:** higher wins. Ordering is priority (desc), then id depth (desc), then definition
  order. A later category file that redefines an id overrides it in place.
- **Patterns:** only `*` and a trailing `.*` are allowed. `a.*` matches `a` and its descendants. Items
  with no category are *not* caught by a `*` binding; they go to the master.
- **Same category on several containers:** this acts as an ordered fallback chain. The most specific
  claim wins (§7.4), then a sell chest over a storage container (§8.8), then list order. Unavailable containers are skipped, for example unbuilt Hearthfire wings
  (disabled refs).
- **Explicit per-item bindings:** `"forms": [FormRef…]` on a container entry.
- **Keep:** one list with amounts (`always`: a thing, all of it, or `{thing, "count": N}`), `never`, and the restock
  targets (`restock`); older files' `quotas`/`rules` are read and migrated (§8.3). `inherit` defaults to true. A
  count keeps the most valuable stacks first. Quest and non-playable items are always kept. A restock target also
  brings the player up to N, the most valuable stored copies first (Restock, §8.7).
- **Learn:** an unknown container that passes the safety checks is added to the layout with no
  categories. Learning is skipped when the container is already the item's rule-based destination.
  A variant is learned as its family root (§7, §8.6); a learn can be undone for a few seconds, and after a
  few learns of one category the player is asked once whether the category should go there (§8.6).
  The category picker shows where a container's learned items belong ("Books (1 learned)",
  `sort::LearnedByCategory`), though learning binds the exact item, never its category. A container with
  learned items only names those categories wherever its role is shown: activate prompt "End Table
  (Books, learned)", QuickLoot's info bar "Books, Potions +1, learned" (most items
  first; "1 learned item" when none has a category), and the manager's rail and category picker.
  The categories are worked out when the home is published (`DisplayHome::learnedCategories`, each base
  form classified once per session), so per-frame code never looks up forms.
- **Ignore vs Remove:** Ignore keeps the entry with `ignored: true`: the container gets nothing, teaches
  nothing, and stays out (Learn never re-adds it, re-applying a template keeps it off), and its
  categories come back with Stop ignoring. Remove (`Controller::RemoveContainer`, after a confirmation)
  deletes the entry and the learned destinations pointing at it; what is inside stays. Its question also offers
  *Empty to master* (`Controller::RemoveContainerToMaster`, `sort::EmptyToMaster`) for a container with items and a
  master in reach: the items move to the master first (never to the player; an item that can't move stays and is
  logged), one notice says how many went ("Sent 37 items to Chest"), and only then is the container removed; if
  nothing could move it stays set up. The master
  can't be removed. A removed container is unknown again, so Learn may add it back.
- **Eligibility (§9) addition:** a cell owned by a faction the player belongs to is eligible. Severin
  Manor is owned by `DLC2RRSeverinManorFaction`; its location carries `LocTypePlayerHouse`, so it is accepted
  before purchase (§9).
- **Plugin names** are compared case-insensitively everywhere. Steam stores CC files in lower case.
- **Vanilla data quirks:** firewood's keyword is `VendorItemFireword` (a vanilla typo). Hearthfire
  building materials and Dwemer parts have no shared keyword, so they use explicit `forms` lists. Letters
  carry `VendorItemBook`, so `books.notes` is weak until OCF keywords are supported.
- **Template authoring tool:** `tools/esm_dump.py` (see `tools/README.md`).
- **Sort all sources:** only the master and containers with at least one category binding or explicit
  `forms` entry are emptied by Sort all. Containers without bindings (typically added by Learn:
  "keepsake chests") are targets only, for learned items, and are never emptied. Neither is a sell chest; Sort all takes out of it only
  gold and what it would not take itself, and the base record's share of any container that does not belong (§8.1a).
- **Nameless items** (empty base name, usually script tokens that mods track state with) are never
  moved, learned or counted: they are invisible in container menus.
- **Applying a template over a player layout** first writes a timestamped backup
  (the layout's history, `<file>.json.<YYYYMMDD-HHMMSS>.bak`, newest 5 kept, §6.6; Reset uses it too). Only category
  bindings come from the template; learned destinations, keep rules, ignored flags, explicit forms,
  labels, unknown keys, unparsed entries and containers the template does not list (kept without
  categories) are preserved (see `Template.h`).
- **Layout file identity:** the file name decides the cell. A layout whose `cell` differs from its
  file name is used for (and saved to) the file's cell, with a warning. A layout whose `containers`
  is not an array or whose `learned` is not an object is treated as broken and never overwritten.
- **Scripted containers:** containers with attached Papyrus scripts (bookshelves, display cases...)
  are never added by Learn, and binding one shows the warning "This container runs a script and may
  reject or return items". Detection reads the VM's attached-script table for the reference's handle.
  Bookshelves and display cases are displays instead (§8.4): the hotkey at one opens the display card (the
  container card only while the layout uses it for storage), so a bookshelf gets only the books that fit.
- **Container ownership:** a container without its own owner inherits the cell's owner. A foreign
  cell owner rejects the container, except in a cell whose own location is a `LocTypePlayerHouse`
  (accepted by §9), where it is a warning.
- **Plain remainder next to an extra-data copy:** the plain (no extra data) remainder of an item moves
  even while an extra-data copy of it stays in the source (worn, favorited, quest, tempered, enchanted,
  renamed, or only owned). Extra-data stacks move first. The engine takes plain copies first, and each
  such move is verified; if a special copy left, it is moved back and these moves stop for the session
  (§8.2, TESTING §2.6). 0.2.2 to 0.2.4 skipped them outright.
- **Fronts (activators that open a hidden container):** many home mods put an activator (a food
  shelf, a wine rack, the vanilla bookshelf trigger) in front of a hidden chest, linked to it with the
  default linked ref (`ActivateLinkedChestDummyScript` and similar). Activating it opens the chest's
  ContainerMenu. Dova Stash treats such an activator as that container: the hotkey binds the chest,
  the activate prompt shows the chest's role on the activator, and the floating icons sit on the
  activator. A front is an `ACTI` reference whose linked ref (no keyword) is a container in the same
  cell (`game::ContainerBehind`); the cell is scanned once when it is attached (`Home::fronts`). The
  layout stores the container, never the activator. `esm_dump.py cell` lists them as `openedBy`.
- **Ignored template bindings:** templates list respawning containers as `ignored` so they are never
  used or learned. They are not counted as "unavailable" when a template is applied.
