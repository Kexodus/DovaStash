#pragma once

// Small helpers shared by the workspace's panels (App, Plan, Drawer, Inspector...): what layer a reference is
// on, its plan colour, its display name.

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <imgui.h>

#include "dova/core/Layout.h"
#include "esp/LoadOrder.h"
#include "home/Cell.h"
#include "ui/Widgets.h"

namespace dova::editor::ui::detail
{
	// The Layers popover's groups, one rule for the plan and the 3D view (home::LayerOf).
	using Layer = home::RefLayer;
	using home::LayerOf;

	// What heights are measured from (the tables' Height (m), the Draft panel's "· 1.3 m"), per cell. The heights
	// part into floors where two in a row are more than 600 units (8.5 m) apart, and the floors into stacks where two
	// are more than 3000 units (43 m) apart; the home is the stack holding the most, the rest were parked out of it (an
	// overhaul's vanilla cupboard far below the rooms). The base is the bottom of the home's lowest floor of two or
	// more (one container alone is a mod's leftover more often than a floor), else of its lowest. So a tall home (a
	// tower, a tree: Aldamar is 34 m high, 31 m of stair between its smithy and its rooms) reads 0.0 at its lowest
	// floor and up from there. A ref is out of the
	// home (OutsideAt) when it is more than 2000 units, in 3D, from every other container and display there from the
	// start (a parked one stands alone, any room of a home has neighbours), or more than 3000 units above or below the
	// home's stack (a mod's parked group far below has neighbours, but no floor of the home). An upgrade's parked sacks,
	// initially disabled side by side, are not one another's neighbours: they stay out. A container an activator opens
	// (a front: Aldamar's Ingots chest is kept 18 m under the smithy it is used from) stands where its front stands.
	inline constexpr float kUnitsPerMetre = 70.0f;  // Skyrim: about 70 units to the metre (one in 1.43 cm)
	struct Floor
	{
		static constexpr float kOutOfHome = 2000.0f;  // farther than this from every other one: out of the home
		static constexpr float kFloorGap = 600.0f;    // a gap in height over this starts another floor
		static constexpr float kStackGap = 3000.0f;   // a gap in height over this parts the home from a parked group
		float                  base{ 0.0f };
		float                  lo{ 1e9f }, hi{ -1e9f };  // the home's stack: its lowest and highest heights (none: lo > hi)
		int                    floors{ 0 };              // the floors in the home's stack (a tower, a tree: two or more)
		std::vector<std::array<float, 3>> points;  // the cell's containers and displays there from the start (OutsideAt's neighbours)
		esp::FormKeyMap<std::array<float, 3>> fronts;  // a container opened by an activator: where that front stands
		// Where a reference is seen: its front's place for a container behind one, else its own.
		[[nodiscard]] const std::array<float, 3>& SeenAt(const home::PlacedRef& a_ref) const
		{
			const auto it = fronts.find(a_ref.key);
			return it != fronts.end() ? it->second : a_ref.position;
		}
		[[nodiscard]] bool     OutsideAt(const std::array<float, 3>& a_pos) const
		{
			if (lo <= hi && (a_pos[2] < lo - kStackGap || a_pos[2] > hi + kStackGap)) {
				return true;  // another stack: parked above or below the home
			}
			if (points.size() < 2) {
				return false;  // nothing to stand apart from
			}
			return std::ranges::none_of(points, [&](const std::array<float, 3>& p) {
				const float dx = p[0] - a_pos[0], dy = p[1] - a_pos[1], dz = p[2] - a_pos[2];
				const float d2 = dx * dx + dy * dy + dz * dz;
				return d2 > 0.25f && d2 <= kOutOfHome * kOutOfHome;  // another one (not itself) within reach
			});
		}
		[[nodiscard]] float    Metres(float a_z) const { return (a_z - base) / kUnitsPerMetre; }
	};
	inline Floor FloorOf(std::vector<float> a_z)
	{
		if (a_z.empty()) {
			return {};
		}
		std::ranges::sort(a_z);
		// The floors: [first, last] index ranges of heights no more than kFloorGap apart.
		std::vector<std::pair<std::size_t, std::size_t>> floors;
		for (std::size_t i = 0; i < a_z.size(); ++i) {
			if (floors.empty() || a_z[i] - a_z[floors.back().second] > Floor::kFloorGap) {
				floors.emplace_back(i, i);
			} else {
				floors.back().second = i;
			}
		}
		// The stacks: [first, last] floor ranges no more than kStackGap apart; the home is the one with the most heights.
		std::size_t homeFirst = 0, homeLast = 0, most = 0;
		for (std::size_t k = 0; k < floors.size();) {
			std::size_t last = k;
			while (last + 1 < floors.size() && a_z[floors[last + 1].first] - a_z[floors[last].second] <= Floor::kStackGap) {
				++last;
			}
			const std::size_t count = floors[last].second - floors[k].first + 1;
			if (count > most) {
				most = count;
				homeFirst = k;
				homeLast = last;
			}
			k = last + 1;
		}
		Floor f;
		f.lo = a_z[floors[homeFirst].first];
		f.hi = a_z[floors[homeLast].second];
		f.base = f.lo;
		f.floors = static_cast<int>(homeLast - homeFirst + 1);
		for (std::size_t k = homeFirst; k <= homeLast; ++k) {
			if (floors[k].second > floors[k].first) {  // a floor of two or more
				f.base = a_z[floors[k].first];
				break;
			}
		}
		return f;
	}
	// A cell's floor from its containers and displays there from the start (a rack on the lowest floor makes it a
	// floor with the chest beside it), the initially disabled ones only when there is nothing else.
	inline Floor FloorOf(const home::CellInfo& a_info)
	{
		std::vector<float>                    z, all;
		std::vector<std::array<float, 3>>     points;
		esp::FormKeyMap<std::array<float, 3>> fronts;
		for (const auto& r : a_info.refs) {
			if (r.opens && r.opens->Valid()) {
				fronts[*r.opens] = r.position;
			}
		}
		for (const auto& r : a_info.refs) {
			if (!r.IsContainer() && !r.display) {
				continue;
			}
			const auto it = fronts.find(r.key);
			const auto& at = it != fronts.end() ? it->second : r.position;
			all.push_back(at[2]);
			if (!r.initiallyDisabled) {  // a parked group of initially disabled ones stays out
				z.push_back(at[2]);
				points.push_back(at);
			}
		}
		auto f = FloorOf(z.empty() ? std::move(all) : std::move(z));
		f.points = std::move(points);
		f.fronts = std::move(fronts);
		return f;
	}

	// The 3D view's roof cut for an interior (render::RoofGrid; Layers > Roof turns it off): RoofTop is the highest
	// container there from the start + 120 (initially disabled ones may be stored above the rooms; with none enabled,
	// any), 1e9 for none; RoofFloor gives where things stand per area: containers, furniture and doors there from the
	// start, none far out of the home. Each area is cut kRoofAboveFloor over its own floor, so a cave below the
	// built rooms opens from above too. One rule for the window and --render-cell --roof-cut.
	inline constexpr float kRoofAboveFloor = 2.0f * kUnitsPerMetre;
	inline float RoofTop(const home::CellInfo& a_info)
	{
		float top = -1e9f, topAny = -1e9f;
		for (const auto& r : a_info.refs) {
			if (r.IsContainer() && !r.display) {
				topAny = (std::max)(topAny, r.position[2]);
				if (!r.initiallyDisabled) {
					top = (std::max)(top, r.position[2]);
				}
			}
		}
		if (top <= -1e9f) {
			top = topAny;
		}
		// A home of stacked floors (Aldamar's tree, a tower): its floors share the cut's squares, so each would be cut 2 m
		// over the ground floor and the rooms above would show as boxes in the dark. No cut: Height cut shows one floor.
		if (FloorOf(a_info).floors >= 2) {
			return 1e9f;
		}
		return a_info.interior && top > -1e9f ? top + 120.0f : 1e9f;
	}
	inline std::vector<std::array<float, 3>> RoofFloor(const home::CellInfo& a_info)
	{
		const auto                        floor = FloorOf(a_info);
		std::vector<std::array<float, 3>> out;
		for (const auto& r : a_info.refs) {
			if (r.initiallyDisabled || floor.OutsideAt(r.position)) {
				continue;
			}
			if ((r.IsContainer() && !r.display) || r.baseType == esp::MakeSig("FURN") || LayerOf(r) == Layer::Door) {
				out.push_back(r.position);
			}
		}
		return out;
	}

	// No instance given or found: what the start card and Setup say (not an error; the console's has the flags).
	inline constexpr const char* kPickSetup = "Pick your MO2 instance (the folder with ModOrganizer.ini) or your Skyrim Data folder, or start the editor from MO2.";

	// The same words, ignoring case and spaces ("Book Shelf" and "Bookshelf"): a second line that would only repeat the first goes.
	inline bool SameWords(std::string_view a_lhs, std::string_view a_rhs)
	{
		auto squash = [](std::string_view a_text) {
			std::string out;
			for (const char c : a_text) {
				if (c != ' ') {
					out += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
				}
			}
			return out;
		};
		return squash(a_lhs) == squash(a_rhs);
	}

	// One name for a container or display everywhere (the Draft panel, Where items go, the tables, the inspector):
	// the template's label (a landmark: "Barrel (by the grindstone)") first, else the game's name.
	inline std::string EditorIdWords(std::string_view a_id);  // below, with RefTitle

	inline std::string RefLabel(const core::Layout& a_layout, const core::FormRef& a_ref, std::string a_gameName)
	{
		if (const auto* b = a_layout.FindContainer(a_ref); b && !b->label.empty()) {
			// A draft's label is the base EditorID when the game gives no name ("BYOHApiary_DynDOL..."): shown in words.
			const bool editorId = b->label.find(' ') == std::string::npos && (b->label.starts_with("BYOH") || b->label.find('_') != std::string::npos);
			return editorId ? EditorIdWords(b->label) : b->label;
		}
		if (const auto* d = a_layout.FindDisplay(a_ref); d && !d->label.empty()) {
			return d->label;
		}
		return a_gameName;
	}

	// A screenshot run that asked for a home (--home, --cell, --mod, --drafts, --select) cannot open one without a
	// workspace (no MO2 instance or Data folder found, or the one given did not open): the error it prints, then it saves
	// the image and exits 1. None when nothing was asked or the workspace opened.
	inline std::optional<std::string> NoHomeOpenError(bool a_askedHome, bool a_workspace, std::string_view a_wsError)
	{
		if (!a_askedHome || a_workspace) {
			return std::nullopt;
		}
		return "error: no home open (" + std::string(a_wsError.empty() ? std::string_view("no workspace") : a_wsError) + ")";
	}

	// A joined cell's area master (DESIGN §6.7 `cells[].master`: its catch-all while the home's master is out of
	// reach): the entry whose master `a_ref` is, never for the home's own master. Not listed in `containers`.
	inline const core::HomeCell* AreaMasterCell(const core::Layout& a_layout, const core::FormRef& a_ref)
	{
		if (a_layout.IsMaster(a_ref)) {
			return nullptr;
		}
		const auto it = std::ranges::find_if(a_layout.cells, [&](const core::HomeCell& c) { return c.master && *c.master == a_ref; });
		return it != a_layout.cells.end() ? &*it : nullptr;
	}
	inline bool IsAreaMaster(const core::Layout& a_layout, const core::FormRef& a_ref) { return AreaMasterCell(a_layout, a_ref) != nullptr; }

	// Makes `a_ref` the area master of the joined cell `a_cell` (nullopt: none), as *Make master* does for the home:
	// the new one leaves `containers`, the old one is handed back in `a_previous` to list again as a plain container.
	// False (nothing changed) when `a_cell` is not joined or `a_ref` is the home's master.
	inline bool SetAreaMaster(core::Layout& a_layout, const core::FormRef& a_cell, const std::optional<core::FormRef>& a_ref,
		std::optional<core::FormRef>& a_previous)
	{
		a_previous.reset();
		const auto it = std::ranges::find_if(a_layout.cells, [&](const core::HomeCell& c) { return c.cell == a_cell; });
		if (it == a_layout.cells.end() || (a_ref && a_layout.IsMaster(*a_ref)) || it->master == a_ref) {
			return false;
		}
		a_previous = it->master;
		it->master = a_ref;
		if (a_ref) {
			std::erase_if(a_layout.containers, [&](const core::ContainerBinding& b) { return b.ref == *a_ref; });
		}
		return true;
	}

	// The plan's colours per layer (the 3D view's outlines use the same).
	inline ImU32 ColorOf(const home::PlacedRef& a_ref, Layer a_layer)
	{
		switch (a_layer) {
		case Layer::Container:
			return a_ref.respawns ? IM_COL32(230, 70, 60, 255) : IM_COL32(90, 200, 110, 255);
		case Layer::Display:
			switch (*a_ref.display) {
			case core::DisplayKind::Rack:
				return IM_COL32(80, 190, 230, 255);
			case core::DisplayKind::Mannequin:
				return IM_COL32(220, 110, 220, 255);
			default:
				return IM_COL32(240, 170, 60, 255);
			}
		case Layer::Door:
			return IM_COL32(200, 200, 200, 255);  // a light gray of the structure family: no category's hue (Keys is yellow)
		case Layer::Furniture:
			return IM_COL32(140, 150, 220, 200);
		case Layer::Actor:
			return IM_COL32(170, 170, 178, 200);  // the 3D view's gray for people (render::KindColor)
		case Layer::Structure:
			return IM_COL32(150, 150, 150, 70);
		case Layer::Effect:
			return IM_COL32(110, 170, 210, 80);
		default:
			return IM_COL32(120, 120, 120, 120);
		}
	}

	// The name a reference is shown by: the game's name, else (a display) its kind ("Mannequin", never an EditorID such
	// as PlayerHouseMannequin), else the base's EditorID.
	// An EditorID in words, for an object the game gives no name: Hearthfire's "BYOH" prefixes and its "_Dyn..." build-stage
	// suffix go, and the rest splits at its capitals and underscores, sentence case ("BYOHBYOHApiary_DynDOL" is "Apiary",
	// "PlayerHouseChest" is "Player house chest"). The EditorID itself when nothing is left.
	inline std::string EditorIdWords(std::string_view a_id)
	{
		std::string_view s = a_id;
		while (s.size() > 4 && s.starts_with("BYOH")) {
			s.remove_prefix(4);
		}
		for (const char* cut : { "_Dyn", "_dyn", "_DYN" }) {
			if (const auto at = s.find(cut); at != std::string_view::npos && at > 0) {
				s = s.substr(0, at);
			}
		}
		std::string out;
		for (std::size_t i = 0; i < s.size(); ++i) {
			const char c = s[i];
			const bool upper = c >= 'A' && c <= 'Z';
			if (c == '_' || c == ' ') {
				if (!out.empty() && out.back() != ' ') {
					out += ' ';
				}
				continue;
			}
			// A word starts at a capital after a small letter or a digit, or before a small letter in a run ("NPCChest").
			if (upper && !out.empty() && out.back() != ' ' && i > 0 &&
				((s[i - 1] >= 'a' && s[i - 1] <= 'z') || (s[i - 1] >= '0' && s[i - 1] <= '9') ||
					(s[i - 1] >= 'A' && s[i - 1] <= 'Z' && i + 1 < s.size() && s[i + 1] >= 'a' && s[i + 1] <= 'z'))) {
				out += ' ';
			}
			out += c;
		}
		while (!out.empty() && out.back() == ' ') {
			out.pop_back();
		}
		if (out.empty()) {
			return std::string(a_id);
		}
		// Sentence case: the first letter kept, a capitalised word after it lowered unless it is an acronym ("NPC").
		for (std::size_t i = 1; i < out.size(); ++i) {
			if (out[i - 1] == ' ' && out[i] >= 'A' && out[i] <= 'Z' && (i + 1 >= out.size() || !(out[i + 1] >= 'A' && out[i + 1] <= 'Z'))) {
				out[i] = static_cast<char>(out[i] - 'A' + 'a');
			}
		}
		return out;
	}

	inline std::string RefTitle(const home::PlacedRef& a_ref)
	{
		if (!a_ref.baseName.empty()) {
			return a_ref.baseName;
		}
		if (a_ref.display) {
			return home::DisplayWord(a_ref);
		}
		if (!a_ref.baseEditorId.empty()) {
			return EditorIdWords(a_ref.baseEditorId);  // the EditorID itself is in the tooltips and Record details
		}
		return a_ref.editorId.empty() ? std::string("(unnamed)") : EditorIdWords(a_ref.editorId);
	}

	// What a picked reference that is no container or display is, in a word ("Static", not "STAT").
	inline std::string BaseKindName(esp::Sig a_sig)
	{
		static constexpr std::pair<const char*, const char*> kNames[] = { { "STAT", "Static" }, { "MSTT", "Moveable static" }, { "FURN", "Furniture" },
			{ "ACTI", "Activator" }, { "LIGH", "Light" }, { "DOOR", "Door" }, { "NPC_", "Person" }, { "LVLN", "Person" }, { "TREE", "Tree" },
			{ "FLOR", "Plant" }, { "IDLM", "Idle marker" }, { "SOUN", "Sound" }, { "TXST", "Decal" }, { "MISC", "Item" }, { "WEAP", "Weapon" },
			{ "ARMO", "Armor" }, { "BOOK", "Book" }, { "ALCH", "Potion" }, { "INGR", "Ingredient" }, { "KEYM", "Key" }, { "SCRL", "Scroll" },
			{ "SLGM", "Soul gem" }, { "AMMO", "Ammo" }, { "ADDN", "Effect" }, { "GRAS", "Grass" }, { "HAZD", "Hazard" }, { "ARTO", "Art object" },
			{ "SPEL", "Spell" }, { "MSTT", "Moveable static" }, { "LVLI", "Leveled item" }, { "TACT", "Talking activator" } };
		const auto sig = esp::SigToString(a_sig);
		for (const auto& [code, name] : kNames) {
			if (sig == code) {
				return name;
			}
		}
		return sig;
	}

	// What a reference is in words, never a raw EditorID (the hover of the plan, a picked activator's heading): its name,
	// a display's word, then its kind ("Weapon display" for a rack's or a plaque's activator); the EditorID stays in
	// Record details.
	inline std::string RefShownName(const home::PlacedRef& a_ref)
	{
		if (!a_ref.baseName.empty() || a_ref.display) {
			return RefTitle(a_ref);
		}
		const auto rackScript = [](const std::string& a_script) {
			std::string lower(a_script);
			std::ranges::transform(lower, lower.begin(), [](char c) { return static_cast<char>(std::tolower(static_cast<unsigned char>(c))); });
			return lower.contains("weaponrack") || lower.contains("plaque");
		};
		if (std::ranges::any_of(a_ref.scripts, rackScript)) {
			return "Weapon display";
		}
		return a_ref.IsContainer() ? RefTitle(a_ref) : BaseKindName(a_ref.baseType);
	}

	// The icon of what a reference is: a door, a chest, a rack, a mannequin, a bookshelf, a plaque or case.
	inline w::Icon IconOf(const home::PlacedRef& a_ref)
	{
		if (a_ref.display) {
			switch (*a_ref.display) {
			case core::DisplayKind::Rack:
				return w::Icon::Rack;
			case core::DisplayKind::Mannequin:
				return w::Icon::Mannequin;
			case core::DisplayKind::Bookshelf:
				return w::Icon::Book;
			default:
				return w::Icon::Display;
			}
		}
		if (a_ref.teleportDoor) {
			return w::Icon::Door;
		}
		return a_ref.IsContainer() ? w::Icon::Container : w::Icon::Cube;
	}

	// The game's name for a container or display (the label a new binding gets); a display without one: its kind.
	inline std::string GameName(const home::PlacedRef& a_ref)
	{
		return !a_ref.baseName.empty() ? a_ref.baseName : a_ref.display ? home::DisplayWord(a_ref) : EditorIdWords(a_ref.baseEditorId);
	}

	// What kind of object a container is (the Containers table's Kind): chest, sack, barrel, satchel, bookshelf...
	// From the mesh's file name first (what it looks like), then the base EditorID, then the game's name; "Other".
	inline std::string ContainerKind(const home::PlacedRef& a_ref)
	{
		static constexpr std::pair<const char*, const char*> words[] = { { "bookshel", "Bookshelf" }, { "bookcase", "Bookshelf" }, { "book shelf", "Bookshelf" },
			{ "satchel", "Satchel" }, { "knapsack", "Backpack" }, { "backpack", "Backpack" }, { "strongbox", "Strongbox" }, { "strong box", "Strongbox" },
			{ "barrel", "Barrel" }, { "sack", "Sack" }, { "basket", "Basket" }, { "coffin", "Coffin" }, { "sarcophag", "Coffin" }, { "crate", "Crate" },
			{ "wardrobe", "Wardrobe" }, { "armoire", "Wardrobe" }, { "dresser", "Dresser" }, { "drawer", "Dresser" }, { "cupboard", "Cupboard" },
			{ "cabinet", "Cupboard" }, { "endtable", "End table" }, { "end table", "End table" }, { "nightstand", "End table" }, { "displaycase", "Display case" },
			{ "display case", "Display case" }, { "chest", "Chest" }, { "pouch", "Pouch" }, { "jar", "Jar" }, { "urn", "Urn" } };
		auto lower = [](std::string_view a_text) {
			std::string s(a_text);
			for (auto& c : s) {
				c = static_cast<char>(c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c);
			}
			return s;
		};
		const auto slash = a_ref.model.find_last_of("\\/");
		const std::string sources[] = { lower(slash == std::string::npos ? a_ref.model : a_ref.model.substr(slash + 1)), lower(a_ref.baseEditorId),
			lower(a_ref.baseName) };
		for (const auto& s : sources) {
			for (const auto& [word, kind] : words) {
				const auto at = s.find(word);
				// "urn" only as a word's start (not "furniture", "burnt").
				if (at != std::string::npos && (std::string_view(word) != "urn" || at == 0 || !(s[at - 1] >= 'a' && s[at - 1] <= 'z'))) {
					return kind;
				}
			}
		}
		if (a_ref.display) {
			std::string s(core::DisplayKindName(*a_ref.display));
			s[0] = static_cast<char>(s[0] - 'a' + 'A');
			return s;
		}
		return "Other";
	}

	// Windows file dialogs (App.cpp). nullopt: cancelled.
	[[nodiscard]] std::optional<std::string> PickFolder();
	[[nodiscard]] std::optional<std::string> PickJsonFile();
	[[nodiscard]] std::optional<std::string> PickSaveJsonFile(const std::string& a_defaultName);

	inline std::string Join(const std::vector<std::string>& a_items, const char* a_sep = ", ")
	{
		std::string out;
		for (const auto& i : a_items) {
			if (!out.empty()) {
				out += a_sep;
			}
			out += i;
		}
		return out;
	}
}
