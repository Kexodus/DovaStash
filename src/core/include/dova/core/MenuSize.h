#pragma once

// Settings › Menus › Size, `[UI] iMenuSize` (docs/PRISMA-UI.md §4.2, DESIGN §10.1a): the Prisma UI menus' size in
// percent. 100 is SkyUI's own menu size: the page's root font is 0.8 × its screen-height size times iMenuSize / 100.
//
// Before iMenuSize the INI had iMenuScale (70-150) with no 0.8, so its 80 drew what 100 draws now. An INI that still
// has iMenuScale and no iMenuSize is read once through MenuSizeFromLegacyScale (same size on screen) and written
// back with iMenuSize, so the conversion never applies twice.

#include <algorithm>
#include <cstdint>

namespace dova::core
{
	inline constexpr std::int32_t kMenuSizeDefault = 100;
	inline constexpr std::int32_t kMenuSizeStep = 5;
	// The old 70-150 % of iMenuScale on screen (87.5-187.5), widened to the step.
	inline constexpr std::int32_t kMenuSizeMin = 85;
	inline constexpr std::int32_t kMenuSizeMax = 190;

	[[nodiscard]] constexpr std::int32_t ClampMenuSize(std::int32_t a_size) noexcept
	{
		return std::clamp(a_size, kMenuSizeMin, kMenuSizeMax);
	}

	// An old iMenuScale (clamped to its 70-150 first, as the plugin then did) as the iMenuSize drawing the same size:
	// × 1.25, to the nearest step, halves up (80 -> 100, 100 -> 125, 90 -> 115, 70 -> 90, 150 -> 190).
	[[nodiscard]] constexpr std::int32_t MenuSizeFromLegacyScale(std::int32_t a_scale) noexcept
	{
		const std::int32_t old = std::clamp(a_scale, 70, 150);
		// old × 5/4 to the nearest multiple of 5 = round(old / 4) × 5.
		return ClampMenuSize((old + 2) / 4 * kMenuSizeStep);
	}
}
