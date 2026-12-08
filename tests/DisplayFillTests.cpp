// Which displays a home fills (DESIGN §8.4): the global [Sorting] iFillDisplays, or the home's own "fillDisplays"
// (layouts and templates). Uniques only fills just the displays made for their own items: item plaques and cases.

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
	// The INI's bits (iFillDisplayKinds) are 1 << kind; the older iFillDisplays numbers still map.
	CHECK(static_cast<int>(DisplayFill::Off) == 0);
	CHECK(static_cast<int>(DisplayFill::All) == 31);
	CHECK(DisplayFillFromLegacy(0) == DisplayFill::Off);
	CHECK(DisplayFillFromLegacy(1) == DisplayFill::UniquesOnly);
	CHECK(DisplayFillFromLegacy(2) == DisplayFill::All);
	CHECK(DisplayFillBits(0xFF) == DisplayFill::All);

	for (const auto kind : { DisplayKind::Rack, DisplayKind::Mannequin, DisplayKind::Item, DisplayKind::Case, DisplayKind::Bookshelf }) {
		INFO(DisplayKindName(kind));
		CHECK(DisplayFillTakes(DisplayFill::All, kind));
		CHECK_FALSE(DisplayFillTakes(DisplayFill::Off, kind));
		CHECK(DisplayFillTakes(DisplayFill::UniquesOnly, kind) == (kind == DisplayKind::Item || kind == DisplayKind::Case));
		CHECK(DisplayFillTakes(DisplayFillOf(kind), kind));
	}
	const auto racksAndShelves = DisplayFillOf(DisplayKind::Rack) | DisplayFillOf(DisplayKind::Bookshelf);
	CHECK(DisplayFillTakes(racksAndShelves, DisplayKind::Rack));
	CHECK(DisplayFillTakes(racksAndShelves, DisplayKind::Bookshelf));
	CHECK_FALSE(DisplayFillTakes(racksAndShelves, DisplayKind::Mannequin));
	CHECK_FALSE(DisplayFillTakes(racksAndShelves, DisplayKind::Item));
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
