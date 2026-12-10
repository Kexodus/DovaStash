// Doors marked to restock (DESIGN §8.7 "Marked doors", dova/core/Doors.h): the layout's "doors", and what taking a
// door does: its mark first, then the automatic rule (Restock on leaving).

#include <catch2/catch_test_macros.hpp>

#include <dova/core/Doors.h>
#include <dova/core/Layout.h>
#include <dova/core/Template.h>

#include "TestHelpers.h"

using namespace dova::core;
using namespace dova::test;

namespace
{
	const FormRef kFront = Sk(0x1A6F5);   // Breezehome's front door (illustrative)
	const FormRef kCellar = Sk(0x1A6F6);  // a plain door inside the home

	Layout Parse(std::string_view a_text, Diagnostics& a_diags)
	{
		auto layout = ParseLayoutText(a_text, "test.json", a_diags);
		REQUIRE(layout);
		return *layout;
	}

	std::string Doors(const Layout& a_layout)
	{
		const auto out = LayoutToJson(a_layout);
		return out.contains("doors") ? out["doors"].dump() : "";
	}
}

TEST_CASE("Doors: marks read and write back, in the layout's key order", "[doors]")
{
	Diagnostics diags;
	const auto  layout = Parse(R"({"$schema": "dovastash-layout-1", "cell": "Skyrim.esm|0x000165A7", "containers": [],
		"doors": [{"ref": "Skyrim.esm|0x0001A6F5", "label": "Whiterun", "restock": true},
		          {"restock": false, "ref": "Skyrim.esm|0x0001A6F6", "note": "the cellar"}],
		"fillDisplays": "All", "keep": {"quotas": []}})",
		diags);
	CHECK(diags.Empty());
	REQUIRE(layout.doors.size() == 2);
	CHECK(layout.DoorRestockOf(kFront) == DoorRestock::Always);
	CHECK(layout.DoorRestockOf(kCellar) == DoorRestock::Never);
	CHECK(layout.DoorRestockOf(Sk(0x1234)) == DoorRestock::Auto);
	CHECK(layout.doors[0].label == "Whiterun");
	CHECK(Doors(layout) == R"([{"ref":"Skyrim.esm|0x0001A6F5","label":"Whiterun","restock":true},{"ref":"Skyrim.esm|0x0001A6F6","restock":false,"note":"the cellar"}])");

	// After fillDisplays, before keep.
	const auto text = SerializeLayout(layout);
	const auto fill = text.find("\"fillDisplays\"");
	const auto doors = text.find("\"doors\"");
	const auto keep = text.find("\"keep\"");
	CHECK(fill < doors);
	CHECK(doors < keep);

	Diagnostics again;
	const auto  round = Parse(text, again);
	CHECK(again.Empty());
	CHECK(SerializeLayout(round) == text);
}

TEST_CASE("Doors: no entry, no key; an empty list is not written", "[doors]")
{
	Diagnostics diags;
	auto        layout = Parse(R"({"$schema": "dovastash-layout-1", "cell": "Skyrim.esm|0x000165A7", "containers": [], "doors": []})", diags);
	CHECK(diags.Empty());
	CHECK(layout.doors.empty());
	CHECK(Doors(layout).empty());
}

TEST_CASE("Doors: nothing is lost (bad refs, wrong types, duplicates, unknown keys)", "[doors]")
{
	Diagnostics diags;
	const auto  layout = Parse(R"({"$schema": "dovastash-layout-1", "cell": "Skyrim.esm|0x000165A7", "containers": [],
		"doors": [{"ref": "Skyrim.esm|0x0001A6F5", "restock": "yes", "lock": 3},
		          {"ref": "NotAPlugin|0x12"},
		          "Skyrim.esm|0x0001A6F7",
		          {"ref": "Skyrim.esm|0x0001A6F5", "restock": false}]})",
		diags);
	CHECK(diags.ErrorCount() == 2);  // the bad ref and the bare string
	CHECK(diags.WarningCount() == 3);  // restock "yes", the unknown key, the duplicate
	REQUIRE(layout.doors.size() == 1);
	CHECK(layout.doors[0].restock == DoorRestock::Auto);  // "yes" is not a mark: the automatic rule decides
	CHECK(layout.unparsedDoors.size() == 3);
	CHECK(Doors(layout) == R"([{"ref":"Skyrim.esm|0x0001A6F5","lock":3,"restock":"yes"},{"ref":"NotAPlugin|0x12"},"Skyrim.esm|0x0001A6F7",{"ref":"Skyrim.esm|0x0001A6F5","restock":false}])");

	SECTION("not a list: the whole value is kept")
	{
		Diagnostics bad;
		const auto  kept = Parse(R"({"$schema": "dovastash-layout-1", "cell": "Skyrim.esm|0x000165A7", "containers": [], "doors": 5})", bad);
		CHECK(bad.HasErrors());
		CHECK(kept.doors.empty());
		CHECK(LayoutToJson(kept)["doors"] == 5);
	}
	SECTION("one entry where a list was expected")
	{
		Diagnostics one;
		const auto  single = Parse(R"({"$schema": "dovastash-layout-1", "cell": "Skyrim.esm|0x000165A7", "containers": [], "doors": {"ref": "Skyrim.esm|0x0001A6F5", "restock": true}})", one);
		CHECK(one.Empty());
		CHECK(single.DoorRestockOf(kFront) == DoorRestock::Always);
	}
	SECTION("a near miss is named")
	{
		Diagnostics typo;
		(void)Parse(R"({"$schema": "dovastash-layout-1", "cell": "Skyrim.esm|0x000165A7", "containers": [], "door": []})", typo);
		REQUIRE(typo.WarningCount() == 1);
		CHECK(typo.Items().front().message.find("did you mean \"doors\"") != std::string::npos);
	}
}

TEST_CASE("Doors: marking, changing and taking a mark off", "[doors]")
{
	std::vector<DoorMark> doors;
	CHECK_FALSE(SetDoorMark(doors, kFront, DoorRestock::Auto, "Whiterun"));  // nothing to take off
	CHECK(doors.empty());

	CHECK(SetDoorMark(doors, kFront, DoorRestock::Always, "Whiterun"));
	REQUIRE(doors.size() == 1);
	CHECK(doors[0].label == "Whiterun");
	CHECK_FALSE(SetDoorMark(doors, kFront, DoorRestock::Always, "Whiterun"));  // no change
	CHECK(SetDoorMark(doors, kFront, DoorRestock::Never, ""));
	CHECK(doors[0].restock == DoorRestock::Never);
	CHECK(doors[0].label == "Whiterun");  // an empty label keeps the one there

	CHECK(SetDoorMark(doors, kFront, DoorRestock::Auto, ""));
	CHECK(doors.empty());  // back to automatic: the entry goes

	SECTION("an entry with a note or unknown keys stays, unmarked")
	{
		DoorMark noted{ kCellar };
		noted.restock = DoorRestock::Always;
		noted.note = "the cellar";
		noted.extra["restock"] = "yes";
		doors.push_back(noted);
		CHECK(SetDoorMark(doors, kCellar, DoorRestock::Auto, ""));
		REQUIRE(doors.size() == 1);
		CHECK(doors[0].restock == DoorRestock::Auto);
		CHECK_FALSE(doors[0].extra.contains("restock"));  // the choice replaced the unreadable value
		CHECK(DoorMarksToJson(doors, nlohmann::json::array()).dump() == R"([{"ref":"Skyrim.esm|0x0001A6F6","note":"the cellar"}])");
	}
}

TEST_CASE("Doors: mark names", "[doors]")
{
	for (const auto mark : { DoorRestock::Auto, DoorRestock::Always, DoorRestock::Never }) {
		CHECK(ParseDoorRestock(DoorRestockName(mark)) == mark);
	}
	CHECK(ParseDoorRestock("ALWAYS") == DoorRestock::Always);
	CHECK_FALSE(ParseDoorRestock("sometimes").has_value());
}

TEST_CASE("Doors: a template applied over a setup keeps the player's marks", "[doors][template]")
{
	TemplateCandidate tpl;
	tpl.source = "Templates/Vanilla/Breezehome.json";
	tpl.layout.name = "Breezehome";
	tpl.layout.version = "1.0.0";
	tpl.layout.cell = Sk(0x165A7);
	tpl.layout.master = Sk(0xAAAAA);
	tpl.layout.doors = { DoorMark{ kFront, "Whiterun", DoorRestock::Always }, DoorMark{ kCellar, "Cellar", DoorRestock::Always } };

	const auto fresh = ApplyTemplate(tpl);
	CHECK(fresh.doors.size() == 2);  // a template may carry marks

	Layout mine = fresh;
	mine.doors = { DoorMark{ kCellar, "Cellar", DoorRestock::Never }, DoorMark{ Sk(0x1A6F8), "Upstairs", DoorRestock::Always } };
	mine.unparsedDoors = nlohmann::json::array({ "broken" });
	const auto merged = ApplyTemplate(tpl, &mine);
	REQUIRE(merged.doors.size() == 3);
	CHECK(merged.DoorRestockOf(kFront) == DoorRestock::Always);       // the template's
	CHECK(merged.DoorRestockOf(kCellar) == DoorRestock::Never);       // the player's mark wins
	CHECK(merged.DoorRestockOf(Sk(0x1A6F8)) == DoorRestock::Always);  // the player's own
	CHECK(merged.unparsedDoors == nlohmann::json::array({ "broken" }));

	// Like keep rules, marks always come along when a template is applied: they are not changes a switch would replace.
	CHECK_FALSE(HasOwnChanges(fresh, &tpl));
	CHECK_FALSE(HasOwnChanges(merged, &tpl));
}

TEST_CASE("Doors: what taking a door does", "[doors][departure]")
{
	SECTION("the automatic rule, unmarked: as Restock on leaving decides")
	{
		CHECK(DecideDoorRestock({ .loadDoor = true, .exit = DoorExit::Leaves }).restock);
		CHECK_FALSE(DecideDoorRestock({ .loadDoor = true, .exit = DoorExit::Unknown }).restock);  // the grounds before they loaded
		CHECK_FALSE(DecideDoorRestock({ .loadDoor = true, .exit = DoorExit::Stays }).restock);    // into the cellar
		CHECK_FALSE(DecideDoorRestock({ .loadDoor = true, .restockOnLeave = false, .exit = DoorExit::Leaves }).restock);
		CHECK_FALSE(DecideDoorRestock({ .loadDoor = true, .visited = false, .exit = DoorExit::Leaves }).restock);
		CHECK_FALSE(DecideDoorRestock({ .loadDoor = false }).restock);  // a plain door
		CHECK(DecideDoorRestock({ .loadDoor = true, .exit = DoorExit::Unknown }).why == "may stay in the home");
	}
	SECTION("Always: whatever the door leads to, and whatever the setting")
	{
		for (const auto exit : { DoorExit::Leaves, DoorExit::Stays, DoorExit::Unknown }) {
			for (const bool load : { true, false }) {
				for (const bool setting : { true, false }) {
					const auto d = DecideDoorRestock({ .mark = DoorRestock::Always, .loadDoor = load, .restockOnLeave = setting, .visited = setting, .exit = exit });
					CHECK(d.restock);
					CHECK(d.why == "is marked Restock when used");
				}
			}
		}
	}
	SECTION("Never: not even a door out")
	{
		const auto d = DecideDoorRestock({ .mark = DoorRestock::Never, .loadDoor = true, .exit = DoorExit::Leaves });
		CHECK_FALSE(d.restock);
		CHECK(d.why == "is marked Never");
	}
	SECTION("a locked door: the player is not going through")
	{
		CHECK_FALSE(DecideDoorRestock({ .mark = DoorRestock::Always, .loadDoor = true, .locked = true }).restock);
		CHECK_FALSE(DecideDoorRestock({ .loadDoor = true, .locked = true, .exit = DoorExit::Leaves }).restock);
	}
	SECTION("after the move: only an unmarked door leaves the rest to the cell change")
	{
		CHECK(RestockAfterDoor(DoorRestock::Auto));
		CHECK_FALSE(RestockAfterDoor(DoorRestock::Always));  // restocked at the door, everything in reach
		CHECK_FALSE(RestockAfterDoor(DoorRestock::Never));
	}
}
