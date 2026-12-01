# Dova Stash Editor: User Guide

> Not published yet. The editor is not part of the 1.0.0 release, so this guide is not in the zip, not on the Nexus
> page and not linked from it. Its text still says the editor comes with the download; that holds from the release
> that ships it.

[`DovaStashEditor-UserGuide.pdf`](DovaStashEditor-UserGuide.pdf): 20 US Letter pages for players. What the editor is
for, adding it to MO2, the window (homes rail, start panel, inspector, drawer), opening a home in the 3D view and floor
plan, setting up containers (the Role list), multi-select and undo, displays, drafts and Draft all homes, Where items go,
multi-cell homes, checking and saving, troubleshooting, and a one-page controls reference.

It uses the press kit's look (`../src/`): black, white and grays only, Cinzel titles, Jost text, the emblem as the
chapter bullet and in the running head, the line icons, and the in-game examples' callouts (corner brackets and
numbered badges) over the screenshots. The window follows the same brand (black, white and neutral grays), so the only colour in the guide is the homes themselves and the data colours in the editor's views.

| Path | What |
|---|---|
| `src/guide.html` | The pages, one `<section class="page">` each; chapter heads (`<header class="chapter-head">`) also fill the contents |
| `src/figs.js` | Each screenshot's crop, caption and callout boxes (in the screenshot's own pixels) |
| `src/guide.js` | Running head and foot, page numbers, contents, chapter heads, figures and their overlays |
| `src/guide.css`, `src/pages.css` | Palette, type, page frame; the cover, contents and page-specific pieces |
| `src/build.py` | Prints the PDF with headless Edge and checks the page count |
| `img/` | The screenshots (the window as PNG, 3D views as JPEG) |

## Rebuild the PDF

Windows, Python 3.10 or later (standard library only), Microsoft Edge:

```powershell
python -I presskit/guide/src/build.py
python -I presskit/guide/src/build.py --copy-to "E:\modding\Kexodus Skyrim\mods\Dova Stash\Tools"   # also next to the editor
```

It fails when a page overflows onto a second sheet (the PDF must have exactly one page per `<section class="page">`).
Open `src/guide.html` in Edge or Chrome to work on the layout (start the browser with
`--allow-file-access-from-files` so the line icons load).

## Retake the screenshots

Build the editor (`cmake --preset editor && cmake --build --preset editor-release`, docs/BUILDING.md), then run it
with its own state file, so your real `%LOCALAPPDATA%\DovaStashEditor\state.json` is untouched. The start panel shows
the homes in progress from that file; the guide's has four (drafted, reviewed, validated, saved) and the author
`Kexodus`: `"author": "Kexodus"` and, under `"homes"`, one entry per cell (keyed by its form, e.g.
`"Eli_Druid Home.esp|0x000009F9"`) with `name`, `stage` (1 drafted to 4 saved), `updated` and `saved`. A run writes
back to the file (opening a home marks it drafted), so copy a fresh one in before each capture. The state file also remembers the layout (rail, inspector and drawer sizes, the view); `--tab` and
`--inspector` set them for one run only.

```powershell
$env:DOVASTASH_EDITOR_STATE = "$env:TEMP\ds-guide-state.json"
$exe = 'build\editor\editor\Release\DovaStashEditor.exe'
$mo2 = @('--mo2', 'E:\modding\Kexodus Skyrim', '--profile', 'Dova Stash Testing', '--gui', '--window', '1600x900')
$wt  = @('--home', 'Whitepeak Tower')
$ald = @('--home', 'Aldamar')
$lv  = @('--home', 'Lakeview Manor')
& $exe @mo2 --screenshot start.png                                           # rail, start panel, inspector
& $exe @mo2 --window 1600x300 --mod 92177 @wt --screenshot homes-by-mod.png # the rail searched by Nexus id, the home open (its All cells... link), short so Rescan is near the top
& $exe @mo2 @wt --tab 3d --inspector selection --screenshot view3d-overview.png
& $exe @mo2 @wt --tab plan --select 'Whitepeak Tower.esp|0x00230B30' --screenshot floor-plan.png
& $exe @mo2 @wt --tab plan --colours fill --popover colours --screenshot plan-fill.png
& $exe @mo2 @wt --tab 3d --select 'Whitepeak Tower.esp|0x002270B2' --screenshot mannequin.png
& $exe @mo2 @wt --tab 3d --select 'Whitepeak Tower.esp|0x00083DAB' --screenshot rack.png
& $exe @mo2 @ald --tab 3d --select 'Eli_Druid Home.esp|0x00000B1B' --screenshot view3d-select.png
& $exe @mo2 --home 'Temple of the Venerable Ones' --tab 3d --select 'LegacyoftheDragonborn.esm|0x00247298' --screenshot role-ignored.png  # a respawning chest the draft made off-limits (none of the three homes has one)
& $exe @mo2 @ald --tab containers --select 'Eli_Druid Home.esp|0x00000B1B' --screenshot containers-table.png
& $exe @mo2 @ald --tab 3d --select 'Eli_Druid Home.esp|0x00000B57' --multi 'Eli_Druid Home.esp|0x00000ABA' --multi 'Eli_Druid Home.esp|0x00000BEA' --screenshot multi-select.png
& $exe @mo2 @ald --tab preview --screenshot preview.png
& $exe @mo2 @ald --tab 3d --colours fill --popover colours --select 'Eli_Druid Home.esp|0x00000E68' --screenshot preview-3d-fill.png
& $exe @mo2 @ald --tab 3d --colours category --popover colours --select 'Eli_Druid Home.esp|0x00000B1B' --screenshot colours-category.png
& $exe @mo2 --drafts @ald --inspector draft --screenshot drafts.png          # Draft all homes done: status words, banner, Aldamar's Draft panel
& $exe @mo2 --drafts @lv --inspector draft --screenshot drafts-multicell.png
& $exe @mo2 @lv --tab doors --screenshot doors.png
& $exe @mo2 --window 1600x1200 @lv --inspector template --screenshot template.png  # tall, so keep rules and Save to show
& $exe --mo2 'E:\modding\Kexodus Skyrim' --profile 'Dova Stash Testing' --render-cell WhiterunBreezehome --camera -600,-100,110,20,-10 --size 1600x760 --screenshot hero.png
```

`--palette` (the command palette, Ctrl+K) and `--popover <id>` (`menu`, `setup`, `switcher`, `filter`, `kind`,
`draftmenu`, `layers`, `colours`, `camera`, `templates`, `savedrafts`, `categories`) open the rest for a picture of its own, e.g. `& $exe @mo2 @ald --palette
--screenshot palette.png`.

The window captures are 1600×900 (`--window 1600x900` at 100% scaling), which `src/guide.js` assumes when a figure has
no `size`; `homes-by-mod.png` is 1600×300, `template.png` 1600×1200 and `hero.jpg` 1600×760, and say so. Callout boxes in `src/figs.js` are in
the capture's pixels, so a retaken figure gets its crop and boxes measured again. 3D captures go into `img/` as JPEG
(quality 90; `--screenshot` writes PNG, so convert those), the rest as PNG. The window parts sit at the same pixels in
every capture, so most boxes carry over between retakes; measure them again after a layout change. The second design
pass ran the inspector the full height, with the drawer under the viewport only, grew the title row and toolbar, and made
the Role a radio list, so every figure but `hero.jpg` was retaken for it (October 2026); the drawer's tables now crop to
the viewport's width (x 320 to 1220), the inspector's to x 1228 to 1592.
Callouts follow the press kit: white corner brackets, a dark halo, numbered badges, and the numbers explained under the
figure.

The guide shares the repository license (`LICENSE`); the fonts keep their SIL Open Font License 1.1 (`../src/fonts/`).
