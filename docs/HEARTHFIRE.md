# Hearthfire storage and remodeling

**The original indoor chest is a good master at all three homesteads.** It stays through the Small House
to Entryway remodel. The shipped setups also avoid the shelf satchel, end table and upstairs dresser
that can disappear. If you chose storage by hand, check those three before building.

**Before a room changes**, empty any storage you might lose access to. In **Containers**, select a
secondary container and choose **Remove from setup → Empty to master** while both containers are
available. Check the original for anything left behind. Plain **Remove** forgets its assignments and
learned destinations and leaves everything inside. For a master, empty it by hand and use **Change master**.
Take down any displays in the affected room too.

**Previously available** means Dova Stash saw that character's container in working order before it
disappeared or became disabled. This history starts with the update and follows the character across
saves. **Not built yet** means the container is disabled and has no recorded history. That label can
also appear for a room you ruled out by choosing another wing.

Dova Stash remembers the individual object. Moving it within the home preserves its assignments if it
still passes the safety checks. Disabling it suspends those assignments. If it returns, they work again.
A different object needs its own assignment, which the template may already provide. Sorting tries
the next matching container, then an available master. It cannot retrieve items from a missing container.
A mod that hides an enabled container behind a wall can leave it eligible for sorting.

### If the furniture is already gone

Return to the room and tap the Dova Stash hotkey while looking away from a container. Look for an
amber notice such as **3 items to recover** next to the old container’s name. Select it to go straight
to that container in **Containers**. You can also find the same count in the container list.
Choose **Recover contents**, check the count and choose **Recover** to move those items to your
inventory. Once there’s nothing left to recover, the notice disappears and the list shows
**Previously available** again. The furniture stays
disabled and keeps its assignments. This also works for a disabled master. Recover before removing the
container from the setup.

The option needs a previously usable container that still exists in this area, passes the safety
checks and has movable items left. It skips ignored containers, the fixed items from the container's
base record, quest items and protected stacks. The count can include random loot already in the container.
If Skyrim has already transferred everything, check the receiving furniture listed below.
Recovery cannot bring back a deleted container or reconstruct its contents.

## Lakeview Manor, Windstad Manor and Heljarchen Hall

Each [shipped template](../dist/Data/SKSE/Plugins/DovaStash/Templates/Vanilla/) covers all wing choices.
You can redraw a wing plan until you build its connecting door. Building the door rules out the other
two options on that side. Finishing a room still leaves individual furnishings to build or buy.

| Part of the home | Storage destinations in each template |
|---|---|
| Independent of wing choice | Original indoor chest 1, grounds chest 1, main hall 8, cellar 8 including its master |
| West wing | Bedrooms 9, Greenhouse 2, or Enchanter’s Tower 4 |
| North wing | Storage Room 7, Trophy Room 4, or Alchemy Laboratory 3 |
| East wing | Armory 7, Kitchen 2, or Library 1 |

That makes **57 possible destinations per home** across all alternatives, 55 secondary containers and
two masters. Only 24 to 41 of them fit a single fully furnished three-wing house with a cellar. For
example, choosing the Greenhouse rules out the Bedrooms safe. The main hall safe can still take gems
and jewelry. A disabled row alone cannot tell you whether that furnishing is still possible.

All 57 references are persistent and their base containers have respawning turned off. The grounds
chest depends on the building site. The 8 hall and 8 cellar slots depend on furnishings. None of the
57 appear among the containers disabled or replaced in the changes below. The templates also exclude 31 scripted
bookshelf containers each from ordinary storage. The 79 display entries per house are counted separately.

### What changes when you build

These are local hexadecimal IDs in `HearthFires.esm`. For example, Lakeview’s original chest is
`HearthFires.esm|0x0000309E`. The IDs identify placed objects, so two identical pieces of furniture
can have different IDs.

| Object | Lakeview | Windstad | Heljarchen |
|---|---|---|---|
| Original indoor chest, default master | `00309E` | `01205B` | `016E04` |
| Grounds chest | `003068` | `00B9F5` | `010FCE` |
| Cellar master | `00BE8F` | `015189` | `017489` |
| Small House shelf satchel | `0093A9` | `0124EF` | `01728F` |
| Small House end table | `009145` | `011F69` | `016D0E` |
| Small House dresser | `0093AA` | `011F63` | `016D08` |
| Upstairs child dresser → ordinary dresser | `005105` → `000819` | `01200B` → `00081A` | `016DB2` → `00081B` |
| Bedrooms chest by the second bed | `00815E` | `011FB8` | `016D5D` |

**Small House → Entryway.** The remodel disables the wall shelves. The satchel goes with them.
The remodel script has no transfer for the satchel’s contents, so empty it first. The dresser and the barrel group, including
its sacks, are shared between the two plans. The Entryway adds its own display tables and strongbox.
The original game leaves the old end table out of the remodel’s disable list. The installed Unofficial
Skyrim Special Edition Patch (USSEP) adds it and sends its contents to the original indoor chest.
That destination stays the same even if you changed your Dova Stash master.

**Children’s beds.** Once the Bedrooms wing has both child beds and their two chests, Hearthfire disables
the upstairs child bed markers. If the upstairs child dresser is in use, the game replaces it with an
ordinary dresser and calls for the contents to move across. The old dresser’s Dova Stash assignments
stay with the old reference. The chest by the second bed in the Bedrooms wing remains in place and can
receive gifts from the adoption system. The shipped setup uses that chest and skips both versions of
the upstairs child dresser.

## Buying a child’s bedroom in a city home

These changes are separate from the homestead counts. Here **S** means a local ID in `Skyrim.esm`
and **H** means a local ID in `HearthFires.esm`. Only Breezehome and Vlindrel Hall have ordinary
storage destinations in the shipped setups on both sides of a room swap.

| Home | What to check before changing the room |
|---|---|
| Breezehome | The alchemy chest **S 10EB84** and child’s bedroom chest **H 004265** take the same alchemy categories. The game links them in both directions. The two alchemy bookshelves **S 102A81** and **S 102A8F** also go away and their book script targets the bedroom chest. |
| Vlindrel Hall | The alchemy sack **S 0E15AD** and bedroom wardrobe **H 004200** take the same alchemy categories. The sack and nearby sacks and barrel feed the wardrobe. On the reverse swap the wardrobe and end table **H 0041FF** feed the mead barrel **S 0E15AF**. Check that barrel if you switch back. |
| Honeyside | The child’s room replaces the enchanting area. Clear both mannequins **S 102BDF**, **S 102BE2**, three plaques **S 102C18**, **S 102C1B**, **S 102C1E** and four racks **S 102C25–102C28**. The game can hide mounted gear with the racks. Empty the child’s wardrobe **H 004247** before switching back. |
| Hjerim | The wardrobe **S 0DF5A9** is disabled and linked to the new drawers **H 0041BE**. The child’s room also adds a night table **H 0041BF**. These are manual storage choices. |
| Proudspire Manor | The bedroom adds a wardrobe **H 00415E** and two chests **H 004166**, **H 004167**. No shipped storage destination is displaced by this purchase. |

For linked storage, Hearthfire’s script attempts to transfer the contents when the cell attaches and
the old container is disabled while its linked destination is enabled. **Check the receiving container.**
This is Skyrim’s transfer, independent of sorting. The other child chests marked as respawning in the
templates are excluded from storage.

## Evidence and limits

The inventory of affected furniture comes from the game records and scripts. [In-game tests](TESTING.md)
also disable and restore Lakeview’s Bedrooms safe across a save and reload, disable the Small House
satchel’s shelves and switch Breezehome’s room markers in both directions. They check the labels,
new deposits and manual recovery from the safe and satchel. They do not buy upgrades or verify
Skyrim’s scripted transfer of existing items.

The checks used [esm_dump.py](../tools/esm_dump.py) to read the local game files and compared the
[three homesteads and five city setups](../dist/Data/SKSE/Plugins/DovaStash/Templates/Vanilla/) with
their placed references, base container flags, enable parents and linked references.

- In `HearthFires.esm`, house quests `00305E`, `00BE09` and `010BEE` supply the room furniture lists,
  remodel lists and child dresser pairs. Wing layout recipes check the three door records for that
  side. The building quest is `00305D`. The city upgrades use `Skyrim.esm|0x000A7B33` (HousePurchase).
- In `Skyrim - Misc.bsa`, the relevant scripts are `BYOHHouseScript` (entry remodel),
  `BYOHHouseBuildingScript` (child-ready checks and dresser swap), `BYOHRelationshipAdoptionHousePurchase`
  (room selection), `BYOHDivertItemScript` and `BYOHDivertPrefabsScript` (contents and displays).
- Both local AutoTest profiles enable USSEP. Its plugin and archive were checked separately for the
  end table change and the bookshelf transfer. Other mods can change the rooms, scripts or references.
