// Specificity (DESIGN §7.4): the more specific rule claims an item, whatever the container order, the master or the file
// order says. Explicit items, then the player's filters, then the deepest shipped category on the item's line, then
// broader ones; a destination that can't take the item hands it to the next most specific one, down to the master.

#include <algorithm>
#include <numeric>

#include <catch2/catch_test_macros.hpp>

#include "TestHelpers.h"
#include "dova/core/Preview.h"

using namespace dova::core;
using namespace dova::test;

namespace
{
	// Books as the shipped set has them (priorities from 00_Default.json), an OCF-like deeper category for journals, and
	// a shipped category whose priority is above a filter's (misc.dwemer 200 in 00_Default.json).
	constexpr std::string_view kShipped = R"({
		"$schema": "dovastash-categories-1",
		"categories": [
			{ "id": "books", "name": "Books" },
			{ "id": "books.skill", "name": "Skill books", "priority": 120, "match": { "formTypes": "BOOK", "bookTeaches": "Skill" } },
			{ "id": "books.notes", "name": "Notes & recipes", "priority": 110, "match": { "formTypes": "BOOK", "keywordsAny": "VendorItemNote" } },
			{ "id": "books.notes.journals", "name": "Journals & diaries", "priority": 110, "match": { "formTypes": "BOOK", "keywordsAny": "KIT_Book_Journal" } },
			{ "id": "books.other", "name": "Other books", "priority": 100, "match": { "formTypes": "BOOK" } },
			{ "id": "misc", "name": "Misc" },
			{ "id": "misc.dwemer", "name": "Dwemer", "priority": 200, "match": { "formTypes": "MISC", "keywordsAny": "DwemerScrap" } },
			{ "id": "misc.gems", "name": "Gems", "priority": 140, "match": { "formTypes": "MISC", "keywordsAny": "VendorItemGem" } },
			{ "id": "misc.clutter", "name": "Clutter", "priority": 10, "match": { "formTypes": "MISC" } },
			{ "id": "misc.clutter.valuables", "name": "Valuables", "priority": 10, "match": { "formTypes": "MISC", "keywordsAny": ["VendorItemGem", "VendorItemJewelry"] } }
		]
	})";

	constexpr std::string_view kJournalsFilter = R"({ "id": "user.journals", "name": "Journals Only", "parent": "books", "priority": 150,
		"match": { "formTypes": "BOOK", "nameContains": ["journal", "diary"] } })";
	constexpr std::string_view kCogsFilter = R"({ "id": "user.cogs", "name": "Cogs", "parent": "misc", "priority": 150,
		"match": { "categories": "misc.dwemer", "nameContains": "cog" } })";

	CategorySet With(std::initializer_list<std::string_view> a_filters)
	{
		std::string doc(kShipped);
		std::string extra;
		for (const auto f : a_filters) {
			extra += ",\n" + std::string(f);
		}
		doc.insert(doc.rfind(']'), extra);
		return CompileCategories(doc);
	}

	ItemInfo Book(std::string_view a_name, std::uint32_t a_id, std::initializer_list<const char*> a_keywords = {})
	{
		auto item = MakeItem(Sk(a_id), ItemType::Book);
		item.name = a_name;
		for (const auto* k : a_keywords) {
			item.keywords.emplace_back(k);
		}
		return item;
	}

	ItemInfo SkillBook(std::uint32_t a_id = 0x200)
	{
		auto item = Book("The Black Arrow", a_id);
		item.bookTeaches = BookTeaches::Skill;
		return item;
	}

	// A journal as KIT/OCF tag it: a note, and a journal below it.
	ItemInfo Journal(std::uint32_t a_id = 0x100) { return Book("Old Journal", a_id, { "VendorItemNote", "KIT_Book_Journal" }); }

	const FormRef kMaster = Sk(0xA000);
	const FormRef kBookcase = Sk(0xB000);      // books.*
	const FormRef kNotes = Sk(0xB001);         // books.notes
	const FormRef kJournalChest = Sk(0xB002);  // user.journals
	const FormRef kEverything = Sk(0xB003);    // *
	const FormRef kDeep = Sk(0xB004);          // books.notes.journals
	const FormRef kHand = Sk(0xB005);          // forms: the journal
	const FormRef kNotesAll = Sk(0xB006);      // books.notes.*

	Layout Home(std::initializer_list<ContainerBinding> a_containers)
	{
		Layout l;
		l.cell = Sk(0x165A7);
		l.master = kMaster;
		l.containers.assign(a_containers.begin(), a_containers.end());
		return l;
	}

	std::optional<FormRef> To(const Layout& a_layout, const CategorySet& a_set, const ItemInfo& a_item, ContainerAvailability a_available = {})
	{
		const auto dest = SortPlanner(a_layout, a_set, std::move(a_available)).ResolveDestination(a_item);
		return dest ? std::optional<FormRef>(dest->container) : std::nullopt;
	}

	ContainerAvailability Without(std::initializer_list<FormRef> a_gone)
	{
		std::vector<FormRef> gone(a_gone);
		return [gone](const FormRef& a_ref) { return std::ranges::find(gone, a_ref) == gone.end(); };
	}
}

TEST_CASE("ClaimOf: tiers, the item's line, depth, exact over wildcard", "[specificity]")
{
	const std::vector<std::string> matched{ "user.b", "user.a", "books.notes.journals", "books.notes", "books.other" };

	const auto filterB = ClaimOf("user.b", matched);
	const auto filterA = ClaimOf("user.a", matched);
	const auto anyFilter = ClaimOf("user.*", matched);
	REQUIRE(filterB);
	REQUIRE(filterA);
	REQUIRE(anyFilter);
	CHECK(*filterB > *filterA);    // the better-ranked filter
	CHECK(*filterB > *anyFilter);  // "user.x" before "user.*" on the same filter
	CHECK(*anyFilter > *filterA);  // "user.*" takes the best filter

	const auto deep = ClaimOf("books.notes.journals", matched);
	const auto parent = ClaimOf("books.notes", matched);
	const auto parentAll = ClaimOf("books.notes.*", matched);
	const auto books = ClaimOf("books.*", matched);
	const auto all = ClaimOf("*", matched);
	const auto other = ClaimOf("books.other", matched);
	for (const auto& c : { deep, parent, parentAll, books, all, other }) {
		REQUIRE(c);
		CHECK(c->tier == Claim::Tier::Category);
		CHECK(*filterA > *c);  // every filter beats every category
	}
	CHECK(*deep > *parent);
	CHECK(*parent > *parentAll);  // exact before a wildcard of the same depth
	CHECK(*parentAll > *books);
	CHECK(*books > *all);
	CHECK(*all > *other);  // "other books" is below the item's best category on the list: another line

	std::size_t at = 99;
	REQUIRE(ClaimOf("books.notes", matched, &at));
	CHECK(at == 2);  // the exact parent reaches the journal category

	CHECK_FALSE(ClaimOf("*", std::vector<std::string>{ "user.a" }));  // "*" never takes a filter
	CHECK_FALSE(ClaimOf("*", std::vector<std::string>{}));            // nor an item without a category
	CHECK_FALSE(ClaimOf("books.skill", matched));
	CHECK_FALSE(ClaimOf("books.notes", std::vector<std::string>{ "books.notes.journals" }));  // a parent the item doesn't match
	CHECK_FALSE(ClaimOf("bad pattern*", matched));
	CHECK(Claim::ItemClaim() > *filterB);
}

TEST_CASE("Specificity: every rank pair, the specific one wins", "[specificity][planner]")
{
	const auto set = With({ kJournalsFilter, kCogsFilter });
	const auto journal = Journal();

	SECTION("explicit item over a player filter")
	{
		const auto layout = Home({ { .ref = kJournalChest, .label = "Journals", .categories = { "user.journals" } },
			{ .ref = kHand, .label = "By hand", .forms = { journal.form } } });
		CHECK(To(layout, set, journal) == kHand);
	}
	SECTION("player filter over the deepest shipped category")
	{
		const auto layout = Home({ { .ref = kDeep, .label = "Journals (OCF)", .categories = { "books.notes.journals" } },
			{ .ref = kJournalChest, .label = "Journals", .categories = { "user.journals" } } });
		CHECK(To(layout, set, journal) == kJournalChest);
	}
	SECTION("player filter over a shipped category whose priority is higher than the filter's")
	{
		const auto cog = Misc(Sk(0x300), 1, { "DwemerScrap" });
		auto       named = cog;
		named.name = "Dwemer Cog";
		const auto layout = Home({ { .ref = kNotes, .label = "Dwemer", .categories = { "misc.dwemer" } },
			{ .ref = kJournalChest, .label = "Cogs", .categories = { "user.cogs" } } });
		CHECK(To(layout, set, named) == kJournalChest);
		CHECK(To(layout, set, cog) == kNotes);  // not a cog by name: the category takes it
	}
	SECTION("deepest category over its parent over the whole group over everything")
	{
		const auto layout = Home({ { .ref = kEverything, .label = "Everything", .categories = { "*" } },
			{ .ref = kBookcase, .label = "Books", .categories = { "books.*" } },
			{ .ref = kNotesAll, .label = "All notes", .categories = { "books.notes.*" } },
			{ .ref = kDeep, .label = "Journals (OCF)", .categories = { "books.notes.journals" } } });
		CHECK(To(layout, set, journal) == kDeep);
		auto l = layout;
		l.containers.pop_back();
		CHECK(To(l, set, journal) == kNotesAll);
		l.containers.pop_back();
		CHECK(To(l, set, journal) == kBookcase);
		l.containers.pop_back();
		CHECK(To(l, set, journal) == kEverything);
	}
	SECTION("an exact parent binding beats a broader wildcard that takes the deeper category")
	{
		// The old order walked the journal's categories best-first and stopped at the first bound one: "books.*" takes
		// books.notes.journals, so the Bookcase won over "Notes & recipes" (bound exactly, not as a group).
		const auto layout = Home({ { .ref = kBookcase, .label = "Books", .categories = { "books.*" } },
			{ .ref = kNotes, .label = "Notes", .categories = { "books.notes" } },
			{ .ref = kEverything, .label = "Everything", .categories = { "*" } } });
		CHECK(To(layout, set, journal) == kNotes);
		CHECK(To(layout, set, SkillBook()) == kBookcase);  // a skill book is no note: the Bookcase
		const auto note = Book("Letter", 0x101, { "VendorItemNote" });
		CHECK(To(layout, set, note) == kNotes);
	}
	SECTION("an exact id over a wildcard of the same depth")
	{
		const auto layout = Home({ { .ref = kNotesAll, .label = "All notes", .categories = { "books.notes.*" } },
			{ .ref = kNotes, .label = "Notes", .categories = { "books.notes" } } });
		CHECK(To(layout, set, Book("Letter", 0x101, { "VendorItemNote" })) == kNotes);
	}
	SECTION("different branches: the item's best category decides, as Classify ranks them (gems stay gems)")
	{
		const auto gem = Misc(Sk(0x400), 1, { "VendorItemGem" });
		const auto layout = Home({ { .ref = kDeep, .label = "Valuables", .categories = { "misc.clutter.valuables" } },
			{ .ref = kBookcase, .label = "Gems", .categories = { "misc.gems" } } });
		CHECK(To(layout, set, gem) == kBookcase);
	}
}

TEST_CASE("Specificity: the user's case, a Bookcase with Books and a chest with Journals Only", "[specificity][planner]")
{
	const auto set = With({ kJournalsFilter });
	const auto layout = Home({ { .ref = kBookcase, .label = "Bookcase", .categories = { "books.*" } },
		{ .ref = kJournalChest, .label = "Journals", .categories = { "user.journals" } } });
	const auto journal = Book("Thief's Journal", 0x100);  // no KIT/OCF keywords: Other books by category
	const auto skill = SkillBook();

	const std::vector inventory{ journal, skill };
	const auto       moves = SortPlanner(layout, set).Deposit(inventory, KeepRules{});
	REQUIRE(moves.size() == 2);
	CHECK(moves[0].to == ContainerRef(kJournalChest));
	CHECK(moves[1].to == ContainerRef(kBookcase));

	// The master is never in the way: listed first, binding everything, the journal still goes to its filter.
	auto withMaster = layout;
	withMaster.containers.insert(withMaster.containers.begin(), ContainerBinding{ .ref = kEverything, .label = "Everything", .categories = { "*" } });
	CHECK(To(withMaster, set, journal) == kJournalChest);

	// Sort all moves a journal that sits in the Bookcase to the filter's chest.
	const std::vector<ContainerContents> contents{ { kBookcase, { journal, skill } }, { kJournalChest, {} } };
	const auto                           sorted = SortPlanner(layout, set).SortAll(contents);
	REQUIRE(sorted.size() == 1);
	CHECK(sorted[0].form == journal.form);
	CHECK(sorted[0].to == ContainerRef(kJournalChest));

	// Distribute (master close, sort on arrival) does the same.
	const auto spread = SortPlanner(layout, set).Distribute(inventory);
	REQUIRE(spread.size() == 2);
	CHECK(spread[0].to == ContainerRef(kJournalChest));
	CHECK(spread[1].to == ContainerRef(kBookcase));
}

TEST_CASE("Specificity: ties between two filters never depend on file order", "[specificity][filters]")
{
	const auto journal = Book("Old journal", 0x100, { "VendorItemNote" });
	const auto firstOf = [&](std::initializer_list<std::string_view> a_filters) { return With(a_filters).MatchFilters(journal).front(); };

	SECTION("the one built on a narrower category")
	{
		constexpr std::string_view broad = R"({ "id": "user.a", "priority": 150, "match": { "categories": "books", "nameContains": "journal" } })";
		constexpr std::string_view narrow = R"({ "id": "user.b", "priority": 150, "match": { "categories": "books.notes", "nameContains": "journal" } })";
		CHECK(firstOf({ broad, narrow }) == "user.b");
		CHECK(firstOf({ narrow, broad }) == "user.b");
	}
	SECTION("then the one with more conditions")
	{
		constexpr std::string_view fewer = R"({ "id": "user.a", "priority": 150, "match": { "formTypes": "BOOK", "nameContains": "journal" } })";
		constexpr std::string_view more = R"({ "id": "user.b", "priority": 150, "match": { "formTypes": "BOOK", "nameContains": "journal", "nameNone": "new" } })";
		CHECK(firstOf({ fewer, more }) == "user.b");
		CHECK(firstOf({ more, fewer }) == "user.b");
	}
	SECTION("then the id, not the order they were saved in")
	{
		constexpr std::string_view zed = R"({ "id": "user.zed", "priority": 150, "match": { "formTypes": "BOOK", "nameContains": "journal" } })";
		constexpr std::string_view alpha = R"({ "id": "user.alpha", "priority": 150, "match": { "formTypes": "BOOK", "nameContains": "old" } })";
		CHECK(firstOf({ zed, alpha }) == "user.alpha");
		CHECK(firstOf({ alpha, zed }) == "user.alpha");
	}
	SECTION("a priority written by hand comes first")
	{
		constexpr std::string_view narrow = R"({ "id": "user.a", "priority": 150, "match": { "categories": "books.notes", "nameContains": "journal" } })";
		constexpr std::string_view raised = R"({ "id": "user.b", "priority": 160, "match": { "formTypes": "BOOK" } })";
		CHECK(firstOf({ narrow, raised }) == "user.b");
	}
	SECTION("the planner follows the same order whatever container lists the filter first")
	{
		constexpr std::string_view broad = R"({ "id": "user.a", "priority": 150, "match": { "categories": "books", "nameContains": "journal" } })";
		constexpr std::string_view narrow = R"({ "id": "user.b", "priority": 150, "match": { "categories": "books.notes", "nameContains": "journal" } })";
		for (const auto& set : { With({ broad, narrow }), With({ narrow, broad }) }) {
			const auto layout = Home({ { .ref = kBookcase, .label = "A", .categories = { "user.a" } }, { .ref = kNotes, .label = "B", .categories = { "user.b" } } });
			auto       swapped = layout;
			std::ranges::reverse(swapped.containers);
			CHECK(To(layout, set, journal) == kNotes);
			CHECK(To(swapped, set, journal) == kNotes);
		}
	}
}

TEST_CASE("Specificity: when the specific destination can't take the item, the next one does", "[specificity][planner]")
{
	const auto set = With({ kJournalsFilter });
	const auto layout = Home({ { .ref = kBookcase, .label = "Books", .categories = { "books.*" } },
		{ .ref = kNotes, .label = "Notes", .categories = { "books.notes" } },
		{ .ref = kDeep, .label = "Journals (OCF)", .categories = { "books.notes.journals" } },
		{ .ref = kJournalChest, .label = "Journals", .categories = { "user.journals" } },
		{ .ref = kHand, .label = "By hand", .forms = { Journal().form } } });
	const auto journal = Journal();

	CHECK(To(layout, set, journal) == kHand);
	CHECK(To(layout, set, journal, Without({ kHand })) == kJournalChest);
	CHECK(To(layout, set, journal, Without({ kHand, kJournalChest })) == kDeep);
	CHECK(To(layout, set, journal, Without({ kHand, kJournalChest, kDeep })) == kNotes);
	CHECK(To(layout, set, journal, Without({ kHand, kJournalChest, kDeep, kNotes })) == kBookcase);
	CHECK(To(layout, set, journal, Without({ kHand, kJournalChest, kDeep, kNotes, kBookcase })) == kMaster);
	// Nothing at all can take it: no destination, so it is not moved (never lost).
	CHECK_FALSE(To(layout, set, journal, Without({ kHand, kJournalChest, kDeep, kNotes, kBookcase, kMaster })));

	// Not set up in this home: a filter no container binds here is passed over.
	auto noFilter = layout;
	std::erase_if(noFilter.containers, [](const ContainerBinding& c) { return c.ref == kJournalChest || c.ref == kHand; });
	CHECK(To(noFilter, set, journal) == kDeep);
	// An ignored container is not set up either.
	auto ignored = layout;
	for (auto& c : ignored.containers) {
		c.ignored = c.ref == kHand || c.ref == kJournalChest || c.ref == kDeep;
	}
	CHECK(To(ignored, set, journal) == kNotes);

	// Deposit with the filter's chest out of reach: the journal goes to the next most specific container.
	const std::vector inventory{ journal };
	const auto        moves = SortPlanner(layout, set, Without({ kHand, kJournalChest })).Deposit(inventory, KeepRules{});
	REQUIRE(moves.size() == 1);
	CHECK(moves[0].to == ContainerRef(kDeep));
}

TEST_CASE("Specificity: the result never depends on the container order", "[specificity][planner]")
{
	const auto set = With({ kJournalsFilter, kCogsFilter });
	const auto journal = Journal();
	const auto plainJournal = Book("Ledger of a journal-keeper", 0x101, { "KIT_Book_Journal" });  // no VendorItemNote
	const auto note = Book("Letter", 0x102, { "VendorItemNote" });
	const auto skill = SkillBook();
	const auto gem = Misc(Sk(0x400), 1, { "VendorItemGem" });
	auto       cog = Misc(Sk(0x300), 1, { "DwemerScrap" });
	cog.name = "Dwemer Cog";

	const std::vector<ContainerBinding> containers{
		{ .ref = kBookcase, .label = "Books", .categories = { "books.*" } },
		{ .ref = kNotes, .label = "Notes", .categories = { "books.notes" } },
		{ .ref = kJournalChest, .label = "Journals", .categories = { "user.journals", "user.cogs" } },
		{ .ref = kEverything, .label = "Everything", .categories = { "*" } },
		{ .ref = kDeep, .label = "Valuables", .categories = { "misc.clutter.valuables" } },
		{ .ref = kNotesAll, .label = "Misc", .categories = { "misc.*" } },
	};
	struct Case
	{
		const ItemInfo* item;
		FormRef         to;
	};
	const std::vector<Case> cases{ { &journal, kJournalChest }, { &plainJournal, kJournalChest }, { &note, kNotes }, { &skill, kBookcase },
		{ &gem, kNotesAll }, { &cog, kJournalChest } };

	std::vector<std::size_t> order(containers.size());
	std::iota(order.begin(), order.end(), std::size_t{ 0 });
	int permutations = 0;
	do {
		Layout layout = Home({});
		for (const auto i : order) {
			layout.containers.push_back(containers[i]);
		}
		for (const auto& c : cases) {
			INFO("item " << c.item->name << ", permutation " << permutations);
			CHECK(To(layout, set, *c.item) == c.to);
		}
		++permutations;
	} while (std::ranges::next_permutation(order).found);
	CHECK(permutations == 720);
}

TEST_CASE("Specificity: the sell chest competes like any container, and wins only a tie", "[specificity][planner][sell]")
{
	const auto set = With({});
	const auto letter = Book("Letter", 0x101, { "VendorItemNote" });

	auto sellBroad = Home({ { .ref = kBookcase, .label = "Sell", .categories = { "books.*" }, .sell = true },
		{ .ref = kNotes, .label = "Notes", .categories = { "books.notes" } } });
	CHECK(To(sellBroad, set, letter) == kNotes);  // storage's narrower route wins

	auto sellNarrow = Home({ { .ref = kBookcase, .label = "Books", .categories = { "books.*" } },
		{ .ref = kNotes, .label = "Sell", .categories = { "books.notes" }, .sell = true } });
	CHECK(To(sellNarrow, set, letter) == kNotes);  // the sell chest's narrower route wins

	auto tie = Home({ { .ref = kBookcase, .label = "Books", .categories = { "books.notes" } },
		{ .ref = kNotes, .label = "Sell", .categories = { "books.notes" }, .sell = true } });
	CHECK(To(tie, set, letter) == kNotes);  // equal: the sell chest (DESIGN §8.8)
}

TEST_CASE("BindingClaim: a display's own items, then its categories, then a display without any", "[specificity][displays]")
{
	const auto set = With({ kJournalsFilter });
	const auto journal = Journal();
	const auto matched = set.MatchAll(journal);
	const std::vector<FormRef> none;
	const std::vector<FormRef> own{ journal.form };

	const auto preferred = BindingClaim(std::vector<std::string>{ "books.*" }, own, journal.form, matched, true);
	const auto filter = BindingClaim(std::vector<std::string>{ "books.*", "user.journals" }, none, journal.form, matched, true);
	const auto notes = BindingClaim(std::vector<std::string>{ "books.notes.*" }, none, journal.form, matched, true);
	const auto books = BindingClaim(std::vector<std::string>{ "books.*" }, none, journal.form, matched, true);
	const auto open = BindingClaim({}, none, journal.form, matched, true);
	REQUIRE(preferred);
	REQUIRE(filter);
	REQUIRE(notes);
	REQUIRE(books);
	REQUIRE(open);
	CHECK(*preferred > *filter);
	CHECK(*filter > *notes);
	CHECK(*notes > *books);
	CHECK(*books > *open);
	CHECK(open->tier == Claim::Tier::Open);

	CHECK_FALSE(BindingClaim({}, none, journal.form, matched, false));                                    // a container without bindings
	CHECK_FALSE(BindingClaim(std::vector<std::string>{ "misc.*" }, none, journal.form, matched, true));  // categories that don't take it
}

TEST_CASE("Backtest: a stack another filter ranks first for names that filter", "[specificity][filters][preview]")
{
	constexpr std::string_view broad = R"({ "id": "user.books", "name": "All books", "priority": 150, "match": { "formTypes": "BOOK" } })";
	const auto                 set = With({ kJournalsFilter, broad });
	const auto layout = Home({ { .ref = kJournalChest, .label = "Journals", .categories = { "user.journals" } }, { .ref = kBookcase, .label = "Books" } });
	const std::vector<FilterBacktestSource> sources{ { ContainerRef::Player(), { Journal(), SkillBook() } } };

	const auto lines = BacktestFilter(layout, set, "user.books", kBookcase, sources);
	REQUIRE(lines.size() == 2);
	CHECK_FALSE(lines[0].comes);  // the journal: Journals Only ranks first (more conditions)
	CHECK(lines[0].reason == Destination::Reason::Category);
	CHECK(lines[0].category == "user.journals");
	CHECK(lines[0].elsewhere == kJournalChest);
	CHECK(lines[1].comes);  // the skill book comes
}
