// Vanilla display cases (DESIGN §8.4): which rack slots sit inside a glass lid. Positions and bounds are the
// plugin data's (esm_dump.py): Whitepeak Tower, Hjerim.

#include <catch2/catch_test_macros.hpp>

#include "dova/core/Display.h"

using namespace dova::core;

namespace
{
	constexpr CaseBounds kLarge{ { -64, -34, 0 }, { 63, 30, 85 } };  // DisplayCaseLgAngled01
	constexpr CaseBounds kSmall{ { -34, -12, 0 }, { 34, 13, 22 } };  // DisplayCaseSmAngled01

	bool In(const float (&a_slot)[3], const float (&a_lid)[3], float a_angleZ, const CaseBounds& a_bounds)
	{
		const float offset[3]{ a_slot[0] - a_lid[0], a_slot[1] - a_lid[1], a_slot[2] - a_lid[2] };
		return InCaseBounds(offset, a_angleZ, a_bounds);
	}
}

TEST_CASE("Display case lids are told by their model or EditorID", "[display][case]")
{
	CHECK(IsDisplayCaseName("Clutter\\DisplayCases\\DisplayCaseLgAngled01.nif"));
	CHECK(IsDisplayCaseName("clutter/displaycases/displaycasesmangled01.nif"));
	CHECK(IsDisplayCaseName("DisplayCaseSmAngled01"));
	CHECK(IsDisplayCaseName("bcr58DisplayCaseLg"));
	CHECK_FALSE(IsDisplayCaseName("Clutter\\DisplayCases\\GlassDoor01.nif"));  // only the file name counts
	CHECK_FALSE(IsDisplayCaseName("Architecture\\Winterhold\\WinterholdLDoor02.nif"));
	CHECK_FALSE(IsDisplayCaseName(""));
}

TEST_CASE("A rack slot is in the case whose bounds hold it", "[display][case]")
{
	// Whitepeak Tower: the case 0x000952F4 and its slot 0x000F85CF share an origin.
	CHECK(In({ 112, 386, 768 }, { 112, 386, 768 }, 0.0f, kLarge));
	// Back-to-back dagger cases 28 units apart: each slot is in its own case only.
	const float lidA[3]{ -464, -882, -322 };  // 0x000C6BFA, turned 270°
	const float lidB[3]{ -492, -882, -322 };  // 0x000C6BFB, turned 90°
	CHECK(In({ -464, -882, -322 }, lidA, 4.712f, kSmall));
	CHECK_FALSE(In({ -464, -882, -322 }, lidB, 1.571f, kSmall));
	CHECK(In({ -492, -882, -322 }, lidB, 1.571f, kSmall));
	CHECK_FALSE(In({ -492, -882, -322 }, lidA, 4.712f, kSmall));
	// A wall rack 99 units from a small case (0x000F366B by 0x000FAE04) is not in it.
	CHECK_FALSE(In({ -420, -162, 0 }, { -402, -88, 64 }, 4.712f, kSmall));

	// Hjerim: dagger cases stacked 48 units apart, and a wall plaque 56 units from the upper one.
	const float lower[3]{ 2947.709f, -1313.627f, 206.525f };  // 0x00102A23
	const float upper[3]{ 2947.709f, -1313.627f, 254.382f };  // 0x00102A26
	CHECK(In({ 2947.709f, -1313.627f, 206.525f }, lower, 3.159f, kSmall));
	CHECK_FALSE(In({ 2947.709f, -1313.627f, 206.525f }, upper, 3.159f, kSmall));
	CHECK(In({ 2947.709f, -1313.627f, 254.382f }, upper, 3.159f, kSmall));
	CHECK_FALSE(In({ 2971.464f, -1345.643f, 293.673f }, upper, 3.159f, kSmall));  // the plaque 0x00102920
}

TEST_CASE("The bounds turn with the lid", "[display][case]")
{
	// 50 units along the large case's long side (local x, bounds -64..63): inside unturned, and inside a lid
	// turned 90° only once the offset turns with it.
	CHECK(In({ 50, 0, 10 }, { 0, 0, 0 }, 0.0f, kLarge));
	CHECK_FALSE(In({ 0, 50, 10 }, { 0, 0, 0 }, 0.0f, kLarge));
	const float quarter = 1.5707964f;
	CHECK(In({ 0, -50, 10 }, { 0, 0, 0 }, quarter, kLarge));  // turned clockwise, its long side runs north-south
	CHECK_FALSE(In({ 50, 0, 10 }, { 0, 0, 0 }, quarter, kLarge));
	CHECK_FALSE(In({ 0, 0, 100 }, { 0, 0, 0 }, 0.0f, kLarge));  // above the glass
}

TEST_CASE("A slot inside a case fills with the Display cases switch", "[display][case]")
{
	CHECK(FillKindOf(DisplayKind::Rack, true) == DisplayKind::Case);
	CHECK(FillKindOf(DisplayKind::Rack, false) == DisplayKind::Rack);
	CHECK(FillKindOf(DisplayKind::Mannequin, true) == DisplayKind::Mannequin);
	CHECK(DisplayFillTakes(DisplayFillOf(DisplayKind::Case), FillKindOf(DisplayKind::Rack, true), false));
	CHECK_FALSE(DisplayFillTakes(DisplayFillOf(DisplayKind::Rack), FillKindOf(DisplayKind::Rack, true), false));
}
