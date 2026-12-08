#pragma once

// Player-facing names for categories, patterns and container roles, and the Controller's questions, shared by every
// UI surface (the Prisma UI page, the questions it asks, QuickLoot info bar, activate prompt, HUD lines). Any thread.

#include "Home/HomeRegistry.h"

namespace dova::ui
{
	// The HUD line when Prisma UI is not installed: once when a game loads, and on every hotkey tap.
	inline constexpr auto kNeedsPrismaUI = "Dova Stash needs Prisma UI";

	// Category suggestion after a few learns (DESIGN §8.6), asked after the container closes ("{}": the category's
	// name, the container's label).
	inline constexpr std::string_view kSuggestCategory = "Dova Stash: send all {} to {}?";

	// Sell now's question (DESIGN §8.8) and its buttons: Sell, Look inside (opens the sell chest; the question comes
	// back when it closes), Cancel. With more than one sell chest to look in, the one it opens is named (the next one
	// each time).
	inline constexpr std::string_view kConfirmSell = "Sell {} for {} gold?\n{}";  // "14 items", gold, what goes (+ what stays)
	inline constexpr std::string_view kSellButton = "Sell";
	inline constexpr std::string_view kLookInside = "Look inside";
	inline constexpr std::string_view kLookInsideNamed = "Look inside {}";
	inline constexpr std::string_view kConfirmBuyBack = "Buy back {} for {} gold?\n{}";  // "14 items", gold, what

	// Category display name ("Swords"), falling back to the capitalized id.
	[[nodiscard]] std::string CategoryName(std::string_view a_id);
	// "Everything" for "*", "All Weapons" for "weapons.*", else the category name.
	[[nodiscard]] std::string PatternLabel(std::string_view a_pattern);
	// Short form for one-line summaries: "Weapons" for "weapons.*".
	[[nodiscard]] std::string PatternShortLabel(std::string_view a_pattern);

	// What a container is to Dova Stash, for display. Built from the published home copy
	// (HomeRegistry::Display), so it is safe and cheap from any thread, every frame.
	struct ContainerRole
	{
		enum class Kind : std::uint8_t
		{
			None,       // not in an enabled home, or not a container there
			Unmanaged,  // in an enabled home, not part of the layout
			Master,
			Bound,      // managed (categories and/or learned items)
			Ignored
		};
		Kind                                     kind{ Kind::None };
		std::shared_ptr<const home::DisplayHome> home;               // keeps `binding` alive
		const core::ContainerBinding*            binding{ nullptr };  // into home->layout
		std::size_t                              learned{ 0 };        // learned destinations pointing here
		// Their categories, most items first (DisplayHome::learnedCategories; null if none).
		const std::vector<std::pair<std::string, std::int32_t>>* learnedCategories{ nullptr };
	};
	[[nodiscard]] ContainerRole DescribeContainer(RE::TESObjectREFR* a_ref);

	// One-line summary of what goes in a container: "Weapons, Armor +2", "Master", "" (nothing to say).
	// A container with learned items only names their categories: "Books, learned".
	[[nodiscard]] std::string RoleSummary(const ContainerRole& a_role, std::size_t a_maxPatterns = 2);
}
