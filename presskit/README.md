# Dova Stash Press Kit

Art and copy for the **Dova Stash** Nexus page. Everything here is loose files; nothing is zipped.

![Header](nexus/dovastash-header-1920x480.png)

## Copy-paste text

| File | Paste into |
|---|---|
| [`nexus-description.bbcode.txt`](nexus-description.bbcode.txt) | Nexus **Description** field (BBCode). Images load from this repo's `main` branch, so push before you publish. |
| [`nexus-summary.txt`](nexus-summary.txt) | Nexus **Brief overview** (350 characters at most) |
| [`nexus-file-description.txt`](nexus-file-description.txt) | Files tab: the main file's description |
| [`nexus-sticky-post.bbcode.txt`](nexus-sticky-post.bbcode.txt) | Posts tab: first comment, then pin it |
| [`nexus-article-templates.bbcode.txt`](nexus-article-templates.bbcode.txt) | "Making a home template", an article kept for later: not on the page (the description links to `tools/README.md` on GitHub instead) |
| [`nexus-fields.md`](nexus-fields.md) | Every other field of the upload form: category, tags, requirements, permissions, files, image order |

The changelog is [`../CHANGELOG.md`](../CHANGELOG.md).

## Nexus page images

Upload these on the Nexus **Images** tab. Set the thumbnail as the mod's **Primary image**; Nexus uses it
for the mod tile in search and browse.

| Image | Size | Use |
|---|---|---|
| [`dovastash-thumbnail-1280x720.png`](nexus/dovastash-thumbnail-1280x720.png) | 1280×720 | **Nexus thumbnail** (set as Primary image). Emblem and name only, readable at tile size and safe under the tile's crop. |
| [`dovastash-primary-1920x1080.png`](nexus/dovastash-primary-1920x1080.png) | 1920×1080 | Gallery: emblem, name and tagline |
| [`dovastash-gallery-how-it-works-1920x1080.png`](nexus/dovastash-gallery-how-it-works-1920x1080.png) | 1920×1080 | Gallery: the three steps |
| [`dovastash-gallery-menu-1920x1080.png`](nexus/dovastash-gallery-menu-1920x1080.png) | 1920×1080 | Gallery: one key, the 2.0 Prisma UI hotkey cards for the home, a container and a display |
| [`dovastash-gallery-templates-1920x1080.png`](nexus/dovastash-gallery-templates-1920x1080.png) | 1920×1080 | Gallery: a template applied to a home's chests (Breezehome's counts from `dist/`) |
| [`dovastash-gallery-homes-1920x1080.png`](nexus/dovastash-gallery-homes-1920x1080.png) | 1920×1080 | Gallery: the 19 included templates, one per home, and how to set up any other home (generated from `dist/`) |
| [`dovastash-gallery-displays-1920x1080.png`](nexus/dovastash-gallery-displays-1920x1080.png) | 1920×1080 | Gallery: displays, mannequins and the workbench |
| [`dovastash-gallery-categories-1920x1080.png`](nexus/dovastash-gallery-categories-1920x1080.png) | 1920×1080 | Gallery: the default categories |
| [`dovastash-features-1200x700.png`](nexus/dovastash-features-1200x700.png) | 1200×700 | Gallery (optional): the six key features |
| [`dovastash-header-1920x480.png`](nexus/dovastash-header-1920x480.png) | 1920×480 | Nexus page header slot |
| [`dovastash-header-card.png`](nexus/dovastash-header-card.png) | 1976×536 | Description: the banner as a card |
| [`dovastash-how-it-works-card.png`](nexus/dovastash-how-it-works-card.png) | 1976×1136 | Description: the three steps as a card |
| [`dovastash-features-card.png`](nexus/dovastash-features-card.png) | 1244×744 | Description: the six key features as a card |
| [`dovastash-social-1280x640.png`](nexus/dovastash-social-1280x640.png) | 1280×640 | GitHub: Settings → Social preview |

<p>
  <img src="nexus/dovastash-thumbnail-1280x720.png" width="49%">
  <img src="nexus/dovastash-primary-1920x1080.png" width="49%">
  <img src="nexus/dovastash-gallery-how-it-works-1920x1080.png" width="49%">
  <img src="nexus/dovastash-gallery-menu-1920x1080.png" width="49%">
  <img src="nexus/dovastash-gallery-templates-1920x1080.png" width="49%">
  <img src="nexus/dovastash-gallery-homes-1920x1080.png" width="49%">
  <img src="nexus/dovastash-gallery-displays-1920x1080.png" width="49%">
  <img src="nexus/dovastash-gallery-categories-1920x1080.png" width="49%">
</p>

![Features](nexus/dovastash-features-1200x700.png)

## Description section headers

The BBCode file already uses these. They are 1244×156 cards with the emblem as a left-aligned bullet, plus a 1200×40 divider: the frameless
mark as a small bullet with a hairline rule on each side, like iharvest-ng's (and a transparent
divider for non-black backgrounds).

The description follows the iharvest-ng layout: a centred intro and a `[line]` under the banner,
each header wrapped in `[center]`, bold sub-headings with lists under How it works and Installation,
and a Support section with what to put in a bug report.

Everything the description embeds is a **card**, with the same geometry as iharvest-ng's: the art keeps its full size
(1200×112, 1920×480…) as a black card with rounded corners, a hairline gray edge and a soft shadow, on a transparent
canvas that is 22 px larger on every side (28 px for 1920-wide art). It sits on the Nexus page's gray instead of as a
hard black box. `frame()` in `render.py` sets this up; any page renders as a card with `?frame=<margin>`.

![Features](nexus/section-01-features.png)
![How it works](nexus/section-02-how-it-works.png)
![Templates](nexus/section-03-templates.png)
![Requirements](nexus/section-04-requirements.png)
![Installation](nexus/section-05-installation.png)
![Configuration](nexus/section-06-configuration.png)
![Compatibility](nexus/section-07-compatibility.png)
![Template authoring](nexus/section-08-template-authoring.png)
![FAQ](nexus/section-09-faq.png)
![Permissions](nexus/section-10-permissions.png)
![Credits](nexus/section-11-credits.png)
![Changelog](nexus/section-12-changelog.png)
![Support](nexus/section-13-support.png)
![Divider](nexus/dovastash-divider-transparent-1200x40.png)

## Feature icons

256×256, a 2 px stroke. Show them at 256 or 128 px, never smaller. Not used on the page right now
(the features image covers them). They're here for a README, articles or a later description.

<p>
  <img src="nexus/icon-any-home-256.png" width="96"> <img src="nexus/icon-auto-sort-256.png" width="96">
  <img src="nexus/icon-templates-256.png" width="96"> <img src="nexus/icon-learns-256.png" width="96">
  <img src="nexus/icon-safe-256.png" width="96"> <img src="nexus/icon-menu-256.png" width="96">
  <img src="nexus/icon-vr-256.png" width="96"> <img src="nexus/icon-export-256.png" width="96">
  <img src="nexus/icon-hotkey-256.png" width="96"> <img src="nexus/icon-displays-256.png" width="96">
  <img src="nexus/icon-mannequin-256.png" width="96"> <img src="nexus/icon-workbench-256.png" width="96">
</p>

## Logo files

| File | Notes |
|---|---|
| [`logo/dovastash-logo-1024.png`](logo/dovastash-logo-1024.png) | Emblem on black |
| [`logo/dovastash-logo-512.png`](logo/dovastash-logo-512.png), [`logo/dovastash-logo-256.png`](logo/dovastash-logo-256.png) | Avatar / icon sizes (256 has heavier strokes) |
| [`logo/dovastash-logo-transparent.png`](logo/dovastash-logo-transparent.png) | White emblem, transparent background |
| [`logo/dovastash-logo-transparent-192.png`](logo/dovastash-logo-transparent-192.png), [`logo/icon/dovastash-icon-transparent-48.png`](logo/icon/dovastash-icon-transparent-48.png) | The same, at the sizes the Prisma UI menus show it (copied to `dist/Data/PrismaUI/views/DovaStash/img/logo.png` and `logo-small.png`) |

The transparent file is light artwork. Place it only on dark backgrounds.

<img src="logo/dovastash-logo-512.png" width="160">

## In-game screenshots

Dova Stash 2.0.0 in Hendraheim, set up from its included template (Skyrim AE, Prisma UI, QuickLoot IE, the player's
own UI skin and ENB). The root `README.md`, the Nexus gallery and
the Nexus description show all of them (the description embeds them as they are, not as cards).

Each has the art set laid over it: the emblem and wordmark, a Cinzel title and Jost caption on a bottom shade, and each
feature marked with a dot (or a thin rail along a group), a straight leader and a black label chip. The picture itself is a real capture,
cropped and brightened a little (`lift`). The clean 3440×1440 capture behind `dovastash-ingame-<name>` is
`reference/ingame-<name>.jpg`.

| Image (1920×1080) | Shows |
|---|---|
| [`dovastash-ingame-home-1920x1080.png`](in-game-examples/dovastash-ingame-home-1920x1080.png) | The master in Hendraheim's bedroom. No menu: the room as the player sees it (third person) |
| [`dovastash-ingame-menu-1920x1080.png`](in-game-examples/dovastash-ingame-menu-1920x1080.png) | The home's hotkey card: Deposit, Sort all, Restock, Open, **Manage home** |
| [`dovastash-ingame-container-1920x1080.png`](in-game-examples/dovastash-ingame-container-1920x1080.png) | A container's hotkey card with its category chips, and the native prompt naming what belongs in it |
| [`dovastash-ingame-picker-1920x1080.png`](in-game-examples/dovastash-ingame-picker-1920x1080.png) | The category picker: search, **Advanced** and the groups |
| [`dovastash-ingame-quickloot-1920x1080.png`](in-game-examples/dovastash-ingame-quickloot-1920x1080.png) | The category icons bottom right and the **Stash** button |
| [`dovastash-ingame-filled-1920x1080.png`](in-game-examples/dovastash-ingame-filled-1920x1080.png) | Mannequins and weapon plaques after one Deposit |
| [`dovastash-ingame-mannequin-1920x1080.png`](in-game-examples/dovastash-ingame-mannequin-1920x1080.png) | A mannequin's hotkey card: Dressing and Wears |
| [`dovastash-ingame-rack-1920x1080.png`](in-game-examples/dovastash-ingame-rack-1920x1080.png) | A weapon rack's hotkey card: what it takes and what it holds |
| [`dovastash-ingame-manager-1920x1080.png`](in-game-examples/dovastash-ingame-manager-1920x1080.png) | Manage home, **Containers** tab |
| [`dovastash-ingame-keep-1920x1080.png`](in-game-examples/dovastash-ingame-keep-1920x1080.png) | Manage home, **Home** tab: Keep and Restock rules |
| [`dovastash-ingame-search-1920x1080.png`](in-game-examples/dovastash-ingame-search-1920x1080.png) | Spotlight search for "sword": where swords go, missing uniques, swords on display |
| [`dovastash-ingame-settings-1920x1080.png`](in-game-examples/dovastash-ingame-settings-1920x1080.png) | **Settings** tab, Hotkey page |

<p>
  <img src="in-game-examples/dovastash-ingame-home-1920x1080.png" width="49%">
  <img src="in-game-examples/dovastash-ingame-menu-1920x1080.png" width="49%">
  <img src="in-game-examples/dovastash-ingame-container-1920x1080.png" width="49%">
  <img src="in-game-examples/dovastash-ingame-picker-1920x1080.png" width="49%">
  <img src="in-game-examples/dovastash-ingame-quickloot-1920x1080.png" width="49%">
  <img src="in-game-examples/dovastash-ingame-filled-1920x1080.png" width="49%">
  <img src="in-game-examples/dovastash-ingame-mannequin-1920x1080.png" width="49%">
  <img src="in-game-examples/dovastash-ingame-rack-1920x1080.png" width="49%">
  <img src="in-game-examples/dovastash-ingame-manager-1920x1080.png" width="49%">
  <img src="in-game-examples/dovastash-ingame-keep-1920x1080.png" width="49%">
  <img src="in-game-examples/dovastash-ingame-search-1920x1080.png" width="49%">
  <img src="in-game-examples/dovastash-ingame-settings-1920x1080.png" width="49%">
</p>

Crops, copy and callout positions are in `SHOTS` in `src/ingame.html` (boxes in the 3440×1440
source pixels, labels in output pixels). They are in color, so `--check-gray` skips them and the
size cap is Nexus's 8 MB instead of 1.5 MB. The overlay itself keeps to the palette below.

## Not on the page: the editor

The Dova Stash Editor is paused and not part of the 2.0.0 release, so nothing on the Nexus page (text, images, articles,
the zip) mentions it.

## Style

| Token | Value | Use |
|---|---|---|
| Background | `#000000` | Every canvas (description cards: a black card on a transparent canvas) |
| Card edge | `#343434` outside, `#212121` inside, 1 px each; radius = margin − 2 px | The edge around description cards |
| Foreground | `#ffffff` | Wordmark, titles, icons, emblem |
| Grays | `#d4d4d4` `#9c9c9c` `#6a6a6a` `#3c3c3c` `#1e1e1e` | Taglines, captions, quiet labels, rules, faint separators |
| Type | Cinzel (titles), Jost (text) | Wide-tracked capitals; both SIL OFL, in `src/fonts/` |

Black, white and neutral grays only: `render.py --check-gray` fails on any colored pixel. Keep it
minimal: no taglines, version tags, ornaments or game assets. The emblem (a longhouse gable over a
three-bay chest) is original and not based on any Bethesda or Skyrim logo.

## Rebuild

Requires Windows, Python 3.10 or later (standard library only), and Microsoft Edge.

```powershell
python -I presskit/src/render.py --check-gray   # every image into nexus/, logo/ and in-game-examples/, verified
python -I presskit/src/render.py section-        # only images whose name contains a filter
```

Image copy and layout live in `presskit/src/*.html`. The script regenerates `src/data.js` from
`dist/Data/SKSE/Plugins/DovaStash`, so the homes, templates and categories galleries always match what ships. The features image's template count (`features.html`)
and the copy in `nexus-*` are typed by hand: change them with it.
It then screenshots each page with headless Edge and checks size, transparency and color. Change
the pages, rebuild, and commit the PNGs. Nexus loads the description images from `main`.

The artwork shares the repository license (`LICENSE`). The fonts keep their SIL Open Font License 1.1;
the license files sit next to them.
