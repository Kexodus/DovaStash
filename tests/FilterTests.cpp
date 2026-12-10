// Player filters (DESIGN §7.3): name tests and nested matches in the category engine, the precedence rules, the
// builder's model (FilterSpec) to a category and back, the Filters.json text and templates that carry filters.

#include <catch2/catch_test_macros.hpp>

#include <nlohmann/json.hpp>

#include "TestHelpers.h"
#include "dova/core/Icons.h"
#include "dova/core/Preview.h"

using namespace dova::core;
using namespace dova::test;

namespace
{
	constexpr std::string_view kBooks = R"({
		"$schema": "dovastash-categories-1",
		"categories": [
			{ "id": "books", "name": "Books" },
			{ "id": "books.notes", "name": "Notes", "priority": 100, "match": { "formTypes": "BOOK", "keywordsAny": "VendorItemNote" } },
			{ "id": "books.other", "name": "Other books", "priority": 90, "match": { "formTypes": "BOOK" } },
			{ "id": "weapons", "name": "Weapons", "priority": 100, "match": { "formTypes": "WEAP" } },
			{ "id": "misc", "name": "Misc", "priority": 10, "match": { "formTypes": "MISC" } }
		]
	})";

	constexpr std::string_view kJournals = R"({ "id": "user.journals", "name": "Journals", "parent": "books", "priority": 150,
		"match": { "formTypes": "BOOK", "nameContains": ["journal", "diary"] } })";

	ItemInfo Book(std::string_view a_name, std::uint32_t a_id = 0x100, bool a_note = false)
	{
		auto item = MakeItem(Sk(a_id), ItemType::Book);
		item.name = a_name;
		if (a_note) {
			item.keywords.emplace_back("VendorItemNote");
		}
		return item;
	}

	CategorySet WithFilters(std::initializer_list<std::string_view> a_filters)
	{
		std::string doc(kBooks);
		std::string extra;
		for (const auto f : a_filters) {
			extra += ",\n" + std::string(f);
		}
		doc.insert(doc.rfind(']'), extra);
		return CompileCategories(doc);
	}

	FilterSpec Journals()
	{
		FilterSpec spec;
		spec.id = "user.journals";
		spec.name = "Journals";
		spec.groups.push_back(FilterGroup{ false, { { FilterField::Type, false, "BOOK" }, { FilterField::Name, false, "journal" } } });
		return spec;
	}

	KeepRules NoKeep()
	{
		KeepConfig cfg;
		cfg.inherit = false;
		Diagnostics diags;
		return KeepRules::Compile(cfg, nullptr, diags);
	}

	const FormRef kMaster = Sk(0xA000);
	const FormRef kShelf = Sk(0xB000);    // books.*
	const FormRef kNotes = Sk(0xB001);    // books.notes
	const FormRef kJournalChest = Sk(0xB002);
	const FormRef kEverything = Sk(0xB003);  // "*"
}

TEST_CASE("Name tests are case-insensitive substrings, scalar or list", "[filters][categories]")
{
	const auto set = WithFilters({ kJournals });
	CHECK(set.ItemMatches("user.journals", Book("Ulfric's JOURNAL")));
	CHECK(set.ItemMatches("user.journals", Book("Diary of a Merchant")));
	CHECK_FALSE(set.ItemMatches("user.journals", Book("The Lusty Argonian Maid")));
	auto sword = Weapon(Sk(0x200), WeaponType::OneHandSword);
	sword.name = "Journal Sword";
	CHECK_FALSE(set.ItemMatches("user.journals", sword));  // Type is Book AND the name

	const auto none = CompileCategories(R"({ "$schema": "dovastash-categories-1", "categories": [
		{ "id": "user.plain", "match": { "formTypes": "BOOK", "nameNone": "journal" } } ] })");
	CHECK(none.ItemMatches("user.plain", Book("A book")));
	CHECK_FALSE(none.ItemMatches("user.plain", Book("Old Journal")));
}

TEST_CASE("Name folding covers UTF-8 letters beyond ASCII", "[filters]")
{
	CHECK(FoldName("JOURNAL") == "journal");
	CHECK(FoldName("\xC3\x89TUDE") == "\xC3\xA9tude");                      // ÉTUDE -> étude
	CHECK(FoldName("\xD0\x94\xD0\x9D\xD0\x95\xD0\x92") == "\xD0\xB4\xD0\xBD\xD0\xB5\xD0\xB2");  // ДНЕВ -> днев
	CHECK(FoldName("\xC5\x81\xC3\x93" "D" "\xC5\xB9") == "\xC5\x82\xC3\xB3" "d" "\xC5\xBA");    // ŁÓDŹ -> łódź
	CHECK(FoldName("\xFF\xFEraw") == "\xFF\xFEraw");  // not UTF-8: bytes kept
}

TEST_CASE("A renamed copy is tested by its own name", "[filters]")
{
	const auto set = WithFilters({ kJournals });
	auto       renamed = Book("My notes");  // the base form is a journal, the player renamed this copy
	renamed.customized = true;
	CHECK_FALSE(set.ItemMatches("user.journals", renamed));
	auto named = Book("Book of things");
	named.name = "Travel journal";  // the plugin hands over the copy's own name (ExtraTextDisplayData)
	named.customized = true;
	CHECK(set.ItemMatches("user.journals", named));
}

TEST_CASE("any, all and not nest whole matches", "[filters][categories]")
{
	const auto set = CompileCategories(R"({ "$schema": "dovastash-categories-1", "categories": [
		{ "id": "user.a", "match": { "formTypes": "BOOK", "any": [ { "nameContains": "journal" }, { "keywordsAny": "VendorItemNote" } ] } },
		{ "id": "user.b", "match": { "all": [ { "nameContains": "old" }, { "nameContains": "journal" } ] } },
		{ "id": "user.c", "match": { "formTypes": "BOOK", "not": { "nameContains": "journal" } } },
		{ "id": "user.d", "match": { "not": [ { "formTypes": "WEAP" }, { "formTypes": "MISC" } ] } }
	] })");
	CHECK(set.ItemMatches("user.a", Book("My Journal")));
	CHECK(set.ItemMatches("user.a", Book("A note", 0x101, true)));
	CHECK_FALSE(set.ItemMatches("user.a", Book("A book")));
	CHECK(set.ItemMatches("user.b", Book("Old Journal")));
	CHECK_FALSE(set.ItemMatches("user.b", Book("New Journal")));
	CHECK(set.ItemMatches("user.c", Book("A book")));
	CHECK_FALSE(set.ItemMatches("user.c", Book("Journal")));
	CHECK(set.ItemMatches("user.d", Book("A book")));
	CHECK_FALSE(set.ItemMatches("user.d", Misc(Sk(0x300))));

	Diagnostics diags;
	(void)CompileCategories(R"({ "$schema": "dovastash-categories-1", "categories": [ { "id": "user.x", "match": { "any": 5 } } ] })", diags);
	CHECK(diags.HasErrors());
}

TEST_CASE("A filter is never the primary category, and ranks above shipped ones", "[filters][categories]")
{
	const auto set = WithFilters({ kJournals });
	const auto journal = Book("Old Journal", 0x100, true);
	CHECK(set.Classify(journal) == "books.notes");  // keep rules, Retrieve and counts see the shipped category
	const auto all = set.MatchAll(journal);
	REQUIRE(all.size() == 3);
	CHECK(all.front() == "user.journals");
	CHECK(set.MatchFilters(journal) == std::vector<std::string>{ "user.journals" });
	CHECK(set.PatternTakes("user.journals", journal, set.Classify(journal)));
	CHECK(set.PatternTakes("user.*", journal, set.Classify(journal)));
	CHECK(set.PatternTakes("books.*", journal, set.Classify(journal)));
	CHECK_FALSE(set.PatternTakes("user.journals", Book("Atlas"), set.Classify(Book("Atlas"))));

	const auto* c = set.Find("user.journals");
	REQUIRE(c);
	CHECK(c->user);
	CHECK(c->parent == "books");
	CHECK_FALSE(set.Find("books.notes")->user);
}

TEST_CASE("Among filters of equal priority, more conditions are checked first", "[filters][categories]")
{
	const auto set = WithFilters({ R"({ "id": "user.books", "priority": 150, "match": { "formTypes": "BOOK" } })",
		R"({ "id": "user.old-journals", "priority": 150, "match": { "formTypes": "BOOK", "nameContains": "journal", "nameNone": "new" } })" });
	const auto all = set.MatchAll(Book("Old journal"));
	REQUIRE(all.size() >= 2);
	CHECK(all[0] == "user.old-journals");
	CHECK(all[1] == "user.books");
}

TEST_CASE("Planner: a filter beats its shipped category, learned wins unless Beats learned, explicit always wins", "[filters][planner]")
{
	Layout layout;
	layout.cell = Sk(0x165A7);
	layout.master = kMaster;
	layout.containers.push_back({ .ref = kNotes, .label = "Notes", .categories = { "books.notes" } });
	layout.containers.push_back({ .ref = kJournalChest, .label = "Journals", .categories = { "user.journals" } });
	layout.containers.push_back({ .ref = kShelf, .label = "Shelf", .categories = { "books.*" } });

	const auto journal = Book("Old Journal", 0x100, true);
	{
		const auto set = WithFilters({ kJournals });
		const auto dest = SortPlanner(layout, set).ResolveDestination(journal);
		REQUIRE(dest);
		CHECK(dest->container == kJournalChest);
		CHECK(dest->category == "user.journals");

		auto learned = layout;
		learned.learned[journal.form] = kShelf;
		CHECK(SortPlanner(learned, set).ResolveDestination(journal)->container == kShelf);  // learned wins by default

		auto fixed = learned;
		fixed.containers[0].forms.push_back(journal.form);
		CHECK(SortPlanner(fixed, set).ResolveDestination(journal)->container == kNotes);  // a hand-set item route wins
	}
	{
		const auto set = WithFilters({ R"({ "id": "user.journals", "priority": 150, "overLearned": true, "match": { "formTypes": "BOOK", "nameContains": "journal" } })" });
		auto learned = layout;
		learned.learned[journal.form] = kShelf;
		CHECK(SortPlanner(learned, set).ResolveDestination(journal)->container == kJournalChest);  // Beats learned
		auto fixed = learned;
		fixed.containers[0].forms.push_back(journal.form);
		CHECK(SortPlanner(fixed, set).ResolveDestination(journal)->container == kNotes);  // still not over a hand-set route
	}
}

TEST_CASE("Planner: a filter no container here names changes nothing", "[filters][planner]")
{
	const auto set = WithFilters({ kJournals });
	Layout     layout;
	layout.cell = Sk(0x165A7);
	layout.master = kMaster;
	layout.containers.push_back({ .ref = kEverything, .label = "Everything", .categories = { "*" } });
	layout.containers.push_back({ .ref = kNotes, .label = "Notes", .categories = { "books.notes" } });
	// "*" would take the filter's category first if it counted; it does not: the note goes where it went before.
	CHECK(SortPlanner(layout, set).ResolveDestination(Book("Old Journal", 0x100, true))->container == kNotes);

	// A binding to a filter that is gone is kept and skipped: nothing moves to it.
	const auto plain = CompileCategories(kBooks);
	layout.containers.push_back({ .ref = kJournalChest, .label = "Journals", .categories = { "user.journals" } });
	CHECK(SortPlanner(layout, plain).ResolveDestination(Book("Old Journal", 0x100, true))->container == kNotes);
}

TEST_CASE("Retrieve and keep rules take a filter's items by its id", "[filters][planner][keep]")
{
	const auto set = WithFilters({ kJournals });
	Layout     layout;
	layout.cell = Sk(0x165A7);
	layout.master = kMaster;
	layout.containers.push_back({ .ref = kJournalChest, .label = "Journals", .categories = { "user.journals" } });
	const SortPlanner planner(layout, set);
	std::vector<ContainerContents> contents{ { kJournalChest, { Book("Old Journal", 0x100), Book("Atlas", 0x101) } } };
	CHECK(planner.Retrieve(contents, "user.journals").size() == 1);
	CHECK(planner.Retrieve(contents, "books.*").size() == 2);

	KeepConfig cfg;
	cfg.inherit = false;
	cfg.always = { "user.journals" };
	Diagnostics diags;
	const auto  keep = KeepRules::Compile(cfg, nullptr, diags);
	const std::vector inventory{ Book("Old Journal", 0x100), Book("Atlas", 0x101) };
	const auto  counts = keep.ComputeKeepCounts(inventory, set);
	CHECK(counts == std::vector<std::int32_t>{ 1, 0 });
}

TEST_CASE("Builder: the Journals example becomes one flat match and back", "[filters][builder]")
{
	const auto set = CompileCategories(kBooks);
	const auto def = FilterToCategory(Journals(), set);
	CHECK(def.id == "user.journals");
	CHECK(def.priority == kFilterPriority);
	CHECK(def.parent == "books");
	const auto json = nlohmann::json::parse(CategoryToJson(def).dump());
	CHECK(json == nlohmann::json::parse(R"({ "id": "user.journals", "name": "Journals", "parent": "books", "priority": 150,
		"match": { "formTypes": ["BOOK"], "nameContains": ["journal"] } })"));

	const auto back = FilterFromCategory(def);
	REQUIRE(back);
	CHECK(*back == Journals());
}

TEST_CASE("Builder: groups, Any, negation and Beats learned round-trip", "[filters][builder]")
{
	const auto set = CompileCategories(kBooks);
	FilterSpec spec;
	spec.id = "user.reading";
	spec.name = "Reading";
	spec.overLearned = true;
	spec.groups.push_back(FilterGroup{ false, { { FilterField::Type, false, "book" }, { FilterField::Name, true, "recipe" },
												  { FilterField::Plugin, true, "Skyrim.esm" }, { FilterField::Enchanted, false, "false" } } });
	spec.groups.push_back(FilterGroup{ true, { { FilterField::Name, false, "journal" }, { FilterField::Keyword, false, "VendorItemNote" } } });
	spec.groups.push_back(FilterGroup{ true, { { FilterField::Name, false, "old" }, { FilterField::Name, false, "worn" } } });

	const auto def = FilterToCategory(spec, set);
	CHECK(def.overLearned);
	CHECK(def.match.formTypes == std::vector{ ItemType::Book });
	CHECK(def.match.any.size() == 2);  // Name contains journal or Keyword is VendorItemNote
	CHECK(def.match.nameContains == std::vector<std::string>{ "old", "worn" });  // an Any group of one field is one list
	CHECK(def.match.all.empty());
	Diagnostics compileDiags;
	const auto  set2 = CategorySet::Compile(std::vector{ def }, {}, compileDiags);
	auto       item = Book("Old journal of recipes", 0x100);
	item.form = FormRef{ "Mod.esp", 0x800 };
	CHECK_FALSE(set2.ItemMatches("user.reading", item));  // "recipe"
	item.name = "Old journal";
	CHECK(set2.ItemMatches("user.reading", item));
	item.name = "New journal";
	CHECK_FALSE(set2.ItemMatches("user.reading", item));  // neither old nor worn
	item.form = Sk(0x800);
	item.name = "Old journal";
	CHECK_FALSE(set2.ItemMatches("user.reading", item));  // Plugin is not Skyrim.esm

	// Read back: the same rows, values canonical; a second read writes the same category.
	const auto back = FilterFromCategory(def);
	REQUIRE(back);
	CHECK(back->overLearned);
	CHECK(nlohmann::json::parse(CategoryToJson(FilterToCategory(*back, set)).dump()) == nlohmann::json::parse(CategoryToJson(def).dump()));
	std::size_t rows = 0;
	for (const auto& g : back->groups) {
		rows += g.conditions.size();
	}
	CHECK(rows == 8);
}

TEST_CASE("Builder: what it refuses, and what it cannot show", "[filters][builder]")
{
	FilterSpec spec = Journals();
	CHECK_FALSE(FilterProblem(spec));
	spec.name = "  ";
	CHECK(FilterProblem(spec));
	spec = Journals();
	spec.groups.clear();
	CHECK(FilterProblem(spec) == "no condition");
	spec = Journals();
	spec.groups[0].conditions[0].value = "Sword";
	CHECK(FilterProblem(spec));

	CategoryDef def;
	def.id = "user.x";
	def.match.formLists = std::vector{ Sk(0x10) };
	CHECK_FALSE(FilterFromCategory(def));  // works, but not in the builder
}

TEST_CASE("Builder: new ids, parents and the page's JSON", "[filters][builder]")
{
	const auto taken = [](std::string_view a_id) { return a_id == "user.old-journals"; };
	CHECK(NewFilterId("Old Journals!", taken) == "user.old-journals-2");
	CHECK(NewFilterId("Journals", taken) == "user.journals");
	CHECK(NewFilterId("???", {}) == "user.filter");

	const auto set = CompileCategories(kBooks);
	FilterSpec bows;
	bows.name = "Bows";
	bows.groups.push_back(FilterGroup{ false, { { FilterField::WeaponType, false, "Bow" } } });
	CHECK(FilterParent(bows, set) == "weapons");
	FilterSpec keys;
	keys.groups.push_back(FilterGroup{ false, { { FilterField::Type, false, "KEYM" } } });
	CHECK(FilterParent(keys, set).empty());  // no "keys" group here

	const auto json = FilterSpecToJson(Journals());
	CHECK(json["groups"][0]["conditions"][1]["field"] == "name");
	CHECK(json["groups"][0]["conditions"][1]["op"] == "is");
	const auto back = FilterSpecFromJson(json);
	REQUIRE(back);
	CHECK(*back == Journals());
	CHECK_FALSE(FilterSpecFromJson(nlohmann::json::parse(R"({ "name": "x", "groups": [ { "conditions": [ { "field": "colour" } ] } ] })")));
}

TEST_CASE("Filters.json is a categories file", "[filters]")
{
	const auto set = CompileCategories(kBooks);
	const std::vector defs{ FilterToCategory(Journals(), set) };
	const auto text = SerializeFilters(defs);
	Diagnostics diags;
	const auto parsed = ParseCategoryText(text, "Filters.json", diags);
	CHECK(diags.Items().empty());
	REQUIRE(parsed.size() == 1);
	CHECK(parsed[0].id == "user.journals");
	CHECK(parsed[0].parent == "books");
	CHECK(parsed[0].priority == 150);
}

TEST_CASE("Templates carry the filters they use", "[filters][templates]")
{
	const auto set = WithFilters({ kJournals, R"({ "id": "user.unused", "priority": 150, "match": { "formTypes": "MISC" } })" });
	Layout     layout;
	layout.cell = Sk(0x165A7);
	layout.master = kMaster;
	layout.containers.push_back({ .ref = kJournalChest, .label = "Journals", .categories = { "user.journals", "books.notes" } });
	auto tmpl = ExportAsTemplate(layout);
	CHECK(CarryFilters(tmpl, set) == 1);
	REQUIRE(tmpl.categories.size() == 1);
	CHECK(tmpl.categories[0]["id"] == "user.journals");

	// Through the file and back.
	Diagnostics diags;
	const auto  reread = ParseLayoutText(SerializeLayout(tmpl), "Templates/User/Home.json", diags);
	REQUIRE(reread);
	const auto carried = CarriedFilters(*reread, "Templates/User/Home.json", diags);
	REQUIRE(carried.size() == 1);
	CHECK(carried[0].name == "Journals");
	CHECK_FALSE(diags.HasErrors());

	// The template's check knows the carried filter; applying it leaves the filter to the player's file.
	Diagnostics lint;
	ValidateLayoutCategories(*reread, CompileCategories(kBooks), "t", lint);
	CHECK(lint.Empty());
	const auto applied = ApplyTemplate(TemplateCandidate{ "Templates/User/Home.json", *reread });
	CHECK(applied.categories.empty());

	// A template never redefines a shipped category.
	Layout bad = *reread;
	bad.categories.push_back(nlohmann::json::parse(R"({ "id": "books.notes", "match": { "formTypes": "MISC" } })"));
	Diagnostics warn;
	CHECK(CarriedFilters(bad, "t", warn).size() == 1);
	CHECK(warn.WarningCount() == 1);
}

TEST_CASE("A filter tests the item's primary category and what lies below it", "[filters][categories]")
{
	const auto set = WithFilters({
		R"({ "id": "user.notes", "name": "My notes", "priority": 150, "match": { "categories": "books.notes", "nameContains": "bounty" } })",
		R"({ "id": "user.books", "name": "All books", "priority": 150, "match": { "categories": ["books.*"] } })",
		R"({ "id": "user.unread", "name": "Not notes", "priority": 150, "match": { "formTypes": "BOOK", "not": { "categories": "books.notes" } } })",
	});
	REQUIRE(set.Size() == 8);
	const auto bounty = Book("Bounty for Crowstooth", 0x100, true);  // books.notes
	const auto lore = Book("The Bounty of Old", 0x101);              // books.other
	CHECK(set.ItemMatches("user.notes", bounty));
	CHECK_FALSE(set.ItemMatches("user.notes", lore));  // a bounty in the name, but not a note
	CHECK(set.ItemMatches("user.books", bounty));
	CHECK(set.ItemMatches("user.books", lore));
	CHECK_FALSE(set.ItemMatches("user.books", Weapon(Sk(0x200), WeaponType::Bow)));
	CHECK_FALSE(set.ItemMatches("user.unread", bounty));
	CHECK(set.ItemMatches("user.unread", lore));
	// The primary category is still the shipped one, and MatchFilters sees the category tests.
	CHECK(set.Classify(bounty) == "books.notes");
	CHECK(set.MatchFilters(bounty) == std::vector<std::string>{ "user.notes", "user.books" });
	CHECK(set.MatchFilters(Misc(Sk(0x300))).empty());
}

TEST_CASE("Only a filter can test categories, and never a filter", "[filters][categories]")
{
	Diagnostics diags;
	const auto  set = CompileCategories(R"({ "$schema": "dovastash-categories-1", "categories": [
		{ "id": "books", "name": "Books" },
		{ "id": "books.other", "priority": 90, "match": { "formTypes": "BOOK" } },
		{ "id": "books.loop", "priority": 100, "match": { "categories": "books.other" } },
		{ "id": "user.a", "priority": 150, "match": { "categories": "user.b" } },
		{ "id": "user.b", "priority": 150, "match": { "any": { "categories": "user.*" } } },
		{ "id": "user.c", "priority": 150, "match": { "categories": "books.other.*" } }
	] })", diags);
	CHECK(diags.HasErrors());
	CHECK_FALSE(set.Find("books.loop"));
	CHECK_FALSE(set.Find("user.a"));
	CHECK_FALSE(set.Find("user.b"));
	REQUIRE(set.Find("user.c"));
	CHECK(set.Find("user.c")->match.categories == std::vector<std::string>{ "books.other" });  // "x.*" is read as "x"
	CHECK(set.ItemMatches("user.c", Book("Any book")));
}

TEST_CASE("Builder: Category rows write categories, read back and name the group", "[filters][builder]")
{
	const auto set = CompileCategories(kBooks);
	FilterSpec spec;
	spec.id = "user.bounties";
	spec.name = "Bounties";
	spec.groups.push_back(FilterGroup{ false, { { FilterField::Category, false, "books.notes.*" }, { FilterField::Name, false, "bounty" } } });
	CHECK_FALSE(FilterProblem(spec));
	const auto def = FilterToCategory(spec, set);
	CHECK(def.parent == "books");
	CHECK(nlohmann::json::parse(CategoryToJson(def).dump()) == nlohmann::json::parse(R"({ "id": "user.bounties", "name": "Bounties", "parent": "books",
		"priority": 150, "match": { "nameContains": ["bounty"], "categories": ["books.notes"] } })"));
	const auto back = FilterFromCategory(def);
	REQUIRE(back);
	REQUIRE(back->groups.size() == 1);
	CHECK(back->groups[0].conditions[0] == FilterCondition{ FilterField::Category, false, "books.notes" });

	// Several categories under Any are one list; "is not" nests; a filter's id is not a value it can have.
	FilterSpec any;
	any.id = "user.any";
	any.name = "Any";
	any.groups.push_back(FilterGroup{ true, { { FilterField::Category, false, "books.notes" }, { FilterField::Category, false, "misc" } } });
	any.groups.push_back(FilterGroup{ false, { { FilterField::Category, true, "books.other" } } });
	const auto anyDef = FilterToCategory(any, set);
	CHECK(anyDef.match.categories == std::vector<std::string>{ "books.notes", "misc" });
	REQUIRE(anyDef.match.none.size() == 1);
	CHECK(anyDef.match.none[0].categories == std::vector<std::string>{ "books.other" });
	const auto anyBack = FilterFromCategory(anyDef);
	REQUIRE(anyBack);
	CHECK(nlohmann::json::parse(CategoryToJson(FilterToCategory(*anyBack, set)).dump()) == nlohmann::json::parse(CategoryToJson(anyDef).dump()));
	any.groups[1].conditions[0].value = "user.journals";
	CHECK(FilterProblem(any));
	CHECK(FilterSpecFromJson(nlohmann::json::parse(R"({ "name": "x", "groups": [ { "conditions": [ { "field": "category", "value": "books" } ] } ] })"))->groups[0].conditions[0].field == FilterField::Category);
}

TEST_CASE("Categories that require a plugin are left out without it", "[categories]")
{
	Diagnostics diags;
	auto        defs = ParseCategoryText(R"({ "$schema": "dovastash-categories-1", "categories": [
		{ "id": "books.notes.journals", "requires": "OCF.esp", "priority": 110, "match": { "formTypes": "BOOK", "keywordsAny": "OCF_BookTextJournal" } },
		{ "id": "books.notes.letters", "requires": ["OCF.esp", "KIT.esp"], "priority": 110, "match": { "formTypes": "BOOK", "keywordsAny": "OCF_BookTextMissive" } },
		{ "id": "books.other", "priority": 100, "match": { "formTypes": "BOOK" } }
	] })", "t.json", diags);
	CHECK(diags.Items().empty());
	REQUIRE(defs.size() == 3);
	CHECK(defs[1].requiresPlugins == std::vector<std::string>{ "OCF.esp", "KIT.esp" });
	CHECK(nlohmann::json::parse(CategoryToJson(defs[0]).dump())["requires"] == "OCF.esp");

	auto kitOnly = defs;
	CHECK(DropUnmetRequirements(kitOnly, [](std::string_view p) { return p == "KIT.esp"; }) == 1);
	REQUIRE(kitOnly.size() == 2);
	CHECK(kitOnly[0].id == "books.notes.letters");  // any one of its plugins will do
	auto none = defs;
	CHECK(DropUnmetRequirements(none, {}) == 2);
	auto all = defs;
	CHECK(DropUnmetRequirements(all, [](std::string_view) { return true; }) == 0);
}

TEST_CASE("Backtest: what a filter bound to a container would bring, and what stays", "[filters][planner][preview]")
{
	Layout layout;
	layout.cell = Sk(0x165A7);
	layout.master = kMaster;
	layout.containers.push_back({ .ref = kNotes, .label = "Notes", .categories = { "books.notes" } });
	layout.containers.push_back({ .ref = kJournalChest, .label = "Journals", .categories = {} });
	layout.containers.push_back({ .ref = kShelf, .label = "Shelf", .categories = { "books.*" } });
	const auto journal = Book("Old Journal", 0x100, true);
	const auto learnedJournal = Book("Learned Journal", 0x101, true);
	const auto lore = Book("The Lusty Argonian Maid", 0x102);
	const auto inChest = Book("Kept Journal", 0x103);
	layout.learned[learnedJournal.form] = kShelf;

	const std::vector<FilterBacktestSource> sources{
		{ ContainerRef::Player(), { journal, lore } },
		{ ContainerRef(kShelf), { learnedJournal } },
		{ ContainerRef(kJournalChest), { inChest } },
	};
	{
		const auto set = WithFilters({ kJournals });
		const auto lines = BacktestFilter(layout, set, "user.journals", kJournalChest, sources);
		REQUIRE(lines.size() == 2);  // the maid is not a journal; the chest's own journal is there already
		CHECK(lines[0].source == 0);
		CHECK(lines[0].comes);
		CHECK_FALSE(lines[1].comes);  // learned elsewhere: it stays on the shelf
		CHECK_FALSE(lines[1].elsewhere);
		CHECK(lines[1].reason == Destination::Reason::Learned);
		CHECK(lines[1].beatsLearned);  // Beats learned would bring it
		CHECK(layout.containers[1].categories.empty());  // the layout itself is untouched
	}
	{
		const auto set = WithFilters({ R"({ "id": "user.journals", "priority": 150, "overLearned": true, "match": { "formTypes": "BOOK", "nameContains": "journal" } })" });
		const auto lines = BacktestFilter(layout, set, "user.journals", kJournalChest, sources);
		REQUIRE(lines.size() == 2);
		CHECK(lines[1].comes);
	}
}

TEST_CASE("A filter's icon: the one most of its stacks wear, else none", "[filters][icons]")
{
	const IconRef note{ "skyui/icons_item_psychosteve.swf", "book_note", std::nullopt };
	const IconRef tome{ "skyui/icons_item_psychosteve.swf", "book_tome", std::nullopt };
	const IconRef scroll{ "I4/books.swf", "scroll", 0xCBBF9A };
	CHECK(DominantIcon(std::vector{ note, note, tome }) == note);
	CHECK_FALSE(DominantIcon(std::vector{ note, tome }));  // a tie
	CHECK_FALSE(DominantIcon(std::vector{ note, note, tome, tome, scroll }));  // the most, but not most of them
	CHECK_FALSE(DominantIcon(std::vector<IconRef>{}));
	CHECK(DominantIcon(std::vector{ scroll, IconRef{}, IconRef{} }) == scroll);  // stacks with no icon don't count
	auto other = scroll;
	other.color = 0x112233;
	CHECK_FALSE(DominantIcon(std::vector{ scroll, other }));  // a colour makes it another icon
}

TEST_CASE("A filter's category: the deepest one holding most of its stacks", "[filters][icons]")
{
	using V = std::vector<std::string>;
	CHECK(DominantCategory(V{ "books.notes", "books.notes", "books.skill" }) == "books.notes");
	CHECK(DominantCategory(V{ "books.notes", "books.notes.journals", "books.notes.letters" }) == "books.notes");  // holds all three
	CHECK(DominantCategory(V{ "books.notes.journals", "books.notes.journals", "books.notes" }) == "books.notes.journals");
	CHECK(DominantCategory(V{ "books.skill", "books.spelltomes", "weapons" }) == "books");  // a group, when its children split
	CHECK_FALSE(DominantCategory(V{ "books.skill", "weapons.swords" }));                    // half is not most
	CHECK(DominantCategory(V{ "", "", "Books.Notes" }) == "books.notes");                    // unclassified stacks don't count
	CHECK_FALSE(DominantCategory(V{}));
}
