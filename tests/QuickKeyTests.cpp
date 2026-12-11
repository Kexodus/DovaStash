#include <catch2/catch_test_macros.hpp>

#include "dova/core/QuickKeys.h"

using namespace dova::core;

namespace
{
	// DirectInput codes: 1 is 2, 2 is 3 ... 5 is 6; K 37, F 33, Shift 42/54.
	enum : std::size_t
	{
		Deposit,
		SortAll,
		Restock,
		OpenMaster,
		Sell,
		Search
	};

	QuickKeySet Defaults()
	{
		QuickKeySet set;
		set.modifier = 37;
		set.verbs = { 2, 3, 4, 5, 6, 33 };
		return set;
	}
}

TEST_CASE("Quick keys: a key another verb has is refused, both keep theirs", "[quickkeys]")
{
	const auto now = Defaults();
	auto       wanted = now;
	wanted.verbs[SortAll] = 2;  // Sort all on 1, Deposit's
	const auto refused = MergeQuickKeys(now, wanted);
	CHECK(wanted == now);
	REQUIRE(refused.size() == 1);
	CHECK(refused[0].slot == SortAll);
	CHECK(refused[0].key == 2);
	CHECK(refused[0].holder == std::optional<std::size_t>{ Deposit });
}

TEST_CASE("Quick keys: the old page's steal (take the key, unbind the verb that had it) is refused whole", "[quickkeys]")
{
	const auto now = Defaults();
	auto       wanted = now;
	wanted.verbs[SortAll] = 2;
	wanted.verbs[Deposit] = kQuickKeyOff;
	const auto refused = MergeQuickKeys(now, wanted);
	CHECK(wanted == now);
	CHECK(refused.size() == 2);
}

TEST_CASE("Quick keys: a free key is taken", "[quickkeys]")
{
	const auto now = Defaults();
	auto       wanted = now;
	wanted.verbs[SortAll] = 7;  // 6
	CHECK(MergeQuickKeys(now, wanted).empty());
	CHECK(wanted.verbs[SortAll] == 7);
	CHECK(wanted.verbs[Deposit] == 2);
}

TEST_CASE("Quick keys: Off on one row unbinds that verb, and nothing else does", "[quickkeys]")
{
	const auto now = Defaults();
	auto       wanted = now;
	wanted.verbs[Sell] = kQuickKeyOff;
	CHECK(MergeQuickKeys(now, wanted).empty());
	CHECK(wanted.verbs[Sell] == kQuickKeyOff);

	auto both = now;
	both.verbs[Sell] = kQuickKeyOff;
	both.verbs[Restock] = 7;
	const auto refused = MergeQuickKeys(now, both);
	CHECK(both.verbs[Sell] == 6);  // a side effect of another change: kept
	CHECK(both.verbs[Restock] == 7);
	REQUIRE(refused.size() == 1);
	CHECK_FALSE(refused[0].holder.has_value());
}

TEST_CASE("Quick keys: a verb on the modifier's key is refused, either side of Shift", "[quickkeys]")
{
	auto now = Defaults();
	now.modifier = 42;  // Left Shift
	auto wanted = now;
	wanted.verbs[Deposit] = 54;  // Right Shift
	const auto refused = MergeQuickKeys(now, wanted);
	CHECK(wanted == now);
	REQUIRE(refused.size() == 1);
	CHECK(refused[0].holder == std::optional<std::size_t>{ kQuickModifierSlot });
}

TEST_CASE("Quick keys: a modifier on a verb's key is refused and the verb keeps it", "[quickkeys]")
{
	const auto now = Defaults();
	auto       wanted = now;
	wanted.modifier = 2;
	const auto refused = MergeQuickKeys(now, wanted);
	CHECK(wanted == now);
	REQUIRE(refused.size() == 1);
	CHECK(refused[0].slot == kQuickModifierSlot);
	CHECK(refused[0].holder == std::optional<std::size_t>{ Deposit });

	auto off = now;
	off.modifier = kQuickKeyOff;  // quick keys off unbinds no verb
	CHECK(MergeQuickKeys(now, off).empty());
	CHECK(off.verbs == now.verbs);
}

TEST_CASE("Quick keys: Put back takes the defaults whole, even over a shuffle", "[quickkeys]")
{
	auto now = Defaults();
	now.verbs[Deposit] = kQuickKeyOff;
	now.verbs[SortAll] = 2;  // Sort all on 1, Deposit off: what the user found
	now.verbs[Sell] = kQuickKeyOff;
	auto wanted = Defaults();
	CHECK(MergeQuickKeys(now, wanted).empty());
	CHECK(wanted == Defaults());

	auto swapped = Defaults();
	std::swap(swapped.verbs[Deposit], swapped.verbs[SortAll]);
	auto back = Defaults();
	CHECK(MergeQuickKeys(swapped, back).empty());
	CHECK(back == Defaults());
}

TEST_CASE("Quick keys: two changes to one key both go back", "[quickkeys]")
{
	const auto now = Defaults();
	auto       wanted = now;
	wanted.verbs[Deposit] = 7;
	wanted.verbs[SortAll] = 7;
	CHECK(MergeQuickKeys(now, wanted).size() == 2);
	CHECK(wanted == now);
}

TEST_CASE("Quick keys: a change that frees a key another change wanted unwinds", "[quickkeys]")
{
	// Deposit 1 -> 2 (Sort all's), Sort all 2 -> the modifier's: Sort all goes back, then Deposit shares with it.
	const auto now = Defaults();
	auto       wanted = now;
	wanted.verbs[Deposit] = 3;
	wanted.verbs[SortAll] = 37;
	const auto refused = MergeQuickKeys(now, wanted);
	CHECK(wanted == now);
	CHECK(refused.size() == 2);
}

TEST_CASE("Quick keys: no change, no refusal", "[quickkeys]")
{
	const auto now = Defaults();
	auto       wanted = now;
	CHECK(MergeQuickKeys(now, wanted).empty());
	CHECK(wanted == now);
}

TEST_CASE("Quick keys on load: a verb left off stays off; a shared key stays with the first", "[quickkeys]")
{
	auto set = Defaults();
	set.verbs[Deposit] = kQuickKeyOff;
	set.verbs[Sell] = kQuickKeyOff;
	CHECK(DropSharedQuickKeys(set).empty());
	CHECK(set.verbs[Deposit] == kQuickKeyOff);
	CHECK(set.verbs[Sell] == kQuickKeyOff);

	auto shared = Defaults();
	shared.verbs[Sell] = 2;     // Deposit's
	shared.verbs[Search] = 37;  // the modifier's
	const auto dropped = DropSharedQuickKeys(shared);
	REQUIRE(dropped.size() == 2);
	CHECK(dropped[0].slot == Sell);
	CHECK(dropped[0].holder == std::optional<std::size_t>{ Deposit });
	CHECK(dropped[1].slot == Search);
	CHECK(dropped[1].holder == std::optional<std::size_t>{ kQuickModifierSlot });
	CHECK(shared.verbs[Deposit] == 2);
	CHECK(shared.verbs[Sell] == kQuickKeyOff);
	CHECK(shared.verbs[Search] == kQuickKeyOff);
}

TEST_CASE("Quick keys: Shift, Ctrl and Alt are one key per side pair", "[quickkeys]")
{
	CHECK(SidelessKey(54) == 42);
	CHECK(SidelessKey(157) == 29);
	CHECK(SidelessKey(184) == 56);
	CHECK(SidelessKey(2) == 2);
	auto set = Defaults();
	set.modifier = 29;
	CHECK(QuickKeyHolder(set, 157) == std::optional<std::size_t>{ kQuickModifierSlot });
	CHECK(QuickKeyHolder(set, 2, Deposit) == std::nullopt);
	CHECK(QuickKeyHolder(set, kQuickKeyOff) == std::nullopt);
}
