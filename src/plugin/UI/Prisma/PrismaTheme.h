#pragma once

// Runtime extractor for the player's installed Skyrim UI reskin theme and primary UI font.
//
// Reads loose files over BSAs (via Data/ then RE::BSResourceNiBinaryStream), inflates CWS/CFX SWFs with zlib,
// decodes JPEG bitmaps with Windows WIC when present, and delegates all parsing, TrueType compilation, and WCAG
// palette synthesis to dova::core (SwfFont + SkinTheme).
//
// Results are computed once per game session and cached.

#include <nlohmann/json.hpp>

namespace dova::ui::prisma
{
	// Builds (or returns the cached) `{ "enabled": ..., "colors": ..., "font": ... }` payload for the Prisma page's
	// `{ "t": "theme", "data": ... }` message. When `a_enabled` is false, returns `{ "enabled": false }` so the page
	// reverts immediately to Dova Stash's bundled monochrome Jost styling.
	[[nodiscard]] nlohmann::json ThemePayload(bool a_enabled);

	// The text of the fontconfig the game reads (Interface/fontconfig_<lang>.txt for a non-English sLanguage, else
	// Interface/fontconfig.txt; loose over BSA), or nullopt. The activate prompt asks it which icon fonts exist.
	[[nodiscard]] std::optional<std::string> GameFontConfig();
}
