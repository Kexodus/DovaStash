#pragma once

// The models' snapshots as the JSON the Prisma page renders (docs/PRISMA-UI.md §3.1). Field names follow the
// snapshot structs (UI/Panel/Snapshot.h, DisplaysModel.h, ArmorSetsModel.h) in camelCase; refs are FormRef text,
// optional fields are left out when empty. Main thread (the snapshots are immutable, so any thread would do).

#include "UI/Panel/ArmorSetsModel.h"
#include "UI/Panel/DisplaysModel.h"
#include "UI/Panel/Snapshot.h"

#include <nlohmann/json.hpp>

namespace dova::ui::prisma
{
	[[nodiscard]] nlohmann::json HomeJson(const panel::HomeSnapshot& a_home);
	[[nodiscard]] nlohmann::json DisplaysJson(const panel::DisplaysSnapshot& a_displays);
	// Every set with a piece the player has, and the set a mannequin of the home is set to; `all` adds the rest
	// (the picker's "every set" search asks for them once).
	[[nodiscard]] nlohmann::json SetsJson(const panel::ArmorSetsSnapshot& a_sets, bool a_all);
	[[nodiscard]] nlohmann::json GlobalJson(const panel::GlobalSnapshot& a_global);
	// The category icons as SVG (docs/PRISMA-UI.md §3.2): { svgs: [svg], of: { "<category id>" | "*": index } }. Each
	// distinct icon once; a category whose icon has no SVG is left out (the page draws its dot).
	[[nodiscard]] nlohmann::json IconsJson();
	// Every setting as the page edits it: { section: { key: value } }, the INI's sections and the Settings structs' names.
	[[nodiscard]] nlohmann::json SettingsJson(const Settings::Values& a_values);
	// Applies the keys of `a_patch` (same shape, any subset) that name a setting and have its type; returns how many.
	std::size_t PatchSettings(Settings::Values& a_values, const nlohmann::json& a_patch);
	// "rack:1:1": the key a display row's `fit` and the `choices` map share.
	[[nodiscard]] std::string FitKey(const core::DisplayFit& a_fit);
}
