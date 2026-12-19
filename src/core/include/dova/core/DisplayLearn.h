#pragma once

// Learned displays (DESIGN §8.4, "Learned displays"; the user's ask, 2026-12-11: "anytime a player redresses/places an item
// by hand on any display, we should consider it learned and save it, disabling the auto fill and indicating in the UI that
// its 'learned'. The idea here being a player can decorate however they see fit and the layout (or eventually a fully
// saved template) can respect it.").
//
// Decisions:
// - Learn placements and swaps on racks and item plaques. Taking an item down leaves the previous setup intact, including
//   a piece the player may want to put back. Inventory displays still learn what the player leaves in them, even if empty.
//   A learned entry keeps its categories, preferred items, chosen set or outfit for when Auto-fill is turned on again.
// - Contents are base forms, one per copy, sorted: what a rack holds (its weapon), what a mannequin wears, what a case or a
//   bookshelf holds, and for an item plaque the items it is made for while it shows one (it shows a model, not a copy).
//   The plugin reads them before and after the player acts; a reading it could not make (nullopt) never counts as a change.
// - Dova Stash's own work is never learned: the plugin reads displays only after the player acted, and drops the reading
//   while a fill, a Redress or any other move of its own runs.
// - A learned display keeps its own items for itself (`only`, LearnedTakes) and takes priority over other displays and
//   storage containers during Deposit / Sort all (DisplayRole::Fill unless its kind is set to Fill now only, in which case
//   it reserves them until Put back or a template's `putBack`). Nothing else ever goes on it; what is not there stays
//   missing, shown on its card, and nothing is deleted.
// - Turning Auto-fill on again forgets the contents (ForgetLearnedDisplay); nothing is taken off the display.

#include <optional>
#include <span>
#include <vector>

#include "dova/core/DisplayKind.h"
#include "dova/core/FormRef.h"
#include "dova/core/Layout.h"

namespace dova::core
{
	// A display's contents as learning compares them: sorted (one entry per copy).
	[[nodiscard]] std::vector<FormRef> DisplayContents(std::vector<FormRef> a_forms);
	// The contents differ (as multisets). Unknown on either side (nullopt) never counts as a change.
	[[nodiscard]] bool ChangedByHand(const std::optional<std::vector<FormRef>>& a_before, const std::optional<std::vector<FormRef>>& a_after);
	// At least one item was added compared to `a_before` (not a pure removal). Unknown on either side returns false.
	[[nodiscard]] bool AddedByHand(const std::optional<std::vector<FormRef>>& a_before, const std::optional<std::vector<FormRef>>& a_after);
	// Use the actual kind from the game: a layout may omit it. A rack slot or item plaque only learns a placement.
	[[nodiscard]] bool CanLearnDisplay(DisplayKind a_kind, std::span<const FormRef> a_contents) noexcept;
	// Learns eligible contents (sorted here): `learned` set, `putBack` and `ignored` off. Returns whether the entry changed.
	bool LearnDisplay(DisplayBinding& a_entry, DisplayKind a_kind, std::vector<FormRef> a_contents);
	// Back to Auto-fill on purpose: `learned` (and its unparsed entries) and `putBack` gone. Returns whether it was learned.
	bool ForgetLearnedDisplay(DisplayBinding& a_entry);
	// The learned items the display does not hold now (multiset difference), in learned order.
	[[nodiscard]] std::vector<FormRef> LearnedMissing(std::span<const FormRef> a_learned, std::span<const FormRef> a_holds);
	// What a learned display may take when it is put back: a rack, mannequin or bookshelf its learned items (as `items` with
	// `only`); an item plaque or a case what it is made for that it learned (`a_madeFor` that `a_learned` names).
	[[nodiscard]] std::vector<FormRef> LearnedTakes(DisplayKind a_kind, std::span<const FormRef> a_madeFor, std::span<const FormRef> a_learned);
	// A display waiting to be put back that holds every learned item now stops waiting. Returns whether the entry changed.
	bool SettlePutBack(DisplayBinding& a_entry, std::span<const FormRef> a_holds);
}
