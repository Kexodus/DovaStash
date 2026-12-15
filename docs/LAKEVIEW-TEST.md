# Lakeview Manor recovery test

Use a throwaway save. **`bat DSContainers` adds one Flawless Emerald directly to each of Lakeview’s
57 storage destinations.** A normal Deposit sends items to the first matching destination, so it
cannot populate all the alternatives. This test also puts furniture from mutually exclusive wings
in the same save. Some pieces may overlap or sit beyond a wall.

## Set up

Extract `Lakeview-Test-Kit.zip` first. Leave the smaller MO2 archive zipped. The six
[Skyrim console batches](https://www.nexusmods.com/skyrimspecialedition/mods/33180) and the checklist
are in the extracted `Console` folder.

1. With Skyrim closed, back up `Documents\My Games\Skyrim Special Edition\SKSE\DovaStash` outside
   that folder. Setups are shared across saves and MO2 profiles. Use a separate test character if
   possible, since availability history also spans that character’s saves.
2. Enable **Dova Stash** and **Prisma UI**. Keep **Dova Stash AutoTest** off. The Kexodus installation
   already includes the test build. Disable any older test overlay so it cannot override this build.
   On a machine with the previous build, install `DovaStash-Lakeview-Recovery.zip` as a separate
   MO2 mod with higher priority than **Dova Stash**.
3. Kexodus supplies the six batches through Root Builder. On other installations put the console
   batch `.txt` files beside `SkyrimSE.exe`. On this machine that folder is
   `E:\SteamLibrary\steamapps\common\Skyrim Special Edition\`. Check that `HearthFires.esm`
   has index **03** in MO2’s Plugins tab. The scripts use that prefix.
4. Launch through SKSE and make a new manual save before running any commands. Keep your existing
   **Lakeview Manor** setup. If the home has no setup yet, choose **Use template** when prompted.

Open the console with **~**. Run each command separately, close the console, and wait for the next
area to load or the change to finish. Your Dova Stash hotkey is **comma** (`,`). The default is **K**.
Hold the hotkey and tap **F** to search, or tap the hotkey while looking at the floor and go to
**Manage home → Containers**.

## 1. Put a test item in every storage destination

1. For this batch test only, visit each area in order so Skyrim loads the references. Finish inside
   the house. You can use Dova Stash normally without making this circuit.

   | Area | Console command |
   |---|---|
   | Grounds | `coc BYOHHouse1Exterior` |
   | Cellar | `coc BYOHHouse1FalkreathBasement` |
   | House | `coc BYOHHouse1Falkreath` |

2. Run **`bat DSContainers` once**. Repeating it adds another emerald to every destination.
3. Visit the same three areas again in that order. Open **Containers** in each area so Dova Stash
   records which storage is usable. Stay inside the house for the safe test.
4. Run `bat DSCheck`. Use **Page Up** to read the results in the order listed in
   `Lakeview-containers.csv`. Each destination should have at least one Flawless Emerald. Existing
   loot can raise the count. Avoid **Sort all** and **Distribute** until you finish checking, since
   sorting can move the emeralds. If any count is zero, visit its area and run `prid` followed by the
   reference from the checklist without the `0x` prefix. Then run `getitemcount 00068520`. If a
   reference fails to resolve, stop and check the load order before trying again.

| Result numbers | What to check |
|---|---|
| 1 | Original chest (master) |
| 2–48 | 47 house containers, including every wing choice |
| 49 | Cellar master |
| 50–56 | Seven other cellar containers |
| 57 | Grounds chest |

The test leaves your custom **Large Sack** (`030051CD`), the template’s 31 ignored scripted bookshelves
and 79 display entries alone. A normal fully furnished three-wing house with a cellar has 24 to 41
storage destinations.

## 2. Recover the Bedrooms safe

1. Search for **Bedrooms safe**. Check that the safe is available. Save in a new slot so you can
   repeat the test. Record the two emerald counts with these commands.

   | Location | Console command |
   |---|---|
   | Player | `player.getitemcount 00068520` |
   | Bedrooms safe | `prid 030080F0` then `getitemcount 00068520` |

2. Close the manager and run `bat DSHideSafe`. Look at the floor and tap the hotkey. Choose the amber
   **Bedrooms safe** notice. It should open **Containers** with the safe selected and **Recover contents**
   focused. The row should show the same count as the notice. Choose **Recover contents**. The prompt counts all
   movable items, including any random loot already in the safe.
3. Choose **Cancel**. Both counts should stay the same. Then select **Recover contents → Recover**.
   Your emerald count should increase by the safe’s previous count. The safe should have zero
   emeralds, stay disabled, keep its assignments and lose the recovery button. Its row should now read
   **Previously available**. Reopen the hotkey menu and check that the notice is gone.
4. Run `bat DSRestoreSafe`. The safe should become available again with its category assignments
   intact. Recheck the counts. Restoring the safe should add no items.

If recovery is missing, return to the house and select the safe in **Containers**. **Not built yet**
means the character has no recorded history for it. Restore the safe, open the manager while it is
available, then hide it again. Recovery requires movable items and an active assignment. Keep the
container in the setup until the test is complete.

## 3. Optional Small House shelf test

Load the original save from before step 1. The shelf satchel is outside the template and needs its own
assignment. Use a Small House that has yet to be remodeled.

1. Go inside with `coc BYOHHouse1Falkreath`. Run `bat DSLakeview` once. It enables the wall shelves
   and adds three iron ingots to your inventory.
2. Aim at the **Satchel** on the shelves (`030093A9`). Press **comma**, turn on **Use as storage?**,
   select **Ores & ingots** and choose the checkmark. Verify that **Satchel** appears under **Containers**.
3. Open the empty satchel normally, store the three ingots by hand and close it. Check
   `player.getitemcount 0005ACE4`. Save in a new slot and reload that save. Check that the satchel
   is still available and contains all three ingots.
4. Choose **one** way to remove the shelves.
   - To **simulate the change**, run `bat DSRemodel` while inside. This disables only the shelf marker and leaves
     the building quest unchanged.
   - To **remodel through Hearthfire**, choose **Remodel House into Entryway** at the outdoor drafting
     table if available and return inside. Skip `bat DSRemodel` for this route.
5. Tap the hotkey while looking at the floor. Choose **3 items to recover** for **Satchel**, then
   **Recover contents → Recover**. Your ingot count
   should rise by three. The satchel should stay marked **Previously available** with no second recovery.

## Finish

Quit Skyrim and set aside the test copy of the Dova Stash folder before restoring your backup.
Remove any manually copied batches and disable the test overlay if you installed one.
Resume your regular save.
