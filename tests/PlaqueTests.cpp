// Shield plaques (DESIGN §8.4, core/Display.h): the vanilla coat-of-arms plaque is one display made of a shield rack
// between two weapon racks, told apart only by sharing their origin. Positions and form IDs are the plugin data's
// (esm_dump.py, a 1,800-plugin load order): Whitepeak Tower, Breezehome, Heljarchen Hall, Hjalmar Manor, Become King
// of Skyrim, a vanilla dungeon with two plaques on one spot, Creation Club homes' lone shield racks.

#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "TestHelpers.h"

#include "dova/core/Display.h"
#include "dova/core/DisplayCategories.h"

using namespace dova::core;
using namespace dova::test;

namespace
{
	constexpr auto Shield = RackType::Shield;
	constexpr auto Side = RackType::NoDaggerOrBow;  // the coat-of-arms side racks (RackType 3 or Patch14COARacks)

	PlaqueSlot Slot(std::uint32_t a_id, float a_x, float a_y, float a_z, RackType a_rack)
	{
		return PlaqueSlot{ a_id, { a_x, a_y, a_z }, a_rack };
	}

	std::vector<std::uint32_t> Keys(const std::vector<PlaqueSlot>& a_slots)
	{
		return GroupPlaques(a_slots);
	}
}

TEST_CASE("A shield plaque's racks share their origin and make one plaque", "[display][plaque]")
{
	// Whitepeak Tower: Right 0x54BC4, Shield 0x54BC5, Left 0x54BC6 on one point; another plaque 640 units away.
	const std::vector<PlaqueSlot> whitepeak{ Slot(0x54BC4, 320, -380, 648, Side), Slot(0x54BC5, 320, -380, 648, Shield), Slot(0x54BC6, 320, -380, 648, Side),
		Slot(0x5EA59, -320, -384, 648, Side), Slot(0x5EA5A, -320, -384, 648, Shield), Slot(0x5EA5B, -320, -384, 648, Side),
		Slot(0xF366B, -420, -162, 0, RackType::Any) };  // a single weapon rack
	CHECK(Keys(whitepeak) == std::vector<std::uint32_t>{ 0x54BC5, 0x54BC5, 0x54BC5, 0x5EA5A, 0x5EA5A, 0x5EA5A, 0 });

	// Hjalmar Manor's hand-placed plaque: its racks 2 to 6 units apart (and turned up to 6 degrees apart).
	const std::vector<PlaqueSlot> hjalmar{ Slot(0x55E80F, 0, 0, 0, Shield), Slot(0x55E811, 2.28f, 0, 0, Side), Slot(0x55E80E, -1.0f, 3.77f, 0, Side) };
	CHECK(Keys(hjalmar) == std::vector<std::uint32_t>{ 0x55E80F, 0x55E80F, 0x55E80F });

	// Become King of Skyrim: the three form IDs are not in a row; the origin still tells.
	const std::vector<PlaqueSlot> king{ Slot(0x6F608, 10, 10, 10, Shield), Slot(0x6F613, 10, 10, 10, Side), Slot(0x6F8B1, 10, 10, 10, Side) };
	CHECK(Keys(king) == std::vector<std::uint32_t>{ 0x6F608, 0x6F608, 0x6F608 });
}

TEST_CASE("Racks that are not a plaque's stay racks of their own", "[display][plaque]")
{
	// Creation Club homes' lone shield racks stand 59 to 67 units apart; stacked plaques 48 (Relics of Hyrule).
	const std::vector<PlaqueSlot> lone{ Slot(0xFAC, 0, 0, 0, Shield), Slot(0xFB1, 67.4f, 0, 0, Shield), Slot(0xB1C, 0, 59.4f, 0, Shield) };
	CHECK(Keys(lone) == std::vector<std::uint32_t>{ 0, 0, 0 });
	const std::vector<PlaqueSlot> stacked{ Slot(0x4571F5, 0, 0, 0, Side), Slot(0x4571FD, 0, 0, 48, Side) };
	CHECK(Keys(stacked) == std::vector<std::uint32_t>{ 0, 0 });
	// Two copies of one plain rack on a spot (vanilla dungeons) or a weapon plaque over a shield rack are no plaque.
	const std::vector<PlaqueSlot> plain{ Slot(0x91EFE, 5, 5, 5, RackType::Any), Slot(0x91EEB, 5, 5, 5, RackType::Any), Slot(0x100, 0, 0, 0, RackType::Any),
		Slot(0x101, 0, 0, 0, Shield), Slot(0x200, 90, 0, 0, RackType::Dagger), Slot(0x201, 90, 0, 0, RackType::LargeCase) };
	CHECK(Keys(plain) == std::vector<std::uint32_t>{ 0, 0, 0, 0, 0, 0 });
	// Just past the reach: two.
	const std::vector<PlaqueSlot> apart{ Slot(1, 0, 0, 0, Shield), Slot(2, kPlaqueReach + 0.5f, 0, 0, Side) };
	CHECK(Keys(apart) == std::vector<std::uint32_t>{ 0, 0 });
	CHECK(Keys({}).empty());
}

TEST_CASE("A plaque without its shield rack, or two on one spot", "[display][plaque]")
{
	// Only the two side racks: keyed by the lower form ID.
	const std::vector<PlaqueSlot> sides{ Slot(0x21, 0, 0, 0, Side), Slot(0x20, 0, 0, 0, Side) };
	CHECK(Keys(sides) == std::vector<std::uint32_t>{ 0x20, 0x20 });
	// A vanilla dungeon (Skyrim.esm 0x15277) places two plaques over each other: each side rack goes to the shield rack
	// nearest by form ID.
	const std::vector<PlaqueSlot> twice{ Slot(0xCC5B6, 0, 0, 0, Side), Slot(0xCC5B5, 0, 0, 0, Shield), Slot(0xCC5B4, 0, 0, 0, Side), Slot(0xCC5B0, 0, 0, 0, Side),
		Slot(0xCC5AF, 0, 0, 0, Side), Slot(0xCC5AE, 0, 0, 0, Shield) };
	CHECK(Keys(twice) == std::vector<std::uint32_t>{ 0xCC5B5, 0xCC5B5, 0xCC5B5, 0xCC5AE, 0xCC5AE, 0xCC5AE });
	// A second shield rack with nothing beside it stays a rack.
	const std::vector<PlaqueSlot> extra{ Slot(0x10, 0, 0, 0, Shield), Slot(0x11, 0, 0, 0, Side), Slot(0x50, 0, 0, 0, Shield) };
	CHECK(Keys(extra) == std::vector<std::uint32_t>{ 0x10, 0x10, 0 });
}

TEST_CASE("A plaque's slots show as they hang: weapon, shield, weapon", "[display][plaque]")
{
	const std::vector<PlaqueSlot> slots{ Slot(0x54BC6, 0, 0, 0, Side), Slot(0x54BC5, 0, 0, 0, Shield), Slot(0x54BC4, 0, 0, 0, Side) };
	CHECK(PlaqueOrder(slots) == std::vector<std::size_t>{ 2, 1, 0 });
	const std::vector<PlaqueSlot> two{ Slot(0x30, 0, 0, 0, Shield), Slot(0x31, 0, 0, 0, Side) };
	CHECK(PlaqueOrder(two) == std::vector<std::size_t>{ 1, 0 });
	CHECK(PlaqueOrder({}).empty());
}

TEST_CASE("A plaque's name comes from its slots' labels", "[display][plaque]")
{
	const std::vector<std::string> game{ "Shield Rack", "Left Weapon Rack", "Right Weapon Rack" };
	using L = std::vector<std::string>;
	// Unlabelled, or labelled with the game's own names (written when a slot was turned on): the plaque's name.
	CHECK(PlaqueName(L{ "", "", "" }, game) == "Shield Plaque");
	CHECK(PlaqueName(L{ "Shield Rack", "left weapon rack", "" }, game) == "Shield Plaque");
	CHECK(PlaqueName(L{}, game) == "Shield Plaque");
	// The shipped templates label each slot by its kind, at one place: the plaque at that place.
	CHECK(PlaqueName(L{ "Shield rack (by the bedroom end table)", "Left weapon rack (by the bedroom end table)", "Right weapon rack (by the bedroom end table)" },
			  game) == "Shield Plaque (by the bedroom end table)");
	CHECK(PlaqueName(L{ "Shield rack (by the strong box, 3)", "", "" }, game) == "Shield Plaque (by the strong box, 3)");  // only its shield rack listed
	CHECK(PlaqueName(L{ "Shield plaque (by the bed)" }, game) == "Shield Plaque (by the bed)");
	// A player's own label wins, on any slot.
	CHECK(PlaqueName(L{ "Shield rack (by the bed)", "Ancestral arms", "" }, game) == "Ancestral arms");
	CHECK(PlaqueName(L{ "Trophies (north wall)", "Left weapon rack (by the bed)" }, game) == "Trophies (north wall)");
}

namespace
{
	std::string ReadFile(const std::filesystem::path& a_path)
	{
		std::ifstream in(a_path, std::ios::binary);
		REQUIRE(in.good());
		return std::string(std::istreambuf_iterator<char>(in), {});
	}
}

TEST_CASE("A plaque's picker offers what one of its slots takes", "[display][plaque][categories]")
{
	TempDir dir;
	dir.Write("00_Default.json", ReadFile(std::filesystem::path(DOVA_DIST_DIR) / "Categories" / "00_Default.json"));
	Diagnostics diags;
	const auto  set = CategorySet::Compile(LoadCategoryDirectory(dir.Path(), diags), {}, diags);
	REQUIRE(diags.Empty());
	using P = std::vector<std::string>;
	const std::vector<DisplayFit> plaque{ DisplayFit{ DisplayKind::Rack, Side, true }, DisplayFit{ DisplayKind::Rack, Shield, true } };
	// The set's order: the weapons a side rack takes, then the shields' armor.
	CHECK(DisplayCategoryChoices(set, plaque) == P{ "weapons.*", "weapons.swords", "weapons.greatswords", "weapons.axes", "weapons.waraxes", "weapons.maces",
		"weapons.warhammers", "weapons.staves", "armor.*", "armor.shields", "armor.heavy", "armor.light" });
	CHECK(DisplayCategoryChoices(set, std::span<const DisplayFit>{}).empty());
	// What none of its slots takes is unfit; swords on the shield rack are fine, as the side racks take them.
	CHECK(UnfitDisplayCategories(set, P{ "weapons.swords", "armor.shields", "weapons.daggers", "soulgems.*" }, plaque) == P{ "weapons.daggers", "soulgems.*" });
}
