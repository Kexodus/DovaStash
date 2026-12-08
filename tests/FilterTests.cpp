// Player filters (DESIGN §7.3): name tests and nested matches in the category engine, the precedence rules, the
// builder's model (FilterSpec) to a category and back, the Filters.json text and templates that carry filters.

#include <catch2/catch_test_macros.hpp>

#include <nlohmann/json.hpp>

#include "TestHelpers.h"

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
	CHECK(diags.Empty());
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
