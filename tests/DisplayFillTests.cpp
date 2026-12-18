// Which displays a home fills (DESIGN §8.4): the global [Sorting] iAutoFillDisplays, or the home's own "autoFill" (layouts
// and templates). One switch per kind of display, each display under exactly one: the uniques (an item plaque or a scripted
// case expecting its items), then weapon racks, mannequins, item plaques and display cases not made for specific items, and
// bookshelves. Uniques are used in every home without a setup entry; the other kinds fill the displays the setup uses.

#include <catch2/catch_test_macros.hpp>

#include "TestHelpers.h"

using namespace dova::core;
using namespace dova::test;

namespace
{
	const FormRef kCell = Sk(0x165A7);

	TemplateCandidate Tpl()
	{
		TemplateCandidate t;
		t.source = "Templates/Vanilla/Breezehome.json";
		t.layout.name = "Breezehome";
		t.layout.version = "1.0.0";
		t.layout.requiredPlugins = { "Skyrim.esm" };
		t.layout.cell = kCell;
		t.layout.master = Sk(0xAAAAA);
		return t;
	}
}

TEST_CASE("Display fill switches: names, parsing and what each fills", "[displays][fill]")
{
	CHECK(DisplayFillName(DisplayFill::Off) == "Off");
	CHECK(DisplayFillName(DisplayFill::All) == "All");
	CHECK(DisplayFillName(DisplayFill::Uniques).empty());  // a set of switches like any other: written as ["unique"]
	CHECK(ParseDisplayFill("ALL") == DisplayFill::All);
	CHECK(ParseDisplayFill("off") == DisplayFill::Off);
	CHECK(ParseDisplayFill("Unique") == DisplayFill::Uniques);
	CHECK_FALSE(ParseDisplayFill("UniquesOnly"));  // the older mode's name: only the older key reads it (DisplayFillFromKinds)
	CHECK_FALSE(ParseDisplayFill("Uniques only"));
	CHECK_FALSE(ParseDisplayFill(""));
	// A kind's name is the switch of that kind alone.
	CHECK(ParseDisplayFill("Bookshelf") == DisplayFillOf(DisplayKind::Bookshelf));
	CHECK(DisplayFillName(DisplayFillOf(DisplayKind::Rack) | DisplayFillOf(DisplayKind::Bookshelf)).empty());
	CHECK(DisplayFillSwitchNames(DisplayFill::All) == std::vector<std::string_view>{ "rack", "mannequin", "item", "case", "bookshelf", "unique" });
	CHECK(DisplayFillSwitchNames(DisplayFill::Uniques | DisplayFillOf(DisplayKind::Rack)) == std::vector<std::string_view>{ "rack", "unique" });
	CHECK(DisplayFillSwitchNames(DisplayFill::Off).empty());
	// The INI's number (iAutoFillDisplays): bits 1 << kind, 32 for Uniques, 63 every switch.
	CHECK(static_cast<int>(DisplayFill::Off) == 0);
	CHECK(static_cast<int>(DisplayFill::Uniques) == 32);
	CHECK(static_cast<int>(DisplayFill::All) == 63);
	CHECK(kDisplayFillMask == 63);
	CHECK(DisplayFillBits(0xFF) == DisplayFill::All);
	CHECK(DisplayFillHas(DisplayFill::All, DisplayFill::Uniques | DisplayFillOf(DisplayKind::Rack)));
	CHECK_FALSE(DisplayFillHas(DisplayFill::Uniques, DisplayFill::Uniques | DisplayFillOf(DisplayKind::Rack)));

	// Every display goes by exactly one switch: Uniques for one made for specific items, else its fill kind's.
	for (const auto kind : { DisplayKind::Rack, DisplayKind::Mannequin, DisplayKind::Item, DisplayKind::Case, DisplayKind::Bookshelf }) {
		INFO(DisplayKindName(kind));
		CHECK(FillSwitchOf(kind, false) == DisplayFillOf(kind));
		CHECK(FillSwitchOf(kind, true) == DisplayFill::Uniques);
		for (const bool unique : { false, true }) {
			CHECK(DisplayFillTakes(DisplayFill::All, kind, unique));
			CHECK_FALSE(DisplayFillTakes(DisplayFill::Off, kind, unique));
			CHECK(DisplayFillTakes(FillSwitchOf(kind, unique), kind, unique));
		}
		// No overlap: a generic display ignores Uniques, a unique one ignores its kind's switch.
		CHECK(DisplayFillTakes(DisplayFillOf(kind), kind, false));
		CHECK_FALSE(DisplayFillTakes(DisplayFillOf(kind), kind, true));
		CHECK(DisplayFillTakes(DisplayFill::Uniques, kind, true));
		CHECK_FALSE(DisplayFillTakes(DisplayFill::Uniques, kind, false));
		CHECK(DisplayFillHasKind(DisplayFillOf(kind), kind));
		CHECK_FALSE(DisplayFillHasKind(DisplayFill::Uniques, kind));
	}
	const auto racksAndShelves = DisplayFillOf(DisplayKind::Rack) | DisplayFillOf(DisplayKind::Bookshelf);
	CHECK(DisplayFillTakes(racksAndShelves, DisplayKind::Rack, false));
	CHECK(DisplayFillTakes(racksAndShelves, DisplayKind::Bookshelf, false));
	CHECK_FALSE(DisplayFillTakes(racksAndShelves, DisplayKind::Mannequin, false));
	CHECK_FALSE(DisplayFillTakes(racksAndShelves, DisplayKind::Item, true));
	// A rack slot inside a glass display case goes by Display cases, and is never unique (it is a rack).
	CHECK(DisplayFillTakes(DisplayFillOf(DisplayKind::Case), FillKindOf(DisplayKind::Rack, true), IsUniqueDisplay(DisplayKind::Rack, 1)));
	CHECK_FALSE(DisplayFillTakes(DisplayFillOf(DisplayKind::Rack), FillKindOf(DisplayKind::Rack, true), false));
	CHECK_FALSE(DisplayFillTakes(DisplayFill::Uniques, FillKindOf(DisplayKind::Rack, true), IsUniqueDisplay(DisplayKind::Rack, 1)));
}

TEST_CASE("Older fill settings map to the same displays filled", "[displays][fill][migration]")
{
	// iFillDisplayKinds and the older "fillDisplays": bits 0-4 the kinds (the item plaque and display case bits covering the
	// uniques too), 32 Uniques only (a mode over them, the kinds beside it kept for when it was turned off).
	CHECK(DisplayFillFromKinds(31) == DisplayFill::All);    // every kind: every switch, Uniques included
	CHECK(DisplayFillFromKinds(0) == DisplayFill::Off);
	CHECK(DisplayFillFromKinds(32) == DisplayFill::Uniques);  // Uniques only: Uniques alone
	CHECK(DisplayFillFromKinds(63) == DisplayFill::Uniques);  // the kinds kept beside it never counted
	CHECK(DisplayFillFromKinds(32 | 1) == DisplayFill::Uniques);
	// Plaques and cases (1.0.0's "UniquesOnly"): those two kinds and Uniques.
	CHECK(DisplayFillFromKinds(4 | 8) == (DisplayFill::Uniques | DisplayFillOf(DisplayKind::Item) | DisplayFillOf(DisplayKind::Case)));
	// One of the two off: some uniques were not filled, and a switch never turns on what was off.
	CHECK(DisplayFillFromKinds(4) == DisplayFillOf(DisplayKind::Item));
	CHECK(DisplayFillFromKinds(8 | 16) == (DisplayFillOf(DisplayKind::Case) | DisplayFillOf(DisplayKind::Bookshelf)));
	CHECK(DisplayFillFromKinds(1 | 2 | 16) == (DisplayFillOf(DisplayKind::Rack) | DisplayFillOf(DisplayKind::Mannequin) | DisplayFillOf(DisplayKind::Bookshelf)));
	// iFillDisplays, before that: 0 off, 1 uniques only, 2 all.
	CHECK(DisplayFillFromLegacy(0) == DisplayFill::Off);
	CHECK(DisplayFillFromLegacy(1) == DisplayFill::Uniques);
	CHECK(DisplayFillFromLegacy(2) == DisplayFill::All);
	// Same displays filled: for every old number, each display that was filled while in use still is.
	for (int old = 0; old < 64; ++old) {
		const auto now = DisplayFillFromKinds(old);
		for (const auto kind : { DisplayKind::Rack, DisplayKind::Mannequin, DisplayKind::Item, DisplayKind::Case, DisplayKind::Bookshelf }) {
			for (const bool unique : { false, true }) {
				if (unique && !IsUniqueDisplay(kind, 1)) {
					continue;  // only item plaques and cases are ever unique
				}
				INFO(old << " " << DisplayKindName(kind) << (unique ? " unique" : ""));
				const bool before = (old & 32) ? unique : (old & (1 << static_cast<int>(kind))) != 0;
				const bool after = DisplayFillTakes(now, kind, unique);
				if (!unique || (old & 32) || (old & 12) == 12 || (old & 12) == 0) {
					CHECK(after == before);  // exact, except a unique under only one of plaques and cases
				} else {
					CHECK_FALSE(after);  // that one's uniques wait for the player to turn Uniques on
				}
			}
		}
	}
}

TEST_CASE("Every enabled display kind is used automatically, never one the player turned off", "[displays][fill][uniques]")
{
	// In use: listed and not ignored, whatever the switches.
	for (const auto fill : { DisplayFill::All, DisplayFill::Off, DisplayFill::Uniques }) {
		CHECK(DisplayInUse(fill, DisplayKind::Rack, false, true, false));
		CHECK(DisplayInUse(fill, DisplayKind::Item, true, true, false));
		CHECK_FALSE(DisplayInUse(fill, DisplayKind::Item, true, true, true));     // Auto-fill off (ignored) stays off, unique or not
		CHECK_FALSE(DisplayInUse(fill, DisplayKind::Rack, false, true, true));    // Auto-fill off (ignored) stays off for racks too
		CHECK_FALSE(DisplayAutoUsed(fill, DisplayKind::Item, true, true));        // listed: the setup's entry decides
		CHECK_FALSE(DisplayAutoUsed(fill, DisplayKind::Rack, false, true));       // listed: the setup's entry decides
	}
	// Not listed: every kind whose switch is on is used automatically.
	CHECK(DisplayInUse(DisplayFill::Uniques, DisplayKind::Item, true, false, false));
	CHECK(DisplayInUse(DisplayFill::All, DisplayKind::Item, true, false, false));
	CHECK(DisplayAutoUsed(DisplayFill::All, DisplayKind::Item, true, false));
	for (const auto kind : { DisplayKind::Rack, DisplayKind::Mannequin, DisplayKind::Item, DisplayKind::Case, DisplayKind::Bookshelf }) {
		CHECK(DisplayInUse(DisplayFill::All, kind, false, false, false));
		CHECK(DisplayAutoUsed(DisplayFill::All, kind, false, false));
		CHECK(DisplayInUse(DisplayFillOf(kind), kind, false, false, false));
		CHECK(DisplayAutoUsed(DisplayFillOf(kind), kind, false, false));
		CHECK_FALSE(DisplayInUse(DisplayFill::Off, kind, false, false, false));
		CHECK_FALSE(DisplayAutoUsed(DisplayFill::Off, kind, false, false));
		CHECK_FALSE(DisplayInUse(DisplayFill::Uniques, kind, false, false, false));
		CHECK_FALSE(DisplayAutoUsed(DisplayFill::Uniques, kind, false, false));
	}
	CHECK_FALSE(DisplayInUse(DisplayFillOf(DisplayKind::Item) | DisplayFillOf(DisplayKind::Case), DisplayKind::Item, true, false, false));
}

TEST_CASE("What Deposit and Fill now do with a display: its switch, its card, and what the player placed", "[displays][fill][learned]")
{
	const auto racks = DisplayFillOf(DisplayKind::Rack);
	const DisplayUse listed{ true, false, false, false };
	const DisplayUse off{ true, true, false, false };
	const DisplayUse learned{ true, false, true, false };
	const DisplayUse putBack{ true, false, true, true };
	const DisplayUse none{};
	// Auto-fill: the switch decides (listed or not; ignored stays off).
	CHECK(DisplayRoleOf(racks, DisplayKind::Rack, false, listed) == DisplayRole::Fill);
	CHECK(DisplayRoleOf(DisplayFill::Off, DisplayKind::Rack, false, listed) == DisplayRole::Leave);
	CHECK(DisplayRoleOf(DisplayFill::Off, DisplayKind::Rack, false, listed, true) == DisplayRole::Leave);  // Fill now says why instead
	CHECK(DisplayRoleOf(DisplayFill::All, DisplayKind::Rack, false, none) == DisplayRole::Fill);           // unlisted rack: used by default when Racks is on
	CHECK(DisplayRoleOf(racks, DisplayKind::Rack, false, none) == DisplayRole::Fill);
	CHECK(DisplayRoleOf(DisplayFill::Uniques, DisplayKind::Rack, false, none) == DisplayRole::Leave);      // Racks switch is off
	CHECK(DisplayRoleOf(DisplayFill::All, DisplayKind::Rack, false, off) == DisplayRole::Leave);           // turned off on its card
	CHECK(DisplayRoleOf(DisplayFill::All, DisplayKind::Item, true, none) == DisplayRole::Fill);            // a unique, set up or not
	CHECK(DisplayRoleOf(racks, DisplayKind::Item, true, none) == DisplayRole::Leave);
	CHECK(DisplayRoleOf(DisplayFill::All, DisplayKind::Item, true, off) == DisplayRole::Leave);            // turned off on its card
	// Learned: ignores auto-fill switches; puts back its own learned items with priority unless its kind is Fill now only.
	for (const auto fill : { DisplayFill::All, DisplayFill::Off, racks }) {
		CHECK(DisplayRoleOf(fill, DisplayKind::Rack, false, learned) == DisplayRole::Fill);
		CHECK(DisplayRoleOf(fill, DisplayKind::Rack, false, learned, true) == DisplayRole::Fill);
		CHECK(DisplayRoleOf(fill, DisplayKind::Rack, false, putBack) == DisplayRole::Fill);
		CHECK(DisplayRoleOf(fill, DisplayKind::Item, true, learned) == DisplayRole::Fill);
		// Fill now only holds a learned display to Reserve until Put back or a template's putBack.
		CHECK(DisplayRoleOf(fill, DisplayKind::Rack, false, learned, false, racks) == DisplayRole::Reserve);
		CHECK(DisplayRoleOf(fill, DisplayKind::Rack, false, learned, true, racks) == DisplayRole::Fill);
		CHECK(DisplayRoleOf(fill, DisplayKind::Rack, false, putBack, false, racks) == DisplayRole::Fill);
	}
	// Turned off wins over a learned entry (never both from the menus, but a hand-edited file may say so).
	CHECK(DisplayRoleOf(DisplayFill::All, DisplayKind::Rack, false, DisplayUse{ true, true, true, true }) == DisplayRole::Leave);
}

TEST_CASE("A display is unique when its own properties name specific items", "[displays][uniques]")
{
	const auto item = [](std::uint32_t a_id, ItemType a_type, bool a_playable = true, bool a_named = true) {
		return BoundForm{ FormRef{ "Skyrim.esm", a_id }, a_type, a_playable, a_named };
	};
	const auto mod = [](std::uint32_t a_id, ItemType a_type) { return BoundForm{ FormRef{ "SomeHome.esp", a_id }, a_type, true, true }; };

	// A mask plaque: its mask (and whatever else its properties hold: a keyword, a marker, a message).
	const std::vector<BoundForm> mask{ item(0x61CC1, ItemType::Armor), item(0x1C4E5, ItemType::Other, true, false), item(0xF00, ItemType::Other) };
	CHECK(ExpectedItems(mask) == std::vector<FormRef>{ FormRef{ "Skyrim.esm", 0x61CC1 } });
	CHECK(IsUniqueDisplay(DisplayKind::Item, mask));
	CHECK(IsUniqueDisplay(DisplayKind::Case, mask));

	// The same item from another script or a form list holding it too counts once; an item from another mod counts the same.
	const std::vector<BoundForm> twice{ item(0x61CC1, ItemType::Armor), mod(0x800, ItemType::Weapon), item(0x61CC1, ItemType::Armor) };
	CHECK(ExpectedItems(twice) == std::vector<FormRef>{ FormRef{ "Skyrim.esm", 0x61CC1 }, FormRef{ "SomeHome.esp", 0x800 } });

	// What is no item: non-playable or unnamed forms, keys and torches (a door's key, a sconce's torch), leveled lists
	// (handed over as Other), a property pointing at a plugin not loaded (None: never handed over at all).
	const std::vector<BoundForm> noItems{ item(0x10, ItemType::Armor, false), item(0x11, ItemType::Weapon, true, false), item(0x12, ItemType::Key),
		item(0x13, ItemType::Light), item(0x14, ItemType::Other) };
	CHECK(ExpectedItems(noItems).empty());
	CHECK_FALSE(IsUniqueDisplay(DisplayKind::Item, noItems));
	CHECK_FALSE(IsUniqueDisplay(DisplayKind::Case, std::span<const BoundForm>{}));
	for (const auto type : { ItemType::Weapon, ItemType::Armor, ItemType::Ammo, ItemType::Alchemy, ItemType::Ingredient, ItemType::Book, ItemType::Scroll,
			 ItemType::SoulGem, ItemType::Misc }) {
		CHECK(IsExpectedItem(item(0x20, type)));
	}

	// Racks, mannequins and bookshelves never are, whatever their scripts hold (the weapon on a rack, a shelf's books, the
	// Unofficial Patch's Forsworn staves a rack refuses).
	for (const auto kind : { DisplayKind::Rack, DisplayKind::Mannequin, DisplayKind::Bookshelf }) {
		CHECK_FALSE(IsUniqueDisplay(kind, mask));
	}

	// A sorting chest or a collection naming more than kUniqueItemsMax items is no showcase.
	std::vector<BoundForm> many;
	for (std::uint32_t i = 0; i <= kUniqueItemsMax; ++i) {
		many.push_back(item(0x1000 + i, ItemType::Ingredient));
	}
	CHECK_FALSE(IsUniqueDisplay(DisplayKind::Case, many));
	many.pop_back();
	CHECK(IsUniqueDisplay(DisplayKind::Case, many));
}

TEST_CASE("Enabled kinds can wait for Fill now independently", "[displays][fill]")
{
	const DisplayUse listed{ true };
	for (const auto kind : { DisplayKind::Rack, DisplayKind::Mannequin, DisplayKind::Item, DisplayKind::Case, DisplayKind::Bookshelf }) {
		const auto one = DisplayFillOf(kind);
		CHECK(DisplayRoleOf(DisplayFill::All, kind, false, listed, false, one) == DisplayRole::Reserve);
		CHECK(DisplayRoleOf(DisplayFill::All, kind, false, listed, true, one) == DisplayRole::Fill);
		CHECK(DisplayRoleOf(DisplayFill::Off, kind, false, listed, true, one) == DisplayRole::Leave);
		CHECK(DisplayRoleOf(DisplayFill::All, kind, false, listed, false, DisplayFill::Uniques) == DisplayRole::Fill);
		CHECK(DisplayRoleOf(DisplayFill::All, kind, false, { true, true }, true, one) == DisplayRole::Leave);
		CHECK(DisplayRoleOf(DisplayFill::All, kind, false, { true, false, true }, false, one) == DisplayRole::Reserve);
	}
	for (const auto kind : { DisplayKind::Item, DisplayKind::Case }) {
		CHECK(DisplayRoleOf(DisplayFill::All, kind, true, {}, false, DisplayFill::Uniques) == DisplayRole::Reserve);
		CHECK(DisplayRoleOf(DisplayFill::All, kind, true, {}, true, DisplayFill::Uniques) == DisplayRole::Fill);
		CHECK(DisplayRoleOf(DisplayFill::All, kind, true, {}, false, DisplayFillOf(kind)) == DisplayRole::Fill);
	}
}

TEST_CASE("Home timing round-trips independently of enabled kinds and can explicitly override manual defaults", "[displays][fill][layout]")
{
	Diagnostics diags;
	auto layout = ParseLayoutText(R"({"$schema":"dovastash-layout-1","cell":"Skyrim.esm|0x165A7","containers":[],
		"autoFill":["rack"],"manualFill":["mannequin","unique"]})", "test.json", diags);
	REQUIRE(layout);
	REQUIRE(layout->manualFill == (DisplayFillOf(DisplayKind::Mannequin) | DisplayFill::Uniques));
	for (const auto mode : { *layout->manualFill, DisplayFill::Off, DisplayFill::All }) {
		layout->manualFill = mode;
		const auto read = ParseLayoutText(SerializeLayout(*layout), "test.json", diags);
		REQUIRE(read);
		CHECK(read->manualFill == mode);
		CHECK(read->fillDisplays == DisplayFillOf(DisplayKind::Rack));
	}
	CHECK(diags.Empty());
}

TEST_CASE("A home's autoFill can be any set of switches", "[displays][fill][layout]")
{
	Diagnostics diags;
	const auto  layout = ParseLayoutText(R"({
		"$schema": "dovastash-layout-1",
		"cell": "Skyrim.esm|0x165A7",
		"containers": [],
		"autoFill": ["rack", "Bookshelf", "unique"]
	})",
		"test.json", diags);
	REQUIRE(layout);
	CHECK(diags.Empty());
	REQUIRE(layout->fillDisplays);
	CHECK_FALSE(layout->manualFill);
	CHECK(*layout->fillDisplays == (DisplayFillOf(DisplayKind::Rack) | DisplayFillOf(DisplayKind::Bookshelf) | DisplayFill::Uniques));
	const auto text = SerializeLayout(*layout);
	CHECK(text.find("\"autoFill\": [") != std::string::npos);
	CHECK(text.find("\"rack\"") != std::string::npos);
	CHECK(text.find("\"bookshelf\"") != std::string::npos);
	CHECK(text.find("\"unique\"") != std::string::npos);
	CHECK(text.find("\"mannequin\"") == std::string::npos);

	// "All" and "Off" are written by name; Uniques alone is a list of one.
	auto named = *layout;
	named.fillDisplays = DisplayFill::All;
	CHECK(SerializeLayout(named).find("\"autoFill\": \"All\"") != std::string::npos);
	named.fillDisplays = DisplayFill::Uniques;
	const auto uniques = SerializeLayout(named);
	CHECK(uniques.find("\"unique\"") != std::string::npos);
	Diagnostics again;
	const auto  reread = ParseLayoutText(uniques, "test.json", again);
	REQUIRE(reread);
	CHECK(again.Empty());
	CHECK(reread->fillDisplays == DisplayFill::Uniques);

	Diagnostics bad;
	const auto  wrong = ParseLayoutText(R"({
		"$schema": "dovastash-layout-1",
		"cell": "Skyrim.esm|0x165A7",
		"containers": [],
		"autoFill": ["rack", "shelf"]
	})",
		"test.json", bad);
	REQUIRE(wrong);
	CHECK(bad.HasErrors());
	CHECK_FALSE(wrong->fillDisplays);
	CHECK(SerializeLayout(*wrong).find("\"shelf\"") != std::string::npos);  // kept verbatim
}

TEST_CASE("An older fillDisplays is read as the same displays and written back as autoFill", "[displays][fill][layout][migration]")
{
	const auto read = [](const char* a_value) {
		Diagnostics diags;
		auto        layout = ParseLayoutText(std::string(R"({"$schema": "dovastash-layout-1", "cell": "Skyrim.esm|0x165A7", "containers": [], "fillDisplays": )") +
                                                a_value + "}",
			   "test.json", diags);
		REQUIRE(layout);
		CHECK(diags.Empty());
		return layout->fillDisplays;
	};
	CHECK(read(R"("All")") == DisplayFill::All);
	CHECK(read(R"("Off")") == DisplayFill::Off);
	CHECK(read(R"("uniquesOnly")") == DisplayFill::Uniques);
	CHECK(read(R"(["item", "case"])") == (DisplayFill::Uniques | DisplayFillOf(DisplayKind::Item) | DisplayFillOf(DisplayKind::Case)));
	CHECK(read(R"(["rack", "bookshelf"])") == (DisplayFillOf(DisplayKind::Rack) | DisplayFillOf(DisplayKind::Bookshelf)));
	CHECK(read(R"("mannequin")") == DisplayFillOf(DisplayKind::Mannequin));

	Diagnostics diags;
	const auto  layout = ParseLayoutText(R"({"$schema": "dovastash-layout-1", "cell": "Skyrim.esm|0x165A7", "containers": [], "fillDisplays": "UniquesOnly"})",
		 "test.json", diags);
	REQUIRE(layout);
	const auto text = SerializeLayout(*layout);
	CHECK(text.find("fillDisplays") == std::string::npos);
	CHECK(text.find("\"autoFill\": [") != std::string::npos);

	// A file with both: "autoFill" decides, the older key stays as it was.
	Diagnostics both;
	const auto  two = ParseLayoutText(R"({"$schema": "dovastash-layout-1", "cell": "Skyrim.esm|0x165A7", "containers": [], "autoFill": "Off",
		"fillDisplays": "All"})",
		 "test.json", both);
	REQUIRE(two);
	CHECK(two->fillDisplays == DisplayFill::Off);
	CHECK(SerializeLayout(*two).find("\"fillDisplays\": \"All\"") != std::string::npos);

	// "unique" is no name the older key knew: an error, kept verbatim.
	Diagnostics bad;
	const auto  wrong = ParseLayoutText(R"({"$schema": "dovastash-layout-1", "cell": "Skyrim.esm|0x165A7", "containers": [], "fillDisplays": ["unique"]})",
		 "test.json", bad);
	REQUIRE(wrong);
	CHECK(bad.HasErrors());
	CHECK_FALSE(wrong->fillDisplays);
}

TEST_CASE("A home's autoFill overrides the global switches", "[displays][fill][layout]")
{
	Diagnostics diags;
	const auto  layout = ParseLayoutText(R"({
		"$schema": "dovastash-layout-1",
		"cell": "Skyrim.esm|0x165A7",
		"containers": [],
		"autoFill": "off"
	})",
		"test.json", diags);
	REQUIRE(layout);
	CHECK(diags.Empty());
	CHECK(layout->fillDisplays == DisplayFill::Off);
	CHECK(layout->FillDisplays(DisplayFill::All) == DisplayFill::Off);
	CHECK(SerializeLayout(*layout).find("\"autoFill\": \"Off\"") != std::string::npos);  // written with the canonical name

	Layout none;
	CHECK(none.FillDisplays(DisplayFill::Uniques) == DisplayFill::Uniques);  // no choice of its own: the global one
	CHECK(SerializeLayout(none).find("autoFill") == std::string::npos);
}

TEST_CASE("An autoFill that is not a set of switches is an error and kept verbatim", "[displays][fill][layout]")
{
	Diagnostics diags;
	const auto  layout = ParseLayoutText(R"({
		"$schema": "dovastash-layout-1",
		"cell": "Skyrim.esm|0x165A7",
		"containers": [],
		"autoFill": "Some"
	})",
		"test.json", diags);
	REQUIRE(layout);
	CHECK(diags.HasErrors());
	CHECK_FALSE(layout->fillDisplays);
	CHECK(layout->FillDisplays(DisplayFill::All) == DisplayFill::All);
	CHECK(SerializeLayout(*layout).find("\"autoFill\": \"Some\"") != std::string::npos);
}

TEST_CASE("Applying a template keeps the player's display switches, else takes the template's", "[displays][fill][templates]")
{
	auto tpl = Tpl();
	tpl.layout.fillDisplays = DisplayFill::Uniques;
	tpl.layout.manualFill = DisplayFill::All;
	CHECK(ApplyTemplate(tpl).manualFill == DisplayFill::All);
	CHECK(ApplyTemplate(tpl).fillDisplays == DisplayFill::Uniques);

	Layout existing;
	existing.cell = kCell;
	existing.master = Sk(0xAAAAA);
	CHECK(ApplyTemplate(tpl, &existing).fillDisplays == DisplayFill::Uniques);  // none of the player's
	existing.fillDisplays = DisplayFill::Off;
	existing.manualFill = DisplayFill::Off;
	CHECK(ApplyTemplate(tpl, &existing).manualFill == DisplayFill::Off);
	CHECK(ApplyTemplate(tpl, &existing).fillDisplays == DisplayFill::Off);

	// The player's choice is carried over like keep rules, so it is not a change that switching templates replaces.
	auto applied = ApplyTemplate(tpl);
	applied.fillDisplays = DisplayFill::All;
	CHECK_FALSE(HasOwnChanges(applied, &tpl));
}
