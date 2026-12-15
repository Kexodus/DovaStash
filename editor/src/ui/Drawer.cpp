// The bottom drawer (docs/EDITOR-UX.md §2.5): Containers · Displays · Doors · Where items go, the wide tables.
// Rows select the same object as the view (Ctrl adds, a double click frames it); on the Doors tab a double click
// opens the cell a door leads to, and the tick joins that cell to the home. Collapsed it is its tab row; drag the top edge to resize.
// Every table sorts by any column (Shift+click adds one), filters from its column headers and has a filter box (ui/Tables.h);
// rows keep their reference's index, so selection works on the filtered, sorted list.

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdint>
#include <format>
#include <initializer_list>
#include <unordered_map>

#include <imgui.h>
#include <imgui_internal.h>

#include "Util.h"
#include "ui/App.h"
#include "ui/Common.h"

namespace dova::editor::ui
{
	using namespace detail;

	void EditorApp::DrawDrawer()
	{
		const auto& t = w::Th();
		if (!_cell) {
			return;
		}
		auto&       c = *_cell;
		const bool  open = _state.ui.drawerOpen;
		const auto  W = ImGui::GetContentRegionAvail().x;
		ImGui::PushStyleColor(ImGuiCol_ChildBg, t.bg1);
		ImGui::BeginChild("drawer", ImVec2(W, 0), ImGuiChildFlags_None, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
		ImGui::PopStyleColor();
		if (open) {
			// The height is kept as a fraction of the window's (App.cpp); dragged in pixels.
			float px = std::clamp(_state.ui.drawerHeight * _layoutH, _drawerMinH, _drawerMaxH);
			if (w::SplitterTop("drawersplit", px, _drawerMinH, _drawerMaxH)) {
				_state.ui.drawerHeight = px / _layoutH;
			}
		} else {
			const ImVec2 p = ImGui::GetCursorScreenPos();
			ImGui::GetWindowDrawList()->AddLine(p, ImVec2(p.x + W, p.y), t.line);
		}
		// The tab row: a tab opens the drawer on it, the active one folds it. That fold waits out the double-click
		// time: folding at once would move the tab row down, and a double click (on any tab) keeps the drawer open.
		const ImGuiIO& io = ImGui::GetIO();
		if (_drawerFoldAt >= 0.0) {
			if (io.MouseClicked[ImGuiMouseButton_Left] && io.MouseClickedCount[ImGuiMouseButton_Left] >= 2) {
				_drawerFoldAt = -1.0;
			} else if (ImGui::GetTime() >= _drawerFoldAt) {
				_drawerFoldAt = -1.0;
				_state.ui.drawerOpen = false;
			}
		}
		// The rows of this cell, and of them the usable ones (home::UsableContainer, the rail's count); the rest go in the tooltip.
		int containers = 0, displays = 0, usable = 0, usableDisplays = 0;
		for (const auto& r : c.info.refs) {
			containers += r.IsContainer() && !r.display ? 1 : 0;
			displays += r.display ? 1 : 0;
			usable += home::UsableContainer(r) ? 1 : 0;
			usableDisplays += home::UsableDisplay(r) ? 1 : 0;
		}
		// A home of more than one cell: the home's usable ones (the rail's number) go in the tooltip, "252 here · 253 in the home";
		// the tab shows this cell's count alone, so "N of M" in the tab row stays the filter bar's (shown of total).
		const auto* homeEntry = HomeEntryFor(c);
		const auto  homeStorage = homeEntry && !homeEntry->extra.empty() ? HomeStorageFor(c) : std::nullopt;
		// Doors: one per place they lead to, as the table's rows (DrawDoors), not every door.
		int places = 0;
		for (std::size_t i = 0; i < c.info.doors.size(); ++i) {
			const auto& d = c.info.doors[i];
			places += std::none_of(c.info.doors.begin(), c.info.doors.begin() + static_cast<std::ptrdiff_t>(i), [&](const auto& o) {
				return d.destinationCell ? o.destinationCell == d.destinationCell : (!o.destinationCell && o.destinationLabel == d.destinationLabel);
			}) ? 1 : 0;
		}
		static constexpr const char* labels[] = { "Containers", "Displays", "Doors", "Where items go" };
		const int                    counts[] = { usable, usableDisplays, places, -1 };
		const int                    inHome[] = { homeStorage ? homeStorage->containers : -1, homeStorage ? homeStorage->displays : -1, -1, -1 };
		auto                         tipFor = [&](int a_usable, int a_all, int a_home, const char* a_why) {
            std::string tip = a_home >= 0 && a_home != a_usable ? std::format("{} here · {} in the home", a_usable, a_home) : std::string{};
            if (a_all > a_usable) {
                tip += std::format("{}{} more in this cell {}", tip.empty() ? "" : "\n", a_all - a_usable, a_why);
            }
            return tip;
		};
		const std::string tips[] = { tipFor(usable, containers, inHome[0], "respawn, are owned or go with an upgrade"), tipFor(usableDisplays, displays, inHome[1], "go with an upgrade") };
		ImGui::SetCursorPosX(t.pad);
		// At high zoom keep the filter and fold controls reachable. The combo opens above a folded drawer.
		const float b = t.toolbarH - 4.0f * t.scale;
		const float tabRoom = W - b - w::PopoverWidth("", w::Icon::Search) - 5.0f * t.pad - ImGui::GetStyle().ItemSpacing.x;
		float tabs = 6.0f * t.scale;
		for (int i = 0; i < 4; ++i) {
			tabs += w::TabWidth(labels[i], counts[i]);
		}
		const bool picker = tabs > tabRoom;
		if (picker) {
			const int current = static_cast<int>(_drawerTab);
			auto name = [&](int i) { return counts[i] < 0 ? std::string(labels[i]) : std::format("{}  {}", labels[i], counts[i]); };
			const auto selected = name(current);
			const float reserve = 4.0f * t.pad;
			const float pickerWidth = std::clamp(tabRoom, t.inputH, 160.0f * t.scale);
			ImGui::SetNextItemWidth(pickerWidth);
			const char* caption = w::TextWidth(selected.c_str()) + reserve <= pickerWidth ? selected.c_str() : labels[current];
			if (w::TextWidth(caption) + reserve > pickerWidth) {
				caption = "List";
			}
			if (w::BeginCombo("##drawer", caption)) {
				for (int i = 0; i < 4; ++i) {
					if (ImGui::Selectable(name(i).c_str(), i == current)) {
						_drawerTab = static_cast<DrawerTab>(i);
						_state.ui.drawerOpen = true;
						_drawerFoldAt = -1.0;
						if (!open) {
							w::LayoutClicked();
						}
					}
					if (i < 2 && !tips[i].empty()) {
						w::Tip(tips[i].c_str());
					}
				}
				w::EndCombo();
			}
			w::Tip(selected.c_str());
		}
		for (int i = 0; !picker && i < 4; ++i) {
			if (i > 0) {
				ImGui::SameLine(0.0f, 2.0f * t.scale);
			}
			const bool active = static_cast<int>(_drawerTab) == i;
			if (w::TabButton(labels[i], active && open, counts[i], i < 2 && !tips[i].empty() ? tips[i].c_str() : nullptr)) {
				const bool second = io.MouseReleased[ImGuiMouseButton_Left] && io.MouseClickedLastCount[ImGuiMouseButton_Left] >= 2;
				if (!(active && open)) {
					_drawerTab = static_cast<DrawerTab>(i);
					_state.ui.drawerOpen = true;
					if (!open) {
						w::LayoutClicked();  // the tab row moves up
					}
					_drawerFoldAt = -1.0;
				} else if (!second && _drawerFoldAt < 0.0) {
					_drawerFoldAt = io.MouseClickedTime[ImGuiMouseButton_Left] + static_cast<double>(io.MouseDoubleClickTime);
				}
			}
		}
		// The sample picker and Run again, then the chevron: short of that (150 % text, a narrow window) they open the
		// tab's body instead, so neither they nor the chevron are cut at the drawer's edge. Worked out on every tab (where
		// they would start after the tab row): the drawer's least height keeps their room whichever tab is open.
		{
			const float fs = ImGui::GetFontSize();
			// The filter bar keeps at least 140 px beside them, or they go below (a box squeezed to nothing filters nothing).
			const float need = fs * (_sampleKind == 1 ? 21.0f : 11.0f) + w::TextWidth("Run again") + 2.0f * t.pad + b + 140.0f * t.scale + 2.0f * t.pad;
			const float at = ImGui::GetItemRectMax().x - ImGui::GetWindowPos().x + 3.0f * t.pad;  // SameLine(0, 3 pad)'s x
			_previewControlsWouldWrap = W - at - 3.0f * t.pad < need;
		}
		_previewControlsBelow = false;
		if (open && _drawerTab == DrawerTab::Preview) {
			ImGui::SameLine(0.0f, 3.0f * t.pad);
			const float fs = ImGui::GetFontSize();
			const float need = fs * (_sampleKind == 1 ? 21.0f : 11.0f) + w::TextWidth("Run again") + 2.0f * t.pad + b + 140.0f * t.scale + 2.0f * t.pad;
			_previewControlsBelow = W - ImGui::GetCursorPosX() - 3.0f * t.pad < need;
			if (!_previewControlsBelow) {
				DrawPreviewControls(c);
			}
		}
		if (open) {
			// The table's filter at the right, before the chevron: "N of M" and the box (the filters are in the headers).
			const auto table = static_cast<DrawerTable>(_drawerTab);
			auto&      view = Table(_drawerTab);
			ImGui::SameLine();
			const float from = ImGui::GetCursorPosX() + 2.0f * t.pad;
			const float end = W - b - 2.0f * t.pad;
			ImGui::SetCursorPosX(std::max(from, end - FilterBarWidth(view, end - from)));  // the width it draws in that room
			DrawFilterBar(view, table, end - from);
		}
		ImGui::SameLine();
		ImGui::SetCursorPosX(std::max(ImGui::GetCursorPosX(), W - b - t.pad));
		if (w::IconButton("toggle", open ? w::Icon::ChevronDown : w::Icon::ChevronUp, open ? "Hide the drawer" : "Show the drawer", "Ctrl+2")) {
			_state.ui.drawerOpen = !open;
			_drawerFoldAt = -1.0;
			w::LayoutClicked();  // the chevron moves with the tab row
		}
		if (open) {
			w::BeginPadded("drawerbody", ImVec2(0, 0), ImGuiWindowFlags_NoScrollbar);
			switch (_drawerTab) {
			case DrawerTab::Containers:
				DrawContainers(c);
				break;
			case DrawerTab::Displays:
				DrawDisplays(c);
				break;
			case DrawerTab::Doors:
				DrawDoors(c);
				break;
			case DrawerTab::Preview:
				DrawPreview(c);
				break;
			}
			w::EndPadded();
		}
		ImGui::EndChild();
	}

	void EditorApp::TableRowClick(int a_index)
	{
		const bool twice = ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left);
		if (ImGui::GetIO().KeyCtrl) {
			ToggleMulti(a_index);
		} else {
			SelectInView(a_index, twice);
		}
	}

	namespace
	{
		// Rows parted by hairlines, no bands (EDITOR-UX.md §3.5); column rules only in the header, so none run below the last row.
		// The outer cells keep their padding too, so the first column starts 8 px inside the band and the last ends 8 px short.
		// Hideable: a narrow drawer drops Reference and Notes (NarrowColumns); the header's menu can hide any but the first.
		constexpr ImGuiTableFlags kTableFlags = ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_ScrollY | ImGuiTableFlags_BordersInnerV |
		                                        ImGuiTableFlags_NoBordersInBody | ImGuiTableFlags_PadOuterX | ImGuiTableFlags_Hideable | kSortableTable;
		constexpr std::uint32_t   kHeightColumn = 1u << 4;  // Containers and Displays: "Height (m)", right-aligned

		// The columns of a drawer table (ui/Tables.h names them); `a_setup` gives a column its flags and width.
		template <class F>
		void SetupColumns(DrawerTable a_table, F&& a_setup)
		{
			ImGui::TableSetupScrollFreeze(0, 1);
			int n = 0;
			for (const char* name : TableColumns(a_table)) {
				ImGuiTableColumnFlags flags = ImGuiTableColumnFlags_None;
				float                 width = 0.0f;
				a_setup(n, flags, width);
				if (n++ == 0) {
					flags |= ImGuiTableColumnFlags_NoHide;  // the name: what the row is
				}
				ImGui::TableSetupColumn(name, flags, width);
			}
		}

		// Under 40 font sizes (a narrow window, 150 % text) the fixed columns would leave the name and the role "...":
		// `a_columns` (Reference, Notes) go, the row's tooltip keeps the reference. Each width change hands them back,
		// so a column hidden from the header's menu stays hidden while the width holds. Measure before BeginTable.
		bool NarrowDrawer() { return ImGui::GetContentRegionAvail().x < 40.0f * ImGui::GetFontSize(); }
		void NarrowColumns(TableView& a_view, bool a_narrow, std::initializer_list<int> a_columns)
		{
			if (a_narrow || a_view.narrow) {
				for (const int c : a_columns) {
					ImGui::TableSetColumnEnabled(c, !a_narrow);
				}
			}
			a_view.narrow = a_narrow;
		}

		// A value in a role-like column: group -1 in accent (the master), 1 muted (ignored, not listed), else text.
		void RoleText(const TableCell& a_cell)
		{
			const auto& t = w::Th();
			CellText(a_cell.text.c_str(), a_cell.group < 0 ? w::Colour(w::Kind::Accent) : a_cell.group > 0 ? t.muted : t.text);
		}

		// Metres above the cell's floor (detail::FloorOf: 0 is its lowest containers), not the world's height: a floor
		// of a tower reads 4.3, not -0.9; the Draft panel's "· 4.3 m" is the same number. Far out of the home (a mod
		// parked it there): no number, the Notes say so.
		TableCell Height(const home::PlacedRef& a_ref, const Floor& a_floor)
		{
			const auto& at = a_floor.SeenAt(a_ref);  // a container behind a front: the front's height
			const float m = a_floor.Metres(at[2]);
			if (a_floor.OutsideAt(at)) {
				return { "-", static_cast<double>(m) };
			}
			return { std::format("{:.1f}", std::abs(m) < 0.05f ? 0.0f : m), static_cast<double>(m) };
		}

		// A container's script in a word ("bookshelf"); empty: none known (Notes says "script", the name is in the tooltip).
		std::string ScriptWord(std::string_view a_script)
		{
			static constexpr std::pair<std::string_view, std::string_view> kWords[] = {
				{ "PlayerBookShelf", "bookshelf" },
				{ "defaultDisableHavokOnLoad", "no physics" },
				{ "BYOH", "Hearthfire build" },
				{ "critterspawn", "critter spawn" },
				{ "BeeHive", "beehive" },
				{ "WeaponRack", "weapon rack" },
				{ "DisplayCase", "display case" },
				{ "Mannequin", "mannequin" },
			};
			for (const auto& [prefix, word] : kWords) {
				if (a_script.size() >= prefix.size() && core::IEquals(a_script.substr(0, prefix.size()), prefix)) {
					return std::string(word);
				}
			}
			return {};
		}

		// The plugin every row's ref in `a_column` shares ("Eli_Druid Home.esp" of "Eli_Druid Home.esp|0x00000E68"), else
		// empty: then the column shows only the local ids and its header names the plugin.
		std::string SharedPlugin(const std::vector<TableRow>& a_rows, std::size_t a_column)
		{
			std::string_view plugin;
			for (const auto& r : a_rows) {
				const std::string_view ref = a_column < r.cells.size() ? std::string_view(r.cells[a_column].text) : std::string_view{};
				const auto             bar = ref.find('|');
				if (bar == std::string_view::npos || (!plugin.empty() && !core::IEquals(plugin, ref.substr(0, bar)))) {
					return {};
				}
				plugin = ref.substr(0, bar);
			}
			return std::string(plugin);
		}

		// A ref in a table: mono, muted (the quietest column), the local id alone when the plugin is the header's. A
		// column narrower than the text keeps its end (the id) and starts with "…". The row's text keeps the full ref
		// (the filter box searches it).
		void RefCell(const std::string& a_ref, bool a_local)
		{
			std::string_view shown(a_ref);
			if (const auto bar = shown.find('|'); a_local && bar != std::string_view::npos) {
				shown.remove_prefix(bar + 1);
			}
			ImFont*     font = w::FontOf(w::Font::Mono);
			const float avail = ImGui::GetContentRegionAvail().x;
			const auto  width = [&](std::string_view a_s) { return font->CalcTextSizeA(font->LegacySize, FLT_MAX, 0.0f, a_s.data(), a_s.data() + a_s.size()).x; };
			std::string text(shown);
			if (avail > 0.0f && width(shown) > avail) {
				constexpr std::string_view kDots = "\xE2\x80\xA6";  // …
				while (shown.size() > 1 && width(kDots) + width(shown) > avail) {
					shown.remove_prefix(1);
				}
				text = std::string(kDots) + std::string(shown);
			}
			w::Mono(text.c_str(), w::Th().muted);
		}

		// The Reference column's fixed width: a local id in mono ("0x00000000"), with a leading "…" when the refs come
		// from several plugins (RefCell then keeps the id's end), and the cell padding.
		float RefColumnWidth(bool a_shared)
		{
			ImFont*     font = w::FontOf(w::Font::Mono);
			const char* sample = a_shared ? "0x00000000" : "\xE2\x80\xA6" "0x00000000";  // ...
			return std::round(font->CalcTextSizeA(font->LegacySize, FLT_MAX, 0.0f, sample).x) + 2.0f * ImGui::GetStyle().CellPadding.x;
		}

		// An item's name from the load order's catalog (empty: not in it, or no catalog yet). Indexed once per catalog.
		std::string ItemName(const esp::ItemCatalog* a_catalog, const core::FormRef& a_ref)
		{
			static const esp::ItemCatalog*                      indexed = nullptr;
			static std::size_t                                  indexedSize = 0;
			static std::unordered_map<std::string, std::string> names;
			if (!a_catalog) {
				return {};
			}
			if (indexed != a_catalog || indexedSize != a_catalog->items.size()) {
				names.clear();
				for (const auto& item : a_catalog->items) {
					names.emplace(core::ToLower(item.form.ToString()), item.name);
				}
				indexed = a_catalog;
				indexedSize = a_catalog->items.size();
			}
			const auto it = names.find(core::ToLower(a_ref.ToString()));
			return it == names.end() ? std::string{} : it->second;
		}

		// Rows of one name after the first get a number in the cell's order ("Mannequin", "Mannequin · 2").
		void NumberRepeats(std::vector<TableRow>& a_rows)
		{
			std::unordered_map<std::string, int> seen;
			for (auto& row : a_rows) {
				if (const int n = ++seen[row.cells[0].text]; n > 1) {
					row.cells[0].text += std::format(" · {}", n);
				}
			}
		}

		// The table has rows but the filters hide them all (maybe set in another home): what hides them, and the way back.
		// One row in the first column, drawn on the table's background channel so the line runs across the columns rather
		// than stop at the first one's edge.
		void NoMatch(TableView& a_view, DrawerTable a_table)
		{
			if (a_view.total > 0 && a_view.shown == 0) {
				ImGui::TableNextRow();
				ImGui::TableNextColumn();
				ImGui::TablePushBackgroundChannel();
				const auto what = FilterSummary(a_view, a_table);
				w::Muted(what.empty() ? "No row matches the filter" : ("No row matches: " + what).c_str());
				if (w::LinkButton("Clear the filters")) {
					ClearFilters(a_view);
				}
				ImGui::TablePopBackgroundChannel();
			}
		}

		// The column filters' bits (ui/Tables.cpp lists them).
		enum ContainerTag : std::uint32_t
		{
			kMaster = 1u << 0,
			kWithCategories = 1u << 1,
			kNoCategories = 1u << 2,
			kIgnored = 1u << 3,
			kNotListed = 1u << 4,
			kRespawning = 1u << 5
		};
		enum DisplayTag : std::uint32_t
		{
			kRack = 1u << 0,  // DisplayKind order: rack, mannequin, item (plaque), case, bookshelf
			kUsed = 1u << 5,
			kUnused = 1u << 6
		};
	}

	std::string EditorApp::CategoryText(std::string_view a_pattern) const
	{
		if (a_pattern == "*") {
			return "Everything";
		}
		const bool group = a_pattern.ends_with(".*");
		const auto id = group ? a_pattern.substr(0, a_pattern.size() - 2) : a_pattern;
		if (const auto* c = _categorySet ? _categorySet->Find(id) : nullptr; c && !c->name.empty()) {
			return group ? c->name + " (all)" : c->name;
		}
		return std::string(a_pattern);
	}

	std::string EditorApp::CategoryTexts(const std::vector<std::string>& a_patterns) const
	{
		std::string out;
		for (const auto& p : a_patterns) {
			out += (out.empty() ? "" : ", ") + CategoryText(p);
		}
		return out;
	}

	void EditorApp::DrawContainers(OpenCell& a_cell)
	{
		auto& view = Table(DrawerTab::Containers);
		std::vector<TableRow> rows;
		const auto floor = FloorOf(a_cell.info);
		for (std::size_t i = 0; i < a_cell.info.refs.size(); ++i) {
			const auto& r = a_cell.info.refs[i];
			if (!r.IsContainer() || r.display) {
				continue;  // display containers (bookshelves, cases) are the Displays tab's, as the tab's count says
			}
			TableRow row;
			row.index = static_cast<int>(i);
			row.cells.resize(7);  // [6]: not a column; the category ids and script names, for the filter and the tooltips
			row.cells[0].text = RefLabel(a_cell.layout, a_cell.lo->ToFormRef(r.key), RefTitle(r));
			row.cells[1].text = ContainerKind(r);
			row.cells[1].group = row.cells[1].text == "Other" ? 1 : 0;
			row.kind = row.cells[1].text;
			auto&      role = row.cells[2];
			const auto ref = a_cell.lo->ToFormRef(r.key);
			if (a_cell.layout.IsMaster(ref)) {
				role = Grouped("master", -1);
				row.tags |= kMaster;
			} else if (IsAreaMaster(a_cell.layout, ref)) {
				role = Grouped("area master", -1);  // a joined cell's catch-all (cells[].master), not listed in containers
				row.tags |= kMaster;
			} else if (const auto* b = a_cell.layout.FindContainer(ref)) {
				// The Selection panel's role words (Roles.cpp): off-limits, sell chest, else what it takes.
				if (b->ignored) {
					role = Grouped("off-limits", 1);
					row.tags |= kIgnored;
				} else if (b->sell) {
					role = Grouped("sell chest", 0);
					row.tags |= kWithCategories;
				} else if (b->categories.empty() && b->forms.empty()) {
					role = Grouped("no categories", 1);
					row.tags |= kNoCategories;
				} else {
					role.text = CategoryTexts(b->categories);
					row.cells[6].text = Join(b->categories);
					row.tags |= kWithCategories;
				}
			} else {
				role = Grouped("not listed", 1);
				row.tags |= kNotListed;
			}
			row.cells[3].text = a_cell.refText[i];
			row.cells[4] = Height(r, floor);
			// Off-home shows once, as the Height cell's "outside"; Notes keeps the rest.
			std::vector<std::string> notes;
			if (r.respawns) {
				notes.emplace_back("respawns");
				row.tags |= kRespawning;
			} else if (r.respawnFlag) {
				notes.emplace_back("respawn flag, cell never resets");
				row.tags |= kRespawning;  // the filter finds what Checks counts as respawning
			}
			if (r.RemovedByMod()) {
				notes.emplace_back("removed by a mod");
			} else if (r.initiallyDisabled) {
				notes.emplace_back("initially disabled");
			}
			if (r.enableParent && r.enableOpposite && !r.RemovedByMod()) {
				notes.emplace_back("goes away with an upgrade");
			}
			std::vector<std::string> scripts;
			for (const auto& s : r.scripts) {
				auto word = ScriptWord(s);
				if (word.empty()) {
					word = "script";  // what it does is unknown: one word, the EditorID in the tooltip
				}
				if (std::ranges::find(notes, word) == notes.end()) {
					notes.push_back(std::move(word));
				}
				scripts.push_back(s);
			}
			if (!scripts.empty()) {
				row.cells[6].text += (row.cells[6].text.empty() ? "" : "\n") + Join(scripts, "; ");
			}
			row.cells[5].text = Join(notes, "; ");
			row.cells[5].group = notes.empty() ? 1 : 0;
			rows.push_back(std::move(row));
		}
		// The table's own order (no sort set, and a third header click): the master, containers with categories,
		// without, ignored, not listed; in each, those that start disabled last (a Hearthfire home's are all built
		// later), then the cell's order.
		auto rank = [&](const TableRow& a_row) {
			const int role = (a_row.tags & kMaster) ? 0 : (a_row.tags & kWithCategories) ? 1 : (a_row.tags & kNoCategories) ? 2 : (a_row.tags & kIgnored) ? 3 : 4;
			return 2 * role + (a_cell.info.refs[static_cast<std::size_t>(a_row.index)].initiallyDisabled ? 1 : 0);
		};
		std::ranges::stable_sort(rows, [&](const TableRow& a, const TableRow& b) { return rank(a) < rank(b); });
		const bool narrow = NarrowDrawer();
		if (!BeginDrawerTable(DrawerTable::Containers, "containers", 6, kTableFlags | ImGuiTableFlags_Resizable)) {
			return;
		}
		ScrollTopOnNewCell(view, &a_cell);
		// Short values in fixed columns (Kind, Reference, Height); Container, Role and Notes share the rest.
		const float refW = RefColumnWidth(!SharedPlugin(rows, 3).empty());
		// Kind as wide as the widest kind of the cell (and its header) with the cell padding: the name gets the rest.
		float kindW = ImGui::CalcTextSize(TableColumns(DrawerTable::Containers)[1]).x + ImGui::GetFontSize();  // the header and its sort arrow
		for (const auto& row : rows) {
			kindW = std::max(kindW, ImGui::CalcTextSize(row.cells[1].text.c_str()).x);
		}
		kindW = std::ceil(kindW + 2.0f * ImGui::GetStyle().CellPadding.x);
		SetupColumns(DrawerTable::Containers, [refW, kindW](int a_n, ImGuiTableColumnFlags& a_flags, float& a_width) {
			if (a_n == 1 || a_n == 4) {
				a_flags = ImGuiTableColumnFlags_WidthFixed;
				a_width = a_n == 1 ? kindW : ImGui::GetFontSize() * 5.0f;
			} else if (a_n == 3) {
				a_flags = ImGuiTableColumnFlags_WidthFixed;
				a_width = refW;
			}
		});
		{
			// The setup width is only the first one (the table remembers it): Kind follows the kinds of the cell shown.
			// A new UI size: ImGui rescales the widths it keeps a frame later, so the width is set again for a few frames
			// (set once, the rescale shrank it under its words: 165 % and back to 100 %).
			static float kindApplied = 0.0f, kindScale = 0.0f;
			static int   settle = 0;
			if (kindScale != w::Th().scale) {
				kindScale = w::Th().scale;
				settle = 3;
			}
			if (kindApplied != kindW || settle > 0) {
				ImGui::TableSetColumnWidth(1, kindW);
				kindApplied = kindW;
				settle = std::max(settle - 1, 0);
			}
		}
		NarrowColumns(view, narrow, { 3, 5 });
		SyncSort(view);
		FilterAndSort(view, rows, DrawerTable::Containers);
		HoldSelectedRow(view, rows, _selectedRef);
		TrackSelectedRow(DrawerTable::Containers, rows, _selectedRef, _historyPos);
		const auto plugin = SharedPlugin(rows, 3);
		view.headerTips.assign(6, std::string{});
		view.headerTips[3] = plugin.empty() ? std::string{} : "Reference · " + plugin;
		TableHeaders(DrawerTable::Containers, view, kHeightColumn);
		for (const auto& row : rows) {
			const int   i = row.index;
			const auto& r = a_cell.info.refs[static_cast<std::size_t>(i)];
			ImGui::TableNextRow();
			ImGui::TableNextColumn();
			ImGui::PushID(i);
			// A row an edit took out of the filter: still here while it is selected, its name muted (HoldSelectedRow).
			if (row.held) {
				ImGui::PushStyleColor(ImGuiCol_Text, w::Th().muted);
			}
			if (RowSelectable(row.cells[0].text.c_str(), IsSelected(i), ImGuiSelectableFlags_SpanAllColumns | ImGuiSelectableFlags_AllowDoubleClick)) {
				TableRowClick(i);
			}
			if (row.held) {
				ImGui::PopStyleColor();
				w::Tip("No longer matches the filter: it stays while it is selected");
			} else if (narrow) {
				w::Tip(row.cells[3].text.c_str());  // the Reference column is hidden
			}
			ImGui::PopID();
			ImGui::TableNextColumn();
			ImGui::TextUnformatted(row.cells[1].text.c_str());
			ImGui::TableNextColumn();
			RoleText(row.cells[2]);
			if (const auto* b = a_cell.layout.FindContainer(a_cell.lo->ToFormRef(r.key)); b && !b->ignored && !b->categories.empty() &&
				ImGui::BeginItemTooltip()) {
				// Every category by name, the id muted after it: the cell may have cut the names off.
				for (const auto& p : b->categories) {
					w::TextWithMuted(CategoryText(p).c_str(), p.c_str());
				}
				ImGui::EndTooltip();
			}
			ImGui::TableNextColumn();
			RefCell(row.cells[3].text, !plugin.empty());
			w::Tip(row.cells[3].text.c_str());
			ImGui::TableNextColumn();
			// Off-home height reads as Displays shows it: a muted "outside", not a bare "-".
			if (row.cells[4].text == "-") {
				ImGui::PushStyleColor(ImGuiCol_Text, w::Th().muted);
				RightText("outside");
				ImGui::PopStyleColor();
				w::Tip("Out of the home: a mod parked it there");
			} else {
				RightText(row.cells[4].text.c_str());
				w::Tip("Metres above the cell's lowest containers");
			}
			ImGui::TableNextColumn();
			CellText(row.cells[5].text.c_str(), w::Th().muted);
			if (!r.scripts.empty()) {
				w::Tip(Join(r.scripts, "\n").c_str());
			}
		}
		NoMatch(view, DrawerTable::Containers);
		ImGui::EndTable();
	}

	void EditorApp::DrawDisplays(OpenCell& a_cell)
	{
		auto& view = Table(DrawerTab::Displays);
		std::vector<TableRow> rows;
		const auto floor = FloorOf(a_cell.info);
		// A plaque or case shows what its script is made for, by the item's name (the home scan's catalog, when it is this
		// load order's): "Plaque" on every row would tell them apart by nothing.
		const esp::ItemCatalog* catalog = _homes && _homes->lo == a_cell.lo && _homes->catalog ? _homes->catalog.get() : _catalogLo == a_cell.lo ? _catalog.get() : nullptr;
		const auto itemNames = [&](const home::PlacedRef& a_ref) {
			std::string out;
			for (const auto& item : a_ref.displayItems) {
				const auto name = ItemName(catalog, a_cell.lo->ToFormRef(item));
				if (!name.empty() && !out.contains(name)) {
					out += (out.empty() ? "" : ", ") + name;
				}
			}
			return out;
		};
		for (std::size_t i = 0; i < a_cell.info.refs.size(); ++i) {
			const auto& r = a_cell.info.refs[i];
			if (!r.display) {
				continue;
			}
			TableRow row;
			row.index = static_cast<int>(i);
			row.cells.resize(6);  // [5]: not a column; the category ids, for the filter
			const bool ownItems = *r.display == core::DisplayKind::Item || *r.display == core::DisplayKind::Case;
			const auto shownItems = ownItems ? itemNames(r) : std::string{};
			row.cells[0].text = RefLabel(a_cell.layout, a_cell.lo->ToFormRef(r.key), shownItems.empty() || !r.baseName.empty() ? RefTitle(r) : shownItems);
			row.cells[1].text = home::DisplayLabel(r);
			row.tags |= kRack << static_cast<std::uint32_t>(*r.display);
			// The Kind funnel's word is the Kind cell's ("Weapon rack", "Plaque" for "Plaque (1 item)"), alphabetical with its
			// count as the Containers one: the funnel never offers a word no cell shows.
			row.kind = row.cells[1].text.substr(0, row.cells[1].text.find(" ("));
			auto& used = row.cells[2];
			if (const auto* d = a_cell.layout.FindDisplay(a_cell.lo->ToFormRef(r.key))) {
				// The Selection panel's words (Roles.cpp): Filled (with what) or Not used.
				if (d->ignored) {
					used = Grouped("not used", 1);
					row.tags |= kUnused;
				} else {
					// The column is "Filled with": a plaque or case takes its own item (by name), a rack the categories or the best fit.
					used.text = ownItems ? (shownItems.empty() ? std::string("its own item") : shownItems)
					            : d->categories.empty() ? "best fit"
					                                    : CategoryTexts(d->categories);
					row.cells[5].text = Join(d->categories);
					row.tags |= kUsed;
				}
			} else {
				used = Grouped("-", 1);
				row.tags |= kUnused;
			}
			row.cells[3].text = a_cell.refText[i];
			row.cells[4] = Height(r, floor);
			rows.push_back(std::move(row));
		}
		NumberRepeats(rows);  // "Mannequin · 2": two rows never read the same
		const bool narrow = NarrowDrawer();
		// Kind as wide as its longest label ("Rack (no dagger or bow)"), from 6 to 14 font sizes; past that the cell ends in "...".
		float kindW = 0.0f;
		for (const auto& row : rows) {
			kindW = std::max(kindW, ImGui::CalcTextSize(row.cells[1].text.c_str()).x);
		}
		kindW = std::clamp(std::ceil(kindW), ImGui::GetFontSize() * 6.0f, ImGui::GetFontSize() * 14.0f);
		if (!BeginDrawerTable(DrawerTable::Displays, "displays", 5, kTableFlags | ImGuiTableFlags_Resizable)) {
			return;
		}
		ScrollTopOnNewCell(view, &a_cell);
		// As in Containers: Kind, Reference and Height fixed; Display and Used share the rest.
		const float refW = RefColumnWidth(!SharedPlugin(rows, 3).empty());
		SetupColumns(DrawerTable::Displays, [refW, kindW](int a_n, ImGuiTableColumnFlags& a_flags, float& a_width) {
			if (a_n == 1 || a_n == 4) {
				a_flags = ImGuiTableColumnFlags_WidthFixed;
				a_width = a_n == 1 ? kindW : ImGui::GetFontSize() * 5.0f;
			} else if (a_n == 3) {
				a_flags = ImGuiTableColumnFlags_WidthFixed;
				a_width = refW;
			}
		});
		// The setup width is only the first one (the table remembers its widths): Kind follows the kinds of the cell shown, so
		// a home with longer ones widens it; a drag holds until they change.
		static float kindApplied = 0.0f, kindScale = 0.0f;  // a new UI size: set again for a few frames, as in Containers
		static int   settle = 0;
		if (kindScale != w::Th().scale) {
			kindScale = w::Th().scale;
			settle = 3;
		}
		if (kindApplied != kindW || settle > 0) {
			ImGui::TableSetColumnWidth(1, kindW);
			kindApplied = kindW;
			settle = std::max(settle - 1, 0);
		}
		NarrowColumns(view, narrow, { 3 });
		SyncSort(view);
		FilterAndSort(view, rows, DrawerTable::Displays);
		HoldSelectedRow(view, rows, _selectedRef);
		TrackSelectedRow(DrawerTable::Displays, rows, _selectedRef, _historyPos);
		const auto plugin = SharedPlugin(rows, 3);
		view.headerTips.assign(5, std::string{});
		view.headerTips[3] = plugin.empty() ? std::string{} : "Reference · " + plugin;
		TableHeaders(DrawerTable::Displays, view, kHeightColumn);
		for (const auto& row : rows) {
			const int i = row.index;
			ImGui::TableNextRow();
			ImGui::TableNextColumn();
			ImGui::PushID(i);
			if (row.held) {
				ImGui::PushStyleColor(ImGuiCol_Text, w::Th().muted);
			}
			if (RowSelectable(row.cells[0].text.c_str(), IsSelected(i), ImGuiSelectableFlags_SpanAllColumns | ImGuiSelectableFlags_AllowDoubleClick)) {
				TableRowClick(i);
			}
			if (row.held) {
				ImGui::PopStyleColor();
				w::Tip("No longer matches the filter: it stays while it is selected");
			} else if (narrow) {
				w::Tip(row.cells[3].text.c_str());  // the Reference column is hidden
			}
			ImGui::PopID();
			ImGui::TableNextColumn();
			CellText(row.cells[1].text.c_str(), w::Th().text);
			if (ImGui::CalcTextSize(row.cells[1].text.c_str()).x > ImGui::GetItemRectSize().x + 0.5f) {
				w::Tip(row.cells[1].text.c_str());  // cut: the whole kind
			}
			ImGui::TableNextColumn();
			RoleText(row.cells[2]);
			if (!row.cells[5].text.empty()) {
				w::Tip(row.cells[5].text.c_str());
			}
			ImGui::TableNextColumn();
			RefCell(row.cells[3].text, !plugin.empty());
			w::Tip(row.cells[3].text.c_str());
			ImGui::TableNextColumn();
			// Height's "-" says itself in a muted word, as in Containers.
			if (row.cells[4].text == "-") {
				ImGui::PushStyleColor(ImGuiCol_Text, w::Th().muted);
				RightText("outside");
				ImGui::PopStyleColor();
				w::Tip("Out of the home: a mod parked it there");
			} else {
				RightText(row.cells[4].text.c_str());
				w::Tip("Metres above the cell's lowest containers");
			}
		}
		NoMatch(view, DrawerTable::Displays);
		ImGui::EndTable();
	}

	void EditorApp::DrawDoors(OpenCell& a_cell)
	{
		if (a_cell.info.doors.empty()) {
			w::Muted("No doors to other cells");
			return;
		}
		const bool busy = Busy();
		auto&      layout = a_cell.layout;
		// One line per place a door leads to (a Hearthfire home has a door per building stage).
		std::vector<std::size_t> shown;
		std::vector<int>         count(a_cell.info.doors.size(), 0);
		for (std::size_t i = 0; i < a_cell.info.doors.size(); ++i) {
			const auto& d = a_cell.info.doors[i];
			const auto  same = std::ranges::find_if(shown, [&](std::size_t j) {
                const auto& o = a_cell.info.doors[j];
                return d.destinationCell ? o.destinationCell == d.destinationCell : (!o.destinationCell && o.destinationLabel == d.destinationLabel);
			});
			if (same == shown.end()) {
				shown.push_back(i);
				count[i] = 1;
			} else {
				++count[*same];
			}
		}
		auto& view = Table(DrawerTab::Doors);
		std::vector<TableRow> rows;
		for (const auto i : shown) {
			const auto& d = a_cell.info.doors[i];
			TableRow    row;
			row.index = static_cast<int>(i);
			row.cells.resize(4);
			// A joined area goes by the name the template gives it ("Grounds: Skyrim (-3, -18)"), so two exteriors part
			// (not when the cell's own name says it: "Lakeview Manor, Cellar").
			std::string area;
			if (d.destinationCell) {
				const auto ref = a_cell.lo->ToFormRef(*d.destinationCell);
				if (const auto c = std::ranges::find_if(layout.cells, [&](const core::HomeCell& h) { return h.cell == ref; }); c != layout.cells.end() && !c->label.empty() && !IContains(d.destinationLabel, c->label)) {
					area = c->label + ": ";
				}
			}
			row.cells[0].text = area + d.destinationLabel + (count[i] > 1 ? std::format(" · {} doors", count[i]) : std::string{});
			row.cells[1].text = a_cell.doorText[i];
			// In the home: the main cell, the template's cells, then the others (a tick, so no text).
			double in = 0.0;
			if (d.destinationCell) {
				const auto ref = a_cell.lo->ToFormRef(*d.destinationCell);
				in = layout.cell && *layout.cell == ref ? 2.0 : std::ranges::any_of(layout.cells, [&](const core::HomeCell& c) { return c.cell == ref; }) ? 1.0 : 0.0;
			}
			row.cells[2].number = in;
			row.cells[3].text = d.destinationInterior ? "interior" : "exterior";  // shown after the name; the box finds it
			rows.push_back(std::move(row));
		}
		if (!BeginDrawerTable(DrawerTable::Doors, "doors", 3, kTableFlags)) {
			return;
		}
		ScrollTopOnNewCell(view, &a_cell);
		SetupColumns(DrawerTable::Doors, [](int a_n, ImGuiTableColumnFlags& a_flags, float& a_width) {
			static constexpr float stretch[] = { 0.55f, 0.45f };
			if (a_n < 2) {
				a_flags = ImGuiTableColumnFlags_WidthStretch;
				a_width = stretch[a_n];
			} else {
				a_flags = ImGuiTableColumnFlags_WidthFixed | ImGuiTableColumnFlags_PreferSortDescending;
				a_width = ImGui::GetFontSize() * 6.0f;
			}
		});
		SyncSort(view);
		FilterAndSort(view, rows, DrawerTable::Doors);
		// Every Cell in full ("HearthFires.esm|0x00004849", "Skyrim.esm|0x00002FEC"): its cells come from several plugins, so
		// a shared plugin left in the header would read as two formats in one column.
		view.headerTips.assign(3, std::string{});
		TableHeaders(DrawerTable::Doors, view, 0);
		for (const auto& row : rows) {
			const auto  i = static_cast<std::size_t>(row.index);
			const auto& d = a_cell.info.doors[i];
			// The door's own reference: a click selects it (Ctrl adds), a double click opens the cell behind it.
			int door = -1;
			for (std::size_t k = 0; k < a_cell.info.refs.size() && door < 0; ++k) {
				door = a_cell.info.refs[k].key == d.door ? static_cast<int>(k) : -1;
			}
			const bool openable = d.destinationCell && d.destinationCell->Valid();
			ImGui::PushID(static_cast<int>(i));
			ImGui::TableNextRow();
			ImGui::TableNextColumn();
			if (RowSelectable(row.cells[0].text.c_str(), door >= 0 && IsSelected(door),
					ImGuiSelectableFlags_SpanAllColumns | ImGuiSelectableFlags_AllowDoubleClick | ImGuiSelectableFlags_AllowOverlap, row.cells[3].text.c_str())) {
				if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
					if (openable && !busy) {
						OpenCellAsync(a_cell.lo, *d.destinationCell, true, true);
					}
				} else if (door >= 0) {
					if (ImGui::GetIO().KeyCtrl) {
						ToggleMulti(door);
					} else {
						SelectInView(door);
					}
				}
			}
			if (openable) {
				w::Tip("Double-click: open the cell (the template comes along; Back returns)");
			}
			ImGui::TableNextColumn();
			const float refRoom = ImGui::GetContentRegionAvail().x;
			RefCell(row.cells[1].text, false);
			// The cell's EditorID ("BYOHHouse1Exterior"), what the console and xEdit call it: the cell already shows the ref
			// (the ref too when the column cuts it).
			if (ImGui::IsItemHovered() && !busy && d.destinationCell && d.destinationCell->Valid()) {
				const auto* dest = a_cell.lo->FindCell(*d.destinationCell);
				auto        tip = dest ? a_cell.lo->EditorId(a_cell.lo->Read(dest->rec)) : std::string{};
				ImFont*     mono = w::FontOf(w::Font::Mono);
				if (mono->CalcTextSizeA(mono->LegacySize, FLT_MAX, 0.0f, row.cells[1].text.c_str()).x > refRoom) {
					tip += (tip.empty() ? "" : "\n") + row.cells[1].text;
				}
				if (!tip.empty()) {
					w::Tip(tip.c_str());
				}
			}
			ImGui::TableNextColumn();
			if (d.destinationCell) {
				const auto ref = a_cell.lo->ToFormRef(*d.destinationCell);
				const bool main = row.cells[2].number == 2.0;
				bool       in = row.cells[2].number > 0.0;
				ImGui::BeginDisabled(main);
				if (w::Check("##in", in)) {
					if (in) {
						core::HomeCell hc;
						hc.cell = ref;
						layout.cells.push_back(std::move(hc));
						a_cell.dirty = true;
						Revalidate(a_cell);
					} else if (const auto c = std::ranges::find_if(layout.cells, [&](const core::HomeCell& h) { return h.cell == ref; }); c != layout.cells.end()) {
						// Out of the home asks first, as the Template panel's Take this area out does: its entries go with it.
						_confirmTakeOut = static_cast<int>(c - layout.cells.begin());
					}
				}
				ImGui::EndDisabled();
				w::Tip(main ? "The home's main cell"
				       : in ? "Part of the home: untick to take it out"
				            : "Not part of the home: tick to join it, so its containers and displays can be used");
			}
			ImGui::PopID();
		}
		NoMatch(view, DrawerTable::Doors);
		ImGui::EndTable();
	}
}
