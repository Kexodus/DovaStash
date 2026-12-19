// Learned displays (DESIGN §8.4, core/DisplayLearn.h): what the player places on a display by hand is learned, kept in the
// setup and in templates, and Dova Stash leaves it as placed until Auto-fill is turned on again.

#include <catch2/catch_test_macros.hpp>

#include "TestHelpers.h"

using namespace dova::core;
using namespace dova::test;

namespace
{
	const FormRef kCell = Sk(0x165A7);
	const FormRef kRack = Sk(0x10001);
	const FormRef kShelf = Sk(0x10002);
	const FormRef kPlaque = Sk(0x10003);
	const FormRef kSword = Sk(0x139B9);
	const FormRef kAxe = Sk(0x13982);
	const FormRef kBook = Sk(0x1AFD9);
	const FormRef kMask = Sk(0x61CC1);

	Layout Home()
	{
		Layout l;
		l.cell = kCell;
		l.master = Sk(0xAAAAA);
		return l;
	}
}

TEST_CASE("A hand change is a change of contents; an unknown reading never is", "[displays][learned]")
{
	using List = std::optional<std::vector<FormRef>>;
	CHECK(ChangedByHand(List{ std::vector<FormRef>{} }, List{ std::vector{ kSword } }));       // put on
	CHECK(ChangedByHand(List{ std::vector{ kSword } }, List{ std::vector<FormRef>{} }));       // removal changes the baseline
	CHECK(ChangedByHand(List{ std::vector{ kSword } }, List{ std::vector{ kAxe } }));          // swapped
	CHECK(ChangedByHand(List{ std::vector{ kBook } }, List{ std::vector{ kBook, kBook } }));   // a second copy
	CHECK_FALSE(ChangedByHand(List{ std::vector{ kBook, kSword } }, List{ std::vector{ kSword, kBook } }));  // order does not count
	CHECK_FALSE(ChangedByHand(std::nullopt, List{ std::vector{ kSword } }));
	CHECK_FALSE(ChangedByHand(List{ std::vector{ kSword } }, std::nullopt));

	// Pure removals (taking a book off a shelf) are not additions.
	CHECK(AddedByHand(List{ std::vector<FormRef>{} }, List{ std::vector{ kBook } }));
	CHECK(AddedByHand(List{ std::vector{ kBook } }, List{ std::vector{ kBook, kBook } }));
	CHECK(AddedByHand(List{ std::vector{ kBook } }, List{ std::vector{ kSword } }));
	CHECK_FALSE(AddedByHand(List{ std::vector{ kBook, kSword } }, List{ std::vector{ kBook } }));
	CHECK_FALSE(AddedByHand(List{ std::vector{ kBook } }, List{ std::vector<FormRef>{} }));
	CHECK_FALSE(AddedByHand(List{ std::vector{ kBook } }, List{ std::vector{ kBook } }));
	CHECK_FALSE(AddedByHand(std::nullopt, List{ std::vector{ kBook } }));
}

TEST_CASE("Learning keeps the contents and turns auto-fill off, leaving the rest for later", "[displays][learned]")
{
	DisplayBinding rack;
	rack.ref = kRack;
	rack.categories = { "weapons.swords" };
	rack.items = { kAxe };
	rack.ignored = true;
	rack.putBack = true;
	CHECK(LearnDisplay(rack, DisplayKind::Rack, { kSword }));
	REQUIRE(rack.IsLearned());
	CHECK(*rack.learned == std::vector{ kSword });
	CHECK_FALSE(rack.ignored);
	CHECK_FALSE(rack.putBack);
	CHECK(rack.categories == std::vector<std::string>{ "weapons.swords" });  // for when Auto-fill comes back
	CHECK(rack.items == std::vector{ kAxe });
	CHECK_FALSE(LearnDisplay(rack, DisplayKind::Rack, { kSword }));  // the same contents: nothing changes
	CHECK(LearnDisplay(rack, DisplayKind::Rack, { kAxe }));          // a swap
	CHECK(*rack.learned == std::vector{ kAxe });

	// Back to Auto-fill on purpose: the contents are forgotten, nothing else.
	CHECK(ForgetLearnedDisplay(rack));
	CHECK_FALSE(rack.IsLearned());
	CHECK(rack.categories == std::vector<std::string>{ "weapons.swords" });
	CHECK_FALSE(ForgetLearnedDisplay(rack));
}

TEST_CASE("Taking down a weapon or plaque item leaves auto-fill and any previous placement alone", "[displays][learned]")
{
	for (const auto kind : { DisplayKind::Rack, DisplayKind::Item }) {
		CAPTURE(kind);
		DisplayBinding entry;  // as in a template with no explicit kind
		entry.ref = kind == DisplayKind::Rack ? kRack : kPlaque;
		const auto item = kind == DisplayKind::Rack ? kSword : kMask;

		CHECK_FALSE(CanLearnDisplay(kind, {}));  // no learning pass over a shield plaque's other slots
		CHECK_FALSE(LearnDisplay(entry, kind, {}));
		CHECK_FALSE(entry.IsLearned());
		CHECK_FALSE(entry.ignored);

		REQUIRE(LearnDisplay(entry, kind, { item }));
		CHECK_FALSE(LearnDisplay(entry, kind, {}));
		REQUIRE(entry.IsLearned());
		CHECK(LearnedMissing(*entry.learned, {}) == std::vector{ item });  // still available for Put back
	}
}

TEST_CASE("Inventory displays still learn when emptied by hand", "[displays][learned]")
{
	for (const auto kind : { DisplayKind::Bookshelf, DisplayKind::Mannequin, DisplayKind::Case }) {
		CAPTURE(kind);
		DisplayBinding entry;
		REQUIRE(LearnDisplay(entry, kind, {}));
		REQUIRE(entry.IsLearned());
		CHECK(entry.learned->empty());
	}
}

TEST_CASE("A learned display shows what it misses and takes only its own items back", "[displays][learned]")
{
	const std::vector<FormRef> learned{ kBook, kBook, kSword };
	CHECK(LearnedMissing(learned, std::vector{ kBook, kSword }) == std::vector{ kBook });
	CHECK(LearnedMissing(learned, std::vector{ kBook, kBook, kSword, kAxe }).empty());
	CHECK(LearnedMissing(learned, std::vector<FormRef>{}) == learned);

	// A rack, mannequin or bookshelf: its learned items. An item plaque or a case: what it is made for that it learned.
	CHECK(LearnedTakes(DisplayKind::Bookshelf, {}, learned) == learned);
	CHECK(LearnedTakes(DisplayKind::Item, std::vector{ kMask }, std::vector{ kMask }) == std::vector{ kMask });
	CHECK(LearnedTakes(DisplayKind::Item, std::vector{ kMask }, std::vector<FormRef>{}).empty());  // explicit empty setup
	CHECK(LearnedTakes(DisplayKind::Case, std::vector{ kMask, kSword }, std::vector{ kSword, kAxe }) == std::vector{ kSword });

	// Put back stops waiting once everything is up, never before.
	DisplayBinding shelf;
	shelf.ref = kShelf;
	REQUIRE(LearnDisplay(shelf, DisplayKind::Bookshelf, learned));
	shelf.putBack = true;
	CHECK_FALSE(SettlePutBack(shelf, std::vector{ kBook, kSword }));
	CHECK(shelf.putBack);
	CHECK(SettlePutBack(shelf, std::vector{ kBook, kSword, kBook }));
	CHECK_FALSE(shelf.putBack);
	REQUIRE(shelf.IsLearned());  // still learned: only the waiting ends
}

TEST_CASE("Learned contents round-trip in the setup, unreadable entries kept", "[displays][learned][layout]")
{
	Diagnostics diags;
	const auto  layout = ParseLayoutText(R"({
		"$schema": "dovastash-layout-1",
		"cell": "Skyrim.esm|0x165A7",
		"containers": [],
		"displays": [
			{"ref": "Skyrim.esm|0x10001", "categories": ["weapons.*"], "learned": ["Skyrim.esm|0x139B9"], "putBack": true},
			{"ref": "Skyrim.esm|0x10003", "learned": []},
			{"ref": "Skyrim.esm|0x10002", "learned": ["Skyrim.esm|0x1AFD9", "not a ref"]}
		]
	})",
		"test.json", diags);
	REQUIRE(layout);
	CHECK(diags.HasErrors());  // "not a ref"
	const auto* rack = layout->FindDisplay(kRack);
	REQUIRE(rack);
	REQUIRE(rack->IsLearned());
	CHECK(*rack->learned == std::vector{ kSword });
	CHECK(rack->putBack);
	const auto* plaque = layout->FindDisplay(kPlaque);
	REQUIRE(plaque);
	REQUIRE(plaque->IsLearned());
	CHECK(plaque->learned->empty());
	const auto* shelf = layout->FindDisplay(kShelf);
	REQUIRE(shelf);
	CHECK(shelf->unparsedLearned == std::vector<std::string>{ "not a ref" });

	const auto text = SerializeLayout(*layout);
	CHECK(text.find("\"learned\": []") != std::string::npos);
	CHECK(text.find("\"not a ref\"") != std::string::npos);
	CHECK(text.find("\"putBack\": true") != std::string::npos);
	Diagnostics again;
	const auto  reread = ParseLayoutText(text, "test.json", again);
	REQUIRE(reread);
	CHECK(SerializeLayout(*reread) == text);

	// Not learned: no key at all.
	Layout plain = Home();
	DisplayBinding d;
	d.ref = kRack;
	plain.displays.push_back(d);
	CHECK(SerializeLayout(plain).find("learned") == std::string::npos);
}

TEST_CASE("Templates carry learned displays and put them back; the player's own stay as placed", "[displays][learned][templates]")
{
	// Save as template: the learned contents go along, the waiting does not.
	Layout mine = Home();
	DisplayBinding rack;
	rack.ref = kRack;
	REQUIRE(LearnDisplay(rack, DisplayKind::Rack, { kSword }));
	rack.putBack = true;
	mine.displays.push_back(rack);
	const auto exported = ExportAsTemplate(mine);
	const auto* out = exported.FindDisplay(kRack);
	REQUIRE(out);
	REQUIRE(out->IsLearned());
	CHECK(*out->learned == std::vector{ kSword });
	CHECK_FALSE(out->putBack);
	CHECK(std::ranges::find(exported.requiredPlugins, "Skyrim.esm") != exported.requiredPlugins.end());  // the cell's, not the sword's

	// Applying it puts the contents back where the items are.
	TemplateCandidate tpl;
	tpl.source = "Templates/User/Mine.json";
	tpl.layout = exported;
	tpl.layout.name = "Mine";
	tpl.layout.version = "1.0.0";
	const auto fresh = ApplyTemplate(tpl);
	const auto* applied = fresh.FindDisplay(kRack);
	REQUIRE(applied);
	REQUIRE(applied->IsLearned());
	CHECK(applied->putBack);

	// Over a setup where the player learned the rack themselves: theirs stays, as placed (not put back again).
	Layout existing = Home();
	DisplayBinding own;
	own.ref = kRack;
	REQUIRE(LearnDisplay(own, DisplayKind::Rack, { kAxe }));
	existing.displays.push_back(own);
	const auto merged = ApplyTemplate(tpl, &existing);
	const auto* kept = merged.FindDisplay(kRack);
	REQUIRE(kept);
	REQUIRE(kept->IsLearned());
	CHECK(*kept->learned == std::vector{ kAxe });
	CHECK_FALSE(kept->putBack);

	// Like learned items, a display learned by hand is carried over whatever template is applied, so it is no change that
	// switching templates would replace.
	auto setup = ApplyTemplate(tpl);
	REQUIRE(LearnDisplay(*setup.FindDisplay(kRack), DisplayKind::Rack, { kAxe }));
	CHECK_FALSE(HasOwnChanges(setup, &tpl));
	const auto again = ApplyTemplate(tpl, &setup);
	CHECK(*again.FindDisplay(kRack)->learned == std::vector{ kAxe });
}

TEST_CASE("Learned display gets priority over generic racks and containers during Deposit", "[displays][learned][priority]")
{
	const FormRef kGenericRack = Sk(0x10010);
	const FormRef kWeaponsBarrel = Sk(0x20001);

	// Generic auto-fill rack listed first, learned rack listed second.
	DisplaySpot genericRack;
	genericRack.ref = kGenericRack;
	genericRack.kind = DisplayKind::Rack;
	genericRack.rack = RackType::Any;

	DisplaySpot learnedRack;
	learnedRack.ref = kRack;
	learnedRack.kind = DisplayKind::Rack;
	learnedRack.rack = RackType::Any;
	learnedRack.items = LearnedTakes(DisplayKind::Rack, {}, std::vector{ kSword });
	learnedRack.only = true;
	learnedRack.reserveOnly = DisplayRoleOf(DisplayFill::All, DisplayKind::Rack, false, { true, false, true, false }) == DisplayRole::Reserve;
	REQUIRE_FALSE(learnedRack.reserveOnly);

	ItemInfo sword;
	sword.stackId = 1;
	sword.form = kSword;
	sword.name = "Iron Shortspear";
	sword.type = ItemType::Weapon;
	sword.weaponType = WeaponType::OneHandSword;
	sword.value = 32;
	sword.count = 1;

	ItemInfo axe;
	axe.stackId = 2;
	axe.form = kAxe;
	axe.name = "Iron War Axe";
	axe.type = ItemType::Weapon;
	axe.weaponType = WeaponType::OneHandAxe;
	axe.value = 50;
	axe.count = 1;

	const std::vector<DisplaySpot>  spots{ genericRack, learnedRack };
	const std::vector<DisplayStock> stocks{
		DisplayStock{ ContainerRef::Player(), sword, 1 },
		DisplayStock{ ContainerRef::Player(), axe, 1 },
	};
	const auto plan = PlanDisplays(spots, stocks, {});
	REQUIRE(plan.size() == 2);

	// Learned rack claims its sword (not stolen by the generic rack), and generic rack takes the axe.
	auto findSpot = [&](std::uint32_t a_stackId) -> std::optional<FormRef> {
		for (const auto& a : plan) {
			if (stocks[a.stock].item.stackId == a_stackId) {
				return spots[a.spot].ref;
			}
		}
		return std::nullopt;
	};
	CHECK(findSpot(1) == kRack);
	CHECK(findSpot(2) == kGenericRack);

	// ReserveForDisplays removes the learned weapon from Deposit's container moves so it does not go into the barrel.
	std::vector<Move> moves{
		Move{ 1, kSword, 1, ContainerRef::Player(), ContainerRef(kWeaponsBarrel) },
		Move{ 2, kAxe, 1, ContainerRef::Player(), ContainerRef(kWeaponsBarrel) },
	};
	ReserveForDisplays(moves, stocks, plan);
	CHECK(moves.empty());

	// When the learned item is absent, the learned rack takes nothing (never filled with random weapons).
	const std::vector<DisplayStock> onlyAxe{ DisplayStock{ ContainerRef::Player(), axe, 1 } };
	const auto                      planWithoutLearned = PlanDisplays(std::vector{ learnedRack }, onlyAxe, {});
	CHECK(planWithoutLearned.empty());
}
