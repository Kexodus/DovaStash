// The home's own stock (HomeStock.h, DESIGN §8.1a) and gold, which is never sold (DESIGN §8.8).

#include <catch2/catch_test_macros.hpp>

#include <algorithm>

#include "TestHelpers.h"

#include "dova/core/HomeStock.h"
#include "dova/core/Sell.h"
#include "dova/core/Template.h"

using namespace dova::core;
using namespace dova::test;

namespace
{
	const FormRef kCell = Sk(0x165A7);
	const FormRef kMaster = Sk(0xB00);
	const FormRef kWeapons = Sk(0xB01);
	const FormRef kFood = Sk(0xB02);
	const FormRef kSack = Sk(0xB03);      // the sell chest (misc.clutter), like Whitepeak Tower's Large Sack
	const FormRef kClutter = Sk(0xB04);   // a storage container that binds misc.clutter too
	const FormRef kKeepsake = Sk(0xB05);  // in the layout with no job (added by Learn, or a home's Test Chest)
	const FormRef kIgnored = Sk(0xB06);
	const FormRef kRack = Sk(0xB07);      // a display
	const FormRef kAreaMaster = Sk(0xB08);
	const FormRef kAreaCell = Sk(0xB09);

	const FormRef kSword = Sk(0x12EB7);
	const FormRef kGarlic = Sk(0x23D77);
	const FormRef kClothesIron = Sk(0x67180);
	const FormRef kPot = Sk(0x318FA);
	const FormRef kGem = Sk(0x63B42);

	constexpr std::string_view kCategories = R"({
		"$schema": "dovastash-categories-1",
		"categories": [
			{ "id": "weapons.swords", "match": { "formTypes": ["WEAP"], "weaponTypes": ["OneHandSword"] } },
			{ "id": "alchemy.food", "match": { "formTypes": ["ALCH"], "alchemy": ["Food"] } },
			{ "id": "misc.gems", "priority": 100, "match": { "formTypes": ["MISC"], "keywordsAny": ["VendorItemGem"] } },
			{ "id": "misc.clutter", "match": { "formTypes": ["MISC"] } }
		]
	})";

	ContainerBinding Bind(const FormRef& a_ref, std::initializer_list<const char*> a_patterns, bool a_sell = false)
	{
		ContainerBinding c;
		c.ref = a_ref;
		for (const auto* p : a_patterns) {
			c.categories.emplace_back(p);
		}
		c.sell = a_sell;
		return c;
	}

	// Master, Weapons (weapons.*), Food (alchemy.food), the Sack (sell chest, misc.clutter), a keepsake chest with no job,
	// an ignored container and a rack. `a_clutter`: a storage container binds misc.clutter too.
	Layout Home(bool a_clutter = false)
	{
		Layout layout;
		layout.cell = kCell;
		layout.master = kMaster;
		layout.containers = { Bind(kWeapons, { "weapons.*" }), Bind(kFood, { "alchemy.food" }), Bind(kSack, { "misc.clutter" }, true) };
		if (a_clutter) {
			layout.containers.push_back(Bind(kClutter, { "misc.clutter" }));
		}
		layout.containers.push_back(Bind(kKeepsake, {}));
		auto ignored = Bind(kIgnored, { "weapons.*" });
		ignored.ignored = true;
		layout.containers.push_back(ignored);
		DisplayBinding rack;
		rack.ref = kRack;
		rack.kind = DisplayKind::Rack;
		layout.displays.push_back(rack);
		return layout;
	}

	ItemInfo Food(FormRef a_form, std::int32_t a_count, std::uint32_t a_stackId)
	{
		auto item = MakeItem(std::move(a_form), ItemType::Alchemy, a_count, a_stackId);
		item.alchemyKind = AlchemyKind::Food;
		return item;
	}

	ItemInfo Stack(ItemInfo a_item, std::uint32_t a_stackId)
	{
		a_item.stackId = a_stackId;
		return a_item;
	}

	ItemInfo Gold(std::int32_t a_count, std::uint32_t a_stackId = 0) { return Stack(Misc(kGoldForm, a_count), a_stackId); }

	const Move* MoveOf(const std::vector<Move>& a_moves, std::uint32_t a_stackId)
	{
		const auto it = std::ranges::find(a_moves, a_stackId, &Move::stackId);
		return it != a_moves.end() ? &*it : nullptr;
	}

	KeepRules NoKeeps()
	{
		KeepConfig  none;
		none.inherit = false;
		Diagnostics diags;
		return KeepRules::Compile(none, nullptr, diags);
	}
}

TEST_CASE("Gold is currency; nothing else is", "[homestock][sell]")
{
	CHECK(IsCurrency(Misc(kGoldForm, 3)));
	CHECK_FALSE(IsCurrency(Misc(kPot)));
	CHECK_FALSE(IsCurrency(Misc(FormRef{ "Other.esp", 0x0000000F })));  // the same id in another plugin is not gold
}

TEST_CASE("Gold never goes to a sell chest", "[homestock][planner][sell]")
{
	const auto categories = CompileCategories(kCategories);

	SECTION("misc.clutter claims gold; the sell chest wins that tie for other clutter, never for gold")
	{
		const auto  layout = Home();
		SortPlanner planner(layout, categories);
		const auto  pot = planner.ResolveDestination(Misc(kPot));
		REQUIRE(pot);
		CHECK(pot->container == kSack);  // junk still reaches the sell chest
		const auto gold = planner.ResolveDestination(Misc(kGoldForm, 3));
		REQUIRE(gold);
		CHECK(gold->container == kMaster);
		CHECK(gold->reason == Destination::Reason::Master);
	}
	SECTION("with a storage container that binds misc.clutter, gold goes there")
	{
		const auto  layout = Home(true);
		SortPlanner planner(layout, categories);
		const auto  gold = planner.ResolveDestination(Misc(kGoldForm, 3));
		REQUIRE(gold);
		CHECK(gold->container == kClutter);
		CHECK(gold->reason == Destination::Reason::Category);
	}
	SECTION("a fixed item binding or an old learned entry to the sell chest does not take gold either")
	{
		auto layout = Home();
		layout.FindContainer(kSack)->forms.push_back(kGoldForm);
		SortPlanner planner(layout, categories);
		CHECK(planner.ResolveDestination(Misc(kGoldForm))->container == kMaster);
		layout.FindContainer(kSack)->forms.clear();
		layout.learned[kGoldForm] = kSack;
		CHECK(planner.ResolveDestination(Misc(kGoldForm))->container == kMaster);
	}
	SECTION("Deposit with no keep rule for gold, Distribute and Sort all: gold never lands in the sell chest")
	{
		const auto  layout = Home();
		SortPlanner planner(layout, categories);
		const std::vector<ItemInfo> inventory{ Gold(250, 1), Stack(Misc(kPot), 2) };
		const auto                  deposit = planner.Deposit(inventory, NoKeeps());
		REQUIRE(MoveOf(deposit, 1));
		CHECK(MoveOf(deposit, 1)->to == ContainerRef(kMaster));
		REQUIRE(MoveOf(deposit, 2));
		CHECK(MoveOf(deposit, 2)->to == ContainerRef(kSack));

		const std::vector<ItemInfo> master{ Gold(40, 3) };
		CHECK(planner.Distribute(master).empty());  // homeless: it stays in the master

		const std::vector<ContainerContents> all{ { kWeapons, { Gold(5, 4) } } };
		const auto                           sortAll = planner.SortAll(all);
		REQUIRE(sortAll.size() == 1);
		CHECK(sortAll[0].to == ContainerRef(kMaster));
	}
	SECTION("the sell chest unavailable or gone: nothing changes for gold, nothing recurses")
	{
		const auto  layout = Home(true);
		SortPlanner planner(layout, categories, [](const FormRef& a_ref) { return a_ref != kSack; });
		CHECK(planner.ResolveDestination(Misc(kGoldForm))->container == kClutter);
		SortPlanner none(layout, categories, [](const FormRef&) { return false; });
		CHECK_FALSE(none.ResolveDestination(Misc(kGoldForm)).has_value());
	}
}

TEST_CASE("Gold is never learned into a sell chest", "[homestock][learn][sell]")
{
	const auto categories = CompileCategories(kCategories);
	auto       layout = Home(true);
	CHECK(Learn(layout, Misc(kGoldForm, 3), kSack, categories) == LearnResult::RejectedItem);
	CHECK_FALSE(layout.learned.contains(kGoldForm));
	CHECK(Learn(layout, Misc(kGoldForm, 3), kWeapons, categories) == LearnResult::Recorded);  // anywhere else, as before
	CHECK(Learn(layout, Food(kGarlic, 1, 0), kSack, categories) == LearnResult::Recorded);  // other items still learn it
}

TEST_CASE("Sell: gold is never sold, counted or priced", "[homestock][sell]")
{
	const auto  categories = CompileCategories(kCategories);
	Diagnostics diags;
	const auto  keep = KeepRules::Compile(KeepConfig{ .inherit = false }, nullptr, diags);
	auto        pot = Misc(kPot, 2);
	pot.value = 10;
	pot.stackId = 1;
	auto gold = Gold(3, 2);
	gold.value = 1;
	const std::vector<sell::Stack> stacks{ { pot, sell::Copy::Plain }, { gold, sell::Copy::Plain } };
	const auto                     plan = sell::PlanSale(stacks, keep, categories, sell::Barter{});
	CHECK(plan.items == 2);  // the pots only
	REQUIRE(plan.lines.size() == 1);
	CHECK(plan.lines[0].form == kPot);
	CHECK(plan.verdicts[1] == sell::Verdict::Gold);  // even with no keep rule for gold
	CHECK(plan.gold == static_cast<std::int64_t>(plan.lines[0].Total()));
}

TEST_CASE("The home's own stock at setup: what moves, what stays", "[homestock]")
{
	const auto categories = CompileCategories(kCategories);
	using O = StockDecision::Outcome;
	constexpr auto kSetup = StockScope::Setup;

	SECTION("the sell chest is emptied: gold, garlic and the clothes iron go to their containers, never back to a sell chest")
	{
		const auto  layout = Home(true);
		SortPlanner planner(layout, categories);
		// Whitepeak Tower's Large Sack: a leveled list put gold and garlic in it (they look like anyone's), a base-record pot.
		const std::vector<StockContents> stock{ { kSack, { Stack(Misc(kPot), 4) }, { Gold(3, 1), Food(kGarlic, 3, 2), Stack(Misc(kClothesIron), 3) } } };
		std::vector<std::vector<StockDecision>> why;
		const auto moves = PlanHomeStock(planner, layout, stock, kSetup, &why);
		REQUIRE(moves.size() == 4);
		CHECK(MoveOf(moves, 1)->to == ContainerRef(kClutter));  // gold: misc.clutter's storage container
		CHECK(MoveOf(moves, 1)->count == 3);
		CHECK(MoveOf(moves, 1)->from == ContainerRef(kSack));
		CHECK(MoveOf(moves, 2)->to == ContainerRef(kFood));
		CHECK(MoveOf(moves, 3)->to == ContainerRef(kClutter));  // the chest would take it, but it was there before the player
		CHECK(MoveOf(moves, 4)->to == ContainerRef(kClutter));
		REQUIRE(why.size() == 1);
		REQUIRE(why[0].size() == 4);
		CHECK(std::ranges::all_of(why[0], [](const StockDecision& d) { return d.outcome == O::Move; }));
	}
	SECTION("a stack split between the base record's share and the rest moves as one")
	{
		const auto  layout = Home();
		SortPlanner planner(layout, categories);
		const std::vector<StockContents> stock{ { kSack, { Food(kGarlic, 2, 7) }, { Food(kGarlic, 3, 7) } } };
		const auto moves = PlanHomeStock(planner, layout, stock, kSetup);
		REQUIRE(moves.size() == 1);
		CHECK(moves[0].count == 5);
		CHECK(moves[0].to == ContainerRef(kFood));
	}
	SECTION("with no other clutter container the sell chest's clutter and gold go to the master")
	{
		const auto  layout = Home();
		SortPlanner planner(layout, categories);
		const std::vector<StockContents> stock{ { kSack, {}, { Gold(3, 1), Stack(Misc(kPot), 2) } } };
		const auto moves = PlanHomeStock(planner, layout, stock, kSetup);
		REQUIRE(moves.size() == 2);
		CHECK(MoveOf(moves, 1)->to == ContainerRef(kMaster));
		CHECK(MoveOf(moves, 2)->to == ContainerRef(kMaster));
	}
	SECTION("in a sorted container: what belongs there stays, the rest moves (never to the sell chest)")
	{
		const auto  layout = Home();
		SortPlanner planner(layout, categories);
		const std::vector<StockContents> stock{ { kWeapons, { Stack(Weapon(kSword, WeaponType::OneHandSword), 1) }, { Stack(Misc(kPot), 2), Food(kGarlic, 2, 3) } } };
		std::vector<std::vector<StockDecision>> why;
		const auto moves = PlanHomeStock(planner, layout, stock, kSetup, &why);
		REQUIRE(moves.size() == 2);
		CHECK_FALSE(MoveOf(moves, 1));
		CHECK(why[0][0].outcome == O::InPlace);
		CHECK(MoveOf(moves, 2)->to == ContainerRef(kMaster));  // clutter, but the home's: not to the sell chest
		CHECK(MoveOf(moves, 3)->to == ContainerRef(kFood));
	}
	SECTION("the master and area masters are inboxes: a setup leaves them as they are")
	{
		auto layout = Home();
		layout.cells.push_back(HomeCell{ .cell = kAreaCell, .master = kAreaMaster });
		SortPlanner planner(layout, categories);
		const std::vector<StockContents> stock{ { kMaster, {}, { Stack(Weapon(kSword, WeaponType::OneHandSword), 1), Gold(10, 2) } },
			{ kAreaMaster, { Food(kGarlic, 1, 3) }, {} } };
		std::vector<std::vector<StockDecision>> why;
		CHECK(PlanHomeStock(planner, layout, stock, kSetup, &why).empty());
		CHECK(std::ranges::all_of(why, [](const auto& a_c) { return std::ranges::all_of(a_c, [](const StockDecision& d) { return d.outcome == O::NotSource; }); }));
	}
	SECTION("never touched: a container with no job, an ignored one, a display, one not in the layout, one unavailable")
	{
		const auto  layout = Home();
		SortPlanner planner(layout, categories, [](const FormRef& a_ref) { return a_ref != kFood; });
		const std::vector<StockContents> stock{
			{ kKeepsake, { Stack(Weapon(kSword, WeaponType::OneHandSword), 1) }, { Gold(2, 2) } },
			{ kIgnored, {}, { Stack(Misc(kPot), 3) } },
			{ kRack, { Stack(Weapon(kSword, WeaponType::OneHandSword), 4) }, {} },
			{ Sk(0xBFF), {}, { Stack(Misc(kPot), 6) } },
			{ kFood, {}, { Stack(Weapon(kSword, WeaponType::OneHandSword), 5) } },
		};
		std::vector<std::vector<StockDecision>> why;
		CHECK(PlanHomeStock(planner, layout, stock, kSetup, &why).empty());
		for (const auto& container : why) {
			CHECK(std::ranges::all_of(container, [](const StockDecision& d) { return d.outcome == O::NotSource; }));
		}
		CHECK_FALSE(IsHomeStockSource(planner, layout, kKeepsake));
		CHECK_FALSE(IsHomeStockSource(planner, layout, kRack));
		CHECK(IsHomeStockSource(planner, layout, kSack));
		CHECK(IsHomeStockSource(planner, layout, kMaster));
	}
	SECTION("a display listed as a container too is still a display: never swept")
	{
		auto layout = Home();
		layout.containers.push_back(Bind(kRack, { "weapons.*" }));
		SortPlanner planner(layout, categories);
		const std::vector<StockContents> stock{ { kRack, {}, { Stack(Misc(kPot), 1) } } };
		CHECK(PlanHomeStock(planner, layout, stock, kSetup).empty());
	}
	SECTION("never moved: quest items, nameless and non-playable items, items that come back when stored")
	{
		const auto  layout = Home();
		SortPlanner planner(layout, categories);
		auto        quest = Stack(Misc(kPot), 1);
		quest.questItem = true;
		auto nameless = Stack(Misc(kPot), 2);
		nameless.name.clear();
		auto returns = Stack(Misc(kPot), 3);
		returns.returns = true;
		auto hidden = Stack(Misc(kPot), 4);
		hidden.playable = false;
		const std::vector<StockContents> stock{ { kSack, { quest }, { nameless, returns, hidden } } };
		std::vector<std::vector<StockDecision>> why;
		CHECK(PlanHomeStock(planner, layout, stock, kSetup, &why).empty());
		CHECK(std::ranges::all_of(why[0], [](const StockDecision& d) { return d.outcome == O::Unmovable; }));
	}
	SECTION("nowhere to go: it stays in the sell chest rather than going anywhere doubtful")
	{
		const auto  layout = Home();
		SortPlanner planner(layout, categories, [](const FormRef& a_ref) { return a_ref == kSack; });
		const std::vector<StockContents> stock{ { kSack, {}, { Gold(3, 1), Stack(Misc(kPot), 2) } } };
		std::vector<std::vector<StockDecision>> why;
		CHECK(PlanHomeStock(planner, layout, stock, kSetup, &why).empty());
		CHECK(std::ranges::all_of(why[0], [](const StockDecision& d) { return d.outcome == O::NoDestination; }));
	}
}

TEST_CASE("The home's own stock with Sort all: the base record's share, and what a sell chest would not take", "[homestock]")
{
	const auto categories = CompileCategories(kCategories);
	using O = StockDecision::Outcome;
	constexpr auto kSortAll = StockScope::SortAll;

	SECTION("Whitepeak Tower's sack, set up before this sort existed: gold and garlic leave it, the player's junk stays to be sold")
	{
		auto layout = Home(true);
		layout.learned[kSword] = kSack;  // a sword the player put there by hand (Learn): theirs to sell
		SortPlanner planner(layout, categories);
		const std::vector<StockContents> stock{ { kSack, { Stack(Misc(kPot), 1) },
			{ Gold(3, 2), Food(kGarlic, 3, 3), Stack(Misc(kClothesIron), 4), Stack(Weapon(kSword, WeaponType::OneHandSword), 5) } } };
		std::vector<std::vector<StockDecision>> why;
		const auto moves = PlanHomeStock(planner, layout, stock, kSortAll, &why);
		REQUIRE(moves.size() == 3);
		CHECK(MoveOf(moves, 1)->to == ContainerRef(kClutter));  // the base record's pot: the home's, never sold by accident
		CHECK(MoveOf(moves, 2)->to == ContainerRef(kClutter));  // gold is never sold
		CHECK(MoveOf(moves, 3)->to == ContainerRef(kFood));     // nothing of the sack sends garlic there
		CHECK(why[0][3].outcome == O::Player);                  // junk the sack takes: Deposit put it there
		CHECK(why[0][4].outcome == O::Player);                  // learned there: the player put it there
	}
	SECTION("a sorted container: only its base record's share is this sort's; Sort all moves the rest")
	{
		const auto  layout = Home();
		SortPlanner planner(layout, categories);
		const std::vector<StockContents> stock{ { kWeapons, { Stack(Misc(kPot), 1), Stack(Weapon(kSword, WeaponType::OneHandSword), 2) }, { Food(kGarlic, 3, 3) } } };
		std::vector<std::vector<StockDecision>> why;
		const auto moves = PlanHomeStock(planner, layout, stock, kSortAll, &why);
		REQUIRE(moves.size() == 1);
		CHECK(MoveOf(moves, 1)->to == ContainerRef(kMaster));  // not to the sell chest, though misc.clutter is its
		CHECK(why[0][1].outcome == O::InPlace);
		CHECK(why[0][2].outcome == O::Player);
	}
	SECTION("the master: its base record's share goes where it belongs, homeless items stay; the rest is Distribute's")
	{
		const auto  layout = Home();
		SortPlanner planner(layout, categories);
		const std::vector<StockContents> stock{ { kMaster, { Stack(Weapon(kSword, WeaponType::OneHandSword), 1), Stack(Misc(kGem, 1, { "VendorItemGem" }), 2), Gold(10, 3) },
			{ Food(kGarlic, 2, 4) } } };
		std::vector<std::vector<StockDecision>> why;
		const auto moves = PlanHomeStock(planner, layout, stock, kSortAll, &why);
		REQUIRE(moves.size() == 1);
		CHECK(MoveOf(moves, 1)->to == ContainerRef(kWeapons));
		CHECK(why[0][1].outcome == O::InPlace);  // a gem: only the sell chest would take it
		CHECK(why[0][2].outcome == O::InPlace);  // gold: homeless with the sell chest left out
		CHECK(why[0][3].outcome == O::Player);
	}
	SECTION("an area master keeps its homeless items, as Distribute does")
	{
		auto layout = Home();
		layout.cells.push_back(HomeCell{ .cell = kAreaCell, .master = kAreaMaster });
		SortPlanner planner(layout, categories, [](const FormRef& a_ref) { return a_ref != kMaster; });
		const std::vector<StockContents> stock{ { kAreaMaster, { Stack(Misc(kGem, 1, { "VendorItemGem" }), 1), Food(kGarlic, 1, 2) }, {} } };
		std::vector<std::vector<StockDecision>> why;
		const auto moves = PlanHomeStock(planner, layout, stock, kSortAll, &why);
		REQUIRE(moves.size() == 1);
		CHECK(MoveOf(moves, 2)->to == ContainerRef(kFood));
		CHECK(why[0][0].outcome == O::InPlace);
	}
	SECTION("gold the player put in the sell chest by hand leaves it too")
	{
		auto layout = Home();
		layout.learned[kGoldForm] = kSack;  // older data: Learn no longer records it
		SortPlanner planner(layout, categories);
		const std::vector<StockContents> stock{ { kSack, {}, { Gold(500, 1) } } };
		const auto moves = PlanHomeStock(planner, layout, stock, kSortAll);
		REQUIRE(moves.size() == 1);
		CHECK(moves[0].to == ContainerRef(kMaster));
		CHECK(moves[0].count == 500);
	}
}

TEST_CASE("The home's own stock is sorted once per setup: the setupSorted mark", "[homestock][template]")
{
	auto layout = Home();
	CHECK_FALSE(HomeStockSorted(layout));
	MarkHomeStockSorted(layout);
	CHECK(HomeStockSorted(layout));

	SECTION("written to the setup file and read back")
	{
		Diagnostics diags;
		const auto  text = SerializeLayout(layout);
		CHECK(text.find("\"setupSorted\": true") != std::string::npos);
		const auto again = ParseLayoutText(text, "test", diags);
		REQUIRE(again);
		CHECK(HomeStockSorted(*again));
		CHECK_FALSE(diags.HasErrors());
	}
	SECTION("a template never brings it; re-applying or switching templates keeps the player's")
	{
		TemplateCandidate tmpl{ "Templates/Vanilla/Test.json", Home() };
		tmpl.layout.version = "1.0.0";
		MarkHomeStockSorted(tmpl.layout);  // a file exported before ExportAsTemplate dropped it
		CHECK_FALSE(HomeStockSorted(ApplyTemplate(tmpl)));
		CHECK(HomeStockSorted(ApplyTemplate(tmpl, &layout)));
		const auto unmarked = Home();
		CHECK_FALSE(HomeStockSorted(ApplyTemplate(tmpl, &unmarked)));
	}
	SECTION("Save as template leaves it out")
	{
		CHECK_FALSE(HomeStockSorted(ExportAsTemplate(layout, ExportOptions{})));
	}
	SECTION("a value of another kind is not a mark")
	{
		auto odd = Home();
		odd.extra["setupSorted"] = "yes";
		CHECK_FALSE(HomeStockSorted(odd));
	}
}
