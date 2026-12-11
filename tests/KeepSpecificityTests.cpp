// Keep, Never and Restock follow the specificity order (DESIGN §7.4, §8.3): inside a layer the more specific rule's
// amount or decision beats a generic one. Equally specific: Keep before Never before a counted entry.

#include <catch2/catch_test_macros.hpp>

#include "TestHelpers.h"

using namespace dova::core;
using namespace dova::test;

namespace
{
	constexpr std::string_view kSet = R"({
		"$schema": "dovastash-categories-1",
		"categories": [
			{ "id": "ammo", "name": "Ammo" },
			{ "id": "ammo.arrows", "match": { "formTypes": "AMMO", "ammo": "Arrow" } },
			{ "id": "ammo.bolts", "match": { "formTypes": "AMMO", "ammo": "Bolt" } },
			{ "id": "alchemy", "name": "Alchemy" },
			{ "id": "alchemy.potions", "match": { "formTypes": "ALCH", "alchemy": "Potion" } },
			{ "id": "alchemy.poisons", "match": { "formTypes": "ALCH", "alchemy": "Poison" } },
			{ "id": "books", "name": "Books" },
			{ "id": "books.other", "match": { "formTypes": "BOOK" } },
			{ "id": "user.journals", "name": "Journals", "priority": 150, "match": { "formTypes": "BOOK", "nameContains": "journal" } }
		]
	})";

	ItemInfo Ammo(std::uint32_t a_id, AmmoKind a_kind, std::int32_t a_count)
	{
		auto item = MakeItem(Sk(a_id), ItemType::Ammo, a_count);
		item.ammoKind = a_kind;
		return item;
	}

	ItemInfo Poison(std::uint32_t a_id, std::int32_t a_count)
	{
		auto item = Potion(Sk(a_id), a_count, 10);
		item.alchemyKind = AlchemyKind::Poison;
		return item;
	}

	ItemInfo Book(std::string_view a_name, std::uint32_t a_id)
	{
		auto item = MakeItem(Sk(a_id), ItemType::Book);
		item.name = a_name;
		return item;
	}

	KeepRules Rules(const KeepConfig& a_layer, const KeepConfig* a_layout = nullptr)
	{
		Diagnostics diags;
		auto        rules = KeepRules::Compile(a_layer, a_layout, diags);
		CHECK(diags.Empty());
		return rules;
	}

	KeepConfig Alone()
	{
		KeepConfig cfg;
		cfg.inherit = false;
		return cfg;
	}
}

TEST_CASE("Keep: Keep Arrows 10 beats Never Ammo for arrows, Never still takes the bolts", "[keep][specificity]")
{
	const auto set = CompileCategories(kSet);
	auto       cfg = Alone();
	cfg.never = { "ammo.*" };
	cfg.quotas.push_back(QuotaRule{ .category = "ammo.arrows", .quota = 10 });
	const std::vector inventory{ Ammo(0x100, AmmoKind::Arrow, 30), Ammo(0x101, AmmoKind::Bolt, 20) };
	std::vector<std::string> why;
	CHECK(Rules(cfg).ComputeKeepCounts(inventory, set, &why) == std::vector<std::int32_t>{ 10, 0 });
	CHECK(why[0] == "keep ammo.arrows 10 (global)");

	// And the other way round: Never Arrows beats Keep Ammo.
	auto other = Alone();
	other.always = { "ammo.*" };
	other.never = { "ammo.arrows" };
	CHECK(Rules(other).ComputeKeepCounts(inventory, set) == std::vector<std::int32_t>{ 0, 20 });
}

TEST_CASE("Keep: equally specific rules keep the old order, Keep before Never before counted", "[keep][specificity]")
{
	const auto        set = CompileCategories(kSet);
	const std::vector inventory{ Ammo(0x100, AmmoKind::Arrow, 30) };

	auto cfg = Alone();
	cfg.always = { "ammo.*" };
	cfg.never = { "ammo.*" };
	CHECK(Rules(cfg).ComputeKeepCounts(inventory, set) == std::vector<std::int32_t>{ 30 });

	auto counted = Alone();
	counted.never = { "ammo.arrows" };
	counted.quotas.push_back(QuotaRule{ .category = "ammo.arrows", .quota = 10 });
	CHECK(Rules(counted).ComputeKeepCounts(inventory, set) == std::vector<std::int32_t>{ 0 });
}

TEST_CASE("Keep: a form beats a filter beats a category", "[keep][specificity]")
{
	const auto set = CompileCategories(kSet);
	const auto journal = Book("Old Journal", 0x200);
	const auto atlas = Book("Atlas", 0x201);
	const std::vector inventory{ journal, atlas };

	auto cfg = Alone();
	cfg.always = { "books.*" };
	cfg.never = { "user.journals" };
	CHECK(Rules(cfg).ComputeKeepCounts(inventory, set) == std::vector<std::int32_t>{ 0, 1 });  // the filter's Never wins

	cfg.always.push_back(journal.form.ToString());
	CHECK(Rules(cfg).ComputeKeepCounts(inventory, set) == std::vector<std::int32_t>{ 1, 1 });  // the item's own Keep wins

	// The sell chest's protection follows the same decision.
	auto sell = Alone();
	sell.always = { "books.*" };
	sell.never = { "user.journals" };
	const auto rules = Rules(sell);
	CHECK_FALSE(rules.AlwaysKeeps(journal, set));
	CHECK(rules.AlwaysKeeps(atlas, set));
}

TEST_CASE("Keep: keywords narrow a counted entry", "[keep][specificity]")
{
	const auto set = CompileCategories(kSet);
	auto       healing = Potion(Sk(0x300), 8, 20);
	healing.keywords.emplace_back("MagicAlchRestoreHealth");
	const std::vector inventory{ healing, Potion(Sk(0x301), 8, 20) };

	auto cfg = Alone();
	cfg.quotas.push_back(QuotaRule{ .category = "alchemy.potions", .quota = 1 });
	cfg.quotas.push_back(QuotaRule{ .category = "alchemy.potions", .keywordsAny = std::vector<std::string>{ "MagicAlchRestoreHealth" }, .quota = 5 });
	CHECK(Rules(cfg).ComputeKeepCounts(inventory, set) == std::vector<std::int32_t>{ 5, 1 });
}

TEST_CASE("Restock: the more specific rule owns a stored stack", "[keep][restock][specificity]")
{
	const auto set = CompileCategories(kSet);
	const auto potion = Potion(Sk(0x300), 4, 20);
	const auto poison = Poison(0x310, 4);

	SECTION("Never Potions beats Restock Alchemy for potions; poisons are still restocked")
	{
		auto cfg = Alone();
		cfg.never = { "alchemy.potions" };
		cfg.quotas.push_back(QuotaRule{ .category = "alchemy.*", .quota = 20, .restock = true });
		const auto rules = Rules(cfg);
		CHECK_FALSE(rules.RestockRuleFor(potion, set));
		CHECK(rules.RestockRuleFor(poison, set));
	}
	SECTION("Restock Potions beats Never Alchemy for potions")
	{
		auto cfg = Alone();
		cfg.never = { "alchemy.*" };
		cfg.quotas.push_back(QuotaRule{ .category = "alchemy.potions", .quota = 5, .restock = true });
		const auto rules = Rules(cfg);
		CHECK(rules.RestockRuleFor(potion, set));
		CHECK_FALSE(rules.RestockRuleFor(poison, set));
		CHECK(rules.ComputeKeepCounts(std::vector{ potion, poison }, set) == std::vector<std::int32_t>{ 4, 0 });
	}
	SECTION("a counted Keep Potions beats Restock Alchemy: potions are kept, not restocked")
	{
		auto cfg = Alone();
		cfg.quotas.push_back(QuotaRule{ .category = "alchemy.*", .quota = 20, .restock = true });
		cfg.quotas.push_back(QuotaRule{ .category = "alchemy.potions", .quota = 2 });
		const auto rules = Rules(cfg);
		CHECK_FALSE(rules.RestockRuleFor(potion, set));
		CHECK(rules.RestockRuleFor(poison, set));
		CHECK(rules.ComputeKeepCounts(std::vector{ potion, poison }, set) == std::vector<std::int32_t>{ 2, 4 });
	}
	SECTION("Keep doesn't block: the layer's most specific counted entry still owns it")
	{
		auto cfg = Alone();
		cfg.always = { "alchemy.potions" };
		cfg.quotas.push_back(QuotaRule{ .category = "alchemy.*", .quota = 20 });
		cfg.quotas.push_back(QuotaRule{ .category = "alchemy.potions", .quota = 6, .restock = true });
		CHECK(Rules(cfg).RestockRuleFor(potion, set) == KeepRules::RuleId{ 0, 0 });  // the target, listed first after compile
	}
}

TEST_CASE("Keep: the home's rules still come before the global ones, whatever their specificity", "[keep][specificity]")
{
	const auto        set = CompileCategories(kSet);
	const std::vector inventory{ Ammo(0x100, AmmoKind::Arrow, 30) };

	KeepConfig global;
	global.quotas.push_back(QuotaRule{ .category = "ammo.arrows", .quota = 10 });
	KeepConfig home;
	home.inherit = true;
	home.never = { "ammo.*" };
	CHECK(Rules(global, &home).ComputeKeepCounts(inventory, set) == std::vector<std::int32_t>{ 0 });
}
