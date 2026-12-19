#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "TestHelpers.h"
#include "dova/core/CategoryIssues.h"

using namespace dova::core;
using namespace dova::test;

#if !defined(DOVA_DIST_DIR)
#	error "DOVA_DIST_DIR must be defined by tests/CMakeLists.txt"
#endif

namespace
{
	struct ShippedWithoutOcf
	{
		CategorySet                  categories;
		std::vector<DroppedCategory> dropped;
	};

	ShippedWithoutOcf LoadShipped(bool a_hasOcf = false, bool a_hasKit = false)
	{
		Diagnostics diags;
		auto        defs = LoadCategoryDirectory(std::filesystem::path(DOVA_DIST_DIR) / "Categories", diags);
		REQUIRE(diags.ErrorCount() == 0);

		ShippedWithoutOcf out;
		const auto        loaded = [&](std::string_view a_plugin) {
			if (a_hasOcf && (a_plugin == "OCF.esp" || a_plugin == "ocf.esp")) {
				return true;
			}
			if (a_hasKit && (a_plugin == "KIT.esp" || a_plugin == "kit.esp")) {
				return true;
			}
			return false;
		};
		DropUnmetRequirements(defs, loaded, &out.dropped);
		out.categories = CategorySet::Compile(std::move(defs), {}, diags);
		REQUIRE(diags.ErrorCount() == 0);
		return out;
	}

	ContainerBinding MakeContainer(std::uint32_t a_id, std::vector<std::string> a_cats, bool a_ignored = false)
	{
		ContainerBinding c;
		c.ref = FormRef{ "Skyrim.esm", a_id };
		c.categories = std::move(a_cats);
		c.ignored = a_ignored;
		return c;
	}

	DisplayBinding MakeDisplay(std::uint32_t a_id, std::vector<std::string> a_cats, bool a_ignored = false)
	{
		DisplayBinding d;
		d.ref = FormRef{ "Skyrim.esm", a_id };
		d.categories = std::move(a_cats);
		d.ignored = a_ignored;
		return d;
	}
}

TEST_CASE("DropUnmetRequirements captures dropped OCF and KIT category metadata", "[category-issues]")
{
	const auto none = LoadShipped(false, false);
	REQUIRE(none.dropped.size() >= 70);
	const auto rings = std::ranges::find(none.dropped, "armor.jewelry.rings", &DroppedCategory::id);
	REQUIRE(rings != none.dropped.end());
	CHECK(rings->name == "Rings");
	CHECK(rings->requiresPlugins == std::vector<std::string>{ "OCF.esp" });

	const auto kitOnly = LoadShipped(false, true);
	CHECK(kitOnly.dropped.size() == none.dropped.size() - 2);
	CHECK(kitOnly.categories.Find("books.notes.journals") != nullptr);
	CHECK(kitOnly.categories.Find("books.notes.letters") != nullptr);
}

TEST_CASE("OCF missing on template produces tailored container warning and unresolved pattern metadata", "[category-issues]")
{
	const auto env = LoadShipped(false, false);

	Layout layout;
	layout.containers.push_back(MakeContainer(0x100, { "armor.jewelry.rings" }));
	layout.containers.push_back(MakeContainer(0x101, { "armor.jewelry.necklaces" }));

	const auto analysis = AnalyzeLayoutCategories(layout, env.categories, env.dropped, true);
	REQUIRE(analysis.issues.size() == 1);
	const auto& issue = analysis.issues.front();
	CHECK(issue.kind == CategoryIssue::Kind::MissingMod);
	CHECK(issue.modName == "Object Categorization Framework");
	CHECK(issue.containers == 2);
	CHECK(issue.containersWithoutFallback == 2);
	CHECK(issue.displays == 0);
	CHECK(issue.keepRules == 0);
	CHECK(issue.message ==
		  "The active Dova Stash template uses Object Categorization Framework, which is currently not installed - not all items will be sorted!");
	CHECK(issue.shortNote == "Uses Object Categorization Framework (not installed)");
	CHECK(!analysis.signature.empty());

	REQUIRE(analysis.patterns.size() == 2);
	const auto ringIt = std::ranges::find(analysis.patterns, "armor.jewelry.rings", &UnresolvedPattern::pattern);
	REQUIRE(ringIt != analysis.patterns.end());
	CHECK(ringIt->name == "Rings");
	CHECK(ringIt->modName == "Object Categorization Framework");
	CHECK(ringIt->reason.find("OCF.esp") != std::string::npos);
}

TEST_CASE("OCF missing with parent container fallback softens container impact", "[category-issues]")
{
	const auto env = LoadShipped(false, false);

	Layout layout;
	layout.containers.push_back(MakeContainer(0x100, { "armor.jewelry.rings" }));
	layout.containers.push_back(MakeContainer(0x101, { "armor.jewelry" }));

	const auto analysis = AnalyzeLayoutCategories(layout, env.categories, env.dropped, true);
	REQUIRE(analysis.issues.size() == 1);
	CHECK(analysis.issues.front().containers == 1);
	CHECK(analysis.issues.front().containersWithoutFallback == 0);
	CHECK(analysis.issues.front().message ==
		  "The active Dova Stash template uses Object Categorization Framework, which is currently not installed - some items will fall back to broader containers!");
}

TEST_CASE("Pure grouping node parent does not count as container fallback", "[category-issues]")
{
	const auto env = LoadShipped(false, false);

	Layout layout;
	layout.containers.push_back(MakeContainer(0x100, { "weapons.katanas" }));
	layout.containers.push_back(MakeContainer(0x101, { "weapons" }));  // pure group node, no match predicate

	const auto withoutWildcard = AnalyzeLayoutCategories(layout, env.categories, env.dropped, true);
	REQUIRE(withoutWildcard.issues.size() == 1);
	CHECK(withoutWildcard.issues.front().containersWithoutFallback == 1);

	// Wildcard weapons.* DOES catch weapons.katanas
	layout.containers.back().categories = { "weapons.*" };
	const auto withWildcard = AnalyzeLayoutCategories(layout, env.categories, env.dropped, true);
	REQUIRE(withWildcard.issues.size() == 1);
	CHECK(withWildcard.issues.front().containersWithoutFallback == 0);
}

TEST_CASE("OCF+KIT requirement merges into OCF when OCF-only categories are also present", "[category-issues]")
{
	const auto env = LoadShipped(false, false);

	Layout kitOrOcfOnly;
	kitOrOcfOnly.containers.push_back(MakeContainer(0x100, { "books.notes.journals" }));
	const auto only = AnalyzeLayoutCategories(kitOrOcfOnly, env.categories, env.dropped, true);
	REQUIRE(only.issues.size() == 1);
	CHECK(only.issues.front().modName == "Kome's Inventory Tweaks or Object Categorization Framework");

	Layout combined = kitOrOcfOnly;
	combined.containers.push_back(MakeContainer(0x101, { "armor.jewelry.rings" }));
	const auto merged = AnalyzeLayoutCategories(combined, env.categories, env.dropped, true);
	REQUIRE(merged.issues.size() == 1);
	CHECK(merged.issues.front().modName == "Object Categorization Framework");
	CHECK(merged.issues.front().patterns.size() == 2);
}

TEST_CASE("Tailored impacts for displays, keep rules, custom filters, and unknown categories", "[category-issues]")
{
	const auto env = LoadShipped(false, false);

	Layout layout;
	layout.containers.push_back(MakeContainer(0x100, { "armor.jewelry.rings" }));
	layout.displays.push_back(MakeDisplay(0x200, { "weapons.katanas" }));
	layout.keep = KeepConfig{};
	layout.keep->always.push_back("alchemy.food.drinks");
	layout.containers.push_back(MakeContainer(0x102, { "user.favorite_potions" }));
	layout.containers.push_back(MakeContainer(0x103, { "bogus.unknown_thing" }));

	// Ignored containers and displays are skipped.
	layout.containers.push_back(MakeContainer(0x104, { "weapons.whips" }, true));
	layout.displays.push_back(MakeDisplay(0x201, { "weapons.claws" }, true));

	const auto analysis = AnalyzeLayoutCategories(layout, env.categories, env.dropped, false);
	REQUIRE(analysis.issues.size() == 3);

	CHECK(analysis.issues[0].kind == CategoryIssue::Kind::MissingMod);
	CHECK(analysis.issues[0].containers == 1);
	CHECK(analysis.issues[0].displays == 1);
	CHECK(analysis.issues[0].keepRules == 1);
	CHECK(analysis.issues[0].message.find("The active Dova Stash setup uses Object Categorization Framework") == 0);
	CHECK(analysis.issues[0].message.find("not all items will be sorted") != std::string::npos);
	CHECK(analysis.issues[0].message.find("some displays will not auto-fill") != std::string::npos);
	CHECK(analysis.issues[0].message.find("Keep/Restock rules will not apply") != std::string::npos);

	CHECK(analysis.issues[1].kind == CategoryIssue::Kind::MissingFilter);
	CHECK(analysis.issues[1].message.find("Favorite potions") != std::string::npos);

	CHECK(analysis.issues[2].kind == CategoryIssue::Kind::Unknown);
	CHECK(analysis.issues[2].message.find("bogus.unknown_thing") != std::string::npos);

	// Ignored entries must not be in patterns.
	CHECK(std::ranges::none_of(analysis.patterns, [](const UnresolvedPattern& p) { return p.pattern == "weapons.whips" || p.pattern == "weapons.claws"; }));
}

TEST_CASE("Carried template filters are not flagged as missing filters", "[category-issues]")
{
	const auto env = LoadShipped(false, false);

	Layout tpl;
	tpl.containers.push_back(MakeContainer(0x100, { "user.my_journals" }));
	tpl.categories = nlohmann::json::array({ nlohmann::json{ { "id", "user.my_journals" }, { "name", "My Journals" } } });

	const auto analysis = AnalyzeLayoutCategories(tpl, env.categories, env.dropped, true);
	CHECK(analysis.issues.empty());
	CHECK(analysis.signature.empty());
}

TEST_CASE("Signature is deterministic and changes when active issues change", "[category-issues]")
{
	const auto env = LoadShipped(false, false);

	Layout a;
	a.containers.push_back(MakeContainer(0x100, { "armor.jewelry.rings" }));
	a.containers.push_back(MakeContainer(0x101, { "weapons.katanas" }));

	Layout b;
	b.containers.push_back(MakeContainer(0x101, { "weapons.katanas" }));
	b.containers.push_back(MakeContainer(0x100, { "armor.jewelry.rings" }));

	Layout c = a;
	c.displays.push_back(MakeDisplay(0x200, { "weapons.katanas" }));

	const auto sa = AnalyzeLayoutCategories(a, env.categories, env.dropped, true).signature;
	const auto sb = AnalyzeLayoutCategories(b, env.categories, env.dropped, true).signature;
	const auto sc = AnalyzeLayoutCategories(c, env.categories, env.dropped, true).signature;

	CHECK(!sa.empty());
	CHECK(sa == sb);
	CHECK(sa != sc);
}
