# Dova Stash

Auto-sorting loot storage for **any** Skyrim player home: vanilla, Creation Club or mod-added.
Point at a chest, press a key, and your haul goes where it belongs. Per-home **templates** mean popular
homes work with zero setup.

An SKSE plugin built on CommonLibSSE-NG with Address Library. One DLL covers SE 1.5.97, AE 1.6.x and VR (experimental: keyboard hotkey).
No ESP is needed.

> Status: **2.0.0** (menus on Prisma UI) is being tested for release; 1.0.0 is on Nexus Mods. Unit tests and an unattended in-game suite cover sorting,
> templates, displays and Restock; VR stays experimental.

## Features
- **Any home:** eligibility comes from runtime safety checks (ownership, respawning containers), not a whitelist.
- **Category sorting:** 39 default categories in 7 groups (the log counts 46: groups included) defined in JSON, driven by keywords, so items distributed by KID sort correctly.
  With Object Categorization Framework installed, 79 finer ones appear by themselves (spell tomes by school, journals,
  letters, maps...). Your own filters (a category, a name, a keyword...) are built in the category picker.
- **Learns as you go:** put an item in a chest once, and that chest becomes its home. Enchanted variants
  count as the item they are made from; a learn can be undone for a few seconds; and after a few learned
  items of one kind, Dova Stash asks once whether the whole category should go there.
- **Fills your displays:** turn a weapon rack, mannequin, bookshelf or item plaque (dragon priest masks, claws,
  Elder Scrolls) on with the hotkey, pick the weapon, armor or book categories it takes, and Deposit puts your
  best matching gear and books on it, as if placed by hand. A bookshelf gets as many books as it holds, never
  more. Works in any home. Pick which kinds fill (weapon racks, mannequins, item plaques, display cases,
  bookshelves, plus **Uniques**: every plaque and display case made for its own items, filled in any home without
  turning it on) in Settings, or per home on the Displays page; off, you dress them yourself. A display you dress by
  hand is learned: Dova Stash keeps it as you placed it, and *Put back* restores it.
- **Dresses your mannequins:** each wears your best matching armor set, or one you pick from a searchable
  index of every set in your load order, modded sets included.
- **Restocks you:** set restock targets ("10 health potions", "50 steel arrows") and every Deposit
  tops you back up to it from the home's containers, the most valuable copies first and never more; so does leaving
  the home, or taking a door you marked *Restock when used* (the hotkey at the door), and *Restock* is in the hotkey
  menu too.
- **Materials at the workbench:** at a home's forge, smelter, tanning rack, cooking pot or alchemy lab, you
  craft from what the home's containers hold, without moving anything when you sit down (no lag with big
  stores); each craft takes only what you lack. Enchanters bring your soul gems. Modded recipes work too.
- **A sell chest for your junk:** make any container the sell chest (Clutter goes there); nothing is sold until
  you choose *Sell now* and confirm the total (or *Look inside* first), at a merchant's price; *Buy back* undoes the last sale; stolen,
  improved, quest, worn or favorited items, soul gems you filled yourself, potions you made and what your keep rules keep never sell.
- **Quick keys:** in a home you set up, hold the hotkey: K+1 deposits, K+2 sorts everything, K+3 opens the master,
  K+4 restocks and K+5 sells, with no menu, the same numbers as the home's card (a tap of K still opens
  it). The modifier is the hotkey by default; another key, or each verb's key, can be set or turned off in Settings › Hotkey.
- **Search everything:** K+F (anywhere) opens a search bar over the game with suggestions as you type: containers,
  displays, categories with their counts, learned items, keep rules and every setting; holding K with Enter goes
  straight to where the result is kept. In the menu, one search bar after the tabs searches the tab you are on (its
  list narrows) or, with one press, every tab, greying out what doesn't match.
- **Homes over several cells:** add the cellar or the grounds outside to a home (walk out of it, press the
  hotkey: *Add this area*, give it a name), so the forge outside crafts from what is stored inside and Deposit
  works in every area. The multi-cell homes (Hearthfire, Tundra Homestead, Myrwatch) ship as one template each,
  cellar, gallery and grounds included, as do the mod homes over several cells. A cellar set up by its old template
  joins the home when you apply the new one, and the hotkey in the cellar of a home not set up yet sets up the whole
  home.
- **Templates:** a ready-made setup per home, as shareable JSON. 32 are included: 19 for every vanilla,
  Hearthfire, Dragonborn and Creation Club home (the multi-cell homes as one template each, cellar, gallery and grounds
  included) and 13 for mod homes (Pinegrove Lodge, Bal Ruhn, Wuth Rein, Ebongrove, Hydda, Black Fur Refuge,
  Sicarius' Refuge, Niflholm, Tel Jerdein, Antennaria, Winter Cove, and Unique Vampire Dens' Lost Hall and Secret
  Cellar). Most also fill the home's racks, mannequins and bookshelves, down to an exact weapon or armor set (a
  missing mod's items are skipped, the rest works); turn on any others with K. Save your own from inside the game
  (hotkey → Manage home → Home → Templates → Save as template), learned items included, to share it or to get the setup back
  after a reset.
- **Your setups live outside Data:** setups, saved templates and filters are kept in
  `Documents/My Games/Skyrim Special Edition/SKSE/DovaStash`, with their last 5 versions, so clearing MO2's
  overwrite folder or reinstalling loses nothing. A home you reset offers *Restore last setup*.
- **Never lose an item:** it preserves tempering, enchantments, names and stolen flags, and never touches
  quest, equipped or favorited items, or script tokens.
- **One in-game interface:** the hotkey opens a card for what you look at, and *Manage home* opens a manager of the
  whole home (containers, displays, learned items, templates, settings), on Prisma UI. Its colours and font follow
  your UI skin.
- **Looks like your game, not like a mod:** chests show their role in the activate prompt, QuickLoot IE shows
  what a chest holds and where the selected item goes, and icons above containers use your own SkyUI/I4 icons.
  Any skin works.

## Install and use
- **Requires** SKSE, Address Library for SKSE Plugins (VR: SKSEVR and VR Address Library) and Prisma UI (every
  menu; without it Dova Stash says so and still sorts with quick keys). Optional: QuickLoot IE.
- Install with your mod manager and launch through SKSE. There is no ESP, so it takes no load order slot.
- Walk into a home with a template and it is set up. Anywhere else, look at the chest nearest the door, press **K** and make
  it the master. Then press **K** and choose **Deposit**.
- Controller: no button by default; bind one under Settings > Hotkey > Gamepad.
- Settings: the manager's Settings tab (press **K** outside a home), or `Data/SKSE/Plugins/DovaStash.ini`. Every change
  applies without a restart. The zip ships `DovaStash.ini.default`; Dova Stash creates `DovaStash.ini` from it on
  the first start. Coming from a 0.2.x pre-release from GitHub: those kept `DovaStash.ini` in the mod folder, so if your mod
  manager replaces the folder your settings go back to the defaults once (set the hotkey again). From now on,
  updates keep them.

## Documentation
| Doc | Covers |
|---|---|
| [docs/DESIGN.md](docs/DESIGN.md) | Specification and architecture |
| [docs/BUILDING.md](docs/BUILDING.md) | Building and deploying |
| [docs/TESTING.md](docs/TESTING.md) | In-game test script |
| [tools/README.md](tools/README.md) | Template authoring with `esm_dump.py` |
| [docs/EDITOR.md](docs/EDITOR.md) | Dova Stash Editor (in development): making templates outside the game |
| [presskit/](presskit/) | Nexus Mods page copy and art (press kit) |
| [CHANGELOG.md](CHANGELOG.md) | Changes per version |

## Building
```
git clone --recursive <this repo>
cmake --preset plugin && cmake --build --preset plugin-release
```
Or in one command: `cmake --workflow --preset plugin` (also `core-tests`: configure, build and test; and `editor`).
See [docs/BUILDING.md](docs/BUILDING.md) for full instructions. You need VS 2022 and vcpkg with `VCPKG_ROOT` set.

## Dova Stash Editor (in development)
A standalone program for making home templates without the game, in one window: a rail lists every player home of
your MO2 load order under its mod (search by name or Nexus mod id); a click opens the home in a Creation Kit style
3D view or as a floor plan, with a draft already made from the home itself. Click a container, rack or mannequin to
make it the master, give it categories, ignore it or use a display, review the draft's suggestions, check, then save
the template into a "Dova Stash Templates" mod. It is not part of a release yet: the Nexus download has no
editor. Build it with `cmake --preset editor && cmake --build --preset editor-release` and run it as an MO2
executable; see [docs/EDITOR.md](docs/EDITOR.md) (§9: how to try it).

## License
GPL-3.0-or-later (see [LICENSE](LICENSE)), as required by CommonLibSSE-NG.
