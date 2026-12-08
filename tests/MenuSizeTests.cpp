// Settings › Menus › Size: the old [UI] iMenuScale read as the new iMenuSize (dova/core/MenuSize.h).

#include <catch2/catch_test_macros.hpp>

#include <dova/core/MenuSize.h>

using namespace dova::core;

TEST_CASE("MenuSize: an old iMenuScale keeps its size on screen", "[menusize]")
{
	CHECK(MenuSizeFromLegacyScale(80) == 100);  // SkyUI's size, the new default
	CHECK(MenuSizeFromLegacyScale(100) == 125);  // the old default
	CHECK(MenuSizeFromLegacyScale(120) == 150);
	CHECK(MenuSizeFromLegacyScale(140) == 175);
}

TEST_CASE("MenuSize: off-grid results go to the nearest step, halves up", "[menusize]")
{
	CHECK(MenuSizeFromLegacyScale(85) == 105);   // 106.25
	CHECK(MenuSizeFromLegacyScale(90) == 115);   // 112.5
	CHECK(MenuSizeFromLegacyScale(95) == 120);   // 118.75
	CHECK(MenuSizeFromLegacyScale(70) == 90);    // 87.5, the old minimum
	CHECK(MenuSizeFromLegacyScale(150) == 190);  // 187.5, the old maximum
	for (std::int32_t old = 70; old <= 150; ++old) {
		const auto size = MenuSizeFromLegacyScale(old);
		CHECK(size % kMenuSizeStep == 0);
		CHECK(size >= kMenuSizeMin);
		CHECK(size <= kMenuSizeMax);
		CHECK(size * 4 >= old * 5 - 10);  // within half a step of old × 1.25
		CHECK(size * 4 <= old * 5 + 10);
	}
}

TEST_CASE("MenuSize: out-of-range old values clamp as the old plugin did", "[menusize]")
{
	CHECK(MenuSizeFromLegacyScale(0) == 90);
	CHECK(MenuSizeFromLegacyScale(-40) == 90);
	CHECK(MenuSizeFromLegacyScale(500) == 190);
}

TEST_CASE("MenuSize: the range", "[menusize]")
{
	CHECK(ClampMenuSize(kMenuSizeDefault) == 100);
	CHECK(ClampMenuSize(50) == kMenuSizeMin);
	CHECK(ClampMenuSize(300) == kMenuSizeMax);
	CHECK(ClampMenuSize(130) == 130);
}
