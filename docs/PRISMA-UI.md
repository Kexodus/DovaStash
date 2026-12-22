# Dova Stash on Prisma UI — the one in-game interface

Status: in development on branch `prisma-ui`. Prisma UI is the one in-game interface, VR included (the user's
decision of 2026-12-08). It replaces the old surfaces below (DESIGN §10), which are retired, with no fallback.
Without Prisma UI the plugin logs an error and shows "Dova Stash needs Prisma UI" when a game loads and on a hotkey
tap.

## 1. Why

The in-game UI was four separate surfaces stitched together (all retired 2026-12-08):
- UIExtensions lists, plain-text top-down menus;
- native message boxes, five buttons a page;
- the SKSE Menu Framework panel, ImGui tabs and tables;
- the UIExtensions text box, for naming.

Each one shows what its toolkit allows, not what the moment calls for. A container's menu is a list of 9 verbs
behind 3 levels of "...". The panel is a desk of tabs with explanatory text under every control. One thing is
done in a different place depending on where the player stands.

[Prisma UI](https://prismaui.dev) (SKSE, Ultralight WebKit, SE/AE/VR) renders HTML/CSS/JS over the game. It
removes the toolkit limits. We use it to build one interface that shows only what the current situation needs.

## 2. Principles

These rules come before anything else in this document. `docs/DESIGN-RULES.md` turns them, and the user's other
standing objections, into a checklist with a lint finding or a manual check for each; every UI change passes it.

1. **The situation picks the screen.** What the hotkey found is the context:
   - a container, the master, a display, a mannequin, a bookshelf or a door;
   - nothing, in a home;
   - a home with no setup;
   - an area next to a home.

   The card for that context shows only that thing's state and the verbs that apply to it. Nothing else is
   reachable from it, except the one way out to the whole home (the manager).
2. **No explanatory text.** Labels are nouns, buttons are verbs, state is a value. The UI carries no helper
   paragraphs, no "this will...", no tooltips restating the click, no "Dova Stash:" prefixes, and no "...".
   When something needs a reason, it is one muted line that appears only when that is the case: "Out of reach",
   "Respawns". Every question opens in place at the verb that asked, never as a window of its own (§4.4).
   - **A disabled action says why** (the user's rule, 2026-12-10: "give feedback when a user cannot save something.
     tell them what's missing."). A Save or confirm that can't run yet is dimmed (`Btn`'s `blocked`: `aria-disabled`,
     still pressable), and the reason is its tooltip ("Name the filter first"). Pressing it focuses the first missing
     field and marks it (the warning outline and one short muted line under it, fading in) until it is fixed
     (`useBlocked`, `FlagReason`). Used by the filter builder's Save and Save as template.
3. **State is a control, not a sentence. No buttons unless needed** (the user's rule, 2026-12-08): choosing among
   options, a filter, a setting or a mannequin's dressing, is one dropdown (`Dropdown`: "Kind  All",
   the list opens under it, the page's own since Ultralight draws no `<select>` popup, and never scrolls sideways: a row
   too wide for it ellipsizes; each choice is a row, `--control` tall), never a row of buttons, however few the choices; a yes or no is a switch,
   and so is a choice that comes down to on or off (the user's rule, 2026-12-10: "just make it a switch ... Off or on"). Buttons are for
   verbs. There are no segmented switches (the user's ask, 2026-12-10: "I thought we fully retired the unnecessary wide
   buttons").
   - **Controls size to their content.** A dropdown, a switch, a stepper, a key binding is as wide as its words (or its
     set field width), never its pane's: on a card a choice sits on the rows' keyline as wide as "Restock  Automatic". Rows
     (list rows, verb rows, disclosures) span their list, and a manager pane's card ends on the 40 rem keyline Home and
     Settings keep, however wide the manager is dragged. The lint's `stretch` finding catches a control over 2.5× its
     content's width.
   - A container's role is one switch, **Storage**: on, Deposit and Sort all send it its categories; off is Off (nothing
     is sorted or learned into it; what is inside and its categories stay). A container not in the setup reads off, and
     Storage sets it up. A home has one master and one sell chest (per area), so those are verbs in the foot, not states
     of the switch: **Make master** while there is no master, **Make sell chest** while no other container is the sell
     chest, and on the sell chest **Stop selling** (back to Storage; a sell chest is Storage that sells, so its switch
     reads on and its identity line says Sell chest). The switch (and a mannequin's dressing) is the card's first focus.
   - Its categories are chips you remove with ×, and one **+** adds more.
   - A display in use is a switch.
   - Counts are plain numbers.
   - **Verb icons** (the user's rule, 2026-12-08: less text, more icons): every verb shows its own icon before its
     word, never instead of it (`Btn`'s `icon`, `ConfirmActions`' yes-verb, a question's answers by their word:
     `answerIcon`). One icon per action concept, the same everywhere (list in §3.2). States are not verbs: a
     dropdown's choices (a dressing mode), switches and folds get none. Never a borrowed
     prompt or interaction glyph (Oblivion Interaction Icons were tried on the verbs and rejected).
4. **A menu opens the way it was left** (the user's rule, 2026-12-08). The manager's tab (the hotkey's long press
   opens the last one), the Displays folded kinds (the search bar and its filters start closed, §4.5), the Settings section
   and open disclosure, the template catalogue, the Home part and sales list, and a card's open lists (Learned,
   Routing, per container) and the manager's selection per tab (`sel.<tab>`: the long press opens on the row left) are
   kept in `store.prefs` (`usePref`), saved to
   `SKSE/DovaStash/PrismaView.json` 400 ms after the last change; a value back at its default is dropped. Sub-tasks
   (pickers, forms, questions, solo panels) always start closed. A verb that hands over to a game menu (Open, Browse,
   Dress by hand, a crafting station: `act`'s `close`) keeps where the menu stood; the next open, however long after,
   comes back there, the same view, tab, row and card, focus on the verb that left (the user's rule, 2026-12-10: "when
   exiting menu and going back in, PUT ME BACK WHERE I LEFT OFF"; no time limit since 2026-12-11), unless it asks for
   something of its own (a quick key's tab or part, Settings, the spotlight, a prompt, another home, or a card on another
   thing) or the place is gone: a card's container or display listed in the home when left and no longer listed (the
   plugin pushes the home and its displays before `open`) opens what was asked for, and a manager row gone selects the
   list's first. The lint's `resume` flow checks
   it (Dress by hand from the Displays tab, a changed snapshot, the reopen). Each scrolling pane (the manager's rail and detail
   per tab, Settings per section, a card's body per kind) opens where it was scrolled (`scroll.<where>.<pane>`, restored
   once its content is there, up to 1.5 s). The wheel scrolls three times Ultralight's step, at least 90 px a notch.
5. **One component per thing, everywhere.** The container card the hotkey opens is the same component as the
   manager's detail pane. Learn it once.
6. **Keyboard, mouse and gamepad are equal.**
   - Every card works with arrows, Enter and Esc.
   - Number keys run the verbs (Retrieve, in the manager, has none).
   - Typing that loses its field (a render takes it away or moves the focus) is still typing (`strayTyping`): a letter
     or digit within 0.8 s of the last key typed into a text field is no tab letter or verb number, and goes on into
     that field while it is there. A click, Tab, an arrow, Enter or Esc ends it (DESIGN §11.4).
   - Esc (gamepad B) is the one key that closes menus; with the mouse, the **X** in the window's head does the same
     (the hotkey card's top right corner, the manager's head; a card inside the manager has none, and first focus
     never lands on it). The Dova Stash hotkey starts quick-key chords and long presses
     (DESIGN §11.1), so while the page is open it does nothing of its own; a hotkey on a menu key (Enter, Space, Tab, an
     arrow; d-pad, A) keeps that key's menu job.
   - Esc closes what is open inside the window first (a picker, a form, a question, an open fold), then the whole
     menu, from the manager too. Gamepad B goes back one step (from the manager, to the card it opened from).
     In game the plugin forwards Esc (`{t: "escape"}`; Prisma UI's focus menu keeps the key from the page), and the
     page ignores its own Esc key there; a browser preview uses the key.
   - Hover help: any control with `data-tip` (Toggle, a Dropdown choice, Row, Btn, KeyBind, Fold take a `tip`) shows it in one
     floating label after 350 ms, kept inside the window its control is in (`placeTip`): centred under the control,
     slid sideways to fit, above it when there is no room below, never wider than the window; only a window too short
     for it lets it use the screen's height, and it never leaves the screen (the lint's `tip` check shows every tip
     and measures it). One line where it can be. Mouse only, never on a gamepad. Every setting, every choice of a
     dressing dropdown, the *Use as storage?* switch and the setup controls (role verbs, fill modes, folds, template and keep-rule verbs) have one, held in
     one `TIPS` table. A tip says what the control does and when it applies, never the label again; buttons whose label
     says it all (Remove, Rename) have none; Back's names where it goes ("Back to categories · Esc").
   - **Back** (the user's rule, 2026-12-10: "when moving from one sub menu to another, it makes sense to then have a back
     button"): a view that takes the place of the one before it, rather than opening under its trigger, has a Back
     (`BackBtn`): the `back` arrow and the word, at the right end of the view's head line (the card's title row, before
     the X: Setup's Other ways, Change master; the heading of a keep or restock picker; the filter
     builder's name line). Its tip names where it goes ("Back to categories · Esc", "Back to Keep on player & restock · Esc"). Back,
     Esc and gamepad B do the same thing there: the view before comes back as it was left (search, folds, ticks, scroll),
     focus on what opened this one. A first step from a card (a picker under its +, a question, a form) has no Back: its
     way out is Done, Cancel (×) or Esc. Back is never a ×; the lint's `back` finding checks the arrow and the tip, and
     its flow walks the picker, the builder and Back.
   - Gamepad A/B map to accept/cancel (Prisma's `controls` events), and the d-pad moves focus.
7. **Cheap to draw.** Prisma renders on the CPU, so the UI uses no blur, shadows, gradients or filters. It keeps
   the brand's flat black, white and gray hairline look (EDITOR-UX §3.1). Colour marks state only: ok, warn,
   error, and a category's mark: the player's own icon for it (§3.2), or its colour dot when there is none.
   - The page takes the editor's tokens and the design protocol the repo's design skills settled (`unslop-ui`,
     `unslop`, `impeccable`; EDITOR-UX §3.5 and the root `DESIGN.md`). The in-game scale starts at a 4 px grid,
     36 px controls and list rows, 24 px card insets, and 28 px category chips at 1600×900. Jost stays readable
     at game-viewing distance, with plain tabular counts and category marks: the player's icons (§3.2), else colour
     on 6 px dots.
   - A chosen state is paper text with a 2 px underline; nothing is filled white.
   - **Buttons** (the user's ask, 2026-12-08: "buttons, prompts should take up less space and be more in line with
     how rows and items are displayed"): a button is a list row. Every one has a row's height (`--control`, 2.25 rem),
     type and inset (`--pad`), no frame and no fill; it hovers (`--bg2`) and takes the focus ring (`--accent`) as a rail
     row does, and its icon leads its word. Sizes are rem tokens on `:root` (`--control`, `--pad`, `--gap`,
     `--key-pad`), so the Size setting scales them all; px only for hairlines. Three kinds:
     - **verb** (`Btn`): icon and word; a number key hangs in its top left corner (`--key-pad`). On a card the keyed
       verbs hang their keys left of the keyline, so the icons line up with the title, as a numbered list's;
     - **verb row** (`.verb-list`): a card's verbs one under another, full width, in key order (the home card; Setup's
       ways; any card foot with two verbs or more), a count or a price at the row's right end;
     - **icon** (the window's X, a stepper's − and +, the + after chips, a search field's filters): the icon alone,
       square.
     The primary verb (`.primary`, the card's first focus) is the same size; only its word is paper-white and medium.
     There are no big verbs and no filled ones. Frames belong to fields (`.field`, `.search`, `.dropdown-trigger`, a
     key binding), which share the row height. A question's answers (`ConfirmActions`, the question window) are
     verbs on one line under it, on the text's keyline.
   - Fonts ship as fixed weights (`Jost-Regular`, `Jost-Medium`, cut from Jost's variable font). Ultralight lays a
     variable font out with wrong advances, so the letters run into each other in game while a browser shows them
     right: the preview cannot catch this.
   - **Motion** (the user's rule, 2026-12-08: "smooth fade in out transitions, around half a second at most for every
     UI event"): everything that appears fades in and everything that goes fades out, opacity and a few px of
     transform only, on `--ease`: 120 ms for hover and state, 150 ms for lists, tips and chips (lists and tips leave in
     120 ms), 180 ms for content in place (pickers, folds, inline questions, disclosures; 150 ms out for a question row),
     200 ms for a tab's pane or another rail row's detail (a cross-fade), 280 ms for a window's rise, 180 ms for the
     page and a question window going. A close is final at once: focus, Esc and clicks move on, and only a still copy
     of what went fades where it stood (app.js "Exit fades": `options.unmount` copies the leaving node into a
     `.ghosts` layer, no clicks, no tab stops, clipped to its window). Reduced motion keeps the fades only, at 100–120 ms.
8. **Never lose an item.** This is unchanged. The UI only calls Controller actions, which re-validate the cell and
   the refs (AGENTS.md "Core ↔ plugin contract").

This doc retires principle 6 of DESIGN §1 ("borrow the player's UI mods; no in-game art of ours") for the menus.
That decision is the user's (2026-12-04): everything moves to Prisma UI. The player's own UI mods still draw what
is theirs:
- the real ContainerMenu (Open, Dress by hand);
- QuickLoot IE's info bar;
- the activate prompt.

Dova Stash never draws item lists of its own.

## 3. Architecture

```
 hotkey ─► Controller::OnHotkey (unchanged context routing)
              │  UI().OpenContainerMenu / OpenMasterMenu / OpenSetupPrompt / OpenDisplayMenu / ...
              ▼
        PrismaStashUI : IStashUI        (UI/Prisma/PrismaStashUI.cpp)
              │  focus the models on the target, then Host::Open({kind, ref, cell})
              ▼
        prisma::Host  (one PrismaView)  (UI/Prisma/PrismaHost.cpp)
   C++ ──dovaReceive(json)──►  views/DovaStash/index.html  (Preact + htm, no build step)
   C++ ◄──dovaSend(json)─────  {t:"act", a:"toggleCategory", ref, pattern}
              │
              ▼
        prisma::Dispatch (UI/Prisma/PrismaActions.cpp) ─► Controller::* (re-validates) ─► models rebuild ─► push
```

- **One view.** Prisma asks for one PrismaView per plugin. Cards, the manager, questions and toasts are states of
  one page.
- **The models are the source of truth.** `PanelModel` (HomeSnapshot), `DisplaysModel` and `ArmorSetsModel` are
  already plain data built on the main thread. The retired ImGui panel drew them. Prisma serializes the same
  snapshots (`UI/Prisma/PrismaJson.cpp`), so the data stays the same while the drawing is replaced. AutoTest's
  panel checks keep working unchanged.
- **Push, serial-gated.** A model rebuild bumps its serial. The host sends a snapshot only when its serial
  changed, and only while the page is open. Open sends everything.
- **Threading.** Prisma ≥ 1.1 calls back on the main thread. Every `dovaSend` is still re-queued with
  `SKSE::GetTaskInterface()->AddTask`, so a Controller action never runs inside Prisma's callback (a re-entrant
  `InteropCall`).
- **Focus, no pause.** Every surface (a card, the manager, the spotlight, a question alone) takes the input with
  Prisma's `Focus(view, [UI] bPauseGame)` (`Host::TakeFocus`), off by default: the world keeps running while the page
  takes the keys and the cursor (Prisma's focus menu: no walking, attacking or Favorites; the hotkey, quick keys and the
  world icons stand down). A keyboard key pressed while the page has the input is the page's alone to its release: the
  plugin blanks it for the game and every other mod (DESIGN §11.4), so typing fires no other mod's hotkey. Unpaused, `Host::Guard` closes the page, as Esc does, when combat starts, the player dies
  or changes cell, a load screen, dialogue or script message box opens, or the card's target unloads (DESIGN §10.1b);
  it also applies the switch to an open page.
- **Required.** Prisma UI is the only menu interface. No PrismaUI.dll means no menus: the plugin logs an error and
  shows "Dova Stash needs Prisma UI" when a game loads and on a hotkey tap. Quick keys, auto-sorting, QuickLoot IE
  and the world icons work without it.

### 3.1 Protocol

C++ → JS: `window.dovaReceive(json)`

| `t` | Payload | When |
|---|---|---|
| `init` | `hotkey {code, name}`, `gamepad`, `version`, `scale`, `layout` (where the windows were left), `prefs` (what they showed, §2) | DOM ready |
| `theme` | `enabled`, `colors {isLight, bg, bg1, bg2, bg3, line, text, muted, dim, accent, onAccent, onAccentMuted, onAccentLine, warn, err, scrim}`, `font {name, scale, regular, medium?}` | DOM ready and when `bMatchGameUI` changes |
| `home` | HomeSnapshot (§4) | serial changed |
| `displays` | DisplaysSnapshot | serial changed |
| `global` | GlobalSnapshot: settings, every home's keep rules, templates, diagnostics, key clashes; `keyArt {"<SKSE code>": svg}`: the player's button art for the hotkey, the gamepad hotkey, Enter and A (§4.5) | built and after a settings change |
| `icons` | `svgs[]` (each distinct icon once) and `of {"<category id>" \| "*": index}` (§3.2) | once per page load, before the first snapshot |
| `sets` | armor sets with coverage, plugin and piece names | mannequin card or manager open |
| `open` | `ctx {kind, cell, ref?, area?, template?}`; kind `spotlight` is the search over the game (§4.5) | hotkey, search chord |
| `close` | — | the game closed it (load; the guard: combat, death, cell change, a game menu, the target unloaded) |
| `toast` | `text`, `icon` (a `UI_ICONS` name, `ui::NoticeIcon`), `failed`, `idle` (nothing done) | every `Notify` |
| `banner` | `data`: `{signature, home, lines[], hotkey {code, name}, gamepadHotkey}` or `null` | persistent unfocused HUD warning banner for active home category issues (`Host::SetBanner`, §4.3a) |
| `ask` | `id`, `text`, `buttons[]` | Controller questions (sell, suggestion, area) |
| `captured` | `code`: the press a key binding waited for (`capture`), a scan code, a mouse button (258-263) or a gamepad button (266-281) | the next press while a binding waits |
| `held` | `code`, `down`: the hotkey or the quick-key modifier went down or up (`Host::HeldKey`; the page's chords, §4.5 *Naming a key*) | while the page is open |
| `filterPreview` | `seq`, `items`, `names[]` (the first few); with a `ref`: `lines[] {name, count, from, comes, icon, why?, beats?}` (at most 50), `icons[]` (SVGs, `icon` indexes them), `comes`, `stays`, `more` | answer to `previewFilter` (§6): what the filter being built takes in this home, and the backtest for that container |

JS → C++: `window.dovaSend(json)`

| `t` | Payload |
|---|---|
| `ready` | — |
| `close` | — |
| `act` | `a` + arguments (§6) |
| `answer` | `id`, `button` (index, or `null` for dismissed) |
| `refresh` | `what: "home" \| "displays" \| "counts" \| "sets"`; `rescan` (displays), `all` (sets) |
| `layout` | `layout {card \| manager \| ask: {x, y, w?, h?}}`: saved to `Documents/My Games/<edition>/SKSE/DovaStash/PrismaLayout.json` |
| `prefs` | `prefs {key: value}` (§2): saved to `SKSE/DovaStash/PrismaView.json` beside it |
| `capture` | `on`, `pad`, `keysOnly`: a key binding waits for a press (or stopped waiting); the plugin's input sink sends the next one back as `captured` (DESIGN §11 *Binding*) |
| `typing` | `on`: a text field has the keys (true) or no longer has them; sent on a change, from focus moves and renders (a close ends it). With Typing Mode the plugin opens or closes `DovaStash_Typing` (DESIGN §11.3) |

Refs travel as `"Plugin.esm|0x00ABCDEF"` (`core::FormRef::ToString`) and cells as numbers.

### 3.2 Category icons

A category shows the icon the overlay and QuickLoot show for it, drawn from the player's own UI mods, not from art
of ours:
- **Which icon:** `icons::ForCategory` (the category's `icon`, else its nearest ancestor's; `"*"` is SkyUI's
  `inv_all`), in the SWFs the player's `skyui/config.txt` names (`icons.item.source`, `icons.category.source`). A
  mod that replaces a SWF (THICC, I4 icon packs) wins the way it does in SkyUI: the file is read through the game's
  resource reader, a loose file over the archives. The icon's `color` tints it, RGB replaced and alpha kept, as SkyUI
  does.
- **Conversion:** `core::SwfMovie` (`dova/core/SwfSvg.h`) turns the frame label into SVG at runtime: shapes,
  sprites, gradients, line styles, colour transforms and clipping, in the stage's 128 × 128 viewBox. The plugin
  inflates CWS files with zlib. Each SVG is cached per (source, label, colour). A failure is logged once at debug.
  Animated icons play as they do in SkyUI: a sprite on the frame that keeps playing in Flash (more than one differing
  frame, no `stop()` on its first) becomes one group per frame, shown in turn by a discrete SMIL `display` animation
  at the SWF's frame rate (at most 240 frames; looping, or once and holding when a later frame stops it). Without SMIL
  the first frame shows, and an animation over the 1 MB cap is drawn as that still frame. The Flash surfaces (overlay,
  QuickLoot, lists) animate such sprites by themselves: `gotoAndStop` stops only the icon SWF's root.
  The page re-sends the icons when the player picks other SkyUI icons in game (`Host::IconsChanged`).
- **Held items:** what a display holds shows the icon the player's inventory shows for it
  (`icons::ForInventoryItem`: the player's `InventoryInjector/*.json` rules over `core::SkyUIDefaultIcon`, a cuirass,
  boots, a sword, in the configured item SWF, uncoloured under SkyUI's `icons.item.noColor`), else its category's. The `displays` message carries them as
  `itemIcons` (each SVG once) and a row's `holdsIcons` (indexes beside `holdsNames`, -1 for none): the Holds and
  Wears lists and the rail's pills.
- **Sell chest, at runtime:** its composed icon is built each session from whatever SWFs the player's SkyUI config and
  mod order give (the "All" icon and the gold), and again when the icons are re-sent; nothing is baked in, so a
  changed UI stack needs no patch.
- **Display kinds (our own icons):** the game has no icon for a weapon rack or a mannequin, so the display kinds use
  Dova Stash's (`KIND_ICONS` in `app.js`), in the press kit's line style (`presskit/src/icons`: square caps, mitred
  joins, outlines with solid cut-outs) redrawn on a 32 grid for list size: weapon rack (`displays.svg`), mannequin
  (`mannequin.svg`), wall mount (item plaque: a plaque on its nail, a dagger across it), display case, uniques (a cut
  gem), bookshelf. Each sits on a soft tile beside its kind's name, on the Displays rail's headings and in the Kind
  filter (a choice without one keeps the slot). Inline SVG: lines are `currentColor` (`--muted`, `--text` on hover)
  and cut-outs the tile's colour (`--bg2`, `--bg3`), so the player's skin colours them like everything else.
- **Verb icons (our own, §2.3):** `UI_ICONS` in `app.js`, the same style on the same 32 grid, no tile behind, in the
  button's text colour (a red one `--err`, a disabled one `--dim`). Beside
  a word they draw with a 2 stroke, matching Jost's stem; a wrapping verb's
  icon sits on its first line. One icon per concept:
  - `deposit` (an arrow into an open box): Deposit, Return to stash, Empty to master; `retrieve` (out of it): Retrieve, Recover contents;
  - `sort` (three arrows into a three-bay chest, `auto_sort.svg`): Sort all; `restock` (a potion, an arrow up): Restock;
  - `open` (a chest, lid up): Open, Open ‹master›, Look inside; `sell` (a septim): Sell, Make sell chest;
  - `undo`: Restore name, Buy back; `rename` (a pencil): the pencil after a name (§4.4); `done` (✓): Save, Save name, Yes; `close` (×):
    Cancel, No, Clear (filters); `back` (←): Back;
  - `master` (the logo's mark, as the rail marks the master): Make master, Make ‹x› the master; `home` (the
    longhouse, `any_home.svg`): Manage home; `swap` (⇄): Change master, Change category;
  - `remove` (−, add's opposite): Remove from setup, Remove; `forget` (`remember`'s bookmark struck through): Forget,
    Forget unused, Forget ‹n› learned (not −: Remove from setup stands on the same card); `clear` (an eraser):
    Clear categories, the icon after a chip row's + and its question's verb, Clear all (declined suggestions) (not − or
    ×, which take one chip off);
    `off` (the power sign): Turn off, a key binding's Off; `add` (+): Add to ‹home›, Add back, Use n more;
  - `fill` (an arrow down onto a rack's board): Fill now, Place ‹item›; `takeDown` (up off it): Take down;
  - `hanger`: Dress by hand; `dress` (a cuirass): Redress, Use ‹set›; `remember` (a bookmark): Keep outfit,
    Use outfit;
  - `template` (the template page, `templates.svg`): Use, Use ‹template›, Reapply; `share` (an arrow leaving a
    chest, `export.svg`): Save as template; `hide` (the eye struck through): Hide;
  - `restore` (the clock turned back): Restore backup, Restore last setup; `reset` (the arrow alone): Reset setup,
    Reset settings, Put back; `refresh` (two arrows chasing round a ring): Look for displays again (an icon button);
  - filters (DESIGN §7.3): `tune` (three sliders, solid knobs; not a funnel, which reads as filtering a list's
    results, 2026-12-10): the category picker's Advanced; `tag`: the filter's name field;
    `beats` (a pin): Beats learned; `trash` (a bin): Delete filter (a filter is gone, not taken off; only once unused);
    `unlink` (a chain link broken in two): Remove from here (taken off one place, the filter kept); `chest` (a chest,
    lid over body): a container among a filter's places in Settings › Custom filters; the custom-filter badge (two
    small sliders on a filter's mark, §3.2) is a mark, never a verb; the builder's
    row out is `remove`, its row in `add`, its Save `done`, its tree pencil `rename`. Alone (no word) they are icon
    buttons (`IconBtn`, `.btn.icon`: square, a row high, named by their tooltip).
  - toasts (§4.3) lead with the icon of the verb they report, from this list; two state marks are theirs only, never
    on a verb: `warn` (the mark in a triangle): every failure, and a warning; `info` (i in a ring): a notice with
    nothing more fitting.
- **Protocol:** the host sends `{t: "icons"}` once per page load (`PrismaJson::IconsJson`), each distinct SVG once.
  The page keeps each as an `<img>` data URI. Ultralight draws SVG images, and an image keeps its gradient and clip
  ids to itself.
- **Fallback:** a category whose icon has no SVG keeps its colour dot. That covers a missing SWF or label, an empty
  frame, bitmap art (some single-icon I4 packs), LZMA SWFs, and anything else the converter does not draw. The
  page shows no icon until `icons` arrives.
- **Size:** marks sit in a fixed slot so rows never jump: 24 px in lists, 20 px in chips and the rail. A dot sits
  centred in the same slot. In the category and keep pickers' trees an icon always shows, its group's too (a filter, a
  category with no icon of its own: the user's "Missing icons here", 2026-12-11); only a colour dot that repeats its
  group's is left out. Retrieve's open groups still leave their mark to the group (below), and a display's picker
  shows marks only when they differ (a filter's always). A picker row is one line: a long name ends in an ellipsis and
  shows whole as its tip on hover (`cutName`; never a tip that repeats a name in full).
- **Names:** a rail mark stands without its category's name, so hovering one shows the name ("Light Armor"); the
  master's mark is the Dova Stash logo ("Master") and a sell chest's SkyUI's "All" icon with the gold icon as its
  badge, half size in its bottom-right corner (`icons::SellIcon`, `@sell` in the `icons` message, composed by
  `core::ComposeBadgeSvg`; "Sell chest"). Marks beside
  their name (chips, pickers, lists) show none. A keep rule naming one item shows that item's own icon, as its inventory
  shows it (`icons::ForInventoryItem`: Gold's septim, a lockpick, a torch; home `keepIcons` {ref: index into the home's
  `itemIcons`}), the chip and its search result alike; only an item with no icon at all falls back to its category's
  (the plugin classifies it: home `keepCategories`), since a broad category's icon (misc.clutter's) misnames it.
- **A player's filter** shows the icon most of its items wear in their inventory (DESIGN §7.3): the I4 icon
  (`icons::ForInventoryItem`, the player's `InventoryInjector/*.json` rules over `ForItem`) of a strict majority of the
  stacks it takes, worked out on arriving in the home, when the menu opens and after a filter is saved or deleted
  (`sort::RefreshFilterIcons`), else its group's, else (under no group) its first Category test's
  (`icons::ForCategory`); with none, the page draws the sliders (`tune`, muted) in the slot, as it does for the
  *Filters* group, so every filter row and chip has a mark.
- **The custom-filter badge** (the user's ask, 2026-12-11: "an icon that indicates that said thing is a custom
  filter"). A saved filter's mark, its own icon kept, also wears two small sliders at its lower right (`FilterBadge` in
  `Mark`, so every place a mark shows has it: chips, picker rows, keep, never and restock chips, display choices, the
  rail, search results, Settings › Custom filters), with the tip *Custom filter*. Drawn on the 32 grid at 0.6875 rem
  with the stroke doubled (3) so it reads at the icons' weight, in the row's own text colour (a selected row's too):
  a kind of thing, never a warning colour. A chip or choice list that leaves its marks out when they are all alike
  keeps a filter's. A filter that wears the sliders itself (no icon of its own) gets no badge: its mark says it
  already. A filter that no longer exists, like a category that
  matches nothing in this load order, wears the amber warning mark instead, its chip warned; a rail row shows one such
  mark at most, its tooltip giving the reason.

### 3.3 Adaptive UI skin theming and font

When `[UI] bMatchGameUI = true` (on by default; live-toggleable under Settings → Menus), Dova Stash adapts the Prisma
page to the player's installed UI reskin and font mod at runtime (no per-mod patches or hardcoded mod lists):
- **Colours (`core::AnalyzeSwfVisuals` + `core::BuildSkinTheme`, `UI/Prisma/PrismaTheme.cpp`):** reads the player's
  active UI SWFs (`Interface/skyui/inventorylists.swf`, `itemcard.swf`, `configpanel.swf`,
  `Interface/messagebox.swf`, `listmenu.swf`, `LootMenuIE.swf`, loose files over BSAs) and walks their exported UI
  sprites with `PlaceObject2`/`PlaceObject3` colour transforms applied (ignoring invisible hit-area placeholders and
  RPG stat/charge meter bars).
  Samples vector fills (including `StateNewStyles`), strokes, `DefineEditText` colours, and embedded bitmaps
  (`DefineBitsLossless`/`2` via zlib and `DefineBitsJPEG2`/`3` via Windows WIC) to synthesize a WCAG-contrast-enforced
  CSS variable palette for both dark skins (Nordic UI, Dragonborn UI, Dear Diary Dark Mode, Untarnished UI, Edge UI,
  SkyUI) and light skins (Dear Diary parchment).
- **Font (`core::ParseFontConfig` + `core::ParseSwfFonts` + `core::BuildTrueTypeFont`):** reads
  `Interface/fontconfig_<lang>.txt` (from `sLanguage:General`) or `Interface/fontconfig.txt`, resolves
  `$EverywhereFont` (400) and `$EverywhereMediumFont` (500, when distinct), locates the matching `DefineFont2`/`DefineFont3`
  tag in the listed `fontlib` SWFs, and compiles its quadratic Bezier glyph outlines, metrics, and kerning directly into
  a static TrueType `.ttf` delivered via `@font-face` data URI with `"Jost", sans-serif` as per-glyph fallback. Gentle
  cap-height normalization (`--font-scale`, clamped to `0.85..1.18`) keeps 36 px controls balanced across condensed and
  wide typefaces. Every `font-size` in `style.css` is a rem times `--font-scale` (secondary text included, so a
  small-drawing game font never shrinks *Manage home* or a key hint alone), and none is under `0.9375rem` but the
  number key: a button's key is a bare muted digit in the very top left corner, at three quarters of that (subtle
  but readable; the verb leads). A keyed button pads its left to clear it (`--key-pad`). With a gamepad the keys hide
  and so does the pad.

Turning `bMatchGameUI` off reverts immediately to the bundled monochrome Jost styling.

## 4. Screens

### 4.1 Context card (the hotkey)

A vertically centred column on the right, sized to what it shows (the user's ask, 2026-12-10: "the menu is still too
big compared to what its showing"; it was a fixed 27 rem). Its width is its widest line: the title with the logo and
the X (a name wraps past 18 rem rather than widen it), a verb row with its count, the foot's widest row; notes and
reasons wrap at that width instead of setting it. At least 18 rem (276 px at 1920×1080, Size 100: the home card's
1 to 5 with *Sell 14 items · 862 g*), at most 34 rem; its height is its
content, with no band above the foot. While a card is open it never narrows (`Win` holds the widest it has been as its
min-width): a picker, the filter builder or a question may widen it, up to 34 rem, and it keeps that width after they
close, so nothing jumps; the next card starts over. A width the player saved by resizing (§4.2 Windows) wins; the
grip's minimum is 18 rem. Its insets follow the rows: 1.25 rem at the sides, 1 rem above the title, 0.75 rem between
the head, the rows and the foot. Measured at 1920×1080 in the Nordic preview: home 18 rem × 294 px (27 rem × 321 px
before), container 25.2 rem, display 20 rem, plaque 23.9 rem, bookshelf 18.7 rem, setup 18 rem, mannequin 18 rem (34 rem
while its three verbs stood on one line).
The cards leave the crosshair and the thing the player looks at visible. Their parts, top to bottom:
- the title, the thing's own name in the Jost heading;
- one muted line of identity (area · role);
- the state controls;
- its verbs, in the foot: one verb sits beside **Manage home**; two or more stand one under another, a verb row each
  (§2, Buttons: the master's `.verb-list`, the same rows and spacing), in key order with the one that loses something
  (Remove from setup, Return to stash) last, and Manage home under them at the right (the user's ask, 2026-12-10: "open
  and remove from setup should both be new line listed like how options in the master chest are"). The foot is a
  column, so its width is its widest row: a card no longer widens as a verb comes or goes (Storage off brought Remove
  from setup in beside Open and Manage home, 15 px wider). The home card's verbs are its body's verb list.

**Container (sorted)**

```
End Table ✎                                Upstairs
Storage                                        (●)   (on: Storage; off: Off)
● Potions ×   ● Poisons ×   +  ⌫
─────────────────────────────────────────────
1 Open                                 Manage home
```

**Container (Off)**: two verbs, so a verb list

```
End Table ✎                                Upstairs
Use as storage?                                ( )
─────────────────────────────────────────────
1 Open
2 Remove from setup
                                       Manage home
```

- A category suggestion never shows on the card or the rail: it is asked once, as a question, when the container
  closes (§4.4).
- What it learned, its item bindings and its declined suggestions show only in the manager (§4.2).
- A container that isn't set up shows the *Use as storage?* switch (off) and **Manage home** alone (Open and the name's pencil come
  with a role): switching **Storage** on opens the category picker, whose exit is **Cancel** (a ×) until a category is ticked. So
  does Storage on an Off container with nothing to route. The switch reads on while that picker is open; nothing is saved
  until ✓ applies the ticked categories (it sets the container up, then binds them), so Cancel, Esc, switching it off or
  another role drops it and the container stays as it was. Turning off an existing storage container asks in place
  before stopping sorting and learning. Its contents and categories stay. **Make sell chest** (after Open, with its number) shows only
  while no other container (in the same area) is the sell chest: like the master, it is changed from the sell chest's
  own card, by **Stop selling**. **Make master** shows only while the home (or that area) has no master. **Remove from
  setup** shows on the card only for a container set Off; otherwise it is the manager's, whose detail reads *Not set
  up* beside the name of a container without a role.
- **Add category**, a + after the chips (the user's rule, 2026-12-08: less text, more icons; its name is its tooltip and
  screen-reader label, as for every chip row's add trigger: Add category, Add keep rule, Add never-keep rule, Add
  restock target), opens the category picker under the chips, the rest of the card staying where it is (the user's
  rule, 2026-12-08: a picker expands below what opened it, never as a window of its own): the chips and the + give way
  to a search field and the category tree. The picker's exit, **Done** (a check; **Cancel**, a ×, while nothing is saved
  yet), is an icon at the search field's right end, after Advanced, never a mark on a line of its own (the polish pass,
  2026-12-08); a picker without a search field (a display's choices, Everything alone) ends its list with it as a row,
  its icon and word, as the fill menu ends its list.
  The picker is a draft (the user's rule, 2026-12-10: "selections ... should only apply when 'checked' via the check
  icon"): ticking, unticking, a tri-state group, Everything, Only and a filter change only what the picker shows, and
  nothing is sent. While the ticks differ from what is saved the check is **Apply** (lit in the accent; tooltip *Apply
  changes · Ctrl+Enter*) and **Discard changes** (a ×; **Cancel** for a role waiting for its first category) fades in
  before it (at a list's end the two share the last row, Apply first). Apply sends the whole change in one action
  (`changeCategories` / `changeDisplayCategories` with `add` and `remove`, one save) and closes the picker; Discard
  changes, Cancel, Esc and closing the card drop it, and with nothing changed the check is **Done** and only closes. No
  question asks first: nothing is lost either way. **Ctrl+Enter** anywhere in the picker presses the check; Space
  toggles a row, Enter (A) on the check applies. A chip's × still removes that category at once. The tree opens folded, groups only, each opened by its chevron (by mouse) or
  Right / Left on the group's row (none opens on its own; opening one folds the others that aren't above it), and a search
  shows what matches and the groups above it as plain labels (not every child of a matching group) (a chosen group that covers a match shows as its checked
  option, so it can be unchecked in place). **Everything** comes last, after the groups; once chosen it is the
  picker's one row (every other would be *Included*), and unchecking it brings the tree back with the search cleared. A chosen
  tree checks like any tri-state tree: everything inside a checked group shows checked. Unchecking one category inside
  it puts the group's other categories in (down the path to it, for a deeper one), then takes the group out, so the
  container never has none on the way; the category and anything saved inside it go too. Checking the last unchecked
  category of a group puts the group in and its categories out. A search with
  one result that nothing chosen covers shows that row alone, without the groups above it; a chosen group shown only
  because it holds the matches is a label marked *· chosen* (unchecking it there would take the whole group off for a
  narrower search), and its matches under it are checked, each unchecked in place as above. The display picker keeps
  its **Only** rows (a display's choices are not a full tree: "Only Skill books" narrows Books). Search results line up with the search field, without chevron slots. Toggling a row keeps focus on it. Chosen categories are checked; a group holding
  chosen categories shows a mark and can still be chosen whole; the ones a wider choice covers show checked. The picker shows no stock counts (those are Retrieve's), and the chips hide while
  it is open. On the closed card a chip a wider one covers (Skill books under Books) is not shown, and the + hides when
  every choice is chosen or covered (Everything, All books): that chip's name opens the picker and its × clears it.
  A chip's name is text; only its × removes it, and focus moves to the next × or the +. Only "*" and a
  "<id>.*" cover another choice: an exact id saved beside its group ("books" with "books.*") keeps the group's chip,
  and removing it shows the exact one. A group's learned count shows
  only where its categories don't already show the same number. Retrieve and the
  keep-rule picker fold the same way.
- Down from a category search enters the first available choice. Up from that row goes back to the field.
  Tab still reaches the toolbar. The d-pad follows the same row order.
- **Advanced** is the sliders (`tune`) at the right of the category picker's search field (DESIGN §7.3), and the same in
  every picker that chooses items (the user, 2026-12-11: "Advanced filtering should be available everywhere when
  relevant"): the keep rules' Keep, Never and Restock pickers (in their search field; while the builder shows, the
  list's own Back gives way to the builder's, and Save closes the picker with the new filter added once the plugin has
  saved it, `useAdoptFilter`: Keep all of it, Restock at 1 with its number open) and a display's or mannequin's
  choices (at the end of the picker's last row, beside Done; the builder takes the choices' place, seeded from the
  display's ticks, else its first choice; a new filter is added once the display's choices offer it, core
  `DisplayCategoryChoices`). Saved filters show in each with their icon and pencil (under their group in a tree, after
  their group's categories in a display's list). A rule or chip whose filter is gone reads "Journals (missing
  filter)" with the warning look, its tip `missingFilter`; it stays until the player removes it.
  It turns the picker into the filter builder in place: the search field becomes the name (a tag icon, the live count
  "3 items" at its right, the first names in its tooltip, following the rows a moment after each change through
  `previewFilter`), and **Back** after it, at the line's right end (tip *Back to categories · Esc*; it replaced the lit
  sliders, 2026-12-10): the tree comes back as it was left, its search, folds, unapplied ticks and scroll, focus on
  Advanced (or on the filter's pencil that opened it), and the builder's edits wait for the next Advanced (or that
  pencil) in this picker, so leaving loses nothing and asks nothing; closing the picker drops them. Esc and gamepad B
  do the same. Under it the rows, each a phrase: field and operator as quiet
  dropdown words (Category, Name, Keyword, Plugin, Enchanted, Weapon type, Armor type, Record type; is / is not,
  contains / excludes for Name), the value in its box (for Category the shipped tree as a list that stays open while
  ticking, several allowed; a dropdown; or text for Name, Keyword and Plugin, where commas list several), a minus to
  take the row out. Below 23 rem of available space, the value and remove button sit under the field and
  operator. The preview count and Back move below the filter name. Wider builders keep their controls
  on one line under the conditions, on the rows' own columns (+ under the field words, **All / Any** under the
  operators, the rest under the values): + adds a row (focus on its value), **All / Any** (a dropdown, from two rows), the pin
  switch **Beats learned**, then the bin (an existing filter's **Delete**; a filter is an object, DESIGN §7.3, deleted
  only once nothing uses it, so the bin answers in the card in place of the builder's foot, §4.4: while the filter is
  used, *Used in 3 places* and where, muted (*End Table, Bookshelf, Strongbox in Whitepeak*; four names, then *and N
  more*), with **Remove from here** (the broken link, `unlink`) when the builder was opened from one of those places (a
  container's chip or picker, a display's choices: `here`), and Cancel; Remove from here takes the filter off that
  place only (`removeFilterUse`), the line then naming the places left, or closing when that was the last (Delete is
  never where Remove from here was, so a double click can't delete); unused, *Delete Journals? Nothing uses it.*,
  Delete, Cancel. The bin's tip says which: *Delete filter*, or *Used in 3 places: delete it once nothing uses it*) and **Save** (its ✓ icon;
  blocked, §2, without a name, with a name another filter has, or without one filled row): it saves, binds a new
  filter to this container, applies the picker's other ticks and closes the picker (Delete applies them too, less the
  filter deleted). A new filter starts from the picker's ticks, the unapplied ones included (one Category row
  listing them, a ticked group as itself; *Category is Books* when none), then an empty Name row with the focus in it;
  its Save binds the filter in place of the unapplied ticks it was seeded from. The count is a button: it unfolds the
  backtest under the name (folded by default), one line per stack Sort all and Deposit would bring here with the filter
  bound (its inventory icon, name, count, *from <container>* or *from you*), muted when a learned or hand-set route
  or a filter that ranks first (DESIGN §7.4) keeps it elsewhere (the reason its tooltip: *Learned: stays in Bookshelf*,
  *Journals Only comes first: goes to Chest*; the pin when Beats learned would bring it); eight lines, then it
  scrolls, *and N more* past 50. Saved filters show in the tree under their group (Books ›
  Journals, else **Filters**) with a pencil on hover or focus, and as chips whose name opens the builder on them. Every
  category chip edits by a click on its name (no pencil; the tip says *Click to edit*; the user, 2026-12-10): a
  filter's opens the builder, a shipped category's the picker scrolled to it with its groups unfolded. Esc
  closes an open list, then a delete question, then the builder (back to the tree), then the picker. When
  `Filters.json` is broken or missing the builder says so with **Restore** (the backup copy); Save stays off while it is
  broken.
- **Make master** asks only when it would clear something (its categories, what it learned, its item bindings; a custom
  name stays, since it is kept in the layout's `names`) or the container has a warning or note (the Sack's "Respawns:
  what you store here can disappear.", after the loss line), the same test as Change master, in place at the verb (§4.4): "Make End Table the master? Clears routing: Potions, Poisons · 12 learned. · Make master · Cancel" (**Replace** when it replaces another area's master; the
  routing, never the items: the routes the card shows, so Alchemy over Potions is "Alchemy"; one or two by name, three or more
  as a count, item bindings as "3 item routes"); declined
  suggestions count too ("1 declined suggestion"), for Make master, Change master and Remove alike. **Make sell chest**
  asks only with timed selling on ("Make End Table the sell chest? Auto-sells after 24 h."); otherwise nothing is sold
  until **Sell**, which asks, so the role applies at once. Cancel or Esc puts focus back on the verb; a role that
  applies puts it on the *Use as storage?* switch. One question is open at a time.
- The name renames in place (the user's rule, 2026-12-10: no Rename verb, a pencil next to the name): the pencil after
  the title (`InPlaceName`, tooltip "Rename · F2"; F2 presses it) turns the name into a field at the same font, size and
  place, with ✓ (Save · Enter; off while blank), ↶ (**Restore name**, once renamed: the snapshot's `gameName` is the
  game's own name for it; the rename is kept in the layout's `names`, the master's too, never in the save: DESIGN §6.4)
  and × (Cancel · Esc). A case-only change ("master" to "Master") is a rename. A click outside saves a
  changed name and goes no further (as a file manager's rename: typing is never lost to a stray click). **Storage** switched on
  from Off, and **Stop selling**, clear the sell flag Off keeps underneath, so a sell chest set Off never comes back as one. **Remove from setup**
  (the container leaves the setup) always asks, in place at the verb, saying what is inside and what it clears: "Remove
  End Table? 37 items inside. Clears Potions, Poisons · 12 learned." with **Remove** (its items stay in it), **Empty to
  master** and **Cancel**, focus on Cancel. Empty to master (`removeToMaster`; only with items, for a container that
  isn't the master, both in reach) moves what it holds to the master, silently, then removes it, with one notice ("Sent
  37 items to Chest"); an item that can't move stays and is logged, and if nothing moves the container stays set up
  (DESIGN: never lose an item). The count is the snapshot's `items`: what could move, less the base stock. An open confirmation takes the keys: number keys and arrows don't reach
  the verbs behind it.
- A container made the master here becomes the home card (Deposit, Sort all, ...). Set Off, **Open** is a quiet verb.
- Removing a chip moves focus to the next chip, else to the + (**Add category**). Closing a picker returns focus to the
  control that opened it.
- A container that is out of reach shows its reason and **Manage home**; renaming or removing it is the manager's.
- Every visible verb carries a number key in reading order (hidden on a gamepad): 1 to 9, then 0. The home card is the exception: its verbs
  carry their quick keys (DESIGN §11.1: Deposit 1, Sort all 2, Restock 3, Open master 4, Sell 5 by default) and sit in the order of
  those keys, top down (*Open master* is a row above Sell, not a footer verb), so a chord
  in the world does what the card's same number does; Buy back has none. A card's title shows the whole name, wrapping onto as many lines as it needs. The foot's verbs keep
  one line while they fit (**Manage home** drops under them first, still at the right), then wrap among themselves; a long one wraps its own label at the card's minimum width. Red marks only the verb that confirms a loss, never the
  one that asks.

**Master / nothing targeted (the home)**

```
Breezehome                                    Hall
1 Deposit
2 Sort all
3 Restock
4 Open Chest
5 Sell                               14 items · 862 g

                                          Manage home
```

- One list, a row each, all one size (the user's ask, 2026-12-08: "why are there TWO GIANT TILES and everyone else is
  small?"): Deposit was a white-filled tile and Sort all a framed one, 3 rem tall at a larger type, beside 2.25 rem rows.
  Now every verb is a row (§2, Buttons); Deposit, the first focus, is marked only by a brighter, medium word.

- Under the quick keys, each disabled container with movable items gets an amber recovery shortcut
  with its name and count. It takes no number key. Select it to focus **Recover contents** in Containers.
  A disabled master loses its Open row while Sell keeps its own key.

- Restock is always listed, with its key (the user's ask, 2026-12-10: "you need to list restock here as well"). With
  no restock target in force (a target above 0; `core::RestockApplies` checks the same) the row is
  muted (`.btn.unset`) and says why at its right end, muted, where a verb's count goes: *No restock targets · 3 to set
  up* (the user's ask, 2026-12-10: "Add a hint explaining nothing is setup and pressing 3 will direct them to setting
  this up"). The number is the row's own key (*press to set up* with a gamepad, or for a row without one); there is no
  tooltip besides. Choosing it (a click or its number) opens Manage home on the Home tab with **Keep on player & restock** open and
  the focus on the Restock section's add control (`data-landing="restock-add"`, `RESTOCK_LANDING` in app.js); Esc
  closes Keep on player & restock, then the manager. The Restock quick key (the Dova Stash key plus the Restock key) lands there too
  (`Controller::OnQuickKey` opens the manager with a `part`, "keep" or "restock"), with the line *Dova Stash: no
  restock targets here; set one up in Keep on player & restock*; without Prisma UI the line alone.
- Sell shows only with a sell chest, and Buy back only after a sale; each carries its count and gold on the button,
  and the item lists stay in the questions and the manager. The container's role reads **Sell chest**; its action
  reads **Sell 14 items** (that chest's count, "Sell now" when there is none to show).
- Setting up a home sorts what its containers came with, once, and says so in one line with Sort's icon (DESIGN
  §8.1a): *Dova Stash: moved 14 items the home came with into their containers*. Gold in a sell chest is never in
  its count or gold; Sort all takes it out.
- **Retrieve** is on the master's card in the manager only (§4.2), under its other verbs; the hotkey card has none
  (the user's ask, 2026-12-08: pointless in the quick menu). It has no number key, so a stray digit never starts taking things out.
  It opens a list of categories with right-aligned counts, folded like the category picker, with a
  search when there are many. The open list expands under the Retrieve row; Deposit, Sort all, Sell and the card's foot stay,
  and only the trigger's total hides while it is open; a search with one result shows just that row, without the groups above it. A group's row is one fold button, its chevron inside (Right / Left fold it too); it never takes
  anything and carries the count only while folded; its
  first row, **All <group>**, takes the whole group, and any other row takes that category. A search lists a matching
  group as its one **All <group>** row and the groups above a match as plain labels. Each opening starts folded, and
  opening a group folds the others that aren't above it (one open branch per level). A group
  whose one stocked category is all of it (Ammo: only Arrows) is that category's row (Arrows 240), in a search too
  ("ammo" lists Arrows 240). A search finds the rows by what they read too: "All books" is that group's row, "All items"
  the whole stock; "all b" lists the whole groups it starts (All books), not their categories; with no group of that name it finds
  what the rest finds ("all arrows": Arrows). Results under a listed **All <group>** are its peers, not its breakdown, so they share its indent.
  Search results have no chevron slots, and a result under a listed group with its mark
  leaves the mark (§3.2) to the group. **All items** comes
  last, after the categories, unless one category is the whole stash (Potions 70 alone). An open group's rows leave
  out the group's mark (the slot stays); a child with a mark of its own keeps it. Retrieving more than 50 asks
  in place of that row, "Retrieve 70 items? Potions · Retrieve · Cancel", the rest of the list kept, dimmed. A count refresh that drops the row asked about returns to
  the list (search and folds kept), as does one that leaves it 50 or fewer (focus on that row); one that empties the
  home closes Retrieve.
- The master is named on its button (**Open Chest**), not in the meta line.
- **Manage home** opens the manager.

**Setup (home without a setup)**

```
Breezehome
[1 Use template]
2 Other ways
```

In a home the player reset (its layout has a history and no file; DESIGN §6.2, §6.6) the card leads with **Restore
last setup** (its date on a second line), and every template is under Other ways. Otherwise the best template leads: it reads
**Use template** when it carries the home's own name, otherwise **Use <name>**, with its author's name on a second
line unless it is one of ours (Dova Stash).
**Other ways** (a chevron in its icon slot, so its word lines up with the verb above) opens the other templates for the home, each named ("Use Breezehome"; credited by author; the first
nine keyed; the best one keeps its "May not fit" question), as one aligned list with "Make Chest the master" and, next to a home, **Add to <home>** (opening the area's name with Add
to <home> and Cancel, the card to itself; the field shows at once when joining is the only way), with the card to themselves and **Back** in the title row. With no
template to use they show at once. A broken setup file shows "Setup file broken", **Restore <latest date>** and
**Reset setup**; each asks at its verb ("Restore <date>? The broken file is kept as .bak.", "Reset the setup? The broken
file is kept as .bak."), and the older dates are the manager's.
The hotkey opens this card in a home with a broken file (`IStashUI::OpenSetupRecovery`). A template that may not fit asks on one line: "May not fit this home · Use
Breezehome anyway · Cancel"; Cancel returns to the template's button. Versions are the manager's (§4.2).

**Display (rack, plaque, case, bookshelf)**

```
Weapon Rack                                   Hall
Auto-fill                                     [on]
● Swords ×   +
Holds
  [sword icon]  Ebony Sword
Fill now                                Manage home
```

A learned display (placed by hand, DESIGN §8.4 *Learned displays*):

```
Book Shelf                                    Hall
Auto-fill                          Learned  [off]
Placed by hand
  [book icon]  A Minor Maze                On it
  [book icon]  The Wolf Queen, v7          In Chest
Put back · 1 of 2 available             Manage home
```

**Learned** sits beside the Auto-fill switch, in the accent (its tooltip: "You placed what it holds by hand, so Dova
Stash leaves it as it is. Turn Auto-fill on to let Dova Stash fill it again."); the switch's own tooltip says what each
state does ("Off: it stays as you placed it (learned). On: Dova Stash fills it again with what fits, and forgets what
you placed."). Turning the switch back on asks before the learned placement is forgotten.
**Placed by hand** lists what it learned, one row per piece with its inventory icon, full name and where
it is: *On it*, *On you*, *In <container>* (the stash container holding it, by its label or name), or *Missing* (the
name muted, calm: nothing is wrong); more than 5 rows fold to one line ("2 on it · 4 available · 1 missing"), the fold
kept across cards (`pieces.open`), Esc folding it. **Put back** (`fillDisplay`) says what it will do ("Put back · 1 of 2
available", plain "Put back" when all are available) and is greyed with the reason when none is ("None of them is on
you or in your stash"); it shows only while something is missing. Categories, Made for and Takes are Auto-fill's and
stay hidden while it is learned (they come back as they were when Auto-fill is turned on).

**Holds** lists what the display holds like a mannequin's Wears: a heading, then one row per item with the icon the
player's inventory shows for it (`holdsIcons`, §3.2), one item the same as several, unfolded (only a bookshelf's three or more titles fold, below, and stay folded while
its picker is open). The kind shows beside the title only when the name doesn't already say it, spaces aside ("Book
Shelf 2" shows no "Bookshelf").
A rack, mannequin or bookshelf without categories says what it takes before the +: "Any weapon", "Any armor",
"Any book". Fill now shows only when the display can fill. Under **Fill now only** the individual switch reads
**Allow Fill now** or **Allow Redress**. Saving a mannequin's set or outfit leaves the current pieces in place
until Redress. Return to stash is available because sorting will leave the mannequin alone. For a disabled
type, the manager offers **Include when enabled**. The hotkey card explains which type is off.
In a display's flat category list a choice a chosen
wider one covers folds under the wider one's row as replacements: "All books", then "Only Skill books" (several
fold under the row's chevron, Right / Left). Only puts the named choice in (unless saved), then takes the wider one
out: the display never has none, and a choice saved inside the wider one on its own stays saved, so it never asks. The picker opens on the first chosen option. From the hotkey a filled plaque's one item rides on its
verb, **Take down Golden Claw**, instead of a Holds line; an empty one that can fill and is made for one item reads
**Place Golden Claw**, without a Made for line; a display that is Off shows no Holds (the manager's).
A display or mannequin that isn't built says so ("Not built yet", "Only from its own area"); from the hotkey
its card is that reason and Manage home, nothing to edit. A group choice reads "All weapons", like Retrieve. In the manager a mannequin the home's fill choice leaves out reads **Include when enabled**, like a rack. A plaque names its item once (Made for, else
Takes), and an empty slot has no Holds line.

**Mannequin**

```
Mannequin                                     Hall
Auto-fill                                     [on]
[Dressing  Set ⌄]                              (By category · Set · Outfit)
Armor set                              Ebony ›   (Set mode only)
Daedric                               Change ›   (Outfit mode: its outfit's name, "Its outfit" when unnamed)
Pieces                                           (Outfit mode: every piece, where it is; folds past 5)
  [helmet icon]   Daedric Helmet         On it
  [cuirass icon]  Daedric Armor         On you
  [boots icon]    Daedric Boots       In Chest
  [gloves icon]   Daedric Gauntlets    Missing
Wears                                   Custom   (Custom only, or Set mode: what it wears)
  [cuirass icon]  Ebony Cuirass
  [boots icon]    Ebony Boots
[Keep outfit]                                    (Custom only: what it wears becomes its outfit)
Redress · 2 of 4 available   Dress by hand   Return to stash   Manage home
```

The outfit's pieces are on the card, not in a tooltip (the user's ask, 2026-12-11: "I can only tell what said items
are once mouse hovering over it. Find a better design"): **Pieces** under the outfit row, as a learned display's list
(above), its icon, full name and where each piece is, folding past 5 ("Pieces  2 on it · 4 available · 1 missing ›").
The outfit row's value is **Change** (it opens the picker) while the pieces are listed. **Redress** says what it will
do: "Redress · 2 of 4 available" when some pieces can't be had, plain "Redress" when all can, and greyed with the
reason when none is on the player or in the stash and it wears nothing ("None of its pieces is on you or in your
stash"). A mannequin dressed by hand is learned: Auto-fill off with **Learned**, **Dressed by hand** listing what it
wears, and **Put back** as on a display card; the dressing mode, its pickers and Wears hide while it is learned.

The outfit picker (Outfit chosen, or its row), under the dressing mode as the set picker is:

```
What it wears                          4 pieces    (when it wears something its outfit isn't)
Daedric                                4 pieces  ✎ (saved outfits, every home; the pieces in the tip)
Nightingale                       4 of 5 pieces  ✎ (a piece's plugin not loaded)
+ New outfit                                       (names what it wears and saves it)
```

The outfit in force is the card's own outfit row, so the picker does not list it again; a mannequin wearing nothing
whose outfit is unnamed offers **+ Name this outfit** (it saves the outfit's pieces under a name) instead of New
outfit, and the outfit row's tooltip reads "Pick a saved outfit, or name and save this one".

What each state turns off (the user's ask, 2026-12-10: "greying out options that would override it and vice versa"):

| State | Hidden | Greyed, with the reason |
|---|---|---|
| Auto-fill off (the mannequin is left as the player dressed it) | Dressing, Armor set, outfit row, Wears (hotkey card), Redress | |
| Learned (dressed by hand) | Dressing, Armor set, outfit row, Wears, Redress | Put back when none of its pieces can be had |
| Outfit mode, none of its pieces on the player or in the stash, wearing nothing | | Redress: "None of its pieces is on you or in your stash" |
| Auto-fill on | | Return to stash: "Auto-fill would dress it again at the next Deposit: turn Auto-fill off first" (the reason under the switch, focus on it) |
| By category | outfit row, Armor set, Custom, Keep outfit | |
| Set or Outfit, wearing what it should | Custom, Keep outfit | |
| Not built, other area | everything but the reason and Manage home | |

Dress by hand never turns Auto-fill on: closing the inventory after changing what it wears learns the mannequin (it is
**Learned**, Auto-fill off, with what it wears kept) only while Auto-fill and learning are on (an Auto-fill-off
mannequin stays as dressed, nothing learned).

The **Dressing** dropdown always names the mode. In Set mode an **Armor set** row under it names the chosen set, and it (or
**Set** picked again) opens the set picker. **Wears** lists every worn piece, one per row, after the icon the
player's inventory shows for it (`holdsIcons`, §3.2: a cuirass, boots, gauntlets), unfolded. While it is open nothing else on the
card shows; Esc returns to the dropdown, and picking the set already chosen changes nothing. A set
clears the mannequin's categories and saved outfit (`ArmorSetMenu`), so picking one with either asks first, the
picker kept under it: "Use Elven? Clears routing: Heavy armor · Use set · Cancel" (or "Clears saved outfit"); Cancel
returns to that row. **Outfit** asks the same when it would clear categories or the chosen set ("Clears set: Daedric · Use
outfit"), and the categories applied after Outfit or Set ask when they would clear a saved outfit or the set
("Clears saved outfit · Use Light armor", "Clears set: Daedric · Use All armor"), Cancel returning to that option. On the hotkey card **Wears** shows only while the mannequin is used (Auto-fill on). From Set or Outfit, **By
category** opens the category picker (its exit is **Cancel**, a ×, until a category is ticked, then **Apply**, a check, beside
**Discard changes**) and applies with ✓, asking first when it would clear the set or a saved outfit (Cancel returns to the picker
with its ticks); Esc or Cancel keeps the old mode and returns to **By category**. **Outfit** is offered while the
mannequin wears something, is in Outfit mode, or a saved outfit exists. It opens the outfit picker: a saved outfit,
or **What it wears**, becomes its outfit (a saved one is put on with Redress's safe path: what it wore goes to the
home's containers); from Set or By category with routing, the choice asks above the list ("Use Daedric? Clears set:
Ebony. · Use outfit · Cancel"). A saved row's pencil renames it in place (the name field, the bin, ✓ and ×; ✓ is
greyed with why: "Name the outfit first", "An outfit named Nightingale already exists", "Outfits.json has errors:
restore its copy first"); the bin asks above the list ("Delete Nightingale? Mannequins keep what they wear."). **New
outfit** offers a name from what it wears ("Dawnguard Heavy" from the pieces' shared first words) and saves it.
Rename and delete never move an item. **Custom** (warning colour, after Wears) marks a mannequin whose worn pieces its
set or outfit would not put on (dressed by hand, or changed since), with the two next steps: **Keep outfit** under
the list (what it wears becomes its outfit, a saved one's name when the pieces match; from Set it asks, the set
goes) and **Redress** in the foot (its set or outfit back on). **Return to stash** asks first, at the verb ("Return 4 armor pieces to
your containers? · Return to stash · Cancel"). The dressing mode lights the mode whose
picker is open (Set while the set picker is, By category while its categories wait for a first pick), so any other
choice closes that picker; choosing the mode in force only closes what is open (Outfit again opens its picker, never re-saves the
outfit). Redress and Dress by hand show only when they can run (the reason shows instead); Return to stash shows
whenever it wears something, greyed while Auto-fill is on. The set picker shows a set's plugin only where two sets share a name or the
search matched part of the plugin's name, and a set found by one of its pieces names that piece beside it ("Elven · Shield", the set's name left off the piece).
The chosen set is underlined (not filled like a hovered row). Sets no piece of which is owned come in with **Include unowned sets**, a switch under the picker. Counts of held
pieces read the plugin's list, which names four and counts the rest ("A, B, C, D +3" is 7). A bookshelf holding three
or more titles folds them as "Holds · 7 titles ›"; open, the titles unfold under it in place (Esc folds them, focus
returning to the row), reading "4 of 7 titles" over the titles named, and the list closes
whenever the row goes (Auto-fill off), so Esc never stops at a hidden list. A card
keeps its top while its content changes (turning Auto-fill off doesn't move the switch under the pointer); it moves up
only for room, and a search picker that lifted it lets it back down to where it rests (where it was dropped) on close.

**Door** (a door of a set-up home; DESIGN §8.7 *Marked doors*)

```
Whiterun                                      Door
[Restock  Automatic ⌄]               (Automatic · When used · Never)
No restock targets                    (only with no restock target here, and not Never)
                                          Manage home
```

The title is where a load door leads (an area of the home by its name, else the destination cell's, its location's or
its worldspace's name: `home::DoorName`), else the door's own name; the meta line reads *Door* for a load door, and
the door's area in a multi-cell home. One control, the first focus: **Restock**, a dropdown, since a door's mark has
three states (a switch could not tell Never from Automatic). **Automatic** follows *Restock on leaving*; **When used**
restocks every time the door is taken, before it moves the player, wherever it leads; **Never** skips the door. A
plain door (no teleport), where Automatic does nothing either, offers Never only while it is set. Each choice has a
tip (`TIPS.doorAuto`, `doorAutoPlain`, `doorAlways`, `doorNever`; the trigger `doorRestock`). A pick saves at once
(`setDoorRestock {mark}`) and shows at once; the home's snapshot (`doors`) confirms it. No verbs: Manage home only
(the Home tab, where marked doors are listed).

**Area next to a home** · **Part of a template**: a title and one primary verb ("Add to Breezehome", with the name
field pre-filled; "Use Lakeview Manor").

### 4.2 Manager (Manage home)

The manager opens from the home, container, and display cards. It uses a centred panel with a list and a detail
pane. It replaced the SMF panel and the UIExtensions "Advanced" lists. Layout:
- **Left rail:** containers grouped by area, or displays grouped by kind. A weapon rack, glass display case or
  mannequin row that holds something lists it as pills under the display's name ("Right Weapon Rack 1": a rack holding a shield and two
  weapons names itself first), each pill with its inventory icon (`holdsIcons`, else its category's, `holdsCategories`;
  the player's icons, §3.2), up to two lines; a bookshelf row counts its
  books. A glass display case (a lid over rack slots, DESIGN §8.4: rows with `caseRef`, `caseName`) is one row under
  *Display cases*, named after the case ("Display Case", numbered like other duplicates; `displayEntries`), its pills
  every slot's; selecting it shows one display card per slot in the detail (titled with the case's name, "· slot n"
  when it has more than one), each with its own Auto-fill, categories, Holds and Mark in the world. A slot the hotkey's
  card names selects its case. A shield plaque (three rack slots, a shield between two weapons, DESIGN §8.4: rows
  with `plaque`, `slots`, `choices`) is one row under *Weapon racks*, named "Shield Plaque" or after a slot's place
  ("Shield Plaque (by the bedroom end table)"), its pills every slot's (left, shield, right), and one display card:
  one Auto-fill, one category set offering what any slot takes ("Any weapon or shield" when it has none), Holds and
  *Fill now* for all its slots; the hotkey at any slot opens the same card (ctx `plaque`). Filtering selects the first visible row
  when the current selection is hidden (a search finds a container by its categories and what they cover:
  "ingredients" finds the one on Alchemy, and its row says so on a line of its own: "Ingredients via Alchemy" (through the
  routes the card shows, so Alchemy over Potions reads "Potions via Alchemy"), in place of its
  marks; an Off row reads "Off · Arrows", a sell chest keeps its icon and reads just "Arrows" ("Sell · Arrows" when it
  shows a dot instead); a new or cleared
  filter keeps the row being edited while it is listed, and only a click or a choice from elsewhere changes it), but an edit that makes the selected row stop matching (removing the category
  filtered on) keeps it in the detail; a filter that matches nothing says so in the rail (with Clear) and leaves
  the detail as it was. A row shows the object name and a short summary: what can't work in amber text, the
  container's categories as marks (icons, §3.2) in a fixed slot at the end (a
  category a wider one of its own covers has no mark). The master and the sell chest say their role with their mark
  alone (the logo, "Master"; the sell icon, "Sell chest", on hover), with no word beside it; a sell chest that takes
  everything reads "Everything". With icons off the sell chest's mark is a plain dot, so its row also says "Sell"
  ("Sell · Everything"). The selected row keeps its summary, its role (Off, or Sell without the icon) and its warning, so selecting a row never changes what it says; a group with one row that already names it (Mannequin) has no heading. Group headings carry no
  count. A container that can't sort shows its reason alone, without category marks. A display row names the display (two of one name add their area, else a number) and shows what it holds
  only when that is what the filter found.
- **Centre:** the selected thing's card (the same component as §4.1). The master's card there carries the home
  card's verbs (Deposit, Sort all, Restock, Sell) and **Retrieve**, which only it has, as the same verb rows. A container's Open
  is a plain button there: the routing controls lead. Retrieve open there
  has the detail to itself. A one-task state (a form, a keep picker) hides the rail, the
  display bar and the top tabs until it closes; a question or a rename opens in place and leaves them shown, dimmed and
  inert (§4.4); a picker, Retrieve, a list (Holds, Wears)
  opens in place instead, under its row, with the rail and the rest of the card kept: its own Done, Back or Cancel is the one
  exit, and Esc returns focus to what opened it (*Displays to fill* is a dropdown checklist: Esc or a click away closes it). **Manage home** focuses the selected row, and so does every opening of the manager (the hotkey, a tab's letter, a return): a tab with no row selected (Home, or a list still loading) puts focus on its own tab, never on the first one, and the row takes it when it comes; the manager's head has no Back (the user's ask): gamepad B
  returns to the card with **Manage home** focused, Esc and the X close the menu. Settings opened on its own (outside a home's manager) is
  the Settings tab alone. Each tab underlines its first letter: the letter alone switches to it in the manager, and the
  hotkey held with it opens the manager there from the world (holding the hotkey alone opens Containers). The tab row ends
  in a search icon (outside a home, the head holds it before the X): the manager's search, §4.5. The detail adds what the card leaves out:
  A container the character could use before it became disabled or disappeared shows **Previously available**
  in the rail and Spotlight (`wasAvailable`, DESIGN §9). Its detail gives the current reason and explains
  that sorting skips it. The label goes away when it returns. Ordinary unbuilt furniture and containers in
  unloaded areas keep their own reasons. **Remove from setup** remains available for a secondary container.
  **Recover contents** appears above Remove from setup when the plugin reports a positive `recoverable`
  count for a disabled container in the current area. A disabled master can also offer recovery.
  Each such container gets an amber shortcut on the home card with its name and **1 item to recover**
  or **3 items to recover**. The count replaces **Previously available** in the rail and Spotlight.
  The shortcut opens Containers with that row selected and **Recover contents** focused. Selecting the
  shortcut moves nothing. When no items remain eligible the shortcut disappears and the disabled row
  shows **Previously available** again. The question shows how many items would move into the player's
  inventory and starts on **Cancel**.
  A change in the count or eligibility dismisses the question. **Recover** keeps the container's
  assignments and leaves the manager on the same selection.
  **Learned** is a folded row with its count ("Learned · 12 items ›"), opening a list of what it learned (a row per item
  with its own **Forget** button and why one no longer resolves; eight rows, then it scrolls), **Forget unused** when any
  learned entry is unused, and **Forget** / **Forget all** (unused learned items belonging to removed or unmanaged
  containers also offer **Forget unused** in the Containers tab);
  Declined suggestions fold under **Routing** with the specific items ("3 items · 2 declined"); with none declined the
  count is a plain line ("Items 3"). The rails mark the row the
  player looks at ("· looking at"), and the detail's meta leaves out an area the rail heads it with. Every display row
  ends in its state mark (`displayState`), one ring whose inside says the state, so the shape carries it and not only
  the colour (the user's ask: a column of identical grey dots in game): in use, **Full** (solid), **Partly filled**
  (the lower half), **Empty** (a dot in the middle), all three in the accent; **Not used** (the bare ring, muted: not
  in the setup, or a kind the home doesn't fill); **Off** (struck through, muted: turned off on its card, the row's
  `ignored`); **Learned** (a bookmark in the ring, the accent: placed by hand, so Auto-fill leaves it as the player
  placed it, DESIGN §8.4 *Learned displays*); **Can't fill** (an exclamation mark, amber: in use but not fillable from
  here). The rail's marks are a
  little larger and heavier than a list's icons (1.375rem, stroke 2). Its tooltip names the state with what the page
  can count: "Used · 2 of 3 filled" (a display case's or shield plaque's slots), "Used · partly filled · 7 books",
  "Used · full", "Used · empty", "Off · turned off on its card", "Not used", "Can't fill · Not built yet", "Learned ·
  as you placed it" ("· 2 missing", "· from a template, put back at the next fill"); "Used by Uniques ·" for a unique
  the Uniques switch uses without a setup entry (the row's `auto`). The data is the
  plugin's `used`, `full`, `empty` and `ignored`; partly filled is used and neither full nor empty. A bookshelf keeps
  its book count beside the mark (the mark can't say how many). The words beside it say only what the mark can't
  ("Not built", "Elsewhere", "Marked", a search hit). A **Status** filter lists the same states with the same marks and
  names (All, Full, Partly filled, Empty, Learned, Not learned, Not used, Off, Can't fill). The list doubles as the legend.
  A saved "Used" choice selects all three fill states. When the search finds items, the three rings filter the
  matching pieces by **On it**, **Available** and **Missing**. A search that also matches displays by name shows
  both meanings beside each ring. The other states still apply to whole displays. Each count includes a display
  once per matching state, so a mannequin holding one hood and missing another counts once in each and once in
  All. A target with no known status has no ring. Zero-count choices dim and remain removable if selected.
  The tab has no search field of its own: its filters are icon
  buttons inside the manager's search bar, at its right end, while the bar is scoped to Displays (§4.5): **Kind** (a grid of four shapes; while filtered,
  the chosen kind's own icon) and **Status** (an empty, a half and a full ring in a row; while filtered, the chosen
  state's mark). Each opens its own list, every choice with a box (the category
  picker's), its icon and its count, and takes several choices: each toggles, and a row shows what matches any of them
  (Kind: Weapon racks and Mannequins); All clears the others, and none chosen is All. The list stays open while
  choosing; Esc or a click away closes it. A filtered button takes the accent and shows the one chosen choice's icon, or
  its own for several; its tooltip names them ("Kind: Weapon racks, Mannequins"). The chosen sets live with the bar's
  query (`store.gs.kind`, `.show`) and go when it closes (Esc clears the query, then them, then closes it); the empty
  rail's **Clear** resets the query and both. Display-kind icons stand alone, no tile behind them.
  **Clear categories** (an eraser after the +, shown from two chips on: one chip's × already clears one) and **Forget**
  ask in place ("Clear 4 categories?", "Forget 12 learned items? They go by category again."). Right on a rail row selects it and goes into its detail. **Change master** is the
  only way to move the master once there is one (a container's card offers **Make master** only while the home, or that
  container's area, has none). It shows right after a container is made the master from its card, also in the home card's title row,
  focused, and in the master's title row, only when another container could take over. It replaces the rail and the
  detail with one list, headed "Choose the new master" with "Now <master>" beside it, of the other containers in
  reach under two column headings on the rows' own keylines, **Container** and **Takes now** (what each routes today: "Weapons", "Clothing,
  Jewelry", "5 categories", "Nothing yet"; two of one name add their area, else a number), with the container's own
  warning or note under it ("Respawns: what you store here can disappear."). Back and Esc return to the card that
  opened it; focus on the first. Picking one always asks, in that row with the others kept: "Make <it> the master?
  <old> keeps its items.", then what it would clear, and **Make master** / Cancel; yes makes it the master and the former master's card comes back with its row focused.
- **Displays tab:** what applies to the whole home heads the rail, one row at its top and on its edges:
  the **Displays to fill** dropdown, then **Look for displays again**, an icon button (`refresh`, two arrows chasing
  round a ring; `refresh {what: displays, rescan}`; it is also the empty tab's one control under "No displays"). Not
  a full-width fold (the user's ask: the open fold took seven tall rows of the manager's width), and not a bar of its
  own across the manager either (2026-12-10: it spent a band of the whole window on one control, and its trigger,
  "Displays to fill  Default" and five icons, was cramped; the rail head is where the list's own controls are, and the
  Home tab would put it away from the displays it fills). A display the home's choice leaves out says why, "Home
  auto-fill off" (or "Home auto-fill off for bookshelves", "... for uniques"), over its switch; a learned display never
  does (Put back works whatever the switches say). The trigger is a dropdown at row height in the
  "name value" look: "Fill" (muted) and what it fills: **All** (every switch the home has on), the switches' icons
  (some of them; Uniques is the gem), or **None**; whether it follows Settings is the list's first row, not the trigger's.
  **Use the default** follows Settings › Displays. Each type present in the home has an enable switch and the
  same timing dropdown as Settings. Changing either control copies both choices into the home's setup
  (`setFillDisplays {fill, manualFill}`, each a number from 0 to 63). Selecting **Use the default** again
  asks before replacing the home's choices. A hairline marks each row that differs from Settings, and the
  tooltip and accessible switch label identify the local change and its default. The question lists each
  difference with the value it will take, including types
  outside the current room. If both sets match, the question explains that future changes in Settings will
  apply here. Cancel has focus. Esc keeps both overrides and returns to the switch. Confirming sends both
  values as null. Turning a type off preserves its timing. Its foot, under a rule, has
  Use n more of each kind the home fills (`useDisplays`; its + in the icon column), when there are any. It
  stays open while choosing; Esc or a click away closes it, Esc with focus back on the control. The rail groups displays by kind in that order, under a heading per kind with its count that
  folds: closed at first except the selected display's kind, all open during a search or a kind filter. With two kinds
  or more a **Kind** filter (an icon button in the search bar, beside Status) filters it: All, **Uniques** (the rows the plugin marks
  `unique`, by the same rule the Uniques switch fills: an item plaque or a scripted display case whose script properties name
  the items it expects, `core::IsUniqueDisplay`; the page never guesses it from the kind; only beside another kind), then each kind the home has, each with its count (a glass
  case counts once, however many slots; so does *Use n more display cases*, `unlistedCount`). A glass case's slots follow
  the *Display cases* switch, not *Weapon racks* (`fillBlocked` reads `inCase`). **Mark in the world** (a switch at the end of
  a display's detail, in the manager; not on VR) floats the display's kind icon over it (`markDisplay`, `overlay::SetMarked`:
  the rack, mannequin, plaque, case or bookshelf of `KIND_ICONS`, a glass case's slot the case's, drawn white with a dark
  edge as `Interface/DovaStash/mark-<kind>.dds`, made from `KIND_ICONS` by `tools/prisma-preview/mark-icons.js`; without
  that file its first category's icon, else its kind's category's). The switch shows the same icon before it (the row's
  `markIcon`, `overlay::MarkIconKey`; muted until on), the one to look for. It floats at full size, through walls, with no range or icon limit and whether or
  not container icons are on, until it is turned off or the game quits; its rail row says "Marked". A search that finds a held item names it on the rail ("Ebony Boots"), or counts
  several ("4 matches"). Using more displays applies at once, whatever their number (ignored ones stay off; nothing is lost). *Can't fill* lists displays in use
  that can't be dressed where they are (not built, another area: `dressWhy`); the home's own fill choice is the rail head's,
  so a display it leaves out shows no reason in the detail and its switch reads **Include when enabled**. The detail's title is
  the rail's name for the display, and an area that name carries is not repeated beside it.
  A display's chips use the picker's names (All books), and its picker shows marks only when they differ.
- **Top tabs:** Containers · Displays · Home · Settings (the standalone Learned tab was retired: learned container items
  live in each container's Learned fold, and learned displays live in Displays; Containers, Displays, and Everywhere
  search filter by Learned / Not learned). Outside a home only Settings shows, and the
  hotkey there opens it (when there is no area to offer). LB / RB cycle the tabs, except while a one-task state
  has the manager. A tab's tooltip says what it holds, in one line (`TABS[].tip`): Containers "Each container's
  role, categories and learned items", Displays "What each display holds and fills with", Home "Template, areas, keep rules, sales and backups", Settings "Every home's
  hotkeys, menus, sorting and selling". The shortcut is not in it (the user's ask, 2026-12-08): the underlined
  first letter shows it, and the letter keys are described above and in the changelog.
- **Home tab:** one folded row per part, each with a short summary while all are folded, one open at a time: Templates (use, hide, and
  Save as template, below; where the setup came from, "Based on Breezehome v1.0.2 · author · v1", heads it when there is
  a source to name and no template of the home's own is in use; the
  summary says "In use" when the template has the home's name, and the row says *In use* only where it offers no
  Reapply; Use over your own changes asks at its verb, saying what it replaces ("Use Breezehome (mine)? Replaces your
  changes. · Use · Cancel"), and the template in use offers **Reapply** while the home has changes of its
  own ("Reapply Breezehome? Replaces your changes."); when the home has templates, hidden ones included, or is set up), Areas (each renamed in place by the pencil after its name, the main area excepted; **Remove** asks at its verb:
  "Remove Grounds? Its containers stop sorting from here. No items move."; only with more than one), Keep on player & restock (one switch, **Also apply every home's rules**, on by default, over this home's own Keep, Never and
  Restock rows, then **Doors** (only with a marked door, DESIGN §8.7: one settings row per door, its name and the door
  card's Restock dropdown; Automatic takes the door off the list); folded as "Every home", "This home + every home" or
  "This home"; nothing of its own with the switch on is saved as no keep block), Selling with Sell, Buy back and the past sales folded under **Sales history** (only with a sell chest or a sale;
  folded, it reads the live quote, "14 to sell · 862 g", else the sales count), and Setup
  file. Save as template (Name, with Author and Version folded under Details, whose summary leaves out the default
  1.0.0; Esc folds Details first; Enter saves; a name with nothing usable for a file, dots and spaces at its ends left out as the core does, says "Use letters or numbers") is the Templates part's; Setup file holds Restore backup (its dates
  unfold under it in place, the rest of the part kept, focus on the first date, Esc folding them, each date one row that asks in place "Restore <date>? Replaces your setup. · Restore · Cancel") and Reset setup ("Reset Breezehome's setup? A backup is kept."; open on its own, with the dates,
  when the file is broken). Save as template opens in place of its verb, under the template list, the rest of the tab
  kept (the user, 2026-12-10: "it uses legacy behavior of opening a new menu instead of slotting in below"); Cancel,
  Esc and a finished save (the plugin's *saved as template* notice) fold it there, focus on Save as template. A
  "Replace ...?" question opens at its Save first, and No leaves the form as typed.
  Inherited rules leave out what this home's own Always or Never rules name or cover, and fold under **Inherited
  rules** (an in-place disclosure, unframed) while the switch is on. Keep rules are one list with amounts (DESIGN §8.3; the user, 2026-12-10: "you basically say 'keep gold, lockpicks, and
  10 arrows'"): **Keep** reads "Gold, Lockpick, 10 Arrows", each a chip, all implied when there is no number. Clicking a
  chip's name opens its number in place (`CountChip`, `input.chip-count`): typed, ↑ / ↓ step it (Shift by 10), Enter
  or leaving the field saves once, Esc drops the draft, an empty field on Keep means all of it; its × removes it (a
  cross, never the − of a stepper). After the chips, *+ Restock targets* (muted, its tip `keepRestocked`) when targets
  apply here, as Deposit also leaves them. **Never** stays a list of its own; a Never rule a Keep entry names or covers
  is dashed, "· Keep wins". **Restock** (`RestockEditor`, the user's ask: "give the whole restock [flow] its own
  proper option/ui flow where quotas formerly was") reads "50 Arrows, 10 Health potions" with **Add restock target**:
  a pick adds the thing at 1 with its number open to type. Every home's targets show under a home's as one muted line,
  *Every home*. Each list's + opens its picker in place of its row, under one heading with **Back** at its end
  ("Keep", "Never keep", "Restock"; Back to Keep on player & restock); a pick saves and closes. What is already in the list is not
  offered, and a search that finds it lists it as "Torch · Already added" (every home's Keep entry reads "Torch · Every
  home" in a home's Keep picker, still pickable; in the Never picker what Keep keeps is a row that can't be picked,
  "Daggers · Always kept here"). Typed text becomes a rule (**Use "…"**) only as a form reference the core accepts
  (`Plugin.esm|0x…`, `FormRef::Parse`), saved as `Plugin.esm|0x00ABCDEF`; two spellings of one reference are one rule.
  Equipped, Favorited and Quest items aren't offered (the core keeps them before any rule). Every change saves the whole block
  from the latest snapshot, never an older render's copy, and only removing a rule sends `clear` (DESIGN §8.3
  *Saving*; the 2026-12-10 loss). A search lists an exact name first ("Torch" before "Torches"), its rows
  flush with the search field; an item reads "· Item" only when a listed category's name competes ("Torch · Item",
  "Torches"; Iron Dagger beside Daggers needs none). Every home's rules that apply here fold under **Inherited
  rules** (Esc folds it back). A restore or reset question opens at its row or verb. Esc closes the form, a question or the
  backup dates, an open sale, then Sales history, then the open row (focus back on its row), then the manager;
  Sales history and its sales start folded each time Selling opens. A broken setup file opens the Setup file
  row as "Setup file broken" with the backups and Reset setup; the heading and the other choice hide while one asks. In Settings, Problems and About fold on Esc first.
- **Settings tab** has four groups separated by rules. **Displays** sets defaults for Uniques, Weapon racks,
  Mannequins, Item plaques, Display cases and Bookshelves. Enabled types offer **Auto-fill during sorting**
  and **Fill now only**. The latter waits for a direct request, called *Redress* on a mannequin. Disabled
  types show *By hand*. The first group starts with Hotkey (press to bind, keyboard
  and gamepad; then *Quick keys, in a home you set up*: **Modifier same as hotkey** (a switch, on by default; off shows
  **Modifier**: keyboard only, Shift / Ctrl / Alt named without a side) and one row per verb, Deposit, Sort all, Restock, Open master and Sell, then **Search** (§4.5), each with Off; every key field keeps
  Off's room while it has none, so the fields line up in one column; the verbs hide while the
  modifier is off. A key that the modifier or another verb has is refused in place, under the row that asked (*1 is Deposit's key*, *K is the modifier*;
  `bindQuick`, `bindHotkey`, one `reason note` at a time until the next try), and nothing moves: only a row's Off unbinds a verb. **Default keys** ·
  *Put back* (the reset icon) follows the verbs while any of them is off its default and restores all six at once. Not on VR; DESIGN §11.1), Menus (
  **Size**, 85–190% in steps of 5, `[UI] iMenuSize`: the page multiplies its root font size (0.8 × the screen-height
  size, so 100 % is SkyUI's menu size) by it, so every rem scales, saved window sizes (in rem) with it, live; an older
  INI's `iMenuScale` (whose 80 was today's 100) is read once × 1.25 to the step and written back as `iMenuSize`, and `init` carries it so the first frame has it; **Match game UI skin and font**; **Pause the game**, `[UI] bPauseGame`, off by default: on, the menus stop the world while open, an open page included, §3), QuickLoot, World (**Categories in the prompt**: a switch, `bActivatePrompt`, plain text with or without an interaction-icon mod, DESIGN §10.3; then the heading *Icons over containers*
  with Show, line of sight, range, icon count and size, dimmed while the icons are off; their steppers name what they
  change, "Decrease range"). The second group holds Sorting, Learning and Keep on player & restock (every home's Keep, Never and Restock,
  then *Restock after Deposit* and *Restock on leaving*, moved there from Sorting; named *Keep rules* until 2026-12-11, which
  stays its key in `settings.section` and the search's nav, `SECTION_LABELS` showing the name).
  Displays, Crafting and Selling form the third group. The final group includes Templates, Troubleshooting and
  **Custom filters** (the user's ask, 2026-12-11: "a dedicated view that shows all custom filters, which could then
  track where it's being used and the option to delete them when none of them are being used ... keep it in the
  settings view where if someone wants to they can get complicated"): every saved
  filter as a disclosure row, its mark with the badge, its name and *N places* or *Unused* at the right; one unfolds at
  a time under itself (folded at first, kept as left in `settings.filter`), into where it is used, one line each with
  its icon (a chest, the sell chest's, the display's kind, the keep rules' `remember`), this home's places and every
  home's keep rules a link that goes there as a search result does (`searchGo`), another home's named only and dimmed
  (its tip: *Whitepeak isn't loaded*), then its builder with no Back (Esc or its row folds it), whose bin explains
  instead of deleting while it is used (*Used in 3 places · Take it off each first.*) and deletes it once unused. A
  filter written by hand that the builder can't show has *Written by hand · edit it in Filters.json* and the bin,
  dimmed with that reason while used. With none saved: *None saved · make one with Advanced in any category picker*.
  Nothing of it shows anywhere else. The search finds each filter by name (*Custom filters · Used in 3 places*) and
  opens its row.
  Templates (in a home, first the heading *This Home <name>* (the user's ask, 2026-12-10), the templates the plugin
  offers that home (`home.templates`: the plugin's own match, the chosen one first, then the others and the hidden
  ones, as the Home tab lists them) in the catalogue's rows, each with its state, *In use* or *Hidden* (none when it is
  only on offer; *best fit* and *draft* in its credit), then **Save as template for <name>** (a disclosure: the Home
  tab's form opens under it in place and folds back there on Cancel, Esc or a finished save, focus on the row; it went
  to the Home tab before, so backing out landed on another tab), then the heading *Every home*; outside a home, or in
  one no template fits and not set up, neither heading shows. Then **Set up homes from templates** and **Catalogue**, a
  fold with its count ("2 templates"), closed by default (the user's ask: "Catalogue should be collapsed by default")
  and kept as it was left (`settings.catalogue`), Esc folding it; a search result in it opens it. Open, a **Show** row,
  its dropdown at the right as Materials' (Installed, All), and the list; "No templates" when none are installed) and Troubleshooting (**Log**, a
  dropdown of the seven levels, reset, then the headings
  *Problems* (with its count; "None found") and *About*: the version, the current cell, then the author and repo, the license and one credit line
  each, the same list as the Nexus page's Credits plus what the page itself uses: Jost, Preact and htm). Every section lists all its settings under the rail's
  name for it (the pane doesn't repeat that name as a heading): nothing in
  Settings hides behind a disclosure (the user's rule, 2026-12-08: "Its just 3 more options"), and a group inside a
  section (Quick keys, Auto-fill displays, Icons over containers, Catalogue, Problems, About) gets a heading, its rule
  ending on the rows' right keyline. Reset settings
  asks at the verb ("Reset every setting? The hotkey stays."); a keep picker opens under its row.
  The rail beside the pane picks the one section shown; Right on a section opens it and goes into its pane.
  A change applies and saves at once (`applySettings`). A control that does nothing now is
  left out, not dimmed: the QuickLoot options without QuickLoot IE (a note says so), its tags and icons with the
  info bar off, the icon range and size with icons off, the suggestion count with learning off, gear for crafting
  with crafting off. A Default or Auto choice says what it
  resolves to ("Default · All", "Auto · From storage").

**Windows.** The player drags a window (card, manager, and the question window of §4.4) by its head and sizes it by the corner grip (a 1.5 rem target drawn with two borders; the
manager in both directions, a card and a question in width). Each kind remembers its place and size across saves
(`layout`), as fractions of the screen and rem, so another resolution keeps it on screen. A window goes up to every
edge of the screen, and the manager sizes up to the whole screen (the user's asks: 2026-12-08 the top, 2026-12-10 the
sides, "there's invisible padding on the sides of the main menu"): no room is kept round a window, its frame (`.win`) is
its box, and the grip sits inside its corner, so the visible edge is the real one (lint `gutter`). Every edge and corner
sizes it too (the user's ask, 2026-12-10): the manager's four sides and four corners, a card's and a question's left and
right sides (their height follows what they show). The grab zone is the outer 5 px inside the border (`edgeAt`), never
outside it, with its cursor on hover (↕, ↔, the diagonals); the side held moves and the opposite one stays, within the
minimum and the screen, and a size taken from the left or the top is saved from the side that stayed. A scrollbar on the
edge stays the scrollbar's; a press on a row, a tab or a button there still clicks it, and only a drag of 3 px sizes
(the click is then dropped). A double click on the head
puts one back, both ways; Settings › Menus › Windows puts them all back. A card rests where it was dropped: a search
picker may lift it for room, sizing it keeps that resting place, and closing the picker brings it back down. Moving or sizing a window leaves an open question open.

Each tab is a list and the same card. The SMF panel's explanations are not carried over. Every window fades in
and out as one, the Dova Stash logo leading its head, top left, before the title (none above the window, so no
screen room is spent on it; a card inside the manager has none): one easing curve, the durations of §2 (Motion). Hover is a surface step; the white border is keyboard and gamepad focus
only (a mouse click leaves none).

### 4.3 Toasts

A stack of up to 3 lines at the top left, drawn while the page is closed too (the view stays shown, unfocused). They
take no clicks and no focus. Each line lasts 4 s and is as wide as its text (34 rem at most); it slides in (280 ms) and
fades out (180 ms), and the Size setting scales it. They replace `RE::DebugNotification` while Prisma is active.

A line never covers a window (the user's ask, 2026-12-10; `placeToasts`): the stack stands in the first screen corner,
top left, top right, bottom left, bottom right, whose room (34 rem by 9 rem, or the stack's own size when bigger) no
window overlaps (the manager, a card, a question, the spotlight), flush to that corner's sides, and in a bottom corner
it grows upwards. With no corner free (a manager sized to the whole screen) it takes the one overlapped least, a bottom
one on a tie, since a window's head and verbs are at its top. It is placed again only when a window comes over it
(opened, grown, dropped or sized), never while one is dragged, and the lines shown keep their corner as others come and
when the window closes; an empty stack starts again at the top left. Lint `toast` (a line over a window, at rest and
with the manager and a card dragged into the corners).

Every line leads with an icon (the user's ask, 2026-12-10: "relevant icons for every notification"), sized and
placed as a verb's beside its word (§3.2): the icon of what it reports, so Deposit's result shows `deposit`, a sale
`sell`, a display filled `fill`. The Controller names it with each line (`Controller::Notify(ui::Notice, text,
ui::Outcome)`, `UI/MessageBox.h`); a sort, fill or sale takes its verb's (`NoticeOf`) and its outcome from the result
(`OutcomeOf`). Three outcomes:
- **done**: the icon in the text's colour;
- **nothing** (nothing to deposit, everything already in place, nothing to sell or forget, a display already full):
  the same icon dimmed (`--dim`), so it reads as "nothing happened" before the words;
- **failed**: the `warn` mark in `--err` and a red rule, whatever the verb (a warning that is not a failure, such as
  what a saved template lacks, takes `warn` in the text's colour).
A line that names no icon (`Notify(text, failed)`) shows `warn` when it failed and `info` otherwise. The text keeps
the HUD wording minus the "Dova Stash: " prefix (`Host::Toast` drops it). Without Prisma UI the same line goes to the
HUD as plain text, prefix included.

| Icon | Notices |
|---|---|
| `deposit` | Deposit's result, nothing to deposit, nothing deposited (n left: …), Return to stash's result, mannequin has no armor to stash, a crafting session's "put n back" |
| `sort` | Sort all's result, a master's Distribute when it closes, everything is already in place |
| `retrieve` | Retrieve and Recover contents results, nothing to retrieve, "n materials at hand" at a crafting station |
| `restock` | Restock's result, nothing to restock, no restock targets here, restocked on leaving and at a door marked *When used* |
| `sell` | sold n for gold (Sell, a timed sale), nothing to sell, ‹chest› is now the sell chest |
| `undo` | bought back, undone (a learn) |
| `master` | ‹container› is now the master (of ‹area›) |
| `template` | ‹home› is set up, setup available, setup may not fit, part of ‹home›; set it up in ‹room› |
| `home` | press ‹hotkey› at a container to set up ‹home› |
| `restore`, `reset` | ‹home› restored; ‹home› reset |
| `add`, `remove` | an area added, managed again, now takes ‹category›, a template added back; an area removed, categories cleared, removed from setup, forgot learned items, nothing to forget |
| `rename` | renamed, area renamed, master container is now ‹name› |
| `off` | now ignored, no longer the sell chest, ‹display› won't be filled anymore |
| `fill` | put n items on display, ‹display› is used now / is full, n displays used now, the home's *Displays to fill* |
| `dress` | ‹mannequin› wears ‹set›, picks its own set, Redress's result |
| `remember` | ‹item› now goes to ‹container› (learned), outfit learned, outfit kept, outfit saved |
| `hide`, `share`, `done` | a template removed from the home; saved as template; keep rules saved |
| `warn` | every failure (no master here, setup file broken, no longer in that home, can't use…, not saved…, keep rules not changed), a saved template's warnings |

### 4.3a Persistent home warning banner

When the player enters a home (or applies a template) whose active layout references unresolved categories — a category
mod whose `requires` plugin is not loaded (such as Object Categorization Framework `OCF.esp`, Kome's Inventory Tweaks
`KIT.esp`, or a third-party category pack), a missing custom filter (`user.*`), or unknown category IDs
(`core::AnalyzeLayoutCategories`) — the plugin sends a `banner` message (`Host::SetBanner`). While no menu window is
open, the page draws an unfocused HUD banner near the top center of the screen (`.hud-banner`, `pointer-events: none`,
`--warn` border and `warn` icon, fading in over 280 ms and out over 180 ms), tailoring the impact wording to the affected
scopes (containers without a loaded parent fallback vs. broader fallback, displays, keep/restock rules) and showing the
player's hotkey via `KeyArt` (`Press [K] to acknowledge`).

Pressing the Dova Stash hotkey acknowledges and dismisses the banner (`Controller::TryAcknowledgeWarning`). The
acknowledgement is persisted per home cell and issue signature in `WarningAcks.json`, so it stays quiet across visits and
restarts until the template, bindings, or installed mods change (and clears automatically if the home loads clean). Inside
the menu, affected category chips wear a dashed `--warn` outline with the `warn` mark and a tooltip explaining what is
missing; eligible templates that use uninstalled category mods show a warning note in **Home → Templates** and on the
Setup card and ask for confirmation before applying.

### 4.4 Questions

Every question opens in place at the verb that asked (the user's rules, 2026-12-08: no separate pop-up; 2026-12-10:
"transitions to different menus kept to a minimum"). The verb's row turns into a one- or two-line confirm: the
question, a muted note saying what goes or stays ("Remove Notes? Contents stay."), then the answer with its icon and
**Cancel** (×) on the text's keyline. Nothing else moves, the window keeps its width (the question is laid out at the
row's width, `width: 0; min-width: 100%`, so it never widens the card) and its height changes only by the question's
own lines: measured at 1920×1080, the manager stays 983×645 for every question, a card keeps its width and grows by a
line or two (container Remove 164 → 220 px; a rename leaves it as it was). The rest of the window
stays shown, at 45 % and inert (`useInert`: `inert` and `.ask-dim` on each sibling up to the window, its head
excepted, so the X still closes the menu); it fades out and back in 180 ms. The verb is red only when something is
lost (Clear, Remove, Forget, Reset, Delete; not Turn off, Sell or Yes). Focus starts on **Cancel**, so Enter never
sells or removes by accident; Esc or Cancel puts the row back and focus on the verb. An open question takes the keys:
number keys and arrows reach only its answers (`scope()`), which have no number keys.

How: `confirmBox` (and a Controller question asked while a menu is open) records the verb last clicked
(`recentVerb`, a capture-phase click listener) as the question's `anchor`; the `Btn` that is that anchor hides itself
and draws `InlineAsk` in its place, so the question shows wherever the verb was, on a card, in the manager's detail, a
Home tab row or a list. When the verb's row is a flex row (a card's foot, a title row), the question takes the row
(`.ask-host`: its other children hide, so on a card Manage home steps aside). Rows with a question of their own draw
`InlineConfirm` directly: Recover contents, Retrieve's row, Change master's row, a backup date, the filter builder's foot, the
mannequin's set, outfit and category choices, Clear categories at the chips. A question no verb can hold (no anchor in
the DOM) falls back to the question window below.

A name renames the same way: the pencil after it (`InPlaceName`) makes the name itself the field, at its own font, size
and place, with ✓, ↶ (Restore name, once renamed) and ×; Enter saves, Esc cancels, F2 opens it, a click outside saves
a changed name. The card and the manager's detail title, and an area's name, use it.

Controller questions (`Host::Ask`, message `ask`): sell, buy back, a category suggestion, adding an area, replacing a
template. Asked while a card or the manager is open, they open at the verb that led to them like the page's own (in
the question window when no verb is in view); the answer goes back
unchanged (`answer`: the button's index, or none for Esc or a click outside). Sell asks with **Sell**, **Look inside**
and **Cancel** (DESIGN §8.8): Look inside closes the page, opens the sell chest, and the question comes back on its own
when the chest closes. With *Ask before selling* off (Settings › Selling) Sell asks nothing.

A question asked with no menu open (`alone`: a quick-key Sell from the world, a suggestion when a container closes, Sell's
question coming back after Look inside) has no menu to sit in, so it keeps its own small window: the text, the answers
with their number keys, focus on the last, Esc for none; answering it closes the page. Should a question ever come with a
menu open that has no card to hold it, it takes that window too.

The page's own questions (the plugin never sees these), each at its verb:

| Question | Note | Answer |
|---|---|---|
| Remove ‹container›? | n items inside (, they stay). Clears ‹routing›. | Remove · Empty to master |
| Move n items to your inventory? | ‹container› keeps its assignments. | Recover |
| Clear n categories? | | Clear |
| Turn off ‹container›? | Stops sorting and learning here. Items and categories stay. | Turn off |
| Forget the learned placement? | Items stay in place. The display will follow its fill rules. | Forget |
| Forget where ‹item› goes? | Sorting will use its category again. | Forget |
| Use the default? | This home will follow Settings › Displays. Each changed type shows its new value. | Use default |
| Forget n learned items? | They go by category again. | Forget |
| Clear n declined suggestions? | They may be suggested again. | Clear all |
| Forget n unused learned items? | They go by category again. | Forget unused |
| Make ‹container› the master? / Replace ‹master› as master? | Clears ‹routing›. ‹its warning› | Make master |
| Make ‹container› the master? (Change master's row) | ‹old› keeps its items. Clears ‹routing›. | Make master |
| Make ‹container› the sell chest? | Auto-sells after n h. / Sells what goes in. | Make sell chest |
| Retrieve n items? | ‹category› | Retrieve |
| Use / Reapply ‹template›? | Replaces your changes. | Use / Reapply |
| Use ‹template›? (a best template that may not fit) | It may not fit this home. | Use anyway |
| Remove ‹area›? | Its containers stop sorting from here. No items move. | Remove area |
| Restore ‹date›? | Replaces your setup. (broken file: The broken file is kept as .bak.) | Restore |
| Reset ‹home›'s setup? | A backup is kept. | Reset setup |
| Reset every setting? | The hotkey stays. | Reset settings |
| Used in n places (a filter's bin while it is used) | ‹the places›, or in Settings: Take it off each first. | Remove from here (opened from one of them) |
| Delete ‹filter›? (unused) | Nothing uses it. | Delete |
| Return n armor pieces to your containers? | | Return to stash |
| Use ‹set›? / Use ‹outfit›? / Use what it wears? / Save it as ‹name›? / Use ‹category›? | Clears ‹what it replaces›. | Use set / Use outfit / Use |
| Keep what it wears as its outfit? (Set mode) | Clears set: ‹set›. | Keep outfit |
| Delete ‹outfit›? | Mannequins keep what they wear. | Delete |

### 4.5 Global search and the spotlight

One search for everything the menus already search (the user's ask, 2026-12-10). The page builds one index from the
snapshots it has (`app.js` `searchIndex`: home, displays, global) and rebuilds it only when one of them is replaced, so a
key typed costs no plugin round trip. It holds:
- **Containers** (name, game name, role, categories and what they cover, learned items, area) and **displays** (name,
  kind, what they hold, categories, the items a unique is made for).
- **Categories:** every node of the category tree with what is stored of it ("61 items", Retrieve's counts) and the
  containers that take it, and the player's filters.
- **Learned** items and their containers.
- **Home:** its parts (Templates, Areas, Keep on player & restock, Selling, Setup file), its templates, areas and marked doors (which
  open Keep on player & restock, where Doors is), and its keep rules (Keep with their numbers, Never, Restock targets).
- **Settings:** each section, and each row by its label, its heading and its tooltip (`SETTING_ROWS`), so "restock" finds
  Restock (Quick keys), Restock after Deposit and Restock on leaving (both in Keep on player & restock) and the restock targets; every home's keep rules;
  the template catalogue.

As Google completes a name, a word typed matches at a word's start: in the name first (whole, its start, a word's
start), then what else it is found by, then the tooltip (there only from four letters typed: a tooltip is prose, so "res"
finds Restock and Reset settings, not every tooltip that says "resized"). Every word typed must match. What is found only
inside a word ("res" in Ores) is listed only when nothing matches at a word's start.

**In the manager: one search bar** (the user, 2026-12-10: "remove all other search bars for each main menu option.
This is the search bar going forward"). No tab has a search field of its own (Containers' and Displays' are
gone); a picker's search inside a card (categories, Retrieve, sets, keep rules) is a sub-task's and stays. A search icon
ends the tab row (*Search Displays*, the tab it is on). The closed and open states reserve the same space.
Clicking the icon or using the search chord focuses the field without moving the magnifier, tabs or pane. The focused
field gets the same underline as the selected tab. Narrow windows tighten tab spacing. **Scope:** the bar searches
the tab it is on (its placeholder says so, "Search Displays"): that tab's list narrows to what the query finds, as the
tab's own field did (a container by its name or a category it takes, "ingredients via Alchemy"; a display by its name,
what it holds, its kind, area or categories) and to what the bar finds there,
and the tab's filters sit in the bar (Containers' **Learned** — All, Learned, Not learned; Displays' **Kind** and
**Status**, including Learned and Not learned). **Everywhere** is one press: the globe in the bar
(lit while on; its tooltip says how to go back), or the suggestions' last row, *Search everywhere* with how many more
matches the other tabs hold, one arrow press up from the field; Everywhere also includes the **Learned**
filter (All, Learned, Not learned). Everywhere, nothing narrows: every tab's matches show,
the rest dims, each tab counts its matches, and the suggestions say where each lives. A tab switched to while searching
takes the query, scoped to it again; nothing of the bar is kept for the next open. The spotlight's *Open in Dova Stash*
opens it everywhere, as the spotlight searched. Outside a home there is one tab (Settings), so no globe. Why the globe:
it is the same component as the tab's filters, in the same place, one press with its state always in view, and the
suggestions' row reaches it from the keyboard without a new key (Tab already takes the completion).
The best completion appears after the caret in grey. After keyboard or d-pad navigation it follows the selected
suggestion when that name starts with the query. A different prefix hides the completion. An all-lowercase
query keeps its preview lowercase. Tab or Right accepts the name with its original capitalization. A light
edge marks the row Enter will open, even with the pointer over another row. The list starts with up to six
suggestions. **Show more** gives the remaining count and reveals up to six more at a time, selecting the first
new result. The typed part stays muted. Everywhere includes the tab or the setting’s section beside the gear.
Every matching display piece is selectable in the manager, even when several share a state. Each result names
the item and its location (*Ebony Mace · Weapon Rack 17*). Container and Spotlight results that group additional
matches give their count in words (*2 more*). The item’s icon comes first when available, with the display kind
as a fallback. A whole name ranks above a partial match. In the manager, long names wrap so even the display number stays visible. Spotlight shortens the place first.
Arrows move the highlight. Enter selects that result, or the first one when none is highlighted. Everything that is not a match dims, still
usable: tabs, rail rows and their group headings, display rows, Home's folds, Settings' sections and rows;
what matches is marked (the accent, underlined). Displays opens the kinds that hold a match and leaves the others folded.
Kind and Status constrain the tab count, inline completion, suggestions and display list together. When a detail
card is visible, suggestions open below its heading. Selecting a matching piece keeps the query and other matches
available for comparison in both Displays and Everywhere. Scoped selections also keep the active filters.
Resizing the manager keeps the highlighted piece in view. Other results
put their name in the bar and drop filters so the destination is visible. A category lists the containers that
take it. A Home result opens its fold and a Settings result focuses its control. An empty list replaces both
panes with a single **Clear** action that returns focus to search. Esc clears the query, then the tab's filters,
then closes the bar with focus back on its icon.

**Over the game: the spotlight.** The search chord (the quick-key modifier with `[Input] iQuickSearch`, F by default,
DESIGN §11.1) with no menu open opens the spotlight (ctx `spotlight`, `PrismaStashUI::OpenSearch`), taking the keys
as the other menus do (the game pauses only with `bPauseGame`, §3): one field near the top third of the screen with the same completion, and under it the matches
as they come, grouped by kind (the best group first, five each with the group's count), each with its mark (the
category's icon, the display kind's, the master's logo), a line saying where or what it is, and a count with its unit.
A matched item uses its own status in both search menus and on the filtered Displays rail. When a display has
several matches in different states, each appears separately in results. The tab count still counts displays.
The unfiltered rail previews two lines of contents. For an item match it shows every matching piece, wrapping
long names and keeping the status marks aligned. Highlighting part of a word preserves its spacing.
Choosing a piece opens its folded list and highlights the exact row without changing the saved fold preference.
On a short window the display heading stays in view while the highlight is active. A selected missing piece
keeps its name at normal brightness and the word *Missing* stays muted. Case slots keep their own identities.
If an item is on one slot and available for another, the rail groups the slot marks under one name and the
player can select either result from the suggestions. The tab still counts one case. A target awaiting placement appears under its own slot or plaque. Only a known state gets
an availability label. A name alone is enough to mark the row.
When a new filter has no results, the previous row’s actions disappear. An edit to the selected row can still
finish if it stops matching during that edit. The manager’s suggestions accept d-pad Up and Down and A. The empty ring means **Missing**, the half ring
means **Available** with the holder in the tooltip, and the full ring means **On it**. Other items on the same
display do not affect this status. A display matched by name carries the state mark that the Displays rail shows (`StateMark`, `displayRing`: full, partly
filled, empty, not used, off, can't fill, with the same tooltip), in the manager's suggestions too; its line says each
thing once: no state word (the mark says it), its kind only when the name doesn't (*Weapon Rack 1* has none), what it
holds without the name it is called by (a plaque named for its item).
Arrows (d-pad) move, and **Enter** (A, a click on the row) goes to where Dova Stash keeps the result instead of running
a search there (`landingOf`): a container or a display, its detail; a learned item, its row in its container's Learned list (opened, scrolled to); a category, its chip on the container
Sort all sends it to, as the planner picks it (`takerOf`, DESIGN §7.4: a filter only where it is bound; the master when none takes it); a keep rule, template, area or door, its row in its Home fold; a
setting, its row, focused. The row lands lit (`.landed`) until the next key, click or button, and focus never lands on
a verb inside it (a stray Enter must not remove a keep rule). There is no chord for it: the Dova Stash hotkey held with
Enter, which went there until 2026-12-11 while Enter opened a card, never reached the page in game, and the user ruled
out Shift + Enter too, so Enter does it (and a card is one click away in the detail). The chosen row (the one under the
mouse) ends in its key, in the player's own button art: Enter and *Go to* (with a gamepad in use, A). A click on the
key does it. The last row, **Open in Dova Stash**, shows Enter alone and opens
the manager with the same search on the tab of the best match. Esc (B) closes, or first folds what a landing opened.

*The keys are the player's.* The quick-key modifier and the search key are read from the settings when pressed; the
hotkey types into the spotlight's field like any key (a letter hotkey as the modifier: the search chord takes its letter
back out, `chordUndo`). *Chords on purpose:* in a text field (the spotlight's, the manager's search, a rail's filter, a
rename) the search chord fires only when its key goes down and up while the modifier is still held. Typing rolls over: the modifier let go first ("breakfast",
k up before f up), the key down within 30 ms of the modifier, or another key down before the key is let go; then the
key types, in order. A Shift modifier needs 200 ms of Shift first, as a typed capital brings Shift in just before its
letter. Outside a text field a chord fires on the key's press, as before.

*Naming a key.* Ultralight leaves `KeyboardEvent.code` empty in game, so the page names a key by its code where the
event has one, else by its Windows key code (`keyCode`), else by `KeyboardEvent.key` (its characters on a US layout,
shifted or not, or its name: `keyIs`). A key none of these names (a numpad digit, mouse buttons 6 to 8) comes from the
game: the plugin's input sink sends the hotkey and the modifier (the hotkey can be the modifier) going down and up as `held`, before Typing Mode's
check. A key the page's own events have named keeps to them, as they come in order with the other keys and `held`
comes in its own time. A key binding's press comes from the plugin the same way (`captured`).

*Key art* is SkyUI's `Interface/skyui/buttonart.swf`, sprite `ButtonArt`, whose frame N draws SKSE key code N (keyboard
1–255, mouse 256–265, gamepad 266–281), so the art is whichever skin's copy of that file wins (SkyUI's grey caps, Nordic
UI's plates, Dragonborn's frames). The plugin draws the frames as SVG (`core::SwfSvg::SymbolFrameSvg`,
`IconService::KeyArtSvg`) into `global.keyArt`; a key with none is named in plain text ("Enter"), as the game names
keys without SkyUI. Outside a home you set up the search chord still works and the spotlight searches
Settings alone, with a muted *Settings* at the field's end saying so; Open in Dova Stash opens Settings.

## 5. Feature parity map

The inventory (2026-12-04) is the checklist. ✓ = in the first slice. *Where* names the retired surfaces.

| Feature | Where | New place |
|---|---|---|
| Deposit / Sort all / Restock | home menu, panel | Home card verbs ✓ |
| Retrieve by category | lists, panel | The master's card in the manager, Retrieve row ✓ ("Retrieve · 10,005 items": what is stored); not on the hotkey card (2026-12-08) |
| Sell now / Buy back | home menu, container menu, panel | Home card ✓; sell chest card ✓; manager Home tab ✓ |
| Browse a container | Advanced › Browse, panel | Container card Open ✓; manager rail |
| Container role (master, sell, ignore, remove) | Container setup list | *Use as storage?* switch; Make master, Make sell chest, Stop selling; Remove ✓ |
| Categories (2-level picker, `*`) | lists, panel | Chips + picker ✓ |
| Rename / restore name | UIExt text box, panel | Inline title edit ✓ |
| Learned per container | lists, panel | Container detail Learned fold (per-item Forget, Forget unused, Forget all) ✓ |
| Suggestion accept / decline / ask again | message box, panel | Question when the container closes ✓ |
| Use template / specific / hide | lists, panel only | Setup card ✓; manager Home tab ✓ |
| Save as template (+ overwrite, warnings) | UIExt box, panel | Manager Home tab ✓ |
| Restore backup (latest / any) | lists, panel | Setup card ✓ (latest); manager Home tab ✓ (any) |
| Reset setup | Advanced, panel | Manager Home tab ✓, asks (§4.4) |
| Areas: add / rename / remove | box + UIExt text, panel | Area card ✓; manager Home tab ✓ |
| Door marks (restock when used, never) | new | Door card ✓; manager Home tab ✓ (Doors) |
| Display: use, categories, fill, take down, stop | display list, panel | Display card ✓ |
| Displays to fill (home `autoFill` and `manualFill`), Use all of a kind | panel only | Manager Displays tab |
| Mannequin: modes, sets (owned / all), redress, stash, remember, dress by hand | lists, SMF window | Mannequin card ✓ |
| Keep on player & restock (home, defaults) | panel only | Manager Home tab ✓ (home); Settings tab ✓ (every home) |
| Sales history | panel only | Manager Home tab ✓ |
| Settings, press-to-bind | panel only | Manager Settings tab ✓ (key capture in JS); hotkey outside a home ✓ |
| About / diagnostics | panel only | Manager Settings tab: Problems (every diagnostic) and the bug-report details ✓ |
| Templates catalogue (installed or not, needs, conflicts, issues) | panel only | Manager Settings tab ✓ |
| Display filters, rescan, fill here "as in Settings", Use all confirm | panel only | Manager Displays tab ✓ |
| Area prompt, sell confirm, suggestion box | Controller message boxes | `ask` ✓ |
| HUD notifications | DebugNotification | Toasts ✓ |
| Always send this item here (new) | — | Phase 4: QuickLoot / inventory item card |

## 6. Actions (`act`)

Each action maps one to one onto a Controller call, with the cell checked there:
- `op {op: Deposit|SortAll|Restock|Retrieve, pattern?}`;
- `makeMaster`, `makeAreaMaster {area}`, `setIgnored {on}`, `setSell {on}`, `remove`;
- `recoverContents {ref, count}` sends the placed container and the count the player confirmed for rechecking.
- `toggleCategory {pattern}`, `clearCategories`, `setLabel {label}`, `browse`;
- `saveFilter {filter, ref?}` (`filter`: `{id, name, overLearned, groups: [{any, conditions: [{field, op: is|not, value}]}]}`,
  `id` empty for a new one, bound to `ref`), `deleteFilter {id}` (refused, *Filter not deleted: used in n places*, while
  anything uses it; nothing is unbound), `removeFilterUse {ref, id}` (the filter off that container or display only,
  through the picker's own `changeCategories` / `changeDisplayCategories`), `restoreFilters`, `previewFilter {filter, seq, ref?}`
  (answered by `filterPreview`, §3.1; with `ref` the backtest for that container, `sort::PreviewFilter`, nothing moves); the home snapshot carries `filters [{id, name, parent?, spec?, uses}]`
  (`uses`: `[{kind: container|sell|display|keep|everyHome|file, name?, home?, here?, ref?}]`, every place it is used,
  worked out afresh by `HomeRegistry::FilterUses`),
  `filtersProblem` (`missing` \| `broken`) and `filtersBackup` (the copy's date);
- `forgetLearned`, `removeLearned {item}`, `forgetStale`;
- `acceptSuggestion` / `declineSuggestion` / `clearDeclined {category}`;
- `sellNow {ref?}`, `buyBack`;
- `useTemplate {source?}`, `usePartOf`, `setTemplateHidden {source, hidden}`, `restoreBackup {path?}`,
  `resetHome`, `exportTemplate {name, overwrite, learnedAsForms}`;
- `addArea {label}`, `renameArea {area, label}`, `removeArea {area}`;
- `setDisplayUsed {on}` (on a learned display, on forgets what it learned), `toggleDisplayCategory {pattern}`,
  `fillDisplay` (Put back on a learned display), `takeDown`, `useDisplays {refs}`, `setFillDisplays {fill|null}`
  (0-63: Uniques 32 plus a bit per kind). A display row carries `learned`, `putBack` and `pieces [{name, state:
  on|have|missing, where, icon}]` (a learned display's contents, else a mannequin's outfit pieces, each with where it
  is: on it, on the player, or the stash container's name), computed when the snapshot is built;
- `setDoorRestock {mark: auto|always|never}` (a door's mark, DESIGN §8.7; the home snapshot carries `doors [{ref, name,
  mark}]`, the marked ones);
- `redress`, `stashArmor`, `rememberOutfit` (Keep outfit, What it wears), `clearMode`, `dressByHand`, `chooseSet {set|null}`;
- saved outfits (DESIGN §8.4): `saveOutfit {name}` (what it wears, named, becomes its outfit), `useOutfit {id}` (then
  Redress), and with no `ref`: `renameOutfit {id, name}`, `deleteOutfit {id}` (mannequins keep their pieces),
  `restoreOutfits` (Outfits.json's newest copy). The displays snapshot carries `outfits [{id, name, pieces, missing?}]`,
  `outfitsProblem` ("broken" or "missing"), `outfitsBackup` (the copy's date), and per mannequin `outfit`, `outfitName`
  and `custom`;
- `setKeep {keep|null}`, `setGlobalKeep {keep}`, `applySettings {settings: {section: {key: value}}}`, `resetSettings`
  (defaults, the hotkeys kept);
- the page opens §4.2 itself (no action).

Every action carries `cell` (the cell id the card was opened for) and `ref`.

## 7. Phases

1. **Foundation (this branch, first slice).** This phase covers:
   - the vendored API, host, JSON bridge and serializers;
   - the action dispatcher;
   - `PrismaStashUI` as the world UI;
   - cards for container, home, setup, display, mannequin, area and part-of;
   - toasts and questions;
   - deploy and package of `Data/PrismaUI/views/DovaStash`;
   - a browser preview (`tools/prisma-preview`) with mock snapshots.
2. **Manager.** Done. Containers, Displays, Learned and Home tabs (templates, save as template, areas, sales,
   backups, reset).
3. **Settings + Keep.** Done. The settings form over `Settings::Values` and key capture in JS, the keep rule
   editor, and About.
4. **Beyond SMF.** These are things the old toolkits could not do:
   - an item card from QuickLoot or the inventory ("always send here", a keep rule);
   - a home map of areas and containers drawn from the layout;
   - live search across every container's contents;
   - drag a category chip from one container to another.
5. **Retire.** Done 2026-12-08 (the user's decision: Prisma UI only, VR included). Removed: the UIExtensions lists
   and text box and their logo, the SKSE Menu Framework panel (every page) and its vendored header, the native
   message-box menus, and the `[UI] iMode` (*Style*) and `bCenterMenus` settings. Kept: `PanelModel`/`DisplaysModel`/
   `ArmorSetsModel`, which the Prisma page serializes. Without Prisma UI the plugin logs an error and shows a
   notification.

## 8. Testing

- **Core** is unchanged: `core-tests`. The SWF converter's tests (`tests/SwfSvgTests.cpp`) build their SWFs byte by
  byte; the hidden `[.swf-local]` case converts real icon SWFs (decompressed bodies in `DOVA_SWF_SAMPLES`) to SVG
  files for a side-by-side look.
- **Player workflows** run with Node in `tools/prisma-preview/council/`. Run `node feedback.js` for in-place
  confirmations, search navigation, protected filters, quick keys and rebinding. Run `node item-search.js`
  for item states and `node display-settings.js` for per-type timing and inheritance.
- **The view** runs in a browser with `tools/prisma-preview/index.html`, which feeds mock snapshots through the
  same `dovaReceive` and logs `dovaSend`. Every card state is in its fixture list. `icons.js` holds a few category
  icons as the plugin converts them, and `?icons=0` shows the dots the page falls back to. Check it there first: it is
  WebKit like Ultralight, but Ultralight is ES2022 with CPU rendering, so check the real thing in game too.
  `?ultralight=1` plays the game's browser for keys: `KeyboardEvent.code` is empty (`=2`: `keyCode` too), and the
  hotkey and the modifier also come as `held`, as the plugin sends them.
- **In game:** every AutoTest profile enables Prisma UI (`install.ps1` lists it with the base mods since 2026-12-08),
  so plan 26 (`26_PrismaCards`) runs with the rest. It checks the card each hotkey target
  opens (`prismaCard`: `Host::Open`'s last context) and a question (`prismaQuestion`: `Host::Ask`'s last), and drives
  the page headless with `prismaSend` (a message as if the page sent it: `act`, `answer`, ...), `prismaAnswer` and
  `prismaClose` (TESTING §9.4). Reading back toasts and the rest of the cards' acts is phase 2.
- Inspector: `[UI] bPrismaInspector = true` opens Prisma's web inspector over the game.
