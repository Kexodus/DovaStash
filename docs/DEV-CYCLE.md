# Dova Stash automated dev cycle

An unattended loop that verifies, grades and fixes every aspect of Dova Stash until dedicated graders give
10/10 for ease of use and functionality. It runs as a Claude Code **Workflow** (multi-agent orchestration);
the script is `tools/devcycle/dovastash-dev-cycle.js`. Every agent in it runs on **Opus** (user rule).

## One round

1. **Verify** (one agent, serial): core tests (`core-tests` preset), plugin build (`plugin-release`, deploys to
   MO2), editor build (`editor-release`), the data checker (`python -I tools/esm_dump.py check ...`), the FULL
   in-game suite (`tools/autotest/run.ps1`, one game at a time, see the `ingame-test` skill), and headless editor
   screenshots of Breezehome, Wuth Rein and Lakeview Manor.
2. **Grade** (eight agents in parallel, read-only): one per area — core engine, gameplay, hotkey menus, Menu
   Framework panel, editor, shipped data/templates, docs and onboarding, build tooling. Each returns
   `easeOfUse` and `functionality` (1–10), `whatA10Needs`, and concrete issues with location, evidence, fix,
   severity (blocker/major/minor) and the **lane** that owns the files.
3. **Fix**: three lane agents in parallel on disjoint file sets, each building and testing its lane —
   `core` (src/core, tests/, dist/, tools/), `plugin` (src/plugin, tests/ingame, tools/autotest),
   `editor` (editor/, docs/EDITOR*.md) — then one `docs` agent (docs/DESIGN.md, docs/TESTING.md, CHANGELOG.md,
   README.md, presskit/) that applies the lines the other lanes reported and brings every description in line
   with the code as it now is.
4. Stop when every grader gives 10/10 and verify is green, else next round. Capped at `MAX_ROUNDS = 6`.

Nothing is ever committed by the cycle. The working tree accumulates the fixes; the user commits.

## Delegation policy (2026-10-25)

Per Anthropic's "when to fold subagents into your main agent loop": the coordinator does small work itself
(questions, single-file fixes, doc and changelog edits); subagents are for runs that take minutes (game,
editor), read-heavy investigations, and this cycle's parallel batches. One agent per coupled area per round
(the lanes above), never one per ask, so agents don't collide on PanelRender/Strings.h, the build tree or
the single game. Measure before reshaping: compare each round's scores with round 1.

## Standing decisions baked into the script (`DECISIONS`, applied from round 2)

- Displays in templates are optional; shipped templates need not list any.
- Only official homes ship templates (vanilla, Hearthfire, Dragonborn, Creation Club).
- Multi-cell homes ship as one merged template per home (`cells`, DESIGN §6.7); in-game plans 21–23 and 38
  must pass on the merged files.

## Design judge (`tools/devcycle/design-judge.js`)

A second, smaller Workflow for the editor alone, added 2026-10-28 and rebuilt on 2026-11-08 around the owner's
rule that nobody scores the editor from still frames ("actually use EVERY aspect of the editor"). One round, all
agents on Opus: **Use** builds `editor-release`, then four testers in turn (one editor instance at a time), each
over one area of the feature inventory in the script's `AREAS` (shell: start panel, setup, rail, switcher, palette,
keyboard, text size, theme; viewport: 3D, plan, toolbar, layers, colours, camera, picking, hover; inspector:
roles, categories, bulk edit, undo, Template, Draft, Checks; drawer: the four tables, sort, filters, resize, the
narrow 1366x768 at 150 % and 1280x720 windows), operate the editor through `--drive` (the editor polls the drive
file, so the agent appends `click`/`type`/`drag`/`wheel`/`key`/`shot` lines, waits for the `.ack`, reads the shot
and decides the next step; EDITOR.md §5), shooting every state they reach into `build/design-judge/u<N>/`, and
report each feature with its steps, shots and an outcome (ok, friction, bug) plus what they could not reach;
**Judge** loads the `impeccable` skill and runs its critique's Assessment A (the ten Nielsen heuristics 0-4,
cognitive load, design specificity) plus the `unslop-ui` and `unslop` checklists over the testers' reports and
shots and the drawing code, against `PRODUCT.md`, `DESIGN.md` and `docs/EDITOR-UX.md` §3.5, judging flow first
(what to click next, predictable results, one name per thing) and looks at each step, and returns an overall 1-10
with issues (severity, the rule broken, file:line, the tester's steps that reach it, the fix in the widget
vocabulary of `Widgets.h`) and a coverage line naming what was not exercised, which the score never rounds over;
**Fix** is the editor lane, which applies them, rebuilds and verifies by replaying each issue's steps through
`--drive`. The loop stops at `TARGET` (10) or `MAX_ROUNDS` (8). Every issue must be actionable, the score must
agree with the issue list (a major caps it at 7, minors at 8, nits at 9; a tester's bug is at least minor, an
error or wrong result major; any Dear ImGui error, crash or bad exit caps it at 5), and the standing decisions in
the script's `DECISIONS` (fill colours, rail groups, the brand exceptions, the third pass's rules, never saving
from a driven run) are neither raised nor applied. No run saves a template or draft (that writes into the MO2
instance). The judge never runs impeccable's launcher, detector, live mode or hook: the editor is Dear ImGui, not
a web page. Run: `Workflow({ scriptPath: "<abs path to tools/devcycle/design-judge.js>" })`; the rounds' results
are in the Status list below.

## Running it

- New run: `Workflow({ scriptPath: "<abs path to tools/devcycle/dovastash-dev-cycle.js>" })`.
- Resume a run (completed agents are cached, the first changed/new call onward runs live):
  `Workflow({ scriptPath: ..., resumeFromRunId: "<run id>" })`. The journal of a run is
  `~/.claude/projects/E--AI-Projects-Dovastash/<session>/subagents/workflows/<run id>/journal.jsonl`;
  read it (not the agent transcripts, which are huge) for scores and fix reports.
- Stop: `TaskStop` on the workflow task, then kill any `SkyrimSE.exe` / `ModOrganizer.exe` the verify agent
  launched (`taskkill.exe /F /PID <pid> /T`). The runner leaves `selected_profile` on the AutoTest profile if
  killed mid-run; set it back to the user's profile in `ModOrganizer.ini`.
- Editing: change the script in the repo copy, then pass that path. Changing a prompt invalidates the cache
  from that agent call onward; gate new text on `round >= N` to keep earlier rounds cached.

## Status (keep current)

- 2026-10-21: round 1 done (scores 5–8 across areas; 89 issues fixed, 22 skipped). Run id `wf_a909487f-fc4`,
  session `89e343e5-cc88-4d00-ae00-3b4551bf5997`. Stopped at the start of round 2 on the owner's request.
- 2026-10-23: scheduled to resume Tuesday 2026-10-27 22:00 local from that run id (session-only cron; if the
  session is gone, relaunch with the same script and run id, or a fresh run).
- 2026-10-28: round 4: the plugin fixer could not run the in-game suite (session 0, `run.ps1` exit 2), so the
  cell-change hang stays open.
- 2026-10-28: round 5: `run.ps1` now hands a session-0 run to the desktop session (TESTING §9.2). Runs:
  `20261028-011117` (+ wynter `20261028-013235`) all plans pass 155 / fail 10 (before fixes); `20261028-013814`
  plans 10-18, 20-25, 38 pass 161 / fail 4 / skip 1 (3.9.4 anvil menu did not open, environmental) / manual 13;
  `20261028-020304` plan 38 pass 13 / fail 0 / manual 2. To bisect a hang, read the debug and trace lines listed
  in TESTING §9.5 (*Cell change (&lt;source&gt;): start* with no *done*, *Task #N*, *AutoTest: wait*, *AutoTest:
  console*, *Overlay: first frame*).
- 2026-10-28: round 6 (the last of MAX_ROUNDS=6) done; the run ended after 78 agents, no errors. Final scores
  (ease / function): core 9/9, hotkey menus 9/9, panel 9/9, data-templates 9/9, docs 9/8, editor 8/8,
  build-tooling 8/8, gameplay 8/7. Nothing reached 10. The graders' remaining lists are in the run's journal
  (`subagents/workflows/wf_a909487f-fc4/journal.jsonl`, last eight `grade:*` results). Recurring blockers:
  the main in-game run twice ended silently inside plan 23 (Windstad 3.9.4-grounds, after "Crafting from
  storage (got up)"), so plans 30-37, 39, 41-46 and 51-59 have no result on the final DLL; UIExtensions lists
  cut off at 128 entries; the Retrieve tree collapses after each Retrieve (node IDs carry the count); the
  manual ImGui pass of TESTING §5.1-5.8 is still unrecorded. Separately the same day: the Whitepeak Tower
  display-stock bug (a home's own base-record stock went on its plaques) was fixed outside the cycle and plan
  47 passes 5/5 (`20261028-024118`). A new round starts from this run id with a raised MAX_ROUNDS, or fresh.
- 2026-10-28: design judge round 1, run by hand (one Opus judge, one Opus fixer; shots in
  `build/design-judge/r1` and `r1-after`): overall 7/10, 15 issues (6 major, 8 minor, 1 nit); 13 fixed, 2 skipped
  by decision (a gray fill ramp, flattening one-home rail groups). The list and the before/after shots are in
  `docs/design-pass/README.md`.
- 2026-10-29: design judge run `wf_43262b01-d04` (Opus, resumed three times): 10/10 at round 19, 107 issues fixed.
  Scores: r1 7, r2-r13 8, r14 9, r15-r16 8, r17-r18 9, r19 10. Rounds 1-6 stalled because the judge was told to
  prefer few issues (drip-feeding); from round 7 it lists everything (`EXHAUSTIVE_FROM`). Rounds 7-12 stalled on
  pixel measurements, some re-tuning earlier fixes; from round 13 only what a user notices counts and earlier fixes
  are not reopened (`CALIBRATED_FROM`), which converged in seven rounds. A fresh run starts with both on from
  round 1 if the two constants are set to 1. Round 6 moved a clause in a core draft reason (`DraftSuggest.cpp`);
  core tests 294/294.
- 2026-10-29: the 10/10 did not hold. The owner hit a Dear ImGui error box within minutes (a rail search ending on a
  home's *All cells...* row: a SetCursorPos with no item after it), and the title row still showed a status pill. The
  judge had only ever seen twelve still frames. Fixed: the row, the pill (now `w::Status`, dot and word, also the
  start panel's stages and the Selection facts), a blank rail on a search with no match. Guard: every run logs ImGui
  errors, a screenshot run exits 5 on one, the capture reports them, the judge caps the score at 5 while any remains
  and must name the states its shots do not cover; six interaction shots added (`--search`, a new flag).
- 2026-11-08: after the third design pass (heydamir's `unslop`, `docs/design-pass/README.md`), a fresh design-judge run
  `wf_ea9a9f04-ebf`: calibrated and exhaustive from round 1, `MAX_ROUNDS` 12, the judge reads the `unslop` skill too and
  judges flow as well as looks, thirteen more shots (category picker, multi-select, mannequin, doors, multi-cell
  drafts, templates popover, Draft menu, palette, narrow preview, colours by category) and two driven states
  (`tools/devcycle/judge-drive.txt`, removed the same day: the picker with `pot` typed, the Template panel scrolled). The standing decisions
  now say section heads are sentence case and list the third pass's rules. Rounds 1 and 2: 7/10 (14 issues, one
  major: the Doors table drew *interior*/*exterior* over the destination) and 8/10 (7 minors: palette names, a
  half-cut palette row, live inspector tabs with no home, a bare *(1)* on tied drafts, *Show only* over the column
  filters, the bulk Role words, the Doors count); all 21 fixed. Stopped in round 3's capture: the owner ruled that a
  shot list is not using the editor.
- 2026-11-08: the design judge rebuilt (above): testers that drive every feature, the judge over their reports.
  Run id `wf_29afb603-756`, session `d69ea8f9-024f-45eb-939e-9745540a15d7`. Rounds 1 to 5:
  4/10 (63 issues, 7 majors, a crash on *Draft again*), 5 (43, 10), 6 (40, 8), 6 (56, 8), 6 (37, 4); every issue fixed
  each round. Gates added on the way: modifiers in `--drive` from round 2, `failures` held to real blockers from
  round 3, and from round 5 the fixer makes the smallest change and the testers replay earlier bugs (29 of 30 replays
  held in round 5, 14 of 14 in round 6's shell area). Round 6 stopped after its shell tester (2 bugs) on the Opus
  weekly limit; no judge score for it.
- 2026-11-13: carried on by hand, same method (six driven sessions over the rail, both views, the inspector's four
  tabs, the drawer's four tabs, menus, palette, Setup, 165 % UI size, *Draft all homes*, a three-area home; no ImGui
  error in any log). Fixed: round 6's two rail bugs (rows that read alike in *All cells...* and on a narrow rail),
  a garbled separator there, EditorID tails of one character, Enter in the rail search with no row walked to, the
  bulk Role control mute on a master, layers missing from the palette, the Kind column cut after a UI size change,
  people drawn in the mannequins' pink, *Master: none* and a bare form ref for a master in another area, *ignore it*
  for *Off-limits*. Not scored: no judge ran. Not exercised: saving and what follows it (several templates per
  home, the *yours* chip, Save greyed by errors), the native file dialogs, *Export...*, a profile change.
- 2026-11-14: saving, by hand, into a folder of its own (`DOVASTASH_EDITOR_TEMPLATES`, added for this; the instance
  was never written to). Driven: *Save a copy* of a shipped template, two templates per home and switching between
  them, the overwrite and name dialogs, an auto-draft made yours, *Draft all homes* and *Save all...* three times
  (219 files), a rescan in between, a template file with broken entries. Fixed: both rows of *This home's
  templates* marked open after *Save a copy* and the title still saying the shipped file's word; *Saved version*
  missing from the status row after a long save frame; Enter doing nothing in the name field; save dialogs as wide
  as their path; the start panel's *Saved to* showing the drive letter and two Breezehomes reading alike; *yours*
  turning to *draft* on the first change; broken entries of a file passing with *No problems*; every *Save all...*
  backing up and re-versioning auto-drafts that had not changed; the banner offering to save what was just saved;
  and saved auto-drafts feeding the next home scan (The Black Library and Clockwork Castle drafted differently the
  second time: other cells, order and area masters). A double-encoded ellipsis in a width measure went too. No
  ImGui error in any log; editor tests 105 of 105 (8 new, on saving). Not scored: no judge ran. Still not
  exercised: Save greyed by errors (no edit in the window makes an error; a broken file's entries are warnings by
  design now), the native file dialogs, *Save as...*, *Export...*, a profile change.
