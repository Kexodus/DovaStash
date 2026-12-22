# Dova Stash tools

`esm_dump.py` reads Skyrim Special Edition plugin files (`.esm` / `.esp` / `.esl`) and gives you the
form IDs you need to write a Dova Stash **home template** in the exact notation the mod uses:

```
"Plugin.esm|0x00ABCDEF"     plugin file name + LOCAL form id (load-order byte stripped;
                            for ESL-flagged plugins only the low 12 bits, e.g. "MyHome.esl|0x00000801")
```

The script uses only the Python standard library and never writes anything. It needs Python 3.10 or newer.
Run it with `python -I` (isolated mode).

## Setup

The script finds `Skyrim Special Edition\Data` in the usual Steam locations. If yours is somewhere else,
set `DOVASTASH_SKYRIM_DATA` or pass `--data "D:\Games\Skyrim Special Edition\Data"`.

By default the load order is Skyrim, Update, Dawnguard, HearthFires and Dragonborn, followed by every
installed Creation Club plugin in `Skyrim.ccc` order. Later plugins override earlier ones, as in the game.
To include your own mod (for example from an MO2 `mods` folder), use `--add`. Its masters must also be
loaded:

```
python -I esm_dump.py --add "E:\MO2\mods\My Home\MyHome.esp" cells MyHome
```

To read an MO2 profile's load order instead, with each plugin taken from the mod folder that has it,
pass `--mo2 <instance folder> --profile <name>` (`--mo2` defaults to the environment variable DOVASTASH_MO2, else the developer's instance):

```
python -I esm_dump.py --mo2 "E:\modding\Kexodus Skyrim" --profile "Dova Stash AutoTest" check ..\dist\Data\SKSE\Plugins\DovaStash
```

Other global options: `--vanilla-only`, `--plugins A.esm,B.esp` (an explicit load order), `--lang english`
(the Strings language) and `--compact` (single-line JSON). Global options go **before** the subcommand.

Localized names come from `Data\Strings\*.STRINGS` or from the plugin's BSA. That covers `Skyrim - Interface.bsa`
for the base game and `<plugin>.bsa` for Creation Club. With `--profile`, loose tables and BSAs each use the
winning file from MO2's overwrite folder, enabled mods in priority order, then Data. Loose tables take
precedence over archives. When a string cannot be found, the output shows its string id.

## Subcommands

| Command | What it does |
|---|---|
| `cells <text> [--names]` | Find cells whose EditorID (or in-game name, with `--names`) contains `<text>` |
| `cell <EDID or ref> [--with FURN,ACTI]` | Dump a cell's header, every **container** placed in it, plus its `furniture` (crafting stations, with keywords) and `doors` (teleports). `--with` also lists crafting stations, beds and racks, which helps you see which room a container is in |
| `ref "<Plugin\|0x...>"` | Describe one placed reference and the cell it lives in |
| `keywords [--filter text] [--check A B ...]` | List keyword EditorIDs, or check that the given ones exist |
| `keyword-usage KW ... [--types MISC,INGR]` | Count the items that carry each keyword, with a few sample items |
| `check <files or dirs>` | Validate templates, category files and the list of homes that sort themselves (`SelfSorting/`) against the plugins. The exit code is 1 if there are errors |
| `plugins` | Show the resolved load order (masters, light and localized flags) |

### Reading a `cell` dump

Cell header:

- `cell`: the cell's form ref. This is the template's `cell` value. Many Creation Club homes are cells
  pre-allocated in `Update.esm`, for example Gallows Hall is `Update.esm|0x00002FD0`.
- `owner`, `location` (with its keywords, such as `LocTypePlayerHouse`), `encounterZone` (with
  `NeverResets`) and `flags`: these are the facts Dova Stash's eligibility checks use.

Each container entry:

- `ref`: the placed reference. Use this in `master` and `containers[].ref`. Never use `base`.
- `baseEditorId` / `baseName`: what the container is.
- `respawns`: the base container has the respawn flag. **Never bind it.** Its contents can be reset.
- `initiallyDisabled`, `enableParent`, `startsDisabled`: the container only appears later, for example
  after a house upgrade or Hearthfire building. That is fine to bind, because Dova Stash skips disabled
  containers until they appear.
  - `enableParent.oppositeOfParent: true` means the container *disappears* when its parent marker is
    enabled. These are usually pre-upgrade clutter. Do not bind them unless `refScripts` contains
    `BYOHDivertItemScript`, which moves their contents out before they disappear.
- `displays` / `displayCounts`: the racks, mannequins, item plaques, display cases and bookshelves Dova Stash can
  fill (DESIGN §8.4), with the rack type, the items each plaque or case is made for, or how many books a
  bookshelf shows (`capacity`: the book markers linked to it, counted as its script counts them). Only the ones a layout
  lists are filled: copy the refs you want into the template's `displays`. In game an item plaque
  also needs a "placed" flag in its script and a case an `OnItemAdded` event; these are rarely visible
  in the plugin, so the list can be a little longer than what the game fills. A rack that is a slot of a shield
  plaque (a shield rack between two weapon racks, placed on one point) carries `plaque`: the ref of the plaque's
  shield rack. The game shows the plaque as one display; list every slot (each keeps its own entry). Template `displays` entries
  are checked by `check` (ref in the cell, kind, items are items, fields the display's kind doesn't use).
- `openedBy`: activators in front of this container that open it (a food shelf, a wine rack, a bookshelf
  trigger). Bind the container; Dova Stash shows it on the activator in game.
- `baseScripts` / `refScripts`: attached Papyrus scripts. `PlayerBookShelfContainerScript` is a bookshelf
  that only displays a few books and gives everything else back. Never bind it as storage: mark it
  `"ignored": true` (the shipped templates do), and list it under `displays` to have books put on it.
- `position` / `rotationZDeg`: in-game coordinates. Use them to work out which room a container is in.
- `persistent`, `deleted`, `lockLevel`, `owner`.
- `reachableFromOtherCells` (the same as `persistent`; header: `persistentCount`): in a home that spans several
  cells (DESIGN §6.7), a container is used from the home's other cells only when it is persistent; others
  only while the player is in their own cell. Good masters and supply chests for a forge outside are
  persistent.

- `furniture` (`furnitureCount`): every placed FURN, whatever `--with` says. `keywords` are the base's keyword
  EditorIDs, the way to find crafting stations (`CraftingSmithingForge` for a forge or anvil,
  `CraftingTanningRack`, `CraftingCookpot`, `isAlchemy`). Same `ref`, `enableParent`, `startsDisabled`,
  `persistent` and `position` as containers. Not bindable; the list is for choosing which room a station is in.
- `doors` (`doorCount`): every placed DOOR with teleport data. `leadsTo.ref` is the destination door, and
  `leadsTo.cell` is the cell it stands in: for an exterior, the grid square its position falls in (`worldspace`,
  `grid`, and `editorId`/`name` when the cell has them). `persistentCell` appears only when the destination was
  in the worldspace's persistent cell and the grid square differs. Use it to tell the cellar and the outside doors apart.

Exterior cells also include the worldspace's persistent references that lie inside the cell's grid square,
and the header has the cell's `grid` (its square in the worldspace).

## Writing a template (workflow)

The quickest start is the game itself: set the home up, then choose **Manage home > Home > Templates >
Save as template**. Dova Stash writes `Templates/User/<name>.json` in the player data folder
(`Documents/My Games/Skyrim Special Edition/SKSE/DovaStash/`) with `cell`, `requires` and everything filled in (DESIGN §6.5). Learned items become
`forms` (fixed item bindings) of the containers they were learned for, so they go to the same containers
for everyone; for a template you share, turn off **Include learned items** when you save, or delete
those `forms` by hand. Polish the labels and notes by hand and run `check` (step 5) before you share it.
To share it, zip it as `SKSE/Plugins/DovaStash/Templates/YourName/MyHome.json`: it then installs in any mod manager as its own mod.
(In game the player layout of a home is called its *setup*; the files are the same `dovastash-layout-1`
format.) To write one from scratch:

1. `python -I esm_dump.py cells Breezehome` gives you the cell ref.
2. `python -I esm_dump.py cell WhiterunBreezehome --with FURN > breezehome.json` gives you every container
   plus the nearby crafting stations and beds.
3. Pick a `master`, preferably a large, always-present, non-respawning chest. Bind the other containers to
   categories (see `dist/Data/SKSE/Plugins/DovaStash/Categories/00_Default.json` for the ids; wildcards like
   `weapons.*` are allowed). Mark dangerous containers with `"ignored": true` and a `"note"` that explains
   why; keep `"label"` for the short name players see. List the racks, mannequins, bookshelves and item plaques
   that should be filled in `displays` (the `cell` output's `displays` has their refs); players turn the others
   on with the hotkey. Each entry has the same fields, in this order: `ref`, `kind` (only for a display
   Dova Stash can't recognise: `rack`, `mannequin`, `item`, `case`; a bookshelf is only filled when its script
   is recognised, so `bookshelf` adds nothing), `label`, `categories` (what a rack, mannequin or bookshelf takes,
   like a container's), `items` (what a rack, mannequin or bookshelf gets first), `only` (`true`: nothing but
   its `items`, which no other display takes), `set` (a mannequin's armor set, named by any of its pieces; `check` makes sure it is an
   ARMO), `ignored`, `note` (DESIGN §8.4, *Displays in templates*). Items and sets may come from other mods:
   where a mod is missing they are skipped with one info line in `DovaStash.log`, and the rest of the
   template works. Plaques and cases always take what their own script is made for: list them without
   `items` (a template's `items` for them are not used; Dova Stash writes the script's items in game).
   A home that spans several cells (a cellar, the exterior cells with the forge outside) lists the other
   cells in `cells`, next to `cell`: `"cells": ["HearthFires.esm|0x00004849", {"cell": "Skyrim.esm|0x00009BF7",
   "label": "Grounds"}]` (`cells BYOHHouse1` finds them; an exterior cell is a cell like any other; `label` is
   the name players see for the area, and they can rename it in game). Its containers and displays may then
   be in any of those cells. A home ships as one template: an area whose containers the home's master cannot reach
   (not persistent) names its own catch-all in its entry, `{"cell": ..., "label": "Cellar", "master": "<ref>"}`, used
   there while the home's master is out of reach. `replaces` lists retired templates this one takes over
   (`"Templates/Vanilla/LakeviewManorCellar.json"`): an untouched setup made from one is taken in (DESIGN §6.7).
4. List every plugin the template references in `requires`, including the plugin that owns the cell (and the
   plugins of the `cells`). Leave
   out the plugins that only display items and sets come from (listing one makes the whole template need it).
   If a mod rebuilds the home so that your refs no longer fit (Wynter's Breezehome Redux for Breezehome), list its
   plugin in `conflicts`: the template is not offered while it is loaded (DESIGN §6.2). Without that, Dova Stash
   still offers instead of enabling a template when under 60% of its refs are there (DESIGN §9.1).
5. `python -I esm_dump.py check path\to\MyHome.json --categories path\to\Categories\00_Default.json`
   - With `cells`, refs may be in any of the home's cells; the result lists the bound containers that are
     `onlyReachableInTheirCell` (not persistent; an area's own `master` is not listed), and `cellsChecked`. Bad
     `cells` entries are errors, the main cell listed again or a duplicate a warning. An area's `master` must be a
     container in that area's cell; it is checked as the master is (respawning, starts disabled; one that starts
     disabled while the home's master is persistent is listed in `areaMastersBuiltLater`, not warned about: that
     master covers the area until it is built, DESIGN §6.7). When the master is
     in reach only in its own cell (not persistent), an area with no master in reach there (its own, or a persistent
     one) is a warning: a Deposit there would leave homeless items with the player. An area without a single container
     cannot have one: it is listed in `areasWithoutContainers` instead.
   - Across the files it checks: a cell (main or in `cells`) in two templates under `Templates` (not
     `Templates/User`) is an error (a home ships as one template), and so is a `replaces` entry that still ships.
   - It fails on refs that are not containers in the declared cell, respawning bound containers, duplicate refs,
     unknown categories, display entries that point at nothing in the cell, and plugins that are missing
     from `requires`. Display items and sets from plugins that are not loaded are listed in
     `optionalPlugins` instead (they are optional); from a loaded plugin they must exist.
   - Labels: one whose parentheses say what the container holds (`Barrel (food)`) or give a long place is a warning;
     the form is the shipped templates' (`datagen/` below).
   - Container `forms` and the form refs in `keep` are hard references: their syntax is checked, the item must
     exist (when its plugin is loaded) and its plugin must be in `requires`. `categories` may be one pattern or a
     list.
   - The `keep` block is checked as Dova Stash reads it: `always`/`never` entries are `equipped`, `favorited`,
     `quest`, a form ref or a category pattern; an `always` entry may also be a counted object, and each `restock`
     target is one: `count` (an integer of 0 or more) and at least one of `category`, `keywordsAny`, `forms`. Older
     files' `quotas`/`rules` are still checked (`quota` for the count, `restock` `true` or `false`); unknown keys (a
     typo such as `cuont`) are warnings, and so are keywords no loaded plugin has.
   - Marked doors (`doors`, DESIGN §8.7) are soft references, never needed in `requires`: each entry needs a `ref`
     and a `restock` of `true` or `false` (without one, a warning: the door follows Restock on leaving), and where
     the door's plugin is loaded it must be a reference in one of the home's cells whose base is a DOOR. A door
     listed twice and unknown keys are warnings.
   - `autoDraft` (an editor auto-draft) is a known key. `learned`, `declined`, `basedOn` and `hiddenTemplates`
     belong in player layouts only: a warning in a template.
   - The same category on several containers is a fallback chain (the first one there takes it): a warning
     only when two of them start enabled (the furniture of a Hearthfire wing's choices starts disabled). This lint
     needs the template's plugins loaded: with refs not verified (no `--profile`) it is skipped.
   - It warns about bookshelves bound as storage, containers that disappear on upgrade, and a master that starts
     disabled, about a display's categories it can't hold (`displays[0]: Soul gems can't go on a weapon rack`,
     the rule of DESIGN §8.4 *Categories on displays*), and about display fields the display's kind doesn't use (`set` on a rack or bookshelf;
     `categories`, `only` or, in a template, `items` on a plaque or case), a bookshelf's `items` that are not
     books, `only` without `items` or next to `set`, and a display that is also the master or a container in
     use.
   - It warns about `conflicts` entries that are not plugin file names, that `requires` also lists, that are the
     cell's own plugin (the template could never be offered), or that are in the load order it checks against.
   - A `SelfSorting/*.json` file (homes that sort themselves, DESIGN §9.1) fails on entries without a plugin file
     name, malformed refs, `cells` that are not cells and `containers` that are neither a base container nor a
     reference of one (when their plugin is loaded), a `reason` that is not text, and empty `cells` and
     `containers`; unknown keys are warnings.
   - `//` and `/* */` comments are allowed, as in game.
   - A category keyword no loaded plugin has is a warning (`not in any loaded plugin (KID?)`): it never matches,
     as in game (DESIGN §7.2). Keywords that KID creates at runtime are known with `--kid <path>` (a `*_KID.ini`
     file, a folder searched for them, or a list with one keyword per line, such as `tests/data/ocf_keywords.txt`;
     repeatable). `*_KID.ini` files in the Data folder are read by themselves, and a `50_OCF.json` is checked
     against `tests/data/ocf_keywords.txt` and `kit_keywords.txt` when no `--kid` is given. The OCF set
     (`dist/Data/SKSE/Plugins/DovaStash/Categories/50_OCF.json`) passes with the rest of `dist/Data`.

### Editing the files by hand: JSON Schemas

`tools/schema/dovastash-layout-1.schema.json` (layouts and templates) and `dovastash-categories-1.schema.json`
(category files) describe every field, the form ref pattern and the enum values, so an editor completes field
names and flags typos as you type. They don't know your load order: run `check` as well. The core tests
validate the shipped data against them. VS Code (`settings.json`):

```json
"json.schemas": [
  {"fileMatch": ["**/DovaStash/Templates/**/*.json", "**/DovaStash/Layouts/*.json"],
   "url": "./tools/schema/dovastash-layout-1.schema.json"},
  {"fileMatch": ["**/DovaStash/Categories/*.json"], "url": "./tools/schema/dovastash-categories-1.schema.json"}
]
```

Plugin names in form refs use the plugin's own file name, for example `ccBGSSSE001-Fish.esm` as written in
`Skyrim.ccc`. Steam may store the file in lower case. That does not matter, because Windows file names
are case-insensitive.

## `stress_loot.py` (testing)

Writes console batch files (`ds_bulk`, `ds_vanilla`, `ds_cc`, `ds_mods1..N`, `ds_weird`, and `ds_all`) into the MO2 mod
`dovastash inventory testing/root/`. Root Builder deploys that folder to the game folder, where `bat` looks.
Each one fills the player's inventory with clean, playable items picked from your real MO2 load order: every type and subtype
the category engine knows, vanilla uniques (1 each), and a few items from each mod plugin. Scripted items, NPC/creature skins,
QA/dummy/debug/NoDrop/cut props, `<Alias=...>` / HTML notes, `cantTake` wall plaques, `noSlots` armors and unnamed records are
excluded from every file (including `ds_weird`, which only holds safe edge-case metadata: no keywords, zero weight, vanilla-name
clones, very heavy/valuable, long/non-ASCII names). `ds_all` is `ds_bulk` + `ds_vanilla` after
`player.modav carryweight 100000`, for a mass Deposit (~350 rows, every category, no duplicate FormIDs). Don't add every file at
once: 2,000+ different items hang the inventory menu when icon-injector UI mods are installed. `ds_manifest.csv` lists what each line adds.
Console form IDs depend on the load order, so regenerate after changing plugins.

```
python -I tools/stress_loot.py [--mo2 "E:\modding\Kexodus Skyrim"] [--profile Default] [--per-plugin 6]
```

`--mo2` defaults to the environment variable DOVASTASH_MO2 (the one `tools/autotest/run.ps1` reads), else the
developer's instance.

In game: `bat ds_all` and Deposit, then the other files one at a time (`bat ds_mods1`, Deposit, ...).

## Self-tests

`python -I tools/tests/test_esm_dump_check.py` tests the `check` rules that need no game files: the cross-file
rules (a cell in two shipped templates, a `replaces` entry that still ships), the label form, a repeat label
without its first and each area's catch-all. `ctest --preset core-tests` runs it too (`esm_dump_check`).

## `datagen/` (maintainers)

The scripts that produce the shipped data:

- `datagen/gen_categories.py` writes `Categories/00_Default.json`, the group nodes and icons included. It
  resolves the explicit Dwemer and building-material form lists from the plugins.
- `datagen/gen_templates.py` writes `Templates/Vanilla/*.json` and `Templates/CreationClub/*.json`, and the test
  fixtures `tests/ingame/mod/.../Templates/Mods/*.json` (mod homes, not shipped; each is built only when its plugin is in
  the `mods` folder of the MO2 instance in the environment variable DOVASTASH_MO2, otherwise the file is left as it is). The
  container-to-category bindings in it are hand-picked. The `"ignored"` entries are derived from the plugin
  data: respawning containers, scripted bookshelves (never storage; a template may list them under
  `displays` too), and containers removed by upgrades. They are labelled with the container's game name in
  sentence case and where it stands, after the nearest bound container (`Bookshelf (by the library chest)`,
  numbered when the same label comes again), and the reason goes in `"note"`. Every label has one form:
  `<Kind> (by the <landmark>)`, `<Kind> (by the <landmark>, 2)` for repeats, `(second)` only where there is no
  landmark, a short place where no landmark fits (`(east)`, `(back room)`, `(upgrade)`); what a container holds goes
  before its kind (`Food barrel`), never in the parentheses (the script checks every label, as `check` does). A
  repeat needs its first in the same list: `check` warns about `Chest (by the table, 2)` without `Chest (by the
  table)`, or `Wardrobe (second)` without `Wardrobe`, and about a word after the landmark (`(back room, second)`: use
  `, 2`); a merged home renumbers what is left when it drops a part's
  container. A landmark is never the kind itself (`Bookshelf (by the bookshelves)`)
  and names at most 3 of one kind while another landmark is about as near (within 300 units); in a home over several
  cells only landmarks of the same cell count, else the area's name. `displays` lists every bookshelf, named weapon rack and
  mannequin of the home's own plugins, without categories or a set (each takes what fits it; mannequins pick a
  set), named the same way; item plaques and display cases are left to the player, and displays an upgrade
  removes are left out (`skip_displays` leaves out others, with the reason: Wuth Rein's scripted shelves, which lost a
  book in game, and a mannequin nothing in its mod enables). `landmarks` names displays and ignored containers after
  unbound furniture where no bound container is near (Winter Cove's armory), `kinds` calls an ignored container by
  another kind than its game name when that name would invite using it, and `master_name` (or `note`) fixes what the
  note says. `misc.curios` is bound wherever `misc.gems` is. A Hearthfire wing's other two
  choices (`HF_WINGS`) bind their furniture too: a category bound in several places is a fallback chain, and
  unbuilt furniture is skipped. `cells` (`build`, `mod_home`) makes a home over several cells (DESIGN 6.7); an entry's
  third item is that area's own `master`, where the home's master is not persistent (Tel Jerdein, Niflholm, Winter Cove);
  `whole_home` joins a house and its cellar or gallery (and the Hearthfire grounds) into the home's one template, under
  its own name; the cellar's or gallery's old master becomes that area's `master`, and `replaces` names the retired
  file. `RETIRED` lists the files no longer shipped: the script deletes them. `VERSIONS` holds each template's version: raise it with every change to the
  file, and update `tests/data/shipped_templates.txt` and the in-game plans that name it. The output is laid out by
  `datagen/jsonfmt.py` (`align=True`): one line per container, fields lined up in columns, like the files the
  DLL writes. `CONFLICTS` in it lists the mods that rebuild a home (the templates' `conflicts`).
- `datagen/gen_ocf_categories.py --ocf "<OCF mod folder>" [--kit "<KIT mod folder>"]` writes the OCF set,
  `dist/Data/SKSE/Plugins/DovaStash/Categories/50_OCF.json` (every category `requires` OCF.esp; journals and
  letters OCF.esp or KIT.esp), `tests/data/ocf_keywords.txt` and, with `--kit`, `tests/data/kit_keywords.txt`. It
  reads OCF's `*_KID.ini` files and fails if a category uses a keyword that OCF (or KIT) doesn't put on that record type.

Run the scripts again after changing a binding, then run `check` on `dist/Data/SKSE/Plugins/DovaStash`.
