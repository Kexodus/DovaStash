// A filter is an object (DESIGN §7.3): where each filter is used, across homes and the global keep rules; removing one use
// keeps the definition; a filter can be deleted only once nothing uses it; templates never overwrite a player's filter.

#include <catch2/catch_test_macros.hpp>

#include <nlohmann/json.hpp>

#include "TestHelpers.h"
#include "dova/core/Filter.h"
#include "dova/core/FilterUsage.h"

using namespace dova::core;
using namespace dova::test;

namespace
{
	const FormRef kWhiterun = Sk(0x165A7);   // Breezehome
	const FormRef kWhitepeak = Sk(0x2A001);  // another home, not loaded this session
	const FormRef kNotesChest = Sk(0xB001);
	const FormRef kSellChest = Sk(0xB002);
	const FormRef kShelf = Sk(0xB003);
	const FormRef kOther = Sk(0xB004);

	constexpr std::string_view kCategories = R"({
		"$schema": "dovastash-categories-1",
		"categories": [
			{ "id": "books", "name": "Books", "priority": 100, "match": { "formTypes": "BOOK" } },
			{ "id": "user.journals", "name": "Journals", "parent": "books", "priority": 150, "match": { "formTypes": "BOOK", "nameContains": "journal" } },
			{ "id": "user.junk", "name": "Junk", "priority": 150, "match": { "nameContains": "broken" } }
		]
	})";

	CategoryDef Def(std::string_view a_json)
	{
		Diagnostics diags;
		const auto  doc = nlohmann::json{ { "$schema", "dovastash-categories-1" }, { "categories", nlohmann::json::array({ nlohmann::json::parse(a_json) }) } };
		auto        defs = ParseCategoryDocument(doc, "t", diags);
		REQUIRE(defs.size() == 1);
		return defs[0];
	}

	Layout Breezehome()
	{
		Layout l;
		l.cell = kWhiterun;
		l.containers.push_back({ .ref = kNotesChest, .label = "Chest", .categories = { "user.journals", "books", "User.Journals" } });
		l.containers.push_back({ .ref = kSellChest, .label = "Sell chest", .categories = { "user.junk" }, .sell = true });
		l.displays.push_back({ .ref = kShelf, .kind = DisplayKind::Bookshelf, .label = "Book Shelf 12", .categories = { "user.journals.*" } });
		l.names[kNotesChest] = "Notes chest";
		KeepConfig keep;
		keep.always = { "user.journals", "Skyrim.esm|0x0000000F", "equipped" };
		keep.never = { "user.*" };  // every filter: no use of any one
		keep.quotas.push_back({ .category = "user.journals", .quota = 5, .restock = true });
		keep.quotas.push_back({ .category = "user.potions", .quota = 3 });
		l.keep = keep;
		return l;
	}
}

TEST_CASE("The filter a pattern names", "[filters][usage]")
{
	CHECK(FilterNamedBy("user.journals") == "user.journals");
	CHECK(FilterNamedBy("User.Journals.*") == "user.journals");
	CHECK(FilterNamedBy("user.*").empty());
	CHECK(FilterNamedBy("user").empty());
	CHECK(FilterNamedBy("books.notes").empty());
	CHECK(FilterNamedBy("*").empty());
}

TEST_CASE("Every kind of use, in several homes and the global keep rules", "[filters][usage]")
{
	std::vector<FilterUse> uses = FilterUsesOf(Breezehome(), kWhiterun);

	// One per container or display per filter (a pattern written twice in any case is one use), one for the keep block.
	const auto journals = UsesOf(uses, "user.journals");
	REQUIRE(journals.size() == 3);
	CHECK(journals[0].kind == FilterUseKind::Container);
	CHECK(journals[0].ref == kNotesChest);
	CHECK(journals[0].label == "Notes chest");  // the player's rename over the entry's label
	CHECK(journals[1].kind == FilterUseKind::Display);
	CHECK(journals[1].label == "Book Shelf 12");
	CHECK(journals[2].kind == FilterUseKind::Keep);
	CHECK(journals[2].home == kWhiterun);
	CHECK_FALSE(journals[2].ref);

	const auto junk = UsesOf(uses, "USER.JUNK");
	REQUIRE(junk.size() == 1);
	CHECK(junk[0].kind == FilterUseKind::SellChest);

	// A counted entry alone is a use too (of a filter that may not exist).
	CHECK(UsesOf(uses, "user.potions").size() == 1);
	// "user.*", shipped categories, tokens and items are no filter's use.
	CHECK(std::ranges::all_of(uses, [](const FilterUse& u) { return u.filter.starts_with("user.") && u.filter != "user.*"; }));

	// Another home's layout file, and the global keep rules.
	Layout whitepeak;
	whitepeak.containers.push_back({ .ref = kOther, .label = "Strongbox", .categories = { "user.journals" } });
	std::ranges::move(FilterUsesOf(whitepeak, kWhitepeak), std::back_inserter(uses));
	KeepConfig global;
	global.never = { "user.junk" };
	std::ranges::move(FilterUsesOf(global, std::nullopt), std::back_inserter(uses));

	CHECK(UsesOf(uses, "user.journals").size() == 4);
	const auto junkNow = UsesOf(uses, "user.junk");
	REQUIRE(junkNow.size() == 2);
	CHECK(junkNow[1].kind == FilterUseKind::GlobalKeep);
	CHECK_FALSE(junkNow[1].home);
	CHECK(ToString(FilterUseKind::GlobalKeep) == "everyHome");
}

TEST_CASE("A layout file that does not parse keeps its filters in use", "[filters][usage]")
{
	constexpr std::string_view kBroken = R"({ "$schema": "dovastash-layout-1", "containers": [ { "ref": "Skyrim.esm|0xB001", "categories": ["user.journals", "user.*", "books"] }, )";
	const auto                 uses = FilterUsesInText(kBroken, kWhitepeak);
	REQUIRE(uses.size() == 1);
	CHECK(uses[0].filter == "user.journals");
	CHECK(uses[0].kind == FilterUseKind::File);
	CHECK(uses[0].home == kWhitepeak);

	// An entry kept verbatim inside a layout that parses counts the same way.
	Layout l;
	l.unparsedContainers.push_back(nlohmann::json::parse(R"({ "ref": "not a ref", "categories": ["user.junk"] })"));
	const auto kept = FilterUsesOf(l, kWhiterun);
	REQUIRE(kept.size() == 1);
	CHECK(kept[0].filter == "user.junk");
}

TEST_CASE("Removing one use keeps the definition and every other use", "[filters][usage]")
{
	const auto set = CompileCategories(kCategories);
	auto       layout = Breezehome();

	CHECK(RemoveFilterUse(layout, kNotesChest, "user.journals"));
	CHECK(layout.FindContainer(kNotesChest)->categories == std::vector<std::string>{ "books" });  // both spellings went, Books stayed
	CHECK_FALSE(RemoveFilterUse(layout, kNotesChest, "user.journals"));  // nothing left to remove
	CHECK_FALSE(RemoveFilterUse(layout, kNotesChest, "user.*"));  // only one filter's id

	// The display and the keep rules still use it, and it is still defined.
	const auto uses = FilterUsesOf(layout, kWhiterun);
	CHECK(UsesOf(uses, "user.journals").size() == 2);
	CHECK(set.Find("user.journals"));
	CHECK_FALSE(CanDeleteFilter(uses, "user.journals"));

	// The display's ".*" form goes too.
	CHECK(RemoveFilterUse(layout, kShelf, "user.journals"));
	CHECK(layout.FindDisplay(kShelf)->categories.empty());
}

TEST_CASE("A filter is deleted only once nothing uses it", "[filters][usage]")
{
	auto layout = Breezehome();
	auto uses = FilterUsesOf(layout, kWhiterun);
	CHECK_FALSE(CanDeleteFilter(uses, "user.journals"));
	CHECK_FALSE(CanDeleteFilter(uses, "User.Junk"));
	CHECK(CanDeleteFilter(uses, "user.unused"));

	// Taken off the container, the display and the keep rules (Keep, Restock): nothing uses it any more.
	RemoveFilterUse(layout, kNotesChest, "user.journals");
	RemoveFilterUse(layout, kShelf, "user.journals");
	std::erase(layout.keep->always, "user.journals");
	std::erase_if(layout.keep->quotas, [](const QuotaRule& q) { return q.category == "user.journals"; });
	uses = FilterUsesOf(layout, kWhiterun);
	CHECK(CanDeleteFilter(uses, "user.journals"));

	// Used only in another home's file: still in use.
	Layout whitepeak;
	whitepeak.containers.push_back({ .ref = kOther, .categories = { "user.journals" } });
	std::ranges::move(FilterUsesOf(whitepeak, kWhitepeak), std::back_inserter(uses));
	CHECK_FALSE(CanDeleteFilter(uses, "user.journals"));
}

TEST_CASE("Uses of filters that don't exist are listed once, never dropped", "[filters][usage]")
{
	const auto set = CompileCategories(kCategories);
	const auto uses = FilterUsesOf(Breezehome(), kWhiterun);
	CHECK(MissingFilters(uses, set) == std::vector<std::string>{ "user.potions" });
	// The layout keeps the reference as written.
	CHECK(Breezehome().keep->quotas[1].category == "user.potions");
}

TEST_CASE("A template never overwrites the player's filter", "[filters][usage][templates]")
{
	const std::vector player{
		Def(R"({ "id": "user.journals", "name": "Journals", "priority": 150, "match": { "formTypes": "BOOK", "nameContains": "journal" } })"),
		Def(R"({ "id": "user.my-gems", "name": "My gems", "priority": 150, "match": { "formTypes": "MISC", "nameContains": "gem" } })"),
	};

	SECTION("the same id and meaning is the player's own")
	{
		const std::vector carried{ Def(R"({ "id": "user.journals", "name": "Diaries", "priority": 150, "match": { "formTypes": "BOOK", "nameContains": "journal" } })") };
		const auto        import = ImportFilters(player, carried);
		CHECK(import.added.empty());
		CHECK(import.relinked.empty());
	}
	SECTION("the same id with another meaning comes in under a new id and name")
	{
		const std::vector carried{ Def(R"({ "id": "user.journals", "name": "Journals", "priority": 150, "match": { "formTypes": "BOOK", "nameContains": "diary" } })") };
		const auto        import = ImportFilters(player, carried);
		REQUIRE(import.added.size() == 1);
		CHECK(import.added[0].id == "user.journals-2");
		CHECK(import.added[0].name == "Journals (2)");
		REQUIRE(import.relinked.size() == 1);
		CHECK(import.relinked.at("user.journals") == "user.journals-2");

		// The template's references follow it, its ".*" and its carried definition included; nothing else changes.
		Layout tmpl;
		tmpl.containers.push_back({ .ref = kNotesChest, .categories = { "user.journals", "books" } });
		tmpl.displays.push_back({ .ref = kShelf, .categories = { "user.journals.*" } });
		tmpl.keep = KeepConfig{};
		tmpl.keep->always = { "user.journals", "Skyrim.esm|0x0000000F" };
		tmpl.keep->quotas.push_back({ .category = "user.journals", .quota = 2, .restock = true });
		tmpl.categories = nlohmann::json::array({ nlohmann::json{ { "id", "user.journals" } } });
		RelinkFilters(tmpl, import.relinked);
		CHECK(tmpl.containers[0].categories == std::vector<std::string>{ "user.journals-2", "books" });
		CHECK(tmpl.displays[0].categories == std::vector<std::string>{ "user.journals-2.*" });
		CHECK(tmpl.keep->always == std::vector<std::string>{ "user.journals-2", "Skyrim.esm|0x0000000F" });
		CHECK(tmpl.keep->quotas[0].category == "user.journals-2");
		CHECK(tmpl.categories[0]["id"] == "user.journals-2");
	}
	SECTION("a meaning the player saved under another id links to it")
	{
		const std::vector carried{ Def(R"({ "id": "user.gems", "name": "Gems", "priority": 150, "match": { "formTypes": "MISC", "nameContains": "gem" } })") };
		const auto        import = ImportFilters(player, carried);
		CHECK(import.added.empty());
		CHECK(import.relinked.at("user.gems") == "user.my-gems");
	}
	SECTION("a new filter comes in as it is, its name made unique")
	{
		const std::vector carried{
			Def(R"({ "id": "user.letters", "name": "Letters", "priority": 150, "match": { "formTypes": "BOOK", "nameContains": "letter" } })"),
			Def(R"({ "id": "user.my-letters", "name": "journals", "priority": 150, "match": { "formTypes": "BOOK", "nameContains": "note" } })"),
		};
		const auto import = ImportFilters(player, carried);
		REQUIRE(import.added.size() == 2);
		CHECK(import.added[0].id == "user.letters");
		CHECK(import.added[0].name == "Letters");
		CHECK(import.added[1].id == "user.my-letters");
		CHECK(import.added[1].name == "journals (2)");  // "Journals" is the player's
		CHECK(import.relinked.empty());
	}
	CHECK(SameFilterMeaning(player[0], player[0]));
	CHECK_FALSE(SameFilterMeaning(player[0], player[1]));
}
