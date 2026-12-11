#pragma once

// Quick keys stay where the player put them (DESIGN §11.1). One key per slot: the modifier and each verb (Deposit,
// Sort all, Restock, Open master, Sell, then Search). Nothing ever moves or unbinds another slot's key behind the
// player's back:
//
// - MergeQuickKeys (every Settings change): a slot asking for a key that the modifier or another verb holds keeps its
//   old key; a verb is unbound (kQuickKeyOff) only by a change that does nothing else (the player's Off on that row).
// - DropSharedQuickKeys (loading the INI): a verb on the modifier's key or on an earlier verb's is unbound, the first
//   keeps it. A verb the INI leaves off stays off.
//
// Shift, Ctrl and Alt count on either side (DirectInput codes 42/54, 29/157, 56/184), so the two sides are one key here.

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

namespace dova::core
{
	inline constexpr std::int32_t kQuickKeyOff = -1;
	inline constexpr std::size_t  kQuickVerbCount = 6;              // Deposit, Sort all, Restock, Open master, Sell, Search
	inline constexpr std::size_t  kQuickModifierSlot = kQuickVerbCount;  // a slot index that means the modifier

	struct QuickKeySet
	{
		std::int32_t                              modifier{ kQuickKeyOff };  // the modifier's own key (resolved), or off
		std::array<std::int32_t, kQuickVerbCount> verbs{ kQuickKeyOff, kQuickKeyOff, kQuickKeyOff, kQuickKeyOff, kQuickKeyOff, kQuickKeyOff };

		[[nodiscard]] std::int32_t At(std::size_t a_slot) const noexcept { return a_slot == kQuickModifierSlot ? modifier : verbs[a_slot]; }
		std::int32_t&              At(std::size_t a_slot) noexcept { return a_slot == kQuickModifierSlot ? modifier : verbs[a_slot]; }

		bool operator==(const QuickKeySet&) const = default;
	};

	// A change that was not made: `slot` (a verb's index, or kQuickModifierSlot) asked for `key` and kept its old one.
	struct QuickKeyRefusal
	{
		std::size_t                slot{ 0 };
		std::int32_t               key{ kQuickKeyOff };
		std::optional<std::size_t> holder;  // the slot that has `key`; nullopt: an unbind that came with other changes
	};

	// Right Shift, Right Ctrl and Right Alt as their left side; every other code as it is.
	[[nodiscard]] std::int32_t SidelessKey(std::int32_t a_key) noexcept;

	// The slot other than `a_except` that has `a_key` in `a_set` (kQuickModifierSlot for the modifier), or nullopt.
	[[nodiscard]] std::optional<std::size_t> QuickKeyHolder(const QuickKeySet& a_set, std::int32_t a_key, std::optional<std::size_t> a_except = std::nullopt) noexcept;

	// `a_wanted` is what a Settings change asks for, `a_now` the keys in use (one key per slot). Every change that would
	// leave two slots on one key goes back to its `a_now` key (both, when two changes ask for one key), and so does a
	// verb's unbind that comes with any other change. Whatever is left is applied as a whole, so a full set of
	// distinct keys (Put back) is taken even where it shuffles keys between verbs. Returns what was refused.
	[[nodiscard]] std::vector<QuickKeyRefusal> MergeQuickKeys(const QuickKeySet& a_now, QuickKeySet& a_wanted);

	// Loading: a verb on the modifier's key or on an earlier verb's is unbound (`holder` keeps it).
	[[nodiscard]] std::vector<QuickKeyRefusal> DropSharedQuickKeys(QuickKeySet& a_set);
}
