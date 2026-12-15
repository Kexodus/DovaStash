# Design rules: the user's standing objections, as a checklist

Every UI change to the Prisma page (`dist/Data/PrismaUI/views/DovaStash/`) is checked against this list before it is
called done. Each rule is something the user had to point out by hand, often more than once; the quote is theirs.
`docs/PRISMA-UI.md` §2 has the reasoning and the components; this page is the gate.

**How to check.** Run the lint (`tools/prisma-preview/council`, `node lint.js`, score 0) and walk the manual checks
by *using* the page, not by reading stills: the preview (`tools/prisma-preview/index.html`, or `kit.js`) at
1920×1080 and 1280×720, a card dragged to its 18 rem minimum and the manager dragged wide, in the default theme and in
`window.previewTheme('nordic')` (the game's look). Click, hover, type, Tab, Esc (in the preview Esc is
`window.dovaReceive({t: "escape"})`, as the plugin forwards it), scroll, resize. Record a video
(Playwright `recordVideo`) for anything that moves. `node lint.js --selftest` plants one fault per automated rule and
fails if any check stays silent.

A rule marked **lint** is a lint finding (its name in `code`); **manual** says what to look at.

## Space and sizing

1. **A window is as big as what it shows; no empty bands.** "the menu is still too big compared to what its
   showing" · "id like to reclaim that top space". Lint `gap` (over 2.5 rem empty across a window); manual: each card
   at its default size, nothing but content and the 24 px inset. Its visible edge is its real edge: it goes up to every
   screen edge, takes no clicks past its border, and keeps one side inset for its head, tabs, rail rows and pane. "there's
   invisible padding on the sides of the main menu, why". Lint `gutter` (a frame bigger than its window, an inset of
   its own, a window dragged into a corner or sized to the most that stops short of the screen's edge).
2. **Controls are as wide as their words, never their pane's.** "I thought we fully retired the unnecessary wide
   buttons" · "not so stretchy and wide". Lint `stretch` (manager dragged wide included).
3. **One button size: a list row's height, type and inset. No big, filled or tile verbs.** "button sizes and scaling
   and styling is a MESS" · "why are there TWO GIANT TILES and everyone else is small?" Lint `mixed`; manual: the
   verbs of every card side by side.
4. **Nothing clipped, spilled, or scrolling sideways.** "scrollbar on window expansion on 'displays to fill'". Lint
   `clip`, `spill`, `scroll`, `overflow`.
5. **Everything follows the Size setting.** "'manage home' look so tiny. Ensure all UI buttons, prompts are properly
   scaled". Manual: rem tokens only (px for hairlines), Settings › Menus › Size at both ends.
6. **A tooltip stays on screen and inside its window.** ("Displays to fill" cramped, its tip off screen.) Lint `tip`.

## Controls

7. **Buttons are for verbs. Choosing is a dropdown; on or off is a switch.** "STOP USING FUCKING BUTTONS UNLESS
   NEEDED" · "if these are the only options ... just make it a switch ... Off or on". Lint `twochoice` (one choice, or
   two that come down to on/off); manual: no row of toggle buttons, no segmented control.
8. **A sub-task opens in place, at what opened it: a picker below its +, a question at its verb, a rename in the
   name.** "instead of opening a new window, just have it expand below" · "I was explicit in requesting transitions
   to different menus to be kept to a minimum" · "same for rename ... just place a pencil icon next to the name" ·
   "When saving as new template it uses legacy behavior of opening a new menu instead of slotting in below, and then
   when you back out it takes you to an entirely different screen".
   Lint `inplace` (the rest of the window stays, dimmed, where it stood).
9. **A choice applies on ✓, and carries into the next step.** "they should only apply when 'checked' via the check
   icon" · "said selections should be taken into account when moving to the advanced filter". Lint `draft`, `carry`.
10. **Esc closes the open sub-task, then the menu; the mouse has the X. Never a "Close" word.** "ESC should be the
    bind to close menus" · "just an X as well". Lint `esc`.
11. **A disabled action says why.** "give feedback when a user cannot save something. tell them what's missing."
    Lint `mute`.
12. **Number keys read 1, 2, 3 in the order the verbs stand.** "UI position/ordering should follow the hotkey
    numerical order" · "1 2 4 what does 3 do and why isn't it here?" Lint `keys`.
13. **Nothing costly is one stray key away.** A bulk move into the pockets (Retrieve) has no number key and sits under
    the safe verbs; destructive setup verbs ask, in place. "Risk of user accidentally taking in a ton of shit via fat
    fingering". Manual.
14. **No UI nobody asked for.** No suggestion rows, no confirm that guards nothing, lists and trees open folded.
    "That is clutter, unhelpful and takes up space." · "Catalogue should be collapsed by default". Manual: every
    surface's first-opened state.

## Icons

15. **Every verb shows its own icon before its word.** "comprehensive custom icon coverage for all actions". Lint
    `noicon`.
16. **One icon per action; one mark per state.** Two different verbs never share an icon in a window, two states never
    share a mark. "instead of duplicating clear categories and remove from setup icon wise" · "need better way to
    communicate 'used' 'used and filled' 'not used'". Lint `collide`.
17. **The icon means the action.** A refresh for "look again", sliders for Advanced, a state's shape (not only its
    colour). "I think a better icon could be used here for the advanced filters". Manual: read each icon without its
    word.
18. **Icons are ours, drawn in the house style, with no plate behind them; checked at real size.** "Do I really have
    to tell you how shit this looks?" · "oblivion icons are a no go". Lint `tile`; manual: 2× crops on every button
    kind (`memory: inspect-borrowed-art-at-size`).
19. **Less text, more icons.** A search field is its magnifier, a list's filters are icons in it, add is a +.
    "instead of saying 'add category' this could just be a plus icon". Manual.
20. **Every notification has an icon, and none covers a window.** "consider having relevant icons for every
    notification". The stack takes the first free screen corner (PRISMA-UI.md §4.3). Lint `toast`.

## Text

21. **Say a thing once.** No name twice in a row, no words an icon's tooltip already says, no verb twice on one card.
    "Master and Sell dont need to have that text in the middle, mouse hovering over the icons already tells the player"
    · "'retrieve' from the main quick access menu for a home feels kinda pointless". Lint `twice`, `echo`; manual for
    a verb repeated.
22. **Every word does or states something.** No label without an effect, no status word that means nothing, no
    explanation. "what in the world does this even mean". Manual: for each word, what changes if it goes.
23. **A tooltip says what the control does, never its label again.** "Replace this tool tip with ... something that
    makes it clear what this page does". Lint `tipsays`.
24. **A count says what it counts and groups thousands.** "retrive 10,005 what? Items, money?" Lint `count`; manual:
    the unit.
25. **Standard names.** "why does this say 'hold' instead of modifier?" Manual.

## States and feedback

26. **The current state shows at once, and first focus is on it.** "when selecting a container that is not being used
    it should by default be highlighted to Off". Manual.
27. **A menu opens the way it was left**: tab, filters, folds, scroll. "dovastash should save that when re-opening the
    menu". Manual: change, close, reopen.
28. **Rows keep their labels when selected.** Manual.
29. **The game keeps running.** "ensure that the game by default doesn't pause" (`[UI] bPauseGame = false`). Manual.

## Motion

30. **Everything fades in and out, half a second at most; nothing jumps.** "smooth fade in out transitions, around half
    a second a most for every UI event". Lint `slow`; manual: a video of opening, a picker, a question, a rename, a tab.
    A field in use moves nothing: the manager's search bar, focused, typed into (its suggestions and the tabs' counts
    showing), cleared and left, keeps every box where it stood, its own, its icons', the tabs', the head's, the X's and
    the pane's, at any window width. "you never fixed the search bar moving around in the main menu when being used".
    Lint `steady`.

## Consistency

31. **One component, one word, one icon per thing, everywhere.** The card is the manager's detail; a verb reads and
    looks the same on every screen. Manual.
32. **Both themes, both sizes, the minimum and the maximum window.** Lint (default, Nordic, 1920×1080, 1280×720,
    18 rem, dragged wide).
33. **A change updates every copy**: PRISMA-UI.md, the tooltips table, this list, the lint, the press kit. Manual.
34. **Moving from one sub-menu to another gives a Back.** "when moving from one sub menu to another, it makes sense to
    then have a back button." A view that took the place of the one before it (the filter builder over the category
    picker, Setup's Other ways, Change master, a keep or restock picker) has Back: the arrow and the word at the right end
    of its head line, its tip naming where it goes ("Back to categories · Esc"). Back, Esc and gamepad B agree: the
    view before comes back as it was left, focus on what opened this one, nothing typed lost. A first step from a card
    (a picker, a question, a form) has none: Done, Cancel or Esc. Back is never a ×. Lint `back`; manual: each such
    view, Back then Esc.

35. **One search bar.** "remove all other search bars for each main menu option. This is the search bar going forward."
    The manager has one search, in the tab row: it searches the tab it is on, its filters inside it, and everywhere
    on one press; no tab grows a field of its own. A picker's search inside a card is a sub-task's and stays. The
    spotlight over the game searches everything. Lint `onesearch`; manual: every tab, scoped and everywhere.

36. **An item keeps its own status all the way to its destination.** Search for a missing piece on a full mannequin
    and another piece available in storage. Check the manager, the filtered rail and the spotlight. The result should
    show which piece is missing and which is available, even when both match. Choose one and check the exact piece
    is in view without losing the other matches. Repeat from Everywhere and resize the manager after choosing.
    Keep the selected display's heading readable while typing. Apply Kind and Status and check that the count,
    suggestions, completion and list agree. Select Empty before typing a missing item's name and check that
    the ring now filters for Missing, including on a full display. Search for an item on one case slot and
    available for another. Select each and check that the correct slot is highlighted. With more than six
    matching pieces, use Show more and select the seventh using the d-pad. A search with no matches must leave
    no actions for an unrelated container or display. Check with `node item-search.js` and `node feedback.js` in
    the council directory.

37. **A reset shows what changes.** Set the same timing for two types, one in Settings and one in a home.
    The home’s reset question should name only the type that differs and give its new value. Try the same
    check with a switch disabled, six changed types in a short manager, and no differences. Cancel must keep
    every choice. Confirming drops both overrides in one action. Check with `node display-settings.js`.

## Automated findings

`twice` · `echo` · `tipsays` · `noicon` · `mute` · `collide` · `tile` · `gap` · `twochoice` · `mixed` · `count` · `toast`
· `keys` · `slow` · `back` · `onesearch` · `gutter` (read from the page at rest) and `inplace` · `draft` · `carry` · `esc` · `back` · `gutter` · `steady` (done step by step), next to
the older `clip` · `spill` · `scroll` · `overlap` · `offscreen` · `contrast` · `target` · `stretch` · `overflow` ·
`tip` · `focus` · `error`. When the user raises a new kind of objection, add it here, then to the lint if a script
can see it.
