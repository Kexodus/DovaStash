#pragma once

// Category icons in the game's own activate prompt (DESIGN §10.3, "Activate prompt").
//
// Looking at a managed container, the prompt's name line says what goes in it: "Chest (Weapons, Armor +2)". With an
// interaction-icon mod that adds an icon font to the game's fontconfig (Oblivion Interaction Icons: "$Iconographia"),
// the categories can show as that font's glyphs instead, written as the same Scaleform font tags the mod writes into
// the prompt: "Chest <font face='$Iconographia' color='#E5C7AA'>f</font>". The colour is the one the mod's own tag in
// that prompt carries, so the player's chosen icon scheme applies; no colour of ours.
//
// The map is data (Data/SKSE/Plugins/DovaStash/PromptIcons/*.json, merged in file-name order, later files win per
// category), so a player or a mod author can add glyphs for their categories or another icon font:
//
//   { "$schema": "dovastash-prompticons-1", "font": "$Iconographia", "icons": { "books": "P", "books.notes": "w" } }
//
// A category without a glyph takes its group's ("books.spelltomes" -> "books"); a player filter ("user.journals")
// takes the category it is built on (its first "Category is", else the group it shows under), unless the map names
// the filter itself; none at all: the category's name, as text.
//
// Engine-independent: the plugin says which fonts the game has (fontconfig.txt) and passes the prompt text.

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include <nlohmann/json_fwd.hpp>

#include "dova/core/Category.h"
#include "dova/core/Diagnostics.h"

namespace dova::core
{
	inline constexpr std::string_view kPromptIconsSchema = "dovastash-prompticons-1";

	// One glyph of an icon font: the font as a Scaleform font tag names it ("$Iconographia": a fontconfig map name,
	// or a font name) and the one character, UTF-8.
	struct PromptGlyph
	{
		std::string font;
		std::string glyph;

		bool operator==(const PromptGlyph&) const = default;
	};

	class PromptIconMap
	{
	public:
		// Adds one document's glyphs (later documents replace earlier ones per category). Problems are warnings and
		// skip only the entry: the icons are cosmetic. An unknown or missing "$schema" or "font" skips the file (error).
		void Add(const nlohmann::json& a_doc, std::string_view a_source, Diagnostics& a_diags);
		void AddText(std::string_view a_text, std::string_view a_source, Diagnostics& a_diags);

		// The glyph written for exactly this category id (any case), or null.
		[[nodiscard]] const PromptGlyph* Find(std::string_view a_id) const;
		// Every font the map names, once each, in first-use order.
		[[nodiscard]] std::vector<std::string> Fonts() const;
		[[nodiscard]] std::size_t              Size() const noexcept { return _glyphs.size(); }
		[[nodiscard]] bool                     Empty() const noexcept { return _glyphs.empty(); }

	private:
		std::unordered_map<std::string, PromptGlyph> _glyphs;  // lower-cased id -> glyph
		std::vector<std::string>                     _fonts;
	};

	// Reads every *.json directly inside `a_dir`, sorted by file name (case-insensitive). No directory: an empty map,
	// no diagnostic (the folder is optional).
	[[nodiscard]] PromptIconMap LoadPromptIconDirectory(const std::filesystem::path& a_dir, Diagnostics& a_diags);

	// The category a player filter stands for in the prompt: its first "categories" id (nested "any"/"all" ones
	// included), else its "parent" group; empty when it has neither.
	[[nodiscard]] std::string PromptSeedOf(const CategorySet::Category& a_filter);

	// The glyph for a container's category pattern: "a.b.*" and "a.b" look up "a.b", then "a", the first one whose font
	// `a_fontAvailable` accepts; a player filter ("user.x") looks up its own id first, then `a_takes` (the category most of
	// what it takes belongs to, DominantCategory: Notes built on Books shows the notes glyph, as the overlay shows its
	// items' note icon), then PromptSeedOf's. "*" and "user.*" have none. `a_categories` may be null (no filter seeds then).
	[[nodiscard]] std::optional<PromptGlyph> PromptGlyphFor(const PromptIconMap& a_map, std::string_view a_pattern, const CategorySet* a_categories,
		const std::function<bool(std::string_view)>& a_fontAvailable, std::string_view a_takes = {});

	// How the prompt shows a container's categories ([Integrations] iPromptIcons).
	enum class PromptStyle : std::uint8_t
	{
		Names = 0,          // "Chest (Weapons, Armor +2)"
		Icons = 1,          // "Chest <W> <A> <P>": the glyphs, names only for categories without one
		IconsAndNames = 2,  // "Chest (<W> Weapons, <A> Armor +2)"
	};
	inline constexpr std::size_t kPromptMaxNames = 2;  // names before "+N" (the prompt is one short line)
	inline constexpr std::size_t kPromptMaxIcons = 4;  // distinct glyphs before "+N"

	// What the prompt says about one container, before it is written out.
	struct PromptLabel
	{
		struct Part
		{
			std::string                name;   // "Weapons"
			std::optional<PromptGlyph> glyph;  // none: the name is written instead
		};
		std::string       lead;   // "Sell": "Sell: Clutter", or "Sell" alone without parts
		std::vector<Part> parts;
		std::string       trail;  // "learned": "Books, learned"; also alone ("3 learned items", "Master")

		[[nodiscard]] bool Empty() const noexcept { return lead.empty() && parts.empty() && trail.empty(); }
	};

	// The text that follows the container's name on the prompt's name line, with its leading space; empty when there is
	// nothing to say. Names: " (Sell: Weapons, Armor +2)". Icons: " <tag> <tag> +1 (Sell: Dwemer parts)": a glyph
	// shared by two parts is written once, and the parts without a glyph keep their names. Icons and names: each name
	// after its glyph. Without a single glyph every style reads as Names. `a_prompt` is the prompt as the game wrote
	// it: a glyph takes the colour of the first font tag there with the same face (FontTagColor), else none.
	[[nodiscard]] std::string ComposePromptLabel(const PromptLabel& a_label, PromptStyle a_style, std::string_view a_prompt,
		std::size_t a_maxNames = kPromptMaxNames, std::size_t a_maxIcons = kPromptMaxIcons);

	// The colour ("#E5C7AA", as written) of the first <font> tag in `a_text` whose face is `a_face` (any case; a
	// leading '$' on either side is ignored), or empty when there is none or it has no colour.
	[[nodiscard]] std::string FontTagColor(std::string_view a_text, std::string_view a_face);

	// "<font face='$Iconographia' color='#E5C7AA'>f</font>" (no color attribute when `a_color` is empty). '&', '<',
	// '>' and '\'' are written as entities.
	[[nodiscard]] std::string PromptFontTag(const PromptGlyph& a_glyph, std::string_view a_color);
}
