#pragma once

// Restock on leaving a home (DESIGN §8.7 When, [Sorting] bRestockOnLeave): when the player leaves a home they were
// really in, Restock runs against that home's containers. Two pure decisions:
//
// - DepartureWatch follows the player from cell to cell. Every cell belongs to one home (its own main cell, or the
//   home whose layout lists it: CellMembership), so moving between the cells of a multi-cell home is not leaving.
//   A visit counts only once the player has been in a loaded (attached) cell of the home: a coc or fast travel that
//   passes through a cell before it loads is no visit, and a game load forgets the visit (Reset).
// - JudgeDoorExit: whether a load door the player activates in a home leads out of it. The plugin restocks right
//   then, while every container of the home is loaded; after the move only what Home/Areas.h lets an operation reach
//   from another cell is left (loaded cells, persistent references).

#include <cstdint>
#include <optional>
#include <string_view>

#include "dova/core/FormRef.h"

namespace dova::core
{
	// The player's cell, as DepartureWatch sees it.
	struct CellVisit
	{
		std::optional<FormRef> home;    // the main cell of the home the cell belongs to; nullopt: none (a temporary cell)
		bool                   loaded{ false };  // the cell is loaded (attached): the player is really there
	};

	class DepartureWatch
	{
	public:
		// The player's cell changed, or the same cell was looked at again (now loaded). Returns the home just left:
		// the player was in it, in a loaded cell, and is now in a cell that belongs to another home or to none.
		[[nodiscard]] std::optional<FormRef> Moved(const CellVisit& a_now);
		// A game is loaded or started: no visit, nothing to leave.
		void Reset() noexcept;

		// The home the player is in, and whether they have really been there (a loaded cell of it).
		[[nodiscard]] const std::optional<FormRef>& Home() const noexcept { return _home; }
		[[nodiscard]] bool                          Visited() const noexcept { return _home.has_value() && _visited; }

	private:
		std::optional<FormRef> _home;
		bool                   _visited{ false };
	};

	enum class DoorExit : std::uint8_t
	{
		Stays,   // the door leads to another cell of the same home
		Leaves,  // the door leads out of the home
		Unknown  // cannot tell yet: no restock at the door (the cell change after the move decides)
	};

	// Where the door activated in a home leads (its linked door).
	struct DoorTarget
	{
		bool placed{ false };    // the linked door is in memory and placed in a cell
		bool inHome{ false };    // ... in one of the home's cells (an exterior one matched by worldspace and grid)
		bool interior{ false };  // ... in an interior cell (interiors are always matched: by form id)
		// The home has an exterior cell whose worldspace and grid are not known yet (it has not been in memory this
		// session): an exterior linked door may stand in it.
		bool unplacedExterior{ false };
	};

	[[nodiscard]] DoorExit         JudgeDoorExit(const DoorTarget& a_target) noexcept;
	[[nodiscard]] std::string_view DoorExitName(DoorExit a_exit) noexcept;
}
