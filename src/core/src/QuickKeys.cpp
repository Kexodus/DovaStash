#include "dova/core/QuickKeys.h"

#include <algorithm>

namespace dova::core
{
	namespace
	{
		constexpr std::array<std::size_t, kQuickVerbCount + 1> kSlots{ kQuickModifierSlot, 0, 1, 2, 3, 4, 5 };

		void Refuse(std::vector<QuickKeyRefusal>& a_out, std::size_t a_slot, std::int32_t a_key, std::optional<std::size_t> a_holder)
		{
			if (std::ranges::none_of(a_out, [&](const QuickKeyRefusal& r) { return r.slot == a_slot; })) {
				a_out.push_back({ a_slot, a_key, a_holder });
			}
		}
	}

	std::int32_t SidelessKey(std::int32_t a_key) noexcept
	{
		switch (a_key) {
		case 54:  // Right Shift
			return 42;
		case 157:  // Right Ctrl
			return 29;
		case 184:  // Right Alt
			return 56;
		default:
			return a_key;
		}
	}

	std::optional<std::size_t> QuickKeyHolder(const QuickKeySet& a_set, std::int32_t a_key, std::optional<std::size_t> a_except) noexcept
	{
		if (a_key < 0) {
			return std::nullopt;
		}
		const auto key = SidelessKey(a_key);
		// The modifier first: a verb on the modifier's key is never a verb's key to take.
		for (auto slot : kSlots) {
			if (slot != a_except && a_set.At(slot) >= 0 && SidelessKey(a_set.At(slot)) == key) {
				return slot;
			}
		}
		return std::nullopt;
	}

	std::vector<QuickKeyRefusal> MergeQuickKeys(const QuickKeySet& a_now, QuickKeySet& a_wanted)
	{
		std::vector<QuickKeyRefusal> refused;
		const auto changed = [&](std::size_t a_slot) { return a_wanted.At(a_slot) != a_now.At(a_slot); };
		const auto changes = std::ranges::count_if(kSlots, changed);

		// Unbinding a verb is a change of its own (the row's Off): with anything else it is a side effect, refused.
		if (changes > 1) {
			for (std::size_t verb = 0; verb < kQuickVerbCount; ++verb) {
				if (changed(verb) && a_wanted.verbs[verb] == kQuickKeyOff) {
					Refuse(refused, verb, kQuickKeyOff, std::nullopt);
					a_wanted.verbs[verb] = a_now.verbs[verb];
				}
			}
		}

		// A changed slot that shares its key with any other goes back to its old key; that can make a change that took
		// the old key share it in turn, so again until none does. Each pass puts back at least one change: it ends.
		for (;;) {
			std::vector<std::pair<std::size_t, std::size_t>> clashes;  // (changed slot, the slot it clashes with)
			for (auto slot : kSlots) {
				if (!changed(slot)) {
					continue;
				}
				if (auto holder = QuickKeyHolder(a_wanted, a_wanted.At(slot), slot)) {
					clashes.emplace_back(slot, *holder);
				}
			}
			if (clashes.empty()) {
				break;
			}
			for (auto [slot, holder] : clashes) {
				// Who has the key now names the holder; a slot that changed to the key is named only when none had it.
				const auto had = QuickKeyHolder(a_now, a_wanted.At(slot), slot);
				Refuse(refused, slot, a_wanted.At(slot), had ? had : std::optional{ holder });
			}
			for (auto [slot, holder] : clashes) {
				a_wanted.At(slot) = a_now.At(slot);
			}
		}
		return refused;
	}

	std::vector<QuickKeyRefusal> DropSharedQuickKeys(QuickKeySet& a_set)
	{
		std::vector<QuickKeyRefusal> dropped;
		for (std::size_t verb = 0; verb < kQuickVerbCount; ++verb) {
			const auto key = a_set.verbs[verb];
			if (key < 0) {
				continue;
			}
			const auto key2 = SidelessKey(key);
			std::optional<std::size_t> holder;
			if (a_set.modifier >= 0 && SidelessKey(a_set.modifier) == key2) {
				holder = kQuickModifierSlot;
			} else {
				for (std::size_t earlier = 0; earlier < verb; ++earlier) {
					if (a_set.verbs[earlier] >= 0 && SidelessKey(a_set.verbs[earlier]) == key2) {
						holder = earlier;
						break;
					}
				}
			}
			if (holder) {
				dropped.push_back({ verb, key, holder });
				a_set.verbs[verb] = kQuickKeyOff;
			}
		}
		return dropped;
	}
}
