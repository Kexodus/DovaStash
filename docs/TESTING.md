# Dova Stash: in-game test script (M1 + M2 + M4)

This script is run by hand in Skyrim. It covers the M1 exit criterion (enchanted, tempered and
renamed items survive round-trips), the M2 exit criterion (the full manual workflow in
Breezehome) and the borrowed UI (section 6). Section 8 is the Dova Stash Editor, outside the game.
The menus are Prisma UI only since 2026-12-08: the UIExtensions lists, message-box menus and SKSE Menu Framework
panel are retired, and so are their test rows (section 5 now covers a game without Prisma UI). A step below that names a hotkey entry
(*Make sell chest...*, *Retrieve...*) means the same verb on the card or in the manager (`docs/PRISMA-UI.md` §5 maps
each one).
Section 9 runs much of sections 1-4 by itself, unattended (`tools/autotest/run.ps1`).
Unit tests for `src/core` are separate: `ctest --preset core-tests`.

Test rig: Skyrim AE 1.6.1170 through MO2, with SKSE, Address Library and Prisma UI installed. Optional mods:
QuickLoot IE, KID.

## 0. Setup

1. Build and deploy the plugin (see `docs/BUILDING.md`). The MO2 mod folder must contain:
   - `SKSE/Plugins/DovaStash.dll`
   - `SKSE/Plugins/DovaStash.ini`
   - `SKSE/Plugins/DovaStash/Categories/00_Default.json`
   - `SKSE/Plugins/DovaStash/Templates/...`

   Validate the shipped data against the test profile, which has every home mod the test templates need:
   `python -I tools/esm_dump.py --profile "Dova Stash AutoTest" check dist/Data/SKSE/Plugins/DovaStash` (the MO2
   instance comes from `--mo2 <instance folder>`, else `DOVASTASH_MO2`, else the developer's instance,
   `E:\modding\Kexodus Skyrim`, so it works in a fresh shell there).
   **Expected:** `"ok": true`, no errors, and 3 warnings of two kinds: *starts disabled* (the masters of Nchuanthumz
   and Hjerim) and *respawns; accepted because its cell never resets* (the Gallows Hall StrongBox). The 13 mod-home
   templates are test fixtures, not shipped: check them with the same command on
   `tests/ingame/mod/SKSE/Plugins/DovaStash` (two more *respawns* warnings, Black Fur Refuge's StrongBoxes). The Hearthfire cellar chests (`cells[0].master` HearthFires.esm|0x0000BE8F / 0x00015189 /
   0x00017489), which start disabled while the hall's persistent master covers the cellar, are the info
   `areaMastersBuiltLater`, not a warning. Without `--profile` the check reads
   the plain Data folder, where each mod-home template warns *required plugins not in the load order, refs not
   verified*. The OCF
   set (`Categories/50_OCF.json`) is checked with the rest: its KID keywords come from `tests/data/ocf_keywords.txt`
   and `kit_keywords.txt`, or `--kid <folder>` for OCF's own `*_KID.ini`.
2. Set `iLogLevel = 1` (debug) in `DovaStash.ini` to log one line per moved stack, and
   `bAutoEnableTemplates = false` (on by default) so the template notice and *Use template* can be tested;
   §3.6 step 4 turns it back on.
3. Open the log while you play:
   `Documents/My Games/Skyrim Special Edition/SKSE/DovaStash.log`.
4. Player layouts are written to `Documents/My Games/Skyrim Special Edition/SKSE/DovaStash/Layouts/` (§3.6a).
   Delete `Skyrim.esm_000165A8.json` there, with its history (`Skyrim.esm_000165A8.json.*.bak`), to start
   Breezehome from scratch: otherwise the home offers *Restore last setup* (§3.6a) instead of the template
   notice, and the setup card leads with it. "A clean Breezehome" below means both.

The default hotkey is **K** (`iHotkey = 37`).

### Expected startup log

```
Settings: iLogLevel=1 bAutoEnableTemplates=false iHotkey=37 iGamepadHotkey=-1 bDistributeOnMasterClose=true bSortOnArrival=true bLearn=true ...   (every INI key)
Dova Stash v1.0.0 loaded
Runtime: Skyrim AE 1-6-1170-0 (SKSE 0x2020080, plugin built against CommonLibSSE-NG SE+AE+VR)
Dova Stash loaded
QuickLoot IE: API V21, item destinations + info bar + button bar         (when installed)
kDataLoaded: forms are available
FormUtil: <n> full + <m> light plugins loaded
Icons: SkyUI item icons '...', category icons '...', item icon colours on
Categories: 46 loaded (0 errors, 0 warnings)
Templates: 32 loaded (0 errors, <w> warnings)
Player data: C:/Users/<you>/Documents/My Games/Skyrim Special Edition/SKSE/DovaStash
Keep defaults: built-in (no C:/Users/<you>/Documents/.../DovaStash/Settings.json)
Homes that sort themselves: 14 listed, <k> apply in this game (0 errors, 0 warnings)
  Clockwork (Clockwork.esp): its cells are left alone                    (one line per entry whose plugin is loaded)
Prisma UI: API v2 ready
UI: in-world menus are Prisma UI                                         (without Prisma UI: an [error] line, "Dova Stash's menus need it")
Events: container-changed and cell-loaded sinks registered
Events: menu sink registered
Events: crosshair sink registered
Events: crafting station sinks registered
Events: sell chest sinks registered
Crafting hooks: installed (...)
Materials at the workbench: craft from storage (auto, game data loaded)
Input: hotkey sink registered (key 37, gamepad -1)
Activate prompt: TESObjectCONT and TESObjectACTI GetActivateText hooked
Overlay: HUDMenu::AdvanceMovie hooked
Environment:
  QuickLootIE.dll                  4.1.3.0      (info bar + button bar)  (one line per DLL and plugin Dova Stash works with)
  ...
  In-world menus: Prisma UI
  Runtime: AE
kPostLoadGame (success: true)
Events: player cell sink registered
```

**Fail if** you see any `[error]` line during startup. Template warnings are acceptable, for example
a `requires` plugin that isn't loaded.

## 1. Eligibility and safety (§9)

| # | Steps | Expected |
|---|---|---|
| 1.1 | `coc WhiterunBreezehome` | Log: `Cell Breezehome (Skyrim.esm\|0x000165A8): template available` and `template: Breezehome v1.0.2 by Dova Stash ...`. One HUD line: *Dova Stash: Breezehome setup available (press K)*. |
| 1.2 | Leave and re-enter Breezehome in the same session | No second notification. |
| 1.3 | `coc WhiterunBanneredMare` and press K at nothing | HUD: *Dova Stash: not a player home (owned by ...)*. No menu opens. |
| 1.4 | `coc BleakFallsBarrow01` (an unowned interior, so the cell passes). Look at a barrel or an urn and press K | HUD: *can't use Barrel (respawns, items would be lost)*. No menu opens. The log gives the long form. |
| 1.5 | Go outside (`coc WhiterunOrigin` or any exterior) and press K | HUD: *not a player home (exterior cell not owned by you)*. |
| 1.6 | In Breezehome, look at Lydia (or a door) and press K | It acts as if nothing were targeted: the setup prompt with only the template option. |
| 1.7 | Open the console, then the inventory, then a dialogue, and press K in each | Nothing happens. The debug log shows `Hotkey ignored`. |
| 1.8 | Lakeview Manor (`coc BYOHHouse1Exterior`, then go inside) before building any furniture. Look at an unbuilt container spot. | Unbuilt furniture can't be targeted. Applying the template logs `Template container ... unavailable: container is disabled (not built yet?)` and shows *Dova Stash: &lt;home&gt; is set up (N containers unavailable for now)*. Only disabled, missing or refused containers count. An unloaded area logs *waits for its area* at debug. Subsequent deposits log unbuilt furniture at debug. A disabled container reads *not built yet* even without an enable parent, except for undeleted references marked *disabled*. |
| 1.8-remodel | Enable both Lakeview safes, clear the Bedrooms safe of random loot, deposit a gem, disable the Bedrooms safe, save and load, then deposit two more. Re-enable it and deposit one more. | The Bedrooms safe changes from *not built yet* to available to *1 item to recover*. The unbuilt wardrobe keeps its original label. The first gem stays in the Bedrooms safe and can be recovered after loading. The next two go to the Main hall safe. The last goes to the Bedrooms safe without setting it up again and the warning clears. Plan 20 checks the manager payload. `node tools/prisma-preview/council/container-availability.js` checks the shortcuts, counts, confirmation and live updates. |
| 1.8-recover | Try recovery with the Bedrooms safe enabled, then disabled with an outdated count. Confirm the correct count, repeat the request, then re-enable and deposit. | Only the first valid confirmation moves anything. Two gems arrive in the player's inventory. Recovery disappears, the safe stays disabled and its assignment works when it returns. |
| 1.8-satchel | Mark Lakeview’s Small House satchel as master. Store three iron ingots, disable the shelf that controls it, then recover. | All three ingots reach the player. The satchel stays disabled, empty and still the master. |
| 1.9 | Severin Manor (Dragonborn), before and after you buy it | The cell is accepted both times: it is a player house (`LocTypePlayerHouse`). It is owned by `DLC2RRSeverinManorFaction`, which you join on purchase; before that, binding a container logs a warning, *... is in a player house still owned by DLC2RRSeverinManorFaction*. |
| 1.10 | White Lighthouse (`WhiteLighthouseSE.esp`, `coc WLighthouseInterior`) before you own it: press K | HUD *Dova Stash: not a player home (owned by WLightHouseFaction)* with powerofthree's Tweaks (editor IDs), else *(owned by a faction)*; never a form ID. |

## 2. M1: master, Deposit, keep defaults, extra data

Start from a clean Breezehome (no layout file).

### 2.1 Make a master

1. `coc WhiterunBreezehome`. Look at the chest next to the alchemy lab and press **K**.
2. The setup card *Breezehome* leads with *Use template*; **Other ways** lists *Make Chest the master*. Choose
   **Make Chest the master**.
3. HUD: *Dova Stash: Chest is now the master container*. The log shows `Saved layout .../Skyrim.esm_000165A8.json`.
   That file contains `"master"` and no containers.

### 2.2 Build a test inventory

```
player.additem 0000000F 500      ; gold (kept by default)
player.additem 0000000A 10       ; lockpicks (kept by default)
player.additem 0001D4EC 3        ; torches (kept by default)
player.additem 00012EB7 3        ; Iron Sword x3
player.additem 0001397E 2        ; Iron Dagger x2
player.additem 0001397D 50       ; Iron Arrow x50
player.additem 0003EADD 4        ; Potion of Minor Healing
```

Use `help "<name>" 4` to look up any other form id. Now set up these special stacks:

- **Enchanted:** `help "of embers" 4` lists an enchanted weapon, e.g. *Iron Sword of Embers*.
  Add one with `player.additem <id> 1`.
- **Tempered:** temper one Iron Sword at a grindstone (Warmaiden's, outside). It shows as *Iron Sword (Fine)*.
  Add materials with `player.additem 0005ACE4 5` (iron ingot).
- **Player-enchanted + renamed:** enchant an item at the Arcane Enchanter in Dragonsreach (Farengar's study)
  and give it a custom name. Add a filled soul gem with `help "grand soul gem" 4` and `player.additem`.
- **Filled soul gem with captured soul:** use Soul Trap on a creature with an empty gem. That makes an
  `ExtraSoul` stack, which differs from a pre-filled base form.
- **Stolen:** in Belethor's shop (`coc WhiterunBelethorsGeneralGoods`), take an item from the counter
  without paying, so it gets the red hand. Or `player.additem` an item and then steal one.
- **Equipped:** equip one Iron Sword and the Iron Arrows.
- **Favorited:** favorite one Potion of Minor Healing.
- **Quest item:** use a save that carries a quest item (a quest-icon item in the inventory, e.g. the
  Golden Claw during *Bleak Falls Barrow*).

Write down the inventory list, including names, *(Fine)* suffixes, enchantments and the stolen flag.

### 2.3 Deposit (everything goes to the master: no categories bound yet)

1. In Breezehome, press K at nothing. The home card shows *Deposit*, *Sort all*, *Retrieve*, *Open Chest* and
   *Manage home*.
2. Choose **Deposit**.
3. HUD (one line, no per-item spam): *Dova Stash: deposited N items into 1 container*.
4. The log shows `Deposit in Breezehome (Skyrim.esm|0x000165A8)` and
   `ItemMover: moved N items in M stacks from 1 to 1 containers (0 skipped, 0 errors)`.

**Expected outcome:**

- These stay in the inventory: gold, lockpicks, torches, the **equipped** sword, the equipped arrows,
  the **favorited** potion, and the **quest item**. The spare plain Iron Swords go to the master while
  the equipped one stays equipped (see 2.6). The log shows
  `Moved Iron Sword x2 (plain, beside a special copy) <player> -> ...`.
- These are now in the master: the daggers, the other potions, the enchanted sword, the *(Fine)*
  sword, the renamed player-enchanted item, the soul gems and the stolen item.
- **Fail if** any of these happen:
  - an item vanished, so the inventory plus master counts differ from your list
  - the *(Fine)* suffix, enchantment, custom name, soul or stolen flag is gone
  - the log has a `[error]` line, especially `Move mismatch` or `disturbed a worn/favorited/quest stack`

### 2.4 Round-trip (M1 exit criterion)

1. Home card → **Retrieve** → **All items**. HUD: *retrieved N items from 1 container*.
2. Check the inventory against your list. Every special stack is still special: tempered, enchanted,
   renamed, soul, stolen.
3. Deposit again, then retrieve again. Nothing changes after a second round-trip.
4. Open the master by hand and take/store a few items. The vanilla UI still works, and nothing gets
   duplicated or desynced.

### 2.5 Container-menu guard

1. Open the master (activate it) and keep the ContainerMenu open.
2. You can't press K: the menu uses the cursor, so the hotkey is ignored.
3. With **QuickLoot IE**, look at the master without opening it and press K. The home card opens
   because QuickLoot's overlay doesn't block the hotkey. Deposit works, and no operation runs while a
   real ContainerMenu is open. If one is open, the log shows
   `Operation dropped: a ContainerMenu stayed open` after about 5 s.

### 2.6 Plain copies next to a special copy

Moving the plain (no extra data) remainder of an item uses `RemoveItem` with no extra list. When a copy
with extra data stays in the source (worn, favorited, quest, tempered, enchanted, renamed or stolen), the
engine takes plain copies first, as the container menu does. Dova Stash checks every such move: if a
special copy left anyway, it is moved back, the log has a line
`Move of plain ... took a tempered, enchanted, renamed or worn copy; put N back` (`[error]`, or `[warning]` when
every special copy is back), and from then on plain copies **of that item** next to a special copy stay where
they are (`Move skipped: ... left in ...`) until the game restarts. Ammo is the exception: with a worn stack of
an arrow or bolt, its plain copies count as equipped too and stay (the game equips ammo as a whole).

1. `player.additem 0001397E 3` (Iron Dagger x3) and equip one dagger.
2. Deposit.
3. **Expected:** 2 daggers go to their destination, the equipped one stays equipped. The log has
   `Moved Iron Dagger x2 (plain, beside a special copy) <player> -> ...` and no `[error]` line.
4. Temper one of two Iron Swords at a grindstone, keep 1 sword (Keep: *1 Swords*), Deposit. **Expected:**
   the tempered sword stays with you (the count) and keeps its tempering; the plain one goes to its destination.
5. Put a tempered and a plain Iron Sword into the master: both are sorted (the tempered one moves first).
6. Arrows picked up after equipping: equip 50 Iron Arrows, then `player.additem 0001397D 20`, Deposit.
   **Expected:** all 70 arrows stay with you, still equipped (the log has `Deposit: Iron Arrow ... stays: kept by
   always equipped`, possibly twice: the worn stack and the plain copies beside it); no `Move of plain ...` line.
7. **Fail if** the `Move of plain ...` line appears: send the log (the engine chose a special copy).

### 2.7 Items that come back when stored

1. Get an item whose script hands it back when stored (for example the Curators Storage Token from
   Legacy of the Dragonborn) and Deposit.
2. **Expected:** its prompt shows once. The log has
   `... came back from <container> right after it was stored (a script returns it); it stays where it is from now on`.
3. Deposit again: the item stays on you (`stays: comes back when stored`), and no prompt appears.

## 3. M2: categories, binding, Distribute, Learn, Retrieve

### 3.1 Bind containers

1. Look at the cupboard in the loft (by the weapon plaque) and press K. The container card shows *Cupboard* with
   the *Storage* switch (off) and *Manage home* (not set up yet).
2. Switching **Storage** on opens the category picker, folded to its groups. Open *Weapons* and pick **All weapons**.
3. Close the picker. The layout file now has the cupboard with `"categories": ["weapons.*"]`; the card shows the
   chip *All weapons*.
4. Bind the housecarl's dresser to *Armor › Heavy armor* and *Armor › Light armor*.
5. Press K at the dresser again: the chips read *Heavy armor*, *Light armor* (category names from `00_Default.json`).

### 3.2 Distribute on master close

1. `player.additem 00012EB7 2`, `player.additem 00012E49 1` (Iron Armor), `player.additem 0003EADD 2`.
2. Open the master, store all of them, and close it.
3. HUD: *Dova Stash: sorted N items into 2 containers*. The swords go to the cupboard, the armor goes
   to the dresser, and the potions stay in the master because they are homeless.
4. Close the master with nothing sortable in it. No HUD line appears.

### 3.3 Learn (hand placement)

1. Open the **bedroom end table** (not bound). Store a Dwarven Gyro or another misc item, then close it.
2. The log shows `Learn: <item> -> <table>: recorded` and `Learn: ... is now a managed container`.
   After you close the menu: `Saved layout ...`. The layout file now has
   `"learned": { "<item ref>": "<table ref>" }`.
3. Put the same item type into the master and close it. The item moves to the end table (*sorted 1 item into 1 container*).
4. Store an Iron Sword in the cupboard by hand. The log shows `Learn: ... unchanged`, because the
   cupboard already receives it via `weapons.*` and no learned entry is written.
5. Store something in an **ignored** container. The log shows `ignored (container is ignored)`.
6. Store something in the **master** itself. Nothing is learned (`ignored (master)` or no log line).
7. Our own moves are never learned. During Deposit, Distribute and Retrieve, no `Learn:` lines appear.

### 3.3a Undo, item families, category suggestion (DESIGN §8.6)

Defaults: `iSuggestCategoryAfter = 3`, `iLearnUndoSeconds = 5` (the INI; the suggestion count is under
Settings › Learning, live).

1. **Undo.** Put a Dwarven Gyro into the end table by hand and close the menu. HUD: *Dova Stash: Dwarven
   Gyro now goes to End Table. K: undo*. Press **K** within 5 s (aimed at anything, or at nothing).
   HUD: *Dova Stash: undone, Dwarven Gyro is not learned*; the log has `Learn: 1 learn(s) undone in
   Breezehome`; the layout file has no `learned` entry for it, and the end table is gone from
   `containers` again (it only entered the setup with that learn). Repeat and wait 6 s before pressing K:
   the hotkey opens the usual card, nothing is undone.
2. Put three different items in at once and close. HUD: *3 items now go to End Table. K: undo*
   (no item list). K within 5 s undoes all three.
3. **Families.** `help "Iron Sword of" 4 WEAP` lists the enchanted iron swords (made from the Iron Sword,
   `00012EB7`); add one ("of Burning") and one more ("of Scorching"). Put the first into the end table by
   hand. Log: `Learn: Iron Sword of Burning ... -> End Table: recorded (as Iron Sword ...)`; the layout's
   `learned` has the **Iron Sword's** ref (`Skyrim.esm|0x00012EB7`), not the enchanted one's. Then put a
   plain Iron Sword and the second enchanted one into the master: both move to the end table (*sorted 2
   items into 1 container*). Put the plain Iron Sword into the cupboard (`weapons.*`) by hand: `Learn: ...
   removed (container is the natural destination)`, the entry is gone, and the enchanted ones go to the
   cupboard again.
4. **Suggestion.** Clean slate; three different ordinary books (`help book 4 BOOK`, or take them off
   Breezehome's shelves). Put the first two into the end table by hand and close
   it: no question (2 < 3). Put the third in and close. ~5.5 s after closing (the undo window must pass
   first; with `iLearnUndoSeconds = 0` right after the close animation) the question window asks whether all
   Books go to End Table, with **Yes** / **No**. Not while any menu is open; never while a sort
   runs. Log: `Learn: asking whether all books.other go to End Table (3 learned)`.
   - **Yes.** HUD: *Dova Stash: End Table now takes Other books*. The layout: the end table has
     `"categories": ["books.other"]` and the three books are gone from `learned` (log: `... (3 learned
     item(s) now covered by it dropped)`). A book put into the master goes to the end table by category.
   - **No** (or Esc). Nothing on the HUD; the layout has `"declined": {"<end table ref>": ["books.other"]}`.
     Put a fourth book in: no question. Manage home → Containers → End Table lists the declined *Books*;
     **Ask again** removes it; the next book put in asks again.
   - A fourth kind: put three potions into a container another container already takes with the exact
     `alchemy.potions`: no question (an exact binding elsewhere). With `alchemy.*` elsewhere instead: the
     question comes (the exact binding wins by specificity, 3.4 shows the potions then go to the end table).
5. **Save as template** with learned items: the template has no `declined` (and `esm_dump.py check` warns
   if one is put in by hand). **Use template** over the layout keeps the `declined` entries of containers
   still in the setup.
6. **QuickLoot IE.** Deposit from the master with a weapon that goes to the cupboard, then within 5 s open
   the cupboard with QuickLoot (no E) and take the weapon. The log has **no** `... came back from ... (a
   script returns it)` line, and the next Deposit moves it again. (Before: it was marked as returning and
   never moved again that session.)

### 3.4 Sort all and Retrieve by category

1. Unbind the cupboard (its card: remove the *All weapons* chip with ×), and bind it to *Weapons › Swords* only.
2. Home card → **Sort all**. Daggers now sitting in the cupboard move back to the master
   (homeless), and swords stay. HUD: *re-sorted ...*.
3. Home card → **Retrieve**. Only groups with items appear, with counts, e.g. *Weapons 5*.
   Open *Weapons* and choose **Swords 3**. Only swords come back (*retrieved 3 items from 1 container*).
4. A group whose one stocked category is all of it (*Keys*) is that category's row: it retrieves directly.
5. With more than 50 items stored, **All items**: it asks inline (*Retrieve 70 · All items · Cancel*). Cancel goes
   back to the list; Retrieve retrieves them. With 50 or fewer it retrieves at once.

### 3.5 Ignore / Remove / Make master / Reset

1. Container card → switch **Storage** off (it doesn't ask: nothing is lost). HUD: *... is now ignored*. Deposit and Sort all never
   touch it, and learned items no longer go there.
2. **Storage** on restores it.
2a. A container with categories and a learned item: set it **Off**, then **Remove from setup** → confirm. HUD:
   *<name> removed (what's inside stays)*. Its entry and its learned items are gone from the layout
   JSON; its items are still inside. The master's card has no **Remove from setup**.
2a'. The same with **Empty to master** (the question shows "<n> items inside"): HUD *Sent <n> items to <master>*;
   the container is empty and gone from the layout JSON, the master holds its items. With the master out of reach the
   answer isn't offered; with nothing that can move, the container stays set up.
2b. Put a book into a container with no categories by hand (learning on), close it and look at it.
   **Expected:** the activate prompt reads e.g. *End Table (Books, learned)*.
3. Container card on another chest: no **Make master** (the home has a master). Manage home → the master →
   **Change master** lists the other set-up containers of the master's area → pick one. It asks first (its
   categories and learned items are forgotten; the current master becomes an ordinary container; no items are
   moved); **Cancel** returns to the *Change master* list. **Yes**: the old master becomes unmanaged and the new one is the master. The old master's
   items are not moved.
4. Manage home → Home → Setup file → **Reset setup** → confirm (*Clears this home's setup · backed up*). HUD:
   *Breezehome reset (setup backed up)*. The layout file is renamed to `<file>.json.<YYYYMMDD-HHMMSS>.bak`; only the newest 5 backups are kept.
   **No items are moved.**

### 3.6 Templates (zero-touch preview of M3)

1. After a reset, press K at any container and choose **Use template** on the setup card.
   HUD: *Dova Stash: Breezehome is set up*. The layout file has `"basedOn": "Templates/Vanilla/Breezehome.json@1.0.2"`.
2. Deposit. Loot is spread over the bound containers.
3. Manage home → Home → Templates: the one in use offers **Reapply** while the home has changes of its own;
   another template reads **Use**. Bind a category by hand first and Reapply asks (*Replaces your changes · Reapply
   template · Cancel*). A template that may not fit asks *May not fit this home* first. A timestamped `.bak` copy of
   the layout is written first.
   Category bindings come from the template; learned destinations, keep rules, ignored containers,
   explicit forms and containers you added yourself (now without categories) are kept.
4. Set `bAutoEnableTemplates = true` (the default), start a new session and enter Honeyside (`coc RiftenHoneyside`).
   HUD: *Dova Stash: Honeyside is set up (press K)*. Press K without
   aiming at anything: the home card opens; Deposit puts the loot away.
5. **Save as template.** In Breezehome with a setup of your own (master, a few containers with
   categories, one ignored container, a rack with categories, a mannequin with an armor set, a keep
   rule, some learned items): Manage home → Home → Templates → **Save as template**. Name shows *Breezehome*;
   type *My Breezehome* and save. HUD: *Dova Stash: saved as template "My Breezehome" (incl. N learned
   items)*. The file `Templates/User/My Breezehome.json` (in `Documents/.../SKSE/DovaStash/`) has
   your character's name as `author`, `"version": "1.0.0"`, the Breezehome `cell`, no `learned` and no
   `basedOn`, the master, containers, displays (with `set`) and `keep`; each learned item is in the
   `forms` of the container it was learned for (none for the master or an ignored container), and
   `requires` lists every plugin the refs and those items point into. Log: *Exported Breezehome as
   template "My Breezehome" v1.0.0 ... N learned item(s) kept as item bindings ...*, then
   *Templates: N loaded* and the home's template line.
6. **Offered right away.** No restart: Manage home → Home → Templates lists **My Breezehome** first (the player's own
   templates rank before the shipped one); outside the home, Settings → Templates → Catalogue lists it.
7. **Same name again.** **Save as template** → *My Breezehome* → the question window asks to replace it (the file,
   v1.0.0 saved as v1.0.1, the old file backed up). **Cancel** writes nothing (check the file time). Replacing
   writes v1.0.1 and leaves `My Breezehome.json.<YYYYMMDD-HHMMSS>.bak` next to it. Save a different home under the
   same name: the question says it is the template of another home.
8. **Round trip.** Manage home → Home → Setup file → **Reset setup**, then press K at a container → **Use
   template** (My Breezehome leads). The layout file has the same master, categories, ignored
   containers, displays, mannequin set and keep rules as before, an empty `learned`, the learned items
   as `forms` of their containers, and `"basedOn": "Templates/User/My Breezehome.json@1.0.1"`. Deposit
   sorts as before, learned items included. (Saved with *Include learned items* off,
   the template has no such `forms`, and learned-only items go to the master until you teach them again.)
9. Cancel (or Esc) in the save form saves nothing.

### 3.6a Player data outside Data (DESIGN §6.6)

The player data folder is `Documents/My Games/Skyrim Special Edition/SKSE/DovaStash/` (VR: `Skyrim VR`), next
to `DovaStash.log`; MO2 never puts it in `overwrite`. Layouts are in its `Layouts/`, with their history
(`<file>.json.<YYYYMMDD-HHMMSS>.bak`, newest 5) beside them.

1. **First start (migration).** With setups made by an older Dova Stash (in MO2's `overwrite/SKSE/Plugins/DovaStash/`,
   copies in `DovaStash/Backups/`), start the game. Log: *Player data: C:/Users/.../DovaStash*, one *Player data:
   Layouts/<file>.json brought over from ...* per file (templates under `Templates/User/`, `Filters.json` too), and
   the summary *N file(s) brought over ..., M backup(s) moved into their history*. The files under Data are left
   as they were; `Backups/` is gone (its `.bak` files are in `Layouts/`), and `Migration.json` lists the Data
   files. Start again: nothing is brought over.
2. **Every save.** In Breezehome, bind a category (or teach an item and close the container). Log: *Saved layout
   .../DovaStash/Layouts/Skyrim.esm_000165A8.json*. The first save of the session first logs *Backup:
   Skyrim.esm_000165A8.json backed up to ...json.<stamp>.bak* (never more than 5), or, when the newest entry says
   the same, *is the same as its newest backup; no new one* (debug). No hitch when closing the container.
3. **Clearing overwrite (the MO2 case).** Quit, delete `overwrite/SKSE/Plugins/DovaStash/` and
   `overwrite/SKSE/Plugins/DovaStash.ini` in MO2, start the game and enter Breezehome (or Whitepeak Tower). The
   setup is there, as it was; nothing is offered. `DovaStash.ini` is back in overwrite (log: *Settings: Data/SKSE/Plugins/DovaStash.ini
   brought back from its copy ...*), with your settings.
4. **Reset stays reset.** Manage home → Home → Setup file → **Reset setup**. The layout goes to its history; leave
   and enter again: no HUD line, no template turned on (`bAutoEnableTemplates = true` too). Press K at a container
   (or at nothing): the setup card leads with **Restore last setup** (its time on a second line); the templates
   and *Make ... the master* are under **Other ways**. Quit and start again: still reset (the old file under
   Data is not brought back).
5. **Restore.** Choose *Restore last setup*. HUD: *Dova Stash: Breezehome restored*; the layout file is back with
   the same master, categories, learned items and displays; Deposit sorts as before.
6. **Broken entry.** Reset, then break the newest `Layouts/Skyrim.esm_000165A8.json.<stamp>.bak` (delete a brace).
   Choosing *Restore last setup* gives *Dova Stash: that saved setup is broken (see DovaStash.log)*; the log
   says *could not be parsed; it is not used*. Nothing is written; the home stays not set up.
7. **Saving fails** (make `Layouts/` read-only): the log has *Saving ... failed* and *Saved ... under Data
   instead*; the next start brings that file over (it is newer).
8. Manage home → Home → Setup file → **Restore backup** lists each history entry by date; each asks first. An
   entry that is the setup as it is now is not offered.
9. **Removed homes.** A reset home's history is deleted 30 days after the reset, at a game start (log: *Deleted
   ...: its file was reset or removed more than 30 days ago*); the home is then offered its template again.

### 3.6b Other home mods: homes that sort themselves, rebuilt homes (DESIGN §9.1)

Use a throwaway save. The `Default` profile has Clockwork, Legacy of the Dragonborn, Mirele Bismath Reborn and
Wynter's Breezehome Redux; `Dova Stash Testing` adds LUFTSHIP K747, Skyfall Estate and Riverside Lodge.

1. **Startup.** The log lists *Homes that sort themselves: 16 listed, k apply in this game* and one line per
   home whose plugin is loaded (Clockwork, Legacy of the Dragonborn, Mirele Bismath Reborn: *its cells are left
   alone*; *Legacy of the Dragonborn: museum shipments*: *0 cell(s) left alone, 2 container(s) not used*; *Legacy of
   the Dragonborn: drop-off, sorting and sell containers*: *0 cell(s) left alone, 3 container(s) not used*). No
   `[error]` line.
2. **Left alone.** Enter Mirele Bismath (and Clockwork's castle, the Safehouse) and press K at a container and
   at nothing. HUD: *not a player home (Mirele Bismath Reborn.esp sorts items itself)*; no card, no template
   notice, no layout file written. Same message as before for Clockwork and Legacy of the Dragonborn.
3. **Conflicts (Wynter's Breezehome Redux enabled).** New session, `coc WhiterunBreezehome` with no Breezehome
   layout file. Log: *template Templates/Vanilla/Breezehome.json not offered: WynterBreezehomeRedux.esp rebuilds
   this home (conflicts)*, then *no layout*. No HUD notice; K at a container offers *Make ... the master*
   but no *Use template*. Settings → Templates → Catalogue (**Show** All if needed): Breezehome reads *conflicts:
   WynterBreezehomeRedux.esp*. Disable
   Wynter's: the template is offered again (§1.1).
4. **The auto-enable guard (Wynter's still enabled).** Copy `Templates/Vanilla/Breezehome.json` to
   `Templates/User/Breezehome test.json` and delete its `"conflicts"` line. With `bAutoEnableTemplates = true`,
   start a new session and enter Breezehome (no layout file). **Expected** (if Wynter's took out most vanilla
   containers): no setup is enabled; HUD *Dova Stash: Breezehome setup may not fit (press K)*; log, once: *Breezehome: template Templates/User/Breezehome test.json may not fit this
   home (another mod may have rebuilt it): x of y references there (... disabled or deleted, ... missing ...);
   offered, not enabled automatically*. K at a container: the setup card offers the template, and
   using it asks *May not fit this home* first. Choosing it still works and reports the
   unavailable containers (*N containers unavailable for now*). Nothing is moved or deleted. Note the counts
   in the log either way: if Wynter's keeps 60% or more of them, the template is enabled and the log line is the
   debug *... fits: ...*. Delete the test file afterwards.
5. **Hearthfire is not "rebuilt".** New game (or a save that never visited it), buy Lakeview Manor, build only
   the small house, `bAutoEnableTemplates = true`, enter. **Expected:** the template is enabled as before
   (*Lakeview Manor is set up...*); debug log *template ... fits: n of n references there (... not built yet
   ...)*. The cellar likewise once built.
6. **A cells entry and a containers entry of your own.** Add
   `Data/SKSE/Plugins/DovaStash/SelfSorting/50_Test.json` (MO2: a new mod or `overwrite`):
   `{"$schema": "dovastash-selfsorting-1", "homes": [{"plugin": "Skyrim.esm", "cells": ["ccEEJSSE001-Hstead.esm|0x0000087F"]},
   {"plugin": "Skyrim.esm", "containers": ["Skyrim.esm|0x000CB437"]}]}`. Restart. Log: two more entries
   (*1 cell(s) left alone, 0 container(s) not used* and the reverse). Tundra Homestead (Creation Club) is left
   alone (*Skyrim.esm sorts items itself*; stands in for Tundra Homestead - LotD Storage). In Breezehome (no
   Wynter's) K at the loft cupboard by the weapon plaque: *can't use Cupboard (Skyrim.esm sorts this container
   itself)*; with the Breezehome template enabled, Deposit sends weapons to the master instead, and the manager's
   Containers tab shows the cupboard with that reason; the layout keeps its entry. Delete the file and
   restart: all as before.
7. **Broken files.** Put `{` in `SelfSorting/50_Test.json`: log *[error] Homes that sort themselves: ...
   50_Test.json ...*, Settings → Troubleshooting → Problems lists it under *Homes that sort themselves (SelfSorting)*,
   and the shipped entries still apply. Rename `00_Default.json` away as well: *[warning] Homes that sort
   themselves: no list loaded; leaving Clockwork and Legacy of the Dragonborn alone*, and step 2 still holds
   for those two, step 8 too (the built-in list has Legacy's containers). Put the files back.
8. **Legacy of the Dragonborn's Museum Shipment Crate in a Dova Stash home.** Legacy of the Dragonborn enabled,
   `iLogLevel = 0`, a home with a setup (Breezehome with its template). Get the item: `help "Museum Shipment
   Crate" 4`, then `player.additem <id> 1` (LotD's MISC `0x000A8B56` with its load-order prefix), or the Shipment
   Planner in the museum's Hall of Heroes. In the home, drop it from the inventory: LotD's crate appears in front
   of you; choose to keep it there in LotD's message. Then:
   - K at the crate: HUD *Dova Stash: can't use Museum Shipments (ships its contents to the museum)*, no menu;
     log (debug) *Hotkey: ... refused: ships its contents to the museum (Legacy of the Dragonborn: museum
     shipments)*.
   - Open the crate by hand and put an iron dagger in: no *now goes to* HUD line, nothing learned (log, debug:
     *Learn: ... not usable (ships its contents to the museum ...)*); the layout file does not change. Take the
     dagger back out before five game hours pass, or it ships.
   - Leave a few items in the crate. Deposit and *Sort all* never put anything in it, and Retrieve (Hotkey → *Retrieve*)
     never takes from it: its items stay.
   - Bind it on purpose: add it to the home's layout file by hand (`{"ref": "LegacyoftheDragonborn.esm|0x001772AB",
     "categories": ["weapons.*"]}` in `containers`, if LotD moved *ShipmentCrate001*, the first free one; click the
     crate in the console to see its form id). Restart: the panel's
     *Containers* tab shows it grey with *ships its contents to the museum*; Deposit sends weapons elsewhere; the log
     warns *Container LegacyoftheDragonborn.esm|0x001772AB unavailable: ships its contents to the museum (Legacy of the
     Dragonborn: museum shipments)*. Remove the entry.
   - Sneak-activate the crate: LotD hands its contents back and returns the item. With the Museum Shipment Crate
     item in the inventory, Deposit treats it as a misc item (it goes to the container that takes misc items and
     comes back with Retrieve) unless a keep rule lists `LegacyoftheDragonborn.esm|0x000A8B56`.
   - In the museum, at the Display Drop-off and at the Safehouse sorting and sell containers, K still says *not a
     player home (LegacyoftheDragonborn.esm sorts items itself)* (its cells come first).

### 3.7 Displays (DESIGN §8.4)

Whitepeak Tower (77 racks, 6 mannequins, 50 item plaques) or any vanilla home (Breezehome has 9 racks).
`iLogLevel = 0`. Load-order prefixes below assume Dawnguard is `02`; check with `help "Elder Scroll" 4`.

1. Enter the home. Give yourself display gear:
   `player.additem 000139B9 1` (Daedric Sword), `player.additem 000139A6 1` (Glass Dagger),
   `player.additem 000139AC 1` (Ebony Battleaxe), `player.additem 0001399D 1` (Elven Bow),
   `player.additem 0001396E 1` (Daedric Shield), `player.additem 0001396B 1`, `0001396D`, `0001396C`,
   `0001396A` (Daedric armor set), `player.additem 00013952 1` and `00013954` (Steel armor and helmet),
   `player.additem 00061CD6 1` (Konahrik), `player.additem 020118F9 1` (Elder Scroll (Blood)).
   Equip one more sword and keep it equipped.
2. Deposit before turning anything on. **Expected:** no `Displays in` line; everything is stored, no rack
   gets anything.
3. Take the gear back out (Retrieve), look at an empty weapon rack, press the hotkey. **Expected:** the display
   card with *Auto-fill* off. Turn it on. **Expected:** HUD *Weapon Rack is used now*; nothing goes on the rack yet. (A rack that already holds a
   weapon or shield says *Weapon Rack is used now (full)*, and Deposit leaves it alone.)
4. The card now says *Any weapon* before *Add category*, with *Fill now*. **Add category** → *Bows*: the chip reads
   *Bows*.
4a. Categories that fit. Open *Add category* on a plain rack or weapon plaque, a dagger display, the middle and a
   side of a coat-of-arms rack, a mannequin and a bookshelf. **Expected:** the plain rack lists *All Weapons* and
   each weapon category (*Crossbows* only on a rack with a crossbow spot, the Unofficial Patch's), never Shields,
   soul gems, potions or misc; the dagger display *All Weapons* and *Daggers*; the coat-of-arms middle *All Armor*,
   *Shields*, *Heavy armor*, *Light armor*; its side every weapon category but Daggers, Bows and Crossbows; the
   mannequin the armor categories but Shields; the bookshelf the book categories. The manager's *Displays* tab
   offers the same per display. Then, in this home's layout file, give a used weapon plaque
   `"categories": ["soulgems.*"]` and leave and re-enter the home. **Expected:** the log has, once, `Displays:
   <plaque>: Soul gems can't go on a weapon rack; ignored (nothing goes on it)`; Deposit with a soul gem and a
   sword puts nothing on that plaque; the file still lists `soulgems.*`.
5. Use a second rack without categories, a dagger display, the middle of a coat-of-arms rack, a mannequin
   (aim at the mannequin: Whitepeak's have no name and no prompt, the hotkey still opens the *Mannequin* card;
   turn Auto-fill on and set its categories to *Light Armor*) and, in Whitepeak, a glass display case (aim
   inside it, at *Weapon Rack*), Konahrik's and the Elder Scroll's plaques. Then Deposit. **Expected:**
   - the elven bow on the bow rack (not the more valuable sword), the daedric sword or battleaxe on the
     second rack, the glass dagger on the dagger display, a weapon lying in the glass case,
     the shield on the coat-of-arms rack, Konahrik and the Elder Scroll on their plaques; the mannequin
     stays empty (no light armor) and the daedric set is stored;
   - the layout file's entries for the two plaques list their own item under `items` (Konahrik:
     `Skyrim.esm|0x00061CD6`), and nothing else ever goes on them;
   - each weapon sits on its rack like a hand-placed weapon (not on the floor, not floating, not turned
     sideways: a mace hangs upright, as when you place it yourself); the log has
     `Display: <item> from <player> on <rack> (rack) in <cell>`;
   - watch the racks while it fills (third person helps): no weapon is ever seen falling in front of you,
     lying on the floor or hanging in the air near a rack; each one just appears on its rack, one after the
     other (plaques: the model appears, nothing moves). Nothing ever lands near you, even on a big first
     Deposit from far away; the log has `Display: <item> for <rack> dropped on its <node>` for each, never
     `units off its ... after the drop`. Spam the activate key at a rack while it fills: nothing is taken
     before it is up;
   - the rack's activate prompt is gone: activating the weapon picks it up (no "you need a weapon equipped");
     the weapon stays up (it does not drop into your inventory 2 s later), and the log has
     `<rack>: holds <weapon> (activator disabled, trigger state ...)`.
5a. Same node as by hand (the Unofficial Patch picks special nodes; find form ids with `help "<name>" 4`).
   Store everything, empty the racks you use, and give yourself a warhammer, a mace, a Dawnguard
   crossbow and Dwarven crossbow, the Skull of Corruption, the Wabbajack, a Forsworn staff, a Falmer staff,
   the Shield of Ysgramor and a dwarven shield. Turn on plain racks (no categories), a coat-of-arms rack's
   sides and middle, and a glass display case; Deposit, a few at a time. **Expected:**
   - each item hangs exactly as when you place it yourself on the same rack (warhammer on the warhammer
     spot, not the battleaxe's; staves and shields on their own spots); the log has `Display: <item> goes on
     <node> of <rack> (the Unofficial Patch's choice)` for crossbows, staves and those shields;
   - crossbows only go on racks whose trigger has a crossbow spot (never on a coat-of-arms rack); elsewhere
     they are stored;
   - a Falmer staff (too long) never stays in a glass display case: if one is tried, the log has
     `<case> does not take <staff>: the staff is too long for the display case`, the staff is in your
     inventory, and the next Deposit puts another weapon in that case and never that staff.
6. Take the weapon off the bow rack (activate it), then Deposit. **Expected:** it goes back up on
   that rack; nothing else goes on racks you did not turn on; items still on display are not put up twice.
   Then take it down again and use *Fill now* on that rack: it goes up again; the hotkey at it then offers
   no *Fill now*, and leaving the cell and coming back keeps the weapon on the rack (no activate prompt).
   *Fill now* on a display case that holds everything it is made for is not offered either; on one that
   still lacks items you don't have it says *nothing you have or store fits <case>*.
   With a dragon claw (or another plaque item) in your inventory and an empty plain rack in use, *Fill now*
   on that rack never puts the claw up: it waits for its plaque, as in a Deposit. Deposit, then take the
   weapon off the rack and Deposit again: it goes up again (the log never says it "came back ... it stays
   where it is from now on" for an item a display took).
7. Look at the weapon on the rack, press the hotkey. **Expected:** the rack's card. Turn Auto-fill off: the
   weapon stays; after you take it down, Deposit stores it instead.
8. Temper a second Konahrik copy (`player.additem 00061CD6 1`, grindstone) and empty its plaque: Deposit puts
   only plain copies on item plaques (the tempered one goes to storage).
8a. Mannequins, Auto. Clear the mannequin's categories (remove the *Light Armor* chip), keep the
   Daedric set and the steel armor and helmet stored, *Fill now*. **Expected:** it wears the whole Daedric set
   (four pieces beat the steel pair); the steel stays stored; the log has `Display plan: ... (mannequin)`
   lines for the four pieces. With an armor mod whose pieces have no vanilla material keyword (most
   standalone armor mods), store its pieces, use a second mannequin, *Fill now*: it wears that mod's pieces,
   never mixed with vanilla ones.
8b. Mannequins, a chosen set. Use a third (empty) mannequin. Carry only the Ebony Armor
   (`player.additem 00013961 1`; other pieces: `help "Ebony" 4`). Hotkey at it: **Expected:** the mannequin card's set
   picker lists *Auto* (chosen) and the sets you have, most complete first, e.g. *Ebony 1/4*. Choose Ebony: HUD
   *Mannequin wears Ebony*, the card shows Ebony and *Fill now*; the layout entry has `"set": "Skyrim.esm|0x00013961"`. *Fill now*: only the cuirass goes on
   (the Daedric set stays stored). Give yourself Ebony Boots, Deposit: the boots go on too; *Fill now* is
   offered until all four slots are taken. Choosing *Auto* removes `set` (HUD *... picks its own
   set*); nothing is taken off.
8c. Choose a set for a mannequin that wears another one (the Daedric mannequin → Ebony). **Expected:** HUD
   *... wears Ebony once you take its armor off*; Deposit puts nothing on it; take the Daedric pieces off by
   hand, Deposit: the Ebony pieces you have go on.
9. Settings → Sorting → *Auto-fill displays*: six switches (Uniques, Weapon racks, Mannequins, Item plaques, Display
   cases, Bookshelves), each with *Dova Stash fills* or *You dress these* beside it and a tooltip saying what off means
   (*... Off: you dress these yourself.*). Every switch off, Deposit: no `Displays in` line, everything is stored. The
   INI has `iAutoFillDisplays = 0`. **Migration** (DESIGN §8.4): an INI with only `iFillDisplayKinds = 31` loads as 63
   (log *Settings: iFillDisplayKinds=31 (older INI) -> iAutoFillDisplays=63*), `iFillDisplayKinds = 33` (Uniques only
   with racks kept) as 32, `iFillDisplayKinds = 5` as 5 (Uniques off: plaques without cases); only `iFillDisplays = 1`
   as 32; only `bFillDisplays = false` as 0. Saving the settings drops the older key. A setup with
   `"fillDisplays": "UniquesOnly"` loads as Uniques alone and is written back as `"autoFill": ["unique"]`.
   9c. **A set of switches.** Displays tab → *Fill* (its checklist): **Use the default** ticked, then the switches the
   home has displays for, with the same names, icons, tooltips and state words as Settings. Untick **Mannequins**: Use
   the default unticks, the setup has `"autoFill"` without `"mannequin"` (an array, or `"All"` when every switch is
   on), Deposit leaves the mannequins as they are and their card reads *Home auto-fill off for mannequins*. Ticking
   **Use the default** again removes the key.
9a. **Uniques.** Settings → Sorting → *Auto-fill displays*: **Uniques** on, every kind off (the INI has
   `iAutoFillDisplays = 32`). In a home with a used empty rack, a used empty mannequin and an empty item plaque
   (Whitepeak Tower; or Breezehome with a plaque turned on), carry a sword, an armor set and the plaque's item. Deposit:
   only the plaque takes its item (log `Displays in <home> (only uniques): ...`); the sword and the armor are stored,
   the rack and mannequin stay empty. The rack's card reads *Home auto-fill off for weapon racks*; the hotkey's *Fill
   now* on it says *only uniques are filled in the settings*. Uniques off with the kinds on: the plaque made for one
   item is left as the player dresses it, the rack and mannequin fill. Automated in plan 47 (*3.7-whitepeak-uniques*).
   9a2. **Without the setup.** In a home set up by hand with no displays (a master only, no template), with Uniques on:
   the Displays tab shows every item plaque and scripted case used (ring tooltip *Used by Uniques*), *Use n more*
   leaves them out, and the racks unused. Turn one plaque's Auto-fill off: the setup gets an `ignored` entry for it.
   Carry that plaque's item, another empty plaque's item, the item of a plaque already holding its own, and a sword.
   Deposit: the empty plaque takes its item (log `Displays: n unique displays not in the setup used (Uniques)`), the
   one turned off and the full one get nothing, the sword is stored, and the setup still lists no display but the
   ignored one. The log's `Display: ... expects ... (unique)` lines name each plaque's item by FormRef (debug).
   Automated in plan 47 (*3.7-whitepeak-uniques-auto*).
9b. **Per home.** Settings: every switch on. Displays tab → *Fill* → untick everything but **Uniques**: HUD *only
   uniques are filled here*, the setup file has `"autoFill": ["unique"]`, and Deposit fills only uniques here, while
   another home still fills its racks. **Use the default** removes the key. Apply (*Re-apply*) the home's template: the
   choice stays, and *Use* does not ask about it. Automated in plan 47 (*3.7-whitepeak-uniques-home*: the setup file,
   Fill now refused, Re-apply, Use the default).
9d. **Learned displays** (DESIGN §8.4). With learning on, in a set-up home:
   - Open a used bookshelf, take one book out, close it: nothing is learned (no *learned* on the HUD, no `"learned"` in
     the setup), Auto-fill stays on, and the next Deposit puts a book that fits back on that shelf. Automated in plan 47
     (*3.7-whitepeak-shelf-learned*, which also checks the settings refusal of Fill now).
   - Dress a used mannequin by hand (*Dress by hand*, swap one piece, close): it is learned (*Dressed by hand*, no
     dressing mode); the next Deposit leaves it as dressed. Take one piece back off, then **Put back** on its card: the
     piece comes back from you or the stash (*Put back · 1 of 2 available* while another is missing); nothing else goes
     on.
   - Take a weapon off an auto-filled rack or wall plaque. Wait 6 s for both checks. Auto-fill stays on, no
     *learned (empty)* appears and the setup gains no `learned` field. Check an item plaque's *Take down* the same
     way. Plan 47 checks a wall plaque (*3.7-whitepeak-weapon-plaque*) and an item plaque (*3.7-whitepeak-extra*,
     then *3.7-whitepeak-uniques* fills it again).
   - Put the same weapon back by hand. After about 2 s the rack shows *Learned*. Take it off again and check that
     *Put back* still offers it. Swap in another weapon and check that the new placement is learned. On a shield
     plaque, empty slots stay unchanged. Deposit, Sort all and *Fill now* never teach their own moves.
   - Turn **Auto-fill** on on a learned display: HUD *<name> is auto-filled again*, `learned` gone, nothing taken off.
   - Save as template, apply it in a fresh save: the learned displays come with `"putBack": true` and the next Deposit
     puts their items back where you have them; a display you learned yourself before applying stays as you left it.
9e. **Bookshelf, Fill now on an empty shelf** (the 2026-12-11 bug: books already on another shelf, or with no shelf
   category, never went up). In Whitepeak Tower, with three books on other shelves and three copies in your
   inventory (A Minor Maze, Jokes, The Wolf Queen v7), *Fill now* on the empty shelf: all three go on it; a title is
   never shown twice on one shelf. With debug logging, a book no shelf takes logs `Display: no shelf takes <book> ...:
   <why>` once per fill (*quest item*, *a copy is on this shelf*, *no room left*...). A quest book never goes up, and a
   book a keep rule keeps stays with you. Automated in plan 47 (*3.7-whitepeak-shelf-fill-now*).
9f. **Outfit pieces on the card.** A mannequin in Outfit mode lists **Pieces** under the outfit row (icon, full name,
   *On it* / *On you* / *In <container>* / *Missing*), a 7-piece outfit folded to one line (*2 on it · 4 available ·
   1 missing*); **Redress** reads *Redress · 6 of 7 available*; with none of its pieces anywhere and wearing nothing
   it is greyed (*None of its pieces is on you or in your stash*). Checked with the preview's mock rows (Mannequin 3,
   4 and 5); confirm the names and places in game.
10. If a rack ever does not take a weapon, the log has `<rack> did not take <item>` and the HUD says the item
   is in your inventory; Deposit and Sort all skip that rack for the session, *Fill now* tries it again. Send
   the log. Leave the home while racks are still filling: the weapon not up yet is in your inventory, and
   when you come back every weapon on a rack is visible.
11. **Fail if** an item ends up on the floor, disappears (check `Inventory:` journal lines), is seen
   floating or falling on its way to a rack, stays invisible (a rack without its activate prompt and no
   weapon to see, or an invisible weapon you can still pick up), a rack shows two
   weapons, the game asks for an equipped weapon at a rack Dova Stash filled, a weapon comes back off a rack
   by itself, *Fill now* says *nothing ... fits* for a display that just took an item, a mannequin loses
   armor it was already wearing, or a mannequin with a chosen set gets a piece of another set. Send the log.
12. **Displays pre-defined by a template** (DESIGN §8.4, *Displays in templates*). Copy the shipped
   `Templates/Vanilla/Breezehome.json` to `Templates/User/Breezehome displays.json`, set `"priority": 1` and add
   (`NotInstalled.esp` must not exist):
   ```json
   "displays": [
     {"ref": "Skyrim.esm|0x00102A41", "label": "Sword rack",  "items": ["NotInstalled.esp|0x00000D62", "Skyrim.esm|0x0002ACD2"], "only": true},
     {"ref": "Skyrim.esm|0x00102A42", "label": "Modded rack", "items": ["NotInstalled.esp|0x00000D63"], "only": true},
     {"ref": "Skyrim.esm|0x00102A9E", "label": "Bow plaque",  "categories": ["weapons.bows"]}
   ]
   ```
   Start the game, Reset home in Breezehome, then **Use template**. **Expected:** the template is offered (no
   `not offered: missing NotInstalled.esp` line); the log has, once each at info,
   `Template Breezehome: Sword rack: 1 item doesn't exist in this load order (NotInstalled.esp|0x00000D62); skipped`
   and `Template Breezehome: Modded rack: 1 item doesn't exist in this load order (NotInstalled.esp|0x00000D63);
   skipped, nothing else goes on it until it does`; no warning or error. Carry Dawnbreaker
   (`player.additem 0002ACD2 1`), a Daedric Sword (`player.additem 000139B9 1`) and a Hunting Bow
   (`player.additem 00013985 1`), Deposit. **Expected:** Dawnbreaker on the sword rack, the bow on the plaque,
   the modded rack empty, the Daedric Sword stored. Leave and come back, Deposit again: the two lines are not
   logged again. The layout file still lists both `NotInstalled.esp` items.
13. **Plaques keep their own items.** In Whitepeak Tower, save a template (Save as template...) with a mask
   plaque in use, then edit that file: give the plaque `"items": ["Skyrim.esm|0x0001397E", "NotInstalled.esp|0x00000D64"]` (an Iron Dagger and a missing item).
   Reset home, Use template. **Expected:** the layout entry's `items` is the plaque's own mask again (debug:
   `Display ...: made for 1 item(s) by its script; the template's list (2) is not used`), no `doesn't exist`
   line for it, and Deposit puts the mask (never the dagger) on it. `esm_dump.py check` on that file warns that a
   template's `items` for the plaque are not used.
14. **Bookshelves.** Breezehome with the living room decorated (two shelves, 18 books each) and, with Hearthfire,
   the alchemy laboratory (two shelves, 11 books each); Whitepeak Tower for a home mod's shelves. Store
   everything, then give yourself books: `player.additem 0001B01C 1` (Advances in Lockpicking, a skill book),
   `0001B276` (Three Thieves, skill), `000A270E` (Spell Tome: Lightning Storm), `000F68AC` (The Nightingales
   Vol. 1, a plain book worth 500), `000F5CB2` (Paralysis Poison Recipe, a note), `0002D513` (the Elder Scroll
   (Dragon)), a second Three Thieves, and a dozen cheap books (`help "Book" 4`).
   - Aim at a living-room bookshelf (the shelf itself, where the game says *Book Shelf*), press the hotkey.
     **Expected:** the display card. Turn Auto-fill on: HUD *Book Shelf is used now*, nothing moves yet. The card
     then says *Any book*, with *Fill now*. The log has `Hotkey -> display menu: ... (bookshelf, used, empty)`.
   - Deposit. **Expected:** the books appear on the shelf right away (no need to open it): the two skill
     books' titles first, the spell tome, The Nightingales, then the cheap books by value; never the note,
     the Elder Scroll, or the second Three Thieves; the rest is stored as usual. The log has
     `Display: <shelf> takes 18 more books (its script counts 0 of 18; 18 markers, 0 inside)`, one
     `Display: <book> from <player> on <shelf> (bookshelf) in <cell>` per book and `<shelf>: its UpdateBooks placed
     the books on their markers`. Activate the shelf: the game says how much room is left (18 minus what went
     up), the menu lists exactly those books; close it: the books stay where they are.
   - Take one book off the shelf by hand (activate it on the shelf). **Expected:** it is in your inventory and
     no longer in the shelf's menu (the shelf's own trigger noticed, as without Dova Stash). Deposit: it goes
     back up. *Fill now* is not offered on a full shelf.
   - Use an alchemy-lab shelf (11 markers) with more books than fit stored or carried, *Fill now*. **Expected:**
     exactly 11 books go up, no *There is no more room* message, nothing handed back; the shelf's menu lists 11.
   - *Add category* on the second living-room shelf: *Notes & recipes* only, *Fill now*: the recipe goes
     up (and nothing else). Remove it, add *Spell tomes*: nothing more goes up there (the spell tome is on the
     first shelf: one copy of each title in the home).
   - A shelf the layout stores items in (before loading the save, remove `"ignored": true` from the other
     alchemy-lab shelf's entry in the home's layout file and give it `"categories": ["books.*"]`): the hotkey
     at it opens the container card, not the display card, and nothing fills it as a display.
   - Leave and come back: the books are still on the shelves, the shelves' menus list them; the books on the
     shelf can be taken as usual.
   - A book you did not take that goes missing from a shelf (Wuth Rein's `0x13C5`, §9.5) is put back: the
     put-back looks in the cell's containers first and moves that copy back (log `<book> was in <container>; it
     went back to ...`); only if it is found nowhere does a fresh copy go back (log `<book> was found nowhere in
     the cell; a copy goes back`). Deposit and Sort all then leave that shelf alone for the session.
   - **Fail if** a shelf shows a book its menu doesn't list (or the other way around after reopening it), the
     game says there is no more room, a book is handed back, the Elder Scroll or a note goes up uninvited, a
     title appears twice in the home, or a book disappears (check the `Inventory:` journal lines). Send the log.

### 3.8 Materials at the workbench: Move (DESIGN §8.5)

Breezehome (forge, tanning rack, alchemy lab, enchanter, cooking pot) or any home with stations, set up with a
master and a chest. `iLogLevel = 0`. Settings → *Materials at the workbench* → **Move** (`iCraftingSupply = 2`);
3.8b tests the default, Craft from storage.

1. Store materials: `player.additem 0005ACE4 10` (Iron Ingot), `player.additem 000800E4 10` (Leather Strips),
   `player.additem 00071CF3 6` (Iron Ore), `player.additem 000DB5D2 4` (Leather), `player.additem 00034CDF 5`
   (Salt Pile), `player.additem 0002E4FF 2` (Grand Soul Gem, filled). Deposit, then keep **2 Iron Ingots** on
   you (`player.additem 0005ACE4 2`).
2. Sit at the forge. **Expected:** before the menu shows, HUD *Dova Stash: N materials at hand*; the log has
   `Recipes: ... recipes at ... bench keywords` once (first station of the session), `Crafting supply: brought
   ...` per stack and `brought N items (... kinds) to <forge>` at info. The forge's lists show the recipes the
   stored ingots and strips allow. Nothing that isn't a forge material came (no salt, no soul gems).
3. Craft one Iron Dagger (1 ingot, 1 strip), leave the menu. **Expected:** HUD *Dova Stash: put 22 back* (9 ingots,
   9 strips, 4 leather, back where Deposit had put them); you still have your **2** ingots and the dagger. Log:
   `Iron Ingot ...: had 2, brought 10, crafted 0, now 11 -> 9 back` and `+1 Iron Dagger ... (crafted; stays with you)`.
4. Smelter: sit, smelt 2 Iron Ore into 2 Iron Ingots, leave. **Expected:** the 2 new ingots stay with you (the
   log line for Iron Ingot shows `crafted 2`); the 4 unused ore go back. Tanning rack: make strips from leather;
   the new strips stay with you, unused leather goes back.
5. Alchemy lab: every stored ingredient comes (not potions), the unused rest goes back; the potion you make stays.
   Enchanter: filled soul gems come; the one you use is gone, the rest go back; the enchanted item stays.
6. Grindstone / workbench: improve a weapon you carry. **Expected:** the tempered weapon never moves; the
   unused ingots go back.
7. Sit at a station and get up before the menu shows (move away quickly): everything brought goes back
   (`(got up)` in the log).
8. Sit at a station, wait for the HUD line, then quickload an older save before leaving the menu (or quit to
   the main menu and load). **Expected:** `Crafting supply: loading a game; the N items brought ... stay with
   you`; the loaded game is exactly as it was saved, and nothing is moved after it loads.
9. Settings → *Materials at the workbench* → **Off**: sitting down brings nothing. Turn on *Weapons and armor used
   as materials too*: with Dawnguard, a stored Crossbow comes to the forge (Enhanced Crossbow recipe); a tempered
   or enchanted one never does.
10. A station outside a home (Warmaiden's forge in Whiterun): nothing comes. A modded station (any mod adding
   its own bench keyword and recipes): its materials come without a patch.
11. **Fail if** anything you carried before leaves your inventory, anything you crafted goes into a container,
   an item disappears (check `Inventory:` journal lines), a favorited, worn, tempered or enchanted copy moves,
   or the forge's list misses recipes for materials that came (then the menu built its list before the pull:
   send the log).

### 3.8a Restock (DESIGN §8.7)

Breezehome (or any home) with a master and a satchel bound to *Alchemy* and a quiver chest bound to *Ammo*.
`iLogLevel = 0`. Start with no restock target of your own.

1. **Nothing for people who did not ask.** Home card (hotkey at nothing): *Restock* is dimmed, *No restock targets · 3
   to set up*; choosing it opens Manage home › Home › Keep on player & restock with the focus on *Add restock target*. Deposit behaves
   exactly as before (no *restocked* in the HUD line).
2. Stock the home: `player.additem 0003EADE 20` (Potion of Minor Healing), a few better healing potions
   (`help "Potion of Healing" 4` gives an ID), `player.additem 0001397F 120` (Steel Arrow),
   `player.additem 0001397D 30` (Iron Arrow). Deposit: everything goes into the satchel and the quiver chest.
3. Manage home → Home → Keep on player & restock → Restock → *Add restock target*: Potions (its number opens: type 10, Enter), and
   another: Arrows, 50. **Expected:** the row reads *Restock: 10 Potions, 50 Arrows*, and Keep ends with *+ Restock
   targets*. `Layouts/<cell>.json` has `"keep": {"restock": [{"category": "alchemy.potions", "count": 10}, ...]}`.
3a. **No loss on leaving an edit** (the 2026-12-10 loss): click *50 Arrows*, press ↑ three times, then click another
   fold (Selling). **Expected:** one *keep rules saved*, and Keep on player & restock open again shows *53 Arrows* with every other
   rule still there. Set it back to 50.
4. Home card → **Restock** (no longer dimmed). **Expected:** HUD *Dova Stash: restocked 60
   items*; you carry 10 potions, the most valuable first (the better healing potions before minor ones), and
   50 arrows: the 30 iron arrows are worth less than steel, so 50 steel arrows come (value order), taken from the
   quiver chest. Log: `Restock: restock alchemy.potions 10 (layout): carried 0, taking 10` and one
   `Restock: <item> x<n> from <container>` line per stack at debug.
5. Restock again. **Expected:** *Dova Stash: nothing to restock*; nothing moves.
6. Drink 3 potions and fire a few arrows (or `player.removeitem 0001397F 12`). **Deposit.** **Expected:** one HUD
   line *Dova Stash: deposited ... , restocked 15* (3 potions + 12 arrows), or *Dova Stash: restocked 15 items*
   when there was nothing else to deposit. You carry exactly 10 potions and 50 arrows again; nothing restocked
   went back into a container (log: the potions and arrows are `kept by restock ...`).
7. Carry more than the target (`player.additem 0001397F 30`) and Deposit: the 30 extra steel arrows go to the
   quiver chest (the target keeps 50 on you); nothing is restocked.
8. Settings → Keep on player & restock → turn off *Restock after Deposit* (`[Sorting] bRestockAfterDeposit`). Drop to 5 potions and
   Deposit: nothing comes back. Home card → Restock still works. Turn it on again.
9. Remove the Arrows target (its ×) and add Arrows to Keep with 50 instead: Restock tops potions only, and Deposit
   still leaves 50 arrows on you. The JSON has `"always": [{"category": "ammo.arrows", "count": 50}]`.
10. A global target on one item: Settings → Keep on player & restock → Restock → *Add restock target*, type `Skyrim.esm|0xA`
   (lockpicks have no category of their own), 5. Store 20 lockpicks in a container, carry 2. **Expected:** Restock
   brings 3 (the default *Keep: Lockpick* does not block it); Deposit leaves all 5 on you. A home's Restock row shows
   it under its own as *Every home: 5 Lockpick*.
10a. An older file: in a home's setup file write `"keep": {"quotas": [{"category": "alchemy.potions", "quota": 4,
   "restock": true}, {"category": "ammo.arrows", "quota": 20}]}` and load. **Expected:** Keep on player & restock shows *Keep: 20
   Arrows* and *Restock: 4 Potions*; the next change saves them as `always` and `restock` and drops `quotas`.
11. Ignored containers and displays: put potions in an ignored barrel and on nothing else; Restock takes none
   (*nothing to restock* if storage has no other potions). Quest items in storage never come.
12. Multi-cell home (§3.9): from the grounds, Restock takes only from containers reachable there, as Retrieve does.
13. Restock on leaving (`[Sorting] bRestockOnLeave`, on by default): drop to 5 potions, walk out of the front door.
    **Expected:** *Dova Stash: restocked 5 items* as the door is taken; outside you carry 10 (log: `Leaving <home>
    through <door>: Restock on leaving`). Going down to a cellar of a multi-cell home restocks nothing; walking off a
    home's grounds takes only from its persistent containers and those still loaded. Settings → *Restock on
    leaving* off: leaving brings nothing. Without a restock target nothing happens and nothing is said.
13a. Marked doors (DESIGN §8.7): look at the front door and press the hotkey. **Expected:** a card titled where the
    door leads (*Whiterun*, meta *Door*) with one dropdown, *Restock  Automatic*; its choices Automatic, When used,
    Never, each with a tooltip. Pick **When used**, turn *Restock on leaving* off, drop to 5 potions and leave:
    *Dova Stash: restocked 5 items* as the door is taken (log: `Door ... in Breezehome is marked Restock when used:
    Restock`, then `Left Breezehome through a door marked always: no restock after the move`); the setup file has
    `"doors": [{"ref": "Skyrim.esm|0x000166A9", "label": "Whiterun", "restock": true}]`. Manage home → Home → Keep on player & restock shows
    **Doors** under Restock with the door and its dropdown; with no marked door there is no Doors section. **Never** with *Restock
    on leaving* on: leaving brings nothing (log: `is marked Never: no restock at the door`). In a multi-cell home mark
    the door to the grounds (Lakeview Manor) before the grounds have loaded this session: When used restocks at it,
    Automatic does not. A plain door inside a home (a cellar hatch that opens in place) marked When used restocks
    when opened; its card offers Automatic and When used only. Automatic takes the door off the file and the list.
14. **Fail if** you ever end up with more than a target's number because of Restock, a keep rule you did not remove
   disappears, an item disappears (check
   the `Inventory:` journal), something comes from an ignored container, a display or outside the home, or a
   Deposit right after a Restock moves restocked items back.

### 3.8f Filters in every picker (DESIGN §7.3, §8.3)

Breezehome set up as in 3.8a. Automated in plan 10's 3.8f (the rules through the keep step; the picker by hand here).

1. Manage home › Home › Keep on player & restock › Keep's +: the picker's search field ends in the sliders (*Advanced*).
   Press it: the builder takes the tree's place, **one** Back (*Back to categories*); the list's own Back is gone
   meanwhile. Type a name ("Iron Daggers"), add *Weapon type is Dagger* and *Name contains Iron*; the count reads what
   it takes here. Back: the tree as left, focus on the sliders; Advanced again: the draft is still there. Save.
   **Expected:** the picker closes and Keep shows *Iron Daggers* with its icon; `Layouts/<cell>.json` has
   `"always": [..., "user.iron-daggers"]`.
2. Click its chip, type 2, Enter. With 3 iron daggers on you, Deposit leaves 2.
3. Restock's +: Iron Daggers is under Weapons with its pencil; pick it (its number opens: 3). Restock brings one back.
4. Never's +: Iron Daggers reads *· Always kept here* (Keep wins). Remove the Keep entry; Never's + now picks it, and
   Deposit takes every iron dagger.
5. Settings › Keep on player & restock: the same three pickers for every home, with Advanced.
6. A weapon rack's card (Auto-fill on) › its category +: the list ends with the filters that fit (Iron Daggers, not a
   Books filter) and the sliders sit beside Done. Make a filter there; Save adds it to the rack. A bookshelf offers only
   book filters. A mannequin in *By category* the same with armor filters.
7. A filter is an object (DESIGN §7.3). Bind Iron Daggers to a container too, then open it from that container's chip and
   press the bin. **Expected:** *Used in 2 places: <container>, Breezehome keep rules* (muted; the keep block is one place) with **Remove from
   here** and Cancel; nothing is deleted. Remove from here: the chip is gone from the container, the line names the
   places left, Keep, Never and Restock still work, `Filters.json` still has it. Remove the keep entries too; the bin now
   asks *Delete Iron Daggers? Nothing uses it.* Delete: it is gone from every picker. A rule left on a missing id (an
   older DLL's Delete, or `user.gone` typed into the layout by hand) stays, dimmed, *Gone (missing filter)*, its tip
   says why; nothing moves for it; the log names it once at game start (*Filters: user.gone is named ... but no filter
   has that id*).
7a. Settings › Custom filters: every filter with its mark (the badge on it), its name and *N places* or *Unused*. Open one
   used in this home: its places, one per line, each a link (a container's card, the display's card, Home › Keep on
   player & restock, Settings' Keep rules); another home's place is dimmed with *<home> isn't loaded*. Its builder has
   no Back; Esc folds the row. Its bin while used says *Used in n places · Take it off each first.*; once unused it
   deletes. With no filters: *None saved · make one with Advanced in any category picker*. The search finds a filter by
   name and opens its row.
7b. Templates: save a template with Iron Daggers on a container, change Iron Daggers' conditions, then apply the template
   to another home. **Expected:** `Filters.json` keeps your Iron Daggers as changed and gains *Iron Daggers (2)*
   (`user.iron-daggers-2`) with the template's conditions, and that home's container names `user.iron-daggers-2`; the log
   says *the template's user.iron-daggers is user.iron-daggers-2 here*. Unchanged, the template uses your filter and
   nothing is added.
7c. The badge: a filter's chip, picker row, keep chip, display choice, rail mark and search result show its own icon
   with two small sliders at the lower right (tip *Custom filter*), at 1920×1080, 1280×720 and in the Nordic theme; a
   shipped category never has it; a missing filter never has it.
8. Every filter row and chip has an icon (its items', its group's, else the sliders); a long name ends in an ellipsis
   on one line and shows whole when hovered.
9. **Fail if** a filter in a rule is ever dropped from the setup without the player removing it, a filter is deleted
   while anything uses it (any home, the keep rules for every home), or an item moves because of a filter that is gone.

### 3.8g The more specific rule wins (DESIGN §7.4)

Breezehome set up from its template. Automated in plan 10's 3.8g (Deposit with a Books container and a Journals Only
filter); unit tests in `tests/SpecificityTests.cpp` and `tests/KeepSpecificityTests.cpp`.

1. The Bedroom end table (right) binds Books (`books.*`). On the Small living room sack, the category picker's
   Advanced: *Journals Only*, *Category is Books* and *Name contains journal*. Save.
2. Carry a journal (*Fisherman's Journal*) and a skill book (*Battle of Red Mountain*). Deposit.
   **Expected:** the journal is in the sack, the skill book on the end table, whatever order the containers are
   listed in; the log reads `Deposit: Fisherman's Journal [...] x1 -> ... (category user.autotest-journals-only)`.
3. Bind *Notes & recipes* alone (`books.notes`) on another container, and *Everything* on a third. A letter goes to
   the Notes container, not to Books or Everything. A journal still goes to the sack.
4. Disable the sack (or take its filter off): Deposit sends the next journal to the next most specific container
   (Notes & recipes, else Books), never leaves it with you while one is there.
5. Keep rules: *Keep Arrows 10* and *Never Ammo* in the same home: Deposit leaves 10 arrows and takes every bolt.
6. The filter builder on another container with a broader filter (*Category is Books*): the backtest mutes the journal,
   its tip *Journals Only comes first: goes to Small living room sack*.
7. **Fail if** a broader container ever takes an item a more specific one here could take, or an item is left with you
   or lost while any container could take it.

### 3.8b Materials at the workbench: Craft from storage (DESIGN §8.5)

Same home as 3.8, Settings → *Materials at the workbench* → **Auto** (`iCraftingSupply = 0`, the default),
no other crafting mod installed. `iLogLevel = 0`.

1. Startup. **Expected:** `Crafting hooks: installed (item count ..., inventory list .../..., PlayerCharacter::RemoveItem)`
   and `Materials at the workbench: craft from storage (auto, game data loaded)`. Settings → Crafting shows
   *Auto · From storage*. On VR instead: `Crafting hooks: not on VR ...` and `move (auto, ...)`.
2. Store materials as in 3.8 step 1 and carry none: Deposit everything, then make sure you carry no Iron Ingot,
   Leather Strips or Leather. Put **one** Iron Ingot into the master and **one** into another container by hand
   (two containers hold ingots), and keep the rest of the ingots where Deposit put them.
3. Sit at the forge. **Expected:** HUD *Dova Stash: N materials at hand*; the log has `Crafting from storage at
   <forge> in <home>: N materials (K kinds) in C containers` and a debug line per material (`Iron Ingot x12 in
   Chest, Master`). **No** `ItemMover: moved` line and nothing in your inventory changes (check with Tab before
   and after). The forge lists the recipes the stored materials allow, with counts like `Iron Ingot (12/1)`.
   When the menu opened before Dova Stash saw the station, the log also has (debug) `... the crafting menu was
   open before the session began; its recipe list was built again`, and the list still shows the stored counts.
4. Craft one Iron Dagger. **Expected:** the dagger is in your inventory; one ingot and one strip are gone from
   the containers (open them), nothing else moved. Log (debug): `Crafting from storage: Iron Ingot ... x1:
   carried 0, brought 1 from ...` and the same for the strip; one `ItemMover: moved 1 items` per material.
   The ingot came from the container ingots are sorted to (bound container first), not from the master.
5. A recipe needing more than one container holds: pick an iron recipe that needs several ingots (the
   requirement line says how many, e.g. an Iron Greatsword). Leave the menu and arrange storage so that the
   ingot container holds one ingot fewer than the recipe needs and the master holds one (put the others in an
   ignored container). Sit down again and craft it. **Expected:** the item is made; the ingot container is
   emptied first, then the master's ingot (`brought N from <container>, Master`); the menu's counts go down by
   what was used.
6. Carry some yourself: `player.additem 0005ACE4 1`, craft an Iron Dagger. **Expected:** your own ingot is used
   (`carried 1, brought 0`, no move), the strip comes from storage.
7. Leave the menu. **Expected:** `Crafting from storage (crafting menu closed): N materials taken from storage
   at <forge> (... crafts; <containers>)`; no HUD *put back* line, nothing moves.
8. Smelter (ore → ingot), tanning rack (leather → strips), cooking pot (any recipe whose ingredients are all
   stored), grindstone and armor workbench (improve gear you carry). **Expected:** each lists what storage
   allows; the gear you improve is your own (stored weapons are never offered for tempering); the new ingots,
   strips, food stay with you; materials leave the containers only when used.
9. Alchemy lab: store `player.additem 00077E1C 5` (Blue Mountain Flower) and `player.additem 0004B0BA 5`
   (Wheat) by Deposit, carry **2** Blue Mountain Flowers yourself. Sit down. **Expected:** the ingredient list
   shows Blue Mountain Flower **once** with 7, and Wheat with 5 (stored only); no duplicate lines. Make a potion
   from both. **Expected:** one of your own flowers is used first (`carried 2`), one Wheat comes from storage;
   the potion stays with you. Make 3 more: your second flower is used, then stored ones. Favorite one of your
   flowers first and sit again: the flower line then shows only what you carry (the favorited copy keeps the
   game's own entry).
10. Enchanter: filled soul gems are **brought** as in Move (log `Crafting supply: brought ...`), the unused ones
    go back when the menu closes. Expected log on sitting down: no `Crafting from storage at` line.
11. Big hoard: a home with thousands of stored items (for example `player.additem 0005ACE4 2000`, the same for
    20 other materials, Deposit). **Expected:** sitting down shows no hitch (compare with Move in 3.8: that
    moves every stack); the log's `Crafting from storage at` line comes within a frame or two of sitting down.
12. Menu closed mid-craft: start a craft and close the menu (Tab) on the confirmation, and once while the craft
    sound plays. **Expected:** the session ends with its summary line; nothing else moves; no material is lost
    (count the containers before and after), and a confirmed craft produced its item.
13. Get up without crafting, sit again at another station, and quickload while seated. **Expected:** `...
    (got up)`, `(another station)` and `(loading a game)` summary lines; nothing moves in any of them.
14. Remove materials behind the menu's back: sit at the forge, open the console and `removeallitems` on the
    container that holds the ingots (`prid <id>` first), then craft something that needs ingots. **Expected:** the
    craft takes what you carry (as without Dova Stash), the log says `... of the ... needed could be brought;
    bringing the materials for the rest of this visit`, and the menu refreshes with the materials brought (Move).
    Nothing is lost.
15. Settings: choose **Move**, sit down: 3.8 behaviour. Choose **Off**: nothing. Back to Auto: craft from storage
    again, without a restart (the log says `Materials at the workbench: ... (..., setting changed)`).
16. An older INI with `bCraftingSupply = false` (and no `iCraftingSupply`): **Expected:** `Settings: bCraftingSupply=false
    (older INI) -> iCraftingSupply=1 (off)`; saving any setting writes `iCraftingSupply = 1` and removes
    `bCraftingSupply`.
17. With another crafting mod (install Crafting Pulls Resources From Containers, Nexus 135613, or Linked
    Crafting Storage): **Expected:** `Materials at the workbench: off (auto, game data loaded): Crafting Pulls
    Resources From Containers is loaded and already does this`, no `Crafting hooks: installed` line, and
    Settings → Crafting shows *Auto · Off* with the same note. Sitting at the forge: Dova Stash does nothing, the
    other mod works alone. Then set `iCraftingSupply = 3` (your choice wins): `craft from storage (your setting,
    ...)`. Both mods now answer the menu: counts may include the containers twice. **Fail if** anything is lost
    or the game crashes; report what you see.
18. **Fail if** a count in a crafting menu ignores stored materials, a craft takes from storage what you carry
    yourself, a favorited, worn, tempered, enchanted or quest copy in a container is used, anything moves when
    sitting down or getting up (except at enchanters), an item disappears, or the alchemy list shows the same
    ingredient twice. Send the log.

### 3.9 Homes that span several cells (DESIGN §6.7)

Lakeview Manor with the main hall built and its smithing area outside (anvil, smelter, tanning rack, grindstone,
workbench in the exterior cell `Skyrim.esm|0x00009BF7`, `BYOHHouse1Exterior`; the garden in `0x00009BD6`).
`coc BYOHHouse1Falkreath`, apply the *Lakeview Manor* template (or make the main hall chest the master),
`iLogLevel = 0`. Lakeview's chests, cupboards, wardrobes, safes and end tables are persistent; its sacks,
satchels, barrels and strong boxes are not (`esm_dump.py cell "HearthFires.esm|0x00002FEC"`,
`reachableFromOtherCells`).

1. **Single cell unchanged.** Before adding anything, play 3.1–3.4 in Breezehome and in Lakeview: same
   results and log lines as before this feature (no `area` lines, no `Multi-cell homes:` line at startup).
2. **Add the grounds.** Deposit some iron ingots, leather strips, ore and leather (they go to the main hall
   chest (east) and the display wardrobe). Walk out of the front door and press the hotkey at nothing.
   **Expected:** the area card, *Add to Lakeview Manor*, with the name field pre-filled with *BYOHHouse1Exterior*
   (the cell's own name). Type *Grounds* and add: HUD *Dova Stash: Grounds is now part of Lakeview Manor*; the
   layout file `Layouts/HearthFires.esm_00002FEC.json` now has
   `"cells": [{"cell": "Skyrim.esm|0x00009BF7", "label": "Grounds"}]` right after `cell`; the log has
   `Add area: ... named "Grounds"` and, on the next hotkey, `Cell ...: part of Lakeview Manor` with the areas
   and, per container, `reachable from every area (persistent)` or `reachable only in Lakeview Manor (not
   persistent)`. Pressing the hotkey again opens the home card; Manage home → Home → Areas lists *Grounds* with
   a pencil after its name and *Remove*.
   **Variants:** add with the name unchanged or empty: the area is added without a label (HUD *this area is now
   part of Lakeview Manor*, `"cells": ["Skyrim.esm|0x00009BF7"]`, no `label`).
   Areas → the pencil after *Grounds* → type *Yard*, Enter: HUD *Dova Stash: area renamed to "Yard"*; the cards' meta line, the Areas
   list and the remove question say *Yard*; an empty name brings the cell's own name back (written as a plain
   string again); × or Esc changes nothing.
3. **Forge outside, supplies inside.** Sit at the outside anvil. **Expected:** *Dova Stash: N materials at hand*;
   the ingots and strips came from the main hall containers (log: `brought ... from Chest [HearthFires.esm|...]`).
   Craft an iron dagger, leave: *put N back*, and inside, the unused ingots and strips are back in the same
   containers. Smelter and tanning rack the same.
4. **Deposit / Retrieve outside.** Outside, hotkey → Deposit: items go into the persistent containers inside
   (log lines name them), anything bound to a sack or satchel stays with you or goes to the master
   (`Container ... unavailable: only reachable in Lakeview Manor (not a persistent reference)` at debug, no
   warning). With only non-persistent containers taking what you carry, nothing moves and the HUD reads *Dova
   Stash: nothing deposited (N items left: no container here takes them)* (*master not here* when the master
   is inside, *visit Cellar first* when a container they belong in stands in an area not visited this session;
   plan 21 3.9.1-unvisited, then 3.9.1-visit with every area visited), not *nothing to deposit* (manual for Tundra Homestead, plan 38's 3.9-tundra-b2, as its cellar has a
   master of its own). In an area with its own master (`cells[].master`: the Tundra Homestead cellar, the Myrwatch
   gallery) Deposit puts what has no container there in that chest (plan 38, 3.9-tundra-b: a potion into
   `ccEEJSSE001-Hstead.esm|0x00000F85`); the hotkey at nothing there is titled plainly, with no *(master not here)*
   (3.9-tundra-b3), and the hotkey at `0xF85` opens the home card (3.9-tundra-b5). A sword stored in the cellar
   chest moves on when it is closed, and nothing is learned (3.9-tundra-b4). Retrieve → Ingots: they come from inside. Manage home → Containers → a main hall chest → **Open**: its container
   menu opens (unverified: report if it closes at once or shows nothing).
5. **Manager.** Outside, Manage home → Containers: the rail groups containers by area; sacks inside read *only
   reachable in Lakeview Manor* (the debug log says *(not a persistent reference)*; no warning).
6. **Cellar with its own setup.** `coc BYOHHouse1FalkreathBasement` with a setup of its own (a master made there,
   or the retired *Lakeview Manor Cellar* template: plan 21 installs a copy as `Templates/AutoTest/LakeviewManorCellar.json`):
   the cellar stays its own home (its own master). Add
   `"HearthFires.esm|0x00004849"` to the main hall's `cells` by hand: the cellar still stays its own home, and the
   main hall's manager says *&lt;cellar&gt; has its own setup; Reset it there to make it part of this home.* (the
   `cells` entry's label, else the cell's name, never a form ref). **Reset setup** (Manage home → Home → Setup file) in the cellar: on the
   next hotkey there it is part of Lakeview Manor. With a setup made by the old Cellar template and nothing
   changed, applying *Lakeview Manor* in the hall takes the cellar in (its `replaces` names the old file): log *Lakeview Manor: took in Cellar (untouched template setup)*, the cellar's file goes to a `.bak`, and the
   next hotkey in the cellar shows it as part of Lakeview Manor. Reset is only needed when the cellar's setup has
   changes of the player's. Automated in plan 21, test 3.9.6.
7. **Remove.** Outside, Manage home → Home → Areas → *Remove* on Grounds → confirm: HUD *Dova Stash: Grounds
   is no longer part of Lakeview Manor*; the hotkey there says *not a player home (exterior cell not owned by
   you)* or offers the area again right after coming out of the door. `cells` is gone from the file (no empty
   list).
7a. **One home per cell.** With the grounds part of Lakeview Manor, set the cellar up as its own home (step 6)
   and walk from the cellar out into the grounds: no *Add this area to Lakeview Manor, Cellar* is offered there
   (the cell already belongs to Lakeview Manor; the hotkey opens Lakeview's home card), and no template
   notice or auto-enabled template appears in the grounds.
7b. **Part of a home not set up.** With no setup in Tundra Homestead, `coc` into its cellar: the first visit says
   *Dova Stash: part of Tundra Homestead; set it up in its main room*. Press the hotkey: the *Part of a template* card offers
   only *Use Tundra Homestead* (no separate setup); Esc changes nothing
   (3.9-tundra-h). Choosing it sets up the whole home from there, and the cellar is an area of it (3.9-tundra-h2).
   When the main room already has a setup of its own, the hotkey in the cellar gives the notice instead.
7c. **Make master of the container's area.** In Heljarchen Hall's Smelter yard, aim the hotkey at the Grounds chest
   across the border: its card's **Make master** makes it master of Grounds (the container's area, not yours), asking
   first; it becomes the Grounds' master, and the Smelter yard and the home's master stay. Plan 22 3.9-heljarchen-border.
8. **Persistent exterior container.** Add the grounds again, bind the outside chest `HearthFires.esm|0x00003068`
   to *Building materials* (from the manager, outside), go inside, Deposit lumber. **Expected:** it goes to the
   outside chest while you are inside (it is persistent). If it does not (log: `container is not in this home`),
   the exterior cell's grid was not known: report it with the log.
9. **Loading a game** outside right after leaving the house: no area is offered until you come out of a home
   again.
10. **Two exterior areas.** Add the garden's cell too (`Skyrim.esm|0x00009BD6`, walk into it from the grounds
   and press the hotkey). Standing in the grounds, aim the hotkey at a container in the garden's cell (both
   loaded): its container card opens, as for one in your own cell. A rack or mannequin across the border is not
   offered (displays only in your own cell).
11. **Fail if** an item disappears, a move touches a non-persistent container in another cell, a display in
   another cell is filled, a single-cell home behaves differently from before, or a file without `cells` gains
   one.

### 3.10b Quick keys (DESIGN §11.1)

In Breezehome, set up, with a sell chest holding a few tankards and favorite 1 bound to a weapon:

1. **Deposit.** Pick up a few things, hold K (the hotkey), press 1, let go of K. **Expected:** they are deposited
   (HUD *deposited N items*), no menu opens, not even when K comes up, and the favorite-1 weapon is not equipped.
   A tap of K alone opens the home's menu when the key comes up.
2. **Sort all / Open master / Restock.** K+2 sorts every container; K+3 opens the master (the same 3 as the home
   card's *Open master*); K+4 restocks to your restock targets, or says *no restock
   targets here; set one up in Keep on player & restock* without one (and opens Keep on player & restock at Restock).
3. **Sell.** K+5. **Expected:** *Sell N items for G gold?* with *Sell*, *Look inside*, *Cancel* (focus on
   Cancel). *Look inside* opens the sell chest; close it and the question is back. Settings › Selling › *Ask before
   selling* off: K+5 sells at once.
4. **Elsewhere.** Outside the home (Whiterun's streets), K opens its menu as soon as it goes down, and K+1 uses
   favorite 1 as usual; in the home with the inventory open, K+1 does nothing of ours.
5. **Follows the hotkey.** Settings › Hotkey: Keyboard → J. J+1 deposits; K+1 is the game's again.
6. **Rebind.** *Modifier same as hotkey* off: Modifier shows J. Modifier → Ctrl, Deposit → 5. Ctrl+5 deposits, and
   J opens its menu on the press again.
7. **Keys stay put.** Settings › Hotkey: click Sort all and press 1. **Expected:** *1 is Deposit's key* under Sort
   all; Deposit still 1, Sort all still 2, the home card still numbers Deposit 1. Press 6 for Sort all: it takes it,
   the note goes, *Default keys · Put back* appears; Put back brings 1-5 and F back. Modifier → 1, or the keyboard
   hotkey → 3 with *Modifier same as hotkey* on: refused the same way. Off on Sell unbinds Sell alone.

### 3.10 The sell chest (DESIGN §8.8)

Breezehome set up (a master plus a chest bound to `weapons.*`), `iLogLevel = 0`, `[Selling]` at its defaults
(`iSellPricePercent = 100`, `iAutoSellHours = 0`). Pick a spare container (a sack or an end table) as the sell
chest. Find two clutter items' ids with `help "Tankard" 4` and `help "Silver Goblet" 4`.

1. **Mark it.** Hotkey at the spare container → **Make sell chest**. **Expected:** with timed selling on it asks in place (otherwise it applies at once); the tooltip explains it
   (sold only on Sell now, after you confirm; stolen, improved, quest and kept items stay; nothing sold now).
   Confirm → HUD *Dova Stash: Sack is now the sell chest (Clutter)*; the setup file has `"sell": true` and
   `"categories": ["misc.clutter"]` on it; the activate prompt reads *Sack (Sell: Clutter)*. Nothing was sold.
   Startup log once a sale is planned: `Sell chest: barter settings fBarterMin 2 fBarterMax 3.3 fBarterSellMax ...`
   (send the fBarterSellMax value back).
2. **Routing.** `player.additem <tankard> 5`, `player.additem <goblet> 2`, `player.additem 0001397E 2` (Iron
   Dagger), Deposit. **Expected:** the tankards and goblets go to the sell chest, the daggers to the weapons chest.
   Put one Iron Dagger into the sell chest by hand: HUD *Iron Dagger now goes to Sack. K: undo*; no category
   question is ever asked for the sell chest. **Sort all**: the dagger stays in the sell chest. **Retrieve >
   All items**: nothing comes out of the sell chest. Sit at the forge: nothing comes from the sell chest.
3. **Never sold.** Into the sell chest by hand: a stolen item (take something from a shop while unseen), an
   improved weapon (grindstone), a potion you made, 10 lockpicks, a quest item if you have one (it will not go in:
   fine). Then hotkey at the sell chest. **Expected:** its card shows *Sell N items*.
4. **Price.** Note the gold for the tankards and the dagger, then compare with a merchant (Belethor) for the same
   items, Speech unchanged and no Allure: the same per-item price (the vanilla formula: value / (3.3 - 1.3 ×
   Speech / 100), times Haggling and Fortify Barter). `player.setav speechcraft 100` → the sell chest's price
   rises to half the value. `player.addperk 000BE128` (Haggling) → 10% more.
5. **Sell now.** *Sell 8 items* → the question *Sell 8 items for N gold?* with the items (*Silver Goblet
   x2, Tankard x5 +1 more*) and what stays (*13 stay: 1 made by you, 1 customized, 1 stolen, 10 kept by a keep
   rule*), buttons *Sell*, *Look inside* and *Cancel*. *Cancel*: goes back to the card it came from, and nothing is
   sold (Buy back's question the same). *Look inside*: the sell
   chest opens; take one tankard out and close it: the question is back with *Sell 7 items* (automated in plan 26,
   prisma-sell-look). *Sell*: HUD *Dova Stash: sold 8 items for N gold*; your gold rose by N; the
   chest holds only what stays. Log: one `Sell chest: sold <item> xN for G gold (g each) from Sack [...]` per
   stack and `Sell chest (sell now): sold 8 items for N gold in Breezehome` at info.
6. **Buy back.** Hotkey at the sell chest (or the master) → *Buy back* → confirm: HUD *bought back 8 items for N gold*, the items are back in the sell chest, your gold is down
   by N. The entry is gone afterwards (one buy-back per sale). Drop your gold below N after a sale (`player.removeitem
   0000000F <n>`): *buying back takes N gold*, nothing changes. Load a save: no buy-back is offered.
7. **Changed meanwhile.** *Look inside* allows edits and asks again with the new total. If the chest changes
   while the original question is pending, answering *Sell* leaves the items and gold untouched and reports
   *the sell chest changed; sell again*. Plan 26 (`prisma-sell-swap`) swaps a tankard for a goblet while the
   prompt still names the tankard. The count and price stay equal at one item for one gold.
8. **Manager.** Containers: the sell chest reads *Sell chest*; **Stop selling** (or Storage off) turns it off (HUD). Home → Selling →
   *Sales history* lists each sale (game time, chest, items, gold, *(bought back)*); each opens to its items.
9. **Timed selling.** Settings → Selling → auto-sell delay = 1 h. Put 3 tankards in the sell chest, close it.
   **Expected:** nothing sold yet (log at debug: `timed selling (a container closed): 1 kinds of item seen since
   day ...`). Wait 1 hour in the home (T): HUD *Dova Stash: sold 3 items for N gold*; the log says `(timed)`.
   Put 2 more in, wait 30 minutes: nothing; wait another hour: they go. Leave the home for a day and come back:
   what was there when you left is sold on entering. Load a save and wait 30 minutes: nothing (the period starts
   again after a load). Set it back to *off*: nothing sells by itself any more.
10. **Template switch.** With a sell chest of your own, switch to the home's template (Manage home → Home → Templates → *Use*): the sell
    chest is no longer one (the role comes from the template); its items stay in it.
11. **Fail if** anything is sold without a confirmation (or timed selling off), anything leaves any other container, a
    stolen / improved / enchanted-by-you / renamed / quest / favorited item or a potion you made is sold, the gold
    differs from the confirmation, a buy-back gives back other items, or items appear on the floor next to the
    chest instead of disappearing (then `RemoveItem` without a target drops rather than removes: send the log).

### 3.10c The home's own stock (DESIGN §8.1a)

1. **Setup.** Breezehome, Reset, put a sword, 3 apples, 25 gold and a cast iron pot into the loft cupboard and 2 pots
   into the master, then *Use template*. **Expected:** one line *moved 29 items the home came with into their
   containers*; the sword stays (the cupboard takes weapons), the apples go to the dining cupboard, the gold and the
   pot to the kitchen sack (clutter), the master's pots stay. The layout has `"setupSorted": true`; Re-apply moves
   nothing (log at debug: `... sorted when it was set up (setupSorted)`).
2. **Make sell chest.** Put apples, a sword and gold into the kitchen sack, make it the sell chest. **Expected:** the
   gold, apples and sword leave; the pot stays (clutter). Put gold in by hand: the confirmation lists it under what
   stays and never in the count or total; **Sort all** takes it to the master.
3. **Deposit.** With gold not kept, Deposit: the gold goes to the master, never the sell chest.
4. **Whitepeak Tower** (a home set up before this): the Large Sack sell chest keeps its gold and garlic on load;
   **Sort all** moves them out, the player's clutter stays.
5. **Fail if** a display, mannequin, rack or bookshelf loses or gains anything, a master's items move at setup, an
   NPC-owned or quest item moves, or the sweep runs again on Re-apply.

Automated in plan 48 (`48_HomeStock.json`: *8.1a-setup*, *8.8-sellchest-made*, *8.8-gold-deposit*).

## 4. Robustness

| # | Steps | Expected |
|---|---|---|
| 4.1 | Corrupt the layout JSON by hand (delete a brace) and re-enter the home | Log: `Layout ... could not be parsed; leaving it untouched`. The hotkey opens the recovery card (*Setup file broken*, **Restore** the latest backup, **Reset setup**). The file is never overwritten. **Reset setup** moves it to a timestamped `.bak`. Same if `"containers"` is not an array or `"learned"` is not an object. |
| 4.2 | Change the load order (move a plugin up or down) and reload | Bindings still resolve, because FormRefs are local ids. |
| 4.3 | Disable a plugin a template binding refers to | Log: `Container <ref> unavailable: reference not found (plugin missing?)`. Items for it stay in the master. The JSON entry is kept. |
| 4.4 | Large inventory: `player.additem` about 200 different items, then Deposit | One HUD line. No hitch over about 0.5 s; if there is one, report it, because chunking across frames is a TODO. |
| 4.5 | Save and reload right after a learn (without closing the container) | `kSaveGame` flushes the layout. The learned entry is in the file. |
| 4.6 | Player-crafted potion (dynamic `FF` form), then Deposit/Retrieve | It moves like other potions but is never written to `learned`. |

## 5. Without Prisma UI

The SKSE Menu Framework panel (the old section 5), the UIExtensions lists and the message-box menus are retired
(2026-12-08); Prisma UI is the one menu interface.

| # | Steps | Expected |
|---|---|---|
| 5.1 | Disable Prisma UI in MO2, start the game, load a save | Log: an `[error]` line *Prisma UI is not installed (or its view could not be made): Dova Stash's menus need it...*; the Environment block reads *In-world menus: none (Prisma UI not installed)*. HUD when the game loads: *Dova Stash needs Prisma UI*. |
| 5.2 | In a set-up home, tap K at nothing and at a container | HUD *Dova Stash needs Prisma UI* each time; no card, no message box. |
| 5.3 | Same home: K+1 (Deposit), put an item into the master, look at a container with QuickLoot IE | Quick keys, sorting on arrival, QuickLoot's icons and tags and the world icons work as with Prisma UI. |
| 5.4 | Enable Prisma UI again, restart | No `[error]` line; K opens the cards (5.1's notice is gone). |

## 6. Borrowed-UI integration (M4b)

These features draw nothing of their own: what you see should look like the rest of your UI. Test with
your normal skin.

### 6.1 Startup log

| # | Steps | Expected |
|---|---|---|
| 6.1.1 | Start the game, read `DovaStash.log` | Lines for: QuickLoot IE (`API V21, item destinations + info bar + button bar` with QuickLoot IE 4.1+), `Activate prompt: ... hooked`, `Overlay: HUDMenu::AdvanceMovie hooked`, `Icons: SkyUI item icons '...', category icons '...'`, `Prisma UI: API v2 ready` and `UI: in-world menus are Prisma UI`. |
| 6.1.2 | Disable QuickLoot IE and I4 in MO2, start the game | The game starts and the log says each one is not installed. The hotkey opens the cards as before; the overlay uses SkyUI's default icons. |

### 6.3 Activate prompt

| # | Steps | Expected |
|---|---|---|
| 6.3.1 | Look at a container bound to Weapons and Armor (QuickLoot disabled) | The prompt reads e.g. *Chest (Weapons, Armor)*. The master reads *(Master)*. Unmanaged and ignored containers are unchanged. |
| 6.3.2 | Save, disable Dova Stash, load | Container names are vanilla again: nothing was written to the save. |

### 6.4 QuickLoot IE

| # | Steps | Expected |
|---|---|---|
| 6.4.1 | Look at a bound container | QuickLoot shows the container's category icons bottom-right (their names, without a prefix, when *Category icons* is off); the master shows the Dova Stash logo. The button bar shows **Stash** with your hotkey's glyph. |
| 6.4.2 | Scroll the list in the master | With *Show where each item goes* on, misplaced items read *Iron Sword  >  Weapon Rack* in the list. With it off, the info bar shows *> \<container\>* for the selected item. |
| 6.4.3 | Press K while QuickLoot is showing | Dova Stash's container card opens. |
| 6.4.4 | Bind a new category to the container you're looking at, close the list | QuickLoot's info bar updates. |

### 6.5 Floating icons

| # | Steps | Expected |
|---|---|---|
| 6.5.1 | Stand in a set-up home | An icon floats above each managed container in view, using the same icon art as your inventory (I4 icon packs and their colours included). Further icons are smaller and fainter. |
| 6.5.2 | Walk around a wall | Icons behind walls disappear (`bRequireLineOfSight = true`). |
| 6.5.3 | Open any menu, start a conversation, draw a weapon in combat | Icons hide; they come back afterwards. |
| 6.5.4 | Put a stack of swords in an unbound container | Within ~3 s its icon becomes a sword. |
| 6.5.5 | Load a save in a home, then another save elsewhere | No leftover icons, no crash. |
| 6.5.6 | In a home with a container whose icon has a colour (a filter whose items wear an I4-coloured icon, e.g. *Notes Only* with KIT's note) beside ones whose icons have their own colours (*Scrolls*, *Journals*: SkyUI's books category icon, orange with Colored Nordic Category Icons): walk so they come into and out of view, turn away and back, open and close the inventory, then look at each with QuickLoot | Each icon keeps its own colours the whole time (the orange book never turns a flat grey-beige); the coloured one stays its colour. `DovaStash.log` has `Overlay: ... shows '...' from ..., own colours` / `..., #RRGGBB` lines and no `drawn ..., not ...` warning (overlay) or `QuickLoot icons: ... drawn` warning. Not in AutoTest: its profile turns the overlay off and no step turns the camera. |

### 6.6 Live settings (Manage home → Settings, or K outside a home)

| # | Steps | Expected |
|---|---|---|
| 6.6.1 | Settings → Hotkey: click the keyboard hotkey, press L, close the menu, press L in a home | The Dova Stash card opens; K does nothing. No restart. `DovaStash.ini` now has `iHotkey = 38`, comments intact. Pressing L while binding opens nothing. |
| 6.6.1a | Bind the gamepad hotkey to LB, then turn it Off; start a binding and press Esc | LB shows "Gamepad LB" and `iGamepadHotkey = 274`; Off sets -1; Esc cancels the binding and nothing is bound. |
| 6.6.1b | Bind the keyboard hotkey to E | E is bound, with a warning that E is also Activate. Bind K again. |
| 6.6.2 | Turn "Icons over containers" off | Floating icons disappear at once; on again and they return. |
| 6.6.3 | Settings › World, under *Icons over containers*: change the icon size | Icons resize at once; the INI is saved. |
| 6.6.5 | Turn QuickLoot's "Info bar and button" / World's "Categories in the prompt" off | QuickLoot's info bar line and the "(Weapons)" prompt suffix disappear immediately. |
| 6.6.6 | Set log detail to Warnings, then back to Trace | The log goes quiet, then detailed again, without a restart. |
| 6.6.7 | Restart the game | Every change from above is still set. |
| 6.6.8 | With Oblivion Interaction Icons (profile *Dova Stash Testing*): look at an empty chest bound to Weapons + Armor, the master and the sell chest; then turn Settings › World › *Categories in the prompt* (a switch) off | OII's own icon above the name and its *Empty* line below are as OII draws them; the name line reads *Chest (Weapons, Armor)*, *Chest (Master)*, *Crate (Sell)*, with no glyph of Dova Stash's after the text. Off: the name line is the name alone, OII's lines unchanged. |

### 6.7 Feedback round 1 (icons, sort on arrival, rename, learning, QuickLoot, Skyrim Souls)

| # | Steps | Expected |
|---|---|---|
| 6.7.1 | Bind a container to Weapons, put spears, bows, then daggers in it | Its floating icon stays the Weapons category icon the whole time. The master shows the Dova Stash logo. |
| 6.7.2 | Open the master (Skyrim Souls: game keeps running), drop three items in, keep the menu open | ~0.4 s after the last item, they leave the master for their containers; the open menu updates; one notification. |
| 6.7.3 | Hotkey at a container -> the pencil after its name (or F2) -> type "Potions", Enter | The activate prompt, the card's title, QuickLoot's title and the manager's rail all say "Potions". Rename the master "master" then "Master" (case only): every surface says "Master"; save, reload, then load a save from before the rename: still "Master" (the name is in `Layouts/<cell>.json`'s `names`, not in the save). Rename to an empty name: the original name comes back. |
| 6.7.4 | Put an Iron Sword by hand into a managed container that is not for weapons | Notification "Iron Sword now goes to <container>. K: undo". After the 5 s undo window, its card's Learned list -> Forget on Iron Sword removes it. |
| 6.7.5 | QuickLoot on a container holding items that belong elsewhere | Those items read "Iron Sword  >  Weapon Rack" in QuickLoot's list; items that belong there are unchanged. |
| 6.7.7 | QuickLoot on the master, then on a container bound to Weapons, Armor and Alchemy | The master shows the Dova Stash logo bottom-right (no text). The bound container shows three category icons (your SkyUI/I4 art) bottom-right in binding order, no text, clear of the weight readout; with more than 5 categories the rest show as "+N". The button reads "Stash". |
| 6.7.8 | Settings -> Keep on player & restock (every home) -> Always keep -> Potions | Settings.json is written; Deposit now keeps potions in every home. Manage home -> Home -> Keep on player & restock shows them as every home's rules. |


## 7. What to send back

- `DovaStash.log` from the session, at `iLogLevel = 1`.
- The layout file(s) from `Documents/My Games/Skyrim Special Edition/SKSE/DovaStash/Layouts/` (for a restore
  problem, also the home's `.bak` files there).
- Each failed step: the table row number, what you saw, and what was in the inventory or container before and after.

## 8. Dova Stash Editor (no game needed)

The editor's one-workspace window (docs/EDITOR.md §2, docs/EDITOR-UX.md). Build it with the `editor` preset
(docs/BUILDING.md), add it to MO2 (EDITOR.md §9) and run it from there; for repeatable runs use a state file of its
own: `$env:DOVASTASH_EDITOR_STATE = "$env:TEMP\ds-test-state.json"`. Every row also works from a terminal with
`--mo2 "<instance>" --gui` and the flags shown; add `--screenshot out.png` to save the window once it has loaded
(a `--screenshot` run keeps its state in memory unless `--state <file>` or `DOVASTASH_EDITOR_STATE` is given). In a
shell, type `DovaStashEditor` (the `DovaStashEditor.com` next to the exe): it waits for the editor and passes on its
output and exit code.

Unit tests, no window: `cmake --build --preset editor-release`, then `ctest --preset editor` (or `cmake --workflow
--preset editor` for configure, build and test). DovaStashEditorTests: the BSA, Assets and DDS readers, hand-built
NIF meshes (a textured BSTriShape, collision-only, a black card, alpha 0), and `state.json` saved with no `--state`
and read back (author, instance, home stage, no `.tmp` left). Golden test: `python -I editor/tests/editor_golden.py
--data <Skyrim Data>` (or set `DOVASTASH_SKYRIM_DATA`) compares the editor's `--cell` with `esm_dump.py cell` on
every shipped template's cell; a cell whose plugin is not in `--data` prints
`skip <cell>: <plugin> not in --data` and is not counted. Exit 0 when every checked cell agrees, 1 on any
difference.

| # | Steps | Expected |
|---|---|---|
| 8.1 | Start with no arguments (no state file) | Start panel in the middle: the setup in one line, "N player homes, M with templates", three cards. The rail on the left lists the homes by mod; *Game Data folder* holds the base game and DLC homes; *Rescan* and the scan summary at its bottom. Status row: `N homes`, `Ctrl+K commands`. |
| 8.2 | Rail search: `92177`, then `Whitepeak`, then `Eli_Druid Home.esp` | Each finds Whitepeak Tower or Aldamar under its mod (Nexus id muted). The filter (funnel) with *Only homes without a template* on shows the count of filters on and hides homes that have one. |
| 8.3 | Click *Whitepeak Tower* (or `--home "Whitepeak Tower"`) | The tower in 3D from above; `archives` / `meshes` / `textures n/m` progress in the status row, not over the view. Title row: the home's name, chip *shipped* / *yours* / *no template*. Drawer tabs with counts. |
| 8.4 | Press 2, then 1 (or `--tab plan`) | Plan, then 3D; the selection is the same in both. The floating toolbar stays: *Layers*, *Colours*, *Camera*, and in 3D *Pick anything*. |
| 8.5 | Click a chest; Ctrl+click two more; drag a box | Selection panel: its mesh picture, name and kind, *Role* (a radio list), *Record details* folded. With three: the bulk editor. A box selects the containers and displays inside. Esc closes an open popover first, then clears. |
| 8.6 | A chest's *Role*: *Sorted*, *Add a category*, type `pot`, Enter; type a label; *Master*, then *Sorted* again; Ctrl+Z until nothing is left to undo | Enter adds *Potions* (the first match), not the typed text. The title chip reads *draft*, a dot follows the name (title row, status row). Back on *Sorted* the label and *Potions* are still there. Ctrl+Z / Ctrl+Y undo and redo each step; undone back to the opened template, the dot goes and *Save* reads as before. |
| 8.7 | A respawning container's *Role*; a rack's *Role*: *Not used*, then *Filled* | Only *Off-limits* and *Not listed* can be picked on the respawning one, the others greyed with *It respawns...* on hover. The rack keeps its categories through *Not used* and back; the Displays table's *Filled with* follows (*not used*, then the categories or *best fit*). |
| 8.8 | L; untick *Structure*; *Height cut* > *Only between* | The Layers popover; walls go; one floor left. |
| 8.9 | The drawer (open on a first run; Ctrl+2 folds and opens it, or `--tab containers`), then *Doors*, double-click the exterior row, *Back* | The drawer opens on Containers; Doors lists the places behind the doors by their names (a joined area by its label first, *Grounds: Skyrim (-3, -18)*; a click selects the door); the exterior opens with its terrain, the template comes along; *Back* (title row) returns. |
| 8.10 | Drawer *Where items go* (or `--tab preview`), V, click a chest | The table per container; containers coloured by fill in the view above; the Selection panel lists the chest's items (*Where its items go*). R runs it again. |
| 8.11 | *Draft* panel of a home without a template (or `--home Aldamar --inspector draft`) | Accept all / Reject the weak ones / Draft again; the master with its reason; chips per container (green, yellow, orange). A click on a chip adds or removes the category in the Selection panel and the preview at once; Ctrl+Z takes it back. |
| 8.12 | Ctrl+D (or `--drafts`) | Progress `Drafting all homes n/m` in the status row; then a *draft* chip on each home and the *Save N drafts...* banner over the rail. The start panel's *In progress* does not gain every home. |
| 8.13 | Edit a draft, open another home in the rail, come back | The first home keeps its changes and the dot on its row; closing the window asks first (*Quit without saving* / *Keep editing*). A template opened from a file (*Open template file...*) asks when another home opens: *Save and open* (greyed, with the reason, while the checks find errors or no author is set), *Drop the changes*, *Keep editing*. |
| 8.14 | Click `0 errors · 0 warnings` in the status row (or `--inspector checks`) | Checks panel: the problems (a click selects the object), then *Still to do* (no master, containers without a role). |
| 8.15 | *Template* panel (or `--inspector template`): *Add keep rules*, add `alchemy.potions` to *Always keep*, a quota; Save (Ctrl+S) | ≡ › *Copy JSON*: the clipboard's JSON has `keep` with them. The file lands in `mods\Dova Stash Templates\SKSE\Plugins\DovaStash\Templates\<Home>\<Author>.json`; the panel's *This home's templates* list shows it as *yours* and marks it open next to any shipped one (click another row to open that file instead); saving again asks first, keeps a `.bak`, raises the version. Save is greyed out while the checks find an error. |
| 8.16 | Ctrl+K (or `--palette`): type `layers off`, Enter; Ctrl+K, a container's name | Only containers and displays shown; the container is selected and framed. Esc closes the palette. |
| 8.17 | `⚙` (or `--popover setup`): change the profile | The rail scans the other profile's load order. |
| 8.18 | Ctrl+1, Ctrl+3, drag the drawer taller; restart | The rail and inspector fold to strips; after the restart the layout and the view are as you left them. |
| 8.19 | `--window 1280x720` | Still usable: the title row shortens the home's name ("..."), the rail ends its summaries in "...". |
| 8.20 | Ctrl+= twice, Ctrl+-, drag `⚙` › *UI size* to 180 %, then its *Auto* link; restart | Every text and control grows 10 % a step, nothing clips; the slider follows and applies when released; Auto reads 125 % on a 1440p monitor at 100 % Windows scaling; the size survives the restart. |
| 8.21 | `⚙` › *Theme*: pick *Windows10 Dark*, *Light*, then *Dova Stash*; Ctrl+K `theme carbon`; *Export...*; change `accent` in the file it shows, open the list again and pick the theme under *Yours*; restart. Then `--theme "Tablet Light"` | Each pick recolours the window before the next frame (fonts and layout unchanged); text, chips, the Save button, the selected rail row, the status row, popovers and the drawer's tables stay readable; the 3D view and the plan stay dark with their data colours. *Export...* writes `%LOCALAPPDATA%\DovaStashEditor\Themes\My Carbon.json` and selects it in Explorer; a second *Export...* does not overwrite it. The edited theme applies when picked; the pick survives the restart; `--theme` lasts one run (the file keeps the remembered theme). |
| 8.22 | `--tab preview`, select a chest; double-click *Where items go*, then *Containers*; double-click a row; click the open tab once; double-click *Displays* on the folded drawer; double-click the drawer's, the rail's and the inspector's chevrons (each twice: fold, unfold) | Double-clicking a tab leaves the drawer open on that tab; a row is selected and framed in 3D; a single click on the open tab folds the drawer about a third of a second later; the folded drawer opens on *Displays*. No double click selects or deselects anything other than the row: the selection stays through the chevrons, whose first click folds or unfolds. Ctrl+2 still folds and opens the drawer at once. |
| 8.23 | Drawer *Containers* (or `--tab containers --sort containers:role --filter chest --quick Off-limits`): click *Kind*, Shift+click *Height (m)*, click *Role* until its arrow goes; type `sack` in *Filter rows*, Esc; the *Kind* header's funnel: Barrel; the *Role* funnel: *Off-limits*; the *Notes* funnel: *Respawning*; Ctrl+click two rows, double-click one; the same on *Displays*, *Doors*, *Where items go* | Rows sort by kind, then height; the third click brings the table's order back; *off-limits* / *not listed* / *no categories* sort after the categories, the master first. The box and chips hide rows ("N of M" beside them; Esc clears the box); selection, Ctrl+click and double-click (frame; on Doors: open the cell) work on the shown rows. Switching tabs and homes keeps each table's sort and filter until the editor closes. |
| 8.24 | A big home on the plan (`--home "Lakeview Manor" --tab plan --popover layers`, also Heljarchen Hall, Whitepeak Tower): L, tick *Effects*, then *Other*; untick *Structure*, *Furniture*, *People*, *Disabled* one by one; hover and click where a hidden footprint was; Home. Then press 1 and untick *Effects* (or `--layers effects,other`, `--layers -structure`) | The plan opens with *Effects* and *Other* off: no large faint boxes of fog, mist, light beams, Hearthfire's crafting triggers or `defaultBlankTrigger`. *Effects* adds faint blue outlines (dust beams, lights), *Other* grey ones (triggers, markers, room bounds); each untick removes its footprints at once, and nothing hidden shows a tooltip or gets selected (a chest under a trigger is picked first). Before you pan or zoom, each change re-fits the plan to what is shown, never to a fog bank or a trigger. In 3D the *Effects* tick is the 3D view's own (on): unticking it hides the glows and the dust beams; the plan's stays as it was. |
| 8.26 | Vlindrel Hall, select the *Weapon Plaque* (`--home Vlindrel --select "Skyrim.esm|0x00102D37" --popover categories`), *Role* *Filled*, open *Add a category*; then add `soulgems.*` by typing it + Enter | The picker lists only *weapons.\** and the weapon categories (crossbows included: the editor can't see the crossbow spot); no armor, soul gems, potions. The typed pattern shows as a warning chip (hover: *Soul gems can't go on a weapon rack*) and Checks has `display Skyrim.esm\|0x00102D37 (Weapon Plaque): Soul gems can't go on a weapon rack; nothing goes on it`, which selects the plaque. A mannequin offers armor but no shields, a bookshelf books only. |
| 8.25 | `--draft-all --save-to <scratch> --author Tester` twice, with a hand-made `Templates/<Home>/Tester.json` (no `autoDraft`) for one home and another author's file for a second home already in `<scratch>`; then save one auto-draft as a person (`--cell <its cell> --draft --save-to <scratch>`, or open it in the window and Ctrl+S) and run it once more; in the window, `--drafts --popover savedrafts` | The new files start with `"autoDraft": true`; both hand-made files are unchanged (same hash, no `.bak`) and each has a *not saved: ... is a template someone made* line; two homes of the same name: the second says *another home's auto-draft*; the second run says *refreshed the earlier auto-draft* (`.bak`, version raised); the person's save has no mark and the last run leaves it alone. The dialog counts new and refreshed files and lists the homes left alone; a home whose only template is an auto-draft shows the *auto-draft* chip. |
| 8.27 | `--home "Whitepeak Tower" --text-size 150 --screenshot out.png` | The window's text and controls at 150 % for that run only (the remembered *UI size* is unchanged), nothing clipped in the screenshot. |
| 8.28 | A home with missing wall or clutter meshes: look at the status row, click *N missing*, then right-click it | Missing-mesh boxes are off at first (`--layers missing` turns them on for one run); the click shows them as see-through boxes that clicks pass through; the right-click copies the list. |
| 8.29 | Select a chest, open *Layers*, Esc, Esc | The first Esc closes the popover and keeps the selection (a white frame); the second clears it. |
| 8.30 | Draft panel: *Draft again* with nothing changed; Template panel: *Take this area out of the home* on a joined cell | The draft is made again, no crash. The area asks first (*Take X out of the home?*, the counts, *Ctrl+Z brings them back*) and takes its entries with it: Checks gains no errors. |
| 8.31 | Ctrl+K, Enter at once; then type `accept`; Containers: *Notes* funnel › *Respawning*; *Filter rows* `zzzq` | No row is chosen until you type or press Down, so Enter runs nothing; *Accept all* is offered with a home open. The filter lists the containers with the respawn flag. The table says *No row matches* with the filters and a *Clear the filters* link. |
| 8.32 | Ctrl+= with a home open, and the *UI size* slider | Every text is one size after each step: rail names with their summaries, Setup's buttons unwrapped. |
| 8.33 | *Where items go* in Lakeview Manor, typical haul; click the *N containers receive nothing* link | Rows read *nothing: its items go to Storage room chest first* (the container that took them); the Selection panel of such a row says *Its items go to <name> first*, and the name selects that container. One whose items only went on displays reads *nothing: its items go on the displays first*. *nothing of the sample is in its categories* appears only when the sample has none. |
| 8.34 | *Colours* > *By category*, hover a legend row (plan and 3D) | Every other category's containers dim; the hovered category stays bright. Moving off the legend restores them. |
| 8.35 | Displays tab, select a weapon plaque, press F in 3D; Home in an exterior (Lakeview's Grounds) | The camera frames the plaque from the room side, never a huge rotated box or no move at all. The exterior overview frames the containers, not the whole cell. |
| 8.36 | Accept a Draft chip, then reject it; or change a role and Ctrl+Z | Back at what was opened, the unsaved dot goes and Save is no longer filled; *Use the draft* does not ask about changes. |
| 8.37 | Whitepeak Tower: Displays, *Kind* funnel > Plaque; open Lakeview Manor | The filter that names a kind this home lacks still shows in the funnel, ticked, so it can be cleared. |
| 8.38 | `--window 1280x720`, and `--window 1366x768 --text-size 150`: drag the drawer's top edge | The drawer grows and shrinks in both windows. |
| 8.39 | Rail: search `jehanna`; then `--window 1366x768 --text-size 150`, search `highreach` | Rows of one name each end in what tells them apart (`…House3`, `…House4`), never a lone digit, at both sizes. |
| 8.40 | Rail: right-click a group, *All cells...*, funnel: *Exteriors* on | No two rows read alike: unnamed cells carry their place name, and plugin or form id when names tie; the separator is `·`. |
| 8.41 | Rail search: type a home's name, Enter (no Up/Down first) | The first hit opens. |
| 8.42 | Ctrl+K, `roof`, Enter; again | *Hide the roof* runs and the row then reads *Show the roof*. `people`, `effects`, `furniture` find their layers. |
| 8.43 | Setup: drag *UI size* to 165 %, then Ctrl+0 | The Containers and Displays tables' Kind column shows its words whole again. |
| 8.44 | A multi-area home (Lakeview Manor): Doors tab, double-click the cellar; Template panel; *Where items go* | *Master: Chest, in another area*; the master's row reads *Chest master*, not a form ref. |
| 8.45 | Select the master, then Ctrl+click a wall with *Pick anything* on | The bulk Role control shows no segment on and *Master: stays as it is*. |
| 8.46 | With `DOVASTASH_EDITOR_TEMPLATES` set to an empty folder: open Breezehome (shipped), *Save a copy*, Template panel | The file lands in that folder, not in the instance. *This home's templates* lists two rows and marks only the copy; the title's button reads *Save*. Click the shipped row: only it is marked. |
| 8.47 | Open a home with no template, Ctrl+S, type a name, Enter | Enter saves (no click needed); the status row reads *Saved version 1.0.0*; title and rail say *yours*. Change a role: still *yours*, with the unsaved dot. |
| 8.48 | Ctrl+S on a saved template | The dialog keeps its width; the path wraps. |
| 8.49 | Start panel after saving two homes of one name (Breezehome and a mod's) | Each row shows its plugin after the name; *Saved to* reads `Dova Stash Templates · <file>`, never a drive letter. |
| 8.50 | *Draft all homes*, *Save all...*, *Save them*; then F5, *Draft all homes*, *Save all...* | First: `N new files`, the banner goes after the save, the status row counts them. Second: *Nothing new to save: N auto-drafts are already in* the folder, *Close*; no `.bak` files appear. |
| 8.51 | Open an auto-draft home, Ctrl+S, *Save* | The dialog says *It is an auto-draft (Draft all homes): saved, it is yours*; title and rail turn to *yours*. |
| 8.52 | In a saved template's file add `{"label": "x"}` to `containers`; open the home; *Checks* | A warning names `containers[n]: missing "ref"` and says the game skips the entry; Save still works and writes the entry back. |

## 9. Automated in-game tests

Most of sections 1-4 runs unattended: `tools/autotest/run.ps1` starts Skyrim in its own MO2 profile, a test
harness inside `DovaStash.dll` plays the steps (no input needed) and checks the result, and the game quits by
itself. A run of every plan takes about 40 minutes (about a minute per plan), a few minutes per plan with `-Only`. Nothing is saved, and the player's profiles and saves are not touched. The player's setups in overwrite are set aside during a run and put back by the runner, by its watchdog (`run.ps1 -Finish` in a hidden process outside the shell's process tree) if the runner is killed, or by `pwsh -File tools\autotest\run.ps1 -Finish [-WaitMinutes n]` by hand.

### 9.1 Setup (once)

```powershell
pwsh -File tests\ingame\install.ps1 -Profile      # MO2 profile "Dova Stash AutoTest" + mod "Dova Stash AutoTest"
```

The profile (`profiles\Dova Stash AutoTest`) has the base game, the DLCs and Creation Club as installed, the
Unofficial Patches (USSEP, USCCCP), SKSE, Address Library, Prisma UI (the menus), QuickLoot IE (with
SkyUI, which its loot menu needs: without it QuickLoot IE stops the game at the main menu with a dialog; the mod
folder `SkyUI`, else `SkyUI 6`), KID,
Dova Stash and *Dova Stash AutoTest*, plus the home mods listed in `tests/ingame/profile/extra-mods.txt` (one
`<MO2 mod folder>|<plugin.esp>` per line: the mod-added homes the plans in `4N_*`/`5N_*` test; `-ExtraMods <file>` names
another list, e.g. `extra-mods-wynter.txt` for Wynter's Breezehome Redux, which rebuilds Breezehome and so gets a profile
of its own); nothing else. `-TopMods <file>` (same format) enables another list *above* the base mods, just below the
two Dova Stash mods, so its files win over SkyUI and QuickLoot IE; its plugins load after the base
plugins and before the home mods'. `tests/ingame/profile/top-mods-ui.txt` is the owner's UI stack (the Nordic UI
skins and their UIExtensions (its listmenu skin, which the Prisma page samples for colours), QuickLoot IE and ultrawide patches, I4, I5, DIII, the icon packs, OCF and its KID
patches; the file says what is left out and why) and makes the profile *Dova Stash AutoTest - ui*:

```powershell
pwsh -File tests\ingame\install.ps1 -Profile -ProfileName "Dova Stash AutoTest - ui" -TopMods tests\ingame\profile\top-mods-ui.txt
pwsh -File tools\autotest\run.ps1 -ProfileName "Dova Stash AutoTest - ui" -AllowNotRun   # the Wynter plans have no ui profile
```

It checks that the suite behaves the same under those mods (OCF's keywords, the skins' menu files, the icon source);
how the menus *look* there stays a manual pass (§6), and the run is 1280x720 while the skins are the 21:9 builds.
Profile-local INIs (`tests/ingame/profile`): windowed 1280x720,
low settings, no intro (`sIntroSequence=`), runs without focus (`bAlwaysActive=1`), no gamepad, no autosaves, sound
off, Papyrus logging on (`bEnableLogging`, `bEnableTrace`). Crash Logger SSE AE VR (PDB support) is enabled
when installed (`install.ps1` warns when it is missing): a crash then leaves a `crash-*.log` the runner copies
into the run folder. The *Dova Stash AutoTest* mod holds the plans
(`SKSE/Plugins/DovaStash/AutoTest/*.json`) and a `DovaStash.ini` of its own (`iLogLevel = 0`,
`bAutoEnableTemplates = false`), so a run never changes the player's INI. Run `install.ps1` again
(with `-Profile`) after changing the plans or the profile files; `run.ps1` re-installs the plans by itself.

### 9.2 Running

```powershell
pwsh -File tools\autotest\run.ps1                    # the Dova Stash mod's DLL
pwsh -File tools\autotest\run.ps1 -Build             # build first (deploys as configured, docs/BUILDING.md)
pwsh -File tools\autotest\run.ps1 -Dll build\plugin\src\plugin\Release\DovaStash.dll   # a DLL of your own
pwsh -File tools\autotest\run.ps1 -Only '^(2|3)\d_'      # only the plans whose file name matches
pwsh -File tools\autotest\run.ps1 -WaitMinutes 30          # wait for a game to end (leftovers are set aside)
pwsh -File tools\autotest\run.ps1 -NoQuarantine             # refuse to start while leftovers are in overwrite
pwsh -File tools\autotest\run.ps1 -Finish -WaitMinutes 30   # clean up after a runner that was killed; starts no run
pwsh -File tools\autotest\run.ps1 -ListAll                  # the summary lists every test, passed ones too
pwsh -File tools\autotest\run.ps1 -StallMinutes 15          # a hung game is ended after 15 min without a write (default 10)
```

`Get-Help tools\autotest\run.ps1 -Parameter *` documents each parameter.

`-Only <regex>` installs only the matching plans (and `_run.json`), so a run of many homes can be split to stay under
the run timeout (`_run.json` `timeoutMinutes`, `-TimeoutMinutes`). `-Mo2` defaults to `$env:DOVASTASH_MO2`, else the
developer's instance. The runner and `install.ps1` need pwsh 7 (`#Requires -Version 7`).

The game needs the desktop session. From session 0 (a service, an agent shell), or a shell that is not
UserInteractive, `run.ps1` hands the run to the logged-on user's desktop session: a one-shot scheduled task
*DovaStash AutoTest &lt;yyyyMMdd-HHmmss&gt;* (Interactive logon, Limited, hidden) with the same arguments plus
`-NoHandoff`. The task starts the runner through WMI `Win32_Process.Create`, which escapes the task's job object
(inside it MO2 cannot start `skse64_loader`: ERROR_ACCESS_DENIED). Its output streams back to this shell, which exits
with its code; the files are in `%TEMP%\DovaStashAutoTest\handoff-<stamp>\` (`output.txt`, `exitcode.txt`; only the
newest 5 handoff folders are kept, older ones are removed when a handoff starts). The wait
is bounded by the watchdog limit + `-WaitMinutes` + 30 min (past it the task is stopped, exit 1). Exit 2 only when
nobody is logged on to the desktop, the task cannot be made, or `-NoHandoff` is passed (*run.ps1 needs the desktop
session (this shell is in session N): start it from a terminal on the desktop, or without -NoHandoff*). A leftover
Steam, or Steam only in another session, is refused (exit 2) before the run changes anything: no run folder, no
`summary.txt`, no quarantine of overwrite files, no profile save, no watchdog. After a run it force-ends the MO2 it started if that MO2
is still up 5 minutes later, and any Steam whose parent is the game it started; `-Finish` does the same. Every run
that made its folder writes `summary.txt`, a stopped one with the reason (exit 3: *NOT started: Skyrim did not start
within 3 minutes, attempt N*; exit 4: no results file). Logs not written since the run started are not copied;
`summary.txt` names them instead (*DovaStash.log not written by this run (last write ...)*).

One run at a time on the machine: `run.ps1` holds `%TEMP%\DovaStashAutoTest\.lock` and counts a running
`SkyrimSE.exe`, or an AutoTest MO2 a live run owns, as busy (exit 2; `-WaitMinutes <n>` checks every 60 s instead). An
AutoTest MO2 (`--multiple -p "Dova Stash AutoTest"`) with no `running.json` or a dead runner, or a `steam://run/489830`
Steam whose game is gone, was left by an earlier run: the runner ends it, or stops (exit 2) with the `Stop-Process`
command. A stopped run with no results still gets `summary.txt` with the reason. Files an earlier run left in MO2's `overwrite\SKSE\Plugins\DovaStash` are moved into that run's
`written\` folder (or `<run>\earlier\` when the run is unknown), listed, and never put back. The runner knows them
by the run's game window (the run folders' `results.json` and `%TEMP%\DovaStashAutoTest\runs.json`, which every
run appends to) or by AutoTest markers (`Templates\User\AutoTest*`, a layout named *... (AutoTest)*). The
player's own `Layouts\*` and `Backups\*` files go to `<run>\preexisting` for the run and come back afterwards;
`-NoQuarantine` refuses to start instead (exit 2, one-line list; `-Quarantine` is still accepted, the default).
`-Build` builds with the `plugin-release` preset (configuring `build/plugin` with the `plugin` preset when it has no
`CMakeCache.txt`), prints where that build deploys, and stops if `VCPKG_ROOT` is unset and `E:\vcpkg` is missing.
The player's MO2 profile is remembered in `%TEMP%\DovaStashAutoTest\player-profile.txt` and put back after the run's
MO2 exits (it waits up to 5 min). When `ModOrganizer.ini` already names the AutoTest profile and no run saved the
player's, it puts back `-PlayerProfile <name>`, else "Dova Stash Testing" if it exists, else the profile whose
`modlist.txt` changed last, and says *(guessed; -PlayerProfile sets it)*. `player-profile.txt` marks a guessed
profile with a second line `guessed`, and every restore says *(guessed; -PlayerProfile sets it)* until a run sees
another `selected_profile` or gets `-PlayerProfile`. Plans left out because the profile lacks a plugin they need (the
Wynter plans 60/61) run right after the main run in `<ProfileName> - <suffix>` (`Dova Stash AutoTest - wynter` for
`extra-mods-wynter.txt`) when that profile exists; a failure there fails the run too. Make it once with
`pwsh -File tests\ingame\install.ps1 -Profile -ProfileName "Dova Stash AutoTest - wynter" -ExtraMods tests\ingame\profile\extra-mods-wynter.txt`.
Without it the summary lists them as `[blocked]` with that command, and they fail the run (exit 1) unless
`-AllowNotRun` is passed. A missing MO2 instance, a missing profile or no `DovaStash.dll` is
exit 2 with what to do (`install.ps1` stops on a missing instance too). It starts Steam
first when it is not running (the game needs it; MO2 would otherwise ask) and polls for it for up to 2 minutes.
It prints `<n> plan(s): about <n> min; timeout <t> min`, then launches
`ModOrganizer.exe --multiple -p "Dova Stash AutoTest" "moshortcut://:Launch Game"` (a second MO2 process: an MO2
window that is open stays as it is; the runner puts `selected_profile` in `ModOrganizer.ini` back afterwards),
waits for the results, ends only the game it started on a timeout (default: the installed `_run.json`
`timeoutMinutes` plus 10), a stall (no write to `results.json` or `DovaStash.log` for `-StallMinutes`, default 10, or
not responding for 2 min) or a dialog nobody can
answer (its text goes to `dialog.txt`). A stopped run's summary header reads *NOT finished: stalled &lt;n&gt; min after
&lt;test id&gt; (game not responding)* or *NOT finished: timeout &lt;t&gt; min*, and the reason is saved to `<run>\stopped.txt`.
A game that exits by itself mid-run gets the reason *the game exited by itself after &lt;test id&gt; (exit code N;
crash log: &lt;name&gt;|none; Windows event: &lt;faulting module&gt;|none[; dump: SkyrimSE.exe.&lt;pid&gt;.dmp])*, in
`stopped.txt` and `summary.txt`. Then, once per run, the plans with no result yet run again in a run of their own
(a new folder, `-Only` those plans, `-NoResume`), and the combined `all:` line adds its counts; `-NoResume` turns
that second run off. A header of a run that did not finish ends *(results last said: &lt;state&gt;)*. It starts the game again (up to three times) if it ended before the tests
began (MO2 sometimes drops its virtual file system when `skse64_loader` exits before the game is up). `-Focus` brings
the game window to the front once (not needed so far). Everything goes to `build/autotest/<date-time>/`: `results.json`, `DovaStash.log`, `Papyrus.0.log`, the
run's player data (`PlayerData/`: layouts, exported templates, their history; `Legacy/`: the old Data folder the
migration steps read) and, under `written/`, the files the run created in MO2's `overwrite` folder (moved out, so
other profiles never see them). It prints only the tests that did not pass (fail,
xfail, xpass, skip, manual, with their notes and failed checks), the blocked plans and the counts; `-ListAll` prints
every test. The full summary, every test included, is in `<run folder>\summary.txt`; its first line is `Plans: all`
or `Plans: -Only '<regex>'`. When plans ran in an extra
profile, the last line sums both runs: `all: pass N, fail N, xpass N, blocked N, skip N, manual N; exit <code>`. Read
`summary.txt` or that last line, not the child run's tail. It exits 1 when a test failed, a test passed that expected
to fail (xpass), a plan was blocked or the run did not finish; xfail alone does not fail the run. It keeps the newest
20 run folders under `build\autotest`, every run younger than 48 h and the newest full run (`Plans: all`); an older
one is deleted unless its `preexisting\` still holds files.

Collecting and restoring the profile run in a `finally` block, so Ctrl+C or an error still does them. A run killed
outright leaves `%TEMP%\DovaStashAutoTest\running.json`. Every run starts a watchdog (`run.ps1 -Finish` in a hidden
process outside the shell's process tree) that, once the runner is gone, waits for the game the run started, ends it
at the run's deadline or on the same stall rule (not only at `-WaitMinutes`), and puts the player's setups and profile
back. A run finished by the watchdog or by the next run gets `summary.txt` and the counts line too. `run.ps1 -Finish [-WaitMinutes n]` does the
same by hand: it starts no run, ends only the game the stopped run started, and exits 0 when nothing is left to
finish, 2 while that run's runner is still at work. Failing both, the next run finishes the collect first (`written\`,
quarantined files, `selected_profile`). A saved `selected_profile` equal to the AutoTest profile is never put back
(a warning says so).

### 9.3 How it works

`src/plugin/AutoTest/` (AutoTest.h has the design). Inert in normal play: without a plan in
`Data/SKSE/Plugins/DovaStash/AutoTest/` it does one directory check at startup and nothing else. With plans:

- **Isolation.** The player data folder (§3.6a) is `SKSE/DovaStash/AutoTest/PlayerData` and the legacy Data
  folder `SKSE/DovaStash/AutoTest/Legacy` (`Store::RedirectPlayerData`; the runner clears `AutoTest/` before a
  run), so a run never reads or writes the player's setups, templates, filters, saved outfits, `Settings.json`,
  `Migration.json` or the copy of `DovaStash.ini`, and starts with none. Within a run they carry from plan to plan
  (only `Templates/User/AutoTest *.json` is cleared at each plan's start); the run folder gets a copy (`PlayerData/`,
  `Legacy/`). `DovaStash.ini` itself is the AutoTest mod's (MO2 virtualises it; `install.ps1` puts it back each run):
  the plugin reads it before the redirect, so the AutoTest mod must ship it (a missing INI would be restored from
  the player's own copy in Documents).
- **Start.** At the main menu it waits a few seconds, then `coc <home>` (the console command, through `RE::Script`)
  starts a game in the plan's home. Plans run one after the other in file-name order.
- **Drive.** Steps call the Controller as the menus do (Make master, Use template, Deposit, Sort all, Retrieve,
  Restock, Sell now's confirmed sale, Buy back, Use this rack, Save as template, Add/Rename/Remove area...), and the
  game as a player would: `player.additem`-like adds (tempered, renamed and stolen copies are placed in the world
  and picked up, so the game builds those stacks), equipping, opening a container's menu and putting items in by
  hand (Learn), the hotkey and choosing an entry of its menu (`choose`), a mannequin's armor set (`chooseArmorSet`), walking through a load door, sitting at a
  crafting station (`sit` waits for both 3Ds and positions the standing player beside the station. Moving directly
  onto furniture could seat them without an event or close an opening menu. The step activates from standing,
  retries through the console only after the player has stood up, and requires two uninterrupted seconds of
  the correct station's menu. With `skipIfClosed`, a station the plan's own `enable` turned on that never opens
  a menu after activation is skipped with its reason, plans 21-23. Closing the crafting menu confirms the exact
  English exit prompts *Quit alchemy?*, *Quit enchanting?* or *Quit smithing?* only during that step, then waits
  until the player is back on their feet) and
  consuming a material as that menu does (`PlayerCharacter::RemoveItem`, where the craft-from-storage hook sits).
- **Wait.** Steps run in SKSE tasks every 100 ms; a step that needs the game (a cell to load, a menu to open, a
  display to fill) waits for it; after a move the next step waits half a second, so the container-changed events
  are handled first, as between two things a player does.
- **Assert.** Checks read inventories (counts per item, also only tempered / renamed / stolen / worn copies),
  gold, the layout file (JSON pointer), exported templates and backups, the log since the test began (the HUD
  lines are in it as `Notify: ...`), `[error]` lines, the crafting session, the item count a crafting menu sees,
  open menus, the Prisma card and question (`prismaCard`, `prismaQuestion`), the
  panel model's view of a template or an item (`panel`); "no item lost or gained" compares the player, every container of
  the cell, its mannequins and the weapons and shields within a rack trigger's bounds (what racks hold) with a
  snapshot. Other loose items in the world are left out (NPCs take or eat them).
- **Message boxes nobody answers.** A box the game or another mod shows by itself blocks every other menu (no
  container or crafting menu opens behind it). `_run.json` lists the ones to answer (`messageBoxes`: text to look
  for, button), including the SkyUI build's *MCM-Unlocked.dll* warning, the Survival Mode question (No) and the
  bookshelf's *Books put here will be placed on the shelf* notice. Every box is
  logged (`AutoTest: a message box is up: ...`); Dova Stash's own (the category question) are answered by the
  plan (`answerMessageBox`, as a click).
- **Threads.** SKSE tasks run on several worker threads; the crafting menu counts and consumes materials on
  another one (the log names them: `AutoTest: Crafting Menu opened (event on thread ...)`). The crafting steps
  (`hookedCount`, `consume`, `craft`) run in UI tasks, as the menu does. `hookedCount` is the player's count plus
  what the count hook adds on that thread (`hooks::crafting::Added`; the hooked engine function itself is not
  called by the harness); `craft` is the real menu path: it picks a recipe in the open recipe menu and calls the
  menu's own `ChooseItem` and `CraftButtonPress` callbacks (what its Scaleform calls when the player picks and
  crafts), so the menu checks its hooked
  counts, consumes through `PlayerCharacter::RemoveItem` and adds the result.
- **Left-open menus.** A test that ends with a message box still open (a template offer, a category question) fails with *left a message box open*: such a box blocks every container and
  crafting menu of the tests and plans that follow, and `closeMenu` cannot close one (answer it with
  `answerMessageBox`, or avoid the hotkey when a check on the log or the layout file does). After failing that test
  the harness closes the box with its last button (*Cancel* / *No*), so the tests and plans after it do not fail too
  (run 20261028-044838 lost 33 tests to one box). `store`/`take` wait out the
  short grace after Dova Stash's own moves (`ItemMover::IsSuppressing`), during which container events are ignored:
  the harness is faster than a player there. `snapshot`/`conserved` count the home's containers in its other cells
  too (DESIGN §6.7), not only the player's cell; containers that leave the layout (a removed area) leave the comparison.
- **Home scope.** Home-scoped actions (`reset`, `useTemplate`, `hideTemplate`, `displayUse`, `op`, `bind` ...) fail
  with *the player is in &lt;home&gt;, not the plan's home (enter it first)* unless the player's home is the plan's
  home, has it as an area, or is a cell this plan's own `enter` steps reached.
- **Expected failures.** A test with `"expectFail": "<reason>"` that fails is `xfail` (note: the reason); one that
  passes is `xpass` and counts as a failure. `results.json`'s summary has `xfail` and `xpass`. No plan uses it now
  (plan 53, 3.4-wuthrein, did until the Wuth Rein template 1.0.2; §9.5).
- **Not run.** A failed action ends the test with *N step(s) not run after a failed action*, its detail naming the
  next step (`next: ...`).
- **Report.** `SKSE/DovaStash/AutoTest/results.json` after every test, then `qqq`.

### 9.4 Plans

`tests/ingame/mod/SKSE/Plugins/DovaStash/AutoTest/`: `_run.json` (start delay, run timeout, quit), then one file
per home. Plans run on the shipped templates; test templates are declared by plan 10 (`NotInstalledHome.json`,
checked as `installed: false` in the catalogue), 19 (`BreezehomeMayNotFit.json`), 21 (`LakeviewManorCellar.json`)
and 47 (`WhitepeakTowerKexodus.json`). At each plan start the harness also removes the `Templates/User/AutoTest *.json`
files that earlier plans saved. Plans 21–23 use `"suppressDetection": true` so random encounters on the grounds
cannot push the player across the cell boundary or block crafting. AutoTest saves the game's detection flag, turns
detection off and ends any remaining player combat in those plans, then restores the original flag at the end of
the plan or on early termination. A plan may declare test templates (`"templates": ["LakeviewManor.json"]`, files under
`tests/ingame/mod/SKSE/Plugins/DovaStash/Templates/AutoTest/`, typically `"priority": 10` so *Use template* picks them
over the shipped one). At each plan start the plugin loads only the `Templates/AutoTest/*.json` files that plan
names in `"templates"` (`Store::ScopeTestTemplates`), so the other plans see the shipped ones; `install.ps1` leaves
out templates no installed plan declares and warns about a test template no plan in the repository declares. `install.ps1` mirrors `Templates/AutoTest` exactly: a deployed test template no longer in the repository is deleted
and logged, and one no installed plan declares is left out. Plans 21-23 and 38 use the merged shipped templates
(plan 21 also declares `LakeviewManorCellar.json`, a copy of the retired cellar template, for 3.9.6; plans 21, in 3.9.7
and 3.9.8, and 22 add `BYOHHouse1Exterior02` (`0x9BD6`) and `BYOHHouse3Exterior02` (`0x90A5`) by hand, so before those
cells, the tower-roof chests and satchel or the Lakeview apiary, go into the shipped templates these tests need another
hand-added area or a remove-then-add flow), 24 and 25 check that the shipped
one is chosen and applied, and plans 41-46 and 51-57 use the mod-home templates of the AutoTest mod (`tests/ingame/mod/.../Templates/Mods`, not shipped); plans 43-46 check display fills automatically (only
the `-look` placement entries are manual). Shipped-template checks do not pin a version (`/basedOn` contains `"<source>@"`, template log
lines use a version regex). A plan for a
mod's version of a home names it: `"requires": ["WynterBreezehomeRedux.esp"]` makes its tests `skip` (*needs X*) in a
load order without it, and `install.ps1` does not install it when the profile's `plugins.txt` does not enable it. An
SKSE DLL counts too: plan 26 (`26_PrismaCards`, the Prisma UI cards) requires `PrismaUI.dll`, which an enabled mod of
the profile must have in `SKSE\Plugins`; every profile has it, as `install.ps1` enables Prisma UI with the base mods. A
plan:

```json
{
  "$schema": "dovastash-autotest-1",
  "name": "Breezehome",
  "home": "Skyrim.esm|0x000165A8",
  "coc": "WhiterunBreezehome",
  "tests": [
    {"id": "2.3", "title": "Deposit", "steps": [
      {"do": "op", "op": "Deposit"},
      {"check": "count", "in": "master", "item": "Skyrim.esm|0x00012EB7", "eq": 2},
      {"check": "notify", "regex": "Dova Stash: deposited \\d+ items? into 1 container"}
    ]},
    {"id": "2.5", "title": "Container-menu guard", "manual": "needs real key presses"}
  ]
}
```

`id` is the step of this document. A test passes when all its checks pass; an action that fails ends the test;
`require` skips it (furniture the game does not have; `"plugin"`: a plugin that is not loaded). Holders: `"player"`, `"master"`, a FormRef.

| Actions (`do`) | |
|---|---|
| `enter` (`coc`, `cell`, `any`) | coc to the plan's home (or another cell) and wait until it is loaded |
| `aim` (`ref`: the crosshair reports it; `null`: nothing, and no display in view either (DESIGN §10.3); `"clear": true` gives the crosshair back to the game; cleared at each test start) | what the player looks at |
| `activate` (`ref`, optional `rackItem`) | Activate the reference. With `rackItem`, activate the copy of that item on the specified weapon rack or plaque. |
| `clearInventory`, `additem` (`extra`: `health`, `name`, `owner`), `additemMany`, `removeitem`, `equip` | the inventory |
| `buyHome`, `enable` (the whole enable-parent chain; waits for the 3D attached to the cell), `require`, `ownCell` | what buying a home and its decorations does; skip when something is missing |
| `makeMaster`, `useTemplate`, `hideTemplate` (`source`, `hidden`: the panel's Remove... / Add back), `reset`, `restore`, `bind`, `unbind`, `ignore`, `removeContainer`, `label` (`expect`: the name the reference shows after it, case-sensitive), `keep`, `settings` (each plan starts from the settings the run started with) | the setup |
| `op` (`Deposit`, `Distribute`, `SortAll`, `Retrieve` + `pattern`, `Restock`) | operations |
| `quickKey` (`verb`: `Deposit`, `SortAll`, `OpenMaster`, `Sell`, `Restock`) | a quick key as the input hook sends it (DESIGN §11.1; the hook itself needs a real key press, TESTING §3.10b) |
| `sellChest`, `quote`, `sellConfirmed`, `buyBack` | the sell chest (the quote is what the confirmation box shows) |
| `displayUse`, `displayUseAll` (`kind`: *Use all* on the displays of that kind found in the cell), `displayCategory`, `displayCategories` (`ref`, `categories`: a used display's categories, `[]` clears), `fill`, `fillDisplays` (`mode`: `All`, `Off`, a switch (`unique` or a kind) or a list of switches, or null = as in Settings; the older `UniquesOnly` is `unique`; the Displays tab's *Fill*), `chooseArmorSet` (`ref`, `set`: a piece of the set, or null = Auto) | displays (the layout stores the set by its indexed piece, e.g. the Iron cuirass `0x00012E49`) |
| `export` (`expect`: `ok` / `exists`) | Save as template |
| `exitDoor` (`"activate": true`: the player takes the door, TESActivateEvent first; else `player.moveto` its linked door), `markDoor` (`mark`: `always`, `never` or `auto`; `ref`, or the door `exitDoor` takes: the door card's Restock), `addArea`, `renameArea`, `removeArea` | homes over several cells; leaving a home |
| `openContainer` (waits 16 s, past Browse's own retry), `store`, `take`, `closeMenu`, `answerMessageBox` (`button`), `hotkey` (`target`), `acceptSuggestion`, `declineSuggestion` | by hand |
| `key` (`code`: an SKSE key code, keyboard 1-255, mouse 256-265, gamepad 266-281; `down`: true by default, false lets it go after being held) | a press through Dova Stash's own input sink as the game sends it (`input::SendTestKey`): a key binding's capture (`captured`), the page's held keys. The game's controls and the quick-key hook never see it |
| `learnMany` (`to`, `count`: 130 by default) | learned items in bulk (paging tests) |
| `setCategories` (`ref`, `categories`) | a container's categories, as the category picker sets them |
| `sit` (`keyword`, `"skipIfClosed": true`: only for a station the plan's own `enable` turned on, skip with *the station opened no menu* after every fallback), `consume`, `craft` (`uses`, `product`) | crafting (`craft`: through the open recipe menu's own callback; plans that craft close `Crafting Menu`, as `closeMenu` with no menu closes `ContainerMenu`) |
| `writeLayout`, `deleteLayout`, `writeBackup`, `deleteBackup` (`cell`: the plan's home or a cell its `enter` steps reached; never another cell's file this run did not write; the backup is the newest entry of the layout's history, so the plan resets first), `clearContainer` | the plan's own home |
| `lockLayout` (`legacy: true` for the recovery copy), `unlockLayouts` | hold the plan's existing layout open without delete sharing until unlocked or the test ends, so a save cannot replace it |
| `writeLegacy` (`text`, or `"from": "history"`: the newest history entry), `migrate`, `expireHistory` | a layout of the plan's home in the run's legacy Data folder, written now; `migrate` does what a game start does first (`Store::MigrateLegacy`, DESIGN §6.6), `expireHistory` what it does next (`Store::ExpireRemovedHistory`: the history of a file gone for more than 30 days is deleted) |
| `writePlayerFile` (`path`: relative, inside the run's player data folder, or with `"in": "legacy"` its legacy Data folder; `text`, or `"delete": true`) | any file there: a saved template or `Filters.json` left under Data for `migrate`, a dated history entry for `expireHistory`. Never outside the run's folders |
| `console`, `snapshot`, `wait`, `waitIdle` | `console` accepts an optional target `ref` for its `cmd`. |
| `saveGame`, `loadGame` (`name`, optional `character`, `timeout` of 60 / 120 s) | A save in the test profile's own saves. Names start with `DovaStashAutoTest` and use ASCII letters, digits and underscores. Only saves completed in the same plan can be loaded. If no load starts within 15 s, the runner retries once while idle. A load timeout stops the run. With `character: true` on both steps, the harness assigns a test character ID if needed and uses the game's filename convention to preserve the ID on load. |
| `savedName` (`ref`, `name`) | puts a name on the reference as a save from an older Dova Stash carries it (a player-set `ExtraTextDisplayData`), for the import into the layout (DESIGN §6.4) |
| `prismaSend` (`message`: handled as if the Prisma UI page sent it, e.g. `{"t": "act", "a": "sellNow"}`; an `act` without `cell` gets the player's home), `prismaAnswer` (`button`: the pending question's button, as a click), `prismaClose` (Esc on the page: it closes, a pending question is dismissed) | the Prisma UI page (plan 26 and the ported plans) |

`layout` and `layoutFile` inspect the primary file on disk. If a busy primary is waiting for an automatic
retry, these checks allow up to seven seconds by default. Set `within` to override this limit or use zero
for an immediate read. A test holding a file lock can still inspect the original file immediately.

| Checks (`check`; `within`: seconds to wait for it) | |
|---|---|
| `count` (`in`, `item`, `filter`, `from`: change since a snapshot, `eq`/`ge`/`le`/`gt`/`lt`/`ne`), `gold` | inventories |
| `log`, `notify` (`contains` / `regex`, `absent`, `count`, `max`, `since`) | the log since the test (or `action`: the last action, `plan`, `run`); `AutoTest:` lines are skipped |
| `noErrors` (`except`) | no `[error]` line |
| `layout`, `templateFile`, `playerFile` (`name`: a path in the run's player data folder, e.g. `Outfits.json`, `Filters.json`, `Settings.json`, `Migration.json`, `Templates/User/<file>`), `backupFile` (`pointer` + `eq` / `contains` / `lacks` / `absent` / `size`; `layout` also takes `display`, a display's FormRef, making `pointer` relative to its entry in `/displays` (absent when it has none); `eq` ignores a string's case unless `exact`; `absent` with no `pointer`: the file is not there), `layoutFile`, `files` (`dir`: `Layouts` (default), `TemplatesUser`, `PlayerData` (the run's player data folder itself: `Filters.json`, `Outfits.json` and their history), `Legacy` (the run's legacy `Layouts`), `DataLayouts` (the real `Data/SKSE/Plugins/DovaStash/Layouts`); `regex`; `eq`/`ge`/`le`/...) | files |
| `conserved` (`snapshot`, `ignore`) | no item lost or gained (containers, mannequins, loose weapons and shields, an item plaque that shows its one item: holder `plaque <name>`). Snapshots leave out leveled lists (LVLI) on every plan, the harness's own ignore list (`Steps.cpp` `IsEngineToken`): `Skyrim.esm\|0x0010FCFB` is LItemBarrelFoodSame70, a barrel's leveled list the engine resolves into food. A book missing from the containers passes only if as many more loose copies of it, made in play and on no shelf's slot, lie in the cell (the detail says *off their bookshelf, not lost*): the bookshelf script lets its books go when its trigger's leave events from a cell change run late, once the player is back |
| `prismaCard` (`kind`: `home` / `container` / `setup` / `partOf` / `area` / `settings` / `display` / `mannequin` / `manager` / `spotlight`; `ref`: a form ref, or null for none; `name`: the card's name contains it; `fields`: each key of the context equals this value, e.g. `{"used": true}`; `open`: the page has the input, true by default) | the card the hotkey last opened on the Prisma UI page (`Host::Open`'s context); an open card of a home also needs that home's containers and displays sent to the page |
| `prismaQuestion` (`contains`, `buttons`: exactly these, `pending`: not answered yet, true by default) | the question last asked on the Prisma UI page (`Host::Ask`) |
| `clock` (`runs`: true by default; `seconds`: 2 by default) | the game clock (GameDaysPassed): `runs` passes once it moved, `runs: false` waits the whole time and passes when it stayed put (a menu that pauses the game, `bPauseGame`) |
| `panel` (`template`: a source, with `hidden` / `applied` / `best`; `inventoryHas`: a form ref; `aimed`: a ref or null, with `managed`: bool; `keepEntry`: a ref, with `name`: the name the keep rules show, `""` = not loaded; `displayAimed`: a ref or null, the Displays page's marked display, use `within`; `ownChanges`: bool; `catalogue`: `{"source", "installed"}`; `status`: `{page, contains, empty, error}`) | what the panel shows |
| `panel` with `container` (placed reference), `available`, optional `wasAvailable` (defaults to false), `recoverable` (item count, omitted means zero in the payload) and `reason` | the container's status in the manager JSON |
| `displayHolds` (`ref`, or `refs`: an array, one of them holds the item, none with `holds: false`; `item`, `holds`) | what a display holds: a mannequin, case or bookshelf by its inventory, a rack by the loose reference in its trigger, an item plaque by its script's placed flag (the script keeps the item in no inventory: `conserved` counts a plaque made for one item that shows it, not one made for a list) |
| `refName` (`ref`, `eq` / `ne`: case-sensitive; `saved`: whether the reference carries a player-set name, checked only with the name detour installed) | the name the game shows for a reference (`GetDisplayFullName`) |
| `home`, `bestTemplate` (`source`: null = no template offered), `menu`, `quote`, `crafting`, `hookedCount`, `hooks` | state |

### 9.5 What is covered, what stays manual

Automated (plan): startup log and the `[error]`-free start (0), 5.0.1/5.0.2; eligibility 1.1-1.5, 1.8; M1 2.1-2.4
(tempered, renamed, stolen and enchanted copies survive Deposit and two round trips; equipped copies stay; 2.3 checks
ammo too), 2.6
(and 2.6b: more arrows of the equipped type);
M2 3.1-3.5 (bind, Distribute, sort on arrival, Learn, undo, item families, the category suggestion, Sort all,
Retrieve by category, Ignore / Remove / Make master / Reset); 3.6 (Use and Re-apply template), 5.2.11 (plan
`11_Hjerim.json`: a template removed from a home is not offered or applied, Remove and Add back), 3.6.5-3.6.8 (Save as
template, same name, round trip), 3.6a (backup copy, restore, broken copy); 3.6b.5 (Hearthfire not "rebuilt");
3.7 (a rack takes a weapon on Deposit; 3.7-template in plans 10-15: the template's displays, Deposit puts a book on a
shelf and a weapon on a rack where empty racks exist; 3.7-armorset and 6.2-mb-armorset (the message-box *Armor set...* picker: *[x] Auto*, Iron, *wears*, *picks its
own set*) in `14_VlindrelHall`; 3.7-hendraheim-soulgems); 3.8b (hooks installed, a storage session at the cooking pot counts the
stored materials on the menu's thread, a consumption and a craft through the menu's own callback take the
shortfall from storage); 3.8a (Restock, Restock after Deposit); 3.8f (Keep with a count, Restock and Never naming a filter; a filter used on a
container and in a keep rule is not deleted, taken off the container the rule still works and the filter stays, unused
it is deleted; a rule naming a filter that doesn't exist stays and does nothing); 3.8c (Restock on leaving through the front door, and off); 3.8d (the front door marked When used restocks with
the setting off, Never skips it, Automatic takes the mark off); 3.9 (add,
rename, Deposit from, remove an area; 3.9.6 takes in an untouched cellar; 3.9.7 in the Lakeview and Heljarchen plans
enables the second grounds chest first; 3.9-myrwatch-whole in plan 31: the home's template from the tower, the
gallery joins, Deposit conserved; 3.9-tundra-f in plan 38 and 1.1-gallery in plan 31: a merged template is offered
only in its main cell; plan 38: 3.9-tundra-b3 (no *(master not here)* in the cellar), 3.9-tundra-b4 (a sword stored
in the cellar chest moves on when it is closed, nothing learned), 3.9-tundra-b5 (the hotkey at `0xF85` opens the master
menu), 3.9-tundra-h (in the cellar of a home not set up, the hotkey offers only *Use template "Tundra Homestead"*;
Cancel changes nothing), 3.9-tundra-h2 (choosing it sets up the whole home from the cellar), 6.2.5-tundra-browse
(Browse lists the cellar's master), 3.9-tundra-i (*Make master
of Cellar...* sets `/cells/0/master` to `0xDBB` and keeps `/master`); plan 21 3.9.1-unvisited and 3.9.1-visit (Deposit
with the master away or in an area not visited yet says why; then every area visited); plan 22 3.9-heljarchen-border
(*Make master of Grounds...* from the Smelter yard names the container's area); plan 14 6.2-lists-armorset (the
UIExtensions *Armor set...* list); 3.9b-TelJerdein
in plan 42: the potions container is ignored, a potion deposited in the Foyer goes to the home's master (persistent,
so it comes before the Foyer's urn `0x75488`, DESIGN §6.7); 3.9g-WinterCove in plan 44: a Deposit in the main hall sends soul gems to the hall's
Soulgems container and arrows to the storage room's Weapons chest, conserved; plan 44's master is `0x23D65` and its
storage cell entry has master `0x216D8`: 2.3b-WinterCove sends a homeless potion to `0x23D65` from the main hall,
3.9c-WinterCove one to `0x23D65` from the storage room too, ahead of the room's own `0x216D8`); 3.10 (sell chest routing, quote, sale, never sold, buy back, changed
meanwhile); 4.1, 4.4; a Creation Club home (Tundra Homestead). The hotkey lists and message
boxes (`17_HotkeyLists`, `18_HotkeyMessageBoxes`) tested menus retired on 2026-12-08; the Prisma cards are
`26_PrismaCards`. Also `05_Startup` (6.6.1, 6.6.1a, 6.6.1b), 3.7-useall (`14_VlindrelHall`, the Displays page's *Use all*),
6.2.5-lakeview-browse (`21_LakeviewManorBuilt`), 3.6c's panel status
line (`10_Breezehome`), 6.2.5-bloodchill (Browse right after a container closed, `33_BloodchillManor`), and 3.7 in
`41_Niflholm` / `42_TelJerdein` (no display fills in another cell). `24_HeljarchenHallShipped` and
`25_WindstadManorShipped` check that the shipped template is chosen and applied. `27_Names` (Breezehome): a template
carrying names (`Templates/AutoTest/BreezehomeNames.json`) names its references, a case-only rename of the master
("master" to "Master") is in the layout and shown, and stays after saving and loading that save and after loading a
save from before the rename; Reapply keeps the player's name over the template's; Save as template carries the names; a
name an older save carries is taken into the layout. Player data (§3.6a) in `10_Breezehome`: 3.6a also brings a saved
template and `Filters.json` over from the legacy folder (`Migration.json` records each, the Data copies stay, a template
the player removed is not brought back), 3.6a-expiry (history of removed files expires after 30 days, a recent one and a
live file's stay), 3.6a-filters (a page-made filter lives in `Filters.json` and binds its container; its icon is worked
out on arrival; Delete is refused while its container uses it; taken off, deleting it keeps a history copy); 3.8a also covers *Restock after Deposit* off and the keep rules'
data-loss guard through the page's own messages (`setKeep` with `keep: null`, no `keep`, `{}`, empty lists or
`inherit` alone, and `setGlobalKeep` with `{}` or empty lists, are refused and change nothing; a real default save
writes `Settings.json` in the player data). `14_VlindrelHall` 6.3-saved-outfit and 6.3-outfit-template: saved outfits
in `Outfits.json` (at most 5 history copies), carried by Save as template, added back when that template is applied.
`26_PrismaCards`: prisma-rename (a rename goes to the layout's `names`, not the setup's label), prisma-restock-hint (the
Restock quick key with no restock target says so and opens the manager on the keep rules, `part: keep`),
prisma-key-capture (a key binding takes the next press from the plugin's input sink: numpad keys, gamepad and mouse
waits, one press only, closing ends the wait; a captured 1 sent on as the old page's steal, as a plain take, as the
modifier, and the hotkey moved onto Sell's 5, are each refused with a debug line, and no quick key or the hotkey
changes), prisma-typing-absent (no Typing Mode: no marker menu).
In the same plan, prisma-guard-target disables the Breezehome alchemy room marker while its chest card
is open. The card closes. Then prisma-breezehome-remodel switches the room markers in both directions
and checks the two chests' manager status and where new ingredients go. This simulates the room change
without buying the upgrade or relying on a transfer of existing items.

Plans per home (file-name prefix): `1N_` the vanilla and DLC city homes (Hjerim, Honeyside, Proudspire Manor, Vlindrel
Hall, Severin Manor, the Arch-Mage's Quarters; `17_`/`18_` the hotkey menus), `2N_` the Hearthfire homes built, each as
one home over hall, cellar and grounds through the shipped template (3.9 steps 1-11), `3N_` the Creation Club homes (Myrwatch and its gallery,
Hendraheim's displays, Bloodchill's Learn paths, Shadowfoot's sell chest, Goldenhills' Restock and cooking pot,
Nchuanthumz' lever-built containers and the robustness steps, Gallows Hall's template paths, Tundra Homestead with its
cellar as one home, Dead Man's Dread and its template), `4N_` mod homes over several cells (Niflholm, Tel Jerdein,
Antennaria, Winter Cove, Unique Vampire Dens), `5N_` single-cell mod homes (Pinegrove Lodge, Bal Ruhn, Wuth Rein,
Ebongrove, Hydda, Sicarius' Refuge, Black Fur Refuge, White Lighthouse, Mirele Bismath Reborn as a self-sorting
home) and `6N_` Wynter's Breezehome Redux (its own profile). The mod homes need `tests/ingame/profile/extra-mods.txt`
(§9.1).

Manual: everything you look at or click in a menu (the Prisma cards and manager, the activate prompt, QuickLoot
IE, floating icons: section 6; among them Back between sub-menus, Save as template in place and the *This Home* section,
the world marks' own icons, the spotlight's Enter landing, menus reopening where they were left, the mannequin
card's verbs and outfit picker, the one search bar, resizing windows: the page's own code, which no step drives), Typing
Mode installed (its DLLs hold the keys; plan 26 covers only its absence), a mannequin dressed by hand through its
inventory while not used (nothing is learned), a game without Prisma UI (section 5), the hotkey with menus open (1.7,
2.5), how displays look (3.7 placement, nodes, bookshelves), favorited and quest items (2.2), items a script hands
back (2.7), other home mods (3.6b), Move mode at a forge (3.8; Breezehome has
none), the forge outside a built Lakeview Manor (3.9-lakeview; plans 21-23 cover the rest of the built Hearthfire
homes), timed selling (3.10.9), and the Dova Stash Editor (section 8). Severin Manor's purchase (1.9, 1.9-owned) is
automated in `15_SeverinManor`; the *1.9* manual entry in `05_Startup` is a leftover.

Known limitation: Wuth Rein's bookshelf `0x13C5`: a Deposit put a book from chest `0x137D` on it, and about 1 s later
the shelf held none with no move logged (its marker lies outside the shelf's trigger); the root cause is unknown. The
shipped template (1.0.2) leaves the scripted shelves out, a book that drops off such a shelf goes back to its container
(the copy found in the cell's containers first, a fresh one only when it is found nowhere; that shelf is then left
alone for the session), so 3.4-wuthrein is a plain pass with conservation; 3.7-wuthrein still
turns `0x13C5` on by hand to exercise Fill now.

Known limitation (the game): now and then the game delays or drops an activation, in both profiles and with SkyUI 5
and 6 alike. It shows more in a long session: in a fresh one 16 of 16 plain activations and 4 of 4 Browses opened in
under a second (`20261127-130656`, `20261127-130821`), and after two plans the harness's own `activate` step, with no
Dova Stash timing involved, opened a chest once after 3.6 s and once not within 16 s (`20261127-131050`). Two tests
show it:
- 6.2.5-bloodchill asks for two normal activations within 5 s of each other, so it fails when the game drops the
  first one: Browse's console-way retry then opens the chest 4 to 5 s late (*Browse: Chest did not open (...);
  activating it the console's way*). Nothing is lost and no *did not open* notice shows. It is not the wait after a
  container closes: the dropped activations came 4 to 7 s after the last close, and the October runs had the same
  drop on 3.3-bloodchill and on the Cupboard.
- A station the player sits at opens no Crafting Menu (3.9.4 at an anvil is then a skip with its reason). At
  Lakeview's exterior Smelter (3.9.4-grounds) the harness's last resort moves the player, the grounds cell unloads,
  and 3.9.5 and 6.2.5-lakeview-browse fail after it: the grounds chest is *not loaded here*, so its nails go to the
  master as homeless and Browse shows one flat page. Rerun plan 21 by itself before reading those three as a
  regression.

**QuickLoot IE shutdown crashes.** Check the crash time against the `console: qqq returned` log line and verify
`results.json` has `finished: true`, `reason: "done"` and all expected tests. Report the crash separately and retain
any failed assertions. In run `20261214-131442` all ten results were saved at 13:17:15 (nine passes and one failure).
After `qqq` at 13:17:17, QuickLoot IE's camera observer queried Skyrim's menu table and faulted at
`QuickLootIE.dll+00A3228`. Dova Stash appeared only in the module lists. Earlier exit reports showed offset
`0x918ec`. The public QuickLoot API can close the loot menu but cannot detach that camera observer. Investigate
crashes during gameplay or incomplete result files independently.

**Scaleform heap shutdown crash.** Run `20261214-140246` saved all 464 results (403 passed, 33 failed,
28 manual) at 14:53:51. The log records `qqq` returning at 14:53:53. In that same second the crash report
`crash-2026-12-14-14-53-53.log` shows `SkyrimSE.exe+10EA550` during `GMemoryHeapPT::DestroyItself` and
`GSysAllocPaged::shutdownHeapEngine`. The same stack appears in the 2026-10-28 05:31:10 and 2026-12-02
11:30:11 reports. Track this separately from the camera observer fault. Dova Stash and QuickLoot IE appear
only in the module lists of the 14:53:53 report. The stack identifies where teardown failed but cannot
identify which allocation caused the failure.

**FaceGen cleanup after a requested window close.** Run `20261214-150058` repeatedly reported an open
`Quit alchemy?` prompt. A window close was requested during the run. The last results file contained 102
cases with `finished: false` and `reason: "running"`. The game never logged an AutoTest `qqq`. At 15:13:16
`SkyrimSE.exe+042EA2E` faulted while destroying a `BSFaceGenModel` and its extra data during process exit.
Neither Dova Stash nor QuickLoot IE appears on the stack. The report does not establish the cause of the
invalid read. Treat the blocked prompt as a separate harness problem and rerun the interrupted tests.

Not reproduced since 2026-10-22: the game stopping at a cell change (plan 10 at the `exitDoor` into Whiterun, plans
21 and 31), also without QuickLoot (docs/research/playtest-2026-10-14.md). In round 6 every *Cell change* start has
its done line (`20261028-021524`: 146 of 146; the full run `20261028-034030`: 318 of 318), and plan 10 ran past 3.10
and the `exitDoor` to its end in `20261028-013814`, `021524` and `034030`. Re-check: a run that stops with *stalled*
reopens it. To bisect a hang, the last line with no partner names the stuck step: debug *Cell change (&lt;source&gt;): start in X* / *done in X after N ms* (sources: load
game, actor cell, cell loaded, ...; a repeat check of the same cell within 5 s is skipped at trace, except after the
player moves: actor cell); trace *Task #N &lt;tag&gt;: start* / *done* for each queued event task; *AutoTest: wait: X (up
to N s)* and *done* / *timed out after N ms*; *AutoTest: console: X returned*; *Overlay: first frame in X: start* /
*done*.

Run record (round 5, 2026-10-28, from session 0 through the desktop handoff): `20261028-011117` (+ wynter
`20261028-013235`), all plans: pass 155, fail 10 (before the round's fixes); `20261028-013814`, plans 10-18, 20-25
and 38: pass 161, fail 4, skip 1 (3.9.4: the anvil menu did not open, environmental), manual 13;
`20261028-020304`, plan 38: pass 13, fail 0, manual 2. Plan 47 (3.7-whitepeak-extra and 3.7-whitepeak-testchest,
no longer `expectFail`) was not run: Whitepeak Tower.esp is not in the AutoTest profile.

Run record (round 6, 2026-10-28): `20261028-021524`, all plans: pass 153, fail 0, skip 1, manual 15, not finished
(the game exited by itself after 3.9.4 in plan 23, Windstad Manor's grounds smelter; `sit` since then never
activates a station whose menu is open); wynter `20261028-023653`: 12/12; plan 47 (`20261028-024118`, Whitepeak
Tower now in `extra-mods.txt`): 5/5. Full run `20261028-034030`: pass 417, fail 3, skip 1, manual 30; those 3 have since passed or became
a skip with its reason: plans 21-23 (`20261028-051335`) pass 40, skip 1; plans 14, 17, 18 and 38 (`20261028-052500`)
pass 44. Plans 42 and 44 now expect the home's master (shipped area masters; the persistent home master comes first,
DESIGN §6.7). The crash in `20261028-044838` was in engine teardown after `qqq` (`BSFaceGenModel` destructor), not
during the tests.

Run record (1.0.0 release check, 2026-11-27, the 1.0.0 DLL; SkyUI 6 has replaced SkyUI in the instance):
- Minimal profile, all plans, `20261127-114742` (+ wynter `20261127-123500`, 12/12): pass 418, fail 1, skip 2,
  manual 30. The fail is 6.2.5-bloodchill; the skips are 3.9.4 at Lakeview's and Windstad's anvils (no Crafting
  Menu). Both are the game dropping an activation (Known limitation above); a rerun of plans 21, 23 and 33
  (`20261127-123744`) gave the same.
- *Dova Stash AutoTest - ui*, all plans but the Wynter ones, `20261127-131621`: pass 405, fail 3, skip 1, manual 30.
  The three fails are plan 21's 3.9.4-grounds, 3.9.5 and 6.2.5-lakeview-browse, one dropped Smelter activation and
  its two followers; 6.2.5-bloodchill and Lakeview's anvil passed there. No test differs because of OCF, the skins
  or the icon packs, and the log has no new error or warning. Icons come from the SkyUI icon files the profile's
  `config.txt` names (`icons_item_psychosteve.swf`, `icons_category_psychosteve.swf`); the I4, I5 and DIII rule
  files are not read (the Environment block says so).
- UIExtensions lists under the Nordic UI skin, `20261127-135858` (plans 10 and 17 and a screenshot plan, `iMode =
  0`): pass 43, fail 0. The screenshot showed *Categories... (Ingredients, Potions, Poisons)* cut off at the panel's
  edge; the entry now shows as many names as fit (6.2.2).
- The DLL with that fix (the one in the release zip), *Dova Stash AutoTest - ui*, plans 10, 17, 18, 21 and 33,
  `20261127-140829`: pass 72, fail 0, skip 0, manual 6; no activation was dropped. Screenshots (`20261127-142039`):
  *Categories... (Ingredients, Potions +1)* and, at a dresser taking heavy armor, light armor and shields,
  *Categories... (Heavy armor +2)*, both inside the panel. The whole suite was not run again on this DLL: it
  differs from the one above only in that entry's text.

Run record (2026-12-02, the masters of Severin Manor, Tundra Homestead and Pinegrove Lodge moved to the chest nearest
the entrance; minimal profile, plans 15, 30, 38 and 51): `20261202-112657`: pass 32, fail 1, manual 2 (plan 38's
3.9-tundra-b2 and -g). The fail was 3.8a in plan 15, the plan's own: run first, the character's starting potions
went into the potion sack at 3.6's Deposit and Restock took those before the Minor Healing; 3.8a now empties the
sack first (`20261202-113140`, plan 15: 8 of 8). Each new master is the layout's, Tundra's took the leftovers
(CC.1), Pinegrove's is reachable from every area and its old master serves as the sell chest. No plan moves an item
into Severin's or Pinegrove's new master.
- Each run's crash log was written after `qqq`, in engine teardown, not during a test.

The Prisma page's drawn UI is checked in a browser first (`tools/prisma-preview`, every card state) and in game by
plan 26's card and question checks; how it looks and feels in game stays a manual pass.
