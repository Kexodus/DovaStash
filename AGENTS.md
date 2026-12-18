# Dova Stash — contributor notes

SKSE plugin (CommonLibSSE-NG, SE + AE + VR, one DLL) that auto-sorts loot into containers in any player
home, driven by JSON layouts/templates. **Read `docs/DESIGN.md` first** — it is the spec.

These notes are for every coding agent (Claude Code, Codex, any provider T3 Code drives). `CLAUDE.md` only
imports this file, so project guidance belongs here.

## Layout

| Path | What | Rules |
|---|---|---|
| `src/core/` | Engine-independent logic: form refs, category engine, layout/template schema, keep rules, sort planner | **No CommonLib / game headers.** Pure C++23 + nlohmann-json. Namespace `dova::core`. |
| `tests/` | Catch2 v3 unit tests for `src/core` | Build/run with the `core-tests` preset — no game, no CommonLib needed |
| `src/plugin/` | SKSE plugin: CommonLib adapters, events, input, item moving, UI | Namespace `dova`. Only layer allowed to touch `RE::`/`SKSE::` |
| `extern/CommonLibSSE-NG` | git submodule → `alandtse/CommonLibVR` branch `ng` | Don't edit |
| `dist/Data/SKSE/Plugins/DovaStash/` | Shipped data: `Categories/*.json`, `Templates/**.json` | Must validate against the schemas in DESIGN §6–7 |
| `extern/QuickLootIE/` | Vendored `QuickLootAPI.h` (MIT) from `MissCorruption/QuickLootIE` | Soft dependency |
| `extern/PrismaUI/` | Vendored `PrismaUI_API.h` from `PrismaUI-SKSE/framework` (one patch, noted in the header) | Required (the one in-game interface); included only by `src/plugin/UI/Prisma/PrismaApi.cpp` |
| `dist/Data/PrismaUI/views/DovaStash/` | The Prisma UI page, every in-game menu: `index.html`, `app.js` (Preact + htm, no build step), `style.css`, `lib/`, `fonts/` | Spec `docs/PRISMA-UI.md`; the look follows the design protocol (EDITOR-UX §3.5, root `DESIGN.md`) |
| `tools/prisma-preview/` | The Prisma page in a browser on mock data (`index.html?card=...`) | Not shipped; check every card state here before the game. `council/`: the UI council's kit, lint and reference collector (`docs/UI-COUNCIL.md`) |
| `tools/` | Python helpers (ESM dumper for template authoring; `logo_icon_dds.py` for the master's 64 px icon) | stdlib only |
| `editor/` | Dova Stash Editor (`DovaStashEditor.exe`, **paused / archived — not under active development**): standalone template editor, Win32 + Dear ImGui + D3D11. Design: `docs/EDITOR.md` | **Do not check out, pull from, or build `editor-*` branches/tags unless the user explicitly asks to resume editor work.** Namespace `dova::editor`. Links `dova_core`; no CommonLib. Preset `editor`, build dir `build/editor`, off in other presets (`DOVASTASH_BUILD_EDITOR`) |
| `presskit/` | Nexus page copy (`nexus-*.txt`), images (`nexus/`, `logo/`) and their sources (`src/`, `render.py`) | Same layout as the cmc repo. Description images load from `main` (raw GitHub URLs); rebuild with `python -I presskit/src/render.py --check-gray` |
| `.claude/skills/` | Project skills: `ingame-test`; the design skills `unslop-ui`, `unslop` (heydamir, CC BY 4.0) and `impeccable` (vendored; `PRODUCT.md` and `DESIGN.md` at the root are impeccable's context files, `docs/design-pass/` the before/after shots); and tstack (t3dotgg, MIT: `council`, `sol-loop`, `full-send`, `full-stop`, `file-pr`, `babysit-pr`, `modernize`, `catch-up`, `takeover`, `leaving-pr-comments`), each with a `SOURCE.md` | Apply the design skills to the editor by hand (Dear ImGui, no CSS): the rules they settle are `docs/EDITOR-UX.md` §3.5. Don't run impeccable's launcher, browser checks or hook. Vendored skills stay unmodified: project settings go in this file (Council). Claude loads them as skills; another provider reads the `SKILL.md` as a document |
| `t3.json` | T3 Code project config: icon, thread mode, submodule mode, project actions | See T3 Code below. Change an action here and in that table together |

## Core ↔ plugin contract

The plugin translates game objects into plain structs from `src/core/include/dova/core/Item.h`
(`ItemInfo`), asks core for decisions (`SortPlanner` → list of `Move`s), then executes the moves with
`RE::TESObjectREFR::RemoveItem` on the main thread. Core never performs side effects on the game.

- Form identity everywhere in data files: `"Plugin.esm|0x00ABCDEF"` (local form ID, see DESIGN §6.1) — `dova::core::FormRef`.
- Keywords are referenced by EditorID strings.
- Enum values in JSON use the **enumerator names from `Item.h`** (`"OneHandSword"`, `"Heavy"`, `"Skill"`,
  `"Poison"`, `"Filled"`, `"Bolt"`), parsed case-insensitively. `formTypes` use record signatures
  (`"WEAP"`, `"ARMO"`, `"AMMO"`, `"ALCH"`, `"INGR"`, `"BOOK"`, `"SCRL"`, `"SLGM"`, `"MISC"`, `"KEYM"`, `"LIGH"`).
- Category matcher field names are exactly those in DESIGN §7.1 (`formTypes`, `keywordsAny`, `keywordsAll`,
  `keywordsNone`, `forms`, `formLists`, `plugins`, `weaponTypes`, `armorTypes`, `bookTeaches`, `alchemy`,
  `soulGem`, `enchanted`, `ammo`). Scalar-or-array is accepted for the enum fields.

## Build

```
cmake --workflow --preset core-tests   # configure + build + ctest (no game, no CommonLib)
cmake --workflow --preset plugin       # configure + build the Release DLL
cmake --workflow --preset editor       # configure + build + test the editor
```

Each workflow preset runs the matching configure/build/test presets in order; the single steps still work
(`cmake --preset plugin && cmake --build --preset plugin-release`). Details: `docs/BUILDING.md`.

`VCPKG_ROOT=E:\vcpkg`. Toolchain: VS 2022 Build Tools (MSVC v143), generator "Visual Studio 17 2022".

### Required deployment to Kexodus Skyrim

**Always deploy every successful Dova Stash build and every deployable addition or change in place
over the existing MO2 mod at `E:\modding\Kexodus Skyrim\mods\Dova Stash\`.** This standing user
instruction applies to the main checkout and linked worktrees. The coordinating agent handles
deployment for subagents. A build folder, release zip or AutoTest override alone is incomplete.

- Configure the plugin and editor with `-DDOVASTASH_DEPLOY=ON` and verify `DOVASTASH_DEPLOY_DIR`
  points to that folder. Fresh linked worktrees default to OFF. Worktree tests can use
  `tools/autotest/run.ps1 -Dll <dll>`. Complete deployment even when the test instructions disable it.
- Deploy the matching DLL, PDB and runtime files together. For changes without a relink use
  `cmake --build --preset plugin-release --target DovaStash_deploy` or the editor's
  `cmake --build --preset editor-release --target DovaStashEditor_deploy`. Copy standalone additions
  to their matching mod paths, including console batches under `root/` for Root Builder.
- Preserve player INIs, layouts, saves and unrelated mod files. Check the installed files against the
  intended build and confirm the active profile loads them. A locked DLL can produce only a warning.
  Report any deployment blocker explicitly and never claim the change is ready until verified.

Test game: Skyrim AE 1.6.1170 via MO2 (SKSE, Address Library, Prisma UI, QuickLoot IE, KID installed).

## T3 Code

Threads on this project run in [T3 Code](https://t3.codes/docs). `t3.json` at the repo root is its checked-in
config ([reference](https://t3.codes/docs/t3-json), schema `https://t3.codes/schema/t3.json`). A project
override in T3 Code's Settings wins over the environment setting, which wins over `t3.json`.

Its `scripts` are the project actions, run from the thread details panel, the command palette or a keybinding
on `script.<id>.run` ([keybindings](https://t3.codes/docs/keybindings)). T3 Code types an action into a
terminal at the project root (PowerShell on Windows), so each is one command with no shell chaining:

| Action (`id`) | Command | Notes |
|---|---|---|
| Core tests (`core-tests`) | `cmake --workflow --preset core-tests` | |
| Build plugin (Release) (`build-plugin`) | `cmake --workflow --preset plugin` | Verify deployment in the existing Dova Stash mod |
| Build + test editor (`build-editor`) | `cmake --workflow --preset editor` | Same deployment rule for the editor under `Tools/` |
| Data check (`data-check`) | `python -I tools/esm_dump.py --profile "Dova Stash AutoTest" check dist/Data/SKSE/Plugins/DovaStash` | Shipped categories and templates against the game data; no game needed |
| In-game tests (deployed DLL) (`ingame-tests`) | `pwsh -NoProfile -File tools/autotest/run.ps1 -WaitMinutes 30` | All plans, about 40 min, on the DLL in the MO2 mod folder |
| In-game tests (UI profile) (`ingame-tests-ui`) | the same with `-ProfileName "Dova Stash AutoTest - ui" -AllowNotRun` | The release check on the player's UI stack |
| Package release zip (`package`) | `cmake --build --preset plugin-release --target DovaStash_package` | `build/release/DovaStash-<version>.zip` |
| Clean build output (`clean-build`) | `cmake -E rm -rf build/core-tests build/plugin build/plugin-source build/editor` | `runOnSettle`: frees a worktree's build output when its thread settles |

- T3 Code imports the file's actions, it does not follow them: after a change to `t3.json`, re-import in
  Settings → Projects → Actions (the imported copy is per machine).
- **Threads start in the main checkout** (`defaultThreadEnvMode: "local"`): one mod folder and one game are
  shared, and a plugin build is about 4 GB. Threads in one checkout share its branch, and T3 Code blocks a branch
  switch while one of them runs ([threads](https://t3.codes/docs/thread-sidebar)). Run builds and in-game runs
  one at a time across threads and subagents; `run.ps1` holds a lock and `-WaitMinutes` waits for it.
- **A worktree thread** (New worktree) follows the same deployment rule as the main checkout.
  It gets the submodules (`worktreeSubmodules: "recursive"`; CommonLibSSE-NG needs its
  nested `openvr`; if the checkout failed, `git submodule update --init --recursive`, never a shallow command)
  but no `build/` and no gitignored files, so the first preset run configures from scratch (about 4 min for
  the plugin). `Clean build output` runs on settle only in worktrees
  ([`runOnSettle`](https://t3.codes/docs/t3-json#project-actions-scripts))
  and removes only the four preset build dirs: `build/autotest` and `build/release` stay.
- **Subagents** ([docs](https://t3.codes/docs/subagents)): a provider-native subagent when the child uses the
  thread's own provider and model, `delegate_task` for another provider or model or for a worktree of its own.
  A delegated subagent cannot exceed its parent's permission mode. One agent per coupled area; in-game runs
  are never parallel.
- **Pull requests** opened or pushed to from a thread are linked to it, and the parent thread (never a subagent)
  watches them ([source control](https://t3.codes/docs/source-control#linked-pull-requests-and-watching)).
- `docs/DEV-CYCLE.md`'s Workflow is Claude Code's Workflow tool (`tools/devcycle/`), not T3 Code's
  [Workflows](https://t3.codes/docs/workflows) (Labs, `~/.t3/workflows`).

## Council

The tstack `council` and `sol-loop` skills read their settings from here.

- **Members:** Claude Opus (`claudeAgent`, effort `high`), GPT Sol (`codex`, `reasoningEffort: xhigh`) and Muse
  Wonder (`muse`, `reasoningEffort: high`). Resolve the newest of each with `orchestrator_capabilities`; no Gemini.
  `sol-loop` uses the same Sol.
- Delegates review read-only. Don't edit files they are reviewing while they run.
- **UI passes** use the UI council: a lint at 0 first, then three judges who use the page and rank it against
  reference UIs in game, with the target never stated and Sol running alone until it passes. The method, the
  scripts and the round log are in `docs/UI-COUNCIL.md` (branch `prisma-ui`, `tools/prisma-preview/council/`).
- "Don't commit unless asked" still holds: `full-send` and `full-stop` are the asks that cover committing, pushing
  and (`full-send` only) merging.

## Conventions

- In-game menus are Prisma UI only (`docs/PRISMA-UI.md`; the user's decisions of 2026-12-04 and 2026-12-08). The
  UIExtensions lists, the SKSE Menu Framework panel and the message-box menus are retired; without Prisma UI the
  plugin logs an error and shows "Dova Stash needs Prisma UI".
- **Every UI change passes `docs/DESIGN-RULES.md`**: the user's standing design objections as a checklist (space,
  controls, icons, text, states, motion, consistency), most of them lint findings. Check by using the page (lint at 0,
  `node lint.js --selftest` after touching the lint), not by judging stills. A new kind of objection goes on that list.
- Outside the menus, in-game UI borrows the player's own UI (DESIGN §1 principle 6): QuickLoot IE through its public
  API, and the player's SkyUI icon art in QuickLoot and the world overlay, never a particular skin; plain text
  only. Our art there is the Dova Stash logo as the master's icon
  (`dist/Data/Interface/DovaStash/logo-icon.dds`, a 64 px copy of `tools/logo.dds`, rebuilt with
  `python -I tools/logo_icon_dds.py`) and a marked display's kind icon (`mark-<kind>.dds`, the page's `KIND_ICONS`,
  rebuilt with `node tools/prisma-preview/mark-icons.js` after a change to them); both user-approved.

- C++23, MSVC. Tabs for indentation (matches CommonLib `.clang-format`).
- Logging via spdlog to `My Games/Skyrim Special Edition/SKSE/DovaStash.log`. Shipped default is
  `iLogLevel = 2`; the developer's own MO2 INI keeps 0 (everything) for test sessions.
  New features log state *changes* at debug, never per frame. Plugin only; core returns diagnostics
  instead of logging.
- Never lose an item: when in doubt, don't move it. Unresolvable form refs are skipped and kept in data, never deleted.
- Don't commit unless asked.
