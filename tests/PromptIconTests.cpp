// Category glyphs in the activate prompt (core/PromptIcons.h).

#include <catch2/catch_test_macros.hpp>

#include <nlohmann/json.hpp>

#include "TestHelpers.h"
#include "dova/core/PromptIcons.h"

using namespace dova::core;

namespace
{
	constexpr std::string_view kMap = R"({
		"$schema": "dovastash-prompticons-1",
		"font": "$Iconographia",
		"icons": { "weapons": "f", "weapons.axes": "e", "armor": "M", "books": "P", "books.notes": "w", "misc": "d", "misc.gems": "m" }
	})";

	PromptIconMap Map()
	{
		PromptIconMap map;
		Diagnostics   diags;
		map.AddText(kMap, "test", diags);
		REQUIRE(diags.Empty());
		return map;
	}

	CategorySet Filters()
	{
		const auto text = R"({
			"$schema": "dovastash-categories-1",
			"categories": [
				{ "id": "books", "name": "Books" },
				{ "id": "books.notes", "name": "Notes", "match": { "formTypes": "BOOK" } },
				{ "id": "user.journals", "name": "Journals only", "match": { "categories": "books.notes", "nameContains": "journal" } },
				{ "id": "user.shiny", "name": "Shiny", "parent": "misc", "match": { "any": [ { "nameContains": "gold" }, { "categories": "misc.gems" } ] } },
				{ "id": "user.named", "name": "Named", "parent": "weapons", "match": { "nameContains": "blade" } },
				{ "id": "user.loose", "name": "Loose", "match": { "nameContains": "x" } }
			]
		})";
		Diagnostics diags;
		auto        defs = ParseCategoryText(text, "test", diags);
		auto        set = CategorySet::Compile(std::move(defs), {}, diags);
		REQUIRE_FALSE(diags.HasErrors());
		return set;
	}

	const auto kAll = [](std::string_view) { return true; };

	PromptLabel::Part Part(std::string a_name, std::optional<std::string> a_glyph = std::nullopt)
	{
		PromptLabel::Part part{ std::move(a_name), std::nullopt };
		if (a_glyph) {
			part.glyph = PromptGlyph{ "$Iconographia", *a_glyph };
		}
		return part;
	}
}

TEST_CASE("Prompt icon map: loading and validation", "[prompt]")
{
	const auto map = Map();
	CHECK(map.Size() == 7);
	REQUIRE(map.Find("BOOKS.NOTES"));
	CHECK(map.Find("books.notes")->glyph == "w");
	CHECK(map.Find("books.notes")->font == "$Iconographia");
	CHECK(map.Fonts() == std::vector<std::string>{ "$Iconographia" });

	SECTION("bad entries are skipped with a warning; bad files are errors")
	{
		PromptIconMap m;
		Diagnostics   diags;
		m.AddText(R"({ "$schema": "dovastash-prompticons-1", "font": "F", "icons": { "a": "ab", "b": " ", "c": 3, "Bad id!": "x", "d": "é", "_note": "x" }, "colour": 1 })",
			"x", diags);
		CHECK(m.Size() == 1);  // "d": one code point, two bytes
		CHECK(m.Find("d"));
		CHECK_FALSE(diags.HasErrors());
		CHECK(diags.WarningCount() == 5);  // ab, space, 3, bad id, unknown field

		Diagnostics errors;
		m.AddText(R"({ "$schema": "dovastash-categories-1", "font": "F", "icons": {} })", "y", errors);
		m.AddText(R"({ "$schema": "dovastash-prompticons-1", "icons": {} })", "z", errors);
		m.AddText(R"({ "$schema": "dovastash-prompticons-1", "font": "F", "icons": [] })", "w", errors);
		CHECK(errors.ErrorCount() == 3);
	}

	SECTION("a later file replaces an entry, and a font no entry uses is dropped")
	{
		PromptIconMap m = map;
		Diagnostics   diags;
		m.AddText(R"({ "$schema": "dovastash-prompticons-1", "font": "$Other", "icons": { "books": "B" } })", "later", diags);
		CHECK(m.Find("books")->font == "$Other");
		CHECK(m.Fonts() == std::vector<std::string>{ "$Iconographia", "$Other" });
	}
}

TEST_CASE("Prompt icon for a pattern: groups, wildcards, filters, fonts", "[prompt]")
{
	const auto map = Map();
	const auto set = Filters();
	const auto glyph = [&](std::string_view a_pattern) {
		const auto g = PromptGlyphFor(map, a_pattern, &set, kAll);
		return g ? g->glyph : std::string{};
	};
	CHECK(glyph("weapons.axes") == "e");
	CHECK(glyph("weapons.bows") == "f");      // its group's
	CHECK(glyph("weapons.*") == "f");
	CHECK(glyph("books.notes.journals") == "w");
	CHECK(glyph("Books.Notes") == "w");
	CHECK(glyph("scrolls").empty());          // no glyph: the name
	CHECK(glyph("*").empty());
	CHECK(glyph("user.*").empty());
	CHECK(glyph("user.journals") == "w");     // its "Category is"
	CHECK(glyph("user.shiny") == "m");        // nested in "any"
	CHECK(glyph("user.named") == "f");        // its group
	CHECK(glyph("user.loose").empty());       // built on nothing
	CHECK(glyph("user.unknown").empty());

	SECTION("the map can name a filter itself")
	{
		PromptIconMap m = map;
		Diagnostics   diags;
		m.AddText(R"({ "$schema": "dovastash-prompticons-1", "font": "$Iconographia", "icons": { "user.journals": "x" } })", "own", diags);
		CHECK(PromptGlyphFor(m, "user.journals", &set, kAll)->glyph == "x");
	}

	SECTION("a font the game lacks counts as no glyph, and the group's may still serve")
	{
		PromptIconMap m = map;
		Diagnostics   diags;
		m.AddText(R"({ "$schema": "dovastash-prompticons-1", "font": "$Missing", "icons": { "weapons.axes": "A" } })", "other", diags);
		const auto only = [](std::string_view a_font) { return a_font == "$Iconographia"; };
		CHECK(PromptGlyphFor(m, "weapons.axes", &set, only)->glyph == "f");
		CHECK_FALSE(PromptGlyphFor(m, "weapons.axes", &set, [](std::string_view) { return false; }));
	}
}

TEST_CASE("A filter's glyph follows what it takes, not the group it was built on", "[prompt][filters]")
{
	// "Notes" built on Books (its seed, the open book), holding notes: the user's Notes container (2026-12-10).
	const auto set = [] {
		Diagnostics diags;
		auto        defs = ParseCategoryText(R"({ "$schema": "dovastash-categories-1", "categories": [
			{ "id": "books", "name": "Books" },
			{ "id": "books.notes", "name": "Notes", "match": { "formTypes": "BOOK" } },
			{ "id": "user.notes-only", "name": "Notes", "match": { "categories": "books", "nameContains": "note" } } ] })", "test", diags);
		auto set = CategorySet::Compile(std::move(defs), {}, diags);
		REQUIRE_FALSE(diags.HasErrors());
		return set;
	}();
	const auto map = Map();
	const auto glyph = [&](std::string_view a_takes) {
		const auto g = PromptGlyphFor(map, "user.notes-only", &set, kAll, a_takes);
		return g ? g->glyph : std::string{};
	};
	CHECK(glyph("") == "P");                      // nothing worked out yet: the seed's
	CHECK(glyph("books.notes") == "w");           // most of it is notes: the notes glyph
	CHECK(glyph("books.notes.journals") == "w");  // a category with no glyph of its own: its group's
	CHECK(glyph("scrolls") == "P");               // no glyph for what it takes: the seed's still
	CHECK(glyph("user.other") == "P");            // never another filter
	PromptIconMap own = map;
	Diagnostics   diags;
	own.AddText(R"({ "$schema": "dovastash-prompticons-1", "font": "$Iconographia", "icons": { "user.notes-only": "x" } })", "own", diags);
	CHECK(PromptGlyphFor(own, "user.notes-only", &set, kAll, "books.notes")->glyph == "x");  // the map naming it wins
}

TEST_CASE("Prompt font tags and their colour", "[prompt]")
{
	const std::string prompt = "<font face='$Iconographia' color='#E5C7AA'> V </font>\nChest";
	CHECK(FontTagColor(prompt, "$Iconographia") == "#E5C7AA");
	CHECK(FontTagColor(prompt, "iconographia") == "#E5C7AA");
	CHECK(FontTagColor("<FONT FACE=\"Iconographia\" COLOR=\"#cacae7\">V</FONT>", "$Iconographia") == "#cacae7");
	CHECK(FontTagColor("<font color='#FF0000'>Steal</font><font face='$Iconographia'>S</font>", "$Iconographia").empty());
	CHECK(FontTagColor("Search\nChest", "$Iconographia").empty());
	CHECK(FontTagColor("<fontx face='$Iconographia' color='#1'>", "$Iconographia").empty());

	CHECK(PromptFontTag({ "$Iconographia", "f" }, "#E5C7AA") == "<font face='$Iconographia' color='#E5C7AA'>f</font>");
	CHECK(PromptFontTag({ "$Iconographia", "<" }, "") == "<font face='$Iconographia'>&lt;</font>");
}

TEST_CASE("Prompt label in each style", "[prompt]")
{
	const std::string prompt = "<font face='$Iconographia' color='#E5C7AA'> V </font>\nChest";
	const auto        f = [](std::string_view a_glyph) { return "<font face='$Iconographia' color='#E5C7AA'>" + std::string(a_glyph) + "</font>"; };

	PromptLabel label;
	label.parts = { Part("Weapons", "f"), Part("Armor", "M"), Part("Scrolls"), Part("Swords", "f") };

	SECTION("Names: as before, two names then +N")
	{
		CHECK(ComposePromptLabel(label, PromptStyle::Names, prompt) == " (Weapons, Armor +2)");
		label.lead = "Sell";
		CHECK(ComposePromptLabel(label, PromptStyle::Names, prompt) == " (Sell: Weapons, Armor +2)");
	}

	SECTION("Icons: each glyph once, names only for parts without one")
	{
		CHECK(ComposePromptLabel(label, PromptStyle::Icons, prompt) == " " + f("f") + " " + f("M") + " (Scrolls)");
		label.lead = "Sell";
		CHECK(ComposePromptLabel(label, PromptStyle::Icons, prompt) == " " + f("f") + " " + f("M") + " (Sell: Scrolls)");
	}

	SECTION("Icons: past the limit, +N")
	{
		PromptLabel many;
		many.parts = { Part("A", "a"), Part("B", "b"), Part("C", "c"), Part("D", "d"), Part("E", "e"), Part("E2", "e"), Part("F", "f") };
		CHECK(ComposePromptLabel(many, PromptStyle::Icons, prompt, 2, 4) == " " + f("a") + " " + f("b") + " " + f("c") + " " + f("d") + " +2");
	}

	SECTION("Icons and names: the glyph before each name")
	{
		CHECK(ComposePromptLabel(label, PromptStyle::IconsAndNames, prompt) == " (" + f("f") + " Weapons, " + f("M") + " Armor +2)");
	}

	SECTION("no glyph at all: every style reads as Names")
	{
		PromptLabel plain;
		plain.parts = { Part("Books"), Part("Alchemy"), Part("Keys") };
		plain.trail = "learned";
		for (const auto style : { PromptStyle::Names, PromptStyle::Icons, PromptStyle::IconsAndNames }) {
			CHECK(ComposePromptLabel(plain, style, prompt) == " (Books, Alchemy +1, learned)");
		}
	}

	SECTION("a glyph's colour comes from the prompt; none there, none written")
	{
		PromptLabel one;
		one.parts = { Part("Books", "P") };
		CHECK(ComposePromptLabel(one, PromptStyle::Icons, "Search\nShelf") == " <font face='$Iconographia'>P</font>");
		one.trail = "learned";
		CHECK(ComposePromptLabel(one, PromptStyle::Icons, prompt) == " " + f("P") + " (learned)");
	}

	SECTION("lead or trail alone, and nothing")
	{
		PromptLabel master;
		master.trail = "Master";
		CHECK(ComposePromptLabel(master, PromptStyle::Icons, prompt) == " (Master)");
		PromptLabel sell;
		sell.lead = "Sell";
		CHECK(ComposePromptLabel(sell, PromptStyle::Names, prompt) == " (Sell)");
		CHECK(ComposePromptLabel(PromptLabel{}, PromptStyle::Icons, prompt).empty());
	}
}
