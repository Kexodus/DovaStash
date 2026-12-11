#pragma once

// The home's own stock (DESIGN §8.1a): what a home's containers came with, and gold in a sell chest.
//
// A home mod's author fills containers in the editor: items on the container's base record (CONT), which every Dova Stash
// operation leaves alone (the plugin subtracts them from its snapshots, game::SubtractBaseStock), and leveled lists, which
// the game resolves into the reference's own inventory once, so they look like anything the player put there. A sell
// chest that came with gold and garlic would keep the gold forever and sell the garlic. The home's sort moves such items
// where Dova Stash's rules put them, with two scopes:
// - Setup: once when a home is set up (a template or setup applied; recorded in the setup, HomeStockSorted) and for a
//   container's first category role. Everything in the swept containers is the home's as far as anyone can tell: what
//   does not belong where it is moves, and a sell chest is emptied (what it holds goes to its category's container, else
//   the master). The master and area masters are inboxes and are left as they are (Distribute and Sort all sort them).
// - SortAll: with every Sort all, and when a container becomes the sell chest. The base record's share (`own`) moves when it
//   does not belong where it is; in a sell chest also gold and whatever the chest would not take itself (no category,
//   fixed item or learned item of it sends it there: the player never put it there through Dova Stash or by hand with
//   Learn on). Everything else (`rest`) is Sort all's: what the player put in a sell chest that it takes stays to be sold.
// Common rules:
// - sources: the master, area masters, containers with categories or fixed items, and sell chests (available, not
//   ignored, not a display). Containers without a job (a keepsake chest, a home's Test Chest left unbound) and displays
//   are never touched;
// - destinations: SortPlanner's, with every sell chest left out (SortPlanner::WithoutSellChests): this sort never sends
//   anything to be sold. What is already where it belongs stays; so does what has no destination, and a homeless item in
//   the master or an area master;
// - never moved: quest items, non-playable and nameless items, items that come back when stored (SortPlanner::CanMove).
//   The plugin leaves out stacks owned by someone else and containers that run a script.
//
// Gold (IsCurrency) is never sold: SortPlanner never routes it to a sell chest, Learn never learns it into one, and
// core::sell::Judge never sells it.

#include <cstdint>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

#include "dova/core/Item.h"
#include "dova/core/Layout.h"
#include "dova/core/SortPlanner.h"

namespace dova::core
{
	// Gold: selling it for gold means nothing, so it is never sold and never sent to a sell chest.
	[[nodiscard]] bool IsCurrency(const ItemInfo& a_item) noexcept;

	enum class StockScope : std::uint8_t
	{
		Setup,   // everything in the swept containers; a sell chest is emptied
		SortAll  // the base record's share; in a sell chest also gold and what the chest would not take itself
	};

	// One container's stacks, split by where they come from. Stack ids are those of the plugin's snapshot; a stack may be in
	// both lists (its copies split between them).
	struct StockContents
	{
		FormRef               ref;
		std::vector<ItemInfo> own;   // the base record's share: copies the home came with for sure
		std::vector<ItemInfo> rest;  // the rest: leveled lists the home came with, and what the player put there
	};

	// What the home's sort did with one stack (for logs and tests).
	struct StockDecision
	{
		enum class Outcome : std::uint8_t
		{
			Move,           // to `destination`
			InPlace,        // it already is where it belongs (a homeless item in a master too)
			Player,         // SortAll scope: not the home's own, Sort all's rules decide (a sell chest takes it: it stays)
			Unmovable,      // quest, non-playable, nameless, comes back when stored, or an empty stack
			NoDestination,  // no available container takes it
			NotSource       // its container is not swept: no job, ignored, a display, not managed or not available
		};

		Outcome                    outcome{ Outcome::NotSource };
		std::optional<Destination> destination;

		[[nodiscard]] static std::string_view OutcomeName(Outcome a_outcome) noexcept;
	};

	// True when the home's sort takes from `a_container`: available, managed and not ignored, not a display, and the master,
	// an area master, a sell chest or a container with categories or fixed items.
	[[nodiscard]] bool IsHomeStockSource(const SortPlanner& a_planner, const Layout& a_layout, const FormRef& a_container);

	// The moves that put the home's own stock where it belongs (a master in the Setup scope: NotSource). `a_explain`, when given, receives one decision list per
	// container (parallel to `a_stock`): its `own` stacks, then its `rest`.
	[[nodiscard]] std::vector<Move> PlanHomeStock(const SortPlanner& a_planner, const Layout& a_layout, std::span<const StockContents> a_stock,
		StockScope a_scope, std::vector<std::vector<StockDecision>>* a_explain = nullptr);

	// The setup's "setupSorted": true: the home's own stock was sorted when it was set up, so setting it up again (another
	// template, Re-apply, a restored setup) does not sort it again on its own. Sort all still does its part. Player layouts
	// only: ApplyTemplate keeps the player's mark and never takes one from a template; ExportAsTemplate drops it.
	inline constexpr std::string_view kSetupSortedKey = "setupSorted";
	[[nodiscard]] bool HomeStockSorted(const Layout& a_layout) noexcept;
	void               MarkHomeStockSorted(Layout& a_layout);
}
