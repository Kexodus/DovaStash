// Which displays a home fills (DESIGN §8.4): the global [Sorting] iFillDisplayKinds, or the home's own "fillDisplays"
// (layouts and templates). A set of kinds fills the displays in use of those kinds; Uniques only uses and fills every
// display bound to specific items (an item plaque or a scripted case expecting its items), and nothing else.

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

TEST_CASE("Display fill modes: names, parsing and what each fills", "[displays][fill]")
{
	CHECK(DisplayFillName(DisplayFill::Off) == "Off");
	CHECK(DisplayFillName(DisplayFill::UniquesOnly) == "UniquesOnly");
	CHECK(DisplayFillName(DisplayFill::All) == "All");
	CHECK(ParseDisplayFill("uniquesonly") == DisplayFill::UniquesOnly);
	CHECK(ParseDisplayFill("ALL") == DisplayFill::All);
	CHECK(ParseDisplayFill("off") == DisplayFill::Off);
	CHECK_FALSE(ParseDisplayFill("Uniques only"));
	CHECK_FALSE(ParseDisplayFill(""));
	// A kind's name is the set of that kind alone; another set has no name.
	CHECK(ParseDisplayFill("Bookshelf") == DisplayFillOf(DisplayKind::Bookshelf));
	CHECK(DisplayFillName(DisplayFillOf(DisplayKind::Rack) | DisplayFillOf(DisplayKind::Bookshelf)).empty());
	// Plaques and cases (the old meaning of "UniquesOnly") are a set of kinds now, without a name.
	CHECK(DisplayFillName(DisplayFillBits(kDisplayFillPlaquesAndCases)).empty());
	// The INI's number (iFillDisplayKinds): bits 1 << kind, 32 for Uniques only; the older iFillDisplays numbers still map.
	CHECK(static_cast<int>(DisplayFill::Off) == 0);
	CHECK(static_cast<int>(DisplayFill::All) == 31);
	CHECK(static_cast<int>(DisplayFill::UniquesOnly) == 32);
	CHECK(kDisplayFillMask == 63);
	CHECK(DisplayFillFromLegacy(0) == DisplayFill::Off);
	CHECK(DisplayFillFromLegacy(1) == DisplayFill::UniquesOnly);
	CHECK(DisplayFillFromLegacy(2) == DisplayFill::All);
	CHECK(DisplayFillBits(0xFF) == DisplayFillBits(63));
	CHECK(DisplayFillBits(31) == DisplayFill::All);
	// Uniques only keeps the kinds beside it (Settings' switches come back when it is turned off) but acts alone.
	const auto uniquesKeepingRacks = DisplayFill::UniquesOnly | DisplayFillOf(DisplayKind::Rack);
	CHECK(IsUniquesOnly(uniquesKeepingRacks));
	CHECK(DisplayFillMode(uniquesKeepingRacks) == DisplayFill::UniquesOnly);
	CHECK(DisplayFillName(uniquesKeepingRacks) == "UniquesOnly");
	CHECK(DisplayFillMode(DisplayFill::All) == DisplayFill::All);
	CHECK_FALSE(IsUniquesOnly(DisplayFill::All));

	for (const auto kind : { DisplayKind::Rack, DisplayKind::Mannequin, DisplayKind::Item, DisplayKind::Case, DisplayKind::Bookshelf }) {
		INFO(DisplayKindName(kind));
		for (const bool unique : { false, true }) {
			CHECK(DisplayFillTakes(DisplayFill::All, kind, unique));
			CHECK_FALSE(DisplayFillTakes(DisplayFill::Off, kind, unique));
			CHECK(DisplayFillTakes(DisplayFillOf(kind), kind, unique));
			// Uniques only: the item-bound ones, whatever their kind; nothing else, whatever kinds are kept beside it.
			CHECK(DisplayFillTakes(DisplayFill::UniquesOnly, kind, unique) == unique);
			CHECK(DisplayFillTakes(uniquesKeepingRacks, kind, unique) == unique);
		}
		CHECK(DisplayFillHasKind(DisplayFillOf(kind), kind));
		CHECK_FALSE(DisplayFillHasKind(DisplayFill::UniquesOnly, kind));
	}
	const auto racksAndShelves = DisplayFillOf(DisplayKind::Rack) | DisplayFillOf(DisplayKind::Bookshelf);
	CHECK(DisplayFillTakes(racksAndShelves, DisplayKind::Rack, false));
	CHECK(DisplayFillTakes(racksAndShelves, DisplayKind::Bookshelf, false));
	CHECK_FALSE(DisplayFillTakes(racksAndShelves, DisplayKind::Mannequin, false));
	CHECK_FALSE(DisplayFillTakes(racksAndShelves, DisplayKind::Item, true));  // a set of kinds: by kind, unique or not
	// A rack slot inside a glass display case goes by Display cases, and is never unique (it is a rack).
	CHECK(DisplayFillTakes(DisplayFillBits(kDisplayFillPlaquesAndCases), FillKindOf(DisplayKind::Rack, true), false));
	CHECK_FALSE(DisplayFillTakes(DisplayFill::UniquesOnly, FillKindOf(DisplayKind::Rack, true), IsUniqueDisplay(DisplayKind::Rack, 1)));
}

TEST_CASE("Uniques only uses every item-bound display, but never one the player turned off", "[displays][fill][uniques]")
{
	// In use: listed and not ignored, whatever the mode.
	for (const auto fill : { DisplayFill::All, DisplayFill::Off, DisplayFill::UniquesOnly }) {
		CHECK(DisplayInUse(fill, false, true, false));
		CHECK(DisplayInUse(fill, true, true, false));
		CHECK_FALSE(DisplayInUse(fill, true, true, true));  // Auto-fill off (ignored) stays off, unique or not
		CHECK_FALSE(DisplayAutoUsed(fill, true, true));     // listed: the setup's entry decides
	}
	// Not listed: only Uniques only uses it, and only when it is unique.
	CHECK(DisplayInUse(DisplayFill::UniquesOnly, true, false, false));
	CHECK(DisplayAutoUsed(DisplayFill::UniquesOnly, true, false));
	CHECK_FALSE(DisplayInUse(DisplayFill::UniquesOnly, false, false, false));
	CHECK_FALSE(DisplayAutoUsed(DisplayFill::UniquesOnly, false, false));
	CHECK_FALSE(DisplayInUse(DisplayFill::All, true, false, false));
	CHECK_FALSE(DisplayInUse(DisplayFillBits(kDisplayFillPlaquesAndCases), true, false, false));
	CHECK(DisplayInUse(DisplayFill::UniquesOnly | DisplayFill::All, true, false, false));
	CHECK_FALSE(DisplayAutoUsed(DisplayFill::All, true, false));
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

TEST_CASE("A home's fillDisplays can be any set of display kinds", "[displays][fill][layout]")
{
	Diagnostics diags;
	const auto  layout = ParseLayoutText(R"({
		"$schema": "dovastash-layout-1",
		"cell": "Skyrim.esm|0x165A7",
		"containers": [],
		"fillDisplays": ["rack", "Bookshelf"]
	})",
		"test.json", diags);
	REQUIRE(layout);
	CHECK(diags.Empty());
	REQUIRE(layout->fillDisplays);
	CHECK(*layout->fillDisplays == (DisplayFillOf(DisplayKind::Rack) | DisplayFillOf(DisplayKind::Bookshelf)));
	const auto text = SerializeLayout(*layout);
	CHECK(text.find("\"rack\"") != std::string::npos);
	CHECK(text.find("\"bookshelf\"") != std::string::npos);
	CHECK(text.find("\"mannequin\"") == std::string::npos);

	// A set that has a name is written with it.
	auto named = *layout;
	named.fillDisplays = DisplayFill::UniquesOnly;
	CHECK(SerializeLayout(named).find("\"fillDisplays\": \"UniquesOnly\"") != std::string::npos);
	// Uniques only is written by its name alone: the kinds kept beside it are Settings' business, not the file's.
	named.fillDisplays = DisplayFill::UniquesOnly | DisplayFillOf(DisplayKind::Rack);
	CHECK(SerializeLayout(named).find("\"fillDisplays\": \"UniquesOnly\"") != std::string::npos);
	// Plaques and cases (the old meaning of "UniquesOnly") is a set of kinds like any other, and round-trips as one.
	named.fillDisplays = DisplayFillBits(kDisplayFillPlaquesAndCases);
	const auto plaquesAndCases = SerializeLayout(named);
	CHECK(plaquesAndCases.find("\"item\"") != std::string::npos);
	CHECK(plaquesAndCases.find("\"case\"") != std::string::npos);
	CHECK(plaquesAndCases.find("UniquesOnly") == std::string::npos);
	Diagnostics again;
	const auto  reread = ParseLayoutText(plaquesAndCases, "test.json", again);
	REQUIRE(reread);
	CHECK(reread->fillDisplays == DisplayFillBits(kDisplayFillPlaquesAndCases));

	Diagnostics bad;
	const auto  wrong = ParseLayoutText(R"({
		"$schema": "dovastash-layout-1",
		"cell": "Skyrim.esm|0x165A7",
		"containers": [],
		"fillDisplays": ["rack", "shelf"]
	})",
		"test.json", bad);
	REQUIRE(wrong);
	CHECK_FALSE(bad.Empty());
	CHECK_FALSE(wrong->fillDisplays);
}

TEST_CASE("A home's fillDisplays round-trips and overrides the global mode", "[displays][fill][layout]")
{
	Diagnostics diags;
	const auto  layout = ParseLayoutText(R"({
		"$schema": "dovastash-layout-1",
		"cell": "Skyrim.esm|0x165A7",
		"containers": [],
		"fillDisplays": "uniquesOnly"
	})",
		"test.json", diags);
	REQUIRE(layout);
	CHECK(diags.Empty());
	CHECK(layout->fillDisplays == DisplayFill::UniquesOnly);
	CHECK(layout->FillDisplays(DisplayFill::All) == DisplayFill::UniquesOnly);
	CHECK(layout->FillDisplays(DisplayFill::Off) == DisplayFill::UniquesOnly);

	const auto text = SerializeLayout(*layout);
	CHECK(text.find("\"fillDisplays\": \"UniquesOnly\"") != std::string::npos);  // written with the canonical name

	Layout none;
	CHECK(none.FillDisplays(DisplayFill::Off) == DisplayFill::Off);  // no choice of its own: the global one
	CHECK(SerializeLayout(none).find("fillDisplays") == std::string::npos);
}

TEST_CASE("A fillDisplays that is not a mode is an error and kept verbatim", "[displays][fill][layout]")
{
	Diagnostics diags;
	const auto  layout = ParseLayoutText(R"({
		"$schema": "dovastash-layout-1",
		"cell": "Skyrim.esm|0x165A7",
		"containers": [],
		"fillDisplays": "Some"
	})",
		"test.json", diags);
	REQUIRE(layout);
	CHECK(diags.HasErrors());
	CHECK_FALSE(layout->fillDisplays);
	CHECK(layout->FillDisplays(DisplayFill::All) == DisplayFill::All);
	CHECK(SerializeLayout(*layout).find("\"fillDisplays\": \"Some\"") != std::string::npos);
}

TEST_CASE("Applying a template keeps the player's display mode, else takes the template's", "[displays][fill][templates]")
{
	auto tpl = Tpl();
	tpl.layout.fillDisplays = DisplayFill::UniquesOnly;
	CHECK(ApplyTemplate(tpl).fillDisplays == DisplayFill::UniquesOnly);

	Layout existing;
	existing.cell = kCell;
	existing.master = Sk(0xAAAAA);
	CHECK(ApplyTemplate(tpl, &existing).fillDisplays == DisplayFill::UniquesOnly);  // none of the player's
	existing.fillDisplays = DisplayFill::Off;
	CHECK(ApplyTemplate(tpl, &existing).fillDisplays == DisplayFill::Off);

	// The player's choice is carried over like keep rules, so it is not a change that switching templates replaces.
	auto applied = ApplyTemplate(tpl);
	applied.fillDisplays = DisplayFill::All;
	CHECK_FALSE(HasOwnChanges(applied, &tpl));
}
