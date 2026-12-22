# Nexus page fields: Dova Stash

Values for every field of the mod page, [mod 194856](https://www.nexusmods.com/skyrimspecialedition/mods/194856) for
**Skyrim Special Edition**. Every text file
in `presskit/` is ready to paste as it is: the description loads its images from this repository's
`main` branch, so push the release to `main` before you publish. The current release is **2.0.0** (the version in `CMakeLists.txt`, `project(... VERSION x.y.z)`); use
that wherever a version is asked for.

## 1. Mod details

| Field | Value |
|---|---|
| Game | Skyrim Special Edition |
| Mod name | `Dova Stash - Item Sorting Framework` |
| Version | `2.0.0` |
| Author | your Nexus user name (credited as the creator) |
| Category | **Gameplay** (see below) |
| Language | English |
| Adult content | **No** |
| Brief overview (summary) | contents of `nexus-summary.txt` (the limit is 350 characters) |
| Detailed description | contents of `nexus-description.bbcode.txt` |
| Primary image | `dovastash-thumbnail-1280x720.png` |
| Is this a translation? | No |
| Uses assets from other mods? | No. The API headers built in (Prisma UI's; QuickLoot IE's, MIT) are code, not assets, and are credited. |

Name check (DESIGN §15 #8), 2026-12-21: no other mod named "Dova Stash", "DovaStash", "Dova's Stash" or "Dovah Stash" on
Nexus for Skyrim, Skyrim SE or Skyrim VR.

### Category choice: Gameplay

The mod page uses **Gameplay**: Dova Stash is a gameplay system that works in any home, not a house. **Player Homes**
was the other candidate; use it if a moderator asks.

### AI declaration

| Field | Value |
|---|---|
| Mod content | AI assisted |
| Media | AI-generated |
| Describe how AI assisted you | the text below |

```
The mod's code, home templates, tests and page text were written with AI coding agents (Claude Code and Codex) under my direction. I set the design and decided the features. Page images are laid out in HTML by the same agents and rendered from it.
```

## 2. Tags

Nexus offers a fixed tag vocabulary, so pick the closest available match for each of these. In order
of importance:

1. SKSE (SKSE plugin)
2. Player Home
3. Storage / Containers
4. Sorting / Inventory
5. Quality of Life
6. Hearthfire
7. Creation Club
8. VR
9. ESP-less / No plugin (if offered)
10. Open source (if offered)
11. Utility

Leave out: Lore-friendly (the mod adds no content), Immersion, Adult.

## 3. Requirements tab

**Nexus requirements**

| Mod | Note |
|---|---|
| Address Library for SKSE Plugins (32444) | SE and AE. Required. |
| VR Address Library for SKSEVR (58101) | VR only. Required on VR instead of Address Library. |
| Prisma UI (148718) | Required. Every Dova Stash menu and setting. Without it, Dova Stash says so; quick keys and sorting still work. |
| QuickLoot IE (120075) | Optional. Category icons and where each item goes, in QuickLoot. |
| Object Categorization Framework (81469) | Optional. Enables 79 finer categories (spell tomes by school, journals, letters, maps...); config already bundled. |

**Off-site requirements**

| Name | URL | Note |
|---|---|---|
| SKSE64 / SKSEVR | https://skse.silverlock.org/ | Required. Use the build that matches your game version. |

**DLC requirements:** none. The base game is enough. Templates are only offered when their plugins are
loaded. Every SSE/AE install includes Hearthfire and Dragonborn, and Creation Club templates appear
only for content the player owns.

**Mods requiring this:** none at release; Nexus fills this list in automatically. Community template
packs should list Dova Stash as a Nexus requirement with the note *"Templates for Dova Stash"*.

## 4. Permissions and credits

Dova Stash is **GPL-3.0-or-later**. The GPL grants these permissions and does not allow extra
restrictions to be added (GPL-3 §10), so every Nexus toggle maps to **allowed, with the GPL conditions**:

| Nexus permission | Setting | Why |
|---|---|---|
| Upload permission | Allowed to upload to other sites, with credit | GPL §4 to 6: redistribution is allowed if the license and the source travel with it |
| Modification permission | Allowed to modify and release, with credit | GPL §5: modified versions must stay GPL-3.0-or-later |
| Conversion permission | Allowed to convert to other games, with credit | Counts as a modification under the GPL |
| Asset use permission | Allowed to use in other mods, with credit | Any derivative must be GPL-3.0-or-later |
| Asset use in mods/files being sold | Allowed | The GPL permits selling, provided source and license come along. Choosing "No" would add a restriction the GPL forbids. |
| Asset use in mods/files earning Donation Points | Allowed | Same reason |
| Donation Points for this mod | Your choice | |

**Custom permission instructions (paste into the form):**

```
Dova Stash is free software, licensed GPL-3.0-or-later (https://www.gnu.org/licenses/gpl-3.0.html).
You may re-upload, modify, translate, port and include it in other works, provided that:
- your version is also licensed GPL-3.0-or-later,
- you provide the complete corresponding source code (or a link to it) with any binary you distribute,
- you keep the copyright and license notices and credit the original author.
Source code: https://github.com/Kexodus/DovaStash
The vendored Prisma UI API header comes from PrismaUI-SKSE/framework; the QuickLoot IE API header is MIT.
Templates and category files you make yourself are your own work and you may license them however you like.
```

> **GPL source obligation:** met by the public repository,
> [github.com/Kexodus/DovaStash](https://github.com/Kexodus/DovaStash), which the description links to.

**Credits (form field):**

```
SKSE team - Skyrim Script Extender
CommonLibSSE-NG: Ryan McKenzie (CommonLibSSE), CharmedBaryon (NG), alandtse and contributors (CommonLibVR ng branch)
meh321 - Address Library for SKSE Plugins; the VR Address Library maintainers
PrismaUI-SKSE - Prisma UI and its API, which draw the menus
Miss Corruption, AtomCrafty, Faen - QuickLoot IE and its API
Eddoursul - Stash Organizer (Fallout: New Vegas), the inspiration for this mod
spdlog, nlohmann/json, SimpleIni, MinHook, Catch2
Fonts: Cinzel, Jost (SIL Open Font License)
```

## 5. Files tab: main file

2.0.0 is the mod's first file on Nexus. Earlier versions were GitHub pre-releases and never uploaded here, so there is nothing to
update, replace or archive.

One file per release: the installable zip, with short notes. No optional, debug-symbol or patch downloads.

| Field | Value |
|---|---|
| File name | `Dova Stash` |
| Version | `2.0.0` |
| Category | **Main Files** |
| New version of an existing file? | No (first upload) |
| Archive | `DovaStash-2.0.0.zip`, built by `cmake --build --preset plugin-release --target DovaStash_package` into `build/release/` (docs/BUILDING.md, Release) |
| File description | contents of `nexus-file-description.txt` |
| Requirements popup | On (it shows the requirements tab at download) |
| Mod manager download | On |

**Archive layout.** `SKSE/`, `Interface/` and `PrismaUI/` at the top, with no wrapping folder, so it maps onto `Data/`
(`src/plugin/cmake/Package.cmake`):

```
Interface/DovaStash/logo-icon.dds                (the master's icon over containers and in QuickLoot)
Interface/DovaStash/mark-*.dds                   (display kind icons for Mark in the world)
PrismaUI/views/DovaStash/*                       (the menus: index.html, app.js, style.css, img/, lib/, fonts/)
SKSE/Plugins/DovaStash.dll, DovaStash.pdb
SKSE/Plugins/DovaStash.ini.default             (the plugin creates DovaStash.ini from it on the first start)
SKSE/Plugins/DovaStash/Categories/00_Default.json, 50_OCF.json   (50_OCF: only with OCF.esp loaded)
SKSE/Plugins/DovaStash/SelfSorting/00_Default.json
SKSE/Plugins/DovaStash/Templates/Vanilla/*.json        (10 files: 7 vanilla and Dragonborn, 3 Hearthfire)
SKSE/Plugins/DovaStash/Templates/CreationClub/*.json   (9 files)
```

The Dova Stash Editor is not part of this release: the zip has no `Tools/` folder, and no text or image of the
page mentions it. The OCF category set is in the zip (`Categories/50_OCF.json`): it loads only with OCF.esp (or
KIT.esp) in the load order.

## 6. Images

Upload order, Images tab (1 to 9 in `presskit/nexus/`, 10 to 21 in `presskit/in-game-examples/`):

| # | File | Where it's used |
|---|---|---|
| 1 | `dovastash-thumbnail-1280x720.png` | **Primary image**: the mod tile in search and browse. Emblem and name only, readable at tile size and safe under the tile's crop |
| 2 | `dovastash-primary-1920x1080.png` | Gallery: emblem, name and tagline |
| 3 | `dovastash-gallery-how-it-works-1920x1080.png` | Gallery |
| 4 | `dovastash-gallery-menu-1920x1080.png` | Gallery: one key, the 2.0 Prisma UI hotkey cards (home, container, display) |
| 5 | `dovastash-gallery-templates-1920x1080.png` | Gallery |
| 6 | `dovastash-gallery-homes-1920x1080.png` | Gallery |
| 7 | `dovastash-gallery-displays-1920x1080.png` | Gallery: displays, mannequins, workbench |
| 8 | `dovastash-gallery-categories-1920x1080.png` | Gallery |
| 9 | `dovastash-features-1200x700.png` | Gallery (optional) |
| 10 | `dovastash-ingame-home-1920x1080.png` | Gallery and description: in-game screenshot, "One chest for everything" |
| 11 | `dovastash-ingame-menu-1920x1080.png` | Gallery and description: in-game screenshot, "One key" |
| 12 | `dovastash-ingame-container-1920x1080.png` | Gallery and description: in-game screenshot, "Any container" |
| 13 | `dovastash-ingame-picker-1920x1080.png` | Gallery and description: in-game screenshot, "Choose a category" |
| 14 | `dovastash-ingame-quickloot-1920x1080.png` | Gallery and description: in-game screenshot, "Works with QuickLoot IE" |
| 15 | `dovastash-ingame-filled-1920x1080.png` | Gallery and description: in-game screenshot, "Displays fill themselves" |
| 16 | `dovastash-ingame-mannequin-1920x1080.png` | Gallery and description: in-game screenshot, "Mannequins" |
| 17 | `dovastash-ingame-rack-1920x1080.png` | Gallery and description: in-game screenshot, "Racks and plaques" |
| 18 | `dovastash-ingame-manager-1920x1080.png` | Gallery and description: in-game screenshot, "The whole home" |
| 19 | `dovastash-ingame-keep-1920x1080.png` | Gallery and description: in-game screenshot, "Keep and restock" |
| 20 | `dovastash-ingame-search-1920x1080.png` | Gallery and description: in-game screenshot, "Find anything" |
| 21 | `dovastash-ingame-settings-1920x1080.png` | Gallery and description: in-game screenshot, "Every setting in game" |

**Embedded in the description only.** Don't put these in the gallery, because they would clutter it.
The description already loads them from GitHub:

- `dovastash-header-card.png`, `dovastash-how-it-works-card.png` and `dovastash-features-card.png`:
  the banner, the steps and the features as cards (rounded corners, a hairline edge, a soft shadow,
  same sizes as iharvest-ng's), so they sit on the page instead of as hard black boxes. The section
  headers are cards too.
- `dovastash-divider-transparent-1200x40.png`: the closing divider above the GitHub link, the
  frameless mark between two hairline rules.
- `section-01-features.png` to `section-13-support.png`: all 13 section headers.

**Not used on the mod page:**

- `presskit/logo/dovastash-logo-*.png`: your Nexus profile or collection thumbnails and forum
  signatures.
- `icon-*-256.png`: available for a GitHub README, articles or a later description revision.
- `dovastash-social-1280x640.png`: the GitHub repository's social preview (Settings → Social preview).

If the form offers a page header or banner image, use `dovastash-header-1920x480.png`.

## 7. Posts tab: pinned post

Post the contents of `nexus-sticky-post.bbcode.txt` as the first comment, then **Pin** it ("Sticky").
Title, if one is asked for: `Bug reports: please read before posting`.

## 8. Articles / Docs: none

The page has no article (the old "Template Authoring" one covered the editor; deleted 2026-12-22).
`nexus-article-templates.bbcode.txt` ("Making a home template") is kept here; post it only when asked. The description's *Template authoring* section links to `tools/README.md` on GitHub.
