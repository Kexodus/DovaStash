#pragma once

// Runtime extractor for the player's installed Skyrim UI reskin theme and primary UI font.
//
// Reads loose files over BSAs (via Data/ then RE::BSResourceNiBinaryStream), inflates CWS/CFX SWFs with zlib,
// decodes JPEG bitmaps with Windows WIC when present, and delegates all parsing, TrueType compilation, and WCAG
// palette synthesis to dova::core (SwfFont + SkinTheme).
//
// Results are computed once per game session and cached.

#include <nlohmann/json.hpp>

#include <optional>
#include <string>
#include <string_view>

namespace dova::ui::prisma
{
	// Builds (or returns the cached) `{ "enabled": ..., "colors": ..., "font": ... }` payload for the Prisma page's
	// `{ "t": "theme", "data": ... }` message. When `a_enabled` is false, returns `{ "enabled": false }` so the page
	// reverts immediately to Dova Stash's bundled monochrome Jost styling.
	[[nodiscard]] nlohmann::json ThemePayload(bool a_enabled);

	// The icon an interaction-icon mod put in a game prompt (a reference's activate text, game::ActivateText): the key of
	// its glyph (the path goes to the page with TakeNewGlyphs) and its colour. nullopt for a plain verb, or when the
	// font or the glyph cannot be found. So Open on a chest shows the very icon the game shows on that chest.
	struct PromptIcon
	{
		std::string key;
		std::string color;
	};
	[[nodiscard]] std::optional<PromptIcon> PromptIconOf(std::string_view a_prompt);

	// `{ key: { "d", "w", "h" } }`: the glyphs registered since the last call that the page does not have yet (the page's
	// `{ "t": "glyphs" }` message); empty when none. ResendGlyphs: the page reloaded, so every glyph goes again.
	[[nodiscard]] nlohmann::json TakeNewGlyphs();
	void                         ResendGlyphs();
}
