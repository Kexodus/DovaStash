// Restock on leaving a home (DESIGN §8.7, dova/core/Departure.h): when the player has left a home, and whether a
// load door leads out of it.

#include <catch2/catch_test_macros.hpp>

#include <dova/core/Departure.h>

#include "TestHelpers.h"

using namespace dova::core;
using namespace dova::test;

namespace
{
	const FormRef kBreezehome = Sk(0x165A8);
	const FormRef kLakeview = FormRef{ "HearthFires.esm", 0x2FEC };  // a multi-cell home: its cells all map to it
	const FormRef kWhiterun = Sk(0x9732);                            // a cell that is a home of its own (no setup)

	CellVisit In(const FormRef& a_home, bool a_loaded = true) { return CellVisit{ a_home, a_loaded }; }
}

TEST_CASE("Departure: leaving a loaded home is a departure from it", "[departure]")
{
	DepartureWatch watch;
	CHECK_FALSE(watch.Moved(In(kBreezehome)).has_value());  // arriving is not leaving
	CHECK(watch.Visited());
	const auto left = watch.Moved(In(kWhiterun));
	REQUIRE(left.has_value());
	CHECK(*left == kBreezehome);
	CHECK(watch.Home() == kWhiterun);
}

TEST_CASE("Departure: the cell must have loaded first (an interior is attached a moment after the player enters it)", "[departure]")
{
	DepartureWatch watch;
	CHECK_FALSE(watch.Moved(In(kBreezehome, false)).has_value());
	CHECK_FALSE(watch.Visited());
	CHECK_FALSE(watch.Moved(In(kBreezehome, true)).has_value());  // the same cell, now loaded
	CHECK(watch.Visited());
	CHECK(watch.Moved(In(kWhiterun)) == kBreezehome);
}

TEST_CASE("Departure: passing through a home that never loaded is no visit", "[departure]")
{
	DepartureWatch watch;
	CHECK_FALSE(watch.Moved(In(kBreezehome, false)).has_value());  // a coc that goes on before the cell loads
	CHECK_FALSE(watch.Moved(In(kWhiterun)).has_value());
}

TEST_CASE("Departure: moving between the cells of one home is not leaving", "[departure]")
{
	DepartureWatch watch;
	CHECK_FALSE(watch.Moved(In(kLakeview)).has_value());         // the main hall
	CHECK_FALSE(watch.Moved(In(kLakeview, false)).has_value());  // the cellar, not attached yet
	CHECK_FALSE(watch.Moved(In(kLakeview)).has_value());         // the grounds outside
	CHECK(watch.Visited());
	CHECK(watch.Moved(In(kWhiterun)) == kLakeview);
}

TEST_CASE("Departure: a visit to an unloaded cell of the home still counts once any of its cells loaded", "[departure]")
{
	DepartureWatch watch;
	CHECK_FALSE(watch.Moved(In(kLakeview)).has_value());
	CHECK_FALSE(watch.Moved(In(kLakeview, false)).has_value());
	CHECK(watch.Moved(CellVisit{}) == kLakeview);  // into a temporary cell: no home, still a departure
	CHECK_FALSE(watch.Home().has_value());
	CHECK_FALSE(watch.Visited());
}

TEST_CASE("Departure: home to home leaves the first, and leaving the second is its own departure", "[departure]")
{
	DepartureWatch watch;
	(void)watch.Moved(In(kBreezehome));
	CHECK(watch.Moved(In(kLakeview)) == kBreezehome);
	CHECK(watch.Moved(In(kWhiterun)) == kLakeview);
	// Every cell is a home of its own to the watch: leaving Whiterun is reported too (the plugin then finds no setup
	// there and does nothing).
	CHECK(watch.Moved(In(kBreezehome, false)) == kWhiterun);
}

TEST_CASE("Departure: a departure is reported once", "[departure]")
{
	DepartureWatch watch;
	(void)watch.Moved(In(kBreezehome));
	CHECK(watch.Moved(In(kWhiterun)) == kBreezehome);
	CHECK_FALSE(watch.Moved(In(kWhiterun)).has_value());
}

TEST_CASE("Departure: a game load forgets the visit", "[departure]")
{
	DepartureWatch watch;
	(void)watch.Moved(In(kBreezehome));
	watch.Reset();
	CHECK_FALSE(watch.Home().has_value());
	CHECK_FALSE(watch.Visited());
	CHECK_FALSE(watch.Moved(In(kWhiterun)).has_value());  // the save loads elsewhere: nothing was left
}

TEST_CASE("Departure: where a load door leads", "[departure][door]")
{
	SECTION("into another cell of the home: stays")
	{
		CHECK(JudgeDoorExit({ .placed = true, .inHome = true, .interior = true }) == DoorExit::Stays);
		CHECK(JudgeDoorExit({ .placed = true, .inHome = true, .interior = false, .unplacedExterior = true }) == DoorExit::Stays);
	}
	SECTION("into an interior the home does not list: leaves")
	{
		CHECK(JudgeDoorExit({ .placed = true, .inHome = false, .interior = true }) == DoorExit::Leaves);
		CHECK(JudgeDoorExit({ .placed = true, .inHome = false, .interior = true, .unplacedExterior = true }) == DoorExit::Leaves);
	}
	SECTION("outdoors, the home has no exterior cell whose place is unknown: leaves")
	{
		CHECK(JudgeDoorExit({ .placed = true, .inHome = false, .interior = false }) == DoorExit::Leaves);
	}
	SECTION("outdoors, and an exterior cell of the home is not placed yet: cannot tell")
	{
		CHECK(JudgeDoorExit({ .placed = true, .inHome = false, .interior = false, .unplacedExterior = true }) == DoorExit::Unknown);
	}
	SECTION("the linked door is not placed anywhere: cannot tell")
	{
		CHECK(JudgeDoorExit({}) == DoorExit::Unknown);
		CHECK(JudgeDoorExit({ .placed = false, .inHome = true }) == DoorExit::Unknown);
	}
	CHECK(DoorExitName(DoorExit::Leaves) == "leaves the home");
}
