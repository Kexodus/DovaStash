#pragma once

// Hand-placed displays (DESIGN §8.4, "Learned displays"; core/DisplayLearn.h): telling the player's own changes to a
// display from Dova Stash's, so that what the player places by hand is learned. Main thread only.
//
// How a change is seen, per kind:
// - Racks (weapon racks, shield plaque slots, the slots of glass display cases) and item plaques: the player activates the
//   rack, the weapon on it, the plaque (TESActivateEvent, events/EventSinks). Once no menu is open (the rack's weapon
//   list, the plaque's message) and the scripts had 1.5 s, and again 3 s later, the displays near what was activated are
//   read (game::DisplayContents) and compared with what they held before (the baseline below). A placement or swap is
//   learned. Taking an item down, including Take down on a plaque's card, only updates the baseline.
// - Bookshelves: the same for a book taken off the shelf in the world (its trigger takes it out of the shelf), and their
//   container menu for books put in or taken out (below).
// - Mannequins, display cases and bookshelves opened as containers (their script's menu, Browse, Dress by hand): the
//   Controller reads them when the ContainerMenu opens and again when it closes (Controller::OnContainerMenuClosed).
// The baseline: what every display of the player's cell holds, read when the player enters a set-up home (a moment after,
// once racks have their 3D), after each check, and after each change of Dova Stash's own (Ours). Dova Stash's own work is
// never learned: while a fill runs (display::Busy) or right after its moves (game::ItemMover::IsSuppressing) an
// activation is not watched (a plaque Dova Stash fills is activated for the player), and Ours drops every check under way
// and reads the baseline again once its work is done. Unknown readings never count (a rack whose weapon can't be found).

namespace dova::display::watch
{
	// The player activated `a_ref` (at `a_where`, read when the event came: a weapon picked up is gone by the time the task
	// runs).
	void OnActivated(RE::FormID a_ref, const RE::NiPoint3& a_where);
	// Dova Stash is changing displays (a fill, Redress, Return to stash): checks under way are dropped, and what the
	// displays hold is read again once it is done.
	void Ours(std::string_view a_why);
	// The cell or its setup changed, or a game loaded. Forget the old baseline and read the current cell
	// once it is a set-up home.
	void OnCell(std::string_view a_why);
	// kPreLoadGame / kNewGame: clears the baseline and cancels pending checks. Any thread.
	void Reset();
	// Lock-free cell FormID currently watched (0 if not watching), for EventSinks fast path.
	[[nodiscard]] RE::FormID WatchedCell() noexcept;
}
