// Browser preview of the Prisma UI page (docs/PRISMA-UI.md §8): mock snapshots through the page's own dovaReceive,
// and a tiny fake plugin behind dovaSend so toggles and roles change as they would in game. Not shipped.
"use strict";

(() => {
	const cats = window.PREVIEW_CATEGORIES;
	const counts = { "weapons": 38, "weapons.swords": 9, "weapons.daggers": 6, "weapons.bows": 4, "armor": 51, "armor.heavy": 22, "armor.light": 14,
		"armor.jewelry": 9, "armor.clothing": 6, "alchemy": 112, "alchemy.potions": 70, "alchemy.poisons": 12, "alchemy.ingredients": 30,
		"books": 44, "books.skill": 7, "books.spelltomes": 11, "books.other": 26, "soulgems": 9, "soulgems.filled": 5, "soulgems.empty": 4,
		"misc": 158, "misc.ores_ingots": 61, "misc.gems": 18, "misc.hides_pelts": 33, "misc.clutter": 46, "ammo": 240, "ammo.arrows": 240 };
	for (const n of cats.nodes) if (counts[n.id]) n.count = counts[n.id];

	const C = (ref, label, extra = {}) => ({ ref: "Skyrim.esm|0x000" + ref, label, gameName: extra.gameName ?? label, patterns: [], master: false, managed: true,
		ignored: false, sell: false, available: true, learned: 0, forms: 0, ...extra });

	const home = {
		serial: 1, inHome: true, cell: 0x165a7, name: "Breezehome", enabled: true, broken: false, ownChanges: true, hereArea: "",
		basedOn: "Breezehome v1.0.2", areas: [{ cell: "Skyrim.esm|0x000165A7", name: "Breezehome", main: true, here: true },
			{ cell: "Skyrim.esm|0x00001234", name: "Breezehome Grounds", main: false, here: false }],
		containers: [
			C("A0001", "Chest", { master: true, gameName: "Chest" }),
			C("A0002", "End Table", { patterns: ["alchemy.potions", "alchemy.poisons", "user.journals-only"], learned: 12, learnedText: "Books · Ingredients", items: 37,
				suggestion: { category: "alchemy.ingredients", name: "Ingredients", count: 4 } }),
			C("A0003", "Armor Cabinet", { gameName: "Wardrobe", patterns: ["armor.*", "user.keepsakes"] }),
			C("A0004", "Weapon Chest", { patterns: ["weapons.*", "ammo.*"] }),
			C("A0005", "Satchel", { patterns: ["misc.clutter"], sell: true }),
			C("A0006", "Barrel", { managed: false, gameName: "Barrel" }),
			C("A0007", "Sack", { ignored: true, gameName: "Sack", note: "Respawns: what you store here can disappear.", items: 6 }),
			C("A0008", "Knapsack", { available: false, reason: "Not built yet", patterns: ["books.*"] }),
			C("A000A", "Bedrooms safe", { available: false, wasAvailable: true, reason: "disabled", recoverable: 3, patterns: ["misc.gems"] }),
		],
		masterRow: 0,
		learned: [
			{ item: "Skyrim.esm|0x0003AD5B", name: "Deathbell", container: "Skyrim.esm|0x000A0002", containerLabel: "End Table" },
			{ item: "Skyrim.esm|0x0001A332", name: "The Lusty Argonian Maid", container: "Skyrim.esm|0x000A0002", containerLabel: "End Table" },
			{ item: "Skyrim.esm|0x0001A333", name: "Iron Ingot", container: "Skyrim.esm|0x000A0009", containerLabel: "Old Crate", stale: "Not set up", unused: true },
		],
		templates: [
			{ source: "Templates/Vanilla/Breezehome.json", name: "Breezehome", author: "Dova Stash", version: "1.0.2", best: true, applied: true },
			{ source: "Templates/User/Breezehome.json", name: "Breezehome (mine)", author: "Kexodus", version: "1.0.4" },
		],
		backups: [{ path: "a.json", date: "2026-12-01 18:22" }, { path: "b.json", date: "2026-11-29 09:10", history: true }],
		sell: { reachable: true, items: 14, gold: 862, byChest: { "Skyrim.esm|0x000A0005": 14 } },
		total: 652,
		categories: cats,
		inventory: [{ name: "Iron Dagger", ref: "Skyrim.esm|0x0001397E" }, { name: "Torch", ref: "Skyrim.esm|0x0001D4EC" }],
		keepNames: { "Skyrim.esm|0x0000000F": "Gold", "Skyrim.esm|0x0000000A": "Lockpick" },
		keepCategories: { "Skyrim.esm|0x0000000A": "misc.tools" },
		itemIcons: window.PREVIEW_KEEP_ICONS ?? [],  // a keep rule naming one item shows the item's own icon (keepIcons: ref → index)
		keepIcons: { "Skyrim.esm|0x0000000F": 0, "Skyrim.esm|0x0000000A": 1, "Skyrim.esm|0x0001D4EC": 2 },
		keep: { inherit: true, always: ["alchemy.potions", { category: "misc.lights", count: 3 }], restock: [{ category: "ammo.arrows", count: 50 }] },
		globalKeep: { always: ["Skyrim.esm|0x0000000F", "Skyrim.esm|0x0000000A", "Skyrim.esm|0x0001D4EC"], never: ["user.notes-only"] },  // the plugin sends every home's rules with the home
		sales: [{ time: "Day 12, 14:02", chests: "Satchel", items: 14, gold: 862, timed: false, boughtBack: false,
			lines: [{ name: "Iron Sword", count: 3, gold: 72 }, { name: "Leather Armor", count: 2, gold: 130 }] }],
	};

	const displays = {
		serial: 1, inHome: true, enabled: true, cell: 0x165a7, globalFill: 63, globalManualFill: 0, itemIcons: [...(window.PREVIEW_ITEM_ICONS ?? []), window.PREVIEW_ICONS?.svgs[15] ?? ""],  // [4]: a book (the books category's SVG)
		rows: [
			{ ref: "Skyrim.esm|0x000B0001", name: "Weapon Rack", kind: "rack", kindName: "Rack", here: true, loaded: true, available: true, listed: true, used: true,
				full: true, empty: false, categories: ["weapons.swords"], holds: "Ebony Sword", holdsNames: ["Ebony Sword"], holdsCategories: ["weapons.swords"], fit: "rack:1:1" },
			{ ref: "Skyrim.esm|0x000B0002", name: "Weapon Rack", kind: "rack", kindName: "Rack", here: true, loaded: true, available: true, listed: false, used: false,
				full: false, empty: true, categories: [], holds: "", fit: "rack:1:1" },
			// Racks holding several Ebony weapons: a search for "ebony" finds each by what it holds, an exact name ("Ebony Mace") first.
			{ ref: "Skyrim.esm|0x000B0021", name: "Weapon Rack", kind: "rack", kindName: "Rack", here: true, loaded: true, available: true, listed: true, used: true,
				full: true, empty: false, categories: ["weapons.maces"], holds: "Ebony Mace", holdsNames: ["Ebony Mace"], holdsCategories: ["weapons.maces"], fit: "rack:1:1" },
			{ ref: "Skyrim.esm|0x000B0022", name: "Weapon Rack", kind: "rack", kindName: "Rack", here: true, loaded: true, available: true, listed: true, used: true,
				full: true, empty: false, categories: ["weapons.*"], holds: "Ebony War Axe, Ebony Dagger, Iron Dagger", holdsNames: ["Ebony War Axe", "Ebony Dagger", "Iron Dagger"],
				holdsCategories: ["weapons.waraxes", "weapons.daggers", "weapons.daggers"], fit: "rack:3:1" },
			{ ref: "Skyrim.esm|0x000B0003", name: "Mannequin", kind: "mannequin", kindName: "Mannequin", here: true, loaded: true, available: true, listed: true,
				used: true, full: true, empty: false, categories: [], holds: "Ebony Cuirass, Ebony Boots, Ebony Gauntlets, Ebony Helmet", fit: "mannequin:0:1",
				holdsNames: ["Ebony Cuirass", "Ebony Boots", "Ebony Gauntlets", "Ebony Helmet"], holdsCategories: ["armor.heavy", "armor.heavy", "armor.heavy", "armor.heavy"], holdsIcons: [0, 3, 2, 1],
				mannequin: true, set: "Skyrim.esm|0x00013961", setName: "Ebony" },
			// Outfit mode, dressed by hand since: it wears Dawnguard pieces its saved outfit (Daedric) doesn't have (`custom`).
			{ ref: "Skyrim.esm|0x000B0013", name: "Mannequin 1", kind: "mannequin", kindName: "Mannequin", here: true, loaded: true, available: true, listed: true,
				used: true, full: true, empty: false, categories: [], fit: "mannequin:0:1", holds: "Dawnguard Heavy Armor, Dawnguard Heavy Helmet, Dawnguard Heavy Boots, Dawnguard Heavy Gauntlets",
				holdsNames: ["Dawnguard Heavy Armor", "Dawnguard Heavy Helmet", "Dawnguard Heavy Boots", "Dawnguard Heavy Gauntlets"], holdsCategories: ["armor.heavy", "armor.heavy", "armor.heavy", "armor.heavy"],
				holdsIcons: [0, 1, 3, 2], mannequin: true, setName: "Auto", only: true, outfit: "daedric", outfitName: "Daedric", custom: true,
				madeFor: ["Daedric Armor", "Daedric Helmet", "Daedric Boots", "Daedric Gauntlets"] },
			// Auto-fill off: it stays as the player dressed it.
			{ ref: "Skyrim.esm|0x000B0014", name: "Mannequin 2", kind: "mannequin", kindName: "Mannequin", here: true, loaded: true, available: true, listed: true, ignored: true,
				used: false, full: true, empty: false, categories: [], fit: "mannequin:0:1", holds: "Steel Plate Armor, Steel Plate Boots",
				holdsNames: ["Steel Plate Armor", "Steel Plate Boots"], holdsCategories: ["armor.heavy", "armor.heavy"], holdsIcons: [0, 3], mannequin: true, setName: "Auto" },
			// Outfit mode, its own outfit of seven pieces (no name yet): two on it, two on the player, two in a container, one
			// nowhere. The card lists each with where it is (DisplayRow::pieces), and Redress says how many it can put on.
			{ ref: "Skyrim.esm|0x000B0015", name: "Mannequin 3", kind: "mannequin", kindName: "Mannequin", here: true, loaded: true, available: true, listed: true,
				used: true, full: true, empty: false, categories: [], fit: "mannequin:0:1", holds: "Psijic Hood, Psijic Boots", holdsNames: ["Psijic Hood", "Psijic Boots"],
				holdsCategories: ["armor.light", "armor.light"], holdsIcons: [1, 3], mannequin: true, setName: "Auto", only: true,
				madeFor: ["Psijic Hood", "Psijic Boots", "Fur Bracers", "Dawnguard Heavy Armor", "Steel Plate Gauntlets", "Silver Circlet", "Nightingale Hood"],
				pieces: [{ name: "Psijic Hood", state: "on", icon: 1 }, { name: "Psijic Boots", state: "on", icon: 3 },
					{ name: "Fur Bracers", state: "have", where: "on you", icon: 2 }, { name: "Dawnguard Heavy Armor", state: "have", where: "on you", icon: 0 },
					{ name: "Steel Plate Gauntlets", state: "have", where: "Armory Chest", icon: 2 }, { name: "Silver Circlet", state: "have", where: "Armory Chest", icon: 1 },
					{ name: "Nightingale Hood", state: "missing", icon: 1 }] },
			// The user's report (2026-12-11): its own outfit of four pieces, none of them owned; it wears nothing.
			{ ref: "Skyrim.esm|0x000B0016", name: "Mannequin 4", kind: "mannequin", kindName: "Mannequin", here: true, loaded: true, available: true, listed: true,
				used: true, full: false, empty: true, categories: [], fit: "mannequin:0:1", holds: "", mannequin: true, setName: "Auto", only: true,
				madeFor: ["Psijic Hood", "Psijic Boots", "Fur Bracers", "Dawnguard Heavy Armor"],
				pieces: [{ name: "Psijic Hood", state: "missing", icon: 1 }, { name: "Psijic Boots", state: "missing", icon: 3 },
					{ name: "Fur Bracers", state: "missing", icon: 2 }, { name: "Dawnguard Heavy Armor", state: "missing", icon: 0 }] },
			// Learned (dressed by hand, core/DisplayLearn.h): Auto-fill leaves it; three pieces on it, one in a container.
			{ ref: "Skyrim.esm|0x000B0018", name: "Mannequin 5", kind: "mannequin", kindName: "Mannequin", here: true, loaded: true, available: true, listed: true,
				used: true, learned: true, full: true, empty: false, categories: [], fit: "mannequin:0:1", holds: "Steel Plate Armor, Steel Plate Boots, Steel Plate Helmet",
				holdsNames: ["Steel Plate Armor", "Steel Plate Boots", "Steel Plate Helmet"], holdsIcons: [0, 3, 1], mannequin: true, setName: "Auto", only: true,
				madeFor: ["Steel Plate Armor", "Steel Plate Boots", "Steel Plate Helmet", "Steel Plate Gauntlets"],
				pieces: [{ name: "Steel Plate Armor", state: "on", icon: 0 }, { name: "Steel Plate Boots", state: "on", icon: 3 }, { name: "Steel Plate Helmet", state: "on", icon: 1 },
					{ name: "Steel Plate Gauntlets", state: "have", where: "Armory Chest", icon: 2 }] },
			// Item plaques and scripted cases are `unique` (made for their own items): Uniques only uses them without the setup.
			{ ref: "Skyrim.esm|0x000B0004", name: "Dragon Claw Plaque", kind: "item", kindName: "Plaque", here: true, loaded: true, available: true, listed: true,
				used: true, full: false, empty: true, categories: [], holds: "", madeFor: ["Golden Claw"], unique: true },
			// A unique not in the setup: unused, until Uniques only uses it (`auto`).
			{ ref: "Skyrim.esm|0x000B000B", name: "Elder Scroll Display", kind: "case", kindName: "Display case", here: true, loaded: true, available: true, listed: false,
				used: false, full: false, empty: true, categories: [], holds: "", madeFor: ["Elder Scroll (Dragon)", "Elder Scroll (Sun)", "Elder Scroll (Blood)"], unique: true },
			// In use but can't be filled: not built yet (a Hearthfire room's plaque).
			{ ref: "Skyrim.esm|0x000B0009", name: "Auriel's Bow Plaque", kind: "item", kindName: "Plaque", here: true, loaded: true, available: false, listed: true,
				used: true, full: false, empty: true, categories: [], holds: "", madeFor: ["Auriel's Bow"], unique: true },
			{ ref: "Skyrim.esm|0x000B0005", name: "Bookshelf", kind: "bookshelf", kindName: "Bookshelf", here: true, loaded: true, available: true, listed: true,
				used: true, full: false, empty: false, categories: ["books.*", "user.journals-only"], holds: "The Lusty Argonian Maid, v1, Biography of Barenziah, A Dance in Fire, The Book of the Dragonborn +3",
				holdsNames: ["The Lusty Argonian Maid, v1", "Biography of Barenziah", "A Dance in Fire", "The Book of the Dragonborn", "The Talos Mistake", "Night Falls on Sentinel", "The Black Arrow"], fit: "bookshelf:0:1" },
			// Learned: books placed on it by hand. Two on it, one on the player, one nowhere (Put back says 1 of 2 available).
			{ ref: "Skyrim.esm|0x000B0017", name: "Book Shelf 3", kind: "bookshelf", kindName: "Bookshelf", here: true, loaded: true, available: true, listed: true,
				used: true, learned: true, full: false, empty: false, categories: [], holds: "A Minor Maze, Jokes", holdsNames: ["A Minor Maze", "Jokes"], holdsIcons: [4, 4],
				pieces: [{ name: "A Minor Maze", state: "on", icon: 4 }, { name: "Jokes", state: "on", icon: 4 },
					{ name: "The Wolf Queen, Vol. 7", state: "have", where: "on you", icon: 4 }, { name: "The Lusty Argonian Maid, v1", state: "missing", icon: 4 }],
				fit: "bookshelf:0:1" },
			// A bookshelf holding one title: the same Holds row, icon and name, as several.
			{ ref: "Skyrim.esm|0x000B000A", name: "Book Shelf 2", kind: "bookshelf", kindName: "Bookshelf", here: true, loaded: true, available: true, listed: true,
				used: true, full: false, empty: false, categories: [], holds: "Oghma Infinium", holdsNames: ["Oghma Infinium"], holdsCategories: ["books.skill"], holdsIcons: [4],
				fit: "bookshelf:0:1" },
			// A shield plaque: three rack slots on one spot (left weapon, shield, right weapon), one row keyed by its shield rack.
			{ ref: "Skyrim.esm|0x00102A36", name: "Shield Plaque (by the bedroom end table)", kind: "rack", kindName: "Rack", plaque: true,
				slots: ["Skyrim.esm|0x00102A3B", "Skyrim.esm|0x00102A36", "Skyrim.esm|0x00102A3A"],
				here: true, loaded: true, available: true, listed: true, used: true, full: false, empty: false, categories: [], takes: "any weapon or shield",
				holds: "Iron Greatsword, Iron Shield", holdsNames: ["Iron Greatsword", "Iron Shield"], holdsCategories: ["weapons.greatswords", "armor.shields"], fit: "rack:2:1",
				choices: [{ pattern: "weapons.*", label: "All Weapons" }, { pattern: "weapons.swords", label: "Swords" }, { pattern: "weapons.greatswords", label: "Greatswords" },
					{ pattern: "weapons.waraxes", label: "War axes" }, { pattern: "armor.*", label: "All Armor" }, { pattern: "armor.shields", label: "Shields" },
					{ pattern: "armor.heavy", label: "Heavy armor" }, { pattern: "armor.light", label: "Light armor" }] },
			{ ref: "Skyrim.esm|0x00102929", name: "Shield Plaque", kind: "rack", kindName: "Rack", plaque: true,
				slots: ["Skyrim.esm|0x00102924", "Skyrim.esm|0x00102929", "Skyrim.esm|0x00102925"],
				here: true, loaded: true, available: true, listed: false, used: false, full: true, empty: false, categories: [], takes: "any weapon or shield",
				holds: "Steel Sword, Steel Shield, Steel War Axe", holdsNames: ["Steel Sword", "Steel Shield", "Steel War Axe"],
				holdsCategories: ["weapons.swords", "armor.shields", "weapons.waraxes"], fit: "rack:2:1", choices: [] },
			// Vanilla display cases: a glass lid (caseRef) over rack slots. The first holds two slots, the second one.
			{ ref: "Skyrim.esm|0x000B0006", name: "Display Case", kind: "rack", kindName: "Display case", caseRef: "Skyrim.esm|0x000C0001", caseName: "Display Case",
				here: true, loaded: true, available: true, listed: true, used: true, full: true, empty: false, categories: [], holds: "Daedric Sword",
				holdsNames: ["Daedric Sword"], holdsCategories: ["weapons.swords"], takes: "any weapon", fit: "rack:5:1" },
			{ ref: "Skyrim.esm|0x000B0007", name: "Display Case", kind: "rack", kindName: "Display case", caseRef: "Skyrim.esm|0x000C0001", caseName: "Display Case",
				here: true, loaded: true, available: true, listed: true, used: true, full: false, empty: true, categories: ["weapons.daggers"], holds: "empty", fit: "rack:4:0" },
			{ ref: "Skyrim.esm|0x000B0008", name: "Display Case", kind: "rack", kindName: "Display case", caseRef: "Skyrim.esm|0x000C0002", caseName: "Display Case",
				here: true, loaded: true, available: true, listed: false, used: false, full: false, empty: true, categories: [], holds: "empty", fit: "rack:4:0" },
		],
		kinds: [{ kind: "rack", name: "Rack", plural: "racks", total: 4, unlisted: ["Skyrim.esm|0x000B0002", "Skyrim.esm|0x00102924", "Skyrim.esm|0x00102929", "Skyrim.esm|0x00102925"],
			unlistedCount: 2, ignored: 0 },
			{ kind: "mannequin", name: "Mannequin", plural: "mannequins", total: 6, unlisted: [], ignored: 1 },
			{ kind: "item", name: "Plaque", plural: "plaques", total: 2, unlisted: [], unlistedCount: 0, ignored: 0 },
			{ kind: "case", name: "Display case", plural: "display cases", total: 3, unlisted: ["Skyrim.esm|0x000B0008", "Skyrim.esm|0x000B000B"], unlistedCount: 2, ignored: 0 },
			{ kind: "bookshelf", name: "Bookshelf", plural: "bookshelves", total: 3, unlisted: [], unlistedCount: 0, ignored: 0 }],
		choices: {
			"rack:1:1": [{ pattern: "weapons.*", label: "All Weapons" }, { pattern: "weapons.swords", label: "Swords" }, { pattern: "weapons.daggers", label: "Daggers" },
				{ pattern: "weapons.maces", label: "Maces" }, { pattern: "weapons.bows", label: "Bows" }],
			"mannequin:0:1": [{ pattern: "armor.*", label: "All Armor" }, { pattern: "armor.heavy", label: "Heavy armor" }, { pattern: "armor.light", label: "Light armor" }],
			"rack:5:1": [{ pattern: "weapons.*", label: "All Weapons" }, { pattern: "weapons.swords", label: "Swords" }, { pattern: "weapons.daggers", label: "Daggers" }],
			"rack:4:0": [{ pattern: "weapons.daggers", label: "Daggers" }],
			"bookshelf:0:1": [{ pattern: "books.*", label: "All books" }, { pattern: "books.skill", label: "Skill books" }],
		},
		// The player's saved outfits (Outfits.json, core/Outfit.h): every home's mannequin card lists them.
		outfits: [
			{ id: "daedric", name: "Daedric", pieces: ["Daedric Armor", "Daedric Helmet", "Daedric Boots", "Daedric Gauntlets"] },
			{ id: "nightingale", name: "Nightingale", pieces: ["Nightingale Armor", "Nightingale Hood", "Nightingale Boots", "Nightingale Gloves"], missing: 1 },
		],
	};

	const sets = { serial: 1, all: false, sets: [
		{ id: "Skyrim.esm|0x00013961", name: "Ebony", have: 4, total: 4, pieces: ["Ebony Cuirass", "Ebony Boots", "Ebony Gauntlets", "Ebony Helmet"] }, { id: "Skyrim.esm|0x00013952", name: "Daedric", have: 2, total: 4, pieces: ["Daedric Armor", "Daedric Boots", "Daedric Gauntlets", "Daedric Helmet"] },
		{ id: "Skyrim.esm|0x0001396B", name: "Glass", have: 1, total: 5, pieces: ["Glass Armor", "Glass Boots", "Glass Gauntlets", "Glass Helmet", "Glass Shield"] }, { id: "Skyrim.esm|0x00013957", name: "Elven", have: 5, total: 5, pieces: ["Elven Armor", "Elven Boots", "Elven Gauntlets", "Elven Helmet", "Elven Shield"] },
		{ id: "Dawnguard.esm|0x0000F3F9", name: "Dawnguard Heavy", have: 3, total: 4, pieces: ["Dawnguard Heavy Armor", "Dawnguard Heavy Boots", "Dawnguard Heavy Gauntlets", "Dawnguard Heavy Helmet"] }] };
	const unowned = [{ id: "Skyrim.esm|0x00013960", name: "Steel", have: 0, total: 4, pieces: ["Steel Armor", "Steel Boots", "Steel Gauntlets", "Steel Helmet"] }];

	const global = {
		version: "1.1.0-dev", runtime: "SE 1.6.1170", hotkey: "K", vr: false, quickLoot: true, categoryCount: 48, craftingMode: "storage", craftingWhy: "",
		settings: { general: { logLevel: 2 }, input: { hotkey: 37, gamepadHotkey: -1, quickModifier: -2, quickDeposit: 2, quickSortAll: 3, quickRestock: 4, quickOpenMaster: 5, quickSell: 6, quickSearch: 33 }, templates: { autoEnable: true },
			sorting: { distributeOnMasterClose: true, sortOnArrival: true, learn: true, suggestCategoryAfter: 3, learnUndoSeconds: 5, fillDisplays: 63, manualFill: 0,
				restockAfterDeposit: true, restockOnLeave: true, craftingSupply: 0, craftingSupplyGear: false },
			selling: { pricePercent: 100, autoSellHours: 0, confirm: true }, ui: { scale: 100, matchGameUI: true, pauseGame: false },
			integrations: { quickLoot: true, quickLootItemTags: true, quickLootIcons: true, activatePrompt: true },
			overlay: { enabled: false, radius: 1200, maxIcons: 12, iconSize: 40, requireLineOfSight: true } },
		globalKeep: { always: ["Skyrim.esm|0x0000000F", "Skyrim.esm|0x0000000A", "Skyrim.esm|0x0001D4EC"], never: ["user.notes-only"] },
		editor: "E:/modding/Tools/DovaStashEditor.exe", hotkeyClash: "",
		diagnostics: { categories: [{ error: false, source: "Categories/50_OCF.json", message: "keyword OCF_Foo is not loaded" }], templates: [], settings: [], selfSorting: [] },
		templates: [{ source: "c", name: "Hjerim", version: "1.0.0", cell: "Hjerim", installed: false, missing: ["Hjerim Rebuilt.esp"] },{ source: "a", name: "Breezehome", version: "1.0.2", cell: "Breezehome", installed: true },
			{ source: "b", name: "Lakeview Manor", version: "1.1.0", cell: "Lakeview Manor", installed: true }],
	};
	// The player's filters (DESIGN §7.3): Filters.json as the plugin holds it, the tree rebuilt with them under their group,
	// and a few items in this home for the builder's live count.
	const shippedTree = JSON.parse(JSON.stringify(cats));
	const filterRoots = { WEAP: "weapons", ARMO: "armor", AMMO: "ammo", ALCH: "alchemy", INGR: "alchemy", BOOK: "books", SCRL: "scrolls", SLGM: "soulgems", MISC: "misc", LIGH: "misc", KEYM: "keys" };
	const homeItems = [
		{ name: "Rolff's Journal", type: "BOOK" }, { name: "Journal of a Dead Mage", type: "BOOK" }, { name: "Old Journal", type: "BOOK", plugin: "Dawnguard.esm" },
		{ name: "Letter from Jarl Balgruuf", type: "BOOK" }, { name: "Note from Delphine", type: "BOOK" }, { name: "The Lusty Argonian Maid", type: "BOOK" },
		{ name: "Journal Entry (torn page)", type: "MISC" }, { name: "Ebony Sword", type: "WEAP", weaponType: "OneHandSword" },
		{ name: "Ebony Sword of Frost", type: "WEAP", weaponType: "OneHandSword", enchanted: true }, { name: "Iron Dagger", type: "WEAP", weaponType: "OneHandDagger" },
		{ name: "Ebony Cuirass", type: "ARMO", armorType: "Heavy" }, { name: "Silver Ring of Wisdom", type: "ARMO", armorType: "Clothing", enchanted: true, keywords: ["ArmorJewelry"] },
	];
	// A player's filters as Filters.json holds them (the user's own three, 2026-12-11, and one under no group: it has no icon
	// of its own nor a group's, so the page draws the sliders).
	const seed = (id, name, parent, conditions) => ({ id, name, parent, spec: { id, name, overLearned: false, groups: [{ any: false, conditions }] } });
	const filters = [
		seed("user.notes-only", "Notes Only", "books", [{ field: "type", op: "is", value: "BOOK" }, { field: "name", op: "is", value: "Note" }]),
		seed("user.scrolls-only", "Scrolls Only", "books", [{ field: "type", op: "is", value: "BOOK" }, { field: "name", op: "is", value: "Scroll" }, { field: "name", op: "not", value: "Elder" }]),
		seed("user.journals-only", "Journals Only", "books", [{ field: "type", op: "is", value: "BOOK" }, { field: "name", op: "is", value: "Journal" }]),
		seed("user.keepsakes", "Keepsakes", undefined, [{ field: "name", op: "is", value: "Keepsake" }]),
	];
	const treeWithFilters = () => {
		const tree = JSON.parse(JSON.stringify(shippedTree));
		const at = (id) => tree.nodes.findIndex((n) => n.id === id);
		for (const f of filters) {
			let parent = f.parent ? at(f.parent) : -1;
			if (parent < 0) {
				parent = at("user");
				if (parent < 0) { tree.nodes.push({ id: "user", name: "Filters", children: [] }); parent = tree.nodes.length - 1; tree.roots.push(parent); }
			}
			tree.nodes.push({ id: f.id, name: f.name });
			(tree.nodes[parent].children ??= []).push(tree.nodes.length - 1);
		}
		return tree;
	};
	// As CategorySet::Classify, roughly: the category each mock item lands in (a Category row takes it and everything below).
	const categoryOf = (item) => (item.type === "BOOK" ? (/journal/i.test(item.name) ? "books.notes.journals" : /letter|note/i.test(item.name) ? "books.notes.letters" : "books.other")
		: item.type === "WEAP" ? (item.weaponType === "OneHandDagger" ? "weapons.daggers" : "weapons.swords")
		: item.type === "ARMO" ? ((item.keywords ?? []).includes("ArmorJewelry") ? "armor.jewelry" : item.armorType === "Heavy" ? "armor.heavy" : "armor.clothing")
		: item.type === "MISC" ? "misc.clutter" : filterRoots[item.type] ?? "misc");
	const rowTakes = (c, item) => {
		const v = c.value.toLowerCase();
		const cat = categoryOf(item);
		const yes = c.field === "category" ? c.value.split(",").some((id) => cat === id || cat.startsWith(id + "."))
			: c.field === "type" ? item.type === c.value : c.field === "name" ? item.name.toLowerCase().includes(v)
			: c.field === "keyword" ? (item.keywords ?? []).some((k) => k.toLowerCase() === v) : c.field === "plugin" ? (item.plugin ?? "Skyrim.esm").toLowerCase() === v
			: c.field === "enchanted" ? !!item.enchanted === (c.value === "true") : c.field === "weaponType" ? item.weaponType === c.value : item.armorType === c.value;
		return c.op === "not" ? !yes : yes;
	};
	const filterTakes = (spec, item) => spec.groups.every((g) => (g.any ? g.conditions.some((c) => rowTakes(c, item)) : g.conditions.every((c) => rowTakes(c, item))));
	const slug = (name) => name.toLowerCase().replace(/[^a-z0-9]+/g, "-").replace(/^-|-$/g, "") || "filter";
	// As PrismaJson::IconsJson: every category's icon, its own else its parent's (IconService::ForCategory), a filter's its
	// group's; a filter under no group has none.
	const iconsNow = () => {
		const of = { ...window.PREVIEW_ICONS.of };
		const up = (id) => { for (let x = id; x; x = x.includes(".") ? x.slice(0, x.lastIndexOf(".")) : "") if (of[x] !== undefined) return of[x]; return undefined; };
		for (const n of home.categories.nodes) {
			const f = filters.find((x) => x.id === n.id);
			const i = f ? (f.parent ? up(f.parent) : undefined) : up(n.id);
			if (i !== undefined) of[n.id] = i;
		}
		return { svgs: window.PREVIEW_ICONS.svgs, of };
	};
	const iconsOn = () => !!window.PREVIEW_ICONS && new URLSearchParams(location.search).get("icons") !== "0";
	// As core::DisplayCategoryChoices: each fit's choices, then the filters that fit it (by the group they show under: weapons
	// on a rack, armor on a mannequin, books on a shelf; one under no group, by name alone, fits any).
	const fitRoot = { rack: "weapons", mannequin: "armor", bookshelf: "books" };
	const syncDisplayChoices = () => {
		for (const [fit, list] of Object.entries(displays.choices)) {
			const root = fitRoot[fit.split(":")[0]];
			displays.choices[fit] = [...list.filter((c) => !/^user\./.test(c.pattern)),
				...filters.filter((f) => !f.parent || f.parent === root).map((f) => ({ pattern: f.id, label: f.name }))];
		}
	};
	// As HomeRegistry::FilterUses (core FilterUsage, DESIGN §7.3): where each filter is used, worked out afresh on every push
	// from this home's containers, displays and keep rules, another home's layout file (Whitepeak, not loaded: its
	// Strongbox takes Journals Only) and the keep rules for every home. Journals Only: three places in two homes; Notes Only:
	// every home's keep rules alone; Scrolls Only: nothing; Keepsakes: one container here.
	const elsewhere = [{ filter: "user.journals-only", kind: "container", name: "Strongbox", home: "Whitepeak" }];
	const named = (p) => { const id = String(p ?? "").replace(/\.\*$/, ""); return /^user\.[^*]+$/.test(id) ? id : null; };
	const keepIds = (k) => new Set([...(k?.always ?? []), ...(k?.never ?? []), ...(k?.restock ?? [])].map((e) => named(typeof e === "string" ? e : e.category)).filter(Boolean));
	const syncUses = () => {
		const uses = [];
		for (const c of home.containers) for (const id of new Set((c.patterns ?? []).map(named).filter(Boolean))) uses.push({ filter: id, kind: c.sell ? "sell" : "container", name: c.label, home: home.name, here: true, ref: c.ref });
		for (const d of displays.rows) for (const id of new Set((d.categories ?? []).map(named).filter(Boolean))) uses.push({ filter: id, kind: "display", name: d.name, home: home.name, here: true, ref: d.ref });
		for (const id of keepIds(home.keep)) uses.push({ filter: id, kind: "keep", home: home.name, here: true });
		uses.push(...elsewhere);
		for (const id of keepIds(global.globalKeep)) uses.push({ filter: id, kind: "everyHome" });
		for (const f of home.filters) f.uses = uses.filter((u) => u.filter === f.id).map(({ filter, ...u }) => u);
	};
	const syncFilters = (resend) => {
		home.filters = filters.map((f) => ({ id: f.id, name: f.name, ...(f.parent ? { parent: f.parent } : {}), spec: f.spec }));
		syncUses();
		home.categories = treeWithFilters();
		syncDisplayChoices();
		if (resend && iconsOn()) deliver({ t: "icons", data: iconsNow() });  // as FilterIconsAfter: Host::IconsChanged
	};
	syncFilters();

	// As PrismaJson: the kind icon a display's mark floats (overlay::MarkIconKey: a glass case's slot the case's).
	for (const x of displays.rows) x.markIcon = x.caseRef ? "case" : x.kind;
	const deliver = (m) => window.dovaReceive(JSON.stringify(m));
	const push = () => { home.serial++; syncUses(); deliver({ t: "home", data: home }); deliver({ t: "displays", data: displays }); };
	const row = (ref) => home.containers.find((r) => r.ref === ref);
	const drow = (ref) => displays.rows.find((r) => r.ref === ref);
	// As Host::Toast: the text, the icon of what it is about, failed (the warning mark) or idle (nothing done: the icon dimmed).
	const say = (text, icon, { failed = false, idle = false } = {}) => deliver({ t: "toast", text, icon, failed, idle });
	// A keep block holds a rule of its own (core::KeepConfig::HasRules).
	const keepRules = (k) => !!k && ["always", "never", "restock", "quotas", "rules"].some((x) => k[x]?.length);

	// As DisplaysModel: Uniques only (32) uses every unique display the setup does not list (`auto`), and Use all leaves them out.
	const syncUniques = () => {
		const uniques = !!((displays.homeFill ?? displays.globalFill) & 32);
		for (const x of displays.rows) {
			if (x.unique && !x.listed) Object.assign(x, { used: uniques, auto: uniques });
		}
		for (const k of displays.kinds) {
			k.unlisted = displays.rows.filter((x) => !x.listed && !x.auto && !x.caseRef && x.kind === k.kind && !x.plaque).map((x) => x.ref)
				.concat(k.kind === "case" ? displays.rows.filter((x) => x.caseRef && !x.listed).map((x) => x.ref) : [])
				.concat(k.kind === "rack" ? displays.rows.filter((x) => x.plaque && !x.listed).flatMap((x) => x.slots) : []);
			k.unlistedCount = displays.rows.filter((x) => !x.listed && !x.auto && (k.kind === "case" ? x.kind === "case" || x.caseRef : x.kind === k.kind && !x.caseRef)).length;
		}
	};

	// The fake plugin: enough of the Controller to see the cards react.
	window.dovaSend = (text) => {
		const m = JSON.parse(text);
		console.log("dovaSend", m);
		const log = document.getElementById("log");
		if (log) log.textContent = text;
		if (m.t === "layout") { try { localStorage.setItem("dovaLayout", JSON.stringify(m.layout)); } catch (e) { /* a file:// page may have none */ } return; }
		if (m.t === "refresh" && m.what === "sets") {
			sets.all = !!m.all;
			sets.serial += 1;
			deliver({ t: "sets", data: { ...sets, sets: m.all ? [...sets.sets, ...unowned] : sets.sets } });
			return;
		}
		if (m.t !== "act") return;
		const r = row(m.ref);
		const d = drow(m.ref);
		switch (m.a) {
		case "toggleCategory": { const i = r.patterns.indexOf(m.pattern); i >= 0 ? r.patterns.splice(i, 1) : r.patterns.push(m.pattern); r.managed = true; break; }
		// The category picker's ✓ (Controller::ChangeCategories): the whole draft at once.
		case "changeCategories": r.patterns = [...r.patterns.filter((p) => !m.remove.includes(p)), ...m.add.filter((p) => !r.patterns.includes(p))]; r.managed = true; break;
		case "setIgnored": r.ignored = m.on; r.managed = true; break;
		case "previewFilter": {
			const taken = homeItems.filter((i) => filterTakes(m.filter, i));
			const out = { t: "filterPreview", seq: m.seq, items: taken.length, names: taken.slice(0, 3).map((i) => i.name) };
			// The backtest (SortEngine::PreviewFilter with a container): where each stack is and whether a learned or hand-set
			// route keeps it there. Never moves anything.
			if (m.ref) {
				const of = window.PREVIEW_ICONS?.of ?? {};
				const iconOf = (cat) => { for (let id = cat; id; id = id.includes(".") ? id.slice(0, id.lastIndexOf(".")) : "") if (of[id] !== undefined) return of[id]; return -1; };
				const where = ["", "Chest", "", "End Table", "", "Satchel"].filter((w) => w !== r?.label);  // never the container itself
				const lines = taken.map((i, n) => {
					const line = { name: i.name, count: 1 + (n % 3), icon: iconOf(categoryOf(i)) };
					if (i.plugin === "Dawnguard.esm") return { ...line, from: "Bookshelf", comes: false, why: "Learned: stays in Bookshelf", beats: true };
					if (i.enchanted) return { ...line, from: "Weapon Rack", comes: false, why: "Set by hand: stays in Weapon Rack", beats: false };
					return { ...line, from: where[n % where.length], comes: true };
				});
				Object.assign(out, { icons: window.PREVIEW_ICONS?.svgs ?? [], lines, comes: lines.filter((l) => l.comes).length, stays: lines.filter((l) => !l.comes).length, more: 0 });
			}
			deliver(out);
			return;
		}
		case "saveFilter": {
			const spec = m.filter;
			// As core::FilterParent: the group of the first Category is row ("books.notes" > "books"), else of the first Record type.
			const rows = spec.groups.flatMap((g) => g.conditions);
			const category = rows.find((c) => c.field === "category" && c.op === "is");
			const type = rows.find((c) => c.field === "type" && c.op === "is");
			const old = filters.find((f) => f.id === spec.id);
			let id = spec.id;
			if (!old) { id = "user." + slug(spec.name); for (let n = 2; filters.some((f) => f.id === id); n++) id = `user.${slug(spec.name)}-${n}`; }
			const f = { id, name: spec.name, parent: category ? category.value.split(",")[0].split(".")[0] : type ? filterRoots[type.value] : undefined, spec: { ...spec, id } };
			if (old) filters.splice(filters.indexOf(old), 1, f); else filters.push(f);
			if (!old && r) {
				r.patterns.push(id);
				r.managed = true;
				if (m.enableStorage) { r.sell = false; r.ignored = false; }
			}
			syncFilters(true);
			break;
		}
		// As Controller::DeleteFilter: only once nothing uses it (the page offers it only then); nothing is unbound.
		case "deleteFilter": {
			const used = home.filters.find((f) => f.id === m.id)?.uses?.length ?? 0;
			if (used) { say(`Filter not deleted: used in ${used} ${used === 1 ? "place" : "places"}`, "warn", { failed: true }); break; }
			const i = filters.findIndex((f) => f.id === m.id);
			if (i >= 0) filters.splice(i, 1);
			syncFilters(true);
			break;
		}
		// As Controller::RemoveFilterUse: the filter off this container or display only.
		case "removeFilterUse": {
			const strip = (list) => list.filter((p) => named(p) !== m.id);
			if (r) { r.patterns = strip(r.patterns); r.managed = true; } else if (d) d.categories = strip(d.categories);
			break;
		}
		case "restoreFilters": delete home.filtersProblem; delete home.filtersBackup; say("Filters restored", "restore"); break;
		case "setSell": r.sell = m.on; if (m.on) { r.ignored = false; } r.managed = true; break;
		case "makeMaster": {
			// As Controller::MakeMaster: the new master's binding, learned items and declined suggestions go.
			const old = home.containers[home.masterRow];
			old.master = false; old.managed = !!(old.patterns.length || old.sell || old.ignored);
			Object.assign(r, { master: true, managed: true, patterns: [], learned: 0, forms: 0, sell: false, ignored: false, declined: [] });
			delete r.learnedText; delete r.learnedBy; delete r.suggestion;
			home.masterRow = home.containers.indexOf(r);
			break;
		}
		case "setLabel": r.label = m.label || r.gameName; break;
		case "acceptSuggestion": r.patterns.push(m.category); delete r.suggestion; say(`${r.label} now takes Ingredients`, "add"); break;
		case "declineSuggestion": delete r.suggestion; break;
		case "removeLearned":
		case "forgetStale":
		case "forgetLearned": {
			const discard = (l) => m.a === "removeLearned" ? l.item === m.item : m.a === "forgetStale" ? l.unused : l.container === m.ref;
			const changed = new Set(home.learned.filter(discard).map((l) => l.container));
			home.learned = home.learned.filter((l) => !discard(l));
			for (const c of home.containers.filter((c) => changed.has(c.ref))) {
				const left = home.learned.filter((l) => l.container === c.ref);
				c.learned = left.length;
				c.learnedText = left.map((l) => l.name).join(", ");
			}
			break;
		}
		case "recoverContents":
			if (r.recoverable === m.count && r.recoverable > 0) {
				say(`Recovered ${m.count} ${m.count === 1 ? "item" : "items"} to your inventory`, "retrieve");
				delete r.recoverable;
			}
			break;
		case "remove": Object.assign(r, { managed: false, ignored: false, sell: false, patterns: [], learned: 0, forms: 0 }); delete r.suggestion; delete r.recoverable; break;
		// Remove from setup's Empty to master (Controller::RemoveContainerToMaster): the items go first, then the binding.
		case "removeToMaster": {
			const master = home.containers[home.masterRow];
			say(`Sent ${r.items} ${r.items === 1 ? "item" : "items"} to ${master.label}`, "deposit");
			Object.assign(r, { managed: false, ignored: false, sell: false, patterns: [], learned: 0, forms: 0, items: 0 }); delete r.suggestion; break;
		}
		case "op": say(m.op === "Deposit" ? "Deposited 34 items into 6 containers" : m.op === "SortAll" ? "Re-sorted 12 items into 3 containers" :
			m.op === "Restock" ? "Restocked 10 items" : `Retrieved 5 items from 2 containers`, { Deposit: "deposit", SortAll: "sort", Restock: "restock" }[m.op] ?? "retrieve"); break;
		// On forgets what it learned (Controller::SetDisplayUsed): auto-filled again.
		case "setDisplayUsed": if (m.on && d.learned) { delete d.learned; delete d.putBack; if (!d.only) delete d.pieces; say(`${d.name} is auto-filled again`, "fill"); }
			d.used = m.on; d.listed = true; d.ignored = !m.on; delete d.auto; syncUniques(); break;
		case "fillDisplay":
			// Put back (a learned display): what is on the player or in a container goes back on it.
			if (d.learned) { const back = d.pieces.filter((p) => p.state === "have"); back.forEach((p) => { p.state = "on"; delete p.where; });
				d.holdsNames = d.pieces.filter((p) => p.state === "on").map((p) => p.name); d.holds = d.holdsNames.join(", "); d.empty = false;
				say(back.length ? `Put ${back.length} item${back.length === 1 ? "" : "s"} back on ${d.name}` : `${d.name} holds everything you placed`, "fill"); break; }
			if (d.plaque) { Object.assign(d, { full: true, holds: "Iron Greatsword, Iron Shield, Steel Sword", holdsNames: ["Iron Greatsword", "Iron Shield", "Steel Sword"],
				holdsCategories: ["weapons.greatswords", "armor.shields", "weapons.swords"] }); say("Put 1 item on display", "fill"); break; }
			if (d.kind === "item") Object.assign(d, { full: true, empty: false, holds: d.madeFor[0] }); delete d.holdsNames; break;
		case "takeDown": Object.assign(d, { full: false, empty: true, holds: "" }); delete d.holdsNames; break;
		case "markDisplay": if (m.on) d.marked = true; else delete d.marked; break;
		case "toggleDisplayCategory": { if (d.kind === "mannequin") { d.set = undefined; d.setName = undefined; d.only = false; } const i = d.categories.indexOf(m.pattern); i >= 0 ? d.categories.splice(i, 1) : d.categories.push(m.pattern); break; }
		case "changeDisplayCategories": { if (d.kind === "mannequin") { d.set = undefined; d.setName = undefined; d.only = false; } d.categories = [...d.categories.filter((p) => !m.remove.includes(p)), ...m.add.filter((p) => !d.categories.includes(p))]; break; }
		case "chooseSet": { const s = [...sets.sets, ...unowned].find((x) => x.id === m.set); d.set = m.set ?? undefined; d.setName = s ? s.name : "Auto"; d.only = !!s; if (s) { d.categories = []; d.madeFor = []; } break; }
		case "rememberOutfit": {
			d.set = undefined; d.setName = undefined; d.only = true; d.categories = []; d.madeFor = d.holdsNames ?? (d.holds ?? "").split(", ").filter(Boolean); d.custom = false;
			const same = displays.outfits.find((o) => o.pieces.length === d.madeFor.length && o.pieces.every((p) => d.madeFor.includes(p)));
			d.outfit = same?.id; d.outfitName = same?.name;
			say(`${d.name} outfit kept (${d.madeFor.length} pieces)`, "remember");
			break;
		}
		// Saved outfits (core/Outfit.h): as Controller::SaveMannequinOutfit, UseOutfit (then Redress), RenameOutfit, DeleteOutfit.
		case "saveOutfit": {
			const id = m.name.toLowerCase().replace(/[^a-z0-9]+/g, "-").replace(/^-|-$/g, "") || "outfit";
			const pieces = d.holdsNames ?? [];
			displays.outfits.push({ id, name: m.name, pieces });
			Object.assign(d, { set: undefined, setName: "Auto", only: true, categories: [], madeFor: pieces, outfit: id, outfitName: m.name, custom: false });
			say(`Saved outfit ${m.name} (${pieces.length} pieces)`, "remember");
			break;
		}
		case "useOutfit": {
			const o = displays.outfits.find((x) => x.id === m.id);
			const auto = ((displays.homeFill ?? displays.globalFill) & 2) && !((displays.homeManualFill ?? displays.globalManualFill) & 2);
			Object.assign(d, { set: undefined, setName: "Auto", only: true, categories: [], madeFor: o.pieces, outfit: o.id, outfitName: o.name, custom: false });
			if (auto) Object.assign(d, { holdsNames: o.pieces, holds: o.pieces.join(", "), holdsIcons: o.pieces.map((_, i) => i % 4),
				holdsCategories: o.pieces.map(() => "armor.heavy"), empty: false, full: true });
			say(auto ? `${d.name} wears ${o.name}` : `${d.name} outfit set to ${o.name}`, "dress");
			break;
		}
		case "renameOutfit": {
			const o = displays.outfits.find((x) => x.id === m.id);
			o.name = m.name;
			for (const x of displays.rows) if (x.outfit === o.id) x.outfitName = m.name;
			break;
		}
		case "deleteOutfit": {
			const o = displays.outfits.find((x) => x.id === m.id);
			displays.outfits = displays.outfits.filter((x) => x !== o);
			for (const x of displays.rows) if (x.outfit === o.id) { delete x.outfit; delete x.outfitName; }
			say(`Deleted outfit ${o.name}`, "remove");
			break;
		}
		case "restoreOutfits": delete displays.outfitsProblem; delete displays.outfitsBackup; break;
		case "redress":
			// Piece by piece: what is on the player or in a container goes on; a missing piece stays missing.
			if (d.pieces?.length) { d.pieces.forEach((p) => { if (p.state === "have") { p.state = "on"; delete p.where; } });
				const on = d.pieces.filter((p) => p.state === "on"); Object.assign(d, { holdsNames: on.map((p) => p.name), holds: on.map((p) => p.name).join(", "), holdsIcons: on.map((p) => p.icon), empty: !on.length, custom: false });
				say(`${d.name} redressed`, "dress"); break; }
			if (d.only && d.madeFor?.length) Object.assign(d, { holdsNames: d.madeFor, holds: d.madeFor.join(", "), holdsIcons: d.madeFor.map((_, i) => i % 4), custom: false }); say(`${d.name} redressed`, "dress"); break;
		case "stashArmor": Object.assign(d, { holdsNames: undefined, holds: "", empty: true, full: false, custom: false }); say("Stashed pieces from mannequin into 2 containers", "deposit"); break;
		case "setFillDisplays": displays.homeFill = m.fill ?? null; displays.homeManualFill = m.manualFill ?? null; syncUniques(); break;
		case "clearMode": d.only = false; break;
		case "applySettings": {
			for (const [sec, kv] of Object.entries(m.settings)) Object.assign(global.settings[sec], kv);
			deliver({ t: "global", data: global });
			if (m.settings?.sorting && ("fillDisplays" in m.settings.sorting || "manualFill" in m.settings.sorting)) {
				displays.globalFill = global.settings.sorting.fillDisplays;
				displays.globalManualFill = global.settings.sorting.manualFill;
				syncUniques(); push();
			}
			if (m.settings?.ui && "matchGameUI" in m.settings.ui) {
				deliver({ t: "theme", data: m.settings.ui.matchGameUI ? activeThemeData : { enabled: false } });
			}
			return;
		}
		case "resetSettings": say("Settings reset", "reset"); return;
		case "exportTemplate": say(`Saved as template "${m.name}"`, "share"); break;
		// As Controller::SetKeep / SetGlobalKeep: a save that drops every rule of its own needs `clear` (the player removed
		// the last one), else it is refused and the rules stay (core::KeepDropsAllRules).
		case "setGlobalKeep":
			if (!m.clear && keepRules(global.globalKeep) && !keepRules(m.keep)) { say("Default keep rules not changed", "warn"); break; }
			global.globalKeep = m.keep; home.globalKeep = m.keep; deliver({ t: "global", data: global }); break;
		case "setKeep":
			if (!m.clear && keepRules(home.keep) && !keepRules(m.keep)) { say("Keep rules not changed", "warn"); break; }
			home.keep = m.keep ?? undefined; break;
		case "setDoorRestock": {
			// As SetDoorRestock: a mark adds or changes the door's entry, Automatic takes it off.
			const name = Object.values(fixtures).find((f) => f.kind === "door" && f.ref === m.ref)?.name ?? m.ref;
			const doors = (home.doors ?? []).filter((x) => x.ref !== m.ref);
			if (m.mark !== "auto") doors.push({ ref: m.ref, name, mark: m.mark });
			if (doors.length) home.doors = doors; else delete home.doors;
			break;
		}
		case "renameArea": home.areas.find((a) => a.cell === m.area).name = m.label; break;
		case "removeArea": home.areas = home.areas.filter((a) => a.cell !== m.area); break;
		case "sellNow":
			if (!global.settings.selling.confirm) { say("Sold 14 items for 862 gold", "sell"); break; }
			deliver({ t: "ask", id: 1, text: "Sell 14 items for 862 gold?\nIron Dagger x5, Tankard x3 +4 more", buttons: ["Sell", "Look inside", "Cancel"], alone: false }); return;
		default: say(`${m.a}`, "info"); break;
		}
		push();
	};

	const fixtures = {
		container: { kind: "container", cell: home.cell, ref: "Skyrim.esm|0x000A0002", name: "End Table" },
		unmanaged: { kind: "container", cell: home.cell, ref: "Skyrim.esm|0x000A0006", name: "Barrel" },
		unavailable: { kind: "container", cell: home.cell, ref: "Skyrim.esm|0x000A0008", name: "Knapsack" },
		home: { kind: "home", cell: home.cell, ref: "Skyrim.esm|0x000A0001", name: "Chest", restock: true },
		// The same home with no quota marked Restock: the card's Restock row dimmed, opening the keep rules.
		homeNoRestock: { kind: "home", cell: home.cell, ref: "Skyrim.esm|0x000A0001", name: "Chest", restock: false },
		setup: { kind: "setup", cell: home.cell, ref: "Skyrim.esm|0x000A0001", name: "Chest" },
		display: { kind: "display", cell: home.cell, ref: "Skyrim.esm|0x000B0001", name: "Weapon Rack", displayKind: "rack", used: true, categories: ["weapons.swords"],
			choices: displays.choices["rack:1:1"] },
		plaque: { kind: "display", cell: home.cell, ref: "Skyrim.esm|0x000B0004", name: "Dragon Claw Plaque", displayKind: "item", used: true },
		shieldPlaque: { kind: "display", cell: home.cell, ref: "Skyrim.esm|0x00102A36", name: "Shield Plaque (by the bedroom end table)", displayKind: "rack", plaque: true,
			used: true, categories: [] },
		bookshelf: { kind: "display", cell: home.cell, ref: "Skyrim.esm|0x000B0005", name: "Bookshelf", displayKind: "bookshelf", used: true },
		bookshelfOne: { kind: "display", cell: home.cell, ref: "Skyrim.esm|0x000B000A", name: "Book Shelf 2", displayKind: "bookshelf", used: true },
		mannequin: { kind: "mannequin", cell: home.cell, ref: "Skyrim.esm|0x000B0003", name: "Mannequin", displayKind: "mannequin", used: true, hasSet: true, set: "Ebony" },
		// Outfit mode, dressed by hand since (Custom), and one with Auto-fill off.
		mannequinCustom: { kind: "mannequin", cell: home.cell, ref: "Skyrim.esm|0x000B0013", name: "Mannequin 1", displayKind: "mannequin", used: true, outfit: 4, wearing: true },
		mannequinOff: { kind: "mannequin", cell: home.cell, ref: "Skyrim.esm|0x000B0014", name: "Mannequin 2", displayKind: "mannequin", used: false, wearing: true },
		// Its own outfit of seven pieces, piece by piece (some on it, on you, in a chest, missing); the user's four unowned
		// pieces; a mannequin and a bookshelf learned (placed by hand).
		mannequinOutfit: { kind: "mannequin", cell: home.cell, ref: "Skyrim.esm|0x000B0015", name: "Mannequin 3", displayKind: "mannequin", used: true, outfit: 7, wearing: true },
		mannequinMissing: { kind: "mannequin", cell: home.cell, ref: "Skyrim.esm|0x000B0016", name: "Mannequin 4", displayKind: "mannequin", used: true, outfit: 4, wearing: false },
		mannequinLearned: { kind: "mannequin", cell: home.cell, ref: "Skyrim.esm|0x000B0018", name: "Mannequin 5", displayKind: "mannequin", used: true, learned: true, wearing: true },
		shelfLearned: { kind: "display", cell: home.cell, ref: "Skyrim.esm|0x000B0017", name: "Book Shelf 3", displayKind: "bookshelf", used: true, learned: true },
		// A door of the home (DESIGN §8.7): a load door is named where it leads; `restocks`: a keep quota restocks here.
		door: { kind: "door", cell: home.cell, ref: "Skyrim.esm|0x0001A6F5", name: "Whiterun", load: true, restocks: true },
		doorPlain: { kind: "door", cell: home.cell, ref: "Skyrim.esm|0x0001A6F6", name: "Door", load: false, restocks: false },
		area: { kind: "area", cell: 0x1234, name: "Breezehome Grounds", home: "Breezehome" },
		partOf: { kind: "partOf", cell: 0x1234, name: "Lakeview Cellar", template: "Lakeview Manor" },
		manager: { kind: "manager", cell: home.cell },
		settings: { kind: "settings", cell: 0 },
		// The search chord over the game (docs/PRISMA-UI.md §4.5): in the home, and outside a home you set up (Settings alone).
		spotlight: { kind: "spotlight", cell: home.cell },
		spotlightOutside: { kind: "spotlight", cell: 0 },
	};

	const themes = {
		default: { enabled: false },
		nordic: {
			enabled: true,
			colors: {
				isLight: false, bg: "rgba(0, 0, 0, 0.90)", bg1: "#0a0a0a", bg2: "#161616", bg3: "#242424",
				line: "#4a4a4a", text: "#e6e6e6", muted: "#9e9e9e", dim: "#707070", accent: "#ffffff",
				onAccent: "#000000", onAccentMuted: "#474747", onAccentLine: "#8c8c8c", warn: "#e0b04a", err: "#d9634c", scrim: "rgba(0, 0, 0, 0.45)",
			},
			font: { family: "Georgia, serif", scale: 1.0 },
		},
		dragonborn: {
			enabled: true,
			colors: {
				isLight: false, bg: "rgba(22, 18, 13, 0.94)", bg1: "#1f1912", bg2: "#2c2419", bg3: "#3a2f21",
				line: "#69563c", text: "#ece2d0", muted: "#b6a58b", dim: "#87775f", accent: "#e0c07d",
				onAccent: "#16110a", onAccentMuted: "#4f402a", onAccentLine: "#88714a", warn: "#e8b954", err: "#e06e55", scrim: "rgba(0, 0, 0, 0.45)",
			},
			font: { family: "Palatino Linotype, Book Antiqua, serif", scale: 1.0 },
		},
		dearDiary: {
			enabled: true,
			colors: {
				isLight: true, bg: "rgba(235, 224, 201, 0.96)", bg1: "#dfd1b4", bg2: "#d2c09d", bg3: "#c3ae86",
				line: "#877355", text: "#261d13", muted: "#584631", dim: "#78644c", accent: "#4e2a1b",
				onAccent: "#f5eee0", onAccentMuted: "#c7b9a8", onAccentLine: "#988473", warn: "#613c07", err: "#812017", scrim: "rgba(18, 14, 10, 0.42)",
			},
			font: { family: "Georgia, serif", scale: 1.0 },
		},
		dearDiaryDark: {
			enabled: true,
			colors: {
				isLight: false, bg: "rgba(24, 21, 18, 0.94)", bg1: "#211d19", bg2: "#2e2822", bg3: "#3b342c",
				line: "#5e5347", text: "#e6dccb", muted: "#aba08e", dim: "#7d7364", accent: "#d6b884",
				onAccent: "#171410", onAccentMuted: "#4d4231", onAccentLine: "#827054", warn: "#e0b04a", err: "#d9634c", scrim: "rgba(0, 0, 0, 0.45)",
			},
			font: { family: "Georgia, serif", scale: 1.0 },
		},
		vanilla: {
			enabled: true,
			colors: {
				isLight: false, bg: "rgba(10, 10, 10, 0.92)", bg1: "#121212", bg2: "#202020", bg3: "#2d2d2d",
				line: "#525252", text: "#e0e0e0", muted: "#a3a3a3", dim: "#737373", accent: "#ffffff",
				onAccent: "#0f0f0f", onAccentMuted: "#525252", onAccentLine: "#949494", warn: "#e0b04a", err: "#d9634c", scrim: "rgba(0, 0, 0, 0.45)",
			},
			font: { family: "Arial Narrow, sans-serif", scale: 1.04 },
		},
	};
	// The player's button art (docs/PRISMA-UI.md §4.5): SkyUI's, or that of a skin replacing it (keyart.js); ?keyart=0 has none.
	const keyArtFor = (id) => (new URLSearchParams(location.search).get("keyart") === "0" ? {}
		: window.PREVIEW_KEYART?.[id === "nordic" || id === "dragonborn" ? id : "skyui"] ?? {});
	global.keyArt = keyArtFor("default");
	let activeThemeData = themes.default;
	window.previewTheme = (id) => {
		activeThemeData = themes[id] ?? themes.default;
		global.settings.ui.matchGameUI = id !== "default";
		global.keyArt = keyArtFor(id);
		deliver({ t: "global", data: global });
		deliver({ t: "theme", data: activeThemeData });
	};

	window.previewOpen = (name) => {
		if (name === "ask") {
			deliver({ t: "ask", id: 7, text: "Send all Ingredients to End Table?", buttons: ["Yes", "No"], alone: true });
			return;
		}
		const setup = name === "setup" || name === "spotlightOutside";
		home.enabled = !setup;
		if (name === "home" || name === "homeNoRestock") {
			home.keep = { inherit: true, always: ["alchemy.potions", ...(name === "home" ? [] : [{ category: "ammo.arrows", count: 50 }])], ...(name === "home" ? { restock: [{ category: "ammo.arrows", count: 50 }] } : {}) };
		}
		push();
		deliver({ t: "sets", data: sets });
		deliver({ t: "global", data: global });
		deliver({ t: "open", ctx: fixtures[name] });
	};

	// A home whose setup uses categories this load order cannot fill (core/CategoryIssues.h), as PrismaJson sends it: the
	// Home tab's lines, the warned chips and keep rules, the templates' notes and their question, and the banner over the
	// game (closed menu). Every kind: a missing mod, a missing filter, an unknown category. Call it before previewOpen.
	window.previewIssues = () => {
		const ocf = "Object Categorization Framework";
		const message = (subject, rest) => `The active Dova Stash ${subject} uses ${rest}`;
		const mod = `${ocf}, which is currently not installed - some items will fall back to broader containers, and some Keep/Restock rules will not apply (items may be deposited instead of kept)!`;
		home.categoryIssues = [
			{ kind: "mod", modName: ocf, shortNote: `Uses ${ocf} (not installed)`, message: message("setup", mod) },
			{ kind: "filter", shortNote: "Uses missing custom filter (heirlooms)", message: message("setup", "a missing custom filter (heirlooms) - not all items will be sorted!") },
			{ kind: "unknown", shortNote: "Uses unknown category (weapons.lances)", message: message("setup", "an unknown category (weapons.lances) - not all items will be sorted!") },
		];
		const needs = { kind: "mod", modName: ocf, reason: `Needs ${ocf} (OCF.esp) — matches nothing until installed` };
		home.unresolved = {
			"alchemy.food.alcohol": { ...needs, name: "Alcohol" }, "armor.jewelry.accessories": { ...needs, name: "Earrings, bracelets & brooches" },
			"user.heirlooms": { kind: "filter", reason: "This custom filter is missing — matches nothing until recreated or restored" },
			"weapons.lances": { kind: "unknown", reason: "Unknown category — matches nothing in this load order" },
		};
		row("Skyrim.esm|0x000A0002").patterns = ["alchemy.potions", "alchemy.food.alcohol", "armor.jewelry.accessories", "user.heirlooms", "weapons.lances"];
		home.keep = { inherit: true, always: ["alchemy.potions", "alchemy.food.alcohol"], never: ["armor.jewelry.accessories"], restock: [{ category: "alchemy.food.alcohol", count: 5 }] };
		for (const t of home.templates) Object.assign(t, { warnings: [home.categoryIssues[0].shortNote], warningDetail: message("template", mod) });
		deliver({ t: "banner", data: { signature: "preview", home: home.name, lines: home.categoryIssues.map((i) => i.message), hotkey: { code: 37, name: "K" }, gamepadHotkey: -1 } });
		push();
	};

	let layout = {};
	try { layout = JSON.parse(localStorage.getItem("dovaLayout") || "{}"); } catch (e) { /* none saved */ }
	deliver({ t: "init", version: "1.1.0-dev", hotkey: { code: 37, name: "K" }, gamepadHotkey: -1, layout,
		quick: { modifier: 37, quickDeposit: 2, quickSortAll: 3, quickRestock: 4, quickOpenMaster: 5, quickSell: 6, quickSearch: 33 } });
	// Once per page load, as the plugin sends them (?icons=0 shows the dots the page falls back to).
	if (iconsOn()) deliver({ t: "icons", data: iconsNow() });
	// Every kind of notice the plugin sends (Controller::Notify, docs/PRISMA-UI.md §4.3), as the toast shows it: the icon and
	// [text, outcome]. window.previewNotices(from, count) shows `count` of them (3 at most stay up), from `from`.
	window.PREVIEW_NOTICES = [
		["deposit", "Deposited 34 items into 6 containers, restocked 4"], ["deposit", "Nothing to deposit", "idle"],
		["deposit", "Nothing deposited (3 items left: visit Cellar first)", "idle"], ["sort", "Sorted 12 items into 3 containers"],
		["sort", "Everything is already in place", "idle"], ["retrieve", "Retrieved 5 items from 2 containers"],
		["retrieve", "Nothing to retrieve", "idle"], ["restock", "Restocked 10 items"], ["restock", "Nothing to restock", "idle"],
		["restock", "No restock targets here", "idle"], ["retrieve", "34 materials at hand"], ["deposit", "Put 20 back"],
		["sell", "Sold 14 items for 862 gold"], ["sell", "Nothing to sell (3 stay: quest items)", "idle"], ["sell", "Strongbox is now the sell chest"],
		["off", "Strongbox is no longer the sell chest"], ["undo", "Bought back 14 items for 862 gold"], ["master", "Large chest is now the master container"],
		["template", "Breezehome is set up (press K)"], ["template", "Breezehome setup may not fit (press K)"],
		["template", "Part of Tundra Homestead; set it up in its main room"], ["home", "Press K at a container to set up Breezehome"],
		["restore", "A saved setup for Breezehome can be restored (press K)"], ["reset", "Breezehome reset (setup backed up)"],
		["add", "Cellar is now part of Lakeview Manor"], ["remove", "Cellar is no longer part of Lakeview Manor"], ["rename", "Renamed to \"Weapons\""],
		["add", "Barrel now takes Ingredients"], ["remove", "Chest removed (what's inside stays)"], ["off", "Chest is now ignored"],
		["remember", "Iron Sword now goes to Weapons chest. K: undo"], ["undo", "Undone, Iron Sword is not learned"],
		["remove", "Forgot 3 learned items for Chest"], ["remove", "Nothing to forget", "idle"], ["fill", "Put 3 items on display"],
		["fill", "Weapon rack is used now"], ["off", "Weapon rack won't be filled anymore"], ["fill", "Weapon rack is full", "idle"],
		["fill", "Only weapon racks and mannequins are filled here"], ["dress", "Mannequin wears Ebony Armor"],
		["dress", "Nothing you have or store fits Mannequin", "idle"], ["deposit", "Stashed 4 pieces from mannequin into 2 containers"],
		["remember", "Mannequin outfit learned (4 pieces). K: undo"], ["hide", "Dragonborn Breezehome removed from this home"],
		["done", "Keep rules saved"], ["share", "Saved as template \"My Breezehome\""], ["warn", "Weapons chest was not loaded; its entry is kept"],
		["warn", "No master container here", "failed"], ["warn", "This home's setup file is broken (see DovaStash.log)", "failed"],
		["warn", "You are no longer in that home", "failed"],
	];
	window.previewNotices = (from = 0, count = 3) => {
		for (const [icon, text, how] of window.PREVIEW_NOTICES.slice(from, from + count)) say(text, icon, { failed: how === "failed", idle: how === "idle" });
	};
	say("Deposited 34 items into 6 containers", "deposit");
	// ?ultralight=1 is the game's browser: Ultralight leaves KeyboardEvent.code empty (2: keyCode too, so the page goes by
	// the key's character; a key without one, as Backquote, then only by `held`). The plugin's input sink sends the hotkey
	// and the quick-key modifier as `held` (Host::HeldKey); here the real code stands in for it, a moment later.
	const ultra = Number(new URLSearchParams(location.search).get("ultralight") ?? 0);
	if (ultra) {
		const realCode = Object.getOwnPropertyDescriptor(KeyboardEvent.prototype, "code").get;
		Object.defineProperty(KeyboardEvent.prototype, "code", { configurable: true, get() { return ""; } });
		if (ultra > 1) Object.defineProperty(KeyboardEvent.prototype, "keyCode", { configurable: true, get() { return 0; } });
		const heldKey = (e) => {
			const input = store.global?.settings?.input;
			const dx = CODE_DX[realCode.call(e)];
			if (!store.open || !input || dx == null || e.repeat) return;
			if (dx === input.hotkey || dx === (input.quickModifier === -2 ? input.hotkey : input.quickModifier)) {
				setTimeout(() => deliver({ t: "held", code: dx, down: e.type === "keydown" }));
			}
		};
		window.addEventListener("keydown", heldKey, true);
		window.addEventListener("keyup", heldKey, true);
	}
	const start = new URLSearchParams(location.search).get("card") ?? "container";
	window.previewOpen(start);
})();
