#pragma once

// The home's own stock, plugin side (core/HomeStock.h, DESIGN §8.1a). What a home's containers came with (their base
// record's items, which Sort all, Retrieve, Restock and the displays otherwise leave alone: game::SubtractBaseStock),
// and gold in a sell chest, go where Dova Stash's rules put them, never into a sell chest. Containers that run a script
// and stacks owned by someone else are skipped and logged. Main thread.

#include "Game/ItemAdapter.h"
#include "Home/HomeRegistry.h"
#include "Sort/SortEngine.h"

#include <dova/core/HomeStock.h>
#include <dova/core/SortPlanner.h>

namespace dova::sort::stock
{
	// The moves (core::PlanHomeStock), planned from fresh snapshots of the home's containers added to `a_stacks` (the moves
	// carry those stack ids), each stack split into the base record's share (game::SubtractBaseStock) and the rest. `a_only`:
	// that container alone. Logs the plan at debug (one line per stack) and a summary at info when there is any.
	[[nodiscard]] std::vector<core::Move> Plan(const home::Home& a_home, const core::SortPlanner& a_planner, game::StackTable& a_stacks,
		core::StockScope a_scope, const std::optional<core::FormRef>& a_only = std::nullopt);

	// Sorts it now: Setup after a home is set up (the whole home; the setup is then marked, core::MarkHomeStockSorted, and the
	// caller saves it) or for a container's first category role; SortAll for a container that just became the sell chest
	// (`a_only`). The player must be in the home; no container menu open. `items`: what moved; `message`: one HUD line, ""
	// when nothing moved.
	[[nodiscard]] Result Run(home::Home& a_home, core::StockScope a_scope, const std::optional<core::FormRef>& a_only = std::nullopt);
}
