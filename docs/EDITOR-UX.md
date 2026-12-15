# Dova Stash Editor — UX specification (the "one workspace" pass)

> Companion to `docs/EDITOR.md` (what the editor does) and `docs/DESIGN.md` (the template schema). This file
> says what the editor **looks and feels like**. When the two disagree, this file wins for the UI and
> EDITOR.md wins for behaviour. Status: specified 2026-10-13, built on branch `editor-ux`.

The in-game side of Dova Stash borrows the player's own UI so it feels like part of the game. The editor
must earn the same feeling on the desktop: **minimal chrome, the home as the hero, every power one key or
one click away**. The functionality is good; this pass is about reach, hierarchy and look.

---

## 1. Principles

1. **One job, one window.** Find a home, see it, give its chests jobs, check, save. There are no "modes":
   the start page, the home list, the drafts and the editor are panels of one workspace that never swaps out
   from under the author.
2. **The home is the hero.** The 3D view or the plan takes the largest area at all times. Chrome is one
   title row and one status row. Everything else collapses, floats over the view or lives in a popover.
3. **Progressive disclosure.** Setup, filters, layers, colours and camera are popovers. A first-time author
   sees three things: the list of homes, the home, the inspector. A power user finds the rest in one click
   or one shortcut, never by scrolling past it.
4. **Every suggestion carries its reason**, in one short line, with the full story in the tooltip. Same for
   every problem the checks find: one line, click goes to the object.
5. **Keyboard parity.** Everything in the toolbar has a key. `Ctrl+K` opens a palette that finds a home, a
   container, a category or a command by typing.
6. **Looks like the art set.** The press kit's brand (`presskit/README.md`, Style): black, white and neutral
   grays only, Cinzel capitals tracked wide for the wordmark and titles, Jost for text (the kit's own fonts,
   in the repo under the OFL), the emblem as the only ornament, no game assets. The home's own meshes as
   thumbnails are data, not decoration, and stay; so do the viewport's data colours (categories, fill, the
   see-through boxes).
7. **Terse text.** Labels are nouns, buttons are verbs, no prefixes ("Suggested categories:" is just the
   list), no sentences that restate what the control already shows. The user's rule for in-game text applies
   here too.
8. **Never lose work.** Unsaved changes are visible (a dot in the status row and in the home list), every
   destructive action asks once, undo covers every edit.

---

## 2. The workspace

```
+------------------------------------------------------------------------------------------------+
| [≡]  ◆ Dova Stash Editor      Aldamar ▾  ● unsaved        [3D | Plan]     [Draft ▾] [Save] [⚙] |  title row
+----------+-----------------------------------------------------------------+-------------------+
| Homes  ⌕ |  ┌ Layers ▾ ┐ ┌ Colours ▾ ┐ ┌ Camera ▾ ┐ ┌ Pick anything ┐       | Selection Template|  inspector
| [search] |                                                                 | Draft  Checks     |  segments
| ▾ filter |                                                                 |-------------------|
|          |                                                                 | Potion Basket     |
| Aldamar● |                         3D view / plan                          | Eli_Druid…|0xB1B  |
| Lakeview |                                                                 |                   |
| Breezeh. |                                                                 | Role              |
| ...      |                                                                 |  Label  [        ]|
|          |                                                                 |  Categories       |
|          |  hint: Right mouse: look · F: frame selection · Home: overview  |  alchemy.potions ×|
| ‹        |                                                                 |  Add a category   |
+----------+-----------------------------------------------------------------+-------------------+
| Containers  Displays  Doors  Where items go                                         ▴ drawer   |  bottom drawer
+------------------------------------------------------------------------------------------------+
| Aldamar · 0Druid        0 errors · 2 warnings        loading meshes 403/433         Ctrl+S save |  status row
+------------------------------------------------------------------------------------------------+
```

### 2.1 Title row (one line)

- `≡` menu: Open a template… (Ctrl+O), Save as…, Copy JSON, Rescan load order (F5), Undo, Redo, Commands…,
  Shortcuts…, About. Nothing here is only here: each item also lives where it is used.
- Emblem + "Dova Stash Editor" in Cinzel. Clicking the emblem opens the start panel (§2.6).
- **Home switcher**: the open home's name as a dropdown. The dropdown is the same searchable list as the rail
  (§2.2) in compact form; typing filters it. Next to it: the unsaved dot, the template status chip
  (one word, §2.2: *yours*, *shipped*, *auto-draft*, *draft*, *no template*) and, when the home has more than one
  template, an *N templates ▾* dropdown listing them.
- Centre: `3D | Plan` segmented control (keys `1` / `2`).
- Right: **Draft ▾** (Draft this home, Draft all homes, Save N drafts…; the review's own buttons are in the Draft panel),
  **Save** (Ctrl+S; disabled with a tooltip when the checks have errors; the filled button only when there is
  something to save, a change or an unsaved draft; an unchanged template is a framed *Save a copy*, or framed *Save*
  when it is already the file Save writes; the only Save button), `⚙` **Setup** popover (§2.7). With no home open
  the row keeps the menu, the switcher, *Draft ▾* and `⚙`: *3D | Plan* and *Save* have nothing to act on.

> **Built:** the chip reads *no template* / *yours* / *shipped* / *auto-draft* / *draft* (neutral / ok / neutral / warn /
> warn: a 6 px dot in the hue before the muted word, none for neutral, so *shipped*, the quiet default, has no dot;
> *auto-draft*: the home's template, or the open file, is one *Save N drafts...* wrote, §2.8), or *rebuilt* (warn)
> when the open template's `conflicts` names a plugin of the load order: the game does not offer it, and the
> tooltip says what the in-game list says, *Not offered: a mod that rebuilds this home is loaded.*, with the plugin.
> The chip opens the
> Template panel; its tooltip says whose it is and the file. The chip names what is open: a home opens on the
> template the game offers first (*yours* / *shipped* / *auto-draft*, nothing to save), or on its draft when it has
> none or the draft has unsaved changes; the Draft panel's *Use the draft* (a plain button, not the accent one: the
> template is often better; *The draft sends N of the M categories to the same container as the shipped template
> (Dova Stash)* under it, in the words the line keeps once the draft is in use) opens the draft in
> place of the template, and the chip reads *draft* whenever the editor's draft is open (a home without a template too: one
> rule with the rail's chip, which says *draft* before *shipped* while the draft is open). The word is decided by the open layout,
> not the home list, so a rescan (F5) leaves it; *no template* is only an empty layout. *Back*'s tooltip names where it
> goes (*Back to Whitepeak Tower*); once used, its place stays (greyed, *Nothing to go back to*) until another home
> opens, so the home switcher never slides under the pointer. The unsaved dot is left out beside the *draft* chip.
> Setup's fields have tooltips (the MO2 path, Profile, Author, Theme), and the Setup popover, like every popover,
> shows a scrollbar only when its content is taller than the room it has. *N templates ▾* shows the Template panel's list of the
> home's templates in the game's order, the same list and count as the rail's row (every cell of the home: the
> templates of another cell, a cellar, under that cell's name, *Cellar*); click one to open it
> (`--popover templates`). Under
> ~1400 px the title collapses to the emblem, and a long home name ends in "..." (the whole name in its tooltip),
> so the row never runs into `3D | Plan`. The switcher names the open area after the home by the template's label for
> it (*Grounds*), else by the place name players see, never the cell's EditorID (that is in its tooltip); the unsaved
> dot beside it shows only for a change not saved yet (an unsaved draft says so in its chip).

### 2.2 Left rail: Homes (Ctrl+1 toggles, remembers width)

- A search box at the top: home or mod name, plugin, Nexus id. Instant filter. A hint too wide for the box drops
  its last part (*Home, mod, plugin*), then reads *Search*.
- A filter popover (funnel icon, shows the count of active filters after it, in accent; the room for one digit is
  kept, so the funnel and its open popover never move): *Only homes without a template*, *Show homes with no
  containers* (off by default: a cell found as a home with no usable chest and no template is hidden, unless open),
  *Group by mod* (default on), then under a muted *For searches and All cells...* *Only enabled mods*, *Likely homes
  only*, *Exteriors*, each greyed on its own condition with the reason in its tooltip: *Only enabled mods* while
  there is neither a search nor an *All cells...* listing, the other two while there is no *All cells...* listing
  (a plain search does not use them). *Group by mod* is a view, not a filter: the funnel's count leaves it out.
- One list that replaces **By mod**, **Any cell** and the drafts list:
  - Grouped by mod (MO2 name, then `Nexus 65088 · 2 homes` muted), the game's Data folder last. The name is what an
    author scans for: the Nexus id shows only beside the whole name, else the note is the count (while the name
    keeps about 12 characters, then none) and only then is the name cut; the group's tooltip has the full name and
    the Nexus id.
  - A home row: name, a muted summary in words (`89 chests · 170 displays · 2 cells · 3 templates`; cells and
    templates only when more than one), one status word at the right (*yours* / *shipped* / *auto-draft* / *draft*:
    a 6 px dot in the status colour and the word in muted, never a pill per row, §3.5; *rebuilt* when every template of
    the home names a loaded plugin under `conflicts`; *shipped* and *none* in muted, without a dot), the unsaved dot when it is
    open and dirty. No "+N" anywhere: counts are words. A home row under its mod's group starts its name on the
    group label's keyline (past the chevron), and so does the *All cells…* link. A narrow rail (under 260 px at
    100 %: a large text size, a dragged-in rail) drops the status word on every row at once, not on the rows whose
    names it would cut, so the list reads one way: the dot stays, *none* goes (the row's tooltip has the word); a
    summary that does not fit is left out, never cut to an ellipsis (only what tells a row apart, a name clash's
    EditorID or a search's match, keeps its tail after one: `…FarmHouse02`). The cell count is the template's when the home has one
    (a Hearthfire home's Grounds count). Two homes of one name (vanilla *Breezehome* and a mod's new cell of that
    name, case, spaces and punctuation aside) add what tells them apart after the summary: the cell's EditorID when
    each has its own (`Breezehome  114 chests · WyntersBreezehomeRedux`), cut after the start the group's EditorIDs
    share (`Highreach House  …FarmHouse02`, the whole one in the tooltip), else the plugin, else the form ref; that
    alone in the narrowest form, so no two rows ever read the same. The open home's row stays highlighted, and the
    unsaved dot is left out beside a *draft* status (one mark for one state; the title row does the same).
  - *All cells…* (a mod group's right-click menu; a footer link only under the open home's group, so the rail stays
    a list of homes) turns on the scored "any cell" listing for that mod only (what *Any cell* does today), with its
    evidence in the tooltip and *Likely homes only* respected.
  - Right-click: Open, Draft, Open in Explorer (its template file), Copy form ref (the status row says *Copied
    Skyrim.esm|0x00016778*).
- The row of the open home is highlighted; Enter opens the selected row; `↑`/`↓` move.
- Bottom of the rail: *Rescan (F5)* and the scan summary in one muted line (`124 homes · 302 plugins`, the homes the list shows, as the start panel counts them; the last scan's time is *Rescan*'s tooltip, with the `F5` keycap); a
  rail too narrow for it (a large text size) keeps `Rescan · 124 homes`, the full line in the tooltip. A hairline in
  `line` on the list's bottom edge parts the scrolled list from this footer; scrolled, the same rule on its top edge
  parts it from the search box.
- Collapsed, the rail is a 32 px strip with the `›` handle and the home count.

> **Built:** the storage summary counts what a template can use over the home's cells: containers that do not
> respawn, are nobody else's and are not removed by a house upgrade, and displays (counted on the scan worker;
> the home finder's own counts include every container reference). A narrow rail drops the displays first, then
> the chests (the cells and templates stay), then leaves the summary out; the title row's home switcher shows
> only the cells and templates. Counts drop their zeros (*Antennaria Library  2 cells*, never *0 chests*), and a line
> never begins with the separator. *yours* covers a template saved this session. The row's tooltip shows the counts
> with icons, each template (its word, name, author and mod, in the game's order) and the other cells by name; its
> *Why:* line is the finder's evidence in its own words (*329 containers in its main cell that keep their items*), not
> the row's *usable* count. The collapse handles name the panel and its key (*Hide the homes  Ctrl+1*, *Show the
> inspector  Ctrl+3*); the resize edge takes the mouse over 8 px and draws its 2 px rule on hover. The tooltip's counts
> drop their zeros too, with a legend of the icons under them, and a template's mod is left out when it is its
> author's name again. `↑` / `↓` and Enter move and open only while the rail or its search box has the keyboard, never
> while another field (the drawer's filter, the Template panel's name) is being typed in. Under a search or a filter
> the footer counts what it keeps (`12 of 124 homes · 302 plugins`), and with no search the count is of the listed
> homes (the empty ones *Show homes with no containers* hides are named in the tooltip). The list takes no ImGui nav
> frame: the arrow keys move the row cursor (its own `accentDim` outline) and hide the nav highlight. After a rescan
> the list scrolls back to the open home's row. A row's tooltip waits for the mouse to move after the click that
> opened it. *All cells...* follows the search too (a cell's
> name, EditorID or mod), lists a cell once however many plugins edit it (the last in load order wins; the tooltip
> names the others: *Edits a cell defined by another plugin; also in Update.esm*), shows a plugin's name only beside
> two cells of one name, counts what a template can use, as
> the home rows do, says *No cell matches the search* when it lists nothing, and is left out of a search with no
> matching cell; a click on a cell that is a known home, or another cell of one, opens that home.

### 2.3 Centre: the viewport

- The 3D view or the plan, never both; the segmented control in the title row switches (keys `1`/`2`).
- **Floating toolbar** at the top-left inside the viewport, translucent, one row:
  `Layers ▾` (the current nine checkboxes, plus *Height cut*, one range slider with a thumb for each end) · `Colours ▾` (None / By category /
  By fill, keys `C` and `V`, with the legend inside the popover; *By category* from the start) · `Camera ▾`
  (Overview (Home), Frame (F), fly speed, light, outlines) · a toggle, lit while on: `Pick anything (P)` in 3D,
  `Left drag pans (P)` on the plan.
  Nothing else on the view. (There was a *Paint* mode: a category brush clicked onto containers. It went in the
  second design pass: multi-select and *Give all of them* do the same with the selection you can see, and a click
  that toggled a category on or off took it away as often as it gave it.)
- **Hint line** at the bottom of the viewport, muted, one line, changes with mode (select, pick anything, box); a dark
  plate (75%, the popovers' rim) behind the text alone keeps it readable over a bright scene. A view too narrow for
  the line drops whole `Key: action` pairs from its end, never half a key name.
- Load progress of meshes and textures appears in the status row, not over the view.
- Hovering an object shows its name in a small tooltip near the cursor (the name every panel uses, the template's
  label first; a display's kind under it only when the name does not already say it); the selection is a white frame
  and a light lift (the `select` token, never a data hue: the old yellow read as the Books, Keys and Door tints), the
  hover a mid-gray one.
- The start panel (§2.6) draws **inside the viewport area** when no home is open.

> **Built:** `P` toggles *Pick anything* (3D: walls and clutter too; the toolbar's toggle) or *Left drag pans*
> (plan), one setting per view, so *Pick anything* in 3D never leaves the plan panning. Both hint lines start
> `Click: select · Ctrl+click: add · Drag: box · F: frame selection · Home: overview`, name the fly pair *Right mouse +
> WASD: fly*, and end in their least used pairs (*Middle drag: pan · Alt+drag: orbit*), which a narrow view drops first
> (at 1366x768 and 150 % the line still ends at *Home: overview*); `Home` is *Overview* in both. A wheel
> notch in 3D moves 15 % of the distance to what is under the cursor (24 to 400 units; Shift 4x, Alt 1/4), not a share
> of the fly speed; `F` frames an object with room (2.5 times its radius, 4 m at the least), in the middle third of
> the view with its floor and wall around it: of the sides with a clear line back, the first with a drawn face (a
> wall, a trunk, a floor) within 6 m behind the object, else the one with the nearest within 30 m, so a crate high in
> a tree is framed against the trunk, not the void past the roof cut. A side blocked within the object's own radius (a
> plaque in its case or alcove) is tried again past it, and the camera always moves, at least the radius + 8 back. An
> activator with no mesh (a plaque's or rack's trigger) is outlined, and framed, by a box at most 128 units a side
> around its place, not its whole mount. The Camera popover ends at *Pick anything* / *Left drag pans*. The plan
> fits as the 3D overview frames: to the largest group of references 1024 units apart or closer (the most
> containers), then 2 % trimmed per side (a stray marker or a far cluster no longer shrinks the home), keeping
> the containers, displays and doors near the rest; it re-fits while the viewport settles until the author pans or
> zooms, and on `Home`. The plan's wheel zooms from half the fitted scale to 20 times it, so the home never shrinks to
> a dot or one box fills the view. `F` frames the selection in 3D only; a row picked in the plan does not move the 3D
> camera. A box selection, in either view, is a 1 px white (`select`) outline over a faint fill, and every selected
> object draws in `select`, the first as the rest. The 3D view's hover name shows only while the pointer is over the
> view itself, not over its toolbar or a popover.

> **Built:** the *Layers* popover keeps its nine checkboxes, and one rule (`home::LayerOf`, EDITOR.md §4.5) puts a
> reference in them for both views: effects (fog, mist, glows, light beams, light emitters) under *Effects*, trigger
> volumes, markers and room bounds under *Other*. *Effects* is per view: the plan's starts off (their volumes covered
> the rooms in faint boxes), the 3D view's on; the popover shows the one of the current view. *Other* is the plan's
> only (off), and only the plan's popover lists it. Hidden layers are not hovered or clicked, and a layer change re-fits the plan, never to an effect or a
> trigger, until the author pans or zooms. `--layers` sets them for one run. The 3D view adds *Missing meshes*
> (off): walls and clutter whose mesh is not installed (a home overhaul that ships only its plugin) are 25%
> see-through boxes that clicks pass through; off by default, as a mod's missing roofs still hid half a home. A click
> on the status row's *N meshes, N textures missing* turns them on (`--layers missing`); a container, display, door or piece of
> furniture without its mesh stays a solid, clickable box either way. *Height cut* is one range slider (a drag moves the
> nearer thumb, the pointer's place is the height) with its range after the track (`0.0 m to 18.4 m`), in metres above the cell's
> floor (`0.0 m`, `18.4 m`), the drawer's *Height (m)*, not in game units, over the home's own containers and displays
> (2 m under the lowest, 6 m over the highest; one a mod parked far off is left out by the tables' rule), not every
> reference's extremes. A popover in a short window ends 8 px above the status row and scrolls inside.

> **Built:** an interior's 3D view has a roof cut, off by default (its missing walls and ceilings looked like
> missing meshes; *Layers* ▾ › *Roof* starts ticked), per area: 512-unit squares each cut 2 m above
> their own floor (the lowest container, furniture or door there), never above the highest container + 120 units.
> Above it only containers and displays are drawn and picked, so the overview shows a cave's rooms instead of its
> rock shell, the lower cave too (Wuth Rein), and a house's rooms instead of its roof. *Layers* ▾ › *Roof*
> (interiors, 3D) unticked turns it on; `--layers -roof` too. A home of two or more stacked floors (the tables'
> 600-unit split: a tree, a tower) has no roof cut and no *Roof* row, as each square would be cut over its ground floor;
> *Height cut* shows one floor there. With the roof drawn, a container or display tinted by
> *Colours* (drawn over everything) is clicked through it. A view too narrow for the labelled toolbar (measured from its
> four labels at the UI size, so the default 900 px view at 1600 keeps them) shows it as icons (*Layers*, *Colours*,
> *Camera*, the toggle), their names in the tooltips.

### 2.4 Right inspector (Ctrl+3 toggles, 380 px, remembers width)

A segmented control at the top: **Selection · Template · Draft · Checks**. Each is a scrolling panel.

- **Selection**: what is selected (picture, name, kind), then its **Role** as one radio list, each choice with a
  muted line under it (a container: *Sorted*, *Master*, *Area master* in a joined cell, *Sell chest*, *Off-limits*,
  *Not listed*; a display: *Filled*, *Not used*), then what the role needs (categories, armor set, label, note),
  then *Where its items go* (after *Where items go* runs: the preview's details), then *Record details* folded (reference, base record,
  mesh, position, scripts). A bulk editor for a multi-selection. Empty state: "Click a chest, rack or mannequin
  in the view, or a row of the lists below…" and, only when the template lacks it, the one next step as a
  sentence with a link (*Use the nearest chest* when there is no master, *Open the draft* when nothing takes a
  category).
- **Template**: the home's templates when there is a choice, then name, author, version, priority, note (wrapped,
  as tall as its text up to 5 lines); the areas of the home with their labels (join a cell from the Doors list,
  *Take this area out of the home* under each); keep rules; *Save to* with the file's path in its tooltip. One
  Save: the title row's (filled only with something to save, else *Save a copy* or *Save*); *Save as…* and *Copy
  JSON* are in the ≡ menu.
- **Draft**: today's draft review for **this** home: the master with its one-line reason and runners-up in a
  tooltip, then per container the suggested categories as chips (green / yellow / orange by confidence,
  reason in the tooltip), tick to accept. *Accept all*, *Reject the weak ones*, *Draft again* at the top (only
  here, not in the Draft ▾ menu).
  Clicking a row selects that container in the view. The panel is where "Open in the editor" used to lead:
  there is no longer anywhere else to go.
- **Checks**: the problems list (errors first), each one line, click selects the object; *Validate* is
  continuous so there is no button. Also shows what the template still lacks (no master, N containers
  without a role, N containers not listed, *N containers in this cell not listed* in a home of more than one cell since the count walks the open cell alone) as links. A loaded `conflicts` plugin adds a warning first: *Not
  offered in game: <plugin> rebuilds this home*, with the template's reference checks under it as information
  (an *i*, not an error: they describe the rebuild, and *Save a copy* stays open).

The inspector's panel switches automatically when it helps: selecting something switches to Selection;
*Draft this home* switches to Draft; clicking the status row's problem count switches to Checks.

> **Built:** the Selection panel shows the object's own mesh (96 px) at the left of its name once the scene has
> loaded, and its kind with an icon (a container's in the Containers table's word, *Basket*, *Chest*; *Container*
> when unrecognised). The Template panel scrolls as one form with no footer (the second pass took its duplicate
> *Save* and the JSON expander out); *Version* and *Priority* share a row, labels over fields. The Draft panel's colour legend is one muted line of dots under
> its *CONTAINERS 20 accepted · 52 in the home* head (*N accepted of M* in a one-cell home; *75%+ · 50 to 74% · under 50%*, the confidence bands the chips are coloured by); an accepted chip has a check before its text. A category
> chip names the category (*Swords*), its id in the tooltip. Taking a container out of the template is its role
> *Not listed* (Delete does it for a selection). A display without a game name is named by its kind (*Mannequin*, never
> `PlayerHouseMannequin`), and kinds read in sentence case (*Any rack*, *Shield rack*). An object with no game name reads its EditorID in words (`BYOHHouseCellarDoor01` reads *Cellar door*). A container has one name in every panel (Draft, Where items go, the tables, the
> Selection heading): the template's label (a landmark, `Barrel (by the grindstone)`) first, else the game's name; the
> palette adds the game's name after a dot when the label has its own brackets, and not at all when the label starts with it.
> A draft chip's tooltip says first whether it is accepted and what a click does, then the category and its id.
> Draft rows still of the same name add their height above the cell's floor (`Barrel · 1.3 m`, the tables' rule,
> §2.5), then, when that ties too, the first stays plain and the next read *(second)*, *(third)*, as the shipped templates do; hovering a row highlights its container in the 3D view. With a template
> open the panel starts *Showing the template. Accept a chip to change it, or use the whole draft.* The *Not listed*
> line (`106 containers not listed (174 more come with upgrades)`, *containers in this cell* in a home of more than one cell, upgrades being initially disabled or
> enable-parented refs) opens the Containers tab on its *Not listed* chip; for a shipped or saved template it sits
> under its own quieter *Not listed* head instead of *Still to do*. The master's *Next best* names the runners-up as the
> rows do, with their height when names tie and their score (`Drawers · 14.2 m (1.21)`). *Draft again* redraws the
> panel from the new draft. *Take this area out of the home* asks first (*Take Cellar out of the home?*: its N
> containers and M displays leave the template too; Ctrl+Z brings them back) and takes the area's entries with it, so
> no check is left pointing into a cell the home no longer has. The category picker names a category another container
> already has at the right (*on Poison Crate*; the id moves to the tooltip). Checks names a container as the tables do
> (`Chest · 3.1 m` when two share a name), the base's EditorID in the tooltip. The bulk editor says *N of them respawn*
> under its Role control (the respawn flag counted too). The Delete ask's body says what follows in the Role list's
> words (*The 3 selected containers become Not listed*). The inspector's remembered width changes only by a drag: the
> wider minimum at 150 % no longer stays after returning to 100 %. The bulk editor's *Role* is one segmented control,
> *Sorted | Off-limits*, neither lit while the selection is mixed (a muted *Mixed: 3 sorted, 2 off-limits* beside it);
> its Note box starts with the note they share (empty when they differ) and starts again when the selection changes.
> The category picker, filtered, puts the names that start with the text first, then the names that hold it, then
> the ids alone, as one flat list, so Enter takes the category the words mean; its height is the room left above or
> below the field (at 150 % it never runs under the status row). *Take this area out of the home* (the Areas link,
> or unticking a joined area in the Doors tab) asks with *Take it out* and *Keep it* (`w::ConfirmAsk`, §3.5) and takes
> the area's containers, displays and master out with the cell. Making a container the master says which one stopped
> being it in the status row (*Chest is no longer the master (Ctrl+Z brings it back)*), and the master's role editor
> says *The master has no label or note* where a plain container has those fields. An empty *Name* or a *Version*
> that is no version number (*abc*) tints its field's border in the warn hue with one line under it and a Checks
> warning; the Checks tooltips say what to do (*Set its Role to Off-limits, or use another container*), not what a
> click does. The bulk editor's *Clear their categories* is greyed while none of the selection has one. *Save to* names the file after the author, *<your
> name>.json* until Setup has one (the tooltip says Save asks for it). The Selection panel names a picked reference
> that is no container in a word (*Static*, *Furniture*, not `STAT`), and a container with the respawn flag in a cell
> that never resets has a *respawns* chip in the warn hue (usable, the tooltip says why), the error hue being for one
> that does respawn; set Off-limits, the word stays and its hue goes (the risk is settled). Its heading is the
> display's or container's name, else the kind in a word: a weapon rack's or plaque's activator reads *Weapon
> display*, its EditorID kept for Record details. The Template panel's keep rules read *Always keep:* / *Never keep:* in the checks, and its *N
> containers without a role* opens the Containers tab on *No categories*.

### 2.5 Bottom drawer (Ctrl+2 toggles, `L`)

Tabs: **Containers · Displays · Doors · Where items go**, the wide tables of today. The drawer opens at a
third of the height (open on a first run), drag to resize, remembers. Rows select the same object as the view (and frame it on
double click). *Where items go* keeps its sample picker and colour buttons in its own tab bar row.

> **Built:** the tabs show their counts as small muted text after the label (no pill, §3.5): the usable ones, the rail's count for this cell (not
> respawning, nobody else's, not removed by an upgrade), the count alone (*N of M* in the tab row is only ever the
> filter bar's, shown of total); in a home of more than one cell the home-wide figure is in the tooltip (*252 here ·
> 253 in the home*), with how many more this cell has that are not usable;
> the Draft panel's *Containers N accepted of M* counts the accepted ones of the same home-wide number, *N accepted · M in the home* when the home has more than one cell (the tooltip only
> when the two figures differ); only Where items go starts a row with its kind icon, the tables with a Kind column
> carry none (DESIGN.md). A selected row carries the 2 px white bar at its left, hovered or not. Every
> column sorts (header click, Shift+click adds a column, a third click returns to the table's order); the filters
> live in the column headers, as a data grid's do: a column with filters ends in a funnel (Containers: *Kind* with
> the objects' kinds and their counts, *Role* with *Master*, *With categories*, *No categories*, *Off-limits*, *Not
> listed*, *Notes* with *Respawning* (the respawn flag in a cell that never resets too, as Checks counts them); Displays: *Kind* with the display kinds and their counts, alphabetical as Containers', *Filled with* with
> *Filled*, *Not used*; Where items go: *Fill* with *Master*, *Receives items*, *Receives nothing*), accent while one of its
> filters is on, and a click opens the checks, headed *Show only*, with *Clear* under them (greyed while none is on); one of a column's set is enough, columns
> combine. A click on another column's funnel while one is open moves to it in one click. A table its filters empty
> says what hides the rows (*No row matches: Plaque, "moth"*) with a *Clear the filters* link. The tab row ends with
> "N of M" when rows are hidden and the *Filter rows* box (the box narrows, down to 90 px, before the count goes); per table, for the
> session. `--quick <filter>` turns one on, `--popover kind` opens the Kind column's funnel. Where the box would
> leave the tab row (a narrow window at 150 %), a magnifier stands in for it, accent while a filter is on, the "N of M"
> before it when there is room, and opens it in a popover (the count on the box's row, right-aligned; Esc clears the
> text, a second Esc closes it); a *N containers receive nothing* in the summary is a link that lists them (*Fill*:
> *Receives nothing*); *Where items go*'s sample picker and *Run again* move from the tab row to the tab's first line,
> the summary's head beside them and its breakdown under it (*sorted*, the Role list's word, for *by category or
> item* when that keeps it one line), so the chevron stays in the drawer. Under 40 font sizes Containers drops
> *Reference* and *Notes*, Displays *Reference* (the row's tooltip keeps the reference), and Where items go narrows
> its fill bars, so the name and the role stay readable; a right-click on the header opens *Columns*, a check for every
> column but the first, and *Reset columns* (back to the widths the table opens with); a right-click on a funnel opens
> the same menu, and a funnel's tooltip names its column (*Filter Kind*, *Filter Kind on: click to change*). The
> *Filter rows* box's magnifier (and the narrow magnifier) is accent while any filter is on, the column ones too. The
> tables keep the scrollbar's room when the rows fit, so a filter that adds or drops the scrollbar never moves a
> header or a funnel under the pointer. A row selected in the view scrolls into sight in the Containers and
> Displays tables when the selection changes (a sort or a filter leaves the scroll alone), and the Displays *Kind*
> column takes the width of its widest kind in every home (a cut one has its tooltip).
> Containers opens in its own order: the master, with categories, without, ignored, not listed, those that start
> disabled last in each. Doors has no *Open* column: a
> double click on a row opens the cell, a click selects the door. The drawer's height is a share of the window's
> (at most half of it); the rail and inspector together take at most 60% of the width, so at 1280x720 the view
> keeps its room, and the view has a floor (§6): 45% of the width and 560 px, half the middle's height and 240 px,
> where room allows. The inspector gives way down to 30% of the width. Below 800 scaled pixels both side panels
> start as strips. Opening one folds the other, and widening the window restores the regular layout. If the tabs
> would crowd out the filter or fold button, a list picker replaces them. A narrow table scrolls horizontally
> before its fixed columns can squeeze the names out. Short windows reserve extra height for the sample picker
> only on *Where items go*. Number columns have their name
> and sort arrow flush right over the figures; the *Reference* column is muted mono, and when every row shares one
> plugin it shows the local id alone (`0x00000E68`) with the plugin in the header's tooltip (the filter still finds
> the full ref). A funnel whose whole list would not fit below opens above its header when there is more room there,
> and reopens at the top; the counts sit on one right edge. Every left-aligned header has its sort arrow 4 px after
> its name. Cells speak words: category names (*Swords*, *Books (all)*; ids in the tooltip and the filter; the Role
> cell's tooltip lists every category by name with its id muted),
> scripts as what they do (*bookshelf*, *Hearthfire build*, *critter spawn*, *no physics*; one we have no word for reads
> *script*, its EditorID in the tooltip), *Height (m)* in metres above the cell's
> floor, the unit of the Draft panel's `· 1.3 m` (its last way to tell rows of one name apart, after the cell, the
> wing, the nearest station and the side of the room: `Cupboard · Kitchen · by the oven · east`). The floor comes from
> the heights of the containers and displays there from the start (all of them when none is): they part into floors
> where two heights are more than 600 units apart, floors within 3000 units (43 m) of each other make one stack, the stack
> with the most of them is the home, and its lowest floor of two or more is `0.0 m` (one sack left alone below does
> not count). A container an activator opens (a front) is measured where the front stands, not where the chest is
> kept (Aldamar keeps its Ingots and Dwemer Scrap chests 18 m under the smithy that opens them).
> A container more than 2000 units, in 3D, from every other one, or more than 3000 units above or below the
> home's stack (a parked group), is off the home (a home overhaul parks the vanilla containers it removes far below)
> and reads *outside*, and *Height cut*'s range leaves it out: a floor of a tall home (a tree, a tower) has
> neighbours and keeps its metres. *Containers* lists the containers that are not displays (bookshelves and cases are the *Displays*
> tab's); the Displays table's *Filled with* column says the categories, *best fit* (filled, no category given),
> *not used*, or *-* (not listed): the Selection panel's words, as the Containers table's *Role* says *off-limits*
> and *sell chest*; a plaque or case says the item it takes by name (*its own item* when the load order has no name
> for it), and its *Name* is that item's when the base has none (`Name · 2` for the second of one item). The
> Containers *Kind* column is as wide as its widest kind. A selected row an edit takes out of the filters stays,
> muted, until the selection changes (its tooltip says why), and a table showing another cell starts at its top.
> A funnel's checks carry their row counts; a kind picked in another cell and absent here stays in the list at 0. The Doors table names the places by the names players see (*Lakeview Manor, Cellar*, *Skyrim
> (-3, -18)*), a joined area by its label first (*Grounds: Skyrim (-3, -18)*), a place several doors lead to with *· 12 doors*, then *interior* or *exterior* in
> muted, the name cut with "..." first so the word keeps its room; the record is in the *Cell* column.
> Rows have no hover tooltips telling how to click them (the hint line and the docs say it); a door row keeps one,
> as a double-click there opens the cell behind it. The *In the home* tick says what it is and what a click does
> (*Not part of the home: tick to join it...*). The drawer's least height shows the tab row, the header and two rows
> on every tab (Where items go adds its summary lines and, when they moved there, its picker row); its top edge takes
> the mouse over 8 px. *One category* reads the category's name (*Heavy armor*) and opens the category picker's
> list: wider than its field, name first, id muted right, *Filter by name* staying above the rows, Enter takes the first match, opened at the current choice;
> the list is no taller than the room above or below the field, so only its rows scroll. A container that receives
> nothing although the sample has items in its categories says where they went instead (*nothing: its items go to
> Chest first*, the Selection panel's *Its items go to Chest first* a link to that container; *on the displays first*
> when only displays took them), and *Where its items
> go* runs the planner again after an edit made with the drawer on another tab. Hovering a row of the *By category*
> legend dims every other category's tint to 30 %, so its containers stand out; the master's own items with no
> category read *No category* (*Not sorted by any category*).

### 2.6 Start panel

Shown in the viewport area when nothing is open (first launch, or after the emblem is clicked). One
column, centred, in this order:

1. Setup status in one line (instance, profile, mods enabled) with *Change…* opening the Setup popover.
   When no instance is found: a card with the path field (*MO2 instance or Skyrim Data folder*), *Browse…* and
   *Open*, and a muted hint, *Pick your MO2 instance (the folder with ModOrganizer.ini) or your Skyrim Data folder,
   or start the editor from MO2.* (the console's error names the flags instead). A folder with `ModOrganizer.ini`
   opens as the instance, one with `Skyrim.esm` (or a game folder with `Data\Skyrim.esm`) as a plain Data folder,
   remembered for the next start.
2. "124 player homes, 17 with templates" (the plugin count is the rail footer's and the scan time *Rescan*'s tooltip, not repeated).
3. Three cards: *Open a home* (Ctrl+F: focuses the rail search), *Draft all homes* (Ctrl+D), *Open a template…*
   (Ctrl+O). Short one-line descriptions, no paragraphs.
4. *In progress*: the homes with a stage, as a compact table (home, stage chip, when, saved to; *Saved to* only once
   a home was saved). A home opened on its template reads *opened* (quiet, no dot); *drafted* only when its draft
   was what opened.

> **Built:** the header sits on plain ink: the brand pass (2026-10-14) took the game texture out again, as the art set has no game assets.

### 2.7 Setup popover (`⚙`)

MO2 instance path with *Browse…*, profile dropdown, *Author* name, *Save templates to* (the target list: the "Dova Stash Templates" mod and any mod that holds templates, never the
Dova Stash mod, which an update replaces; plain text when there is only one),
*Rescan*. The one-line summary of the current setup. Closing applies.

> **Built:** the summary is one line ("N of M mods enabled"), the full description in its tooltip. After *Save
> templates to* come *Theme* (§3.1: Dova Stash on its own first row under a rule, then the *Dark*, *Light* and *Yours*
> groups under their heads, applied on pick, with *Export...* under it)
> and *UI size* (§3.2).

### 2.8 Draft all homes

Not a mode. The **Draft ▾** menu (and Ctrl+D) runs the bulk draft; progress shows in the status row;
when it is done the rail shows a *draft* chip per home and a banner over the rail (*N drafts  Save all…*; the
count once, the link does not repeat it) opens the existing *Save N drafts* confirmation dialog. Reviewing a draft means opening the home and using the Draft panel.
`--drafts` on the command line opens the workspace with the bulk draft started and the rail filtered to
homes without a template.

> **Built:** the bulk draft does not advance the homes' stages (the start panel's *In progress*); a home's stage
> starts when it is opened. The rail's *draft* chip shows for every home with a draft.

> **Built:** *Save N drafts...* writes auto-drafts: each file is marked `"autoDraft": true` (DESIGN §6.8; a draft
> the author reviewed first is saved as theirs, unmarked) and never replaces a template someone made. The dialog
> counts new files and refreshed auto-drafts, only those that are not 0 (`78 new, 2 refreshed (backed up as .bak,
> version raised).`; auto-drafts that already say the same are counted apart, `216 already saved say the same: left
> as they are`, and with nothing else to save the dialog says so and offers *Close*), its folder in the system's slashes, then lists the homes left alone by name in `warn` (the file in the way
> in the tooltip); an auto-draft is not the author's save, so it does not advance the stage. A home whose only
> template is an auto-draft shows *auto-draft* (`warn`, like *draft*) in the rail, the title row and the
> Template panel's list, and still counts as without a template. Saving it (Ctrl+S) drops the mark. With no author
> name yet the dialog asks for it, as the single *Save* does (never "Unknown"): *Save them* waits for it, and it is
> kept as Setup's *Author*.

### 2.9 Command palette (Ctrl+K)

One text field over the viewport. Typing matches, in this order: commands ("save", "draft", "overview",
"layers off"), homes (opens), containers and displays of the open home (selects and frames), categories
(gives one to the selected containers, as the bulk editor's *Give all of them*; greyed with *Select a container
first* while none is). `Esc` closes. Items show their shortcut on the right.

> **Built:** *Accept all*, *Reject the weak ones* and *Draft again*, the Draft panel's own words, are offered while a home is
> open (each makes the draft when there is none yet); the list shows 12 whole rows, never one cut at its edge, and no
> more than fit above the status row (150 % text in a short window); the Draft ▾ menu reads *Save drafts...*, greyed, until there
> is one to save. It opens with no row chosen, so a reflexive Enter runs nothing (never *Save*); typing picks the
> first match, `↓` the first row. A row's detail (a plugin, a form ref) starts 8 px after the label and stops
> short of the kind word. Ctrl+K over an open popover closes it and opens the palette; Ctrl+= / Ctrl+- / Ctrl+0
> work over a popover too (Setup shows the value move). One Esc closes a popover and keeps the selection; the next
> clears it; Esc in a combo inside a popover (Setup's *Profile*) closes the combo alone. With one popover open, a
> click on another's button opens that one in the same click. A match at a word's start ranks over one inside a word, and both over the letters in order, which drop
> out when anything matches better (*save* lists the save commands, not every chest whose name holds s, a, v, e);
> containers of one name add their height (`Chest · 1.2 m`), when that ties too the side of the room they stand on
> (`Chest · 0.0 m · north-east`, then a number), and, in a home of more than one cell, their area. Among matches of one
> rank the rows that go somewhere (objects, then homes) come before the commands, categories last, so *chest* starts
> on a chest, never on *Make the nearest chest the master*. A detail too long for its row ends in an ellipsis. A
> changed query chooses its first row again.

### 2.10 Status row

Left, on the rail's 16 px keyline: home · cell (muted), the unsaved dot; *No home open* without one (the home count is the start heading's and
the rail footer's). Middle: `0 errors · 2 warnings` (click opens Checks), each count in its
status hue only when it is not 0, starting on the viewport's keyline (its left edge plus 8 px, under the floating
toolbar). Right: background work (scan, meshes, preview) as `label n/m`, then the one most
useful shortcut for the moment, its keycap centred in the row and its word on the row's text line, the row's right
end 16 px in from the edge (under the inspector's content edge) as its left is.

> **Built:** missing or unreadable meshes and textures as `1 missing`; the tooltip counts them in words (`1 texture
> missing`) and names, for a texture, the mesh that uses it and the mod or archive that mesh comes from (meshes
> first). A click shows or hides the missing meshes' boxes (the *Missing meshes* layer), a right-click copies the
> whole list; `editor.log` has it too.

---

## 3. Visual language

### 3.1 Tokens (`ui/Theme.h`)

The art set's palette (`presskit/README.md`, Style; `presskit/src/style.css`): every gray has R = G = B.

| Token | Value | Use |
|---|---|---|
| `bg0` | `#000000` | ink: the window |
| `bg1` | `#0e0e0e` | rail, inspector, drawer |
| `bg2` | `#1e1e1e` | gray-5: rows, inputs, popovers |
| `bg3` | `#2a2a2a` | hover |
| `line` | `#3c3c3c` | gray-4: borders, rules |
| `text` | `#d4d4d4` | gray-1: text |
| `muted` | `#9c9c9c` | gray-2: captions, section heads |
| disabled | `#6a6a6a` | gray-3 |
| `accent` | `#ffffff` | paper: wordmark, titles, icons, the active control, the selected row, links, the primary button |
| `accentDim` | `#9c9c9c` | a pressed primary button, the slider's filled track (its empty track is `line`) |
| `select` | `#ffffff` | the 3D frame and plan highlight |
| `ok` / `warn` / `error` / `info` | `#7fbf7f` / `#e0b04a` / `#d9634c` / `#6fa8dc` | status: pills, dots and status text (yours, shipped, auto-draft, draft, confidence, errors) |

Colour is for data and state only: the status hues above, category colours (`CategoryColour`), *Colours by
fill*, and the see-through boxes in the 3D view and on the plan. Surfaces, type, icons and controls are the
brand's black, white and grays.

**Category colours** (2026-12-02, replacing the one-hue-per-group rule of design judge round 5). Every category has
a colour of its own, kept apart from every other category's and from the master's pink, whatever its group: a
legend of 30 is read by colour, and a group's subcategories in turns of one hue (four greens, four purples) read as
one. The 15 categories homes use most have a fixed colour that suits them (weapons red, armor blue, heavy armor
light blue, clothing violet, jewelry gold, keys ivory, ingredients green, potions teal, poisons lime, food orange,
soul gems cyan, ores & ingots steel, books tan, scrolls lavender, hides & pelts brown). The others take, most used
first, the colour farthest (Oklab distance) from all taken so far, out of colours bright enough for the dark view
and never a grey; nothing is picked near the master's pink. A category the shipped set does not have (the player's
own, another set) goes on the same way, so the shipped ones never change; an id below one of those takes its
parent's colour. A unit test over the shipped Categories holds every pair at CIE76 ΔE 11 or more and the master at 20.

**Themes.** The tokens above are *Dova Stash*, the default. `⚙` Setup › *Theme* (also *Theme: <name>* in the
palette, `--theme <name>` for one run) offers other palettes in two groups, named after and inspired by the VCL
styles xEdit offers under Options › UI Theme (colour cues only; no style art is copied). *Dark*: Windows10 Dark,
Carbon, Charcoal Dark Slate, Tablet Dark, Cyan Night, Golden Graphite, Ruby Graphite. *Light*: Windows10, Light,
Tablet Light, Aqua Light Slate, Lavender Classico, Emerald Light Slate. Each fills the same roles (`ui/Themes.cpp`):
body text at least 7:1 on `bg0` to `bg2`, captions, links and status hues at least 4.5:1; light themes take darker
status hues and accents so the text on a filled accent (`bg0`) stays readable. The disabled gray, the scrollbar and
the tables' hairlines follow the tokens. The viewport stays dark in every theme (the 3D view draws its own
sky in a neutral `#1c1c1c`; the plan's ground is `bg0` in a dark theme, the same `#1c1c1c` in a light one), and the data colours never change. A
pick applies before the next frame (the fonts stay) and is remembered as `ui.theme` in `state.json` (empty: Dova
Stash).

*Yours* in the same list: JSON files in `%LOCALAPPDATA%\DovaStashEditor\Themes\` or a `Themes` folder next to the
exe, `{"name": "My Carbon", "dark": true, "colours": {"bg0": "#141414", "text": "#e6e6e6", ...}}` with the table's
keys (`disabled` included); a key left out comes from Dova Stash (dark) or Light (light). *Export...* under the list
writes the theme in effect there (a shipped one as "My <name>"; an existing file is never overwritten) and shows it
in Explorer. The folder is read again each time the list opens, so an edited file applies when it is picked; a file
that does not parse, or whose name is taken, is skipped.

### 3.2 Type

| Role | Font | Size at 100 % |
|---|---|---|
| Title | Cinzel capitals, tracked 0.30 em | 26 px on the start panel and About, 18 px as the title row's wordmark |
| Heading | Jost | 20 px; section heads are 18 px sentence case in `text`, untracked |
| Body | Jost | 18 px |
| Small | Jost | 16 px |
| Mono | Cascadia Mono, else Consolas | 13 px, form refs and EditorIDs |

ImGui sizes a font by its line (ascender + descender), not its em; Jost's tall line and small x-height make it
read about a fifth smaller than the mono at the same size, so the body is 18 px: the x-height of the 13 px mono
(5.7 px). Fonts are loaded at whole pixels at every UI size.

Fonts are embedded as resources (`editor/res`, from `presskit/src/fonts`) so the look is identical on
every machine. DPI: sizes scale with the window's DPI, times a **UI size** (a slider under Setup, 100–250 % in
5 % steps; Ctrl+= / Ctrl+- step 10 %, Ctrl+0 is *Auto*; remembered in `state.json` as `ui.textScale`). *Auto* is
125 % on a 1440p and 150 % on a 4K monitor at 100 % Windows scaling, where the text is too small to read at arm's
length, else 100 %. A new size rebuilds the fonts between frames; moving the window to a monitor with another DPI
does the same. Screenshots draw at 100 % (the same pixels on every machine) unless `--text-size <percent|auto>`
sets the size for that run.

### 3.3 Shapes and ornament

- Corners 3 px, borders 1 px `line`, no shadows except the floating toolbar and popovers (a 1 px darker rim).
- Section head: sentence case in `text`, then a hairline rule to the column's right edge (it stops at a wrap width,
  as the start panel's *In progress*). On a body too narrow for a head's count (a large text size) the hairline goes
  first, then the info mark (the head itself keeps the tooltip): the words clip last. No diamonds or other
  ornament; the one divider (empty states, the start panel) is the art set's: the emblem between two hairlines.
- Chips: 24 px pills with `bg2` fill and a 1 px border in the status gray; text in the same gray. A chip is one
  thing to act on (a category to accept, the master); a status, in the title row, down a list or among a
  container's facts, and every count, is a 6 px dot and a muted word (`w::Status`) or plain text instead (§3.5). A chip that switches (a
  suggestion) shows a 12 px check in its colour before `text` and a full border when on; off, muted text and the
  border at half strength. Its fill stays `bg2` either way (no tint in the status colour), `bg3` on hover.
- Buttons, three kinds. *Tool* buttons (`ToolButton`: the floating toolbar, tabs, modes) are flat, hover `bg3`,
  active `accent` text with an underline. A panel's actions (`Button`: the Draft row, empty
  states, Setup's *Browse...* and *Export...* (one width, one right edge) and *Rescan*, an unfilled *Save* in the title row) are framed: `bg2`, a 1 px `line` border, input height, hover `bg3`,
  `text` (a destructive one in `error`, with its icon); a fixed width wraps a long label. Every destructive ask
  (*Take it out*, *Remove*, *Use the draft*, *Draft again*, *Rescan*, *Drop the changes*, *Quit*) is one
  `w::ConfirmAsk`: the verb in `error` first, then the button that keeps things as they are, which Esc presses. Primary (Save) is filled
  paper with ink text, gray-1 on hover. Links (accent text) are for navigation and for small actions inside a line
  of text.
- Dropdowns: the input frame with a muted chevron at its right (`text` on hover), no filled triangle.
- Icons: drawn with draw-list primitives at 18 px (menu, search, funnel, layers, palette, camera, gear,
  chevrons, check, warning, error, undo, redo, save, close, pin, a quill for *Draft*). No icon font.
- Row height 28 px, inputs 32 px, toolbar 36 px, title row 44 px, status row 28 px, padding 8, item spacing 8/4.
- Tables: rows parted by a 1 px hairline, no alternating bands; column rules only in the header row (they mark the
  resize handles), none in the body; numbers (*Height (m)*, *Items*) right-aligned with their header.

### 3.5 Design protocol (unslop-ui, unslop and impeccable)

The look is checked against three design skills the repo carries under `.claude/skills/` (`unslop-ui`, the anti-slop
protocol; `unslop` by @heydamir, CC BY 4.0, an audit list and nine passes in order; and `impeccable`, whose
Operate-mode guidance fits a tool like this; the root `PRODUCT.md` and `DESIGN.md` are their context files, and
`docs/design-pass/` has the before/after screenshots of each pass). What they settle here:

- **4 px grid.** Every height, padding and spacing is a multiple of 4 (28, 32, 36, 44; 8/4). The one exception is
  the 6 px inline gap inside a row (name · summary, icon · label), a micro gap by the protocol's own rule. A flat
  button (tool, tab, popover) pads its label 8 px, so a tab's text stands on its row's 16 px keyline. A field
  label (`w::FieldLabel`) has 8 px above it and 4 px to its field, so it reads with its own field, not the one above
  (straight under a section head it adds nothing, so the head groups with the fields it heads);
  a plain vertical step (`w::Spacer()`) is 8 px, 16 px between items with the item spacing.
- **Neutral surfaces, hairline borders.** Already the brand: black, white and grays, 1 px `line` borders, no glow,
  no shadow but the popovers' 1 px rim. Every surface is a token of the ramp (the rail's draft banner is `bg3` in an
  `accentDim` rim, not a white wash; a selected row, in the rail, the Template panel's list and ImGui's own
  selectables, is `line` with the 2 px white bar at its left, hovered or not), and a vertical divider is a 1 px column on a whole pixel, never an
  antialiased line.
- **No pills for counts or repeated status.** A count (the drawer's tabs, the filter button) is plain muted text,
  accent when it is an alert; a status down a list (the rail, the Template panel's list of the home's templates: rail rows both) is a 6 px dot
  and a muted word. A chip stays for one
  thing to act on.
- **Numbers on one right edge.** Numeric table columns are right-aligned, header included.
- **Tables without bands.** Hairlines between rows, not alternating fills; column rules stay in the header.
- **Copy.** Sentence case for every label and button, no exclamation marks, no emoji, no icon in a tinted box.
- **Motion.** None beyond ImGui's hover delays; nothing scales or slides.

The second pass (2026-10-30) added rules for the controls themselves, from editor guidelines (Unity's editor HIG,
Microsoft's Windows controls guidance, Nielsen Norman Group on toggles, Blender's and Figma's property panels), and
from using the editor through `--drive` rather than judging stills:

- **State is a choice, an action is a verb.** One of several states (a container's role, a display filled or not)
  is one radio list with all the choices in sight, each with a muted line saying what it does; never a button that
  flips a state (*Make master* / *Not the master*) or checkboxes that exclude each other (*Ignored* with *Sell
  chest*). A button is a verb that does something now (*Save*, *Draft again*). A toggle names its setting (*Pick
  anything*), never "Use", "Enable" or "Is".
- **Grey with a reason, never hide what can come back.** A choice not possible now stays in its place, greyed, and
  says why on hover (a respawning container's *Master*; the inspector's four tabs with no home open, *Open a home
  first*). What has no subject goes (no *Save* or *3D | Plan* with no
  home open).
- **One place for each action.** *Save* is the title row's; the Draft review's buttons are the Draft panel's; a
  duplicate in a menu or a footer goes.
- **A change of role keeps what the author typed.** Leaving a role and coming back restores the label, categories
  and note of the session (the master's entry, an area master's); undo back to the file clears the unsaved mark.
- **Pickers lead with names.** A list of categories or sets shows the name players read, the id muted at the
  right; Enter takes the highlighted first match; the popup keeps one height, so filtering never moves it.
- **Guidance over button stacks.** An empty panel says how to start and offers the one step the template lacks,
  as a sentence with a link, not three buttons of equal weight.
- **No tooltip that only restates the click.** Rows explain themselves; a tooltip adds what the text cannot (an id,
  a path, a reason, a hidden gesture such as a door's double-click).

> **Built:** the one alert count, the *Checks N* tab, draws its figure in the warn colour whatever the tab's state,
> the hue the status row gives the same warning (`w::Segmented` colours a label's trailing number); the status row
> colours each count alone, so `0 errors` stays gray beside an amber `1 warning`. A row of start
> cards shares one bottom edge (`w::Card` keeps the room of the most lines any card in the row wraps to: one today, so
> no empty line under the bodies), parted by the 8 px item spacing (the 6 px gap is for inside a row, so framed
> buttons and fields side by side, as *Accept all · Reject the weak ones · Draft again*,
> *Version* and *Priority* and *Browse...*, take the 8 px too, and so do framed buttons stacked), and the start column is centred in the view; the rail's
> mod rows, the status row's *home · cell* and the summary lines (inspector, *Where items go*) space their separator by one text space on both sides and never let a wrapped
> line begin with it. *Save* shows once, in the title row: filled with work to save, framed otherwise. A fact shows once: the status row says *No home open* rather than repeat the home count of the
> start heading and the rail footer (the empty inspector says what to do first, *No home open*), the preview's run time is *Run again*'s tooltip, the scan time *Rescan*'s, *Draft all homes* reports `134 homes
> drafted · 89 to save` so its count meets the rail banner's, and the fill legend names its
> sample in its head (`LEGEND  Typical haul`), not in a caption that reads as a fifth swatch. *Where items go* names
> a one-category container's category alone (the *Items* column has the count) and says its unit when it switches
> one (`· 32 containers receive nothing` after a line of items), and its total ends in a colon before the split it
> adds up from (`266 items in 112 stacks: 260 by category or item · ...`, one text space after the colon), the line on
> the drawer's 16 px keyline with the table under it; the Template panel puts *Master: Chest* on a line
> of its own, a field gap (16 px) under the Note box, the container and display counts beneath it, and the Selection
> panel's *Remove from the template* takes the same gap under its Note box; the start cards'
> bodies each fit one line and their corners take the 3 px radius token like every other framed widget; the Containers and Displays tables' *Height (m)* both read a muted
> *outside* for a container off the home (one fact, one look). One control: *By category* and *By fill* live in the *Colours*
> popover only (the second pass took the drawer row's copies, which crowded out its filter). Check and radio rows are 20 px (a 24 px pitch with the item spacing),
> and a legend swatch takes their 16 px mark and 8 px gap, so the *Colours* popover has one label keyline; the
> floating toolbar and the hint plate both sit 8 px in from the viewport's edges, with the 3 px radius; the drawer's
> short columns (*Kind*, *Reference*, *Height (m)*) are fixed to their values' width, in Containers and Displays
> alike, and the text columns share the rest. The panels share their keylines: the rail, inspector and drawer
> bodies have 4 px over their first row (with the 8 px above the panel, 12 px under the title row, so the rail's
> search, the inspector's tabs and the floating toolbar end on one line), the inspector's content sits 16 px in from
> its edges like the rail's (its content starts just past its 1 px rule, the resize handle under that padding), the drawer's tabs 8 px under its rule and over the table header, the drawer tables
> padding their outer cells too (the first column 8 px inside the header band, on the rail's 16 px keyline with the
> status row's *home · cell*; the last column's figures 8 px short of the edge), the inspector's panel 12 px under its
> tabs whether it starts with a picture, a row of buttons, a line of text (*Nothing selected*, *No problems*) or a
> section head (a section head adds its 8 px over itself only under something), its
> scrolling body ending a 32 px strip above the bottom, the rail's and the inspector's collapse chevrons level with
> the footer's *Rescan* line, the title row's `≡` and gear on the 16 px keylines of the search box and the inspector's
> content edge, and the rail banner's close icon 8 px inside its border like its text; the Note box rounds its height
> up to the grid, the rail's *All cells...* link sits in a 28 px row like the homes around it, *Where items go*
> starts each container with the kind icon the Containers table shows, its fill bars are 12 px with the 3 px
> radius, and the plan's scale bar and *N* sit on the hint line's 12 px inset. The title row's divider has 12 px
> of air on each side (the wordmark's end, the home switcher's icon; 18 px at 150 %). A column's filter funnel ends 8 px inside its
> rule, the figures' inset, with the sort arrow beside the name rather than kept room at the cell's end. The
> Selection panel's *Role* choices are radios, each with its muted line under it, indented to
> the label's start; Setup's *UI size* is one slider row, the name at its left and the value (`Auto · 100%`) at its right. Every hint pair reads `Key: action`, and the category picker's
> closed frame reads *Add a category*, a verb in sentence case like every other control.

Two brand rules override the protocol's defaults, on purpose: the wide-tracked Cinzel capitals of the wordmark and
the start panel's title are the art set's own style (`presskit/README.md`, Style), and the icons stay 18 px so they
sit level with the 18 px body line beside them. The Jost section heads were tracked capitals too until the third
pass (below) made them sentence case: the capitals belong to the wordmark, not to every head.

> **Third pass (unslop by @heydamir), 2026-10-30.** `.claude/skills/unslop` (CC BY 4.0, Damir Sokolovsky), run as
> a polish pass with the direction taken from this brand. Its audit found: tracked capitals on the section heads; a
> blue dot on nearly every rail row (`shipped`), colour where nothing asks for anything; one-sentence captions and
> tips ending in a period; the start panel's *In progress* rule running past its table, a saved path wrapping one
> row to three lines, shortcuts on the cards as plain text beside the status row's keycap; table text running under
> the next column with no "...", and the same icon on every row beside a Kind column; two looks for the inspector's
> empty state; *Pick anything* the only toolbar button without an icon; the rail's mod groups as far from their own
> homes as from the group above; the multi-select chips by id where the single one names the category. Each is
> fixed as the root `DESIGN.md` now says. Its signature detail for this product: the dot on a category chip, in the
> colour its containers take in the view. Fixed on the way: the scrolled Template panel drew the Note box's padding
> band above the tabs, and the Colours legend takes three columns past 24 categories.

> **Design judge round 1, 2026-11-08.** One command, one name: the palette's *Open a home* (Ctrl+F) and *Open a
> template...* (Ctrl+O) as the start cards say them. The Template panel counts what it *lists* (`86 containers listed`,
> `79 displays listed`), the Checks panel's word, against the cell's objects the tabs count. The multi-select panel
> reads as the single one: *Role* under its head first, then *Categories* and *Note* as field labels, and its count
> line names what is there (`3 containers`, no zeros). Every table cell, *Where items go*'s too, ends in "..." at its
> column's edge; the *By category* legend is by name after *Master*. Esc in the category picker's filter closes the
> picker in one press.

> **Design judge round 2, 2026-11-12.** Tooltips wrap at 28 em and follow the mouse only (a control the keyboard
> reaches does not pop its tooltip over the field being typed in); a disabled link greys like a disabled button. The *Shortcuts...* dialog is
> centred, draws its keys as keycaps (`Ctrl` `K`), lists the rail's `↑` / `↓` / Enter, `P` and the mouse drags, and
> closes on *Close* (Esc). A theme group of one (*Dova Stash*) has no head. Sentences of one line drop their period in
> the *Save drafts* dialog too, its homes left alone fold under one line, and the Draft panel's *Displays* is a fold
> like *Record details*, a display's kind left out when its name says it.

> **Design judge round 3, 2026-11-12.** `Home` is the editor's before ImGui's keyboard nav sees it, so the overview
> leaves no white nav frame on the toolbar or the view. A 3D click takes a container or display over the furniture or
> door in front of it within the pick window (a plaque's activator), and the plan's hover names only what a click
> there can pick (containers, displays, doors, furniture; no walls), by the names the Selection panel uses. The
> *Height cut* thumbs, once together, part again: the side pressed, else the drag's direction, picks the thumb, and
> the low end never passes the high one. The Colours legend lists what the view draws: by category or fill, a
> container or display with no colour of its own is drawn in its kind's colour, faded, with a weaker highlight; under
> *None* the 3D legend is the one line *No tints in 3D*; a group swatch's tooltip says *All categories under Ammo*.
> *Terrain* is a 3D layer only. The Camera popover's rows share one left edge, and *Outlines* says what it boxes
> (*everything a click can pick (P: anything)*). Tooltips wait for the mouse to move after a click, so a tab's or a
> header's tip never comes back over the rows the click showed, and a section head's info tip wraps at 28 em. The
> drawer opens on a first run. Each inspector panel keeps its own scroll (the bulk editor its own too), so one never
> opens part-way down another's. The Draft panel's comparison tooltip is a summary (*3 of its 14 containers with
> categories differ*) and up to 8 plain lines (*Dining room cupboard: Food & drink in the shipped template, nothing in
> the draft*), then *+N more*. *Where items go* gives a cut name its tooltip and lists a container's items under one
> heading per category, 20 lines at most. The drawer's edge, where the least height is the most (150 % at 1366x768),
> is a plain rule with no resize cursor; the rail's resize band is centred on its edge.

> **Design judge round 4, 2026-11-12.** An edit undone back to the saved template clears the unsaved dot. The bulk
> editor offers *Add this cell to the home* for a cell outside it, says a mixed role in full (*Mixed: 2 sorted, 1
> off-limits, 1 not listed*), skips respawning containers on *Sorted* and *Give all* (*Set 4 · skipped 1 respawning*,
> in the warn hue), calls respawners that are off-limits safe (*2 of them respawn · off-limits, safe*), and an
> all-off-limits selection shows *Off-limits containers take no categories* instead of the chips. The status row
> takes a kind (ok, warn, error, neutral) and names the open area after the home (*Lakeview Manor · Cellar*). `Ctrl+1`
> `Ctrl+2` `Ctrl+3` close an open popover and toggle their panel; Esc closes a popover while its field is empty, and
> a click outside one that lands in a text field reaches it. The text size steps snap to tenths (*Auto* lit only at the
> automatic size). The rail's filter count includes the filters a search keeps on, a group with search reads *N of M
> homes* and lists at most five plugins in its tooltip, a row found by its EditorID or plugin says so in its summary,
> the summary keeps its tail (*…Hearthfire*) rather than vanishing (round 5: only that, a search's match or a name
> clash's EditorID; counts that do not fit are left out), and the compact switcher opens scrolled to the
> open home. Objects with no game name read their EditorID in words; rack kinds read *Any rack*, *Weapon rack*. Checks
> and keep-rule lines are links that select or show what they name (a keep rule flashes its chip in the Template
> panel and focuses its field); the category picker cuts long names with "…" and says in the status row when the
> category is also on another container and which sorts first. The Draft panel starts at its top for each home, a
> rejected suggestion that made a binding takes it back out, and *Draft again* asks in the confirm's words. The 3D
> hint line and the Camera popover say *F: frame selection*.

> **Design judge round 5, 2026-11-13.** Doors are a light gray (200, 200, 200) in the plan, the 3D view and the
> legend, no longer the Keys yellow. A category's colour comes from its group's hue; its subcategories (the shipped
> ones in id order) turn 24° apart around it, lighter and darker by turns (value x0.80 / x1.20), so siblings such as
> Potions and Poisons, Gems and Ores & ingots differ (CIE76 ΔE 12 or more within a group, a unit test over the
> shipped Categories); an id outside the set keeps its hashed hue. A legend row lights (`bg3`) under the pointer while
> the view dims the rest. The home switcher's search sits above its list, full width, with the keyboard; the list
> scrolls under it with a hairline once scrolled. The rail search's clear button takes 18 px, not a square, so
> *breezehome* reads whole at 150 %. A shortcut tooltip puts the keycap on its first line, centred on it, and a
> second line under both (*Run the planner again (158 ms)* `R`, then *Items, then categories, then the master;
> displays last*). Tooltips hold on the wheel as on a click: the rail's group and row tips go when the list scrolls
> and come back when the mouse moves. Setup's *Rescan* and the rail's share one tooltip. A left click on *1 texture
> missing* copies the list (*Copied 1 line*) when no mesh is missing. *Back* reselects what was selected when the
> home was left, without framing it. The bulk editor's Note box reads the shared note again after an undo or redo.
> An edit that moves the selected row (a role change re-sorts it) scrolls it back into sight. A funnel's counts are
> the rows its column would show under the other columns' filters and the text (*Filled 4* under *Kind: Any rack*),
> and *N of M* leaves a held row out (*0 of 46* over *No row matches*, the held row muted under it). The Displays
> table's Kind funnel lists the cells' words (*Any rack*, *Weapon rack*, *Plaque*). The Doors table's *Cell* shows
> the full `Plugin.esm|0x...` in every row, its tooltip the destination's EditorID. *Where items go* holds the
> selected row, muted, when an edit or undo takes it out of the filter, draws another cell's row with its kind icon
> and opens that cell on a double-click (*Double-click: open Grounds to see it*), and the *One category* list snaps to
> whole rows under its filter field. *All cells...* lists each cell once. The Draft panel: *Draft again* with a
> template open redraws the draft and keeps the template (*Drafted again; the template stays open: Use the draft to
> switch*); its *Displays* fold has rows like the containers' (*Weapon Rack · 0.0 m (second)*, the heights the
> tables give), a click selecting one; *Draft all homes* counts from the homes already drafted to all of them, and
> with every home drafted says so at once (*Every home has a draft · 221 to save*); the *Save drafts* fold reads *N
> homes left alone: no chest the draft could make the master* with each home's reason muted after its name. Checks
> and the palette name a container off the home *· outside*, as the tables do; Checks' *N containers with no
> categories* filters the table and selects nothing. A greyed palette row shows why in place of its detail (*Potions
> Select a container first*). The category picker gives a name its whole width; the id is cut or left out. The 3D
> overview of an exterior looks for a clear line to the containers from 8 sides, then steeper, then from straight
> over the highest thing around them, so Lakeview's Grounds no longer open inside the pines.

### 3.4 Art the editor reads from the player's install (optional)

`Assets::Read` already serves any DDS in the merged Data folder and archives. The art set rules out game
assets as decoration, so the editor draws none (the start panel's header sits on plain ink; `ui/Art` stays
for the thumbnails' textures). What it reads is data:

- No texture behind the start panel's title.
- The selected object's **own mesh** rendered as a 96 px thumbnail at the top of the Selection panel
  (`render::Scene` already loads it; render the one model to a small offscreen target with a fixed camera).
- The home's main cell as a thumbnail in the switcher dropdown is out of scope for now (cost).

Never read SWF (SkyUI's icons) and never copy art into the repo or the zip.

---

## 4. Keyboard

| Key | Does |
|---|---|
| `Ctrl+K` | command palette |
| `Ctrl+1` / `Ctrl+2` / `Ctrl+3` | rail / drawer / inspector |
| `1` / `2` | 3D / plan |
| `P` | pick anything (3D) / left drag pans (plan), on or off (not `S`, which flies back with the right mouse held) |
| `C` / `V` | colours by category / by fill (toggle) |
| `F` / `Home` | frame selection / overview |
| `L` | layers popover |
| `Ctrl+S` / `Ctrl+O` / `Ctrl+D` | save / open template / draft all |
| `Ctrl+F` | find a home (rail search) |
| `Ctrl+Z` / `Ctrl+Y` | undo / redo |
| `Ctrl+click`, drag | add to selection, box select |
| `↑` / `↓`, `Enter` | rail: move, open the home (while the rail or its search has the keyboard) |
| Middle drag / Right drag | pan / fly (with `WASD` in 3D) |
| `Esc` | close popover or palette, then clear selection |
| `Ctrl+=` / `Ctrl+-` / `Ctrl+0` | UI size larger / smaller / auto |
| `F5` | rescan |
| `Delete` | remove the selection from the template (asks when more than one) |

> **Built:** the command line's `--tab` (view, drawer) applies to that run only: the state file keeps the
> remembered layout until a panel is changed by hand.

The command line keeps every flag (`--tab` maps: `3d`/`plan` to the view, `containers`/`displays`/`doors`/
`preview` to the drawer tab, `template` to the inspector panel; `--drafts` per §2.8). `--screenshot` keeps
working so the guide's figures can be retaken. A value the window does not know (`--tab`, `--inspector`,
`--popover`, `--colours`, `--layers`, `--theme`) is an error (exit 2), and a `--home` that matches no home exits 1
after its screenshot (EDITOR.md §5.6).

---

## 5. What goes away

- The three top buttons (Start / Homes by mod / Draft all homes) and `Mode`.
- The MO2 path row and the setup status line as permanent chrome.
- The "1. Player homes / 2. Cell / 3. Cell" numbered headers.
- The three toolbar rows over the 3D view.
- The separate drafts view, its home list and *Open in the editor*.
- Top-level tabs for Containers / Displays / Doors / Template / Where items go.

---

## 6. Done means

- Every feature of EDITOR.md reachable in the new layout; the CLI flags and `--screenshot` work.
- The guide's figures retaken; EDITOR.md §2, the user guide and the Nexus article updated.
- A first-time author opens the editor, sees the rail, clicks a home, clicks a chest, picks a category and
  saves without reading anything.
- The window at 1280 × 720 is still usable (rail and inspector collapse to strips on demand).
- The home is the hero at any size: at 1366 × 768 and 150 % the view keeps at least 45% of the width and half the
  middle's height (App.cpp's floor), and the inspector's empty-state buttons wrap instead of clipping.
