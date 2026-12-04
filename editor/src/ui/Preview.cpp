// "Where items go" (docs/EDITOR.md §3.5): the drawer's tab runs Dova Stash's own planner (core::PreviewWhereItemsGo:
// SortPlanner + the displays planner) over a sample inventory against the template being made, and shows per
// container what it would receive. Containers are coloured by fill (or by category) in the 3D view and on the plan,
// with the legend in the Colours popover; the Selection panel shows a selected container's predicted items. The
// preview re-runs by itself whenever the template changes.

#include <algorithm>
#include <cfloat>
#include <chrono>
#include <cmath>
#include <format>
#include <map>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <imgui.h>
#include <imgui_stdlib.h>

#include "Util.h"
#include "home/Preview.h"
#include "ui/App.h"
#include "ui/Common.h"

namespace dova::editor::ui
{
	namespace
	{
		constexpr std::uint32_t kFillEmpty = IM_COL32(150, 150, 165, 255);
		constexpr std::uint32_t kFillLight = IM_COL32(110, 205, 120, 255);
		constexpr std::uint32_t kFillHeavy = IM_COL32(245, 165, 50, 255);
		constexpr std::uint32_t kFillMaster = IM_COL32(230, 90, 210, 255);
		constexpr std::uint32_t kMasterColour = IM_COL32(230, 90, 210, 255);  // as the fill colours' master
		constexpr std::int32_t  kHeavyAt = 20;  // copies: "many items"
		constexpr std::uint32_t kPreviewNothing = 1u << 0;  // the quick filters (ui/Tables.cpp): Receives nothing, Master, Receives items
		constexpr std::uint32_t kPreviewMaster = 1u << 1;
		constexpr std::uint32_t kPreviewItems = 1u << 2;
		constexpr std::string_view kLegendMaster = "*master";  // the legend's Master row under the pointer (no category has that id)

		std::string RefName(const home::PlacedRef& a_ref) { return a_ref.baseName.empty() ? a_ref.baseEditorId : a_ref.baseName; }
	}

	// A preview container's name, as the other panels give it (detail::RefLabel: the template's landmark label first).
	template <class Cell>  // EditorApp::OpenCell
	static std::string PreviewName(const Cell& a_cell, const core::FormRef& a_ref)
	{
		for (const auto& r : a_cell.info.refs) {
			if ((r.IsContainer() || r.display) && a_cell.lo->ToFormRef(r.key) == a_ref) {
				return detail::RefLabel(a_cell.layout, a_ref, RefName(r));
			}
		}
		return detail::RefLabel(a_cell.layout, a_ref, a_ref.ToString());
	}

	// The category colours. Every category has a colour of its own, kept apart from every other and from the master's:
	// a legend of 30 is read by colour alone, so two greens or two purples side by side are one colour to the eye. The
	// categories homes use most have a fixed colour that suits them (weapons red, jewelry gold, ingredients green); the
	// others take, in the order below (the most used first), the colour farthest from all taken so far (Oklab distance),
	// out of the colours bright enough to show on the dark view and never a grey. Categories the shipped set does not
	// have (the player's own, another set) go on the same way, in id order, so the shipped ones never change colour.
	namespace
	{
		struct Lab
		{
			float l, a, b;
		};

		Lab ToOklab(std::uint32_t a_col)
		{
			const auto lin = [](std::uint32_t a_byte) {
				const float u = static_cast<float>(a_byte & 0xFF) / 255.0f;
				return u > 0.04045f ? std::pow((u + 0.055f) / 1.055f, 2.4f) : u / 12.92f;
			};
			const float r = lin(a_col), g = lin(a_col >> 8), b = lin(a_col >> 16);
			const float l = std::cbrt(0.4122214708f * r + 0.5363325363f * g + 0.0514459929f * b);
			const float m = std::cbrt(0.2119034982f * r + 0.6806995451f * g + 0.1073969566f * b);
			const float s = std::cbrt(0.0883024619f * r + 0.2817188376f * g + 0.6299787005f * b);
			return { 0.2104542553f * l + 0.7936177850f * m - 0.0040720468f * s, 1.9779984951f * l - 2.4285922050f * m + 0.4505937099f * s,
				0.0259040371f * l + 0.7827717662f * m - 0.8086757660f * s };
		}

		// Oklch (lightness, chroma, hue in degrees) as a colour; 0 when sRGB cannot show it.
		std::uint32_t FromOklch(float a_l, float a_c, float a_hue)
		{
			const float h = a_hue * 3.14159265f / 180.0f, a = a_c * std::cos(h), b = a_c * std::sin(h);
			const float l = std::pow(a_l + 0.3963377774f * a + 0.2158037573f * b, 3.0f), m = std::pow(a_l - 0.1055613458f * a - 0.0638541728f * b, 3.0f),
						s = std::pow(a_l - 0.0894841775f * a - 1.2914855480f * b, 3.0f);
			const float rgb[3] = { 4.0767416621f * l - 3.3077115913f * m + 0.2309699292f * s, -1.2684380046f * l + 2.6097574011f * m - 0.3413193965f * s,
				-0.0041960863f * l - 0.7034186147f * m + 1.7076147010f * s };
			int out[3]{};
			for (int i = 0; i < 3; ++i) {
				if (rgb[i] < -1e-4f || rgb[i] > 1.0f + 1e-4f) {
					return 0;
				}
				const float u = std::clamp(rgb[i], 0.0f, 1.0f);
				out[i] = static_cast<int>(std::lround((u > 0.0031308f ? 1.055f * std::pow(u, 1.0f / 2.4f) - 0.055f : 12.92f * u) * 255.0f));
			}
			return IM_COL32(out[0], out[1], out[2], 255);
		}

		struct Known
		{
			std::string_view id;
			std::uint32_t    colour;  // 0: the farthest from all taken before it
		};
		// The shipped categories, the ones most homes' templates use first.
		constexpr Known kKnown[] = {
			{ "weapons", IM_COL32(225, 65, 55, 255) },
			{ "armor", IM_COL32(60, 110, 235, 255) },
			{ "alchemy.ingredients", IM_COL32(95, 205, 90, 255) },
			{ "armor.jewelry", IM_COL32(250, 200, 40, 255) },
			{ "keys", IM_COL32(245, 240, 195, 255) },
			{ "alchemy.food", IM_COL32(255, 135, 50, 255) },
			{ "armor.clothing", IM_COL32(150, 85, 230, 255) },
			{ "soulgems", IM_COL32(80, 220, 240, 255) },
			{ "misc.ores_ingots", IM_COL32(140, 146, 160, 255) },
			{ "books", IM_COL32(190, 160, 125, 255) },
			{ "armor.heavy", IM_COL32(115, 165, 255, 255) },
			{ "alchemy.potions", IM_COL32(30, 185, 155, 255) },
			{ "misc.hides_pelts", IM_COL32(150, 100, 65, 255) },
			{ "scrolls", IM_COL32(205, 180, 250, 255) },
			{ "alchemy.poisons", IM_COL32(185, 235, 60, 255) },
			{ "ammo", 0 }, { "misc.clutter", 0 }, { "misc.building_materials", 0 }, { "misc.dwemer", 0 }, { "misc.tools", 0 }, { "misc.animal_parts", 0 },
			{ "weapons.staves", 0 }, { "books.spelltomes", 0 }, { "misc.gems", 0 }, { "armor.shields", 0 }, { "books.skill", 0 }, { "books.notes", 0 },
			{ "weapons.greatswords", 0 }, { "weapons.bows", 0 }, { "weapons.swords", 0 }, { "armor.light", 0 }, { "alchemy", 0 }, { "misc", 0 },
			{ "misc.curios", 0 }, { "misc.lights", 0 }, { "soulgems.empty", 0 }, { "soulgems.filled", 0 }, { "books.other", 0 }, { "ammo.arrows", 0 },
			{ "ammo.bolts", 0 }, { "weapons.daggers", 0 }, { "weapons.axes", 0 }, { "weapons.waraxes", 0 }, { "weapons.maces", 0 },
			{ "weapons.warhammers", 0 }, { "weapons.crossbows", 0 },
		};

		class Palette
		{
		public:
			Palette()
			{
				// The colours to choose from: lightness 0.56 to 0.92 (seen on the dark view), chroma 0.06 to 0.26 (no greys,
				// which mean "nothing here"; no neon), every fourth degree of hue.
				for (int l = 0; l < 10; ++l) {
					for (int c = 0; c < 11; ++c) {
						for (int h = 0; h < 360; h += 4) {
							if (const auto col = FromOklch(0.56f + 0.04f * static_cast<float>(l), 0.06f + 0.02f * static_cast<float>(c), static_cast<float>(h))) {
								_candidates.push_back({ col, ToOklab(col), 1e9f });
							}
						}
					}
				}
				Take(kMasterColour, 0.8f);  // the master's pink is the master's alone: nothing picked comes near it
				for (const auto& k : kKnown) {
					if (k.colour) {
						_colours.emplace(k.id, k.colour);
						Take(k.colour);
					}
				}
				for (const auto& k : kKnown) {
					if (!k.colour) {
						Add(k.id);
					}
				}
			}

			// A colour for an id that has none yet.
			void Add(std::string_view a_id)
			{
				if (_colours.contains(a_id) || _candidates.empty()) {
					return;
				}
				const auto best = std::ranges::max_element(_candidates, {}, &Candidate::nearest);
				const auto col = best->colour;
				_colours.emplace(a_id, col);
				Take(col);
			}

			[[nodiscard]] std::uint32_t Find(std::string_view a_id) const
			{
				const auto it = _colours.find(a_id);
				return it != _colours.end() ? it->second : 0;
			}

		private:
			struct Candidate
			{
				std::uint32_t colour;
				Lab           lab;
				float         nearest;  // distance to the nearest colour taken
			};

			// `a_reach` under 1 keeps the picks farther from this colour than from the others.
			void Take(std::uint32_t a_col, float a_reach = 1.0f)
			{
				const auto lab = ToOklab(a_col);
				for (auto& c : _candidates) {
					c.nearest = std::min(c.nearest, a_reach * std::hypot(c.lab.l - lab.l, c.lab.a - lab.a, c.lab.b - lab.b));
				}
			}

			std::vector<Candidate>                            _candidates;
			std::map<std::string, std::uint32_t, std::less<>> _colours;
		};

		Palette& CategoryPalette()
		{
			static Palette palette;
			return palette;
		}
	}

	std::uint32_t CategoryColour(std::string_view a_pattern)
	{
		// "armor.*" is the group's colour; an id the palette does not have takes its parent's ("misc.gems.rubies": Gems').
		auto id = a_pattern.ends_with(".*") ? a_pattern.substr(0, a_pattern.size() - 2) : a_pattern;
		const auto& palette = CategoryPalette();
		for (;;) {
			if (const auto col = palette.Find(id)) {
				return col;
			}
			const auto dot = id.rfind('.');
			if (dot == std::string_view::npos) {
				return IM_COL32(170, 170, 170, 255);  // no category of the set
			}
			id = id.substr(0, dot);
		}
	}

	void SetCategoryIds(std::vector<std::string> a_ids)
	{
		std::ranges::sort(a_ids);
		auto& palette = CategoryPalette();
		for (const auto& id : a_ids) {
			palette.Add(id);
		}
	}

	std::uint32_t EditorApp::ContainerColour(const OpenCell& a_cell, int a_index) const
	{
		if (a_index < 0 || static_cast<std::size_t>(a_index) >= a_cell.info.refs.size()) {
			return 0;
		}
		const auto& r = a_cell.info.refs[static_cast<std::size_t>(a_index)];
		if (!r.IsContainer() && !r.display) {
			return 0;
		}
		const auto ref = a_cell.lo->ToFormRef(r.key);
		// What the mode gives no colour is still drawn, faded in its kind's colour (the plan's and the legend's "Other"):
		// in 3D a tint is also its outline over walls and ceilings, so an untinted chest would vanish under a cellar's roof.
		// The faded alpha (under 255) tells the 3D view to wash and outline it faintly.
		const auto faded = [&] { return (detail::ColorOf(r, detail::LayerOf(r)) & 0x00FFFFFF) | 0x50000000; };
		if (_colours == Colours::Category) {
			// A legend row under the pointer (DrawColourLegend) keeps its own tint and dims the others to 30%.
			const bool picking = _legendHoverFrame >= ImGui::GetFrameCount() - 1;
			const auto lit = [&](std::uint32_t a_col, std::string_view a_key) -> std::uint32_t {
				return !picking || a_key == std::string_view(_legendHover) ? a_col : (a_col & 0x00FFFFFF) | 0x4D000000;
			};
			if (a_cell.layout.IsAnyMaster(ref)) {
				return lit(kMasterColour, kLegendMaster);
			}
			if (const auto* b = a_cell.layout.FindContainer(ref); b && !b->ignored && !b->categories.empty()) {
				return lit(CategoryColour(b->categories.front()), b->categories.front());
			}
			if (const auto* d = a_cell.layout.FindDisplay(ref); d && !d->ignored && !d->categories.empty()) {
				return lit(CategoryColour(d->categories.front()), d->categories.front());
			}
			return faded();
		}
		if (_colours == Colours::Fill && _preview && _preview->cell == &a_cell) {
			if (r.display) {
				return std::ranges::any_of(_preview->result.onDisplays, [&](const core::PreviewDisplay& d) { return d.ref == ref; }) ? kFillLight : faded();
			}
			switch (home::FillOf(_preview->result, ref, kHeavyAt)) {
			case home::Fill::Empty:
				return kFillEmpty;
			case home::Fill::Light:
				return kFillLight;
			case home::Fill::Heavy:
				return kFillHeavy;
			case home::Fill::Master:
				return kFillMaster;
			default:
				return faded();
			}
		}
		return 0;
	}

	void EditorApp::UpdateTints(OpenCell& a_cell)
	{
		_view.tint.assign(a_cell.info.refs.size(), 0u);
		if (_colours == Colours::None) {
			return;
		}
		if (_colours == Colours::Fill && (!_preview || _preview->cell != &a_cell || _preview->json != a_cell.json)) {
			RunPreview(a_cell);
		}
		for (std::size_t i = 0; i < a_cell.info.refs.size(); ++i) {
			_view.tint[i] = ContainerColour(a_cell, static_cast<int>(i));
		}
	}

	void EditorApp::DrawColourLegend(OpenCell& a_cell)
	{
		int mode = static_cast<int>(_colours);
		w::Radio("None", mode, 0);
		w::Radio("By category", mode, 1);
		w::TipShortcut("Each container in the colour of its first category; the master in its own colour", "C");
		w::Radio("By fill", mode, 2);
		w::TipShortcut("How much of the sample each container would receive (Where items go)", "V");
		_colours = static_cast<Colours>(mode);
		// By fill, the head names the sample the fills are of (Where items go).
		const std::string sampleName = _sampleKind == 0 ? "Typical haul" : _sampleKind == 1 ? CategoryText(_samplePattern) : "Every item";
		const bool        fill = _colours == Colours::Fill;
		w::SectionHead("Legend", fill ? "Colours show where the sample's items land" : nullptr, fill ? sampleName.c_str() : nullptr);
		// The plan's own colours (Common.h ColorOf); in a colour mode the containers and displays it does not colour fade.
		const ImU32 container = detail::ColorOf(home::PlacedRef{}, detail::Layer::Container);
		const ImU32 rack = IM_COL32(80, 190, 230, 255), mannequin = IM_COL32(220, 110, 220, 255), plaque = IM_COL32(240, 170, 60, 255);
		const ImU32 door = detail::ColorOf(home::PlacedRef{}, detail::Layer::Door), furniture = detail::ColorOf(home::PlacedRef{}, detail::Layer::Furniture);
		const auto  faded = [](ImU32 a_col) { return (a_col & 0x00FFFFFF) | 0x90000000; };  // as Plan.cpp fills them (the outline fainter)
		if (_colours == Colours::Fill) {
			w::Swatch(kFillEmpty, "Receives nothing");
			w::Swatch(kFillLight, std::format("A few (under {})", kHeavyAt).c_str());
			w::Tip("On a display: something goes up");
			w::Swatch(kFillHeavy, std::format("Many ({} or more)", kHeavyAt).c_str());
			w::Swatch(kFillMaster, "Master");
			w::Tip("Takes what has no place");
		} else if (_colours == Colours::Category) {
			std::vector<std::string> used;
			for (const auto& c : a_cell.layout.containers) {
				if (!c.ignored && !c.categories.empty() && std::ranges::find(used, c.categories.front()) == used.end()) {
					used.push_back(c.categories.front());
				}
			}
			// By name (the Master stays first, above them): a legend of 30 is read by looking a name up.
			std::ranges::sort(used, {}, [this](const std::string& a_pattern) { return CategoryText(a_pattern); });
			// A row under the pointer (its square or its name) picks out its containers: ContainerColour dims the rest.
			const auto pick = [&](std::uint32_t a_col, const std::string& a_label, std::string_view a_key) {
				const ImVec2 from = ImGui::GetCursorScreenPos();
				w::Swatch(a_col, a_label.c_str(), true);
				// The tooltips' flags (w::Tip): a key pressed before (C, Esc) must not hand the hover to the nav cursor.
				constexpr ImGuiHoveredFlags kOver = ImGuiHoveredFlags_NoNavOverride | ImGuiHoveredFlags_AllowWhenBlockedByActiveItem;
				if (ImGui::IsItemHovered(kOver) || (ImGui::IsWindowHovered(ImGuiHoveredFlags_RootAndChildWindows | ImGuiHoveredFlags_AllowWhenBlockedByActiveItem) &&
														ImGui::IsMouseHoveringRect(from, ImGui::GetItemRectMax()))) {
					_legendHover = a_key;
					_legendHoverFrame = ImGui::GetFrameCount();
				}
			};
			pick(kMasterColour, "Master", kLegendMaster);
			// Two columns past six, three past 24 (Lakeview has 34), so a home with many categories keeps the popover
			// inside the view.
			const int  columns = used.size() > 24 ? 3 : 2;
			const bool twoColumns = used.size() > 6 && ImGui::BeginTable("catlegend", columns, ImGuiTableFlags_SizingFixedFit);
			for (const auto& u : used) {
				if (twoColumns) {
					ImGui::TableNextColumn();
				}
				pick(CategoryColour(u), CategoryText(u), u);
				if (u.ends_with(".*")) {
					// A group's swatch: what it stands for in words, not its pattern.
					const auto name = CategoryText(u.substr(0, u.size() - 2));
					w::Tip(std::format("All categories under {}", name).c_str());
				}
			}
			if (twoColumns) {
				ImGui::EndTable();
			}
			if (used.empty()) {
				w::Muted("No container has categories yet");
			}
		} else if (_state.ui.view == 0) {
			// The 3D view draws its textures with no tint: no swatches that colour nothing.
			w::Muted("No tints in 3D");
		} else {
			w::Swatch(container, "Container");
			w::Swatch(IM_COL32(230, 70, 60, 255), "Respawning container");
			w::Swatch(rack, "Weapon rack");
			w::Swatch(mannequin, "Mannequin");
			w::Swatch(plaque, "Plaque, case, bookshelf");
			w::Swatch(door, "Door");
			w::Swatch(furniture, "Furniture, activators");
		}
		if (_colours != Colours::None) {
			// What else is drawn in colour in this mode: the rest faded in their kind's colour (ContainerColour), in both
			// views; the doors and the furniture in theirs on the plan only (the 3D view tints storage alone).
			w::SectionHead("Other");
			if (!fill) {
				w::Swatch(faded(container), "Container, no category");
			}
			w::Swatch(faded(rack), fill ? "Weapon rack, nothing goes up" : "Weapon rack, no category");
			w::Swatch(faded(mannequin), fill ? "Mannequin, nothing goes up" : "Mannequin, no category");
			w::Swatch(faded(plaque), fill ? "Plaque, case, bookshelf, nothing goes up" : "Plaque, case, bookshelf, no category");
			if (_state.ui.view == 1) {
				w::Swatch(door, "Door");
				w::Swatch(furniture, "Furniture, activators");
			}
		}
	}
	const esp::ItemCatalog& EditorApp::Catalog(OpenCell& a_cell)
	{
		if (_catalogLo != a_cell.lo || !_catalog) {
			_catalog = _homes && _homes->lo == a_cell.lo && _homes->catalog ? _homes->catalog : std::make_shared<esp::ItemCatalog>(esp::BuildItemCatalog(*a_cell.lo));
			_catalogLo = a_cell.lo;
		}
		return *_catalog;
	}

	const home::ArmorSetIndex& EditorApp::ArmorSets(OpenCell& a_cell)
	{
		if (_armorSetsLo != a_cell.lo || !_armorSets) {
			_armorSets = std::make_shared<home::ArmorSetIndex>(home::BuildArmorSetIndex(*a_cell.lo, Catalog(a_cell)));
			_armorSetsLo = a_cell.lo;
		}
		return *_armorSets;
	}

	void EditorApp::RunPreview(OpenCell& a_cell)
	{
		LoadCategories();
		if (!_categorySet || Busy()) {
			return;  // a job may be reading the load order (not thread-safe): next frame
		}
		const auto start = std::chrono::steady_clock::now();
		PreviewState p;
		p.kind = _sampleKind;
		p.pattern = _samplePattern;
		p.json = a_cell.json;
		p.cell = &a_cell;
		const auto kind = _sampleKind == 0 ? home::SampleKind::Haul : _sampleKind == 1 ? home::SampleKind::Category : home::SampleKind::All;
		p.items = home::MakeSample(Catalog(a_cell), *_categorySet, kind, _samplePattern);
		const auto spots = home::DisplaySpots(*a_cell.lo, std::span(&a_cell.info, 1), a_cell.layout, &ArmorSets(a_cell));
		p.result = core::PreviewWhereItemsGo(a_cell.layout, *_categorySet, p.items, spots);
		for (std::size_t i = 0; i < a_cell.info.refs.size(); ++i) {
			const auto& r = a_cell.info.refs[i];
			if (r.IsContainer() || r.display) {
				p.refIndex[a_cell.lo->ToFormRef(r.key)] = static_cast<int>(i);
			}
		}
		// A container that receives nothing although the sample has items in its categories: another container won them
		// (a stronger category, an explicit item, the earlier binding). The table and the Selection panel name that one.
		std::vector<const core::ContainerBinding*> bare;
		for (const auto& c : p.result.byContainer) {
			if (const auto* b = c.master || !c.items.empty() ? nullptr : a_cell.layout.FindContainer(c.ref); b && !b->categories.empty()) {
				bare.push_back(b);
			}
		}
		if (!bare.empty()) {
			std::vector<const core::FormRef*> went(p.items.size(), nullptr);  // per sample item: the container its stack went to
			for (const auto& c : p.result.byContainer) {
				for (const auto& e : c.items) {
					went[e.item] = &c.ref;
				}
			}
			std::vector<bool> shown(p.items.size(), false);  // per sample item: a display took it
			for (const auto& d : p.result.onDisplays) {
				if (d.item < shown.size()) {
					shown[d.item] = true;
				}
			}
			std::vector<std::map<core::FormRef, std::int32_t>> took(bare.size());
			std::vector<bool>                                  onDisplays(bare.size(), false);
			for (std::size_t i = 0; i < p.items.size(); ++i) {
				if (!went[i] && !shown[i]) {
					continue;
				}
				const auto ids = _categorySet->MatchAll(p.items[i]);
				for (std::size_t k = 0; k < bare.size(); ++k) {
					const bool in = std::ranges::any_of(bare[k]->categories, [&](const std::string& a_pattern) {
						return std::ranges::any_of(ids, [&](const std::string& a_id) { return core::CategoryPatternMatches(a_pattern, a_id); });
					});
					if (in && went[i]) {
						took[k][*went[i]] += p.items[i].count;
					} else if (in) {
						onDisplays[k] = true;
					}
				}
			}
			for (std::size_t k = 0; k < bare.size(); ++k) {
				if (!took[k].empty()) {
					p.wonBy[bare[k]->ref] = std::ranges::max_element(took[k], {}, [](const auto& a_e) { return a_e.second; })->first;
				} else if (onDisplays[k]) {
					p.displaysFirst.insert(bare[k]->ref);
				}
			}
		}
		p.ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count();
		_preview = std::move(p);
	}

	void EditorApp::DrawPreviewControls(OpenCell& a_cell)
	{
		(void)a_cell;
		if (!_categorySet) {
			return;
		}
		const char* kinds[] = { "Typical haul", "One category", "Every item" };
		// In the tab row, 11 font sizes; opening the body (no room in the tab row), as wide as its longest word and the
		// chevron, so the summary's head fits after Run again.
		float sampleW = ImGui::GetFontSize() * 11.0f;
		if (_previewControlsBelow) {
			sampleW = 0.0f;
			for (const char* k : kinds) {
				sampleW = std::max(sampleW, w::TextWidth(k));
			}
			sampleW += 2.0f * ImGui::GetStyle().FramePadding.x + 1.5f * ImGui::GetFontSize();
		}
		ImGui::SetNextItemWidth(std::round(sampleW));
		if (w::BeginCombo("##sample", kinds[std::clamp(_sampleKind, 0, 2)])) {
			for (int k = 0; k < 3; ++k) {
				if (ImGui::Selectable(kinds[k], k == _sampleKind)) {
					_sampleKind = k;
				}
			}
			w::EndCombo();
		}
		w::Tip("Typical haul: a handful of each kind of loot (base game items first)\nOne category: every item of the load order in it\nEvery item: one of each that a player can carry");
		if (_sampleKind == 1) {
			ImGui::SameLine();
			ImGui::SetNextItemWidth(ImGui::GetFontSize() * 10.0f);
			// The category picker's look (Roles.cpp CategoryEditor): the name in the frame, the list name first with the id
			// muted at the right, Filter by name (Enter takes the first match), opened at the current choice.
			const std::string current = CategoryText(_samplePattern);
			// The list wider than the field, so a name keeps its id beside it.
			// No taller than the room above or below the field (where the popup opens), and the rows' height taken from
			// it, so the popup never scrolls as a whole: the filter stays in sight and only the rows scroll.
			const ImGuiViewport* vp = ImGui::GetMainViewport();
			const ImGuiStyle&    style = ImGui::GetStyle();
			const float          fieldY = ImGui::GetCursorScreenPos().y;
			const float          room = std::max(vp->WorkPos.y + vp->WorkSize.y - (fieldY + ImGui::GetFrameHeight()), fieldY - vp->WorkPos.y) -
			                   2.0f * style.DisplaySafeAreaPadding.y;
			const float gapH = std::round(4.0f * w::Th().scale);  // between the filter and the rows: a row cut at the list's top edge is not under the field
			const float rowsH = std::max(ImGui::GetTextLineHeightWithSpacing() * 4.0f,
				std::min(ImGui::GetTextLineHeightWithSpacing() * 18.0f, room - ImGui::GetFrameHeightWithSpacing() - gapH - style.ItemSpacing.y - 2.0f * style.WindowPadding.y - 2.0f));
			ImGui::SetNextWindowSizeConstraints(ImVec2(std::max(ImGui::CalcItemWidth(), ImGui::GetFontSize() * 20.0f), 0.0f),
			                                    ImVec2(FLT_MAX, std::max(room, ImGui::GetFrameHeightWithSpacing() * 6.0f)));
			if (w::BeginCombo("##samplecat", current.c_str(), ImGuiComboFlags_HeightLarge)) {
				static std::string filter;
				static int         settle = 0;  // frames left to scroll to the current choice: the popup's scroll limit settles late
				static bool        snap = false;  // then the scroll goes to whole rows, once
				const bool         appearing = ImGui::IsWindowAppearing();
				if (appearing) {
					ImGui::SetKeyboardFocusHere();
					filter.clear();
					settle = 3;
					snap = true;
				}
				ImGui::SetNextItemWidth(-FLT_MIN);
				const bool enter = ImGui::InputTextWithHint("##filter", "Filter by name", &filter, ImGuiInputTextFlags_EnterReturnsTrue);
				if (ImGui::IsItemDeactivated() && ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
					ImGui::CloseCurrentPopup();
				}
				const auto& t = w::Th();
				bool        first = true;
				// The rows scroll under the filter, which stays in sight.
				ImGui::Dummy(ImVec2(0.0f, gapH));
				ImGui::BeginChild("rows", ImVec2(0.0f, rowsH));
				for (const auto& c : _categories) {
					if (!filter.empty() && !IContains(c.id, filter) && !IContains(c.name, filter)) {
						continue;
					}
					const auto pattern = c.match.Empty() ? c.id + ".*" : c.id;
					if (enter && first) {
						_samplePattern = pattern;
						ImGui::CloseCurrentPopup();
					}
					first = false;
					ImGui::PushID(pattern.c_str());
					const ImVec2 p = ImGui::GetCursorScreenPos();
					const bool   chosen = pattern == _samplePattern;
					if (ImGui::Selectable("##row", chosen, 0, ImVec2(0.0f, ImGui::GetTextLineHeight()))) {
						_samplePattern = pattern;
					}
					if (chosen && settle > 0 && filter.empty()) {
						ImGui::SetScrollHereY(0.5f);
					}
					ImDrawList*       dl = ImGui::GetWindowDrawList();
					const float       right = ImGui::GetWindowPos().x + ImGui::GetWindowContentRegionMax().x;
					const float       nameX = p.x + static_cast<float>(core::CategoryDepth(c.id) - 1) * 12.0f * t.scale;
					const std::string name = CategoryText(pattern);
					dl->AddText(ImVec2(nameX, p.y), t.text, name.c_str());
					const float idW = ImGui::CalcTextSize(pattern.c_str()).x;
					if (nameX + ImGui::CalcTextSize(name.c_str()).x + 16.0f * t.scale < right - idW) {
						dl->AddText(ImVec2(right - idW, p.y), t.disabled, pattern.c_str());
					}
					ImGui::PopID();
				}
				if (first) {
					w::Muted("Nothing matches");
				}
				// Centred on the current choice, the list would start on a part of a row: once settled, whole rows.
				if (snap && settle == 0) {
					const float pitch = ImGui::GetTextLineHeightWithSpacing();
					ImGui::SetScrollY(std::round(ImGui::GetScrollY() / pitch) * pitch);
					snap = false;
				}
				ImGui::EndChild();
				settle = std::max(settle - 1, 0);
				w::EndCombo();
			}
			w::Tip(_samplePattern.c_str());
		}
		ImGui::SameLine();  // framed controls: parted by the item spacing
		// The run time is the tip's: it says nothing about where items go.
		const std::string runTip = _preview ? std::format("Run the planner again ({} ms)\nItems, then categories, then the master; displays last", _preview->ms) :
		                                      std::string("Run the planner again");
		if (w::Button("Run again", runTip.c_str(), "R")) {
			RunPreview(*_cell);
		}
		// Colours stay in the viewport's toolbar (C / V): one place per action, and the row keeps room for the filter.
	}

	void EditorApp::DrawPreview(OpenCell& a_cell)
	{
		LoadCategories();
		// The drawer's lines of text start on the 16 px keyline with the table's first column and the status row.
		const float inset = w::Th().pad;
		if (!_categorySet) {
			ImGui::Indent(inset);
			w::MutedWrapped("No Dova Stash categories found (Data/SKSE/Plugins/DovaStash/Categories). Enable Dova Stash in this MO2 profile.");
			ImGui::Unindent(inset);
			return;
		}
		// The tab row has no room for the sample picker and Run again (DrawDrawer): they open the body, on the keyline,
		// and the summary's head follows them on their line when it fits, so the table keeps its rows.
		const bool below = _previewControlsBelow;
		const auto controls = [&] {
			if (below) {
				DrawPreviewControls(a_cell);
			}
		};
		const bool stale = !_preview || _preview->cell != &a_cell || _preview->json != a_cell.json || _preview->kind != _sampleKind || _preview->pattern != _samplePattern;
		if (stale) {
			RunPreview(a_cell);  // fast: the planner over a few hundred (or thousand) stacks
		}
		if (!_preview || _preview->cell != &a_cell) {
			ImGui::Indent(inset);
			controls();
			w::Muted("Running...");
			ImGui::Unindent(inset);
			return;
		}
		const auto&  p = *_preview;
		std::int32_t copies = 0;
		for (const auto& i : p.items) {
			copies += i.count;
		}
		const auto empty = std::ranges::count_if(p.result.byContainer, [](const core::PreviewContainer& c) { return !c.master && c.items.empty(); });
		if (p.items.empty()) {
			ImGui::Indent(inset);
			controls();
			w::Coloured(w::Kind::Warn, "The sample is empty: no item of the loaded plugins is in that category");
			ImGui::Unindent(inset);
			return;
		}
		ImGui::Indent(inset);
		const std::string head = std::format("{} items in {} stacks:", copies, p.items.size());
		const std::string breakdown =
			std::format("{} by category or item · {} to the master · {} on displays", p.result.toContainers, p.result.toMaster, p.result.onDisplays.size());
		// The Role list's word for "by category or item", when the whole breakdown does not fit its line (150 % text).
		const std::string brief = std::format("{} sorted · {} to the master · {} on displays", p.result.toContainers, p.result.toMaster, p.result.onDisplays.size());
		// The coloured segments after it: containers, not items (the unit is said, since the rest of the line counts items).
		std::vector<std::pair<w::Kind, std::string>> segments;
		if (empty > 0) {
			segments.emplace_back(w::Kind::Warn, empty == 1 ? std::string("1 container receives nothing") : std::format("{} containers receive nothing", empty));
		}
		if (!p.result.noDestination.empty()) {
			segments.emplace_back(w::Kind::Error, std::format("{} stacks have nowhere to go (no master)", p.result.noDestination.size()));
		} else if (!a_cell.layout.master) {
			segments.emplace_back(w::Kind::Error, "no master: what no container takes stays with the player");
		}
		const float avail = ImGui::GetContentRegionAvail().x;
		const float dot = w::TextWidth(" · ");
		const auto  restWidth = [&](const std::string& a_breakdown) {
			float width = w::TextWidth(a_breakdown.c_str());
			for (const auto& [kind, text] : segments) {
				width += dot + w::TextWidth(text.c_str());
			}
			return width;
		};
		const float headW = w::TextWidth(head.c_str());
		bool        oneLine = false;
		if (below) {
			const float from = ImGui::GetCursorScreenPos().x;
			DrawPreviewControls(a_cell);
			const float gap = 2.0f * w::Th().pad;
			if (avail - (ImGui::GetItemRectMax().x - from) - gap >= headW) {
				ImGui::SameLine(0.0f, gap);
				ImGui::AlignTextToFramePadding();
				ImGui::TextUnformatted(head.c_str());
			} else {
				ImGui::TextUnformatted(head.c_str());
			}
		} else {
			oneLine = headW + w::TextWidth(" ") + restWidth(breakdown) <= avail;
			ImGui::TextUnformatted(head.c_str());
		}
		float used = 0.0f;  // the width taken on the breakdown's line (when it has its own)
		if (oneLine) {
			ImGui::SameLine(0.0f, 0.0f);  // one text space after the colon, like the spaces around each dot
			w::Muted((" " + breakdown).c_str());
		} else {
			// Too narrow for one line: the breakdown under the head, in the brief words when that keeps it one line.
			const bool full = restWidth(breakdown) <= avail || restWidth(brief) > avail;
			const auto& text = full ? breakdown : brief;
			used = w::TextWidth(text.c_str());
			if (used <= avail) {
				w::Muted(text.c_str());
			} else {
				w::MutedWrapped(text.c_str());
				used = avail;
			}
			if (!full) {
				w::Tip(breakdown.c_str());
			}
		}
		// The coloured segments continue the muted line with no item gap: the separator is spaced by text spaces,
		// the same gap as the dots inside the muted segment. One that does not fit starts a line of its own, no dot.
		// "N containers receive nothing" is a link: it lists them (the Fill funnel's Receives nothing).
		const auto showNothing = [&] {
			auto& view = Table(DrawerTab::Preview);
			view.quick = (view.quick & ~0x7u) | 0x1u;  // the Fill column: Receives nothing alone (Tables.cpp kPreviewQuick)
		};
		for (const auto& [kind, text] : segments) {
			const float sw = w::TextWidth(text.c_str());
			const bool  link = kind == w::Kind::Warn;
			if (oneLine || used + dot + sw <= avail) {
				ImGui::SameLine(0.0f, 0.0f);
				if (link) {
					w::Muted(" · ");
					ImGui::SameLine(0.0f, 0.0f);
					if (w::LinkButton(text.c_str())) {
						showNothing();
					}
					w::Tip("List them (Fill: Receives nothing)");
				} else {
					w::Coloured(kind, (" · " + text).c_str());
				}
				used += dot + sw;
			} else {
				if (link) {
					if (w::LinkButton(text.c_str())) {
						showNothing();
					}
					w::Tip("List them (Fill: Receives nothing)");
				} else {
					w::ColouredWrapped(kind, text.c_str());
				}
				used = std::min(sw, avail);
			}
		}
		ImGui::Unindent(inset);

		std::int32_t maxTotal = 1;
		for (const auto& c : p.result.byContainer) {
			maxTotal = std::max(maxTotal, c.total);
		}
		// The table's own order: the master first, then by items. A sort (any column, ui/Tables.h) starts from it.
		std::vector<const core::PreviewContainer*> order;
		for (const auto& c : p.result.byContainer) {
			order.push_back(&c);
		}
		std::ranges::stable_sort(order, [](const core::PreviewContainer* a, const core::PreviewContainer* b) {
			if (a->master != b->master) {
				return a->master;
			}
			return a->total > b->total;
		});
		auto&                 view = Table(DrawerTab::Preview);
		std::vector<TableRow> rows;
		// A row is keyed by its reference index (another cell's: a negative one of its own), as the other tables, so the
		// selected row a rerun moves is still known as the selection (HoldSelectedRow).
		std::unordered_map<int, std::size_t> orderOf;
		for (std::size_t k = 0; k < order.size(); ++k) {
			const auto* c = order[k];
			const auto  it = p.refIndex.find(c->ref);
			const int   index = it == p.refIndex.end() ? -1 : it->second;
			// The name the other panels use (detail::RefLabel: the template's landmark label first).
			// One in another area of the home (the master, seen from the grounds): its name there, never the bare form ref.
			const std::string name =
				index >= 0 ? detail::RefLabel(a_cell.layout, c->ref, RefName(a_cell.info.refs[static_cast<std::size_t>(index)])) : HomeRefName(a_cell, c->ref);
			TableRow row;
			row.index = index >= 0 ? index : -2 - static_cast<int>(k);
			orderOf[row.index] = k;
			row.cells.resize(5);  // [4]: not a column; the category ids, for the filter
			row.cells[0].text = c->master ? name + " master" : name;  // drawn as the name and a muted "master"; the filter finds the word
			// Fill: by its colour (nothing, a few, many, the master), then by items.
			const int level = c->master ? 3 : c->total == 0 ? 0 : c->total >= kHeavyAt ? 2 : 1;
			row.cells[1].number = level * 1e7 + c->total;
			row.cells[2] = { std::to_string(c->total), static_cast<double>(c->total) };
			if (c->items.empty()) {
				const auto* b = a_cell.layout.FindContainer(c->ref);
				const auto  won = p.wonBy.find(c->ref);
				row.cells[3] = Grouped(c->master                                        ? "nothing falls to the master"
				                       : b && b->categories.empty() && b->forms.empty() ? "nothing: no categories (give it some, or set it Off-limits)"
				                       : won != p.wonBy.end()                           ? std::format("nothing: its items go to {} first", PreviewName(a_cell, won->second))
				                                                                        : p.displaysFirst.contains(c->ref)               ? std::string("nothing: its items go on the displays first")
				                                                                        : std::string("nothing of the sample is in its categories"),
					1);
			} else {
				std::vector<std::pair<std::string, std::int32_t>> per(c->perCategory.begin(), c->perCategory.end());
				std::ranges::sort(per, [](const auto& a, const auto& b) { return a.second > b.second; });
				// One category: its name alone (the Items column has its count). Two or more: each with its share.
				for (const auto& [cat, n] : per) {
					const std::string label = cat.empty() ? "no category" : CategoryText(cat);
					row.cells[3].text += per.size() == 1 ? label : std::format("{}{} {}", row.cells[3].text.empty() ? "" : ", ", label, n);
					row.cells[4].text += (row.cells[4].text.empty() ? "" : ", ") + cat;
				}
			}
			row.tags = c->master ? kPreviewMaster : c->items.empty() ? kPreviewNothing : kPreviewItems;
			rows.push_back(std::move(row));
		}
		// A narrow drawer (as the Containers table's, under 40 font sizes) gives the fill bar less and the name more.
		const bool narrow = ImGui::GetContentRegionAvail().x < 40.0f * ImGui::GetFontSize();
		if (BeginDrawerTable(DrawerTable::Preview, "preview", 4, ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_ScrollY | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_NoBordersInBody | ImGuiTableFlags_PadOuterX | ImGuiTableFlags_Resizable | kSortableTable)) {
			ImGui::TableSetupScrollFreeze(0, 1);
			const auto columns = TableColumns(DrawerTable::Preview);
			ImGui::TableSetupColumn(columns[0], ImGuiTableColumnFlags_WidthStretch, narrow ? 0.45f : 0.3f);
			ImGui::TableSetupColumn(columns[1], ImGuiTableColumnFlags_WidthFixed | ImGuiTableColumnFlags_PreferSortDescending, ImGui::GetFontSize() * (narrow ? 4.0f : 7.0f));
			ImGui::TableSetupColumn(columns[2], ImGuiTableColumnFlags_WidthFixed | ImGuiTableColumnFlags_PreferSortDescending, ImGui::GetFontSize() * 3.0f);
			ImGui::TableSetupColumn(columns[3], ImGuiTableColumnFlags_WidthStretch, narrow ? 0.55f : 0.7f);
			SyncSort(view);
			FilterAndSort(view, rows, DrawerTable::Preview);
			HoldSelectedRow(view, rows, _selectedRef);  // the selected row an edit (or its undo) takes out of the filters stays, muted
			TableHeaders(DrawerTable::Preview, view, 1u << 2);  // Items: right-aligned
			for (const auto& row : rows) {
				const auto* c = order[orderOf[row.index]];
				const auto  it = p.refIndex.find(c->ref);
				const int   index = it == p.refIndex.end() ? -1 : it->second;
				ImGui::TableNextRow();
				ImGui::TableNextColumn();
				ImGui::PushID(c->ref.ToString().c_str());
				const auto colour = c->master ? kFillMaster : c->total == 0 ? kFillEmpty : c->total >= kHeavyAt ? kFillHeavy : kFillLight;
				const bool textColour = row.held || (c->total == 0 && !c->master);
				if (textColour) {
					ImGui::PushStyleColor(ImGuiCol_Text, row.held ? w::Th().muted : w::Th().warn);
				}
				const std::string_view shown = c->master ? std::string_view(row.cells[0].text).substr(0, row.cells[0].text.size() - 7) : std::string_view(row.cells[0].text);
				// The Containers table's row: the kind icon, then the name (a container of another cell keeps the
				// icon's room, so the names share one keyline).
				// A container of another cell of the home has its icon too, from that cell as read for the checks.
				const home::PlacedRef* placed = index >= 0 ? &a_cell.info.refs[static_cast<std::size_t>(index)] : nullptr;
				for (std::size_t k = 0; !placed && k < a_cell.homeCells.size(); ++k) {
					for (const auto& r : a_cell.homeCells[k].refs) {
						if (a_cell.lo->ToFormRef(r.key) == c->ref) {
							placed = &r;
							break;
						}
					}
				}
				// Else from the home's draft, which has read every cell: the icon, and the cell a double-click opens (as the
				// Doors tab does), named as the Doors tab names it ("Grounds").
				std::optional<esp::FormKey> otherCell;
				if (index < 0 && _cellDraft >= 0 && _homes && static_cast<std::size_t>(_cellDraft) < _homes->entries.size()) {
					if (const auto* d = _homes->entries[static_cast<std::size_t>(_cellDraft)].draft.get()) {
						for (const auto& cell : d->cells) {
							for (const auto& r : cell.refs) {
								if (!otherCell && _homes->lo->ToFormRef(r.key) == c->ref) {
									placed = placed ? placed : &r;
									otherCell = cell.key;
								}
							}
						}
					}
				}
				// Read on hover only (a job may be reading the load order): the area's label, else its place name.
				const auto otherName = [&]() -> std::string {
					const auto ref = _homes->lo->ToFormRef(*otherCell);
					const auto area = std::ranges::find_if(a_cell.layout.cells, [&](const core::HomeCell& h) { return h.cell == ref; });
					return area != a_cell.layout.cells.end() && !area->label.empty() ? area->label : Busy() ? std::string("that cell") : home::PlaceName(*_homes->lo, *otherCell);
				};
				if (placed) {
					w::IconInline(detail::IconOf(*placed), w::Th().muted);
				} else {
					ImGui::Dummy(ImVec2(w::Th().iconSize, ImGui::GetTextLineHeight()));
				}
				ImGui::SameLine(0.0f, w::Th().gap);
				// Cut with "..." at the column's edge, as the other tables; the master's word keeps its room. A cut name has
				// the whole of it on hover.
				const float nameRoom = ImGui::GetContentRegionAvail().x - (c->master ? ImGui::CalcTextSize("master").x + w::Th().gap : 0.0f);
				const bool  nameCut = ImGui::CalcTextSize(std::string(shown).c_str()).x > nameRoom + 0.5f;
				if (RowSelectable(std::string(shown).c_str(), index >= 0 && IsSelected(index), ImGuiSelectableFlags_SpanAllColumns | ImGuiSelectableFlags_AllowDoubleClick,
						c->master ? "master" : nullptr)) {
					if (index >= 0) {
						TableRowClick(index);
					} else if (otherCell && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left) && !Busy()) {
						_pendingSelect = c->ref.ToString();  // selected once its cell is open
						OpenCellAsync(_homes->lo, *otherCell, true, true);
					}
				}
				if (textColour) {
					ImGui::PopStyleColor();
				}
				if (row.held) {
					w::Tip("No longer matches the filter: it stays while it is selected");
				} else if (index < 0 && ImGui::IsItemHovered()) {
					const std::string where = otherCell ? std::format("Double-click: open {} to see it", otherName()) : std::string("In another cell of the home: open that cell to see it");
					w::Tip(nameCut ? (std::string(shown) + "\n" + where).c_str() : where.c_str());
				} else if (index >= 0 && nameCut) {
					w::Tip(std::string(shown).c_str());
				}
				ImGui::PopID();
				ImGui::TableNextColumn();
				const ImVec2 pos = ImGui::GetCursorScreenPos();
				const float  wdt = ImGui::GetContentRegionAvail().x;
				const float  h = std::round(12.0f * w::Th().scale);  // whole pixels, centred on the line
				const float  y0 = pos.y + std::floor((ImGui::GetTextLineHeight() - h) * 0.5f);
				ImGui::GetWindowDrawList()->AddRectFilled(ImVec2(pos.x, y0), ImVec2(pos.x + wdt, y0 + h), w::Th().line, w::Th().radius);  // not bg3: a hovered row keeps its track
				// Nothing: the track alone (a zero-width rounded rect still draws its corner arcs).
				if (c->total > 0) {
					ImGui::GetWindowDrawList()->AddRectFilled(ImVec2(pos.x, y0),
						ImVec2(pos.x + std::max(wdt * static_cast<float>(c->total) / static_cast<float>(maxTotal), 3.0f), y0 + h), colour, w::Th().radius);
				}
				ImGui::Dummy(ImVec2(wdt, ImGui::GetTextLineHeight()));
				ImGui::TableNextColumn();
				RightText(row.cells[2].text.c_str());
				ImGui::TableNextColumn();
				if (c->items.empty()) {
					CellText(row.cells[3].text.c_str(), w::Th().muted);
					if (ImGui::CalcTextSize(row.cells[3].text.c_str()).x > ImGui::GetItemRectSize().x + 0.5f) {
						w::Tip(row.cells[3].text.c_str());  // only when the cell cuts it: never the cell's words again
					}
				} else {
					CellText(row.cells[3].text.c_str(), w::Th().text);
					if (ImGui::BeginItemTooltip()) {
						// Under one heading per category (or per reason, for items with none), in the order they come; 20 lines
						// at the most, then how many more. The heading says the category once, not on every line.
						ImGui::PushTextWrapPos(ImGui::GetFontSize() * 28.0f);
						std::vector<std::pair<std::string, std::vector<std::size_t>>> groups;
						for (std::size_t k = 0; k < c->items.size(); ++k) {
							const auto& e = c->items[k];
							auto        heading = e.category.empty() ? std::string(core::DestinationReasonName(e.reason)) : CategoryText(e.category);
							auto        g = std::ranges::find_if(groups, [&](const auto& a_g) { return a_g.first == heading; });
							if (g == groups.end()) {
								groups.push_back({ std::move(heading), {} });
								g = groups.end() - 1;
							}
							g->second.push_back(k);
						}
						std::size_t lines = 0, shownItems = 0;
						for (const auto& [heading, items] : groups) {
							if (lines >= 20) {
								break;
							}
							w::Muted(heading.c_str());
							++lines;
							for (const auto k : items) {
								if (lines >= 20) {
									break;
								}
								const auto& e = c->items[k];
								ImGui::Text("  %s x%d", p.items[e.item].name.c_str(), e.count);
								++lines;
								++shownItems;
							}
						}
						if (shownItems < c->items.size()) {
							w::Muted(std::format("+{} more", c->items.size() - shownItems).c_str());
						}
						ImGui::PopTextWrapPos();
						ImGui::EndTooltip();
					}
				}
			}
			if (view.total > 0 && view.shown == 0) {
				ImGui::TableNextRow();
				ImGui::TableNextColumn();
				w::Muted("No row matches the filter");
			}
			ImGui::EndTable();
		}
	}
	void EditorApp::DrawPreviewDetails(OpenCell& a_cell, int a_index)
	{
		if (!_preview || _preview->cell != &a_cell) {
			return;
		}
		// An edit since the last run (a category given in this panel, with the drawer on another tab): run it again,
		// so this never shows where the items went before the edit.
		if (_preview->json != a_cell.json || _preview->kind != _sampleKind || _preview->pattern != _samplePattern) {
			RunPreview(a_cell);
			if (!_preview || _preview->cell != &a_cell) {
				return;
			}
		}
		const auto& r = a_cell.info.refs[static_cast<std::size_t>(a_index)];
		const auto  ref = a_cell.lo->ToFormRef(r.key);
		const auto* c = _preview->result.Find(ref);
		std::vector<std::size_t> shown;
		for (const auto& d : _preview->result.onDisplays) {
			if (d.ref == ref) {
				shown.push_back(d.item);
			}
		}
		if (!c && shown.empty()) {
			return;
		}
		w::SectionHead("Where its items go");
		for (const auto i : shown) {
			ImGui::BulletText("on display: %s", _preview->items[i].name.c_str());
		}
		if (!c) {
			return;
		}
		if (c->items.empty()) {
			w::Coloured(w::Kind::Warn, c->master ? "Nothing falls to the master" : "Nothing from this sample");
			if (const auto won = _preview->wonBy.find(ref); won != _preview->wonBy.end()) {
				// Its categories' items are in the sample: another container takes them first. The link selects it.
				const auto other = _preview->refIndex.find(won->second);
				w::Muted("Its items go to");
				ImGui::SameLine(0.0f, w::TextWidth(" "));
				const std::string name = PreviewName(a_cell, won->second);
				if (other != _preview->refIndex.end() && other->second >= 0) {
					if (w::LinkButton(name.c_str())) {
						Select(other->second, true);
					}
					w::Tip("Select it");
				} else {
					ImGui::TextUnformatted(name.c_str());
				}
				ImGui::SameLine(0.0f, w::TextWidth(" "));
				w::Muted("first");
			} else if (_preview->displaysFirst.contains(ref)) {
				w::Muted("Its items go on the displays first");
			}
			return;
		}
		ImGui::Text("%d items%s", c->total, c->master ? " with no other place" : "");
		std::vector<std::pair<std::string, std::int32_t>> per(c->perCategory.begin(), c->perCategory.end());
		std::ranges::sort(per, [](const auto& a, const auto& b) { return a.second > b.second; });
		for (const auto& [cat, n] : per) {
			w::Swatch(CategoryColour(cat), cat.empty() ? "No category" : CategoryText(cat).c_str());
			w::Tip(cat.empty() ? "Not sorted by any category" : cat.c_str());
			ImGui::SameLine();
			w::Muted(std::to_string(n).c_str());
		}
		w::Spacer();
		for (std::size_t k = 0; k < c->items.size() && k < 40; ++k) {
			const auto& e = c->items[k];
			ImGui::TextWrapped("%s x%d", _preview->items[e.item].name.c_str(), e.count);
		}
		if (c->items.size() > 40) {
			w::Muted(std::format("... {} more", c->items.size() - 40).c_str());
		}
	}
}
