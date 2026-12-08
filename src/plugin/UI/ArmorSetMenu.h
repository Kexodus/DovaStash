#pragma once

// A mannequin's armor set (DESIGN §8.4 "Mannequins"): what the mannequin card shows and the set its picker chooses
// (the sets themselves come from ArmorSetsModel). Main thread.

#include "Home/HomeRegistry.h"

namespace dova::ui
{
	// "Ebony" or "Auto": the set the mannequin's layout entry names.
	[[nodiscard]] std::string ArmorSetSummary(RE::FormID a_cellId, const core::FormRef& a_mannequin);
	// True when the mannequin has a specific armor set chosen (not Auto): categories do not apply.
	[[nodiscard]] bool HasChosenArmorSet(RE::FormID a_cellId, const core::FormRef& a_mannequin);
	// Number of pieces in a remembered custom outfit (`only && !set && !items.empty()`), or 0 if not in custom mode.
	[[nodiscard]] std::size_t CustomOutfitCount(RE::FormID a_cellId, const core::FormRef& a_mannequin);
	// True when the mannequin is currently wearing armor pieces.
	[[nodiscard]] bool MannequinHasArmor(const core::FormRef& a_mannequin);

	// Stores the choice (nullopt: Auto) in the mannequin's layout entry, saves the layout and tells the player.
	// A mannequin with no entry is used first (Controller::SetDisplayUsed, with its checks; nothing is chosen when
	// that refuses); one the player stopped using is refused.
	void ChooseArmorSet(RE::FormID a_cellId, const core::FormRef& a_mannequin, std::optional<core::FormRef> a_set);
}
