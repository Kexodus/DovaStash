# UI council: the hill climb for Dova Stash's UI

How a UI pass is judged and driven to done. It applies to the Prisma page (`dist/Data/PrismaUI/views/DovaStash/`,
`docs/PRISMA-UI.md`). The editor follows the same steps through its `--drive` file instead of the browser kit.

The method extends the judge rounds of December 2026 (rounds 1–31, three GPT judges, one per design-skill lens).
It adds what Theo Browne's T3 Code UI hill climb showed ("Agents Sucked At UI (Until Today)", 2026-12):
- A judge that sees one design alone rates it generously. Put next to the apps it competes with, the same judge
  rates it lower, and the gap to close becomes visible. So the council ranks the page against references.
- Three models from three labs disagree in useful ways. One model with three lenses mostly agrees with itself.
- A judge that knows the target score drifts toward it, so the brief never states one.
- A number a script can compute is better than any vibe. Drive it to zero first, then spend judges on taste.

The `council` skill (`.claude/skills/council`, from t3dotgg/tstack) is the generic form. This page holds the
Dova Stash specifics. AGENTS.md (Council) names the members.

## 1. Programmatic gate: `lint.js`

```
cd tools/prisma-preview/council
npm install          # once: playwright-core
node lint.js         # LINT SCORE n (0 is clean), writes build/council/lint/lint.json
node lint.js --pass=1920x1080   # one of the three passes (1920x1080, 1280x720, nordic); all three are the gate; in parallel, give each its own outDir
node lint.js --selftest         # plants one fault per design rule: each must fire
```

It opens every card and the first states a player reaches, at 1920×1080 and 1280×720 and at a card's 18rem minimum,
with each dropdown and filter list open in turn, and with the manager dragged as wide as the screen, then again in the
Nordic UI theme at 1920×1080, and runs the design flows (a question, a rename, the picker's draft, Esc, Back) step by step.
It counts the design rules' findings (`docs/DESIGN-RULES.md`: `twice`, `echo`, `tipsays`, `noicon`, `mute`, `collide`,
`tile`, `gap`, `twochoice`, `mixed`, `count`, `toast`, `keys`, `slow`, `inplace`, `draft`, `carry`, `esc`, `back`, `gutter`, `steady`) and:
- clipped text (no ellipsis);
- text past the window's edge;
- a sideways scrollbar or the risk of one: the window, an open list or a scrolling box wider inside than out, or a box
  that scrolls up and down (or an open list) without `overflow-x: hidden`. Ultralight draws a bar wherever x overflows
  and measures some skins' fonts a pixel wider than Chromium (Nordic UI's *Displays to fill* list); only the tab bar
  scrolls sideways on purpose;
- overlapping text (not text an open list covers);
- a window off screen;
- WCAG AA contrast over the real backdrop;
- controls under 24×24 px, an open list's rows included;
- a control (a button, a dropdown, a switch) over 2.5× the width of what it holds, stretched by its pane (rows that
  span their list are not controls here; a field's own set width is no stretch). It flags the old role switch's two
  half-pane buttons;
- keyboard focus that starts outside a window or shows no visible change;
- console errors.

One cause found in ten states counts once. **The score must be 0 before a judge round.** A fix that breaks it is
reverted or fixed before the round starts. The lint was checked by planting faults (clipping, contrast, a 12 px
target), so a 0 is a real 0; `node lint.js --selftest` plants one fault per design rule in a real card and fails if
any check stays silent, or fires on the clean card.

## 2. References: `refs.py`

```
python -I tools/prisma-preview/council/refs.py      # → build/council/refs/
```

The references are what the player sees around the page, in game at 1920×1080:
- Nordic UI's inventory, journal, MCM and tween menu, from the FOMOD screenshots in the MO2 downloads (the player's
  own skin). Their big captions are the mod page's annotations;
- the old Dova Stash menus (the UIExtensions lists), from an in-game autotest run.

They are third-party or old captures, so they stay out of git (`build/` is ignored). Add a reference by extending the
lists in `refs.py`. Theme is not the contest: the page stays on its flat brand, and judges compare craft.

## 3. The round

1. Lint at 0, references collected.
2. Write the brief from the last one. It stays short (about 11 KB) and holds the current state only:
   - **Settled designs** with their reasons, instead of a history of declines;
   - **Last round's blockers**, for the judges to confirm fixed;
   - **Changed this round**, the only text that is new each round.
   Use the same task list and output format every round, and never state a target score or say a score is wanted.
3. Each judge drives the page with `council/kit.js` through the player tasks and returns:
   - the **fixed-scale score**: 10 none, 9 polish only, 8 one or two blockers, 7 three or four, 6 or lower more;
   - a **ranking table**: Dova Stash and every reference, 1–10 in eight categories (relevance, hierarchy,
     typography, layout & spacing, color & contrast, consistency, interaction, copy), side by side in one session;
   - **BEHIND**: what a reference does better, with the smallest change that brings it to the page;
   - the tasks, the blockers and up to five polish items.
4. Read every finding against the page yourself:
   - fix blockers;
   - take polish and BEHIND items only when the change removes or folds something, or stays inside the brand;
   - settle a declined item once, with its reason, in Settled designs.
5. Run lint again, take before/after shots, and start the next round with fresh judges.

**Staging** (it saves the slow judges' usage):
- Round 1 takes all three judges, as a baseline.
- After that, Sol runs alone until it scores 9+ and ranks Dova Stash at or above every reference in every category,
  or until every BEHIND item left is applied or settled. Reference scores rise as the page improves (round 3: the
  journal's hierarchy went 9 → 10 untouched), so a one-point gap with nothing actionable left is drift, not work.
- Then Opus joins, and then Muse.
- A judge that has passed rejoins only for the final full round.

**Done** when one full round has every judge at 9+ on the fixed scale, ranking Dova Stash at or above every
reference overall, with every BEHIND item applied or settled. Fight scope creep: once blockers are gone, no rework only to chase a number.

## 4. Records

- Each round's score table goes in the PR description in the `council` skill's format, with a ranking row per
  judge. With no PR, it goes in the final reply.
- For the owner, give before/after shots with short callouts on what changed. The recipe is in
  `docs/design-pass/README.md`.

## 5. Log

| Round | Judges | Fixed scale | Dova Stash vs references | Notes |
|---|---|---|---|---|
| 1 | Sol · Opus · Muse | 8.0 · 9.0 · 9.0 | 8.4 · 8.5 · 9 overall; Nordic tween 9.0 · 8.9 · 9; old menus 5.8 · 4.5 · 5 | Baseline, lint 0. One blocker: the d-pad's Left/Right in the manager didn't cross panes. Fixed with 11 polish/BEHIND items; 7 declined into Settled designs |
| 2 | Sol | 9.0 | 8.9 overall, tied with Nordic tween 8.9; behind on layout (8 vs 9) and copy (8 vs 10) | Round 1's blocker confirmed fixed. 4 polish items applied, 1 settled; a mouse-focused list row lost its divider (found by hand, fixed) |
| 3 | Sol | 9.0 | 9.1 overall, tied with Nordic tween 9.1; within 1 of the best reference in hierarchy, layout, copy | Manager title sizes swapped (the selected thing leads); 3 items settled. Sol's stage passes |
| 4 | Sol · Opus · Muse | 8.0 · 8.0 · 9.0 | 8.9 · 8.1 · 9 overall; tween 8.9 · 8.6 · 8 | Two blockers, one per judge: the bookshelf's Holds count disagreed with its row, and a lone bulk Forget repeated the row's own. Fixed with 7 polish items; 3 settled |
| 5 | Sol · Opus · Muse | 9.0 · 8.0 · 9.0 | 9.0 · 8.3 · 8.8 overall; tween 9.0 · 8.6 · 8.5 | One blocker (Opus): Enter in the manager's rail filter did nothing. Fixed with 11 polish/BEHIND items, among them a plugin list of held names (a title with a comma counted twice); 6 settled |
| 6 | Sol · Opus · Muse | 9.0 · 9.0 · 9.0 | 9.3 · 8.6 · 9 overall; tween 9.1 · 8.8 · 8 | No blockers; round 5's confirmed fixed. Done: 7 polish/BEHIND items applied (Wears keeps the card's width, Change master summaries on one right keyline, Clear categories from three chips, Fill here stacked, Right no longer wraps the chip row, counts kept with their word), the rest settled. Opus's 0.2 gap to the tween has no item left: drift |
