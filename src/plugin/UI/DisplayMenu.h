#pragma once

// The display card (DESIGN §8.4): what the hotkey found at a rack, mannequin, plaque, display case or bookshelf, for
// PrismaStashUI::OpenDisplayMenu.

#include "Home/HomeRegistry.h"

namespace dova::ui
{
	// What the hotkey found when aimed at a display (DESIGN §8.4).
	struct DisplayMenu
	{
		RE::FormID               cellId{ 0 };
		core::FormRef            ref;   // rack activator, plaque, mannequin actor or case
		std::string              name;  // "Weapon Rack"
		core::DisplayKind        kind{ core::DisplayKind::Rack };
		bool                     inCase{ false };  // a rack slot inside a display case: the Display cases fill switch governs it
		bool                     plaque{ false };  // a shield plaque: `ref` is its key slot, and the card stands for all its slots
		core::DisplayFit         fit;  // what it holds (kind, rack type, crossbow node): its category picker
		std::vector<core::DisplayFit> fits;  // a plaque: each slot's (its picker offers what one of them takes)
		bool                     used{ false };  // in use (core::DisplayInUse): the layout uses it, or Uniques only does
		bool                     unique{ false };  // bound to its own items (game::FoundDisplay::unique)
		bool                     learned{ false };  // placed by hand (core/DisplayLearn.h): Auto-fill leaves it
		bool                     full{ false };  // it holds something now
		std::vector<std::string> categories;     // racks, mannequins, bookshelves: what they take (empty: anything that fits)
	};

	// What a display's category picker offers, as patterns: the loaded categories it can take
	// (core::DisplayCategoryChoices: a rack for any weapon "weapons.*" and each weapon category, a shield rack the
	// shields, a dagger rack the daggers; mannequins the armor they wear; bookshelves the books). Empty for plaques
	// and cases (made for their own items).
	[[nodiscard]] std::vector<std::string> DisplayCategoryChoices(const core::DisplayFit& a_fit);
	// A shield plaque's: what one of its slots can take.
	[[nodiscard]] std::vector<std::string> DisplayCategoryChoices(std::span<const core::DisplayFit> a_fits);
}
