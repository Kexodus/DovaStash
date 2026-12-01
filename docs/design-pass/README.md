# Design pass, 2026-10-28: unslop-ui and impeccable

The editor checked against the two design skills the repo carries under `.claude/skills/` (`unslop-ui` and
`impeccable`; the rules they settled are in `docs/EDITOR-UX.md` §3.5). The window at 1600 x 900, 100 % text, taken
with `--screenshot` the way the guide's figures are (`presskit/guide/README.md`).

What changed:

- **Rail status**: a pill on every row (*shipped*, *draft*) became a 6 px dot and a muted word.
- **Counts**: the drawer tabs' filled pills (*46 of 52*, *6*, *3*) and the filter button's count became plain text.
- **Tables**: *Height (m)* and *Items* right-aligned with their headers; a hairline between rows instead of
  alternating bands.
- **Grid**: inputs 30 to 32 px, toolbar 34 to 36, title row 42 to 44, chips 22 to 24, item spacing 8/6 to 8/4.
- **Column filters**: the tab row's quick-filter chips became funnel filters in the column headers (Kind, Role,
  Notes; Kind, Used; Fill), the way a data grid filters; the tab row keeps only the count and the *Filter rows* box.
- **Design judge** (`tools/devcycle/design-judge.js`: impeccable's Assessment A plus the unslop checklist, Opus
  agents): 7/10 at the start, 10/10 after 19 rounds and 107 fixes. The first rounds: accepted Draft suggestions
  show a check with a legend under the head; Selection's category chips show names; one framed `Button` for panel
  actions, *Remove from the template* alone in the error colour; chevron dropdowns; number headers flush right;
  a muted local-id Reference column; the Kind filter opens upward in short tables; a plate behind the hint line;
  a quill Draft icon; the plan legend lists every colour it draws, its scale bar reads in metres; a viewport floor
  keeps the home the hero at 1366x768 at 150 % text. Then grid and keyline alignment across the rail, inspector,
  drawer, status row and Setup, and last the wording of counts so each says what and where it counts (*Containers
  46*, *20 accepted of 52*, an off-home container reads *outside* once). Skipped on purpose: a gray fill ramp and
  flattening one-home mod groups.
- **The 10/10 was premature** (2026-10-29): the judge scored still screenshots only. Typing in the rail's search
  until a home's *All cells...* row ended the list raised a Dear ImGui error box, the title row still wore a status
  pill, and a search with no match left the rail blank. All three are fixed; every run now logs ImGui errors and a
  screenshot run fails on one (exit 5); the judge's set has six interaction states (searches, a popover, a narrow
  window) and an ImGui error caps its score at 5.

| | Before | After |
|---|---|---|
| Start panel | ![](before/start.png) | ![](after/start.png) |
| Selection | ![](before/selection.png) | ![](after/selection.png) |
| Containers table | ![](before/containers.png) | ![](after/containers.png) |
| Containers, Kind filter open | | ![](after/containers-filter.png) |
| Draft all homes | ![](before/drafts.png) | ![](after/drafts.png) |

Retake, from the repo root with the editor built (`cmake --build --preset editor-release`):

```powershell
$env:DOVASTASH_EDITOR_STATE = "$env:TEMP\ds-design-pass-state.json"
$exe = 'build\editor\editor\Release\DovaStashEditor.exe'
$mo2 = @('--mo2', 'E:\modding\Kexodus Skyrim', '--profile', 'Dova Stash Testing', '--gui', '--window', '1600x900')
$ald = @('--home', 'Aldamar')
$out = 'docs\design-pass\after'
& $exe @mo2 --screenshot "$out\start.png"
& $exe @mo2 @ald --tab 3d --select 'Eli_Druid Home.esp|0x00000B1B' --screenshot "$out\selection.png"
& $exe @mo2 @ald --tab containers --select 'Eli_Druid Home.esp|0x00000B1B' --screenshot "$out\containers.png"
& $exe @mo2 @ald --tab containers --popover kind --screenshot "$out\containers-filter.png"
& $exe @mo2 --drafts @ald --inspector draft --screenshot "$out\drafts.png"
```

Take `start.png` first with a fresh state file: the draft runs leave an *In progress* row behind.

## Second pass, 2026-10-30: using it, not judging stills

The first pass made the editor look right in screenshots; using it showed what was still wrong. This pass drove the
window with `--drive` (EDITOR.md §9): select a container, a rack, a mannequin, change their roles, open the category
picker, undo, go from one cell to another and back, switch homes with changes. The rules it settled are the second
list in `docs/EDITOR-UX.md` §3.5, drawn from editor guidelines (Unity's editor HIG, Microsoft's Windows controls,
Nielsen Norman Group on toggles, Blender's and Figma's property panels).

What changed:

- **Role is a choice, not a button.** *Make master* / *Not the master*, the *Ignored* and *Sell chest* checkboxes
  and *Remove from the template* became one *Role* list (Sorted, Master, Area master, Sell chest, Off-limits, Not
  listed), each with a line saying what it does; a display is *Filled* or *Not used*. Choices a respawning
  container can't take stay greyed with the reason. Making a chest the master no longer drops its label,
  categories and note.
- **Paint went.** A category brush that toggled on each click took categories away as often as it gave them, and
  did nothing multi-select and *Give all of them* don't.
- **The record folds away.** The monospace reference block moved under *Record details*, closed; the role comes
  first.
- **Clickable in 3D.** With the roof drawn, nothing could be picked from the overview. Containers are coloured by
  category from the start, and a tinted box is clicked through the roof.
- **Category picker**: names first, ids muted, ticks on the ones already there; Enter takes the first match (it used
  to add the typed text as an invalid chip); the popup no longer jumps from above the field to below it.
- **One Save.** The Template panel's footer (*Save*, *Save as...*, *Copy JSON*) and its JSON expander went; *Save as...*
  and *Copy JSON* are in the ≡ menu. Switching homes with a changed template file offers *Save and open*.
- **Undo back to clean is clean**: the unsaved dot no longer stays after undoing every change.
- **Layout**: the drawer sits under the viewport only; the inspector keeps the full height.
- **Words**: *off* → *rebuilt*; *Used yes* → *Filled with: best fit*; *ignored* → *off-limits*; the Doors table names
  places (*Lakeview Manor, Cellar*, *Grounds: Skyrim (-3, -18)*) instead of EditorIDs; the title row says *Lakeview
  Manor · Cellar*; *comes with its parent* → *comes with an upgrade*.
- **Less noise**: the empty Selection panel's three buttons became one next step as a link; *Draft ▾* lost the three
  entries the Draft panel already has; tables lost the hover tooltips that restated the click; *3D | Plan* and
  *Save* hide with no home open; the armor-set list hides one-piece "sets" until you search; Esc closing a popover
  no longer also clears the selection.

| | Before | After |
|---|---|---|
| A container (the master) | ![](before2/container.png) | ![](after2/container.png) |
| A weapon rack | ![](before2/display.png) | ![](after2/display.png) |
| Template panel | ![](before2/template.png) | ![](after2/template.png) |
| No home open | ![](before2/start.png) | ![](after2/start.png) |
| Category picker, `pot` typed | | ![](after2/category-picker.png) |
| Another home, with changes | | ![](after2/switch-home.png) |
| Doors of a home over three cells | | ![](after2/doors.png) |

The *after* shots are frames of a `--drive` session on the Default profile (Breezehome rebuilt by Wynter's
Breezehome Redux, Lakeview Manor); the *before* ones are `--screenshot` runs of the same homes.

## Third pass, 2026-10-30: unslop (by @heydamir)

[unslop](https://github.com/heydamir/unslop) by Damir Sokolovsky ([@heydamir](https://x.com/heydamir)), CC BY 4.0,
vendored unmodified under `.claude/skills/unslop/` (its `SOURCE.md` names the commit). Its audit (`references/signs.md`)
over the live editor found a screen that was mostly designed, so it ran in its polish mode: the direction is the brand
in the root `DESIGN.md`, the palette, type and layout stay, only the signs it found change. The list and what each became
are in `docs/EDITOR-UX.md` §3.5 (*Third pass*). In short:

- **Type**: section heads in sentence case, body size, untracked (*Role*, *Areas*, *In progress*); the tracked Cinzel
  capitals stay the wordmark's.
- **Colour**: *shipped* lost its blue dot, so the rail's colour marks only drafts, rebuilt homes and yours.
- **Copy**: one-sentence captions, tips and dialog lines lost their trailing period.
- **Spacing**: a mod's group sits closer to its own homes than to the group above; the start panel's rule ends with
  its table; a saved path is one line (*Dova Stash Templates · Kexodus.json*, the path in the tooltip).
- **Details**: the start cards' shortcuts are keycaps; table text ends in "..." at its column's edge; the Containers,
  Displays and Doors rows lost the icon their Kind column already gives; one empty look for the inspector's panels;
  *Pick anything* has its icon (and shows it alone in a narrow view); the multi-select chips name their categories.
- **Signature**: a category chip carries a dot in its category's colour, the tint its containers take in the view.
- **Fixed on the way**: the scrolled Template panel drew the Note box's padding band above the tabs; the Colours
  legend takes three columns past 24 categories, so Lakeview's 34 stay inside the window.

| | Before | After |
|---|---|---|
| Start | ![](before3/start.png) | ![](after3/start.png) |
| A container and the Containers table | ![](before3/select.png) | ![](after3/select.png) |
| Template panel (Lakeview Manor) | ![](before3/template.png) | ![](after3/template.png) |
| Three selected, a narrow window | | ![](after3/multi-narrow.png) |
| Colours by category, 34 categories | | ![](after3/colours.png) |

The *before* shots are the user guide's captures of the same commands (the Template one at 1600×1200); the *after*
ones are `--screenshot` and `--drive` runs on the *Dova Stash Testing* profile.

## Design judge by use (2026-11-08 onward)

The fourth pass is not a set of stills. Testers drive every feature of the editor through `--drive` and a judge
scores what they lived through (`docs/DEV-CYCLE.md`, "Design judge"; run `wf_29afb603-756`). Their shots and each
fixer's replays are under `build/design-judge/u<N>/` and `u<N>/fix/` (build output, not kept in the repo). Round 1:
4/10, 63 issues, among them a crash on *Draft again*; round 2: 5/10, 43 issues. The changes are in the changelog's
editor section.
