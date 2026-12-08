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

These rules come before anything else in this document.

1. **The situation picks the screen.** What the hotkey found is the context:
   - a container, the master, a display, a mannequin or a bookshelf;
   - nothing, in a home;
   - a home with no setup;
   - an area next to a home.

   The card for that context shows only that thing's state and the verbs that apply to it. Nothing else is
   reachable from it, except the one way out to the whole home (the manager).
2. **No explanatory text.** Labels are nouns, buttons are verbs, state is a value. The UI carries no helper
   paragraphs, no "this will...", no tooltips restating the click, no "Dova Stash:" prefixes, and no "...".
   When something needs a reason, it is one muted line that appears only when that is the case: "Out of reach",
   "Respawns". Destructive verbs ask in the question window (§4.4); verbs that lose nothing confirm inline, if at all.
3. **State is a control, not a sentence. No buttons unless needed** (the user's rule, 2026-12-08): choosing among
   options, a filter or a setting with three or more choices, is one dropdown (`Dropdown`: "Kind  All", the list opens
   under it, the page's own since Ultralight draws no `<select>` popup), never a row of buttons. Buttons are for verbs,
   and for the two controls whose choice is the action itself on a card (a container's role, a mannequin's dressing).
   - A container's role is one segmented control: Sorted · Master · Sell · Off. A container not in the setup reads
     Off (it sorts nothing), and Sorted or Sell sets it up. A segmented control's first focus is the chosen option,
     never another one (a focus ring reads as a selection).
   - Its categories are chips you remove with ×, and one **+** adds more.
   - A display in use is a switch.
   - Counts are plain numbers.
4. **A menu opens the way it was left** (the user's rule, 2026-12-08). The manager's tab (the hotkey's long press
   opens the last one), each tab's search, the Displays *Kind* and *Show* filters and folded kinds, the Settings section
   and open disclosure, the template catalogue, the Home part and sales list, and a card's open lists (Learned,
   Routing, Saved outfits, per container) are kept in `store.prefs` (`usePref`), saved to
   `SKSE/DovaStash/PrismaView.json` 400 ms after the last change; a value back at its default is dropped. Sub-tasks
   (pickers, forms, questions, solo panels) always start closed. Each scrolling pane (the manager's rail and detail
   per tab, Settings per section, a card's body per kind) opens where it was scrolled (`scroll.<where>.<pane>`, restored
   once its content is there, up to 1.5 s). The wheel scrolls three times Ultralight's step, at least 90 px a notch.
5. **One component per thing, everywhere.** The container card the hotkey opens is the same component as the
   manager's detail pane. Learn it once.
6. **Keyboard, mouse and gamepad are equal.**
   - Every card works with arrows, Enter and Esc.
   - Number keys run the verbs (Retrieve has none).
   - Esc (gamepad B) is the one key that closes menus; with the mouse, the **X** in the window's head does the same
     (the hotkey card's top right corner, the manager's head; a card inside the manager has none, and first focus
     never lands on it). The Dova Stash hotkey starts quick-key chords and long presses
     (DESIGN §11.1), so while the page is open it does nothing of its own; a hotkey on a menu key (Enter, Space, Tab, an
     arrow; d-pad, A) keeps that key's menu job.
   - Esc closes what is open inside the window first (a picker, a form, a question, an open fold), then the whole
     menu, from the manager too. Gamepad B goes back one step (from the manager, to the card it opened from).
     In game the plugin forwards Esc (`{t: "escape"}`; Prisma UI's focus menu keeps the key from the page), and the
     page ignores its own Esc key there; a browser preview uses the key.
   - Hover help: any control with `data-tip` (Toggle, Seg option, Row, Btn, KeyBind, Fold take a `tip`) shows it in one
     floating label after 350 ms, kept inside the window; mouse only, never on a gamepad. Every setting, every choice of a
     segmented control and the setup controls (roles, fill modes, folds, template and keep-rule verbs) have one, held in
     one `TIPS` table. A tip says what the control does and when it applies, never the label again; buttons whose label
     says it all (Remove, Rename, Back) have none.
   - Gamepad A/B map to accept/cancel (Prisma's `controls` events), and the d-pad moves focus.
7. **Cheap to draw.** Prisma renders on the CPU, so the UI uses no blur, shadows, gradients or filters. It keeps
   the brand's flat black, white and gray hairline look (EDITOR-UX §3.1). Colour marks state only: ok, warn,
   error, and a category's mark: the player's own icon for it (§3.2), or its colour dot when there is none.
   - The page takes the editor's tokens and the design protocol the repo's design skills settled (`unslop-ui`,
     `unslop`, `impeccable`; EDITOR-UX §3.5 and the root `DESIGN.md`). The in-game scale starts at a 4 px grid,
     36 px controls and list rows, 24 px card insets, and 28 px category chips at 1600×900. Jost stays readable
     at game-viewing distance, with plain tabular counts and category marks: the player's icons (§3.2), else colour
     on 6 px dots.
   - A chosen state is paper text with a 2 px underline; the one white fill is the card's primary verb.
   - Fonts ship as fixed weights (`Jost-Regular`, `Jost-Medium`, cut from Jost's variable font). Ultralight lays a
     variable font out with wrong advances, so the letters run into each other in game while a browser shows them
     right: the preview cannot catch this.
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
| `global` | GlobalSnapshot: settings, every home's keep rules, templates, diagnostics, key clashes | built and after a settings change |
| `icons` | `svgs[]` (each distinct icon once) and `of {"<category id>" \| "*": index}` (§3.2) | once per page load, before the first snapshot |
| `sets` | armor sets with coverage, plugin and piece names | mannequin card or manager open |
| `open` | `ctx {kind, cell, ref?, area?, template?}` | hotkey |
| `close` | — | the game closed it (load, cell change) |
| `toast` | `text`, `failed` | every `Notify` |
| `ask` | `id`, `text`, `buttons[]` | Controller questions (sell, suggestion, area) |
| `filterPreview` | `seq`, `items`, `names[]` (the first few) | answer to `previewFilter` (§6): what the filter being built takes in this home |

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
- **Held items:** what a display holds shows the icon the player's inventory shows for it (`icons::ForItem`:
  `core::SkyUIDefaultIcon`, a cuirass, boots, a sword, in the configured item SWF, uncoloured under SkyUI's
  `icons.item.noColor`; I4 rules are not applied), else its category's. The `displays` message carries them as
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
- **Protocol:** the host sends `{t: "icons"}` once per page load (`PrismaJson::IconsJson`), each distinct SVG once.
  The page keeps each as an `<img>` data URI. Ultralight draws SVG images, and an image keeps its gradient and clip
  ids to itself.
- **Fallback:** a category whose icon has no SVG keeps its colour dot. That covers a missing SWF or label, an empty
  frame, bitmap art (some single-icon I4 packs), LZMA SWFs, and anything else the converter does not draw. The
  page shows no icon until `icons` arrives.
- **Size:** marks sit in a fixed slot so rows never jump: 24 px in lists, 20 px in chips and the rail. A dot sits
  centred in the same slot. The rest of the dot rules hold for marks: a row whose mark equals its group's leaves it
  to the group, and a display's picker shows marks only when they differ.
- **Names:** a rail mark stands without its category's name, so hovering one shows the name ("Light Armor"); the
  master's mark is the Dova Stash logo ("Master") and a sell chest's SkyUI's "All" icon with the gold icon as its
  badge, half size in its bottom-right corner (`icons::SellIcon`, `@sell` in the `icons` message, composed by
  `core::ComposeBadgeSvg`; "Sell chest"). Marks beside
  their name (chips, pickers, lists) show none. A keep rule naming an item shows the icon of its category (the plugin
  classifies it: home `keepCategories`).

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
  but readable; the verb leads). A keyed
  button is always framed (a filled one already is), so the key sits in a frame's corner, and pads its left to clear
  it; a big centred verb needs no pad. With a gamepad the keys hide and so does the pad.

Turning `bMatchGameUI` off reverts immediately to the bundled monochrome Jost styling.

## 4. Screens

### 4.1 Context card (the hotkey)

A vertically centred column on the right, 480 px wide at 1600×900. The mannequin card has room for the longer
actions. The cards leave the crosshair and the thing the player looks at visible. Their parts, top to bottom:
- the title, the thing's own name in the Jost heading;
- one muted line of identity (area · role);
- the state controls;
- a row of verbs.

**Container (sorted)**

```
End Table                                  Upstairs
[ Storage | Master | Sell chest | Off ]
● Potions ×   ● Poisons ×   Add category
─────────────────────────────────────────────
[1 Open]  2 Rename                     Manage home
```

- A category suggestion never shows on the card or the rail: it is asked once, as a question, when the container
  closes (§4.4).
- What it learned, its item bindings and its declined suggestions show only in the manager (§4.2).
- A container that isn't set up shows the role control and **Manage home** alone (Open and Rename come with a
  role): **Storage** opens the category picker, whose exit reads **Back** until a category is picked. So does Storage on
  an Off container with nothing to route. Storage shows as chosen while that picker is open; nothing is saved until the
  first category, so Back, Esc or another role (Off included) drops it and the container stays as it was. **Sell
  chest** is offered only while no other container (in the same area) is the sell chest: like the master, it is
  changed from the sell chest's own card. **Remove from
  setup** shows on the card only for a container set Off; otherwise it is the manager's, whose detail reads *Not set
  up* beside the name of a container without a role.
- **Add category** opens the category picker under the chips, the rest of the card staying where it is (the user's
  rule, 2026-12-08: a picker expands below what opened it, never as a window of its own): the trigger reads **Done**,
  then a search field and the category tree. The tree opens folded, groups only, each opened by its chevron (by mouse) or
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
  it is open. On the closed card a chip a wider one covers (Skill books under Books) is not shown, and Add category hides when
  every choice is chosen or covered (Everything, All books): that chip's name opens the picker and its × clears it.
  A chip's name is text; only its × removes it, and focus moves to the next × or Add category. Only "*" and a
  "<id>.*" cover another choice: an exact id saved beside its group ("books" with "books.*") keeps the group's chip,
  and removing it shows the exact one. A group's learned count shows
  only where its categories don't already show the same number. Retrieve and the
  keep-rule picker fold the same way.
- **Advanced** is the funnel at the right of the category picker's search field (container cards only, DESIGN §7.3).
  It turns the picker into the filter builder in place: the search field becomes the name (a tag icon, the live count
  "3 items" at its right, the first names in its tooltip, following the rows a moment after each change through
  `previewFilter`), the lit funnel goes back to the tree. Under it the rows, each a phrase: field and operator as quiet
  dropdown words (Type, Name, Keyword, Plugin, Enchanted, Weapon type, Armor type; is / is not, contains / excludes for
  Name), the value in its box (a dropdown, or text for Name, Keyword and Plugin, where commas list several), × to take
  the row out. One line under them: + adds a row (focus on its value), **All / Any** (a dropdown, from two rows), the pin
  switch **Beats learned**, then the bin (an existing filter's **Delete**, which asks in place) and **Save** (off without
  a name and one filled row): it saves, binds a new filter to this container and closes the picker. A new filter starts
  from the container's type and an empty Name row. Saved filters show in the tree under their group (Books ›
  Journals, else **Filters**) with a pencil on hover or focus, and as chips whose name opens the builder on them. Esc
  closes an open list, then a delete question, then the builder (back to the tree), then the picker. When
  `Filters.json` is broken or missing the builder says so with **Restore** (the backup copy); Save stays off while it is
  broken.
- **Master** asks only when it would clear something (its categories, what it learned, its item bindings; a custom
  name stays, since it is written onto the reference) or the container has a warning or note (the Sack's "Respawns:
  what you store here can disappear.", under the loss line), the same test as Change master: one line under the role, "Clears routing: Potions, Poisons · 12 learned · Replace Chest as master · Cancel" (the
  routing, never the items: the routes the card shows, so Alchemy over Potions is "Alchemy"; one or two by name, three or more
  as a count, item bindings as "3 item routes"); declined
  suggestions count too ("1 declined suggestion"), for Master, Change master and Remove alike. **Sell** asks
  there only with timed selling on ("Auto-sell after 24 h"); otherwise nothing is sold until **Sell**, which
  asks, so the role applies at once. While it asks the card shows only the title and the question (the role control returns with Cancel, focused on
  the role that asked), and one question is open at a time.
- Rename edits the title in place with **Save name** (disabled while the field is blank), **Restore name** (once renamed: the snapshot's `gameName` is
  the base object's name, since the rename is written onto the reference) and **Cancel**. **Storage** from Off or Sell
  clears the sell flag Off keeps underneath, so a sell chest set Off never comes back as one. **Remove from setup**
  (the container leaves the setup; its items stay) asks only when it would clear something, with the card to itself, and puts focus on **Cancel**. An open confirmation takes the keys: number keys and arrows don't reach
  the verbs behind it.
- A container made the master here becomes the home card (Deposit, Retrieve, ...). Set Off, **Open** is a quiet verb.
- Removing a chip moves focus to the next chip, else to **Add category**. Closing a picker returns focus to the
  control that opened it.
- A container that is out of reach shows its reason and **Manage home**; renaming or removing it is the manager's.
- Every visible verb carries a number key in reading order (hidden on a gamepad): 1 to 9, then 0. The home card is the exception: its verbs
  carry their quick keys (DESIGN §11.1: Deposit 1, Sort all 2, Restock 3, Open master 4, Sell 5 by default) and sit in the order of
  those keys, reading left to right and line by line (*Open master* is a row above Sell, not a footer verb), so a chord
  in the world does what the card's same number does; Retrieve and Buy back have none. A card's title shows the whole name, wrapping onto as many lines as it needs. The foot's verbs wrap among
  themselves, and a long one (Open <a renamed master>) wraps its own label at the card's minimum width; **Manage home** keeps the top-right corner. Red marks only the verb that confirms a loss, never the
  one that asks.

**Master / nothing targeted (the home)**

```
Breezehome                                    Hall
[1 Deposit]  [2 Sort all]  [3 Restock]
[4 Sell 14 items · 862 g]
Retrieve                                        412 ›
──────────────────────────────────────────────
[5 Open Chest]                            Manage home
```

- Restock shows only when a quota with a target above 0 restocks, as the home's rules are now (turning the last
  restocking quota off removes it; `core::RestockApplies` checks the same).
- Sell shows only with a sell chest, and Buy back only after a sale; each carries its count and gold on the button,
  and the item lists stay in the questions and the manager. The container's role reads **Sell chest**; its action
  reads **Sell 14 items** (that chest's count, "Sell now" when there is none to show).
- **Retrieve** sits under the other verbs and has no number key, so a stray digit never starts taking things out.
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
  inline, "Retrieve 70 · Potions · Cancel" in place of the list. A count refresh that drops the row asked about returns to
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

With a saved setup of the player's own the card leads with **Restore last setup** (its date on a second line; DESIGN
§6.2, "Restore your last setup"), and every template is under Other ways. Otherwise the best template leads: it reads
**Use template** when it carries the home's own name, otherwise **Use <name>**, with its author's name on a second
line unless it is one of ours (Dova Stash).
**Other ways** opens the other templates for the home, each named ("Use Breezehome"; credited by author; the first
nine keyed; the best one keeps its "May not fit" question), as one aligned list with "Make Chest the master" and, next to a home, **Add to <home>** (opening the area's name with Add
to <home> and Cancel, the card to itself; the field shows at once when joining is the only way), with the card to themselves and **Back** in the title row. With no
template to use they show at once. A broken setup file shows "Setup file broken", **Restore <latest date>** and
**Reset setup**; each asks alone (reset: "Keeps the broken file as .bak"), and the older dates are the manager's.
The hotkey opens this card in a home with a broken file (`IStashUI::OpenSetupRecovery`). A template that may not fit asks on one line: "May not fit this home · Use
Breezehome anyway · Cancel"; Cancel returns to the template's button. Versions are the manager's (§4.2).

**Display (rack, plaque, case, bookshelf)**

```
Weapon Rack                                   Hall
Auto-fill                                     [on]
● Swords ×   Add category
Holds   Ebony Sword
Fill now                                Manage home
```

A rack, mannequin or bookshelf without categories says what it takes before Add category: "Any weapon", "Any armor",
"Any book". Fill now shows only when it can fill (the reason shows instead). When the home's fill mode leaves the display out
("Home auto-fill off"; "Home auto-fill off for weapon racks" when the home's set leaves that kind out), the card shows that, what it holds, Take down and Manage home; Auto-fill and its
categories are the manager's, and so are Made for and Takes. A mannequin's hotkey card says what is off in place
of Auto-fill ("Home auto-fill off", "Home auto-fill off for mannequins") and keeps its dressing mode and verbs. In a display's flat category list a choice a chosen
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
[ By category |  Set  | Outfit ]
Armor set                              Ebony ›   (Set mode only)
Wears
  [cuirass icon]  Ebony Cuirass
  [boots icon]    Ebony Boots
Outfit mode, worn pieces not the saved ones:
Saved outfit   Daedric Armor, Daedric Boots   (3 or more: "Saved outfit · 4 pieces ›", folding back on Esc)
[Remember outfit]                              (under the Wears list)
Redress   Dress by hand   Return to stash   Manage home
```

The segments always name the mode. In Set mode an **Armor set** row under them names the chosen set, and it (or the
**Set** segment again) opens the set picker. **Wears** lists every worn piece, one per row, after the icon the
player's inventory shows for it (`holdsIcons`, §3.2: a cuirass, boots, gauntlets), unfolded. While it is open nothing else on the
card shows; **Back** or Esc returns to the segment, and picking the set already chosen changes nothing. A set
clears the mannequin's categories and saved outfit (`ArmorSetMenu`), so picking one with either asks first, the
picker kept behind it: "Clears routing: Heavy armor · Use Elven · Cancel" (or "Clears saved outfit"); Cancel returns to
that row. **Outfit** asks the same when it would clear categories or the chosen set ("Clears set: Daedric · Use
outfit"), and the first category picked after Outfit or Set asks when it would clear a saved outfit or the set
("Clears saved outfit · Use Light armor", "Clears set: Daedric · Use All armor"), Cancel returning to that option. On the hotkey card **Wears** shows only while the mannequin is used (Auto-fill on). From Set or Outfit, **By
category** opens the category picker (its exit reads **Back** until a category is picked, then **Done**) and applies with the
first category picked; Esc keeps the old mode and returns to **By category**. **Outfit** is offered only while the
mannequin wears something (or is already in Outfit mode). In Outfit mode, worn pieces that differ from the saved
outfit show the saved one ("None" if there is none) and **Remember outfit**, for any number of pieces. **Return to stash** asks first, with the card to itself ("Takes off its 4
armor pieces and puts them in your containers · Return to stash · Cancel"). The dressing mode lights the mode whose
picker is open (Set while the set picker is, By category while its categories wait for a first pick), so any other
choice closes that picker; choosing the mode in force only closes what is open (Outfit again never re-saves the
outfit). Redress, Dress by hand and Return to stash show only when they
can run (the reason shows instead). The set picker shows a set's plugin only where two sets share a name or the
search matched part of the plugin's name, and a set found by one of its pieces names that piece beside it ("Elven · Shield", the set's name left off the piece).
The chosen set is underlined (not filled like a hovered row). Sets no piece of which is owned come in with **Include unowned sets**, a switch under the picker. Counts of held
pieces read the plugin's list, which names four and counts the rest ("A, B, C, D +3" is 7). A bookshelf holding three
or more titles folds them as "Holds · 7 titles ›"; open, the titles have the card to themselves (Back in the title
row, Esc the same, focus returning to the row), reading "4 of 7 titles" over the titles named, and the view closes
whenever the row goes (Auto-fill off), so Esc never stops at a hidden list. A card
keeps its top while its content changes (turning Auto-fill off doesn't move the switch under the pointer); it moves up
only for room, and a search picker that lifted it lets it back down to where it rests (where it was dropped) on close.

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
  card names selects its case. Filtering selects the first visible row
  when the current selection is hidden (a search finds a container by its categories and what they cover:
  "ingredients" finds the one on Alchemy, and its row says so on a line of its own: "Ingredients via Alchemy" (through the
  routes the card shows, so Alchemy over Potions reads "Potions via Alchemy"), in place of its
  marks; an Off or Sell row reads "Off · Arrows"; a new or cleared
  filter keeps the row being edited while it is listed, and only a click or a choice from elsewhere changes it), but an edit that makes the selected row stop matching (removing the category
  filtered on) keeps it in the detail; a filter that matches nothing says so in the rail (with Clear) and leaves
  the detail as it was. A row shows the object name and a short summary: what can't work in amber text, the
  container's categories as marks (icons, §3.2) in a fixed slot at the end (a
  category a wider one of its own covers has no mark). The selected row keeps its summary, its role (Master, Sell,
  Off) and its warning, so selecting a row never changes what it says; a group with one row that already names it (Mannequin) has no heading. Group headings carry no
  count. A container that can't sort shows its reason alone, without category marks. A display row names the display (two of one name add their area, else a number) and shows what it holds
  only when that is what the filter found.
- **Centre:** the selected thing's card (the same component as §4.1). The master's card there carries the home
  card's verbs (Deposit, Sort all, Restock, Retrieve, Sell); Deposit stays its one white fill. A container's Open
  is a plain button there: the routing controls lead. Retrieve open there
  has the detail to itself. A one-task state (a form, Rename, any question) hides the rail, the
  display bar, the top tabs and the manager's X until it closes; a picker, Retrieve, a list (Holds, Wears)
  or *Displays to fill* opens in place instead, under its row, with the rail and the rest of the card kept: its own Done, Back or Cancel is the one
  exit, and Esc returns focus to what opened it. **Manage home** focuses the selected row; the manager's head has no Back (the user's ask): gamepad B
  returns to the card with **Manage home** focused, Esc and the X close the menu. Settings opened on its own (outside a home's manager) is
  the Settings tab alone. Each tab underlines its first letter: the letter alone switches to it in the manager, and the
  hotkey held with it opens the manager there from the world (holding the hotkey alone opens Containers). The detail adds what the card leaves out:
  **Learned** is a folded row with its count ("Learned · 12 items ›"), opening what it learned and **Forget**;
  Declined suggestions fold under **Routing** with the specific items ("3 items · 2 declined"); with none declined the
  count is a plain line ("Items 3"). The rails mark the row the
  player looks at ("· looking at"), and the Unused filter doesn't repeat "Unused", and the detail's meta leaves out an area the rail heads it with. A
  **Status** filter (All, Used, Unused, Can't fill, each with its count) appears only when it narrows what the search found; the
  chosen one stays applied to the search's matches, with All as the way out. Search fields carry a magnifying glass
  instead of placeholder words (what they search is their tooltip and name); a list's filters sit in the same field
  behind a funnel at its right end, one list with a heading per filter (Kind, Status), each heading with its own icon (a grid of shapes, a half-filled ring), the funnel in the accent while
  any is not All. The whole rail head is one line.
  **Clear categories** (two or more) and **Forget** ask with the card to themselves ("Potions, Poisons", "Alchemy · 2
  covered routes", "12 learned items"; the button carries the verb). Right on a rail row selects it and goes into its detail. **Change master** is the
  only way to move the master once there is one (the role control offers **Master** only while the home, or that
  container's area, has none). It shows right after a container is made the master from its card, also in the home card's title row,
  focused, and in the master's title row, only when another container could take over. It replaces the rail and the
  detail with one list, headed "Choose the new master" with "Now <master>" beside it, of the other containers in
  reach under two column headings, **Container** and **Takes now** (what each routes today: "Weapons", "Clothing,
  Jewelry", "5 categories", "Nothing yet"; two of one name add their area, else a number), with the container's own
  warning or note under it ("Respawns: what you store here can disappear."). Back and Esc return to the card that
  opened it; focus on the first. Picking one always asks, with that choice alone: "<it> becomes the master: everything
  you deposit lands there first. <old> stops being the master; what is in it stays.", then what it would clear, and
  **Make <it> master** / Cancel; yes makes it the master and the former master's card comes back with its row focused.
- **Displays tab:** what applies to the whole home (Displays to fill, Use n more of a kind, Look again) folds under one
  **Displays to fill** row over the rail and the detail (not during a search: then a display it leaves out says why, "Home
  auto-fill off", over its switch), its summary the resolved choice ("Default · All", "Racks · Bookshelves", "3 kinds", "None"; counted over
  the kinds the home has; unused displays are the rail's to show). Open, it is a task of its own: "Displays to fill" with
  **Back**, the tabs and the X hidden, Back and Esc returning to the row. It holds **Use the default · Settings ›
  Sorting** (a switch: on, the home follows Settings › Sorting › *Default display fill*) over one switch per kind of
  display the home has (Weapon racks, Mannequins, Item plaques, Display cases, Bookshelves): all, any mix, or none.
  Switching a kind while the default is on starts the home's own set from Settings' set. Use n more covers only the
  kinds the home fills. The rail groups displays by kind in that order, under a heading per kind with its count that
  folds: closed at first except the selected display's kind, all open during a search or a kind filter. With two kinds
  or more a **Kind** filter (in the search field's funnel, over Status) filters it: All, **Uniques** (item plaques and scripted display
  cases, made for one item each; only beside another kind), then each kind the home has, each with its count (a glass
  case counts once, however many slots; so does *Use n more display cases*, `unlistedCount`). A glass case's slots follow
  the *Display cases* switch, not *Weapon racks* (`fillBlocked` reads `inCase`). **Mark in the world** (a switch at the end of
  a display's detail, in the manager; not on VR) floats the display's icon over it (`markDisplay`, `overlay::SetMarked`:
  its first category's icon, else its kind's) at full size, through walls, with no range or icon limit and whether or
  not container icons are on, until it is turned off or the game quits; its rail row says "Marked". A search that finds a held item names it on the rail ("Ebony Boots"), or counts
  several ("4 matches"). Using more displays applies at once, whatever their number (ignored ones stay off; nothing is lost). *Can't fill* lists displays in use
  that can't be dressed where they are (not built, another area: `dressWhy`); the home's own fill choice is the bar's,
  so a display it leaves out shows no reason in the detail and its switch reads **Include when enabled**. The detail's title is
  the rail's name for the display, and an area that name carries is not repeated beside it.
  A display's chips use the picker's names (All books), and its picker shows marks only when they differ.
- **Top tabs:** Containers · Displays · Learned · Home · Settings. Outside a home only Settings shows, and the
  hotkey there opens it (when there is no area to offer). LB / RB cycle the tabs, except while a one-task state
  has the manager.
- **Home tab:** one folded row per part, each with a short summary while all are folded, one open at a time: Templates (use, hide, and
  Save as template, below; where the setup came from, "Based on Breezehome v1.0.2 · author · v1", heads it when there is
  a source to name and no template of the home's own is in use; the
  summary says "In use" when the template has the home's name, and the row says *In use* only where it offers no
  Reapply; Use over your own changes asks with that template
  alone, saying what it replaces ("Replaces your changes · Use Breezehome (mine) · Cancel"; the name on the answer
  only), and the template in use offers **Reapply** while the home has changes of its
  own ("Replaces your changes · Reapply template · Cancel"); when the home has templates, hidden ones included, or is set up), Areas (rename with Save and Cancel, remove asking; only with more than one; either has the list to itself), Keep rules (one switch, **Also apply every home's rules**, on by default, over this home's own Always, Never and
  Quotas lines, each with its Add; folded as "Every home", "This home + every home" or "This home"; nothing of its
  own with the switch on is saved as no keep block), Selling with Sell, Buy back and the past sales folded under **Sales history** (only with a sell chest or a sale;
  folded, it reads the live quote, "14 to sell · 862 g", else the sales count), and Setup
  file. Save as template (Name, with Author and Version folded under Details, whose summary leaves out the default
  1.0.0; Esc folds Details first; Enter saves; a name with nothing usable for a file, dots and spaces at its ends left out as the core does, says "Use letters or numbers") is the Templates part's; Setup file holds Restore backup (its dates
  open as a task of their own, "Restore backup" with **Back** heading them, focus on the first date, each date one row that asks "<date> · replaces your setup · Restore backup · Cancel") and Reset setup ("Clears this home's setup · backed up · Reset setup · Cancel"; open on its own, with the dates,
  when the file is broken). Save as template has the pane to itself, with Cancel; closing it returns focus to it.
  Inherited rules leave out what this home's own Always or Never rules name or cover, and fold under **Inherited
  rules** (an in-place disclosure, unframed) while the switch is on. Keep rules open one picker at a time (Always, Never, a quota), with the rest of the editor, the scope and the
  other rows hidden, under one heading naming whose rules it changes, with **Back** at its end (a pick saves and closes) ("Always keep · This home", "Never
  keep · Every home", "New quota · This home"; the Keep rules title hides); changing a quota's category reads
  "Change Arrows quota" with **Back**; a category another quota holds stays as a fold
  to reach the ones under it (Armor, to pick Heavy armor). An empty list is one action: **Add always-keep rule**,
  **Add never-keep rule**, **Add quota**. A short list doesn't stretch the picker's frame; in a short manager only the list scrolls, the search and Done stay; what is already a rule is not offered, and a search
  that finds one lists it as "Torch · Already added" (an every-home Always rule reads "Torch · Every home" in a home's
  Always picker, still pickable, as a home's own rule outlives a change to the defaults; in the Never picker what an Always rule keeps, the same rule or one under a wider category, is a row that can't be
  picked, "Daggers · Always kept here", and a typed reference of an Always rule says the same; browsing, a group Always
  keeps is that one row, without a chevron ("Weapons · Always kept here");
  a saved Never rule Always also names, or covers by a wider category (Always Weapons, Never Daggers), is dashed,
  "· Always wins", as the core applies Always first), and a quota's picker leaves out the
  categories other quotas hold and its own. Typed text becomes an Always or Never rule (**Use "…"**) only as a form reference the
  core accepts (`Plugin.esm|0x…`, `FormRef::Parse`: a plugin file name, 1-8 hex digits up to 0xFFFFFF), saved as
  `Plugin.esm|0x00ABCDEF`; two spellings of one reference are one rule ("Already added"). A quota takes a listed
  category only. Equipped, Favorited and Quest items aren't offered (the core keeps them before any rule); a saved
  one still shows and removes. The two **Add rule** buttons are named "Add always-keep rule" and "Add never-keep
  rule" for screen readers. Each quota is one folded row ("Arrows 50 · Restock"); it opens as a task of its own,
  "Arrows quota · This home" with **Back**: the amount (typed, Enter or leaving the field saves, Esc drops the
  draft; − / + step from what is typed, one save each), Restock (only with a target above 0), Change category and Remove. Back and Esc return to its
  row; leaving Change category returns to that button. A search lists an exact name first ("Torch" before "Torches"), its rows
  flush with the search field; an item reads "· Item" only when a listed category's name competes ("Torch · Item",
  "Torches"; Iron Dagger beside Daggers needs none). Every home's rules that apply here fold under **Inherited
  rules** (Esc folds it back). The backup dates, a restore question
  (that date alone) and the reset question each show only the Setup file row: its title plain text with the
  dates, and hidden during a question, which names its own subject. Esc closes the form, a question or the
  backup dates, an open sale, then Sales history, then the open row (focus back on its row), then the manager;
  Sales history and its sales start folded each time Selling opens. A broken setup file opens the Setup file
  row as "Setup file broken" with the backups and Reset setup; the heading and the other choice hide while one asks. In Settings, Problems and About fold on Esc first.
- **Settings tab:** the window heading reads *Dova Stash* there (*Settings* when Settings opened on its own) (the settings are every home's; Sorting's row is
  *Default display fill*). Every `Settings::Values` field the SMF panel had except the learn undo window (the
  feature is going away) and the retired *Style* and list centring, in three groups with a rule between: Hotkey (press to bind, keyboard
  and gamepad; then *Quick keys, in a home you set up*: **Modifier same as hotkey** (a switch, on by default; off shows
  **Modifier**: keyboard only, Shift / Ctrl / Alt named without a side) and one row per verb, Deposit, Sort all, Restock, Open master and Sell, each with Off; the verbs hide while the
  modifier is off, and a key pressed for one verb leaves the verb that had it; not on VR, DESIGN §11.1), Menus (
  **Size**, 70–150 % in steps of 5, `[UI] iMenuScale`: the page multiplies its root font size by it, so every rem
  scales, live, and `init` carries it so the first frame has it), QuickLoot, World (the activate prompt, then the heading *Icons over containers*
  with Show, line of sight, range, icon count and size, dimmed while the icons are off; their steppers name what they
  change, "Decrease range"); Sorting, Learning, Crafting, Selling; Keep rules · every home,
  Templates (Set up homes from templates; in a home, **Save <home> as template ›**, which opens the Home tab's save form
  with the Templates part open; then the heading *Catalogue* with a **Show** dropdown (Installed,
  All) and the list; "No templates" when none are installed) and Troubleshooting (log level, reset, then the headings
  *Problems* (with its count; "None found") and *About*: the version, the current cell, then the author and repo, the license and one credit line
  each, the same list as the Nexus page's Credits plus what the page itself uses: Jost, Preact and htm). Every section opens under its own heading with all its settings listed: nothing in
  Settings hides behind a disclosure (the user's rule, 2026-12-08: "Its just 3 more options"), and a group inside a
  section (Quick keys, Default display fill, Icons over containers, Catalogue, Problems, About) gets a heading too. Reset settings
  asks with the pane to itself ("Every setting but the hotkey"); a keep picker opens under its row.
  The rail beside the pane picks the one section shown; Right on a section opens it and goes into its pane.
  A change applies and saves at once (`applySettings`). A control that does nothing now is
  left out, not dimmed: the QuickLoot options without QuickLoot IE (a note says so), its tags and icons with the
  info bar off, the icon range and size with icons off, the suggestion count with learning off, gear for crafting
  with crafting off. A Default or Auto choice says what it
  resolves to ("Default · All", "Auto · From storage").

**Windows.** The player drags a window (card, manager, question) by its head and sizes it by the corner grip (a 1.5 rem target drawn with two borders; the
manager in both directions, a card and a question in width). Each kind remembers its place and size across saves
(`layout`), as fractions of the screen and rem, so another resolution keeps it on screen. A double click on the head
puts one back, both ways; Settings › Menus › Windows puts them all back. A card rests where it was dropped: a search
picker may lift it for room, sizing it keeps that resting place, and closing the picker brings it back down. Moving or sizing a window leaves an open question open.

Each tab is a list and the same card. The SMF panel's explanations are not carried over. Every window fades in
and out as one, the Dova Stash logo leading its head, top left, before the title (none above the window, so no
screen room is spent on it; a card inside the manager has none): one easing curve; 120 ms for hover and state, 180 ms for fades
and exits, 280 ms for a window's rise. Hover is a surface step; the white border is keyboard and gamepad focus
only (a mouse click leaves none).

### 4.3 Toasts

A stack of up to 3 lines at the top left, drawn while the page is closed too (the view stays shown, unfocused).
Each line lasts 4 s, and a failure is marked with a red rule. They replace `RE::DebugNotification` while Prisma is
active.

### 4.4 Questions

Controller questions use the card frame with the text and the buttons: sell, buy back, a category suggestion
after a container closes, adding an area, replacing a template. The answers are drawn alike and focus starts on
the last (No, or Cancel), so Enter never sells or replaces by accident; the number keys answer either way, and Esc
takes the last. Sell asks with **Sell**, **Look inside** and **Cancel** (DESIGN §8.8): Look inside closes the page,
opens the sell chest, and the question comes back on its own when the chest closes. With *Ask before selling*
off (Settings › Selling) Sell asks nothing.

Destructive verbs ask in the same window, raised by the page itself (`confirmBox`: the plugin never sees these):
the question names the thing, a second line says what goes and what stays, then the verb and **Cancel**. They are
Clear categories, Remove from setup, Off (a container's role), Forget (a container's learned items), Clear all
(declined suggestions), Forget unused, an area's Remove, Reset setup and Reset settings. Changing the master asks
in its list (§3.3), Use template where it would replace changes of the player's own.

## 5. Feature parity map

The inventory (2026-12-04) is the checklist. ✓ = in the first slice. *Where* names the retired surfaces.

| Feature | Where | New place |
|---|---|---|
| Deposit / Sort all / Restock | home menu, panel | Home card verbs ✓ |
| Retrieve by category | lists, panel | Home card Retrieve row ✓ ("Retrieve · 10,005 items": what is stored) |
| Sell now / Buy back | home menu, container menu, panel | Home card ✓; sell chest card ✓; manager Home tab ✓ |
| Browse a container | Advanced › Browse, panel | Container card Open ✓; manager rail |
| Container role (master, sell, ignore, remove) | Container setup list | Segmented role + Remove ✓ |
| Categories (2-level picker, `*`) | lists, panel | Chips + picker ✓ |
| Rename / restore name | UIExt text box, panel | Inline title edit ✓ |
| Learned per container | lists, panel | Card Learned row ✓; manager Learned tab |
| Suggestion accept / decline / ask again | message box, panel | Question when the container closes ✓ |
| Use template / specific / hide | lists, panel only | Setup card ✓; manager Home tab ✓ |
| Save as template (+ overwrite, warnings) | UIExt box, panel | Manager Home tab ✓ |
| Restore backup (latest / any) | lists, panel | Setup card ✓ (latest); manager Home tab ✓ (any) |
| Reset setup | Advanced, panel | Manager Home tab ✓, asks (§4.4) |
| Areas: add / rename / remove | box + UIExt text, panel | Area card ✓; manager Home tab ✓ |
| Display: use, categories, fill, take down, stop | display list, panel | Display card ✓ |
| Displays to fill (home `fillDisplays`), Use all of a kind | panel only | Manager Displays tab |
| Mannequin: modes, sets (owned / all), redress, stash, remember, dress by hand | lists, SMF window | Mannequin card ✓ |
| Keep rules (home, defaults) | panel only | Manager Home tab ✓ (home); Settings tab ✓ (every home) |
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
- `toggleCategory {pattern}`, `clearCategories`, `setLabel {label}`, `browse`;
- `saveFilter {filter, ref?}` (`filter`: `{id, name, overLearned, groups: [{any, conditions: [{field, op: is|not, value}]}]}`,
  `id` empty for a new one, bound to `ref`), `deleteFilter {id}`, `restoreFilters`, `previewFilter {filter, seq}`
  (answered by `filterPreview`, §3.1); the home snapshot carries `filters [{id, name, parent?, spec?}]`,
  `filtersProblem` (`missing` \| `broken`) and `filtersBackup` (the copy's date);
- `forgetLearned`, `removeLearned {item}`, `forgetStale`;
- `acceptSuggestion` / `declineSuggestion` / `clearDeclined {category}`;
- `sellNow {ref?}`, `buyBack`;
- `useTemplate {source?}`, `usePartOf`, `setTemplateHidden {source, hidden}`, `restoreBackup {path?}`,
  `resetHome`, `exportTemplate {name, overwrite, learnedAsForms}`;
- `addArea {label}`, `renameArea {area, label}`, `removeArea {area}`;
- `setDisplayUsed {on}`, `toggleDisplayCategory {pattern}`, `fillDisplay`, `takeDown`, `useDisplays {refs}`,
  `setFillDisplays {fill|null}`;
- `redress`, `stashArmor`, `rememberOutfit`, `clearMode`, `dressByHand`, `chooseSet {set|null}`;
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
- **The view** runs in a browser with `tools/prisma-preview/index.html`, which feeds mock snapshots through the
  same `dovaReceive` and logs `dovaSend`. Every card state is in its fixture list. `icons.js` holds a few category
  icons as the plugin converts them, and `?icons=0` shows the dots the page falls back to. Check it there first: it is
  WebKit like Ultralight, but Ultralight is ES2022 with CPU rendering, so check the real thing in game too.
- **In game:** every AutoTest profile enables Prisma UI (`install.ps1` lists it with the base mods since 2026-12-08),
  so plan 26 (`26_PrismaCards`) runs with the rest. It checks the card each hotkey target
  opens (`prismaCard`: `Host::Open`'s last context) and a question (`prismaQuestion`: `Host::Ask`'s last), and drives
  the page headless with `prismaSend` (a message as if the page sent it: `act`, `answer`, ...), `prismaAnswer` and
  `prismaClose` (TESTING §9.4). Reading back toasts and the rest of the cards' acts is phase 2.
- Inspector: `[UI] bPrismaInspector = true` opens Prisma's web inspector over the game.
