// Saved outfits (DESIGN §8.4 *Saved outfits*, core/Outfit.h): Outfits.json parse, write and round trip, a mannequin's
// entry linked to a saved outfit, and templates that carry outfits and bring them into the player's list.

#include <catch2/catch_test_macros.hpp>

#include <nlohmann/json.hpp>

#include "dova/core/Outfit.h"
#include "dova/core/Template.h"
#include "dova/core/TemplateDisplays.h"

using namespace dova::core;

namespace
{
	FormRef Ref(std::string_view a_text)
	{
		return *FormRef::Parse(a_text);
	}

	constexpr std::string_view kFile = R"({
		"$schema": "dovastash-outfits-1",
		"outfits": [
			{ "id": "dawnguard-heavy", "name": "Dawnguard heavy", "pieces": ["Dawnguard.esm|0x0000F3F7", "Dawnguard.esm|0x0000F3F8"] },
			{ "id": "ebony", "name": "Ebony", "pieces": ["Skyrim.esm|0x00013961", "Gone.esp|0x00000D62", "not a ref"], "colour": "black" },
			{ "id": "Bad Id", "name": "Broken", "pieces": [] },
			{ "id": "ebony", "name": "Ebony again", "pieces": ["Skyrim.esm|0x00013961"] }
		]
	})";

	Layout MannequinLayout()
	{
		Layout l;
		l.name = "Breezehome";
		l.version = "1.0.0";
		l.cell = Ref("Skyrim.esm|0x000165A7");
		DisplayBinding d;
		d.ref = Ref("Skyrim.esm|0x000EEEEF");
		d.kind = DisplayKind::Mannequin;
		l.displays.push_back(d);
		return l;
	}
}

TEST_CASE("Outfits.json: parse keeps what it cannot read", "[outfit]")
{
	Diagnostics diags;
	const auto  list = ParseOutfitsText(kFile, "Outfits.json", diags);
	REQUIRE(list);
	REQUIRE(list->outfits.size() == 2);
	CHECK(list->outfits[0].id == "dawnguard-heavy");
	CHECK(list->outfits[0].name == "Dawnguard heavy");
	CHECK(list->outfits[0].pieces.size() == 2);
	// A piece from a plugin that is not loaded is a valid reference (soft, skipped by the game side); text that is no
	// reference at all is kept verbatim.
	CHECK(list->outfits[1].pieces.size() == 2);
	CHECK(list->outfits[1].unparsedPieces == std::vector<std::string>{ "not a ref" });
	CHECK(list->outfits[1].extra.contains("colour"));
	// A bad id and a second "ebony" are kept verbatim, never dropped.
	CHECK(list->unparsed.size() == 2);
	CHECK(diags.HasErrors());
}

TEST_CASE("Outfits.json: unusable documents", "[outfit]")
{
	Diagnostics diags;
	CHECK_FALSE(ParseOutfitsText("{", "Outfits.json", diags));
	CHECK_FALSE(ParseOutfitsText(R"({"$schema": "dovastash-layout-1", "outfits": []})", "Outfits.json", diags));
	CHECK_FALSE(ParseOutfitsText(R"({"outfits": {}})", "Outfits.json", diags));
	Diagnostics fine;
	const auto  empty = ParseOutfitsText(R"({"$schema": "dovastash-outfits-1"})", "Outfits.json", fine);
	REQUIRE(empty);
	CHECK(empty->outfits.empty());
	CHECK_FALSE(fine.HasErrors());
}

TEST_CASE("Outfits.json: serialise and round trip", "[outfit]")
{
	Diagnostics diags;
	const auto  list = ParseOutfitsText(kFile, "Outfits.json", diags);
	REQUIRE(list);
	const auto text = SerializeOutfits(*list);
	CHECK(text.starts_with("{\n\t\"$schema\": \"dovastash-outfits-1\""));
	CHECK(text.ends_with("\n"));
	Diagnostics again;
	const auto  back = ParseOutfitsText(text, "Outfits.json", again);
	REQUIRE(back);
	CHECK(SerializeOutfits(*back) == text);
	CHECK(back->outfits.size() == 2);
	CHECK(back->unparsed.size() == 2);
	CHECK(back->outfits[1].unparsedPieces == std::vector<std::string>{ "not a ref" });
	const auto doc = nlohmann::json::parse(text);
	CHECK(doc["outfits"][0]["pieces"][0] == "Dawnguard.esm|0x0000F3F7");
}

TEST_CASE("Outfit ids and names", "[outfit]")
{
	OutfitList list;
	list.outfits.push_back(Outfit{ "dawnguard-heavy", "Dawnguard heavy", { Ref("Dawnguard.esm|0x0000F3F7") } });
	const auto taken = [&](std::string_view a_id) { return FindOutfit(list, a_id) != nullptr; };
	CHECK(NewOutfitId("Dawnguard heavy", taken) == "dawnguard-heavy-2");
	CHECK(NewOutfitId("  Nightingale!  ", taken) == "nightingale");
	CHECK(NewOutfitId("", taken) == "outfit");
	CHECK(IsValidOutfitId("dawnguard-heavy"));
	CHECK_FALSE(IsValidOutfitId("Dawnguard"));
	CHECK_FALSE(IsValidOutfitId("-x"));

	CHECK(OutfitNameProblem(list, "  ") == "Name the outfit first");
	CHECK(OutfitNameProblem(list, "dawnguard HEAVY") == "An outfit named Dawnguard heavy already exists");
	CHECK_FALSE(OutfitNameProblem(list, "Dawnguard Heavy", "dawnguard-heavy"));  // renaming itself
	CHECK_FALSE(OutfitNameProblem(list, "Nightingale"));
}

TEST_CASE("A mannequin wears a saved outfit", "[outfit]")
{
	OutfitList list;
	list.outfits.push_back(Outfit{ "dawnguard-heavy", "Dawnguard heavy", { Ref("Dawnguard.esm|0x0000F3F7"), Ref("Dawnguard.esm|0x0000F3F8") } });
	DisplayBinding d;
	d.ref = Ref("Skyrim.esm|0x000EEEEF");
	d.set = Ref("Skyrim.esm|0x00013961");
	d.categories = { "armor.heavy" };
	d.learned = std::vector{ Ref("Skyrim.esm|0x00013961") };
	d.putBack = true;
	WearOutfit(d, list.outfits[0]);
	CHECK(HasOwnOutfit(d));
	CHECK_FALSE(d.IsLearned());
	CHECK_FALSE(d.putBack);
	CHECK_FALSE(d.set);
	CHECK(d.categories.empty());
	CHECK(d.outfit == "dawnguard-heavy");
	CHECK(WornOutfit(d, list) == &list.outfits[0]);
	CHECK(OutfitWithPieces(list, std::vector{ Ref("Dawnguard.esm|0x0000F3F8"), Ref("Dawnguard.esm|0x0000F3F7") }) == &list.outfits[0]);
	// Pieces kept as the player changed them: no longer that saved outfit, whatever the link says.
	d.items.pop_back();
	CHECK(WornOutfit(d, list) == nullptr);

	// The entry's "outfit" round-trips in a layout, after "only".
	Layout layout = MannequinLayout();
	layout.displays[0] = d;
	layout.displays[0].items = list.outfits[0].pieces;
	const auto  text = SerializeLayout(layout);
	CHECK(text.find("\"only\": true, \"outfit\": \"dawnguard-heavy\"") != std::string::npos);
	Diagnostics diags;
	const auto  back = ParseLayoutText(text, "layout", diags);
	REQUIRE(back);
	CHECK(back->displays[0].outfit == "dawnguard-heavy");
	CHECK(SerializeLayout(*back) == text);
}

TEST_CASE("Templates carry the saved outfits their mannequins wear", "[outfit][template]")
{
	OutfitList list;
	list.outfits.push_back(Outfit{ "dawnguard-heavy", "Dawnguard heavy", { Ref("Dawnguard.esm|0x0000F3F7"), Ref("Dawnguard.esm|0x0000F3F8") } });
	list.outfits.push_back(Outfit{ "unused", "Unused", { Ref("Skyrim.esm|0x00013961") } });
	Layout layout = MannequinLayout();
	WearOutfit(layout.displays[0], list.outfits[0]);

	auto tpl = ExportAsTemplate(layout, {});
	CHECK(CarryOutfits(tpl, list) == 1);
	const auto text = SerializeLayout(tpl);
	CHECK(text.find("\"outfits\"") != std::string::npos);
	CHECK(text.find("Unused") == std::string::npos);

	Diagnostics diags;
	const auto  parsed = ParseLayoutText(text, "Templates/User/Breezehome.json", diags);
	REQUIRE(parsed);
	CHECK_FALSE(diags.HasErrors());
	const auto carried = CarriedOutfits(*parsed, "Templates/User/Breezehome.json", diags);
	REQUIRE(carried.outfits.size() == 1);
	CHECK(carried.outfits[0].pieces == list.outfits[0].pieces);

	// Applying the template: the mannequin wears the outfit, the setup itself keeps no "outfits" block.
	const TemplateCandidate candidate{ "Templates/User/Breezehome.json", *parsed };
	const auto              applied = ApplyTemplate(candidate);
	REQUIRE(applied.displays.size() == 1);
	CHECK(applied.displays[0].outfit == "dawnguard-heavy");
	CHECK(applied.displays[0].only);
	CHECK(applied.displays[0].items == list.outfits[0].pieces);
	CHECK(applied.outfits.empty());

	// Over a setup whose mannequin the template leaves unset, the player's own outfit and its link stay.
	Layout mine = MannequinLayout();
	WearOutfit(mine.displays[0], list.outfits[1]);
	Layout bare = MannequinLayout();
	const auto merged = ApplyTemplate(TemplateCandidate{ "Templates/User/Bare.json", bare }, &mine);
	CHECK(merged.displays[0].outfit == "unused");
	CHECK(merged.displays[0].items == list.outfits[1].pieces);
}

TEST_CASE("Importing a template's outfits never changes the player's", "[outfit][template]")
{
	OutfitList mine;
	mine.outfits.push_back(Outfit{ "dawnguard-heavy", "Dawnguard heavy", { Ref("Dawnguard.esm|0x0000F3F7") } });
	mine.outfits.push_back(Outfit{ "steel", "My steel", { Ref("Skyrim.esm|0x00012E49") } });

	OutfitList carried;
	carried.outfits.push_back(Outfit{ "dawnguard-heavy", "Dawnguard heavy", { Ref("Dawnguard.esm|0x0000F3F7") } });  // the same
	carried.outfits.push_back(Outfit{ "steel-plate", "Steel", { Ref("Skyrim.esm|0x00012E49") } });                       // saved as "steel"
	carried.outfits.push_back(Outfit{ "ebony", "Dawnguard heavy", { Ref("Skyrim.esm|0x00013961") } });                   // name taken
	carried.outfits.push_back(Outfit{ "dawnguard-heavy-2", "Nightingale", { Ref("Skyrim.esm|0x000FCC0F") } });            // new

	const auto before = mine.outfits;
	const auto result = ImportOutfits(mine, carried);
	CHECK(result.added == 2);
	REQUIRE(mine.outfits.size() == 4);
	CHECK(mine.outfits[0].name == before[0].name);
	CHECK(mine.outfits[1].name == "My steel");
	CHECK(mine.outfits[2].id == "ebony");
	CHECK(mine.outfits[2].name == "Dawnguard heavy (2)");
	CHECK(mine.outfits[3].id == "dawnguard-heavy-2");
	CHECK(result.relinked == std::map<std::string, std::string>{ { "steel-plate", "steel" } });

	// A carried id the player uses for other pieces comes in under a new id, and the template follows it.
	OutfitList other;
	other.outfits.push_back(Outfit{ "ebony", "Ebony", { Ref("Skyrim.esm|0x00013961") } });
	OutfitList clash;
	clash.outfits.push_back(Outfit{ "ebony", "Ebony plate", { Ref("Skyrim.esm|0x00013962") } });
	const auto again = ImportOutfits(other, clash);
	CHECK(again.added == 1);
	REQUIRE(other.outfits.size() == 2);
	CHECK(other.outfits[1].id == "ebony-plate");
	Layout tpl = MannequinLayout();
	WearOutfit(tpl.displays[0], clash.outfits[0]);
	RelinkOutfits(tpl, again.relinked);
	CHECK(tpl.displays[0].outfit == "ebony-plate");
	CHECK(WornOutfit(tpl.displays[0], other) == &other.outfits[1]);
}

TEST_CASE("Template lint: an outfit without its items", "[outfit][template]")
{
	Layout tpl = MannequinLayout();
	tpl.displays[0].outfit = "dawnguard-heavy";
	Diagnostics diags;
	ValidateDisplays(tpl, "Templates/x.json", diags);
	CHECK_FALSE(diags.Empty());
	CHECK_FALSE(diags.HasErrors());
}
