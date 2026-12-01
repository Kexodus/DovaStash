export const meta = {
  name: 'dovastash-design-judge',
  description: 'Use every feature of the Dova Stash Editor through --drive, judge the experience against the impeccable, unslop-ui and unslop design skills, then fix what the judge finds, round after round',
  phases: [
    { title: 'Use', model: 'opus', detail: 'build editor-release, then four testers in turn work through every feature with --drive, shooting as they go' },
    { title: 'Judge', model: 'opus', detail: 'impeccable critique (Assessment A) + unslop checklists over the testers\' reports and shots; scores and issues' },
    { title: 'Fix', model: 'opus', detail: 'the editor lane applies the issues, rebuilds, replays the steps that showed them' },
  ],
}

// docs/DEV-CYCLE.md, "Design judge". Fourth form (2026-11-08): the owner's rule is that nobody scores the editor from
// still frames ("actually use EVERY aspect of the editor"). So a round starts with testers that operate the editor
// through --drive (Driver.cpp: the editor polls the drive file, so an agent appends click/type/drag/wheel/key/shot
// commands, reads the .ack and the shot, and decides the next step), each over one area of the feature inventory
// below, and the judge scores what they lived through, not a shot list. The judge reads the three vendored skills
// under .claude/skills and the editor's own design records (PRODUCT.md, DESIGN.md, docs/EDITOR-UX.md §3.5). It never
// runs impeccable's launcher, detector, live mode or hook (the editor is Dear ImGui, not a web page).

const MAX_ROUNDS = 8
const TARGET = 10  // overall score (1-10) at which the loop stops

// Standing decisions (the owner's): the judge does not raise these again and the fixer does not do them.
const DECISIONS = [
  'The fill colours of the plan stay as they are (status hues): a gray ramp would vanish over the 3D textures.',
  'The rail keeps one-home mod groups (mod row + home row): the mod name is what authors scan for.',
  'Brand exceptions stand (EDITOR-UX.md §3.5): Cinzel tracked capitals for the wordmark and the start panel title only (section heads are sentence case since the third pass, 2026-10-30); 18 px icons; the emblem as the only ornament.',
  'The third pass (unslop by heydamir, 2026-10-30) settled: no dot for shipped/none status, keycaps for shortcuts, one-sentence strings without a trailing period, a colour dot on category chips, ellipsis in table cells. Do not reverse these.',
  'The editor is Dear ImGui: no CSS, no web fonts, no browser focus rings; fixes are in the widget vocabulary of editor/src/ui/Widgets.h.',
  'A driven or capture run never saves: no Save, Save as, Save drafts, Save them, Ctrl+S, and no Accept that leads to a save dialog being confirmed. Saving writes real files into the MO2 instance.',
]
const REPO = 'E:\\AI Projects\\Dovastash'
const EXE = `${REPO}\\build\\editor\\editor\\Release\\DovaStashEditor.exe`
const COM = `${REPO}\\build\\editor\\editor\\Release\\DovaStashEditor.com`  // the console build: same program, a console's stdout/stderr and exit code

const COMMON = `Repo: ${REPO}. NEVER commit, stash, reset, checkout or revert anything; never run git fetch/pull. Rules: the editor's look and behaviour are specified in docs/EDITOR.md §2-3 and docs/EDITOR-UX.md (§2 the workspace, §3 visual language, §3.5 the design protocol settled with the unslop-ui, unslop and impeccable skills, all vendored under .claude/skills, §4 keyboard); PRODUCT.md and DESIGN.md at the repo root are impeccable's context files; the brand is presskit/README.md "Style" (black, white and neutral grays, Cinzel tracked capitals for the wordmark and start title, Jost for text, the emblem as the only ornament). The editor is a Win32 + Dear ImGui app: there is no CSS, DOM or browser, so do NOT run impeccable's launcher (scripts/impeccable, impeccable.cmd), its detector, live mode or hook, and do not try to open anything in a browser. Build: '\`cmake --build --preset editor-release\`' (VCPKG_ROOT=E:\\vcpkg; configure first with '\`cmake --preset editor\`' if build/editor is missing). Never save a template or draft from the editor in any run (it writes real files into the MO2 instance): do not click Save, Save a copy, Save as..., Save drafts..., Save them, or press Ctrl+S; if a save dialog opens, press Esc. Do not rebuild the user guide PDF or retake presskit/guide figures. Only one editor instance runs at a time.`

// How a tester operates the editor. Driver.cpp is the parser; docs/EDITOR.md §5 "--drive" the summary.
const DRIVING = `HOW TO DRIVE THE EDITOR (read editor/src/ui/Driver.cpp once; it is the parser):
- Start one editor in the background with a fresh state file (its folder created first) and an empty drive file in your round folder. Use the console build ${COM} with the Bash tool and run_in_background: true, so the shell returns at once and you are told when the editor exits with its code:
  \`mkdir -p '<round folder>/<area>-state' && : > '<round folder>/<area>-drive.txt' && DOVASTASH_EDITOR_STATE='<round folder>\\<area>-state\\state.json' '${COM.replace(/\\/g, '/')}' --mo2 'E:\\modding\\Kexodus Skyrim' --profile 'Dova Stash Testing' --gui --window 1600x900 --drive '<round folder>\\<area>-drive.txt' > '<round folder>/<area>-run.txt' 2>&1\`
  (PowerShell instead: Start-Process -FilePath '${EXE}' -ArgumentList '--mo2 "E:\\modding\\Kexodus Skyrim" --profile "Dova Stash Testing" --gui --window 1600x900 --drive "<drive file>"' -PassThru, ONE string with the quotes inside; an array of arguments loses the quotes around paths with spaces and the editor exits 2.) Add --text-size 150 and --window 1366x768 for the narrow session. A --drive run has no time limit; it draws off-screen at about 60 frames a second; nothing on the desktop shows it. Confirm it is running: the drive file's .ack gets a "ready" line within a few seconds.
- Then append commands to the drive file, one per line (Add-Content, or Bash echo >>). The editor reads new lines within a few frames. Commands: \`click x y\`, \`dclick x y\`, \`rclick x y\`, \`move x y\` (hover), \`down x y [right]\` / \`up x y [right]\`, \`drag x1 y1 x2 y2 [right|middle]\` (20 steps), \`wheel n [x y]\` (n>0 up), \`key <name> [ctrl] [shift] [alt]\` (names: ImGui key names and esc, return, del, up, down, left, right, pgup, pgdn, plus, minus, F5, A..Z, 0..9), \`hold <name> <frames>\` (fly with W held), \`type <text>\` (characters into the focused field: click the field first), \`wait <frames>\` (60 frames is about a second), \`idle\` (until no background job runs: after opening a home), \`shot <absolute png path>\`, \`quit\`.
- After every \`shot\` wait for the line \`shot <path>\` to appear in \`<drive file>.ack\` (poll the file; an \`error ...\` line means the command failed), then Read the PNG and look at it before deciding the next command. The shot is the window at its client size, so its pixel coordinates are the coordinates you click. Put a \`wait 10\` before a shot after a click so the frame has settled, \`wait 30\` after something that animates or lays out (a popover, a tab change), \`idle\` then \`wait 30\` after opening a home or starting a draft.
- Keep a running log of what you did: for each feature the exact commands you sent, what you expected, what the shot showed. Number the shots \`<area>-NN-<what>.png\` in the round folder.
- End with \`quit\`, wait for the process to exit, record its exit code, and grep the run's editor.log (next to the state file) for \`imgui error:\` lines: each is a bug to report (exit 5 means there were some). Also report any crash (the process gone without quit) with the last log lines.
- Do not fix anything, do not edit the repo. If something you need is impossible to reach by driving, say so in notCovered instead of guessing.`

// Round 1's viewport tester could not hold Ctrl or Alt through a click or a drag; Driver.cpp learnt modifier words the
// same day. Gated on the round so round 1's prompts stay cached on a resume.
// Rounds 1 and 2: testers wrote "no imgui errors" and plain bugs into failures, which the judge is told to treat as
// crashes (score at most 5). From this round the field is strict.
const STRICT_FAILURES_FROM = 3
// Rounds 2 to 4 stayed at 5-6: each fixer cleared its list, and the next testers met new faults, some made by that
// fixer's redesigns. From this round the fixer makes the smallest change and drives the neighbours of what it touched,
// and each tester first replays its area's earlier bugs, so a fault that comes back is caught the round it does.
const CONVERGE_FROM = 5
const regression = area => {
  const key = area.title.split(':')[0]
  const bugs = history.flatMap(h => h.uses.filter(u => String(u.area).startsWith(key)).flatMap(u => u.features.filter(f => f.outcome === 'bug').map(f => `- r${h.round}: ${f.feature} :: steps: ${f.steps.slice(0, 400)} :: was: ${f.note.slice(0, 300)}`)))
  return bugs.length ? `
REGRESSION, after the list above: replay each earlier bug of your area below with the same steps and report it as its own feature named "Regression: <its name>": ok when it now behaves, bug when the fault is back (say so in the note).
${bugs.join('\n')}
` : ''
}
const MODIFIERS_FROM = 2
const driving = round => round >= MODIFIERS_FROM ? `${DRIVING}
- Modifiers: \`click x y ctrl\` (also shift, alt) holds the modifier around the click, so \`click 700 400 ctrl\` adds to the selection; \`drag x1 y1 x2 y2 [button] ctrl\` is a Ctrl+box, \`drag 600 400 700 400 left alt\` an Alt+drag orbit. Use them for every Ctrl+click, Ctrl+drag and Alt+drag feature instead of reporting it not covered.` : DRIVING

// The feature inventory, from docs/EDITOR.md §2-3 and docs/EDITOR-UX.md §2 and §4. One tester per area, in turn.
const AREAS = [
  {
    key: 'shell',
    title: 'Shell: start panel, setup, rail, switcher, palette, keyboard, text size, theme',
    features: [
      'Start panel: read it as a first-time author; hover each card; click Open a home (it should focus the rail search), Esc; the In progress table (hover a long name)',
      'Setup popover (gear): open it, hover every field, open the profile dropdown and the Save templates to list (do not change the profile), change Theme to Dark then Light then back to Dova Stash (shoot each), change UI size with the control and with Ctrl+= / Ctrl+- / Ctrl+0, close it (Esc and by clicking outside)',
      'Rail search: type a home name part (whitepeak), a mod name part (aldamar), a plugin name, a Nexus id (92177), then a nonsense word (zzz) for the empty state; Clear the search; Esc in the box; Ctrl+F from anywhere',
      'Rail filter popover (funnel): toggle every filter one by one and shoot the list after each (Only homes without a template, Show homes with no containers, Only enabled mods, Likely homes only, Exteriors, Group by mod off then on); the count after the funnel',
      'Rail rows: hover a mod group (tooltip), hover a home row (tooltip with templates and cells), collapse and expand a mod group, Up/Down then Enter to open a home, right-click a home row (Open, Draft, Open in Explorer: do NOT click Open in Explorer; Copy form ref), right-click a mod group (All cells...) and open it, then its Likely homes only filter; the All cells... link under the open home\'s group',
      'Open three homes in turn by clicking: Aldamar, Whitepeak Tower, Lakeview Manor (idle after each); the title row (home switcher dropdown: open it, type to filter, pick a home; the status chip and its tooltip; N templates dropdown on Lakeview Manor; Back after opening a door\'s cell); the emblem (back to the start panel) and Esc (back to the home)',
      'Rail collapse and expand (Ctrl+1 and the handle), drawer (Ctrl+2 and the chevron), inspector (Ctrl+3); drag the rail\'s edge narrower until the status words drop, and wider; Rescan (F5 and the button) and its tooltip; the rail footer',
      'Command palette (Ctrl+K and the menu\'s Commands...): type save, draft, overview, layers, a home name, a container name (chest), a category (potion); Up/Down, Enter on a home and on a container; Esc',
      'Menu (hamburger): open it, hover every item, Shortcuts... (read the whole dialog, scroll it), About, Undo and Redo greyed state, Copy JSON; Esc',
      'Status row: hover each part (home · cell, the counts, background work, the shortcut), click the problem count (opens Checks), click and right-click the missing meshes count if there is one',
      'Keyboard, with a home open: 1 and 2 (3D / plan), C and V, L, F and Home, S, Esc order (popover, then palette, then selection), Delete with nothing selected',
    ],
  },
  {
    key: 'view',
    title: 'Viewport: 3D view, plan, toolbar, layers, colours, camera, picking, hover',
    features: [
      'Open Aldamar, wait for the meshes (idle); the 3D overview as it first appears; hover a chest (tooltip), a wall, a door, a mannequin; click a chest (selection frame, inspector switches to Selection), click empty space, Esc',
      'Orbit and fly: right drag to look (drag with right), W held (hold W 30) and S, A, D; wheel to zoom; F to frame the selection; Home for the overview; Camera popover: Overview, Frame, the fly speed slider, the light control, outlines; shoot each change',
      'Pick anything (S and the toolbar toggle): on, hover and click a wall and a piece of clutter, read the Selection panel for it, off again; the toggle\'s lit state and tooltip',
      'Multi-select in 3D: Ctrl+click two more containers, a box drag over a group of containers (drag with left), Ctrl+drag adds; Esc clears; the hint line in each mode and when the view is narrow (drag the inspector wider until the hint drops pairs)',
      'Layers popover (L and the button): untick and tick every layer one at a time and shoot (structure, containers, displays, doors, furniture, people, disabled, effects, other if shown, terrain, missing meshes), Roof on and off (the roof cut), the Height cut slider dragged down and back; what the view shows under each',
      'Colours popover (C, V, the button): None, By category (the legend; hover legend rows), By fill (the legend and its sample name); the plan and the 3D view in each',
      'Plan (2): pan (S then left drag, and middle or right drag), wheel zoom in and out to the limits, Home refits; click a container, Ctrl+click, box drag; hover tooltips; the plan at Whitepeak Tower and Lakeview Manor (multi-cell: how the other cells show)',
      'Multi-cell: Lakeview Manor, Doors tab double-click to open the Cellar, then Back; the exterior cell (Grounds) by double-click; the view and the status row in each cell',
      'Mannequin and racks: Whitepeak Tower, click a mannequin and a weapon rack and a plaque; the Selection panel for a display (Filled / Not used, categories, armor set)',
      'Narrow: a second session at --window 1280x720 then one at --window 1366x768 --text-size 150: the toolbar as icons (hover each for its tooltip), the hint line, the view floor, Layers and Colours popovers open, the plan',
    ],
  },
  {
    key: 'inspector',
    title: 'Inspector: Selection roles, categories, bulk edit, undo, Template, Draft, Checks',
    features: [
      'Open Aldamar, click a container: the Selection panel top to bottom (picture, name, kind, Role radios with their lines, Label, Categories, Note, Where its items go, Record details folded then unfolded, scroll to the end)',
      'Role: set each radio in turn (Sorted, Master, Sell chest, Off-limits, Not listed) and shoot; watch the title row\'s unsaved dot and chip, the status row, the Containers table row and the Checks count change; Ctrl+Z back through them and Ctrl+Y forward; the menu\'s Undo/Redo',
      'Categories: Add a category (the picker): browse it, scroll it, type pot, type a nonsense word (empty state), pick one, pick a second, remove one with its x, hover a chip (tooltip id), Esc behaviour inside the picker; a category already given elsewhere (what does the picker say)',
      'Label and Note fields: click, type a label (by the door), Tab or click away (one undo step), a long note that wraps, clear them; the name in the Containers table and the Draft panel follows the label',
      'A respawning container (Containers table filter Notes: Respawning, click one): its Selection panel and chip; try to give it a role',
      'Multi-select bulk editor: select three containers (Ctrl+click in the Containers table rows), read the panel: shared categories with counts and their x, Give all of them (pick a category), Clear their categories, All sorted, All off-limits (one respawning in the selection: the note), Set on all for a note, Clear the selection, Delete with several selected (the ask: answer No / Esc)',
      'Empty Selection panel with a home open (nothing selected) and the next-step link (Use the nearest chest on a home without a master if any, Open the draft); with no home open (start panel): the greyed tabs and tooltip',
      'Template panel: Lakeview Manor (several templates: the list, pick another, pick the first), header fields (name, author, version, priority, note: type into them, undo), areas with Take this area out of the home (click it then undo), keep rules, Save to and its tooltip; scroll the whole panel; the panel when the home has no template (Aldamar\'s draft)',
      'Draft panel: Aldamar: Draft this home (Draft menu), the master line and its tooltip, Use this one if shown, chips: hover (reason), click to accept and reject, Accept all, Reject the weak ones, Draft again (with changes: the ask, answer keep/cancel), Use the draft on a home with a template (Lakeview Manor) and the comparison line, the displays list folded at the end; click a row name (selects in the view); scroll the whole panel',
      'Draft all homes (Draft menu, Ctrl+D, the start card): the progress in the status row, the rail\'s draft words and the banner, open the Save N drafts dialog from the banner and read it, then Esc (NEVER confirm it); the Draft menu\'s Save drafts... state before and after',
      'Checks panel: Lakeview Manor and Aldamar: the problems list (hover each, click one: selects), Still to do links (click Not listed: the Containers tab filter), the errors and warnings counts against the status row; a template with errors: Save greyed with its tooltip (hover only)',
    ],
  },
  {
    key: 'drawer',
    title: 'Drawer: Containers, Displays, Doors, Where items go; sort, filter, resize; narrow and 150 %',
    features: [
      'Open Aldamar; the drawer tabs and counts (hover each for the tooltip); open each tab; drag the drawer\'s top edge taller and shorter (to the minimum and the maximum), Ctrl+2 and the chevron',
      'Containers: click a row (selects in the view), double-click (frames), hover a row and a Reference cell and a category cell (tooltips with ids); sort every column by header click (once, twice, a third time), Shift+click a second column; the header menu (right-click a header: hide a column, show it again)',
      'Column filters: open each funnel (Kind, Role, Notes): check one, two, Clear; two columns combined; the funnel\'s accent while on; the N of M count; Filter rows box: type a word, two words, a category id, a nonsense word (empty table), Esc clears',
      'Displays: the table, Kind and Filled with filters, sort, select a row; Whitepeak Tower\'s displays',
      'Doors: Lakeview Manor: the rows (hover for tooltips), click selects the door in the view, double-click opens the cell, Back; the tick that joins a cell to the home (hover its tooltip; click it and undo)',
      'Where items go: the summary line, the sample picker (Typical haul, One category: pick one, Every item in the load order), Run again (R) and its tooltip, hover a row\'s items tooltip, the Fill filter (Master, Receives items, Receives nothing), the containers that receive nothing and why, select a container from here (Selection panel\'s Where its items go)',
      'Changes reflected: with Where items go open, give a container a category in the Selection panel and watch the table re-run; Ctrl+Z',
      'Narrow: a second session at --window 1366x768 --text-size 150: every tab (the magnifier for Filter rows, click it, type, Esc; Where items go\'s picker on the tab\'s first line; which columns drop; the Kind funnel in a low drawer), the drawer at its minimum height; then a session at --window 1280x720 at 100 %',
      'A long session: open Aldamar, Whitepeak Tower, Lakeview Manor, back to Aldamar; are per-table sort and filters remembered within the session; does anything leak between homes (selection, filters, drafts)',
    ],
  },
]

const USE_SCHEMA = {
  type: 'object',
  properties: {
    area: { type: 'string' },
    buildResult: { type: 'string' },
    sessions: { type: 'array', items: { type: 'object', properties: { flags: { type: 'string' }, exitCode: { type: 'integer' }, log: { type: 'string' }, imguiErrors: { type: 'array', items: { type: 'string' } } }, required: ['flags', 'exitCode', 'imguiErrors'] } },
    features: {
      type: 'array',
      items: {
        type: 'object',
        properties: {
          feature: { type: 'string' },
          steps: { type: 'string' },
          shots: { type: 'array', items: { type: 'string' } },
          outcome: { type: 'string', enum: ['ok', 'friction', 'bug'] },
          note: { type: 'string' },
        },
        required: ['feature', 'steps', 'shots', 'outcome', 'note'],
      },
    },
    notCovered: { type: 'array', items: { type: 'string' } },
    failures: { type: 'array', items: { type: 'string' } },
  },
  required: ['area', 'buildResult', 'sessions', 'features', 'notCovered', 'failures'],
}

const JUDGE_SCHEMA = {
  type: 'object',
  properties: {
    provenance: { type: 'string' },
    coverage: { type: 'string' },
    designSpecificity: { type: 'string' },
    heuristics: {
      type: 'array',
      items: { type: 'object', properties: { name: { type: 'string' }, score: { type: 'integer', minimum: 0, maximum: 4 }, why: { type: 'string' } }, required: ['name', 'score', 'why'] },
    },
    unslopChecklist: {
      type: 'array',
      items: { type: 'object', properties: { check: { type: 'string' }, pass: { type: 'boolean' }, note: { type: 'string' } }, required: ['check', 'pass'] },
    },
    overall: { type: 'integer', minimum: 1, maximum: 10 },
    whatA10Needs: { type: 'string' },
    strengths: { type: 'array', items: { type: 'string' } },
    issues: {
      type: 'array',
      items: {
        type: 'object',
        properties: {
          title: { type: 'string' },
          severity: { type: 'string', enum: ['major', 'minor', 'nit'] },
          rule: { type: 'string' },
          lane: { type: 'string', enum: ['editor', 'docs'] },
          location: { type: 'string' },
          evidence: { type: 'string' },
          steps: { type: 'string' },
          fix: { type: 'string' },
        },
        required: ['title', 'severity', 'rule', 'lane', 'location', 'evidence', 'steps', 'fix'],
      },
    },
  },
  required: ['provenance', 'coverage', 'designSpecificity', 'heuristics', 'unslopChecklist', 'overall', 'whatA10Needs', 'strengths', 'issues'],
}

const FIX_SCHEMA = {
  type: 'object',
  properties: {
    fixed: { type: 'array', items: { type: 'string' } },
    skipped: { type: 'array', items: { type: 'string' } },
    filesChanged: { type: 'array', items: { type: 'string' } },
    buildResult: { type: 'string' },
    docLines: { type: 'array', items: { type: 'string' } },
  },
  required: ['fixed', 'skipped', 'filesChanged', 'buildResult', 'docLines'],
}

function buildPrompt(round) {
  return `${COMMON}

You are the BUILD agent for round ${round} of the design judge. Run '\`cmake --build --preset editor-release\`' (configure first if build/editor is missing) and '\`ctest --test-dir build\\editor -C Release\`'. Report the result in buildResult (success or the first errors). Do not run the editor, do not fix anything. Return area "build", empty sessions, features, notCovered; put a build or test failure in failures.`
}

function usePrompt(round, dir, area) {
  return `${COMMON}

You are a TESTER for round ${round} of the design judge, area "${area.title}". The owner's rule: nobody scores this editor from still screenshots; you USE it, every feature of your area, the way an author would, and report what it was like. The editor is already built at ${EXE}. Your round folder is ${dir} (create it).

${driving(round)}

Read docs/EDITOR.md §2 (user flow) and docs/EDITOR-UX.md §2 and §4 first, so you know what each feature is meant to do, then work through every item below in order, in one editor session at 1600x900 unless the item says otherwise (extra sessions for the narrow windows; close one before opening the next). Make at least one shot per item, more when a state changes; shoot every popover, dialog, empty state, tooltip and error you reach. For each feature record the exact steps, the shots, and an outcome: ok (it did what the docs say and you would do it again without thinking), friction (you had to hunt, guess, read a tooltip or do two things where one would do; or it looks wrong at 100 %: clipped, overlapping, misaligned by 4 px or more, inconsistent with the same thing elsewhere, the wrong word), bug (it did something else, nothing, showed an error, raised an imgui error in the log, or crashed). The note says what you expected, what happened and what a user would feel. Be concrete: coordinates, words on screen, counts.

Features to cover:
${area.features.map((f, i) => `${i + 1}. ${f}`).join('\n')}
${round >= CONVERGE_FROM ? regression(area) : ''}
Anything on the way that is not in the list but a user would meet (a tooltip that lies, a word that differs from the same thing elsewhere, a control that moves) goes in as its own feature too. notCovered lists each feature you could not exercise and why. failures lists imgui error lines, crashes and non-zero exits (the exit code and the log path). ${round >= STRICT_FAILURES_FROM ? 'failures is ONLY for those three things caused by the editor itself: leave it an EMPTY array when there were none (do not write "none" into it), and never put an ordinary bug, a launch that failed because of your shell or the environment, or a summary there; a bug goes in features with outcome bug. ' : ''}Return only the structured output.`
}

function judgePrompt(round, uses, prev) {
  const bugs = uses.flatMap(u => u.features.filter(f => f.outcome === 'bug').map(f => `[${u.area}] ${f.feature}: ${f.note}`))
  const friction = uses.flatMap(u => u.features.filter(f => f.outcome === 'friction').map(f => `[${u.area}] ${f.feature}: ${f.note}`))
  const imgui = uses.flatMap(u => u.failures)
  const notCovered = uses.flatMap(u => u.notCovered.map(n => `[${u.area}] ${n}`))
  return `${COMMON}

You are the DESIGN JUDGE for round ${round}. Invoke the Skill tool with skill "impeccable" first so its instructions load, then read, in this order: .claude/skills/impeccable/reference/critique.md (the "Assessment A: Design Review" section, the Heuristics Scoring Guide and the Cognitive Load Assessment), .claude/skills/impeccable/reference/operate.md, .claude/skills/impeccable/reference/craft-floor.md, .claude/skills/unslop-ui/SKILL.md (its Quick-Scan matrix and the Complete Verification Checklist), .claude/skills/unslop/SKILL.md with its references/signs.md and references/tokens.md (heydamir's unslop: its signs list and "Do not" rules apply too, in polish mode, the direction being this brand), then PRODUCT.md, DESIGN.md, docs/EDITOR-UX.md §3.5 and presskit/README.md "Style".
This is Assessment A alone, on a native desktop surface: there is no detector, no browser and no live mode here, so do not run them and do not call the run degraded; say "Assessment A only (Dear ImGui desktop app, no web detector)" in provenance.

Four testers used the editor this round through --drive, each over one area, and shot what they saw. Their reports (every feature with steps, shots, outcome and note) are the material you judge; the shots are what they saw at each step, not a staged set. Read all four reports in full, then Read every shot of every feature marked bug or friction, and at least one shot of every feature marked ok (sample the rest as you need). Judge the experience the testers had: flow (could they tell what to click next, did every control do the predictable thing, was anything two clicks that should be one, did a word mean the same thing in two places), then looks at each step (the skills' rules).
REPORTS: ${JSON.stringify(uses)}
${imgui.length ? `Dear ImGui errors, crashes or bad exits this round (each is a MAJOR issue, the overall score is at most 5 while any remains): ${JSON.stringify(imgui)}` : 'No Dear ImGui errors, crashes or bad exits this round.'}
Bugs the testers hit: ${bugs.length ? JSON.stringify(bugs) : 'none'}.
Friction the testers hit: ${friction.length ? JSON.stringify(friction) : 'none'}.
Not covered by the testers: ${notCovered.length ? JSON.stringify(notCovered) : 'nothing reported'}. In coverage, list the features of docs/EDITOR.md §2-3 and docs/EDITOR-UX.md §2 and §4 that were not exercised this round (the testers' notCovered, and anything you see the inventory missed); the score covers only what was used, so say so, and never round up over a gap.
Then read the code that draws what you question (editor/src/ui/*.cpp, Theme.cpp and Widgets.cpp for the tokens and widgets) so each issue names a file and line.
${prev ? `Last round's result: overall ${prev.overall}, issues ${JSON.stringify(prev.issues.map(i => i.title))}. Check whether each was really fixed (the testers' steps for it) before scoring again.` : ''}

Standing decisions, settled by the owner; do not raise them again and do not score against them:
${DECISIONS.map(d => '- ' + d).join('\n')}

Judge as a demanding design director in Operate mode (a tool; the brand's rules in EDITOR-UX.md §3.5 override the skills' defaults where they say so). Score the ten Nielsen heuristics 0-4 with a sentence each, run the unslop checklist (pass/fail per item with a note), give designSpecificity (could another tool wear this skin unchanged?), 2-3 strengths, and an overall 1-10 where 10 means the testers used everything and you found nothing left. The score and the issues must agree: a 10 has no issues; a 9 has nits only; an 8 has minors; any major caps the score at 7; a bug a tester hit is at least minor, a wrong result or an error is major. whatA10Needs is a numbered list, one line per gap, each a change the fixer can make this round (if nothing is left, say "Nothing: 10/10" and return no issues).

CALIBRATION:
- Report what a user notices at 100 % without a ruler or a zoomed crop: something misread, hard to find, inconsistent between two places they compare, clipped, illegible, plainly misaligned (4 px or more against a visible neighbour edge), or a flow that made a tester hunt. A 1-3 px offset, a gap of 8 against 12, a radius of 3 against 4, a 2 % shade difference are NOT issues, whatever a grid rule says.
- Severity is the user's: major = they pause, misread, err, or something does not work; minor = they notice it in normal use and it looks or feels wrong; nit = visible when they look for it.
- Do not reopen, re-tune or reverse an earlier round's fix unless it is broken (clipped, wrong, unreadable). Earlier rounds' issues, all fixed: ${JSON.stringify(history.flatMap(h => h.judge.issues.map(i => 'r' + h.round + ': ' + i.title)))}
Every issue must be ACTIONABLE, which means all of: (1) location is a file:line in editor/src (open the file and quote the line) plus the shot and region where it shows; (2) evidence is what is on screen or what happened, measured where it can be (px sizes, colours, counts, the words shown); (3) steps are the tester's drive steps that reach it, so the fixer can replay them; (4) fix names the exact widget, token or logic to change (Widgets.h / Theme.cpp names, the function in the panel's .cpp), the new values or words, and what the replay will show afterwards; (5) it is one change, not a theme ("tighten spacing" is not an issue). Drop anything you cannot state that way. Do not raise an issue the standing decisions settle, one that needs the web, or one the brand rules in §3.5 permit. Be EXHAUSTIVE: walk every report feature by feature and list every actionable issue you find now, all severities, in this one pass; do not hold any back for a later round. Prefer structural fixes a data grid or a desktop tool would have over decoration. Return only the structured output.`
}

function fixPrompt(round, judge, dir) {
  return `${COMMON}

You are the FIXER (editor lane) for round ${round} of the design judge. Scope: editor/**, docs/EDITOR.md, docs/EDITOR-UX.md (keep §3.5 and the "Built" paragraphs true to what you change; put lines for other docs in docLines). Use small exact edits; follow the widget vocabulary in editor/src/ui/Widgets.h and the conventions at the top of Widgets.cpp and Theme.cpp (tabs, C++23, comments in the file's voice); never add a web dependency. Scope also covers user-facing text that src/core builds for the editor (for example the draft reasons in src/core/src/DraftSuggest.cpp): change only the wording or order, then build and run the core tests (cmake --build --preset core-tests; ctest --preset core-tests) and update any test that matches the old text.

Issues from the judge, most severe first (each has the tester's drive steps that reach it):
${JSON.stringify(judge.issues, null, 1)}

Standing decisions (do not do these even if an issue asks):
${DECISIONS.map(d => '- ' + d).join('\n')}

After the edits: build editor-release with zero warnings, run ctest --test-dir build\\editor -C Release, then VERIFY BY USING IT: for every issue you fixed, replay its steps through --drive (the recipe below) into ${dir}\\fix\\, shoot the result and Read the shot to confirm it shows what the issue's fix promised; fix what it does not. Grep each verification run's editor.log for "imgui error:" and fix any. Fix every issue whose fix is sound and inside scope; skip one only when it contradicts EDITOR-UX.md §3.5, the brand, a standing decision or a user rule, and say why. ${round >= CONVERGE_FROM ? `CONVERGE (rounds 2 to 4 each fixed everything and then met about eight new functional faults, several of them side effects of the round before: a new range slider whose thumbs stuck, a new bulk Role control that changed rows silently, a raised drawer minimum that locked its edge): make the SMALLEST change that fixes each issue. Do not redesign a control, rename a command, move a key or change a default to fix a nit; if an issue asks for a redesign, do the narrow fix and say so. Before you return, for every control you touched, drive its neighbours too (the other states of the same control, the same control in the plan and in 3D, at 1366x768 with --text-size 150 and at 1280x720, with one, several and no objects selected, on a template and on a draft) and fix what your change broke. Then replay the earlier rounds' bugs below and confirm none is back; list any that is under skipped with the reason.
Earlier rounds' bugs (all reported fixed): ${JSON.stringify(history.flatMap(h => h.uses.flatMap(u => u.features.filter(f => f.outcome === 'bug').map(f => 'r' + h.round + ' ' + f.feature + ' :: ' + f.steps.slice(0, 300)))))} ` : ''}Return only the structured output.

${driving(round)}`
}

const history = []
let prev = null
for (let round = 1; round <= MAX_ROUNDS; round++) {
  const dir = `${REPO}\\build\\design-judge\\u${round}`
  log(`Round ${round}: build`)
  const build = await agent(buildPrompt(round), { label: `build r${round}`, model: 'opus', phase: 'Use', schema: USE_SCHEMA })
  if (!build || build.failures.length) { log(`build failed: ${build ? build.failures.join('; ') : 'agent died'}`); break }

  // One editor instance at a time (user rule): the testers run in turn.
  const uses = []
  for (const area of AREAS) {
    log(`Round ${round}: tester ${area.key}`)
    const use = await agent(usePrompt(round, dir, area), { label: `use:${area.key} r${round}`, model: 'opus', phase: 'Use', schema: USE_SCHEMA })
    if (!use) { log(`tester ${area.key} died`); continue }
    uses.push(use)
    log(`Round ${round}: ${area.key}: ${use.features.length} features, ${use.features.filter(f => f.outcome === 'bug').length} bugs, ${use.features.filter(f => f.outcome === 'friction').length} friction, ${use.failures.length} failures, ${use.notCovered.length} not covered`)
  }
  if (!uses.length) { log('no tester finished; stopping'); break }

  log(`Round ${round}: judge`)
  const judge = await agent(judgePrompt(round, uses, prev), { label: `judge r${round}`, model: 'opus', phase: 'Judge', schema: JUDGE_SCHEMA })
  if (!judge) { log('judge agent died; stopping'); break }
  log(`Round ${round}: overall ${judge.overall}/10, ${judge.issues.length} issues; coverage: ${judge.coverage}`)
  history.push({ round, uses, judge })
  prev = judge

  if (judge.overall >= TARGET || judge.issues.length === 0) { log(`Round ${round}: ${judge.overall}/10, target ${TARGET} reached. Done.`); break }

  const order = { major: 0, minor: 1, nit: 2 }
  const issues = [...judge.issues].sort((a, b) => order[a.severity] - order[b.severity])
  log(`Round ${round}: fixing ${issues.length} issues`)
  const fix = await agent(fixPrompt(round, { ...judge, issues }, dir), { label: `fix r${round}`, model: 'opus', phase: 'Fix', schema: FIX_SCHEMA })
  history[history.length - 1].fix = fix
  if (fix) log(`Round ${round}: fixed ${fix.fixed.length}, skipped ${fix.skipped.length}; ${fix.buildResult}`)
}

return { rounds: history.length, final: history[history.length - 1] && history[history.length - 1].judge.overall, history }
