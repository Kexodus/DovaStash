#pragma once

// Sort operations (DESIGN §8.1): snapshot inventories -> core::SortPlanner -> ItemMover, all inside
// one main-thread task so the stack table never goes stale between planning and moving.
//
// TODO(M5): chunk very large operations across frames (DESIGN §5 "Threading") if hitches show up.

#include "Home/HomeRegistry.h"

namespace dova::sort
{
	enum class Op : std::uint8_t
	{
		Deposit,     // player -> destinations (keep rules)
		Distribute,  // master -> destinations
		SortAll,     // every managed container -> its destination
		Retrieve,    // destinations -> player, by category pattern
		Restock      // destinations -> player, up to the restock targets (DESIGN §8.7)
	};

	[[nodiscard]] std::string_view OpName(Op a_op) noexcept;

	struct Result
	{
		bool         ran{ false };              // false: nothing was attempted (see message)
		std::int32_t items{ 0 };
		bool         displaysStarted{ false };  // a display::Fill job was started for this operation
		std::string  message;                   // one HUD line
		bool         failed{ false };           // the action could not run (the panel shows `message` red)
	};

	// `a_pattern` is used by Retrieve only; `a_source` by Distribute only: the master (the default) or an area
	// master (Layout::IsAnyMaster, DESIGN §6.7), which is an inbox too. The home must be the player's current cell. Deposit restocks
	// afterwards, in the same pass, when [Sorting] bRestockAfterDeposit is on and a quota rule restocks; what
	// goes on display is never restocked.
	[[nodiscard]] Result Run(home::Home& a_home, Op a_op, std::string_view a_pattern = {}, const std::optional<core::FormRef>& a_source = std::nullopt);

	// A restock target is in force in this home (the hotkey menus then offer Restock).
	[[nodiscard]] bool Restocks(const home::Home& a_home);

	// Restock on leaving (DESIGN §8.7, [Sorting] bRestockOnLeave) after the player is out of `a_home`
	// (HomeRegistry::Departed): Run's Restock with only the containers still in reach from outside
	// (home::CheckHomeContainer: a cell of the home that is still loaded, or a persistent reference). The others are
	// skipped (debug), never touched. `ran` false when no quota restocks; `items` 0 and no message when nothing moved.
	[[nodiscard]] Result RestockLeft(home::Home& a_home);

	// Fills one display the layout uses (DisplayFiller; "Fill now" in its menu): from what Deposit would
	// move off the player and what the managed containers hold. `a_force`: fill even when global/home
	// display mode is Uniques only or Off (explicit mannequin dressing).
	[[nodiscard]] Result FillDisplay(home::Home& a_home, const core::FormRef& a_display, bool a_force = false);

	// Safely unequips and moves worn/held armor off `a_mannequin` back into the home's sorted Dova Stash
	// containers (falling back to master, then player inventory — never loses an item). Base forms in
	// `a_keepForms` stay on the mannequin (for swapping sets without stripping pieces that already belong).
	[[nodiscard]] Result StashMannequinArmor(home::Home& a_home, const core::FormRef& a_mannequin, const std::set<core::FormRef>& a_keepForms = {});

	// The items `a_container` holds that a move may take: its own stock (the base record's pre-stocked items left out),
	// never quest items or unplayable tokens. What Remove from setup's Empty to master would send (the page shows it).
	[[nodiscard]] std::int32_t MovableCount(RE::TESObjectREFR* a_container);

	// Recovery is restricted to disabled setup containers in the current area. Rebuild the preview
	// at confirmation, then move the eligible stacks to the player without changing the layout.
	[[nodiscard]] std::int32_t RecoverableCount(const home::Home& a_home, const core::FormRef& a_container);
	[[nodiscard]] Result RecoverContents(const home::Home& a_home, const core::FormRef& a_container, std::int32_t a_confirmed);

	// Remove from setup's Empty to master: every stack MovableCount counts goes from `a_container` to the home's master
	// through ItemMover (each stack re-validated first; worn, favorited or quest ones stay where they are, and count
	// mismatches are logged). `failed` when it could not run (the master or the container out of reach, the player
	// elsewhere) or nothing it held could move: then nothing moved. The home must be the player's current cell.
	[[nodiscard]] Result EmptyToMaster(home::Home& a_home, const core::FormRef& a_container);

	// Item count per primary category id ("" = homeless) across the home's managed, available
	// containers, and per player filter ("user.*", DESIGN §7.3: those items are counted under their primary category
	// too). Used by the Retrieve menu.
	[[nodiscard]] std::map<std::string, std::int32_t> CountByCategory(home::Home& a_home);

	// What a filter being built would take in this home (the category picker's Advanced builder, DESIGN §7.3): the
	// items it matches in the managed containers and on the player, and the first `a_names` distinct names. With
	// `a_target` (the container it is for), the backtest too (core::BacktestFilter): what Sort all and Deposit would bring
	// there, and what stays where it is and why, the first `a_lines` stacks of it. `a_replaces`: the saved filter it edits.
	// Nothing moves.
	struct FilterPreviewLine
	{
		std::string   name;
		std::int32_t  count{ 0 };
		std::string   from;  // the container it is in ("" = the player)
		bool          comes{ false };
		std::string   why;  // not coming: "Learned: stays in Journals"
		bool          beatsLearned{ false };  // Beats learned would bring it
		core::IconRef icon;  // the player's inventory icon (I4 rules applied)
	};
	struct FilterPreview
	{
		std::int32_t                   items{ 0 };
		std::vector<std::string>       names;
		std::vector<FilterPreviewLine> lines;
		std::int32_t                   comes{ 0 };  // copies, all lines (not only the first a_lines)
		std::int32_t                   stays{ 0 };
		std::int32_t                   more{ 0 };  // stacks past a_lines
	};
	[[nodiscard]] FilterPreview PreviewFilter(home::Home& a_home, const core::CategoryDef& a_filter, const std::optional<core::FormRef>& a_target = std::nullopt,
		std::string_view a_replaces = {}, std::size_t a_names = 3, std::size_t a_lines = 50);

	// Player filters' icons (DESIGN §7.3): for each filter, the icon most of the stacks it takes wear (core::DominantIcon over
	// the player's inventory and, in `a_home`'s cell, its managed containers), into icons::SetFilterIcons. When the page
	// opens and a filter is saved, never per frame. True when they changed.
	bool RefreshFilterIcons(home::Home* a_home);

	// Learned destinations pointing at `a_container`, counted per primary category id of the item (items
	// that resolve to no category are left out). The category picker and the learned-only icon use it.
	[[nodiscard]] std::map<std::string, std::int32_t> LearnedByCategory(const core::Layout& a_layout, const core::FormRef& a_container);
}
