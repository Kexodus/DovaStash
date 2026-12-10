#pragma once

// Names the player gave containers (and anything else a layout's `names` lists, DESIGN §6.4), shown without writing
// them into the game save: a detour on TESObjectREFR::GetDisplayFullName returns the layout's name for a listed
// reference, else the game's own. Every surface that names a reference through it follows: the activate prompt, the
// container menu's title, QuickLoot IE's title, our cards. On VR (the SE Address Library ID is not checked against
// VR's) or when the detour fails, the names are written onto the references instead (ExtraTextDisplayData, as a cache
// rebuilt from the layout whenever the home loads; nothing marks them for the save).

#include <string>
#include <utility>
#include <vector>

namespace dova::hooks::refnames
{
	// Installs the detour (kDataLoaded). Logs which path is taken, once.
	void Install();
	// True when names come from the detour; false: the ExtraTextDisplayData fallback (game::SetRefName).
	[[nodiscard]] bool Hooked() noexcept;
	// Replaces the table of names (reference FormID -> name). Main thread. Cheap when nothing changed.
	void Set(std::vector<std::pair<RE::FormID, std::string>> a_names);
	// The name the table gives `a_ref`, or nullptr.
	[[nodiscard]] const char* Find(RE::FormID a_ref) noexcept;
	// The game's own name for a reference, around the table (its custom name in the save, else its base object's).
	[[nodiscard]] const char* GameName(RE::TESObjectREFR* a_ref);
}
