#pragma once

// Icons that the player's mods put into the game's own verb strings.
//
// Interaction-icon mods (Oblivion Interaction Icons and the like) rewrite Game Settings such as sOpen or sTakeAll into
// a Scaleform font tag that draws one glyph from an icon font: "<font face='$Iconographia' color='#E5C7AA'> X </font>".
// Dova Stash reads the same strings, so its matching verbs ("Open", "Retrieve") carry the icon the game shows. Which
// mod wrote the string does not matter: any font tag around a single glyph is an icon.
//
// Engine-independent: the plugin reads the Game Settings and resolves the face through fontconfig.txt (SwfFont.h).

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace dova::core
{
	struct FontTagIcon
	{
		std::string   face;       // the tag's face as written: a fontconfig name ("$Iconographia") or a font name
		std::string   color;      // "#RRGGBB" (upper case), empty when the tag has none or it is not a hex colour
		std::string   glyph;      // the one character, UTF-8
		std::uint32_t codepoint{ 0 };
	};

	// Parses a string that is a single <font face=...> tag around one visible character (spaces around it allowed,
	// HTML entities &amp; &lt; &gt; &quot; &apos; decoded). Returns nullopt for plain text, a tag without a face, a tag
	// around more than one character, or text outside the tag.
	[[nodiscard]] std::optional<FontTagIcon> ParseFontTagIcon(std::string_view a_text);

	// The icon in a crosshair prompt's verb (TESBoundObject::GetActivateText: the verb, then the name on the next line):
	// the first font tag around one glyph on its first line. nullopt when the verb is plain text.
	[[nodiscard]] std::optional<FontTagIcon> ParsePromptIcon(std::string_view a_prompt);
}
