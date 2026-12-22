# Changelog

## [Unreleased]

### Dova Stash Editor (paused, not in a release)

- Dova Stash Editor (in development): a template editor that runs outside the game. It is not in a release yet: build it from the repository (`cmake --preset editor && cmake --build --preset editor-release`), which puts `Tools/DovaStashEditor.exe` in the mod folder; under MO2, add it as an executable. It reads your MO2 instance (none found: the start panel lists the Skyrim instances MO2 registered, one click opens one), or a Skyrim Data folder for Vortex and plain installs, and lists every player home of your load order under the mod that adds it. The panel's About page says where a build installed it.
- One window: your homes in a rail on the left (one search box for home, mod, plugin or Nexus id; homes that share a name show their cell's EditorID; each home with its cells, templates and one status word: *yours*, *shipped*, *auto-draft*, *draft*, *none*, or *rebuilt* when a loaded mod rebuilds the home), the home in 3D or as a floor plan in the middle, the inspector on the right (Selection, Template, Draft, Checks), and a drawer of tables under the home (Containers, Displays, Doors, Where items go) that sort by any column and filter. Ctrl+K opens a command palette, and every tool has a key.
- The 3D view looks like the Creation Kit's: meshes and textures from your mods and archives, exterior terrain and the cells around it, a fly camera, and a roof cut (untick *Layers* › *Roof*) so caves such as Wuth Rein show their rooms; the whole home draws by default. The overview frames the home; layers hide effects, trigger volumes and the boxes that stand in for missing meshes.
- Set every role a template has. A container's *Role* is one list with a line under each choice: *Sorted*, *Master*, *Area master* (a joined cell's), *Sell chest*, *Off-limits*, *Not listed*; a respawning container can only be the last two, and the others say why. A display is *Filled* or *Not used*, with its categories, items or armor set (from any set of the load order). Changing a role and back keeps the label, categories and note. Then keep rules with quotas and Restock, and the mods that rebuild the home. Undo and redo cover every change, and undoing back to the saved template clears the unsaved mark. Select several (Ctrl+click, drag a box) to give them a category together.
- *Draft all homes* (Ctrl+D) drafts a template for every home in the background: the master and each container's categories suggested from names, nearby stations and items, each with its reason, and an area master for each joined cell. Review a draft in the Draft panel, then *Save N drafts...*. An auto-draft only ever replaces that home's earlier auto-draft; open one and Save to make it yours. Drafts explain each choice ("one of 4 that can be the master"), join a Hearthfire home's grounds and built rooms (a room's name counts: an Armory takes weapons), and tell rows with the same name apart by room, nearest station and side of the room. The Draft panel says what it compares ("The draft and shipped: 1 of 39").
- Checks lists errors first (click one to select it) and what the template still lacks. It runs the game-data checks of `esm_dump.py check` over every cell the template lists: a reference that is not in the home or not a container, a container that respawns or that an upgrade removes, a scripted bookshelf listed as a container, a master that starts disabled. Save waits while there is an error.
- *Where items go* runs Dova Stash's own planner over a sample haul and colors the containers by how full they get.
- *Colours* › *By category* gives every category a color of its own, told apart from every other one and from the master's (before, a group's categories shared one hue: four greens, four purples). The common ones keep a color that suits them: weapons red, jewelry gold, ingredients green.
- A draft's master is the chest nearest to the home's entrance (the door that leads outside; Honeyside's front door, not its porch), where you drop everything on coming home. Before, size and standing in the middle of the room counted as much, and a cellar door counted as an entrance. A draft never makes a merchant's chest (a spouse's shop stock) or a loot chest with the respawn flag the master, and marks merchant chests off-limits.
- The save dialog says where a template goes in words (*Winter Cove\Test.json in the MO2 mod "Dova Stash Templates"*) with the whole path under it; the path alone broke its line inside the mod's name and read as the Dova Stash mod's own folder.
- Saving: templates go into a "Dova Stash Templates" mod under MO2, one folder per home (`Templates/<Home>/<Author>.json`, the game reads them all); a home over several cells is one file. The Template panel lists every template of the home (shipped, yours, other authors') to switch between. There is one *Save*, in the title row; it asks for your name when no author is set, and *Save as...* (in the ≡ menu, with *Copy JSON*) writes a copy anywhere. Opening another home with a template file changed asks first, with *Save and open*. *Save to* never offers the Dova Stash mod itself (an update would replace what you saved there), and with one place to save it just names it.
- The Template panel's *Areas* say it in plain words: each cell by its game name (*main area*, *joined*, *open now*), the label players see, where a joined area's leftovers go, and *This cell* as a sentence ("Owned by nobody. Its containers never reset.").
- Tables filter from their column headers (Kind, Role, Notes; Kind, Filled with; Fill), with a *Filter rows* box for any text; numbers sit right-aligned under their headers. They use the Selection panel's words (*off-limits*, *sell chest*, *not used*), and the Doors table and the Template panel's areas name each place as players see it (*Lakeview Manor, Cellar*; a joined area by its label, *Grounds: Skyrim (-3, -18)*).
- In 3D, containers are colored by category from the start and can be clicked through the roof. Section heads are sentence case, colour in the homes list marks only drafts, rebuilt homes and yours, table text ends in "..." at its column, and a category chip carries its category's colour. The category picker leads with names and Enter takes the first match. The selected object's record details are folded away under its role.
- State reads as a dot and a word everywhere (the rail, the title row, the start panel, a container's facts), never as a pill; accepted Draft suggestions show a check, with the confidence legend under the head. A search with no match says so.
- Started from MO2 on a very large load order, the editor no longer hangs on *Finding homes*; the log records each stage of the home scan, and any Dear ImGui error.
- Found by using every part of the editor, not by looking at it: *Draft again* no longer crashes, nor does a long template note scrolled out of view; a UI size change no longer mixes font sizes; one Esc closes a popover and the next clears the selection; the *Respawning* filter finds containers with the respawn flag; a tall home's containers keep their height instead of reading *outside*; the title keeps *draft* after a rescan. *Take this area out of the home* asks first and takes the area's entries with it. The 3D selection is a white frame (the yellow read as the Books, Keys and Door tints). The command palette lists categories and the Draft panel's commands, tables say which filters hide every row and offer to clear them, and the category picker says which container already has a category. Up, Down and Enter move the homes list only while it has the keyboard (Enter in a filter box or a template field no longer reopens the home), the list's search also filters an open *All cells...* listing and its footer counts what the search keeps, *Height cut* is one slider with two thumbs, every selected object is white in the plan too, the column list of a table is its header's right-click menu, a multi-selection's *Role* is one *Sorted | Off-limits* control that says when the selection is mixed, and *Take this area out* covers a draft's areas. *Pick anything* (3D) and *Left drag pans* (plan) are on P, so S only flies back; every ask that removes something is one dialog, and unticking a joined area in the Doors tab asks too; a click on a weapon plaque takes the display behind its activator; a template's empty name or odd version is a warning with its fix in Checks; homes of one name are told apart in the flat list, and the list, its footer and the start panel count the same homes; the drawer is open on a first run. *Where items go* says which container, or the displays, took a container's items instead of blaming the sample; hovering a row of the *Colours* legend picks out its containers; F frames a plaque from the room side, and an exterior's overview frames its containers; accepting then rejecting a suggestion, or undoing back to what was opened, clears the unsaved dot; a column filter for a kind the home lacks stays visible so it can be cleared; the drawer resizes in small windows. Doors are light gray in the plan and the 3D view (they shared the Keys yellow), and each subcategory has its own shade around its group's hue, so Potions and Poisons differ; F and a double-click frame plaques in cases and alcoves, and Lakeview's Grounds no longer opens inside the pines; *All cells...* lists each cell once; *Back* reselects what was selected; *Draft again* keeps an open template; *Save drafts* says why each home was left alone; a column filter's counts follow the other filters. Homes and cells of one name always show what tells them apart, on a narrow rail too; Enter in the rail's search opens the first hit; the command palette finds each layer by name (*Hide the roof*); the Kind column keeps its width after a UI size change; people are gray boxes, no longer the mannequins' pink; a master that stands in another area of the home is named there (*Chest, in another area*), not *none* or a form ref; a selection with only the master among its containers says *Master: stays as it is*. Saving, tried in a folder of its own: a copy saved from a shipped template is the open one from then on (one row marked in *This home's templates*, the title says *yours*); *Saved version...* shows in the status row however long the save took; Enter in the name field saves; the save dialogs keep one width and wrap a long path; the start panel names the mod a home was saved to and tells two homes of one name apart; entries of a template file that cannot be read are listed under *Checks* instead of passing in silence; *Save all...* leaves an auto-draft that has not changed alone (no backup, no new version) and its banner goes once the drafts are saved; and a saved auto-draft no longer changes how its home is found, so the same home drafts the same way every time.
- The look follows the press kit: black, white and grays with Cinzel and Jost; color only for state and data. `⚙` Setup has *Dark* and *Light* themes inspired by xEdit's (*Export...* writes one to edit) and a *UI size* (Auto picks 125 % on a 1440p and 150 % on a 4K monitor; Ctrl+= / Ctrl+- / Ctrl+0). The window remembers its panels, sizes and view.
- A template the editor's *Draft all homes* saved, that nobody has saved since, comes after every template someone made for the same home, whatever its priority or version: the hotkey, the first-visit notice and "Set up homes from a template on first visit" use it only in a home that has no other template. Applying one gives a normal setup.
- The editor's *Draft all homes* marks its files `"autoDraft": true`; saving one by hand takes the mark away.
- The Template panel has *Displays* › *Fill*: whether the template fills all displays, only the uniques or none, or leaves it to the player's setting.

### Development

- Dova Stash Editor: preset `editor`; decided (EDITOR.md, Decisions): objects are picked on the 2D floor plan and in a Creation Kit style 3D view, and the whole load order loads by default (toggle: home plugin + masters only). `docs/EDITOR-UX.md` specifies the one-workspace UI; EDITOR.md §2 and §9, the user guide's text, BUILDING.md and the editor checklist (TESTING.md §8) describe it.
- Dova Stash Editor: the editor build (preset `editor-release`) copies `DovaStashEditor.exe` and `.com` into the mod's Tools folder itself, and the plugin build no longer does (it could put an older copy over a newer one); the target `DovaStashEditor_deploy` copies it again without a rebuild (`cmake --build --preset editor-release --target DovaStashEditor_deploy`).
- Dova Stash Editor: `ctest --preset editor` (and `cmake --workflow --preset editor`) runs `DovaStashEditorTests` (the BSA, Assets, DDS and NIF readers); the golden test `editor/tests/editor_golden.py` compares `--cell` with `esm_dump.py` on every shipped template's cell and skips cells whose plugin is not in `--data`. Screenshot flags `--home`, `--inspector`, `--palette`, `--popover <id>`, `--window WxH`, `--tab`; screenshot runs no longer change `state.json` (`--state <file>`); `--help` lists every `--popover`, `--colours` and `--layers` value.
- Dova Stash Editor command line: `--render-cell` (with `--roof-cut`) draws a cell to a PNG without a window; `--draft-all` (`--save-to`, `--compare`; a template the game does not offer reads `off: <plugin> loaded`) and `--preview` draft and preview without one; `--theme`, `--text-size`, `--layers` and `--sort` / `--filter` / `--quick` set one run; a typo in `--tab`, `--inspector`, `--popover`, `--colours` or `--layers` exits 2; `--home` prefers an exact cell EditorID, and one that matches no home exits 1. `DovaStashEditor.com` beside the .exe waits for the editor in cmd or PowerShell and passes on its output and exit code. Console and screenshot runs log to `%TEMP%\DovaStashEditor\editor-run.log`, so `editor.log` keeps your last session.
- Editor `--screenshot` runs never hang: without an interactive desktop (session 0) they draw off-screen at the `--window` size and save the same image (a window without `--screenshot` exits 3 there); errors go to stderr and the log (exit 1) instead of a message box, also a run that asks for a home (`--home`, `--cell`, `--mod`, `--drafts`) with no MO2 instance (`error: no home open (...)`, not a start-panel image); `--timeout <s>` (default 180) saves what is there and exits 4; `--help` says so (a `--screenshot` run without a desktop draws off-screen).
- The editor's deploy follows the plugin's rules: `DOVASTASH_DEPLOY_DIR` from the environment, and no deploy (nor stray folders) when the default mods folder does not exist.

## [2.0.0] - 2026-12-21

The first release on Nexus Mods.

### Highlights

- **Overhauled all 19 Vanilla, Hearthfire & Creation Club templates (v2.0.0):** 100% coverage of all 39 default categories in every home (fixing major category gaps in Goldenhills Plantation, Honeyside, Gallows Hall, Myrwatch, Hendraheim, Nchuanthumz, Dead Man's Dread, Shadowfoot Sanctum, Tundra Homestead and `misc.lights` everywhere), universal Main Hall fallbacks across all 27 Hearthfire wing combinations and pre-upgrade Goldenhills, per-cell completeness in Myrwatch Tower & Gallery, and logical station/room placement (e.g. Myrwatch Gallery smelter ores, Nchuanthumz unswapped bookshelf/enchanter chests, Bloodchill tanning-rack hides & smithy clutter, Gallows Hall workshop barrels, spell tomes grouped at enchanters).
- **Displays auto-use by default:** every available display of an enabled kind (weapon racks, mannequins, item plaques, display cases, bookshelves and uniques) is filled automatically by default during sorting unless turned off on its card.
- **Dedicated unique slots:** single-item unique display slots (masks, claws, artifacts and custom home plaques like Woodcutter's Axe or The Fishfork) show as *Unique* instead of *Plaque* and stay on Auto-fill even when placed by hand.
- **Bookshelves:** uncategorized shelves leave out notes/journals (`books.notes.*`), yield to storage containers or custom filters that claim a book more specifically, feed empty dedicated book plaques (refreshing the source shelf), and never lock into `learned` when books are removed by hand.
- **Auto-load exterior exit doors:** pressing the hotkey while looking at an automatic load door (editor-marker cave/home exits that do not raise crosshair events) opens the Door card for Restock tagging, and leaving through an auto-load door honours its `Always`/`Never` restock rule.
- **Custom filter builder & sell chest:** a new custom filter starts with a blank Category field and a collapsed, searchable category tree matching the normal category picker; marking a container as a sell chest starts blank instead of auto-selecting *Clutter & other misc items*.
- **Legacy of the Dragonborn protection:** Museum Shipments crates (including player-placed ones), Artificer's Dwarven Spider, Display Drop-off, and LotD sorting/sell containers are never used in any home (`SelfSorting` entries support an optional refusal `reason`).
- **Retired standalone Learned tab:** per-item *Forget* and *Forget unused* live in each container's *Learned* fold, with *Learned* / *Not learned* filters across Containers, Displays and Everywhere search. Keyboard events are blocked at the front of the input sink while the Prisma UI page has focus.

- **Templates for official homes only:** the download has the 19 vanilla, Hearthfire, Dragonborn and Creation Club templates. The 13 mod-home templates of 1.0.0 are test fixtures now (`tests/ingame/mod`), not in the download; a home already set up from one keeps its setup. Dova Stash still works in any home, mod-added ones included: set it up with the hotkey, or use a template its author or another player made.

### Fixed before release

- Menus opened without their data: the hotkey card was empty on the first open after a launch, and later opens could show another home's containers or displays.
- The set picker counts what you own now each time it opens, not what you owned the first time.
- A question left open while you load a save is dropped, not answered *No* in the loaded game.
- Changing a mannequin's set or outfit while displays are still filling waits for them, instead of leaving it bare.
- A rule file of another mod with a name your Windows language cannot spell, or a number too large in a JSON file, no longer stops the game at startup. A log file that cannot be written no longer stops the plugin from loading.
- Using a template no longer lists an area master you set yourself as *Previous area master* too.
- The missing-mod banner names your keyboard hotkey when no gamepad hotkey is set, and the question before a template is used speaks of that template, not of the active one.
- A plain item that shares your inventory with a worn, tempered, enchanted or renamed copy goes to storage on Deposit. It was planned for a rack that then refused it, so it stayed on you every time.
- An empty weapon rack that another mod left switched off takes a weapon again. It was planned for one and then skipped without a word, so the weapon stayed on you.
- Adding the outdoor cell you stand in to your home works right away. Before, Dova Stash did not see it as part of the home until you left and came back.
- The menus' warnings, rows and spacing were gone over once more.

### Prisma UI is required

- Prisma UI is now required and the only menu interface, VR included. The UIExtensions lists, the SKSE Menu Framework
  panel, the message-box menus and the *Style* setting (`[UI] iMode`, with `bCenterMenus`) are gone. Without Prisma
  UI, Dova Stash logs an error and says "Dova Stash needs Prisma UI" when a game loads and on a hotkey tap; quick
  keys, sorting, QuickLoot IE and the icons over containers still work.
- The category picker checks like a normal tree: with a group checked, every category in it shows checked, and
  unchecking one keeps the rest (the *Only* rows are gone). Checking the last unchecked category of a group checks
  the group.
- A button's number key is a small muted digit in its very top left corner instead of a boxed key before the verb,
  and every button with a key is framed.
- The hotkey card and the manager have an X in the corner to close them (Esc still works); it replaces the manager's
  *Close*.
- A container's role reads *Storage | Master | Sell chest | Off* (*Sorted* is now *Storage*). Choosing Storage on a container with nothing to route shows it chosen with the category picker open, and Off, another role or Esc drops it; before, the switch kept showing Off and Off did nothing.
- *Sell chest* is offered only while there is no sell chest: like the master, change it from the sell chest's own card.
- *Dress by hand* opens the mannequin's inventory: it is opened the way the mannequin's own script does (`Actor.OpenInventory`), since activating it from code opened nothing.
- Search fields show a magnifying glass instead of words. The Displays tab's filters are icon buttons inside the search field, so the rail's head is one line: *Kind* (shapes, or the chosen kind's icon) and *Status* (before *Show*: a ring, full for Used, empty for Unused). Every choice has its icon and count.
- Every row of the Displays list ends in its status ring: full for used, empty for unused, struck through for in use but can't fill (hover it for the reason). The word *Unused* is gone from the rows.
- The Displays *Status* filter is always there, also on *Uniques* or a search, and its choices no longer overlap: *Used* leaves out what *Can't fill*.
- *Kind* and *Status* take several choices at once (Weapon racks and Mannequins; Unused and Can't fill): each choice has a box, *All* clears them, and the list stays open until Esc or a click away. The button's tooltip names the choices; your choices are kept as before.
- Display-kind icons no longer sit on a tile.
- Cards no longer show a sideways scrollbar.
- Display kinds have icons of Dova Stash's own (weapon rack, mannequin, wall mount, display case, uniques, bookshelf) on
  the Displays list's headings and in its *Kind* filter, coloured by your UI skin.
- The sell chest's icon is the *All* icon with your gold icon in its corner: in QuickLoot, over the chest and in the
  manager.
- The Dova Stash logo sits in each window's top-left corner instead of floating above it, so the windows have more
  room. The manager has no *Back* button (gamepad B still returns to the card; Esc and the X close it).
- The Displays list names each rack, mannequin and case again, with what it holds under the name.
- Mannequins: *Return to stash* asks before undressing. Switching between *By category*, *Set* and *Outfit* closes
  the open list every time (from the set list, *By category* did nothing), and picking *Outfit* again no longer
  saves the outfit over.
- The mannequin card lists every worn piece with the icon your inventory shows for it (cuirass, boots, gauntlets,
  helmet), and in Set mode names the chosen set on its own *Armor set* row; the mode buttons always read *By category*,
  *Set*, *Outfit*. Display rows in the manager show the same icons on what racks, cases and mannequins hold.
- The home card's quick keys now run in reading order: 1 Deposit, 2 Sort all, 3 Restock, 4 Open master, 5 Sell, and
  the card lays its verbs out in that order. Keys you rebound keep their binding.
- Hover any setting, role or mode for a short explanation of what it does. Settings › About lists the author and
  credits.
- Displays: the rail groups displays by kind (weapon racks, mannequins, item plaques, display cases, bookshelves) under
  headings that fold, and a *Kind* dropdown filters it to one kind or to *Uniques* (plaques and cases). *Mark in the
  world* floats a display's icon over it, through walls, so you can find it; it stays until you turn it off or quit.
  *Fill here* is now *Displays to fill*, and its *As in Settings* switch reads *Use the default · Settings › Sorting*.
- The master can only be moved with *Change master* once there is one; the role buttons no longer offer Master. The
  list says what each container takes now under its own heading, and every choice asks first.
- The master's icon is the Dova Stash logo everywhere (over it in the world, on the manager's rail); a
  sell chest's is SkyUI's "All" icon (the logo icon is a sharp 64 px copy, smoothed). The logo above the windows and
  on the rail's master row is the press kit's transparent logo rendered near the size it shows at (192 and 48 px), so
  it stays sharp (the 1024 px PNG looked low-res scaled down). Keep rules naming an item show its category's icon. A sorted container with no
  categories says *No categories* on the rail.
- Hold the hotkey to open the manager. With the hotkey held, C, D, L, H and S open its Containers, Displays, Learned,
  Home and Settings tabs (each tab underlines its letter; in the manager the letter alone switches). The home card's
  numbers are the quick keys, so K+3 does what the card's 3 does.
- Esc closes the manager again (it reached the game's menu instead of the page). Esc is now the one key that closes
  these menus: the Dova Stash hotkey starts quick keys and long presses, so it no longer closes a card.
- Animated SkyUI icons (a sprite that keeps playing in the icon's SWF) animate in these menus too, as they do in SkyUI
  and over containers; none of the stock SkyUI icon sets animates.
- Filters and settings with several choices are dropdowns instead of rows of buttons: the Displays rail's *Kind* and
  *Show*, the template catalogue's *Show* and crafting *Materials*. Retrieve says what its number counts
  ("10,005 items").
- Settings › Menus › *Size* scales these menus from 85 to 190 % (`[UI] iMenuSize`), live.
- Menus open the way you left them: the manager's tab, each tab's search, the Displays filters and folded kinds, the
  Settings section, the Home part open and a card's open lists are kept across opens and saves
  (`SKSE/DovaStash/PrismaView.json`). Pickers and questions still start closed.
- QuickLoot shows the master's Dova Stash logo in its corner instead of the word "Master".
- Pickers and lists open in place, under what opened them: Retrieve keeps Deposit, Sort all and Sell on the card, Add
  category opens under the chips, a mannequin's set and categories under its dressing mode, *Displays to fill*, Holds,
  Wears and keep rule pickers under their rows. The rail and the rest of the card stay.
- Every list and pane opens where you left it scrolled (manager tabs, each Settings section, the cards), and the mouse
  wheel scrolls three times as far.
- Displays: a weapon rack or mannequin row shows what is on it as pills with their category icons, instead of
  "Mannequin 3"; a bookshelf row counts its books.
- Displays: glass display cases are listed as display cases, one row per case with its weapon slots inside, instead
  of anonymous weapon racks; the *Display cases* switch fills them, and the hotkey at the glass opens the case.
- A mannequin's *Stash armor* reads *Return to stash*.
- Every text in these menus follows the game-font size match and *Size* alike: secondary text, *Manage home*, key
  hints and prompts no longer shrink with a small-drawing game font, and nothing is smaller than 15 px at 100 %.
- A container that isn't set up shows *Off* as its role, and the card's first focus is the chosen role (it was on
  Sorted, which looked chosen).
- Fixed: *Dress by hand* did nothing (the mannequin was activated while the menu was still closing); it now waits and
  retries like *Open*.
- Settings: each section opens under its own heading with every setting listed; the icon options, the template
  catalogue, Problems and About are no longer folded away, each under a heading of its own.
- Clear categories, Remove from setup, turning a container Off, Forget, an area's Remove, Reset setup and Reset settings
  ask in a confirmation window first, saying what goes and what stays.
- Icons over containers with *Only in line of sight* on show for containers opened through an activator (a potion
  shelf in front of a hidden chest): the sight test now looks at the icon's own spot.

- Design pass, graded by three reviewers on the project's design skills until each scored it 9 or more: text and
  verbs line up on one edge, one switch and one disclosure look everywhere, hover no longer draws the focus
  border, every visible verb has a number key (hidden on a gamepad), card footers keep *Manage home* in its
  corner, warnings are amber text rather than a dot that looked like a category, and the crafting and fill
  explanations became the control itself (*Auto · From storage*, *Default · All*).
- Manager: the master's card has Deposit, Sort all, Restock, Retrieve and Sell as on the hotkey card; Displays has a
  bar for what applies to the whole home; Settings has a rail of its sections; keep rules are one choice
  (*From: Every home · Both · This home*); the template list is a filter (*Installed* · *All*).
- Questions and messages in the page start with a capital once the *Dova Stash:* prefix is taken off.
- Hands-on review pass (the judges used the page, by mouse and keyboard, at two sizes):
  - Off → Sorted no longer brings back Sell; Sell now shows only on a sell chest in use; one role question at a time.
  - An open confirmation takes the keys; Esc closes one layer at a time; Settings opened by the hotkey closes on one Esc.
  - Windows stay whole on screen while dragged, when restored and when the resolution changes.
  - Retrieve keeps its search while typing and has the card to itself while open.
  - The container card leaves what it learned and its item bindings to the manager; Restore name moved into
    Rename; a container out of reach shows its reason and Manage home.
  - The category picker shows no stock counts and hides the chips while open; a chip a wider one covers is hidden.
  - The setup card offers the best template and *Other ways*; the mannequin's set is one button, and picking a
    set has the card to itself.
  - The Home tab is folded rows, one open at a time; Settings shows one section, picked in its rail; using one
    more display applies at once; a question hides the window behind it until answered.
  - The home card names the master on its button; the setup card reads *Use template* when the template has the
    home's name; a plaque can be taken down with Auto-fill off; the mannequin modes read *By category* / *Set*.
  - The selected row in the manager's rail leaves its summary to the detail; removing a chip moves focus to the next
    one; the Setup file part folds its backup dates under *Restore backup*; Clear categories shows with two or more.
  - A question, a removal, an open Retrieve or a set picker has the card to itself; Remove asks only when it would
    clear something; a new container shows its role control and Manage home only.
  - The master's detail in the manager has *Change master*; a category a wider one covers shows *Included* instead of
    a checkbox; the set picker has *Back*; *By category* applies only once a category is picked.
  - Keep rules open one picker at a time; the backup dates close on their own Esc; a card dragged low rises as far as
    its content needs and returns to its place; the displays rail names duplicate displays by area.
  - A picker's Done (and the set picker's Back) sits in the card's title row; Right / Left fold a category group.
  - The home card's Sell and Buy back carry their count and gold; a plaque names its item once; Fill now hides when
    it can't fill; a mannequin already wearing its outfit shows it once; the save form's learned switch shows only
    when something was learned.
  - Change master is one list in place of the rail; a role question shows the question alone; the category picker
    opens fully folded; a rule already added isn't offered again; the backup dates and the restore and reset
    questions show only their own part; Other ways lists every template with Back; a card opening a picker near the
    bottom of the screen rises to fit it.
  - Restore name shows again after a rename (the snapshot now sends the base object's name); a sell chest set Off and
    then Sorted no longer comes back as a sell chest; a mannequin's first category is one action; the d-pad folds
    and unfolds category groups; the Displays tab folds its home-wide options under *Displays to fill*.
  - One task at a time in the manager too: a picker, Rename, a role question, Remove, Clear categories and Forget
    hide the rail, the display bar and the tabs until they close, and Esc or Done returns focus to the control that
    opened them (a Home tab row, *By category*, *Add category*). Learned is a folded row with its count. Remove on the
    hotkey card is for a container set Off; the rest remove it in the manager. Master and Remove no longer warn that
    a custom name is lost (it stays). Save name is disabled while the name is blank.
  - Keep rules: typed text is offered as a rule only when it reads as one (`Plugin.esm|0x…`, a pattern, a keyword's
    EditorID); a quota isn't offered a category another quota holds; every home's rules fold under their own row.
  - The set picker shows a plugin only where it tells two sets apart; a mannequin wearing three or more pieces folds
    them to a count; Outfit is offered only when the mannequin wears something; *Can't fill* shows only when a display
    can't; *Everything* is the last category; Problems and About open alone; a broken setup file offers its latest
    backup and Reset; the resize grip is larger.
  - Retrieve on the master in the manager opens on the first click (it closed itself before). Every question, form
    and picker in the manager hides the tabs, the rail, Back and Close, so its own Cancel, Done or Back is the one way
    out: Change master's candidates, Forget unused, Use over your own setup, an area's rename or removal, a backup's
    restore, Reset settings and the keep pickers. Change master says on each candidate what it would clear.
  - Keep rules take typed text only as a form reference the game accepts (`Plugin.esm|0x00ABCDEF`); a quota takes
    a listed category only.
  - Sell asks only when the chest will sell by itself (timed selling on). The master question reads *Replace Chest
    as master*. A container made the master turns into the home card; Open is quiet on a container set Off.
  - A display's covered choices show again, as *Included*, under the wider one (a bookshelf on All books shows
    Skill books). A mannequin's set is named on its segment, which reopens the set picker. Worn pieces and Learned
    fold back on a second click or Esc. A covered category found by search can be narrowed in place.
  - Save as template folds Author and Version under *Details*, and Enter saves. A backup is one row per date. The
    Sorting segments no longer clip *Uniques*.
  - Retrieve: a group's row unfolds it; *All books* under it takes the whole group (a click on Books took all 44).
  - Category search lists what matches and the groups above it; a group holding chosen categories shows a mark;
    a covered category is plain *Included* text. A display's chips use the picker's names.
  - Keep rules read a typed form reference as the game does (1-8 hex digits up to 0xFFFFFF) and treat two spellings
    of one reference as one rule. A quota's picker doesn't offer its own category.
  - The manager keeps the container being edited when the edit makes the rail filter stop matching it. The bumpers
    don't switch tabs during a task. Moving or sizing a window keeps an open question. Change master sits in the
    master's title row, shows only when another container can take over, and tells two of one name apart.
  - Using several more displays asks alone. A broken setup file offers its latest backup and Reset home on the hotkey
    card. Past sales fold under *Sales history*. Esc folds Save as template's Details before the form. A picker in a
    short manager scrolls only its list.
  - Retrieve's search lists a matching group as one *All books* row (Books above it did nothing), an open group's
    count moves to *All books*, and each opening starts folded.
  - A mannequin in Outfit mode wearing other pieces offers *Remember outfit* for any number of pieces (it was missing
    at three or more); the saved outfit folds like Wears.
  - Everything, once chosen, leads the category picker. A keep picker has one heading (*Always keep*) with Done, and
    in a short manager its search and Done stay in view. Clicking a question's own text no longer cancels it.
  - Sales history, an open sale and Every home's rules fold back on Esc one at a time; Selling reopens folded.
    Restore and Reset questions drop the Setup file title. Right on a Settings section enters its pane. The shipped
    template's button drops the *Dova Stash* line.
  - The hotkey in a home with a broken setup file opens the recovery card (latest backup, Reset home) instead of a
    message.
  - Retrieve survives a count refresh: losing the row asked about returns to the list, an emptied home closes it.
    Its Take question replaces the list. A group whose one stocked category is all of it has no *All* row.
  - Everything, once chosen, is the category picker's one row; a category under a chosen wider one is *Included*
    even when saved too. Keep pickers name their scope (*Always keep · Every home*); changing a quota's category has
    its own heading and Back. The backup dates have one heading with Back.
  - Answering a question that leaves the card returns focus to the button that asked. A display the home's fill mode
    leaves out keeps its settings in the manager. Joining a nearby area moves under Other ways. The manager's rail
    search finds a container by the categories it covers; an area already in a display's name isn't repeated.
    Templates shows only with templates, Problems' count only while folded, and an empty set picker says *No owned
    sets*. A mannequin's folded Wears no longer holds the first Esc after it empties.
  - Retrieve lists Arrows directly when it is all the ammo, and *All items* last. Add category hides when every
    choice is chosen or covered. A hotkey card whose home doesn't fill it drops Auto-fill, Made for and Takes.
  - The manager folds a container's specific items and declined suggestions under *Routing*, keeps "looking at" off
    the selected row, and doesn't repeat an area or "Unused". Using more displays asks only when ignored ones stay
    off. Empty keep lists are one action (*Add never-keep rule*); a quota's own group stays a fold to reach the
    categories under it. The backup dates open on the first date; Settings folds the template catalogue and puts the
    version inside *About*. Narrow settings rows wrap their segments instead of covering the label.
  - A keep search lists an existing rule as *Already added*. Display filters show only the segments that narrow the
    list. Retrieve asks only while the count is over 50. The rail's dots leave out covered categories, and Right on a
    rail row goes into its detail. Routing folds only declined suggestions (*Items 3* otherwise). Joining a nearby
    area is one *Add to <home>* row. The open template catalogue has the section to itself. Questions name the
    quantity (*12 learned items*); Change master's question drops its title; Keep rules' Both reads *This home +
    every home*; a mannequin's card says *Home auto-fill off*.
  - Display filters count what the search found. Restock follows the home's rules as they change. A chip that covers
    every choice opens the picker from its name; covered display choices fold into the wider row (*4 included*).
    Retrieve's group rows are one fold button. Quotas fold to one row each (*Arrows 50 · Restock*). Sell now shows
    only for a chest with something to sell, and Forget unused only on the unfiltered Learned list. Restoring into a
    home with no setup doesn't ask; declined suggestions count as a loss. Set pickers open on owned sets. A home's
    fill choice stays on the Displays bar (*Include when enabled*); "Uniques" is now *Plaques & cases*. Replacing a
    template asks *Yes / No*.
  - A chip removes only from its ×. Questions start on *No*. An open quota is the only rule shown, its Restock only
    with a target above 0 (Restock itself needs one). Equipped, Favorited and Quest items aren't offered as keep rules
    (always kept anyway). The Displays filter stays on while you search. Change master names what it clears beside
    each container. Save as template says when a name can't be a file.
  - Questions draw Yes and No alike. A chosen category group is one row; a one-result search shows just that row.
    Losses name one or two categories (*Clears Potions, Poisons*). A quota opens as its own pane, its amount typed or
    stepped. Right after you make a container the master, the home card offers *Change master*. Settings' window
    reads *Dova Stash*, and Sorting's row is *Default display fill*. An unbuilt mannequin's card is its reason.
  - Losses read *Clears routing: Potions, Poisons · 12 learned*. Change master shows each container's warning and
    returns to the card it came from. A Never rule Always overrides says *Always wins*. Settings sections come in
    three groups. Selling's summary is the live quote. With Fill here Off, *Use n more* goes.
  - Master from the card warns like Change master (the Sack's respawn note). Sorted on an empty Off container opens
    the picker. *Use n more* and the unused count follow Fill here. Questions sit beside their buttons. *Remove* reads
    *Remove from setup*. Retrieve drops *All items* when one category is the whole stash, and an open group's rows
    stop repeating its dot; a rack's chips lose theirs. Keep-rule search marks *Every home* and says *Item* only
    when a category name competes. About starts with the version.
  - Sorted on an Off container always clears the sell flag Off hides. After a promotion focus starts on *Change
    master*; a master changed from the card returns to that card. Display pickers offer *Only Skill books* under a
    wider choice. A set that would clear a mannequin's categories or saved outfit asks. *Fill here* opens as its own
    task; keep pickers' exit is *Back*; *Reset home* reads *Reset setup*. Up and Down step between rows (role, chips,
    verbs); Left on a category goes to its group. A card's picker keeps its place while you search.
  - *Only Skill books* ends with exactly that choice, even when others were saved under the wider one; several
    fold under the group. Outfit, and a category after Outfit, ask when they would clear routing or a saved outfit.
    An Off card has no Rename, an Off display no Holds; a plaque reads *Take down Golden Claw*. *Sell by itself
    after* reads *Auto-sell delay*; *Every home's rules* reads *Inherited rules*. The Sack's warning stays above its
    picker. Down into the categories lands on *Add category*. A picker stays on screen when the window resizes.
  - Use n more applies at once. Losses name the routes the card shows (*Alchemy*, not Potions and Poisons). An
    empty plaque reads *Place Golden Claw*. A container's warning note shows on its hotkey card. A category search
    says why a container matched (*Daggers via Weapons*). The Outfit question has the pane to itself. A template name
    of dots only can't be saved. Questions keep their text beside the answers on cards too.
  - A rail match through a wider route reads *Potions via Alchemy* on its own line. *Clear categories* counts covered
    routes. The set picker's *Every set* row is now an *Include unowned sets* switch, and a piece match names its
    piece. A Never rule under a wider Always rule says *Always wins*. Keep rules' scope reads *Rules from*. A sell
    chest's role reads *Sell chest* and its action *Sell 14 items*. World folds the icon options. A bookshelf folds
    many titles. Held counts include the plugin's *+N*. A card keeps its top as its content changes. A focused
    segment no longer looks chosen.
  - The Never picker can't save a rule an Always rule overrides (*Daggers · Always kept here*). Save as template
    moved to Templates. Change master reads *Replace Chest as master*. Icon options open as their own pane. Clearing
    a search keeps the container being edited, and a card lifted by a search picker goes back down when it closes.
    Master and Remove count covered routes. Retrieve's search shows *Arrows 240* for ammo, without empty slots or
    repeated dots. Inherited rules leave out the home's own. Fill here hides during a display search. A bookshelf's
    open list reads *4 of 7 titles*, and Esc no longer stops at it when it is hidden.
  - Save as template opens on a home without templates. Icon options hide the tabs and the section rail. The Never
    picker shows a group Always keeps as one row. Keep rules' scope reads *Apply rules from*. Steppers are named
    (*Decrease range*). Where the setup came from is in Templates, and only with a source. A card's place follows
    the screen height. Retrieve opens one group at a time. A one-task card and Restore backup's dates keep a reading
    width. Manage home fits beside Open and Rename on a narrow card.
  - The setup card leads with *Restore last setup* when there is one. The template in use can be reapplied over
    the home's changes. Wears folds while categories are picked. Change master keeps a reading width. Reset asks
    "Current setup backed up first". The set picker keeps Back, search and its switch in a short manager. A double
    click puts a card back both ways, and sizing it keeps its resting place. A set search doesn't repeat the query.
    A keyboard-focused category group shows → (or ←) for opening it.
  - A category search can't uncheck a whole group through a narrower match (*Bows, Crossbows · via Weapons*).
    Unchecking Everything clears its search. Template questions say *Replaces your changes*. The chosen set lists
    first. Every template in Other ways is named. Retrieve's search for a group's name is that group's row. A chip's ×
    is a bigger target. Inherited rules leave out what the home overrides and stay folded under Every home. A click
    on a window's head moves nothing, and moving the manager keeps its height. An open Wears list says *4 of 6
    pieces*.
  - Retrieve's search for "ammo" lists Arrows again, and "All books" or "All items" find those rows. A chosen category
    group opens to *Only* rows that narrow it in one step, and opening a group folds the others. A display without
    categories says *Any weapon*, *Any armor* or *Any book*. Number keys skip a digit used as the Dova Stash hotkey.
    The template question names the template once. Search results line up with the field. An opened Home section
    scrolls into view in a short manager, and the Home sections stay within 40rem. The chosen armor set is underlined.
  - A covered category search leads on: *Only Daggers · replaces Weapons*, or the group's Only rows. Keep-rule
    pickers open one group at a time, and an exact name's status leads. Removing a home's own keep rules is its own
    verb, not the Every home choice. Retrieve's "all b" lists whole groups. A quick second click where Other ways
    was clicked takes nothing. Settings opened on its own is just Settings. The Displays search finds "Weapon Rack 2"
    and says why a display can't fill. Back from the manager lands on Manage home. A menu key bound as the hotkey
    keeps its menu job while a card is open. Reset says what it removes; the sell question reads *Auto-sell after
    6 h*. Everything has no colour dot, and the rail calls it Everything.
  - Covered category matches narrow inside the search (*Only Bows · replaces Weapons*), and a narrowing that would
    clear other saved routes asks first. Holds and Wears open as their own view. The keep scope with a home's own
    rules is one switch, *Also apply every home's rules*, and a hidden Inherited rules fold no longer catches Esc.
    *In use* shows only where there's no Reapply. Settings on its own is headed Settings. Retrieve's "all" lists the
    whole groups. A display auto-fill leaves out says *Home auto-fill off*.
  - Narrowing a category never asks: it replaces the group, and a category saved inside it on its own stays. Keep
    rules are one switch, *Also apply every home's rules*, over the home's own Always, Never and Quotas lines;
    *Remove this home's rules* and the three-way scope are gone.
  - A search matching a chosen group by name ("armor") lists each covered match as its own Only row, not as
    *Includes* on the group's checkbox. A footer verb with a long name wraps instead of running over Manage home. The
    open Retrieve trigger stays frameless under the pointer, and after a click.
  - Leaving a mannequin's set for Outfit or By category asks first, naming the set. Retrieve's "all arrows" finds
    Arrows. A long set name breaks between words on the dressing-mode control. A card title shows the whole name,
    wrapping as it needs, at any width. Accepting a mannequin's category question keeps focus on that category, and a
    key pressed right after clicking a key binding is never missed.
- Category trees (Add category, Retrieve, keep rules) open folded: groups only, each opened by its chevron; a group
  over a chosen category opens on its own and a search shows every match.
- Making a container the master asks only when it would clear its categories or learned items, on one line under
  the role control, which stays in place; becoming a sell chest asks there too.
- A category suggestion is no longer a row on the container card or a line in the manager's list: it is asked
  once, when the container closes.
- Only what does something now shows: Settings leaves out (instead of greying) the QuickLoot options without
  QuickLoot IE, the icon range and size with icons off, the suggestion count with learning off and gear for crafting
  with crafting off; the learn undo window is gone from the page. The Home tab folds Save as template, the backups
  and Reset into one *Save, restore, reset* row, open on its own when the setup file is broken.

- In-game menus on Prisma UI (`docs/PRISMA-UI.md`): the hotkey opens one card for what you look at (a container, the master, a display, a mannequin, a new area), with its state as controls and no explanatory text, and *Home ▸* opens a manager of the whole home. Needs Prisma UI 1.5.1.
- The Prisma manager has every setting: a Settings tab (hotkeys bound by pressing a key or button, sorting, learning, crafting, selling, QuickLoot, world icons, keep rules for every home, log level, reset) and a Home tab (templates, save as template, areas, this home's keep rules, sales, backups, reset). Outside a home the hotkey opens Settings. Windows fade in and out under the Dova Stash logo.
- Prisma windows move and resize: drag a card, the manager or a question by its head, size it by the corner grip; each keeps its place across saves (`SKSE/DovaStash/PrismaLayout.json`), a double click on the head or Settings › Menus › Windows puts them back. Windows rise in, fade out, and switch with a short fade; toasts, questions and pickers ease in and out.
- Prisma reaches the old panel's last features: categories at every depth (OCF's third level), Retrieve by subcategory, a broken setup's restore and reset, the "may not fit" question before a template, sell readouts and a sell chest's own Sell now, the setup's master and area name, save as template with author, version and learned items as bindings, keep quotas by category with typed entries and every home's rules shown, display filters, rescan, fill "as in Settings", the reasons Fill now or Redress can't run, owned or every armor set searched by plugin and piece, key clashes, numpad, arrow, modifier and mouse hotkeys, the crafting hints, diagnostics and the template catalogue.
- `tools/prisma-preview/index.html` runs the page in a browser on mock data, every card state in its fixture bar.
- Test harness: checks `prismaCard` (the card the hotkey opened: kind, ref, fields) and `prismaQuestion`, steps `prismaSend`, `prismaAnswer` and `prismaClose`; a plan's `requires` takes an SKSE DLL (`PrismaUI.dll`); plan 26 (Prisma cards) runs in the profile `Dova Stash AutoTest - prisma` (`tests/ingame/profile/extra-mods-prisma.txt`).

### Changed

- Your filters are kept as long as anything uses them. Taking a filter off a container, a display or a keep rule only takes it off there; deleting it is possible once nothing uses it, in any home or the keep rules for every home. Until then its bin says where it is used (*Used in 3 places: End Table, Bookshelf, Strongbox in Whitepeak*) and offers *Remove from here* for the place you opened it from. Before, deleting a filter left your keep rules, displays and other homes pointing at nothing.
- **Settings › Custom filters** lists every filter you made, with how many places use it; open one to see where (each place in this home is a link to it) and edit it, and delete it once it is unused.
- Your own filters wear a small sliders badge on their icon wherever they appear beside the built-in categories (chips, pickers, keep rules, display choices, search), so you can tell them apart.
- A template never changes your filters: one it carries that has your filter's id but other conditions comes in beside yours under a new name (*Journals (2)*), and the template uses that one.

- Displays you dress by hand are learned: put something on a rack, plaque, case, bookshelf or mannequin yourself (or take it off, or swap it) and Dova Stash keeps it as you left it, saved in your setup. Its card shows *Learned* beside Auto-fill (now off) and lists what you placed, each piece with where it is now: on it, on you, in a container, or missing. *Put back* brings back what is gone from you or the stash (*Put back · 1 of 2 available*); turning Auto-fill on lets Dova Stash fill it again. Deposit and Sort all never count as your hand, and the hotkey undoes a learn for a few seconds. Templates carry what you placed: a template saved from a decorated home puts it all back where you have the items, and a display you learned yourself stays yours.
- Auto-fill displays: one switch per kind, plus **Uniques** (Settings › Sorting, and the same switches in a home's Displays › *Fill*). On, Dova Stash fills those displays; off, you dress them yourself, as each switch now says beside it. Uniques covers the displays made for their own items (masks, claws, Elder Scrolls and the like), in every home; Item plaques and Display cases cover the other plaques and cases. Your old choice carries over: *Uniques only* is Uniques alone, a set of kinds stays that set, with Uniques on when it had both plaques and cases.
- Bookshelves fill: *Fill now* on an empty shelf puts up the books you carry or store even when copies already stand on other shelves, and books with no container in the home no longer stay in your pack. A shelf never shows a title twice, and shows new titles before repeats. Quest books and the last copy a keep or restock rule wants stay where they are.
- Mannequin outfits show their pieces on the card, each with its icon, full name and where it is (on it, on you, in a container, missing), no hovering needed; *Redress* says what it will do (*Redress · 2 of 4 available*) or why it can't. Long outfits fold to one line.
- Displays follow the more specific rule too: when several racks, mannequins or bookshelves could take an item, a display made for it beats a filter's, which beats the narrowest category, then broader ones, then a display for anything; the others fill from what is left.
- The more specific rule always wins. Your own filters (*Journals Only*, *Black Books & Elder Scrolls*) now beat every
  whole category, whatever its priority (Dwemer, Tools, Building materials and Curios used to beat them), and a
  container bound to *Notes & recipes* beats one bound to *Books* or *Everything* for a journal. When the specific
  container can't take an item (not built, not loaded), the next most specific one does. Two filters that both take
  an item no longer depend on the order you made them: the one built on the narrower category, then the one with more
  conditions, wins. Keep rules follow the same rule: *Keep Arrows 10* beats *Never Ammo* for arrows. The filter
  builder's preview says which filter ranks first.
- Gold is never sold: it is not counted or priced in a sell chest, Deposit and Sort all never send it there, and Sort all takes it out of one. A home's containers no longer keep what they came with in the wrong place: when you set up a home (its template, a restored setup, a container's first category, Make sell chest), what the home came with goes into the containers that take it, once ("moved 14 items the home came with into their containers"), and a new sell chest is emptied. Displays, masters, NPC-owned and quest items are left alone. For a home set up before, Sort all does it.
- Your filters work everywhere you choose items: the Keep, Never and Restock pickers (for one home and for every home) and a display's or mannequin's categories list your saved filters with their icons, and their sliders build a new one in place (Back returns to the list; Save adds it). Keep and Restock take a count of a filter as of a category, and templates carry the filters their keep rules use. A display offers only the filters that fit it (a Books filter on a bookshelf, not on a rack). A rule whose filter you deleted stays, marked *(missing filter)*, and does nothing until a filter of that name is back.
- Every filter shows an icon in the pickers and on its chips (what its items wear, else its group's, else the sliders), and a long name in a picker stays on one line, shown whole when you point at it.
- Your setups live outside Data: setups, saved templates (Save as template), filters, saved outfits and the default keep rules are kept in `Documents/My Games/Skyrim Special Edition/SKSE/DovaStash`, so clearing MO2's overwrite folder or reinstalling loses nothing; `DovaStash.ini` stays in Data with a copy there that comes back if it is lost. The first start brings your files over from `Data/SKSE/Plugins/DovaStash` (left as they are) and the old `Backups` folder. Each file keeps its last 5 versions beside it (a session that changed nothing adds none; a reset or deleted home's are deleted after 30 days); restore one from Manage home › Home › Setup file. A home you reset stays reset (no notice, no template enabled by itself), and the setup card still offers *Restore last setup*. To share a template, copy it from `DovaStash/Templates/User` into a mod.
- Saved outfits: a mannequin's *Outfit* opens a list of outfits you saved, for any mannequin in any home. *New outfit* names what it wears ("Dawnguard Heavy") and saves it; pick one and the mannequin changes into it (what it wore goes to your containers). The pencil on a row renames it in place; its bin deletes it after asking (mannequins keep what they wear). Outfits live in `Outfits.json` beside your filters and travel with a template saved from a home whose mannequins wear them.
- Mannequins say when they wear something else: *Custom* after Wears marks one dressed by hand (or changed since), with *Keep outfit* (what it wears becomes its outfit) and *Redress* (its outfit back on). *Remember outfit* is gone: *Keep outfit* replaces it, offered only when what it wears differs from its outfit.
- Mannequin Auto-fill means what it says: off, the mannequin stays as you dressed it, Dress by hand no longer turns Auto-fill on or teaches it an outfit, and *Return to stash* is offered; on, *Return to stash* is greyed with why (the next Deposit would dress it again). Redress and the dressing choices show only while Auto-fill is on.
- The menu comes back where you left it: after Open, Browse, Dress by hand or a crafting station, the hotkey reopens on the same tab, row and card, the verb you used under the cursor, however long you were away, until you are in another home or that thing is no longer set up. Manage home also reopens on the row each tab last showed.
- The game no longer pauses while a Dova Stash menu is open: time runs, as with QuickLoot, while the menu still takes your keys. The menu closes when combat starts, you die or leave the cell, or what it is about unloads. Settings › Menus › *Pause the game* brings the pause back.
- One search bar in the menu: the Containers, Displays and Learned tabs lose their own search fields; the search in the tab row searches the tab you are on (its list narrows, Displays' Kind and Status filters sit in the bar), and the globe in it, or the last suggestion, searches everywhere. Switching tabs keeps the query; Esc clears it, then closes the bar. Open, the bar is part of the tab row instead of a boxed field. The search bar over the game still searches everything.
- Search goes where things are kept: in the search bar over the game, Enter (A, or a click) goes straight to the result's place in the menu (a container's or display's details, a learned item's row in its container's list, a category's chip on the container that takes it, a setting's row), lit until your next key. The chosen row shows Enter and Go to in your UI skin's own button art (SkyUI, Nordic UI, Dragonborn); a display shows its full, partly filled or empty mark, and its line no longer repeats its name. Chords only fire on purpose while you type: holding the hotkey and tapping a key searches or goes, while fast typing ("breakfast") just types.
- Search everything: hold the hotkey and press F (Settings › Hotkey › Search) for a search bar over the game that completes as you type and lists every match by kind (containers, displays, categories with their counts, learned items, keep rules, settings); Enter goes to the one you pick, *Open in Dova Stash* opens the menu with the same search. In the menu, the search icon after Settings (or the same keys) searches every tab at once: suggestions under the field, a count on each tab, and everything that doesn't match greyed out. Outside your homes it searches Settings.
- Notifications carry icons: each line in the corner starts with the icon of what it reports (Deposit's arrow into a box, Sell's septim, a display's rack...), dimmed when there was nothing to do ("Nothing to deposit") and a red warning mark when something failed. Without Prisma UI the HUD lines stay plain text.
- The hotkey's card is as big as what it shows: as wide as its longest line (18 to 34 rem) and as tall as its rows, with tighter margins and no gap above Manage home; it keeps its width while open, so a picker closing doesn't make it jump, and a width you drag it to still wins. The home card always lists Restock (3): with no keep quota marked Restock it is dimmed and opens Manage home at the keep rules, where you set one.
- A container's role is one switch, *Storage*: on, its categories are sorted into it; off, it is left out (what is inside and its categories stay). The master and the sell chest, one of each per home, are verbs on the card instead of choices in a list: *Make master* while the home has no master, *Make sell chest* while it has no sell chest, and *Stop selling* on the sell chest; each asks in place when it has something to say.
- Questions open where you clicked: Remove from setup, Forget, Clear, Make master, Retrieve, Use template, Reset, Restore, Sell and the rest turn their own row into a one- or two-line question ("Remove Notes? Contents stay." · Remove · Cancel) instead of taking over the card or the manager; the rest stays in view, dimmed, nothing moves, and Esc or Cancel puts the row back.
- Rename in place: the Rename button is gone; a pencil after the name (the card's title, the manager's detail, an area) turns the name itself into the field, with ✓, Restore name and ×. F2 renames, Enter saves, Esc cancels, and clicking away saves what you typed.
- Names live in Dova Stash's files, not your save: renaming a container, the master or an area's master, writes the name to the home's setup (`Layouts/<cell>.json`), and the game shows it from there, so loading any save, one from before the rename included, keeps it, and a change of case only ("master" to "Master") now takes. *Save as template* carries the names, and a template's names apply with it; a name you gave wins over the template's. Names an older save carries are taken into the setup the first time you enter the home.
- Card verbs one per line: a card with two verbs or more (a container set Off: Open, Remove from setup; the sell chest; a mannequin; the manager's panes) lists them one under another like the master's, in key order, the one that loses something last, with Manage home under them; turning Storage off no longer widens the card.
- Restock with nothing to restock says so on the home card ("No restock targets · 3 to set up", with its own key) and its key, or the Restock quick key, takes you to the keep rules' Restock section, ready to add one.
- Remove from setup can empty the container first: its question shows how many items are inside and offers *Empty to master*, which moves them to the master and then removes the container ("Sent 37 items to Chest"). Anything that can't move stays where it was, and the container stays set up if nothing moved.
- Clear categories is an eraser after the category +, shown once a container has two or more, instead of a button in the foot.
- Menus: controls are as wide as their words. A mannequin's dressing is a dropdown instead of switches stretched across the card or pane, dropdown choices are a full row tall, and a Manage home pane's contents stop at the same width as Home and Settings however wide you drag the window.
- Menus go up to the screen's edges: a window dragged to a side or the bottom goes all the way, as it already did at the top (it stopped 8 px short), and Manage home can be sized to the whole screen.
- Windows size from any edge: Manage home from each side and corner, a card or a question from its left and right sides, with the matching cursor; the side you hold moves and the other stays. Clicks near an edge still reach the row, tab or scrollbar there. Notifications move out of a window's way, to the first free corner of the screen, and stay put while shown.
- Menus polish: a category picker's Done sits in its search field (a display's at the end of its list) instead of a lone check on a line of its own; Storage on a new container shows Cancel until a category is picked; the filter builder's +, All / Any and pin line up with the rows; key fields in Settings › Hotkey line up in one column, Log is a dropdown, the pane no longer repeats the section's name as a heading, and the template catalogue's Show filter is a row like Materials; a learned item's "Not set up" stays on its container's line; a bookshelf's titles stay folded while its picker is open; Make master and the template form's Cancel get their icons; tooltips wait for the mouse to move after a click.
- Category pickers apply on ✓: ticking and unticking categories (a container's, a display's, a mannequin's) only marks them until you press the check (now Apply, lit), which saves the whole change at once; Esc, Discard changes (×) or closing the card leaves the categories as they were. Ctrl+Enter applies from anywhere in the picker. Storage on a new container is set up by Apply, not by the first tick.
- Menus: every button is the size of a list row, with no frame or fill, so cards and prompts take less room. The home card's verbs are one even list (no more two big tiles), and questions put their answers in one line under the question.
- The hotkey's card is narrower (about a fifth), now that its buttons are rows; the mannequin card too. A width you set by dragging the card's corner stays.
- Menus: Forget has its own icon (the outfit bookmark struck through) instead of sharing Remove from setup's minus, and Clear all (declined suggestions) takes Clear categories' eraser; a sell chest's row in Manage home shows its icon without the word "Sell"; a display's card starts with focus on its Auto-fill switch instead of Manage home.
- Keep rules are one list with amounts: "Keep: Gold, Lockpick, 10 Arrows". Click a chip's name to type how many (↑ ↓ step it, empty keeps all); its × removes it. Quotas are gone from the menu: a quota you had becomes a keep with its number, or a restock target if it had Restock on. Your files are converted the first time they are saved, and older files keep working.
- Restock has its own row under the keep rules: "Restock: 50 Arrows, 10 Health potions". Restock (the home card, its key, after a Deposit, on leaving, marked doors) tops you up to these, and Deposit leaves at least that many on you without a keep rule of their own. *Restock after Deposit* and *Restock on leaving* moved from Settings › Sorting to Settings › Keep rules; marked doors moved into the home's Keep rules too.
- Fixed: editing a quota in Manage home could end with the home's keep rules wiped ("keep rules reset to the defaults"). A save that would remove every rule is now refused unless you removed the last one yourself, and the amount saves once when you leave it, not on every step.
- Restock on leaving: walking out of a home tops you up to its restock targets, from that home's containers. Settings › Keep on player & restock › *Restock on leaving* (on).
- Keep rules is now *Keep on player & restock*, in Manage home's Home tab and in Settings: it holds the restock targets and the Restock switches too.
- Doors: press the hotkey at a door of your home and set *Restock* to **When used**: taking that door restocks you before it moves you, wherever it leads and even with *Restock on leaving* off (the automatic rule skips a door into the home's own grounds before they have loaded, and doors between parts of a home). **Never** skips a door; **Automatic** is the default. Marked doors are listed under Manage home › Home › Doors and saved in the setup (`"doors"`); templates can carry them.
- The activate prompt: Settings › World › *Categories in the prompt* turns off the "(Weapons, Armor)" after a container's name. With Oblivion Interaction Icons, its own icons around the name stay as it draws them, and the categories stay plain text on the name's line.
- Sorting and filling displays are silent: no pick-up or put-down sounds, no mannequin equip sounds and no "added/removed" lines for what Dova Stash moves; its one summary line stays.
- Weapon racks, shield plaques and display cases: a weapon going up no longer drops in front of you first; it appears straight on its rack, and can't be grabbed on the way.
- Menus: everything fades in and out, in under a third of a second: the card and manager closing, tabs and rows, lists, tips, pickers, folds and questions.
- Display cards: a display holding one item lists it as a row with its icon, like two or more, instead of a plain name.
- Manager: reopening it on a tab puts the keyboard highlight on that tab's selected row (or the tab itself), no longer on Containers.
- Filters: *Advanced* (the sliders) in a container's category search builds a category of your own, such as "Journals": Type is Book and Name contains journal, diary (any case). Rows of field, operator and value, All or Any, and a live count of what it takes in this home.
- A filter shows under its group in every home's picker (Books › Journals) and as a chip; click the chip to change or delete it. It beats the shipped category the item also has, and beats learned items only with its pin (*Beats learned*) on.
- Filters are saved in `SKSE/Plugins/DovaStash/Filters.json` (under MO2: Overwrite) with a copy in the Backups folder, and travel with a template saved from a home that uses them.
- The Object Categorization Framework categories ship in the main install (they were a separate download): with OCF installed, 79 finer categories appear by themselves (spell tomes by school, Recipes & formulas, Journals & diaries, Notes & letters, Deeds & documents, Maps, Songs & poems, Black Books & Elder Scrolls, katanas, rapiers, cloaks, soul gem fragments, paintings and more); without it they are left out entirely, with no empty categories and nothing in the pickers. Kome's Inventory Tweaks alone brings Journals & diaries and Notes & letters.
- Filters start from a category: *Category is / is not* is the builder's first field (one or several, a group takes everything under it), and *Type* is now *Record type*, last. A filter opened from the picker starts with what you ticked there, then a Name row to type in, and the count already shows what it takes; saving it binds the filter in place of those ticks.
- A Save that can't run says why: its tooltip names what is missing, and pressing it jumps to that field and marks it with a short line ("Name the filter first", "A filter named Journals already exists", "Add a condition") until it is fixed. Save as template does the same.
- Back between sub-menus: a view that replaces the one before it has *Back* (the arrow and the word, at the right end of its head line, its tooltip saying where it goes), and Back, Esc and gamepad B bring that view back as you left it. The filter builder gets one in place of the lit sliders: back to the category picker with your ticks, open groups and scroll kept, and the filter you were writing is still there when you press Advanced again. A picker's own way out before anything is chosen is now *Cancel* (×), not Back.
- Settings › Templates: *This Home <name>* lists the templates this home offers, with which is in use or hidden, and *Save as template for <name>* opens its form right under the row (it used to jump to Manage home's Home tab, and backing out left you there); Cancel, Esc or a finished save fold it back in place. The *Catalogue* is folded by default with its count, and remembers being open. In Home › Templates the form opens under the list too, and Setup file's backup dates unfold under Restore backup instead of taking the pane.
- A filter's count ("12 items") opens a short list of what Sort all and Deposit would bring to this container with the filter: each item's icon, name, count and where it is now ("from Chest", "from you"); items that stay because a learned or hand-set place beats the filter are dimmed, with the reason on hover. Nothing moves.
- A filter wears the icon most of its items show in your inventory (your I4 rules), on the chips, in the pickers, the menu's rail, QuickLoot and the container icons; with no clear majority it keeps its group's.
- A filter's container icon is right as soon as you walk into the home, not only once the menu has opened.
- Keep rules naming one item show that item's own icon (Gold's septim, the lockpick, the torch) in the chips and in search instead of a broad category's, and what a display holds shows its icon with your I4 rules applied.
- Mark in the world floats the display's own icon over it (weapon rack, mannequin, plaque, display case, bookshelf), white with a dark edge so it reads on any wall, and the Mark switch shows that icon.
- Category chips get a pencil on hover: a filter's opens the builder, any other opens the picker at that category.
- Templates: in Severin Manor (1.0.5), Tundra Homestead (1.1.2) and Pinegrove Lodge (1.0.3) the master is now the chest nearest the entrance, where you drop everything on coming home: Severin Manor's guest room chest, Tundra Homestead's small chest by the door, Pinegrove Lodge's chest by the door. In Severin Manor and Tundra Homestead the old master chest takes over what the new one held (keys and clutter; ores, ingots, hides and pelts). A home you already set up keeps its layout until you apply the newer template.
- The page and the readme say to make the chest nearest the door the master of a home without a template (they said a large chest).
- Quick keys: in a home you set up, hold the Dova Stash hotkey (K) and press 1 to Deposit, 2 to Sort all, 3 to open the master, 4 to Restock or 5 to Sell, without opening a menu (the home's card shows the same numbers); a tap of K still opens the menu, when you let go. *Modifier same as hotkey* is on by default and follows the hotkey; turn it off under Settings › Hotkey to hold another key (Shift, Ctrl...). Every key can be changed or turned off there; while the modifier is held in your home, those keys do nothing else (K+1 does not also use favorite 1). Outside your homes the keys work as usual.
- Sell asks with three choices: Sell, Look inside (opens the sell chest; close it and the question comes back with the new total) and Cancel. Settings › Selling › *Ask before selling* turns the question off; the last sale can still be bought back.
- Displays: choose which kinds of display get filled, one switch each: weapon racks, mannequins, item plaques, display cases and bookshelves (all of them, any mix, or none). Settings › Sorting sets the default; a home can choose its own under Displays › *Displays to fill*. An older *Uniques only* or *Off* carries over.
- Displays: **Uniques** (Settings › Sorting › *Auto-fill displays*, or a home's *Fill*) fills every display made for its own items, in any home and whether you set it up or not: item plaques (masks, claws, Elder Scrolls, Creation Club plaques) and display cases that show certain items, each with its item from you or the stash; the racks, mannequins and bookshelves go by their own switches. A display is one of these when its own script names the items it expects, read by form from the reference (any mod's items, form lists and arrays, never by script or property name); the Displays tab's *Uniques* filter uses the same rule. One you turn off on its card stays off, one already holding its item is left alone, and nothing is added to your setup. An older *Uniques only* (`iFillDisplays = 1`, a setup's `"UniquesOnly"`) now means this switch alone.
- Displays tab: *Displays to fill* is one small dropdown over the list, showing the kinds it fills as icons; its checklist (Use the default, one box per kind, Use n more) opens over the list instead of pushing it down.
- Displays tab, cleaner: *Displays to fill* sits at the top of the list beside a refresh button (*Look for displays again*, which replaces the menu's *Look again*) and reads short, "Fill  All" or the switches' icons, instead of a cramped bar across the window; its list's rows line up on one icon column and ticked boxes show a tick. Each display's mark now tells its state by shape: full (solid), partly filled (half), empty (a dot), not used (a bare ring), off (struck through) or can't fill (an exclamation mark), with the numbers in its tooltip ("Used · 2 of 3 filled"); the Status filter lists the same marks. Tooltips stay inside their window and on screen, and the long ones are one line now.
- *Displays to fill* no longer shows a sideways scrollbar under its list (Nordic UI's font ran its widest row past the edge): the row reads *Use the default*, its tooltip names Settings › Sorting, and no dropdown list scrolls sideways any more; a row too long for its list ends in "...".
- Default keep rules are gold, lockpicks and torches. Equipped, favorited and quest items were listed too, but they are always kept anyway, so removing them changed nothing; the *Add rule* picker that only offered those three is gone. A `Settings.json` or setup that lists them still loads.
- Keep rules say how the two lists work together: a home's own rules come first, then the defaults unless the home unticks *Also apply the default keep rules*. A home without rules of its own says only the defaults apply.
- Manager: the master and sell chest rows no longer say "Master" and "Sell" beside their icon; hover the icon for its name.
- Icons follow the icon set picked in SkyUI's own settings in game (MCM, or a mod that sets it, such as MCM Helper's SkyUI settings), not only the one in SkyUI's config file: read when a game loads, when the Journal Menu closes and when the inventory opens, everywhere icons show.
- The hotkey's home card no longer has Retrieve; it stays on the master's card in Manage home › Containers.
- Shield plaques (a shield between two weapon racks) are one display, not three: one row in the Displays tab with everything they hold, one card with one Auto-fill and one set of categories, and Fill now fills every slot. Each slot still takes only what it can hold. Layouts and templates that list the slots one by one keep working.
- Menus can be dragged right up to the top of the screen; there was a small gap above them that they couldn't go past.
- Menu size: 100 % is now SkyUI's size (what 80 % was). Your size carries over: the setting shows 1.25 times the old number, and the menus look the same.
- *Add category*, *Add keep rule* and *Add restock target* are a + after the chips (hover it for its name); while the list is open it is a check (Done), or a cross (Back) before anything is picked.
- Menus: every button that does something has its own icon beside its name (Deposit, Sort all, Restock, Open, Rename, Sell, Retrieve, Fill now, Dress by hand, Cancel and the rest), in your UI skin's colours.
- Questions (Turn off, Remove from setup, Clear categories, Forget, Reset, Sell...) show inside the card or Manage home pane you are in, no longer as a separate window. A question asked with no menu open, such as a quick-key Sell, still gets its own small window.
- Manage home: hovering a tab says what it holds instead of its key; the underlined letter still shows the key.
- Typing in a Dova Stash menu (the search bar, the manager's search, a name) no longer opens other mods' menus or fires their hotkeys: while a Dova Stash menu is open, the keys you press are its alone, with or without Typing Mode. A word typed on after the text box lost the cursor no longer switches tabs or runs a verb; it goes on into the box.
- Typing Mode: while it is on (its key, or another mod's text box it watches), Dova Stash's hotkey and quick keys wait like the other mods' hotkeys. Add **DovaStash_Typing** to its menu list (its SKSE Menu Framework page) and it also holds the other mods' hotkeys while you type in a Dova Stash field, and only then. Without Typing Mode nothing changes.
- Quick keys stay where you put them: Deposit 1, Sort all 2, Restock 3, Open master 4, Sell 5 (with the Dova Stash key) unless you change them yourself. Binding a key another verb or the modifier already has is refused, and Settings › Hotkey says so under the row (*1 is Deposit's key*); both keep their keys. Before, the key moved and the verb that had it was left with none, which could leave Deposit or Sell unbound. Only a row's *Off* unbinds a key, and *Default keys · Put back* restores them all.
- Settings › Hotkey: binding a key by pressing it works in game: while a binding waits, Dova Stash reads the next key, mouse button or controller button itself, Typing Mode or not. Esc still cancels.
- Icons over containers and in QuickLoot keep their colours: an icon could turn a flat grey (its shape right, its colours gone) after the same spot had shown a coloured icon, such as a filter wearing an I4 icon pack's tinted note. Each icon is now drawn in its own colours, or the colour its icon pack gives it, every time. Icons further away still fade a little, as before.

## [1.0.0] - 2026-12-01

Tagged, not published.

### Added

- Restock: tick *Restock* on a keep quota ("10 health potions", "50 steel arrows", "5 lockpicks") and every Deposit tops you back up to that number from the home's containers, the most valuable copies first, never more. *Restock* is also in the hotkey menu and the panel on its own. HUD: "Dova Stash: deposited 12 items into 3 containers, restocked 10". Setting: "Restock after Deposit" (on).
- Homes with their own sorting system are left alone, so the two never move the same items: Clockwork, Legacy of the Dragonborn, Mirele Bismath Reborn, LUFTSHIP K747, Skyfall Estate, Riverside Lodge, The Hoarder's Chest - Rebuilt, The Dovah Den, the five city homes with Player houses overhaul, and Tundra Homestead with Tundra Homestead - LotD Storage. With Carpenter Storage Chests for Hearthfire only its building-supply chests are left out.
- Homes another mod rebuilt: the Breezehome template steps aside for Wynter's Breezehome Redux, the city homes' for Player houses overhaul. For other mods a template is set up on its own only when most of what it names is still there; otherwise the HUD says "Breezehome setup may not fit (press K)" and the hotkey menu still offers it.
- A display's Categories only offer what it can hold: a weapon rack the weapon categories, a mannequin armor, a bookshelf books; never soul gems, potions or misc items. A category that can't go on a display puts nothing on it (the log says so once).
- Sell chest: press the hotkey at a container and choose "Make sell chest..." to turn your junk into gold (Clutter goes there to start with). Nothing is sold until you choose "Sell now (862 gold)..." and confirm the total, at a merchant's price; stolen, improved (tempered, enchanted by you, renamed), quest, worn or favorited items, soul gems you filled yourself, potions you made and what your keep rules keep never sell. "Buy back" returns your last sale of the session. Settings: "Price" (100%) and "Sell by itself after" (off).
- Displays: look at a weapon rack, mannequin or item plaque (dragon priest masks, claws, Elder Scrolls...) and press the hotkey to use it and pick its Categories. Deposit and Sort all then keep it filled as if placed by hand: racks get your best weapons, mannequins a matching armor set, a plaque its own item, the Creation Club homes' plaques included. Only what you stored goes on a display, never what a container held before you used it (a mod home's pre-filled chest, an alchemy sack's salt). Nothing is taken off a display; a full plaque's menu has "Take down", which hands its item back. Setting: "Put gear on the home's displays".
- Bookshelves are displays: Deposit puts your books on one, as many as it holds and never more: skill books first, then spell tomes, then the most valuable, one copy of each title; never an Elder Scroll, notes only when you pick them. A book that drops off a shelf whose marker lies outside it (Niflholm) goes back to its container, and that shelf is left alone for the session; a book missing from a shelf is looked for in the home's containers and moved back, and only one found nowhere is replaced by a new copy.
- Materials at the workbench: at a forge, smelter, tanning rack, cooking pot, alchemy lab or modded station in a home you set up, you craft from what the home's containers hold (`Iron Ingot (12/1)`); each craft takes only what you lack, and nothing moves when you sit down. Enchanters bring your filled soul gems. Tempered, enchanted, favorited and quest items are never used. Setting: "Materials at the workbench": Auto, Off, Move or Craft from storage; Auto steps aside for another crafting-from-storage mod and says why (on VR it means Move).
- Mannequins wear your most complete matching armor set, modded armor included. To pick one, press the hotkey at a mannequin: "Armor set... (Auto)" lists the sets you have ("Ebony (3/4)"); the panel's Armor set searches every set in your load order.
- SKSE Menu Framework "Displays" page: every rack, mannequin, plaque and display case of the home, with what it takes and holds. Filter, search and sort; Use, Categories, Armor set, Fill now, or "Use all 12 racks..." in one go.
- Homes that span several cells: walk out of the home into the next area (cellar, grounds) and press the hotkey: "Add this area to Lakeview Manor", with a name if you like. The forge outside then crafts from what is stored inside, and Deposit, Sort all and Retrieve use the containers of every area the game keeps loaded; displays are filled in the area you are in.
- One template per multi-cell home: Lakeview Manor, Windstad Manor, Heljarchen Hall, Tundra Homestead and Myrwatch cover the whole home, cellar, gallery and grounds included; the separate cellar and gallery templates are gone, and a cellar set up by its old template joins the home when you apply the new one. In a cellar or gallery of a home with no setup yet, the first visit says "Dova Stash: part of Lakeview Manor; set it up in its main room", and the hotkey offers Use template "Lakeview Manor", which sets up the whole home from there.
- Area masters: an area can have its own master (the Tundra Homestead cellar, the Myrwatch gallery). There Deposit and Sort all put what has no container in reach into it, and the hotkey at it opens the home's menu. A template that makes a container an area master forgets its categories and learned items, as "Make master of Cellar..." does.
- Remove: the container menu (and the panel) takes a container out of the setup, forgetting its categories and learned items; what's inside stays.
- A container with learned items only names their categories: "End Table (Books, learned)", and "Books (1 learned)" in the picker and the panel.
- Save as template...: the hotkey menu saves this home's setup as a template under a name you type, with your character as author and your learned items ("incl. 12 learned items"). It is offered at once, so after Reset home, Use template brings the setup back.
- Setups are backed up outside the Data folder (`Documents/My Games/Skyrim Special Edition/SKSE/DovaStash/Backups`, copies from your last 5 sessions), so cleaning MO2's overwrite folder no longer loses them.
- Restore your last setup: entering a home whose setup file is gone shows "Dova Stash: a saved setup for Whitepeak Tower can be restored (press K)", and the setup menu offers "Restore your last setup (2026-10-12 14:03)" first. The panel lists every saved copy (Actions > Saved setups).
- Learning: the HUD line for a learn offers an undo ("Iron Sword now goes to End Table. K: undo"; setting "Undo time for a learn"). After three learned items of one category go to one container, Dova Stash asks once: "Send all Books to End Table?" (setting "Suggest a category after"). Enchanted variants count as the item they are made from. The panel's Learned tab forgets entries that do nothing any more in one go.
- Switch templates in the SKSE Menu Framework: This home > Template lists "Templates" (the tooltip says which home), the one in use marked. Use switches in one click, and asks first when it would replace changes of your own (they are backed up). Learned items, keep rules and ignored containers stay. "All templates" lists every template with its status.
- Remove a template from a home: "Remove..." on its row stops it being offered there; "Add back" undoes it.
- The panel works as an in-game editor: This home > Containers marks the container you look at "(looking at it)" after its status ("managed (looking at it)") and scrolls to it.
- Settings: Reset settings to defaults... puts every option back (your hotkeys and default keep rules stay).
- Templates for the Arch-Mage's Quarters and Dead Man's Dread, so every vanilla and Creation Club home has one.
- Templates for 13 mod homes, offered only when the home's mod is loaded: Pinegrove Lodge, Bal Ruhn, Wuth Rein, Ebongrove, Hydda, Black Fur Refuge, Sicarius' Refuge, Niflholm, Tel Jerdein, Antennaria, Winter Cove and Unique Vampire Dens (Lost Hall, Secret Cellar). 32 template files in all, one per home.
- Most shipped templates also fill the home's racks, mannequins and bookshelves (each mannequin on Auto); turn on any others with K. Item plaques and display cases are left to you. A template can name items and armor sets from other mods: without the mod they are skipped with one log line and the rest works.

### Fixed

- Salt in a vanilla alchemy sack or bread in a food barrel no longer stops that item moving for the rest of the session.
- Homes from plugins with non-English names (`Château.esp`) keep their setup after a reload (nothing was lost before; the setup just did nothing).
- Loading another save mid-session: nothing you started in the old save (a deposit, a fill, the undo window) carries over into the new one. Learned destinations not yet written are saved first.
- A hotkey list could stay open but invisible (input locked until Esc) when an entry that keeps the list open was chosen within the first half second, while the list was still being centered.
- Pressing the hotkey again while a list is opening no longer opens a message box on top of it.
- A container or item name ending in `;` dropped its row from the hotkey lists.
- Hotkey lists longer than 128 entries (a container with 130 learned items) are paged with More... instead of cut off.
- Hand-edited setups and templates: a container listed twice uses the first entry only, and a mistyped field is kept as written instead of being reset.
- Taking a just-deposited item back out through QuickLoot IE's loot menu no longer marks it as "comes back when stored" (an item that would never be moved again that session): only a script handing it back counts, as with the normal container menu.
- The panel's Template tab starts from the current home's name after you move to another home, instead of the first home's.
- Arrows or bolts picked up after equipping that type stay on you with the rest of the quiver when you Deposit. Before, Deposit took them out of the equipped stack, and from then on left the spare copies of every worn item on you for the rest of the session (nothing was lost). If the game ever takes a special copy for a plain one again, only that item stays put for the session.
- Spare copies of worn gear are deposited now. Before, a second Iron Shield stayed on you while you wore one. Each such move checks that the worn, tempered or enchanted copy stayed behind.
- Shelves, racks and cupboards that open a hidden chest (an activator linked to it, like Whitepeak Tower's Food shelf or a vanilla bookshelf) can be set up with the hotkey now. They show the chest's categories in the prompt and as floating icons.
- Items that a script hands straight back when stored, such as the Curators Storage Token, stay on you after the first try instead of coming back (and opening their prompt) on every Deposit.
- The hotkey lists and the rename box appear already in the middle of the screen, instead of showing at the skin's position and then jumping there.
- Browse and "Open <container>" right after a container menu closed opened nothing. Browse now waits up to 3 s for the closed menu to settle, opens the container, and if nothing opens in 3 s tries again the console's way; only 8 s later does the HUD say "Dova Stash: Chest did not open".
- The hotkey list's first entry no longer runs past the edge of the list with three long category names: it shows as many names as fit and counts the rest ("Categories... (Ingredients, Potions +1)"). The same for a display's Categories... entry.
- Worn and favorited items always stay with you, even with a keep block that drops the defaults.
- Use template from a stale entry, when the home has no template any more, says "Dova Stash: no template for this home".
- A wrong form reference in a template, category file, keep entry or declined key now says why (expected Plugin.esm|0x00ABCDEF, not a plugin file name, or drop the load-order byte).
- Deposit says how many items stay with you because their area is not loaded ("(3 items left: master not here)", or "(3 items left: visit Cellar first)" when their container stands in an area not visited this session). When none moved it says "nothing deposited (3 items left: master not here)" (or "no container here takes them") instead of "nothing to deposit".
- A hotkey list that never comes up (UIExtensions not loading, another menu in the way) now says "Dova Stash: the list menu did not open (see DovaStash.log)" instead of nothing.
- A setting that cannot be saved says so in red on the Settings page ("Settings not saved (see DovaStash.log)").
- The "E is also Activate." warning under a hotkey also shows after a restart.
- Owners are shown by name, never by form ID ("not a player home (owned by WLightHouseFaction)", else "a faction").
- A typo in a keep rule ("restok"), Settings.json's default keep rules included, a category's match field or an enum value is reported with the one it may be ("did you mean"); a wrong category value (`"weaponTypes": "Sword"`) lists the valid ones.
- Home backups retry when a sync client such as OneDrive holds the file.
- A keep rule that fails to parse is saved back in its place, so first-match order holds.

### Changed

- The hotkey is set by pressing it: on the Settings page, click the keyboard or gamepad hotkey and press the key, mouse button or controller button you want; it is saved at once. Clear turns the gamepad hotkey off. Esc closes the window without changing anything; the Menu Framework's own key (F1, LB) can be bound too. A key that is also a game control or the Menu Framework's own key gets a warning ("E is also Activate.").
- The SKSE Menu Framework panel has four pages, This home (with templates), Displays (with armor sets), Settings and About (with diagnostics), and they read and behave the same everywhere: one dimmed intro line per page, tooltips that say what a control does (also on grayed-out ones, every button that asks first and every status cell), "..." on every button that asks first, small buttons on list rows, empty states in the same dimmed style, and the actions that reset or remove things at the bottom; Sell now, Buy back and Make sell chest... ask first like every other such button. Settings are grouped into Hotkey, Menus, Sorting, Learning, Crafting, Templates, Sell chest, QuickLoot IE, In the world and Log, with shorter labels; the global keep rules are called "Default keep rules" everywhere.
- The panel's Template tab button is now "Save" (was "Export"), under a "Save as template" heading.
- Homes with a template are set up as soon as you walk in: "Set up homes from a template on first visit" (`bAutoEnableTemplates`) is now on by default. Turn it off to get the "setup available" notice instead. An INI you already have keeps its value.
- The hotkey at a bookshelf opens its display menu instead of the container menu; one your setup already stores items in keeps its container menu.
- Plainer words in the game: the HUD, menus and panel say "setup" instead of "layout" ("Breezehome is set up", "Custom setup (not from a template)", "this home's setup file is broken"). File names and the template format are unchanged (`Layouts/`, `dovastash-layout-1`).
- The panel's Template tab saves the same way as the hotkey: the template is offered right away (no restart), the author defaults to your character and the version is automatic, and overwriting backs up the old file.
- Your own saved templates come first for their home (ahead of shipped ones of the same priority), so the hotkey and the first-visit notice offer them.
- The hotkey menu says Re-apply template only for the template the home's setup came from; another template reads Use template.
- Floating icons show a container's full category row, like QuickLoot's bottom-right row: up to five icons, then "+N".
- Every hotkey list starts with a header naming the menu ("-- Whitepeak Tower --", "-- Chest: Categories --"), with the Dova Stash logo above it in your list skin's text color. Choosing the header does nothing.
- Hotkey lists show category icons from your own SkyUI icons: the category picker, the display picker, Retrieve, Browse containers (each container's icon) and a container's Categories... entry.
- Ticking a category in the hotkey lists updates the list in place, keeping your place in it, instead of closing and reopening the menu.
- A shorter hotkey menu for the home: Deposit, Restock, Sort all, Retrieve..., Advanced..., then the sell entries and Rename. Advanced... holds Browse containers..., Use / Re-apply template, Save as template..., Reset home... and Open panel... (the SKSE Menu Framework panel). Message boxes show 5 entries a page with More..., Back and Cancel (a lone 6th entry stays on the last page). Message boxes also offer Rename and Restore original name when UIExtensions is installed (it supplies the text box).
- Browse containers... in message boxes, in a big home (over 3 pages): the masters, then one line per area, or per category ("Weapons (4)..."), each opening its containers.
- Retrieve... > Everything asks first above 50 items: "Retrieve 120 items? You may be over-encumbered. Deposit puts them back." No goes back to Retrieve....
- In the hotkey menus, Clear categories... and Make master... ask first too, with the panel's questions (each ends "No items are moved."), and No on any question (Sell now's and Buy back's included) goes back to the menu it came from; cancelling the Save as template name goes back to Advanced.... Message boxes name their menu ("Dova Stash: set up Breezehome?", "Dova Stash: Chest: Categories").
- Use template asks first only when it would replace changes of your own, or when the template may not fit (the entry then ends "(may not fit)"). The question is the same in the hotkey menus and the panel.
- The setup prompt and a container's list end with Open panel... (with the SKSE Menu Framework) instead of an Advanced... that did nothing.
- Shorter notices: with "Set up homes from a template on first visit" on, entering a home says what to do, "Breezehome is set up (press K)" (it used to say only that the setup was enabled), and Use template and Re-apply word it the same way ("Lakeview Manor is set up (3 containers unavailable for now)"); "setup available (press K)", "setup may not fit (press K)"; a learn reads "Iron Sword now goes to End Table. K: undo"; every hint at the log reads "(see DovaStash.log)". Refusals are short too ("can't use Barrel (respawns, items would be lost)", "owned by X", "only reachable in X"); the log gives the long form. HUD notices and the Add / Remove area entries name the home by its setup's name, else the cell's ("Tel Jerdein reset (setup backed up)"); menu titles keep the cell's name.
- The panel's status line is at the top of the page and belongs to the page whose action posted it (This home, Displays or Settings) and the home it was set in; it is red only when the action failed, and stays in view while the page scrolls (on Settings too).
- Keep rules have Add rule, Add category and Add item pickers (Add item with a search box); text that is not a keep selector is not added. They show item names instead of form refs, and the third list is now "Quotas".
- Panel: the Displays page marks and selects the display you look at; the "Templates" header is shorter; Save as template asks Yes / No before replacing a template. The Displays page's Armor set shows only for a mannequin in use. The armor set pickers list at most 100 sets (message boxes 15 entries: Auto, the current set, the complete sets, then the most complete others) and say where the rest are ("More sets: Dova Stash > Displays", or how many without the panel). Categories read by name (All Weapons, Potions) with the id in the tooltip; the header names the template (Breezehome v1.0.2), and cell, container and display form references are tooltips.
- Hearthfire homes use the furniture of whichever wing you build.
- Breezehome and Vlindrel Hall: the child's bedroom takes the alchemy items when it replaces the alchemy corner.
- The Arch-Mage's Quarters uses every safe container.
- Myrwatch: the gallery's armory cupboard takes all weapons.
- A Welkynd Stone is a curio (new category Curios), not a potion Restock hands out. Curios go with the gems. Torches and modded lanterns have their own category, Torches (the default keep rules still keep your torches); the second "Books" category is now "Other books".
- The Displays page says "No display matches." when its filters match nothing, and the set picker "No set matches.".
- The learned-items menu's first entry reads "Forget 1 learned item..." when there is one ("Forget all 3 learned items..." otherwise), in both hotkey UIs.
- Wuth Rein: its scripted bookshelves are no longer displays (a book put on one could vanish); books go to the chest by the shelves.
- Sicarius' Refuge: the mannequins `0x0016CC2D` and `0x0016CC2E`, which the mod keeps disabled, are no longer listed; "Armour storage" is now "Armor storage".
- Antennaria, Tel Jerdein, Lost Hall and Secret Cellar bind more of their furniture (Antennaria 16 containers, Tel Jerdein 15, Lost Hall 8, Secret Cellar 8); Lost Hall and Secret Cellar say in their note what still goes to the master.
- Clearer template labels: Antennaria ("Jewelry chest", the respawning pack is "Large sack"), Tel Jerdein's root cellar shelves, Tundra Homestead's cellar bookcases and Niflholm's ignored containers named by landmarks (no clutter on the cellar's jewelry bookcase), "Armor" spelling in Pinegrove Lodge and Ebongrove.
- Winter Cove binds every category (ammo, soul gems, gems, tools, Dwemer parts, animal parts, clutter) and uses the main hall's soul gem container, wardrobe and end table while you are there.
- Goldenhills, Honeyside and Myrwatch (tower and gallery) explain in a note why some categories go to the master.
- Tel Jerdein, Niflholm and Winter Cove: each area has its own master, so a Deposit there leaves nothing with you; Winter Cove's master is now a main hall chest.
- Dropping an item in an area's master (the Tundra Homestead cellar chest, the Myrwatch gallery's) no longer teaches that chest: like the master, it passes items on when closed. An area master marked as a sell chest is never sold from, and switching templates keeps your items bound to it; Sort all leaves homeless items in an area master, as Deposit does.
- A container in an extra area offers "Make master of Cellar..." in its menu and panel row instead of "Make master...": that container becomes the area's master and the home's master stays. It names the container's area, not the one you stand in (Heljarchen Hall's Grounds chest seen from the Smelter yard: "Make master of Grounds..."). Browse containers lists each area master right after the master ("Chest - Cellar master (4 items)").
- Labels: Lakeview Manor, Windstad Manor and Heljarchen Hall (Storage room chests numbered from the first, "Grounds chest", the second back-room display wardrobe is "Main hall display wardrobe (back room, 2)"), Hendraheim ("Wardrobe"), Severin Manor ("Armory large sack"). The Hearthfire templates' note says that cellar leftovers go to the cellar's chest, and that among containers sharing a category the first one built, in list order, takes it.
- Updating no longer resets your settings. The zip ships `SKSE/Plugins/DovaStash.ini.default`, and Dova Stash creates `DovaStash.ini` from it on the first start (under MO2 it lands in overwrite). Coming from 0.2.4 or earlier: that version kept `DovaStash.ini` in the mod folder, so if your mod manager replaces the folder your settings go back to the defaults once (set the hotkey again). From now on, updates keep them.
- Unbuilt furniture is listed once when a template is used, no longer as a warning on every Deposit, and unbuilt Hearthfire furniture reads "not built yet", not "disabled".
- New panel tooltips (the Everything pattern `*`, a template's "in use", Keep's "use the global setting", Save's Name, Author and Version, a display not built yet); a learned row's button reads Forget; the Icon size reads in px ("32 px").

### Template authors

- Templates can now name a home's displays, extra areas, sell chest and Restock quotas, and step aside for mods that rebuild the home; a file in `SelfSorting/` adds a home to those left alone (details in `tools/README.md` and the templates article).
- Saved templates list the plugins of the displays they use in `requires`, so they pass the template check (not the plugins of display items or mannequin sets: those are optional).
- `esm_dump.py check` accepts `//` and `/* */` comments in templates, as the game does.
- Labels in one form: containers and displays are named after where they stand ("Bookshelf (by the master chest, 2)"), never after themselves, with repeats spread over nearby landmarks; what a container holds comes before its kind, never in the parentheses. Shipped labels follow it (Lost Hall "Food barrel", Severin Manor "Alchemy lab potions sack", Tundra Homestead "Alchemy corner ingredients cupboard"); the Myrwatch gallery's containers start with "Gallery".
- `esm_dump.py check` warns about an area with no master in reach and about labels that put contents in parentheses; its rules have self-tests run by ctest.
- A master or area master also listed in `containers` is a warning (in the game's log and in `esm_dump.py check`): its categories are used, it stays the catch-all.
- Templates and saved layouts are easier to read and edit by hand: one line per container with the columns lined up, and short names. The reason a container is left alone is in a separate `note` (shown in the panel under the container's name) instead of filling its name.
- The data checker warns about a repeat label without its first and about a word ordinal after a landmark ("(back room, second)": use ", 2"). A Hearthfire cellar chest that starts disabled as an area master is reported as built later (info `areaMastersBuiltLater`), not as a warning.
- A template's `cells` entry can name the area's own `master`, used there while the home's master is out of reach, and `replaces` lists retired templates it takes over (an untouched setup from one of them joins). `esm_dump.py check` fails a cell that is in two shipped templates.

### Docs

- The Nexus description, file description, pinned post and templates article are current for this release; the gallery shows "One key" (the hotkey lists) and "Beyond the chests" (displays, mannequins, the workbench).

### Development

- Release zip: `cmake --build --preset plugin-release --target DovaStash_package` (BUILDING.md, Release); `SKSE/` and `Interface/` are at its top, with no wrapping folder, so it maps onto `Data/`. The plugin deploy warns about mod-folder entries no build writes (`root/`); configuring without `VCPKG_ROOT` says what to set.
- Test runner: `run.ps1 -StallMinutes` (default 10) ends a hung game (no write to `results.json` or `DovaStash.log`, or not responding for 2 min) and says so in the summary and `stopped.txt`; the watchdog uses the same rule; pruning keeps every run younger than 48 h and the newest full run.
- Test harness: plans declare their test templates, `run.ps1 -Only`, extra home mods for the test profile, cross-cell "nothing lost" checks, message boxes left open are reported, and 60 new plans over 29 homes (city, Hearthfire, Creation Club, mod homes). `esm_dump.py cell` lists furniture (with crafting keywords) and doors (with the cell they lead to).
- Test runner: one run at a time on the machine (a lock; `-WaitMinutes`), leftover overwrite files set aside by default (`-NoQuarantine` refuses and lists them), cleanup after an interrupted run, the timeout from `_run.json`, blocked plans counted; pwsh 7 required. `-Build` configures `build/plugin` when needed; the player's MO2 profile is put back after the run.
- Test templates are per plan: at each plan start the plugin loads only the `Templates/AutoTest/` files that plan declares, so plans on a shipped template see it in a full run. New per-test `"expectFail"` (status xfail / xpass), panel checks for `aimed`, `ownChanges` and the catalogue, the `chooseArmorSet` step, and home-scoped steps refuse outside the plan's home.
- One-command builds: `cmake --workflow --preset core-tests` (configure, build, test), `--preset plugin` and `--preset editor`.
- Test harness: steps `bindHotkey`, `panelVisible`, `setCategories`, check `displayHolds`, the panel check's `status` and `menuEntries`' `order` and `body`; plans 18 (hotkey message boxes), 24 and 25 (shipped Hearthfire templates); the Hearthfire and mod-home plans run on the shipped templates. `run.ps1` lists plans left out for a missing plugin as blocked (exit 1 unless `-AllowNotRun`) and says when it guesses the player's profile (`-PlayerProfile`).
- A category pack with a `priority` outside the 32-bit range ranked below the defaults instead of above them.
- The startup log's Environment block names the in-world menus your `iMode` picks (it always said UIExtensions lists when UIExtensions was installed).
- `esm_dump.py check` validates keep blocks and container forms and the new template fields (`displays` with `"kind": "bookshelf"`, `items`, `set` and `"only": true`; `cells`, `conflicts`, `"sell": true`, `"restock": true`, `autoDraft`, `hiddenTemplates`), passes the OCF set (`--kid`), and with `--mo2 <instance> --profile <name>` checks templates against an MO2 profile's mods (TESTING §0). It warns about a display category that can't go on that display and names a category that matches nothing with a did-you-mean hint (also for mistyped category and `cells` fields), and also lists the plugins of a container's fixed items and of keep rules under `requires`. `esm_dump.py cell` lists bookshelves (with how many books each holds), furniture and `reachableFromOtherCells`. JSON Schemas for hand editing in `tools/schema/`.
- A template named `con.txt` or another Windows device name gets a `_` so the file can be written.
- `fRadius` and `fIconSize` set to `nan` or `inf` in the INI fall back to the defaults.
- Test runner: `run.ps1 -Finish` cleans up after a runner that was killed (puts the player's setups and MO2 profile back), and every run starts a watchdog that does it on its own; a guessed player profile stays marked as a guess. Plans left out for a missing plugin run in `<ProfileName> - <suffix>` (`Dova Stash AutoTest - wynter`) right after the main run when that profile exists.
- The plugin build deploys only when the MO2 mods folder (or `DOVASTASH_DEPLOY_DIR`) exists, so it builds without the developer's drive, and mirrors `dist` exactly (files `dist` no longer has are removed).
- Test runner: prints only the tests that did not pass (`-ListAll` prints every test), writes the full summary to `<run>\summary.txt`, sums the main and extra-profile runs on its last line (`all: pass N, ...; exit <code>`) and keeps the newest 20 run folders. Harness: `displayHolds` takes `refs`, `skipIfClosed` applies only to a station the plan's own `enable` turned on, plan 19 checks a template that may not fit, plans 43-46 check display fills, and 3.9.6, 3.9-myrwatch-whole and 3.9g-WinterCove are automated.
- Test runner: from session 0, `run.ps1` hands the run to the desktop session (a one-shot scheduled task) and exits with its code; `-NoHandoff` refuses instead (exit 2). A leftover Steam, or Steam in another session, is refused before the run touches anything. It ends the MO2 and Steam its run started, writes `summary.txt` for every run (also exit 3/4), and copies only logs written by this run.
- Test runner: `run.ps1` ends an AutoTest MO2 or a game's Steam that an earlier run left, instead of waiting on it forever, and writes `summary.txt` for a run that died without results.
- Test harness: `require` takes `"plugin"` (skipped when that plugin is not loaded), `menuEntries` takes `includes` (substrings in order); plans 21, 22, 38 and 14 add 3.9.1-unvisited, 3.9.1-visit, 3.9-heljarchen-border, 3.9-tundra-h2, 6.2.5-tundra-browse and 6.2-lists-armorset. To bisect a hang the debug log has `Cell change (<source>): start` / `done ... after N ms`, `AutoTest: wait`, `AutoTest: console: X returned` and `Overlay: first frame` lines, and the trace log `Task #N <tag>: start` / `done` (TESTING §9.5).
- Test runner: a game that exits by itself mid-run is named in `stopped.txt` and `summary.txt` (exit code, crash log, the Windows event's faulting module, a dump), and the plans with no result yet run once more in a run of their own (`-NoResume`: not); only the newest 5 handoff folders are kept. The AutoTest profile enables Crash Logger when installed. Harness: steps `activate`, `displayUseAll` and `learnMany`; a message box a failed test left open is closed with its last button; `sit` never activates a station whose menu is already open.
- Test profile: `install.ps1` takes the mod folder `SkyUI 6` when `SkyUI` is not installed, and `-TopMods <file>` enables a list of mods above the base mods; `tests/ingame/profile/top-mods-ui.txt` makes the profile "Dova Stash AutoTest - ui" (UI skins, icon packs, OCF) for a run of the suite under a real UI stack (TESTING §9.1).
- `esm_dump.py --mo2` defaults to `DOVASTASH_MO2`, else the developer's instance, so `check --profile "Dova Stash AutoTest"` works in a fresh shell. A keep entry that matches no category gets a near-miss hint in the template lint.

## [0.2.4] - 2026-10-10

### Added

- **Open** for every container in the SKSE Menu Framework panel. The Dova Stash window closes first.
- **Open** and **Browse containers...** in the message-box menus.
- **Restore original name** in the in-world lists, for renamed containers.

### Fixed

- Cancelling the rename box no longer removes a container's custom name.
- Browse no longer repeats a container's name ("Weapons - Weapons").
- Floating icons keep their slot as you move, instead of reloading their icons.

### Changed

- Quieter debug log: the QuickLoot icon row and the floating icons only log changes.

### Docs

- The Nexus press kit moved to `presskit/` (cmc layout). The description loads its images from this repo's `main` branch, so the URL-filling script is gone.

## [0.2.3] - 2026-10-10

### Fixed

- Containers that a template marks as off-limits (respawning barrels) no longer count as "unavailable" when the template is applied.

### Docs

- The plain-copy rule and its test cases are updated.

## [0.2.2] - 2026-10-10

### Fixed

- Sort on arrival: when the menu pauses the game, items put into the master are sorted when you close it. Only unpaused menus (Skyrim Souls) sort while it is open.
- Respawning containers are accepted only where the area never resets. "Player house" is checked on the cell's own location only.
- Plain-copy moves no longer run while a tempered, enchanted, renamed or worn copy of the same item stays behind. The engine could hand over the special copy.
- Thread safety: the HUD, the activate prompt and QuickLoot read a published copy of the home and settings. The UIExtensions bridge is locked.
- Default keep rules are never written over an unreadable Settings.json, and are saved atomically.

### Changed

- Logging defaults to info again.
- The unused I4 rule loading is gone, so the game starts faster.

## [0.2.1] - 2026-10-10

### Added

- QuickLoot IE shows one category icon per bound category in the bottom-right corner. The master shows "Master".
- The settings page has hover help naming each INI key. Unavailable options are greyed out, and there is a reset to defaults.

### Fixed

- The activate prompt label sits on the name line.
- Floating icons no longer blink. They are now off by default.

## [0.2.0] - 2026-10-10

### Added

- QuickLoot IE integration.
- UIExtensions list menus (any skin), with in-game rename.
- Every setting is editable in game without a restart.
- Keep rules for every home.
- Sort on arrival.
- Activate-prompt roles.
- Floating icons.

## [0.1.0] - 2026-10-10

First public release (release candidate).

### Added

- A master container per home, with Deposit, Distribute on master close, Sort all, and Retrieve (everything or by category).
- 37 keyword-driven default categories in JSON (`Categories/00_Default.json`). Add-on category packs load in name order.
- Learned destinations: placing an item in a container by hand makes that container its destination.
- 22 home templates: Breezehome, Honeyside, Hjerim, Proudspire Manor, Vlindrel Hall, Severin Manor, Lakeview Manor, Heljarchen Hall and Windstad Manor (each Hearthfire house with its cellar), plus 10 Creation Club homes.
- A template notice on entering a home, with optional auto-enable (`bAutoEnableTemplates`). Re-applying a template keeps learned destinations, keep rules, ignored containers and containers you added yourself. A timestamped backup is written first.
- Keep rules: built-in defaults (equipped, favorited, quest, gold, lockpicks, torches), an optional global `Settings.json`, and per-home always/never rules and quotas.
- An SKSE Menu Framework panel (SE/AE).
- A native message-box interface, used as the fallback and on VR.
- Safety checks: ownership, respawning and disabled containers, warnings for scripted containers, extra data kept on every move, layout backups, and broken layout files never overwritten.
- One DLL for SE 1.5.97, AE 1.6.x and VR (VR is experimental). No ESP.
