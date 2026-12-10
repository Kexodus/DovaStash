#pragma once

// What the activate prompt says about a container (DESIGN §10.3): "Chest (Weapons, Armor +2)", or with an
// interaction-icon mod's font in the game (Oblivion Interaction Icons), that font's glyphs for the categories
// ([Integrations] iPromptIcons; core/PromptIcons.h). The glyph map is Data/SKSE/Plugins/DovaStash/PromptIcons/*.json.

#include "UI/Labels.h"

namespace dova::ui
{
	// kDataLoaded, main thread, after the Store: reads PromptIcons/*.json and which of their fonts the game's fontconfig
	// maps. Read-only afterwards, so any thread may compose.
	void LoadPromptIcons();

	// True when a glyph map's font is in the game (the settings page then offers the icon styles). Any thread.
	[[nodiscard]] bool PromptIconsAvailable() noexcept;

	// The text after the container's name on the prompt's name line, with its leading space ("" for nothing to say).
	// `a_prompt` is the prompt as the game wrote it (an icon takes the colour of the mod's own tag in it).
	[[nodiscard]] std::string PromptSuffix(const ContainerRole& a_role, std::string_view a_prompt);
}
