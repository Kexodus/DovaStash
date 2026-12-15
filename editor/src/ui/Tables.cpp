// The drawer's tables: sort, the filter box and the filters in the column headers (Tables.h, docs/EDITOR-UX.md §2.5).

#include "ui/Tables.h"

#include <algorithm>
#include <bit>
#include <cctype>
#include <cfloat>
#include <cmath>
#include <format>

#include <imgui_internal.h>

#include "dova/core/FormRef.h"
#include "ui/Widgets.h"

namespace dova::editor::ui
{
	namespace
	{
		constexpr const char* kContainerColumns[] = { "Container", "Kind", "Role", "Reference", "Height (m)", "Notes" };
		constexpr const char* kDisplayColumns[] = { "Display", "Kind", "Filled with", "Reference", "Height (m)" };
		constexpr const char* kDoorColumns[] = { "Leads to", "Cell", "In the home" };
		constexpr const char* kPreviewColumns[] = { "Container", "Fill", "Items", "What it receives" };

		// The bits match the tags Drawer.cpp and Preview.cpp give their rows; the column is the header that holds the
		// filter (Role, Notes, Kind, Filled with, Fill).
		constexpr QuickFilter kContainerQuick[] = {
			{ "Master", 1u << 0, 0, 2, "The container for what has no other place" },
			{ "With categories", 1u << 1, 0, 2, "Containers given categories or items" },
			{ "No categories", 1u << 2, 0, 2, "Containers in the template with nothing to take" },
			{ "Off-limits", 1u << 3, 0, 2, "Containers never used, not even by learning" },
			{ "Not listed", 1u << 4, 0, 2, "Containers the template leaves out" },
			{ "Respawning", 1u << 5, 1, 5, "Containers whose contents respawn" },
		};
		// The display kinds keep their bits for --quick; the Kind funnel lists the rows' kinds with their counts instead,
		// as Containers' does (column -1: in no funnel).
		constexpr QuickFilter kDisplayQuick[] = {
			{ "Rack", 1u << 0, 0, -1, "Weapon racks and shield plaques", true },
			{ "Mannequin", 1u << 1, 0, -1, nullptr, true },
			{ "Plaque", 1u << 2, 0, -1, "Plaques made for one item", true },
			{ "Case", 1u << 3, 0, -1, "Display cases", true },
			{ "Bookshelf", 1u << 4, 0, -1, nullptr, true },
			{ "Filled", 1u << 5, 1, 2, "Displays Dova Stash fills" },
			{ "Not used", 1u << 6, 1, 2, "Displays left alone" },
		};
		constexpr QuickFilter kPreviewQuick[] = {
			{ "Master", 1u << 1, 0, 1, nullptr },
			{ "Receives items", 1u << 2, 0, 1, "Containers some of the sample goes to" },
			{ "Receives nothing", 1u << 0, 0, 1, "Containers no item of the sample goes to" },
		};
		constexpr int kKindColumn = 1;  // Containers and Displays: the objects' kinds (chest, sack, rack...) filter the Kind column

		int CompareNoCase(std::string_view a_lhs, std::string_view a_rhs)
		{
			const std::size_t n = std::min(a_lhs.size(), a_rhs.size());
			for (std::size_t i = 0; i < n; ++i) {
				const int l = std::tolower(static_cast<unsigned char>(a_lhs[i]));
				const int r = std::tolower(static_cast<unsigned char>(a_rhs[i]));
				if (l != r) {
					return l < r ? -1 : 1;
				}
			}
			return a_lhs.size() == a_rhs.size() ? 0 : a_lhs.size() < a_rhs.size() ? -1 : 1;
		}

		int CompareCells(const TableCell& a_lhs, const TableCell& a_rhs)
		{
			if (!std::isnan(a_lhs.number) && !std::isnan(a_rhs.number)) {
				return a_lhs.number < a_rhs.number ? -1 : a_lhs.number > a_rhs.number ? 1 : 0;
			}
			return CompareNoCase(a_lhs.text, a_rhs.text);
		}

		std::vector<std::string> Words(std::string_view a_text)
		{
			std::vector<std::string> words;
			std::string              word;
			for (const char c : a_text) {
				if (std::isspace(static_cast<unsigned char>(c))) {
					if (!word.empty()) {
						words.push_back(std::move(word));
						word.clear();
					}
				} else {
					word += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
				}
			}
			if (!word.empty()) {
				words.push_back(std::move(word));
			}
			return words;
		}

		bool Visible(const QuickFilter& a_quick, const TableView& a_view)
		{
			return !a_quick.ifPresent || (a_view.present & a_quick.bit) != 0 || (a_view.quick & a_quick.bit) != 0;
		}

		std::string CountText(const TableView& a_view)
		{
			return a_view.shown < a_view.total ? std::format("{} of {}", a_view.shown, a_view.total) : std::string{};
		}

		float BoxWidth() { return std::round(170.0f * w::Th().scale); }

		// The Kind column lists the objects' kinds (Containers and Displays: the other tables' rows carry no kind).
		bool KindColumn(DrawerTable a_table, const TableView& a_view, int a_column)
		{
			return (a_table == DrawerTable::Containers || a_table == DrawerTable::Displays) && a_column == kKindColumn && !a_view.kindList.empty();
		}

		// A column with a funnel: quick filters some row can match, or the kinds.
		bool Filterable(DrawerTable a_table, const TableView& a_view, int a_column)
		{
			if (KindColumn(a_table, a_view, a_column)) {
				return true;
			}
			return std::ranges::any_of(TableQuickFilters(a_table), [&](const QuickFilter& q) { return q.column == a_column && Visible(q, a_view); });
		}

		// A filter of the column is on.
		bool FilterOn(DrawerTable a_table, const TableView& a_view, int a_column)
		{
			const bool kinds = KindColumn(a_table, a_view, a_column);
			if (kinds && !a_view.kinds.empty()) {
				return true;
			}
			return std::ranges::any_of(TableQuickFilters(a_table), [&](const QuickFilter& q) { return (q.column == a_column || (kinds && q.column < 0)) && (a_view.quick & q.bit) != 0; });
		}

		// The funnel's popover: the column's checks, the kinds (with their row counts) in the Kind column, Clear.
		// `a_roomAbove` > 0: the popover opens above the header and the kinds' list fits in that room.
		void DrawColumnFilter(TableView& a_view, DrawerTable a_table, int a_column, float a_roomAbove)
		{
			const auto& t = w::Th();
			bool        any = false;
			// A check shows only its rows; none checked shows them all, so the empty boxes read as "no filter".
			w::FieldLabel("Show only");
			{
				// Each check with its row count on one right edge, as the Kind funnel's kinds.
				float labelW = 0.0f, countW = 0.0f;
				for (const auto& q : TableQuickFilters(a_table)) {
					if (q.column == a_column && Visible(q, a_view)) {
						labelW = std::max(labelW, ImGui::CalcTextSize(q.label).x);
						countW = std::max(countW, ImGui::CalcTextSize(std::to_string(a_view.quickCount[std::countr_zero(q.bit)]).c_str()).x);
					}
				}
				const float right = ImGui::GetCursorPosX() + std::round(24.0f * t.scale + labelW) + t.pad + countW;
				for (const auto& q : TableQuickFilters(a_table)) {
					if (q.column != a_column || !Visible(q, a_view)) {
						continue;
					}
					bool v = (a_view.quick & q.bit) != 0;
					if (w::Check(q.label, v, q.tip)) {
						a_view.quick ^= q.bit;
					}
					const auto count = std::to_string(a_view.quickCount[std::countr_zero(q.bit)]);
					ImGui::SameLine(right - ImGui::CalcTextSize(count.c_str()).x);
					w::Muted(count.c_str());
					any = any || v;
				}
			}
			if (KindColumn(a_table, a_view, a_column)) {
				// The list scrolls rather than leave the window: below the header to the window's bottom, or above it (a
				// low drawer) to the window's top, less what the popover holds before the list and Clear after it.
				const ImGuiViewport* vp = ImGui::GetMainViewport();
				const float          room = a_roomAbove > 0.0f ? a_roomAbove - ImGui::GetCursorPosY() - 1.5f * t.rowH :
				                                                 vp->WorkPos.y + vp->WorkSize.y - ImGui::GetCursorScreenPos().y - 1.5f * t.rowH;
				const bool appearing = ImGui::IsWindowAppearing();
				ImGui::SetNextWindowSizeConstraints(ImVec2(0.0f, 0.0f), ImVec2(FLT_MAX, std::max(room, 4.0f * t.rowH)));
				ImGui::BeginChild("kinds", ImVec2(0.0f, 0.0f), ImGuiChildFlags_AutoResizeX | ImGuiChildFlags_AutoResizeY);
				if (appearing) {
					ImGui::SetScrollY(0.0f);  // reopened, it starts at the top again
				}
				// A kind picked in another home that has none of it stays listed, "Barrel 0" in muted, so it can be unticked
				// (the filter would hide every row with no way back from here).
				auto list = a_view.kindList;
				for (const auto& k : a_view.kinds) {
					if (std::ranges::none_of(list, [&](const auto& e) { return core::IEquals(e.first, k); })) {
						list.emplace_back(k, 0);
					}
				}
				// The counts on one right edge after the widest kind (a check is its 16 px box, 8 px, then the label).
				float labelW = 0.0f, countW = 0.0f;
				for (const auto& [kind, n] : list) {
					labelW = std::max(labelW, ImGui::CalcTextSize(kind.c_str()).x);
					countW = std::max(countW, ImGui::CalcTextSize(std::to_string(n).c_str()).x);
				}
				const float right = ImGui::GetCursorPosX() + std::round(24.0f * t.scale + labelW) + t.pad + countW;
				for (const auto& [kind, n] : list) {
					const auto it = std::ranges::find_if(a_view.kinds, [&](const std::string& k) { return core::IEquals(k, kind); });
					bool       on = it != a_view.kinds.end();
					if (n == 0) {
						ImGui::PushStyleColor(ImGuiCol_Text, t.muted);
					}
					if (w::Check(std::format("{}##{}", kind, kind).c_str(), on, n == 0 ? "None in this cell: untick it to show every kind" : nullptr)) {
						if (on) {
							a_view.kinds.push_back(kind);
						} else {
							a_view.kinds.erase(it);
						}
					}
					if (n == 0) {
						ImGui::PopStyleColor();
					}
					const auto count = std::to_string(n);
					ImGui::SameLine(right - ImGui::CalcTextSize(count.c_str()).x);
					w::Muted(count.c_str());
				}
				ImGui::EndChild();
				any = any || !a_view.kinds.empty();
			}
			// Clear is always there (greyed with nothing on), so the popover keeps its height from the first frame and a
			// first check never moves the options under the cursor.
			ImGui::BeginDisabled(!any);
			const bool clear = w::LinkButton("Clear");
			ImGui::EndDisabled();
			if (any && clear) {
				const bool kinds = KindColumn(a_table, a_view, a_column);
				for (const auto& q : TableQuickFilters(a_table)) {
					if (q.column == a_column || (kinds && q.column < 0)) {
						a_view.quick &= ~q.bit;
					}
				}
				if (KindColumn(a_table, a_view, a_column)) {
					a_view.kinds.clear();
				}
			}
		}
	}

	void RightText(const char* a_text)
	{
		const float w = ImGui::CalcTextSize(a_text).x;
		ImGui::SetCursorPosX(ImGui::GetCursorPosX() + std::max(0.0f, ImGui::GetContentRegionAvail().x - w));
		ImGui::TextUnformatted(a_text);
	}

	void TableHeaders(DrawerTable a_table, TableView& a_view, std::uint32_t a_rightMask)
	{
		const auto&       t = w::Th();
		const ImGuiStyle& s = ImGui::GetStyle();
		// Every header draws its own name and sort arrow (TableHeader keeps the arrow's room at the cell's right edge):
		// the arrow sits beside the name, and on a filterable column the funnel takes that end, 4 px in from the rule.
		const float funnel = std::round(14.0f * t.scale);
		ImGuiTable* table = ImGui::GetCurrentTable();
		if (table) {
			table->DisableDefaultContextMenu = true;  // the header's right-click opens ours below, in the popovers' vocabulary
		}
		ImGui::TableNextRow(ImGuiTableRowFlags_Headers);
		int n = 0;
		for (const char* name : TableColumns(a_table)) {
			const int column = n++;
			if (!ImGui::TableSetColumnIndex(column)) {
				continue;
			}
			const bool  filterable = Filterable(a_table, a_view, column);
			const float funnelW = filterable ? funnel + 4.0f * t.scale : 0.0f;
			const bool  right = (a_rightMask & (1u << column)) != 0;
			if (filterable) {
				ImGui::SetNextItemAllowOverlap();  // the funnel over the header's right end takes the click there
			}
			if (right) {
				// A number column: the header without its own label or arrow (drawn into an empty clip), then the name
				// flush right on the figures' edge (RightText's) and the sort arrow at the name's left.
				const ImVec2 lp = ImGui::GetCursorScreenPos();
				const float  edge = lp.x + ImGui::GetContentRegionAvail().x - funnelW;
				ImDrawList*  dl = ImGui::GetWindowDrawList();
				dl->PushClipRect(lp, lp, false);
				ImGui::TableHeader(std::format("##{}", name).c_str());
				dl->PopClipRect();
				const ImVec2 cmin = ImGui::GetItemRectMin(), cmax = ImGui::GetItemRectMax();
				const float  tw = ImGui::CalcTextSize(name).x;
				const float  x = std::max(lp.x, edge - tw);
				dl->PushClipRect(cmin, cmax, true);
				dl->AddText(ImVec2(std::floor(x), lp.y), ImGui::GetColorU32(ImGuiCol_Text), name);
				if (table && column < table->ColumnsCount && table->Columns[column].SortOrder != -1) {
					// TableHeader's arrow (0.65 of the font), its visible part ending 4 px before the name, centred on the line.
					const auto& c = table->Columns[column];
					const float fs = ImGui::GetFontSize();
					const float ax = x - 0.76f * fs - 4.0f * t.scale;
					if (c.SortOrder > 0) {
						// A second or later sort column: its place in the order before the arrow, as TableHeader shows it.
						const auto  order = std::to_string(c.SortOrder + 1);
						const float ow = ImGui::CalcTextSize(order.c_str()).x;
						dl->AddText(ImVec2(std::floor(ax + 0.24f * fs - s.ItemInnerSpacing.x - ow), lp.y), ImGui::GetColorU32(ImGuiCol_Text, 0.7f), order.c_str());
					}
					ImGui::RenderArrow(dl, ImVec2(std::floor(ax), std::floor(lp.y + 0.5f * fs * (1.0f - 0.65f))), ImGui::GetColorU32(ImGuiCol_Text),
						c.SortDirection == ImGuiSortDirection_Ascending ? ImGuiDir_Up : ImGuiDir_Down, 0.65f);
				}
				dl->PopClipRect();
			} else {
				// A text column: TableHeader's own label and arrow drawn into an empty clip (the label still sizes the
				// column), then the name at the cell's left and the sort arrow 4 px after it, clear of a funnel.
				const ImVec2 lp = ImGui::GetCursorScreenPos();
				ImDrawList*  dl = ImGui::GetWindowDrawList();
				dl->PushClipRect(lp, lp, false);
				ImGui::TableHeader(name);
				dl->PopClipRect();
				const ImVec2 cmin = ImGui::GetItemRectMin(), cmax = ImGui::GetItemRectMax();
				dl->PushClipRect(cmin, ImVec2(std::max(cmin.x, cmax.x - (filterable ? funnelW + 6.0f * t.scale : 0.0f)), cmax.y), true);  // 2 px clear of the funnel's ink
				dl->AddText(ImVec2(std::floor(lp.x), lp.y), ImGui::GetColorU32(ImGuiCol_Text), name);
				if (table && column < table->ColumnsCount && table->Columns[column].SortOrder != -1) {
					const auto& c = table->Columns[column];
					const float fs = ImGui::GetFontSize();
					float       x = lp.x + ImGui::CalcTextSize(name).x + 4.0f * t.scale;
					if (c.SortOrder > 0) {
						// A second or later sort column: its place in the order before the arrow, as TableHeader shows it.
						const auto order = std::to_string(c.SortOrder + 1);
						dl->AddText(ImVec2(std::floor(x), lp.y), ImGui::GetColorU32(ImGuiCol_Text, 0.7f), order.c_str());
						x += ImGui::CalcTextSize(order.c_str()).x + s.ItemInnerSpacing.x;
					}
					// RenderArrow's triangle (0.65 of the font) starts 0.275 of the font in from its position.
					ImGui::RenderArrow(dl, ImVec2(std::floor(x - 0.275f * fs), std::floor(lp.y + 0.5f * fs * (1.0f - 0.65f))), ImGui::GetColorU32(ImGuiCol_Text),
						c.SortDirection == ImGuiSortDirection_Ascending ? ImGuiDir_Up : ImGuiDir_Down, 0.65f);
				}
				dl->PopClipRect();
			}
			if (static_cast<std::size_t>(column) < a_view.headerTips.size() && !a_view.headerTips[static_cast<std::size_t>(column)].empty()) {
				w::Tip(a_view.headerTips[static_cast<std::size_t>(column)].c_str());
			}
			if (!filterable) {
				continue;
			}
			const ImVec2 hmin = ImGui::GetItemRectMin(), hmax = ImGui::GetItemRectMax();
			const ImVec2 bmin(std::floor(hmax.x - funnelW - 4.0f * t.scale), hmin.y);
			// The funnel sits over the header's own rect and is drawn on the draw list, so it takes no layout room: an
			// item added and given button behaviour, with no ItemSize, or every filterable column would add a button's
			// bottom plus item spacing to the header row and the band would grow with the number of funnels.
			ImGui::PushID(column);
			const ImRect  bb(bmin, ImVec2(bmin.x + funnelW, std::max(hmax.y, hmin.y + 1.0f)));
			const ImGuiID id = ImGui::GetID("funnel");
			bool          hovered = false, held = false;
			// Another column's funnel is open: its popup blocks this one, so the click that closes it opens this one too
			// (one click from funnel to funnel).
			if (ImGui::IsPopupOpen("filter", ImGuiPopupFlags_AnyPopupId) && !ImGui::IsPopupOpen("filter") && ImGui::IsMouseClicked(ImGuiMouseButton_Left) &&
				ImGui::IsMouseHoveringRect(bb.Min, bb.Max)) {
				a_view.openFilter = column;
			}
			const bool    pressed = ImGui::ItemAdd(bb, id) && ImGui::ButtonBehavior(bb, id, &hovered, &held);
			const bool    on = FilterOn(a_table, a_view, column);
			w::DrawIcon(ImGui::GetWindowDrawList(), w::Icon::Filter, ImVec2(bmin.x, std::floor(hmin.y + (hmax.y - hmin.y - funnel) * 0.5f)), funnel,
				on ? t.accent : hovered ? t.text : t.muted);
			// The mouse's only (§3.5): ButtonBehavior is hovered under the nav focus too, which Esc leaves on the funnel.
			if (hovered && ImGui::IsMouseHoveringRect(bb.Min, bb.Max) && !w::TipsHeld() && !ImGui::IsPopupOpen("filter")) {
				// Named by its column, as the header reads ("Filter Kind"), the unit left off ("Height (m)").
				std::string col(name);
				if (const auto unit = col.find(" ("); unit != std::string::npos) {
					col.resize(unit);
				}
				ImGui::SetTooltip("%s", (on ? "Filter " + col + " on: click to change" : "Filter " + col).c_str());
			}
			// The funnel covers the header's right end: a right-click there opens the header's Columns menu all the same.
			if (hovered && ImGui::IsMouseReleased(ImGuiMouseButton_Right)) {
				ImGui::TableOpenContextMenu(column);
			}
			if (pressed || a_view.openFilter == column) {
				a_view.openFilter = -1;
				ImGui::OpenPopup("filter");
			}
			// Under the funnel, as BeginPopover places its popup: left-aligned, right-aligned in the right half. A long
			// list (the kinds) in a low drawer opens above the header instead, where there is room.
			const ImGuiViewport* vp = ImGui::GetMainViewport();
			const bool           atRight = bmin.x + funnelW * 0.5f > vp->WorkPos.x + vp->WorkSize.x * 0.5f;
			const float          below = vp->WorkPos.y + vp->WorkSize.y - hmax.y - 4.0f * t.scale;
			const float          above = hmin.y - 4.0f * t.scale - vp->WorkPos.y;
			// Up whenever the whole list (its checks, the kinds, the head and Clear) would not fit below and there is more
			// room above: never a scroll with the view above it free.
			int checks = 0;
			for (const auto& q : TableQuickFilters(a_table)) {
				checks += q.column == column && Visible(q, a_view) ? 1 : 0;
			}
			const int   lines = checks + (KindColumn(a_table, a_view, column) ? static_cast<int>(a_view.kindList.size()) : 0) + 2;
			const float listH = static_cast<float>(lines) * (t.rowH + 4.0f * t.scale) + 2.0f * t.pad;
			const bool  up = listH > below && above > below;
			ImGui::SetNextWindowPos(ImVec2(atRight ? bmin.x + funnelW : bmin.x, up ? hmin.y - 4.0f * t.scale : hmax.y + 4.0f * t.scale), ImGuiCond_Always,
				ImVec2(atRight ? 1.0f : 0.0f, up ? 1.0f : 0.0f));
			ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(t.pad, t.pad));  // the popovers' padding (BeginPopover)
			const bool open = ImGui::BeginPopup("filter", ImGuiWindowFlags_NoMove);
			ImGui::PopStyleVar();
			if (open) {
				ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(8.0f * t.scale, 4.0f * t.scale));
				if (ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows | ImGuiFocusedFlags_NoPopupHierarchy) && ImGui::IsKeyPressed(ImGuiKey_Escape, false) &&
					!ImGui::GetIO().WantTextInput) {
					ImGui::CloseCurrentPopup();
				}
				DrawColumnFilter(a_view, a_table, column, up ? above : 0.0f);
				ImGui::PopStyleVar();
				ImGui::EndPopup();
			}
			ImGui::PopID();
		}
		// A header's right-click: a check per column that can hide (the first, the name, cannot), then Reset columns. In
		// place of ImGui's stock menu ("Size column to fit", a Reset submenu with one item).
		if (table) {
			ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(t.pad, t.pad));
			const bool menu = ImGui::TableBeginContextMenuPopup(table);
			ImGui::PopStyleVar();
			if (menu) {
				ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(8.0f * t.scale, 4.0f * t.scale));
				if ((table->Flags & ImGuiTableFlags_Hideable) != 0) {
					w::FieldLabel("Columns");
					for (int c = 0; c < table->ColumnsCount; ++c) {
						auto& col = table->Columns[c];
						if ((col.Flags & (ImGuiTableColumnFlags_NoHide | ImGuiTableColumnFlags_Disabled)) != 0) {
							continue;
						}
						bool on = col.IsUserEnabled;
						ImGui::PushID(c);
						// By the table, not ImGui's current one: inside the popup's window there is none (the int overloads
						// read g.CurrentTable, null here).
						if (w::Check(ImGui::TableGetColumnName(table, c), on)) {
							col.IsUserEnabledNextFrame = on;  // what TableSetColumnEnabled does, applied at the next layout
						}
						ImGui::PopID();
					}
					w::Spacer(2.0f * t.scale);
				}
				if (w::LinkButton("Reset columns")) {
					// Back to the setup: every column shown at the width SetupColumns gives it (an auto-fit would size Kind to
					// its header); the sort is the table's own, put back next frame (SyncSort).
					table->IsResetAllRequest = true;
					a_view.synced = false;
					ImGui::CloseCurrentPopup();
				}
				w::Tip("Every column shown, at its default width");
				if (ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
					ImGui::CloseCurrentPopup();
				}
				ImGui::PopStyleVar();
				ImGui::EndPopup();
			}
		}
	}

	std::span<const char* const> TableColumns(DrawerTable a_table)
	{
		switch (a_table) {
		case DrawerTable::Containers:
			return kContainerColumns;
		case DrawerTable::Displays:
			return kDisplayColumns;
		case DrawerTable::Doors:
			return kDoorColumns;
		case DrawerTable::Preview:
			return kPreviewColumns;
		default:
			return {};
		}
	}

	std::span<const QuickFilter> TableQuickFilters(DrawerTable a_table)
	{
		switch (a_table) {
		case DrawerTable::Containers:
			return kContainerQuick;
		case DrawerTable::Displays:
			return kDisplayQuick;
		case DrawerTable::Preview:
			return kPreviewQuick;
		default:
			return {};
		}
	}

	const char* TableName(DrawerTable a_table)
	{
		static constexpr const char* names[] = { "containers", "displays", "doors", "preview" };
		const auto                   i = static_cast<std::size_t>(a_table);
		return i < std::size(names) ? names[i] : "";
	}

	void SyncSort(TableView& a_view)
	{
		if (!a_view.synced) {
			// After the layout: ImGui works out each column's sort directions there (a direction set before it is lost).
			(void)ImGui::TableGetSortSpecs();
			a_view.synced = true;
			const int columns = ImGui::TableGetColumnCount();
			for (int n = 0; n < columns; ++n) {
				ImGui::TableSetColumnSortDirection(n, ImGuiSortDirection_None, false);
			}
			bool append = false;
			for (const auto& k : a_view.sort) {
				if (k.column >= 0 && k.column < columns) {
					ImGui::TableSetColumnSortDirection(k.column, k.descending ? ImGuiSortDirection_Descending : ImGuiSortDirection_Ascending, append);
					append = true;
				}
			}
		}
		if (ImGuiTableSortSpecs* specs = ImGui::TableGetSortSpecs(); specs && specs->SpecsDirty) {
			a_view.sort.clear();
			for (int i = 0; i < specs->SpecsCount; ++i) {
				const auto& s = specs->Specs[i];
				a_view.sort.push_back({ s.ColumnIndex, s.SortDirection == ImGuiSortDirection_Descending });
			}
			specs->SpecsDirty = false;
		}
	}

	bool MatchesText(const TableRow& a_row, std::string_view a_filter)
	{
		const auto words = Words(a_filter);
		if (words.empty()) {
			return true;
		}
		std::string hay;
		for (const auto& c : a_row.cells) {
			hay += core::ToLower(c.text);
			hay += '\n';
		}
		return std::ranges::all_of(words, [&](const std::string& w) { return hay.find(w) != std::string::npos; });
	}

	void FilterAndSort(TableView& a_view, std::vector<TableRow>& a_rows, DrawerTable a_table)
	{
		a_view.total = static_cast<int>(a_rows.size());
		a_view.present = 0;
		a_view.kindList.clear();
		a_view.quickCount.fill(0);
		// Quick filters: a row needs one chip that is on in every group that has one on.
		const auto quick = TableQuickFilters(a_table);
		std::uint32_t groups = 0;
		std::array<int, 32> groupOfBit;
		groupOfBit.fill(-1);
		for (const auto& q : quick) {
			if (a_view.quick & q.bit) {
				groups |= 1u << q.group;
			}
			groupOfBit[static_cast<std::size_t>(std::countr_zero(q.bit))] = q.group;
		}
		const auto words = Words(a_view.filter);
		// A funnel's counts are what is left under the other columns' filters and the box (a data grid's facets): with
		// Kind = Rack, Filled with counts the racks. Its own group, or the kinds for the Kind funnel, does not count against it.
		for (const auto& r : a_rows) {
			a_view.present |= r.tags;
			const bool    text = words.empty() || MatchesText(r, a_view.filter);
			const bool    kindOk = a_view.kinds.empty() || std::ranges::any_of(a_view.kinds, [&](const std::string& k) { return core::IEquals(k, r.kind); });
			std::uint32_t matched = 0;
			for (const auto& q : quick) {
				if ((a_view.quick & q.bit) && (r.tags & q.bit)) {
					matched |= 1u << q.group;
				}
			}
			for (int b = 0; b < 32; ++b) {
				if (((r.tags >> b) & 1u) == 0) {
					continue;
				}
				const int           g = groupOfBit[static_cast<std::size_t>(b)];
				const std::uint32_t need = g >= 0 ? groups & ~(1u << g) : groups;
				a_view.quickCount[static_cast<std::size_t>(b)] += text && kindOk && (matched & need) == need ? 1 : 0;
			}
			if (!r.kind.empty()) {
				const int  add = text && matched == groups ? 1 : 0;
				const auto it = std::ranges::find_if(a_view.kindList, [&](const auto& k) { return core::IEquals(k.first, r.kind); });
				if (it == a_view.kindList.end()) {
					a_view.kindList.emplace_back(r.kind, add);
				} else {
					it->second += add;
				}
			}
		}
		std::ranges::sort(a_view.kindList, [](const auto& a, const auto& b) {
			const bool ao = a.first == "Other", bo = b.first == "Other";  // the catch-all last
			return ao != bo ? bo : CompareNoCase(a.first, b.first) < 0;
		});
		if (groups != 0 || !words.empty() || !a_view.kinds.empty()) {
			const auto hidden = [&](const TableRow& a_row) {
				if (!a_view.kinds.empty() && std::ranges::none_of(a_view.kinds, [&](const std::string& k) { return core::IEquals(k, a_row.kind); })) {
					return true;
				}
				std::uint32_t matched = 0;
				for (const auto& q : quick) {
					if ((a_view.quick & q.bit) && (a_row.tags & q.bit)) {
						matched |= 1u << q.group;
					}
				}
				return matched != groups || !MatchesText(a_row, a_view.filter);
			};
			// The selected row an edit took out of the filter stays where it was, muted (HoldSelectedRow).
			for (auto& r : a_rows) {
				r.held = r.index == a_view.held && hidden(r);
			}
			std::erase_if(a_rows, [&](const TableRow& a_row) { return !a_row.held && hidden(a_row); });
		}
		// The rows the filters keep: a held row (muted, kept while selected) is not one of them, so "0 of 46" and No row
		// matches read together with it still listed under the line.
		a_view.shown = static_cast<int>(std::ranges::count_if(a_rows, [](const TableRow& a_row) { return !a_row.held; }));
		if (a_view.sort.empty()) {
			return;
		}
		std::ranges::stable_sort(a_rows, [&](const TableRow& a_lhs, const TableRow& a_rhs) {
			for (const auto& k : a_view.sort) {
				const auto col = static_cast<std::size_t>(k.column);
				if (col >= a_lhs.cells.size() || col >= a_rhs.cells.size()) {
					continue;
				}
				const auto& l = a_lhs.cells[col];
				const auto& r = a_rhs.cells[col];
				if (l.group != r.group) {
					return l.group < r.group;  // "ignored", empty notes: after the real values either way
				}
				int c = CompareCells(l, r);
				if (k.descending) {
					c = -c;
				}
				if (c != 0) {
					return c < 0;
				}
			}
			return false;
		});
	}

	void CellText(const char* a_text, ImU32 a_colour)
	{
		const float  avail = ImGui::GetContentRegionAvail().x;
		const ImVec2 ts = ImGui::CalcTextSize(a_text);
		ImGui::PushStyleColor(ImGuiCol_Text, a_colour);
		if (ts.x <= avail) {
			ImGui::TextUnformatted(a_text);
		} else {
			const ImVec2 p = ImGui::GetCursorScreenPos();
			ImGui::RenderTextEllipsis(ImGui::GetWindowDrawList(), p, ImVec2(p.x + avail, p.y + ts.y), p.x + avail, a_text, nullptr, &ts);
			ImGui::Dummy(ImVec2(avail, ts.y));
		}
		ImGui::PopStyleColor();
	}

	namespace
	{
		int g_revealUntil = -1;  // the frame up to which a selected row out of view scrolls into it (TrackSelectedRow)
	}

	void TrackSelectedRow(DrawerTable a_table, const std::vector<TableRow>& a_rows, int a_selected, std::size_t a_edits)
	{
		static std::pair<int, std::ptrdiff_t> last[static_cast<int>(DrawerTable::Count_)];
		static std::size_t                    lastEdits[static_cast<int>(DrawerTable::Count_)]{};
		const auto at = std::ranges::find_if(a_rows, [&](const TableRow& r) { return r.index == a_selected; });
		const std::pair<int, std::ptrdiff_t> now{ a_selected, at == a_rows.end() ? -1 : at - a_rows.begin() };
		auto& seen = last[static_cast<int>(a_table)];
		auto& seenEdits = lastEdits[static_cast<int>(a_table)];
		// A new selection (or one that was filtered out and is back) is brought into sight, and so is the selected row an
		// edit moved (its role changed: the sort takes it elsewhere); a sort or a filter that only moves the row leaves the
		// scroll where the author put it.
		const bool edited = now.first == seen.first && now.second != seen.second && a_edits != seenEdits;
		const bool fresh = now.first != seen.first || (seen.second < 0 && now.second >= 0) || edited;
		seen = now;
		seenEdits = a_edits;
		if (fresh && a_selected >= 0 && at != a_rows.end()) {
			g_revealUntil = ImGui::GetFrameCount() + 2;  // the scroll lands on the next frame
		}
	}

	void HoldSelectedRow(TableView& a_view, const std::vector<TableRow>& a_rows, int a_selected)
	{
		// Decided when the selection changes: held only if the filters showed it then (a row picked in the view that the
		// filters hide stays hidden).
		if (a_selected != a_view.heldFor) {
			a_view.heldFor = a_selected;
			const auto at = std::ranges::find_if(a_rows, [&](const TableRow& r) { return r.index == a_selected; });
			a_view.held = a_selected >= 0 && at != a_rows.end() && !at->held ? a_selected : -1;
		}
	}

	void ScrollTopOnNewCell(TableView& a_view, const void* a_cell)
	{
		if (a_view.shownFor != a_cell) {
			a_view.shownFor = a_cell;
			ImGui::SetScrollY(0.0f);
		}
	}

	bool BeginDrawerTable(DrawerTable a_table, const char* a_id, int a_columns, ImGuiTableFlags a_flags)
	{
		// Without a scrollbar the table is a scrollbar narrower, so its columns keep the width they have with one (as a
		// stable gutter): the last frame's state decides, a frame's lag at the most when the bar comes or goes.
		static bool bar[static_cast<int>(DrawerTable::Count_)]{};
		bool&       had = bar[static_cast<int>(a_table)];
		const float sb = ImGui::GetStyle().ScrollbarSize;
		const float wide = ImGui::GetContentRegionAvail().x;
		// Below this the fixed Kind and Height columns crowd out the name and role. Scroll the
		// table horizontally at its readable width, keeping the first column in view on entry.
		const float minimum = (a_table == DrawerTable::Displays ? 36.0f : 30.0f) * ImGui::GetFontSize();
		const bool scroll = wide - sb < minimum;
		if (scroll) {
			a_flags |= ImGuiTableFlags_ScrollX | ImGuiTableFlags_SizingStretchSame;
		}
		if (!ImGui::BeginTable(a_id, a_columns, a_flags, ImVec2(had || wide <= sb + 1.0f ? 0.0f : std::floor(wide - sb), 0.0f), scroll ? minimum : 0.0f)) {
			return false;
		}
		if (const ImGuiTable* tb = ImGui::GetCurrentTable(); tb && tb->InnerWindow && tb->InnerWindow != tb->OuterWindow) {
			had = tb->InnerWindow->ScrollbarY;
		}
		return true;
	}

	bool RowSelectable(const char* a_text, bool a_selected, ImGuiSelectableFlags a_flags, const char* a_muted)
	{
		const auto&  t = w::Th();
		const ImVec2 p = ImGui::GetCursorScreenPos();
		const float  avail = ImGui::GetContentRegionAvail().x;
		const bool   pressed = ImGui::Selectable("##row", a_selected, a_flags);
		if (a_selected && ImGui::GetFrameCount() <= g_revealUntil && !ImGui::IsItemVisible()) {
			ImGui::SetScrollHereY(0.5f);  // it moved under the sort, or was picked in a view: brought into sight
		}
		const ImVec2 ts = ImGui::CalcTextSize(a_text);
		if (a_selected) {
			// Selected reads apart from hovered: the 2 px bar at the row's left over its full height, as the rail's rows.
			const ImVec2 rmin = ImGui::GetItemRectMin(), rmax = ImGui::GetItemRectMax();
			ImGui::GetWindowDrawList()->AddRectFilled(rmin, ImVec2(rmin.x + std::round(2.0f * t.scale), rmax.y), t.accent);
		}
		// The word goes when it would leave the name under three font sizes: the name is what the row is.
		const float  wordW = a_muted && *a_muted ? ImGui::CalcTextSize(a_muted).x + t.gap : 0.0f;
		const bool   word = wordW > 0.0f && avail - wordW >= std::min(ts.x, 3.0f * ImGui::GetFontSize());
		const float  room = std::max(0.0f, avail - (word ? wordW : 0.0f));
		ImDrawList*  dl = ImGui::GetWindowDrawList();
		ImGui::RenderTextEllipsis(dl, p, ImVec2(p.x + room, p.y + ts.y), p.x + room, a_text, nullptr, &ts);
		if (word) {
			dl->AddText(ImVec2(std::floor(p.x + std::min(ts.x, room) + t.gap), p.y), t.muted, a_muted);
		}
		return pressed;
	}

	namespace
	{
		// The bar in `a_room`: "N of M" kept while the box can narrow for it (down to 90 px), else the box alone.
		struct BarLayout
		{
			float countW{ 0.0f };  // the count and the gap after it; 0: no count
			float boxW{ 0.0f };
		};
		BarLayout LayoutBar(const TableView& a_view, float a_room)
		{
			const auto& t = w::Th();
			const float least = std::round(90.0f * t.scale);
			BarLayout   l;
			if (const auto count = CountText(a_view); !count.empty() && a_room - (w::TextWidth(count.c_str()) + t.gap) >= least) {
				l.countW = w::TextWidth(count.c_str()) + t.gap;
			}
			l.boxW = std::clamp(a_room - l.countW, least, BoxWidth());
			return l;
		}
	}

	float FilterBarWidth(const TableView& a_view, float a_room)
	{
		const auto l = LayoutBar(a_view, a_room);
		return l.countW + l.boxW;
	}

	std::string FilterSummary(const TableView& a_view, DrawerTable a_table)
	{
		std::string out;
		const auto  add = [&](const std::string& a_part) { out += (out.empty() ? "" : ", ") + a_part; };
		for (const auto& q : TableQuickFilters(a_table)) {
			if (a_view.quick & q.bit) {
				add(q.label);
			}
		}
		for (const auto& k : a_view.kinds) {
			add(k);
		}
		if (const auto words = std::string(a_view.filter); !Words(words).empty()) {
			add("\"" + words + "\"");
		}
		return out;
	}

	bool AnyFilter(const TableView& a_view)
	{
		return a_view.quick != 0 || !a_view.kinds.empty() || !Words(a_view.filter).empty();
	}

	void ClearFilters(TableView& a_view)
	{
		a_view.quick = 0;
		a_view.kinds.clear();
		a_view.filter.clear();
	}

	void DrawFilterBar(TableView& a_view, DrawerTable a_table, float a_room)
	{
		const auto& t = w::Th();
		ImGui::PushID(TableName(a_table));
		const float least = std::round(90.0f * t.scale);
		if (a_room < least) {
			// No room for a box (150 % text, a narrow window): a magnifier at the row's end that opens it, in accent while
			// a filter is on, so the chevron after it stays in the drawer.
			// The count ("12 of 64") before it while rows are hidden, when the row has room for both.
			const float       bw = w::PopoverWidth("", w::Icon::Search);
			const auto        count = CountText(a_view);
			const float       countW = count.empty() ? 0.0f : ImGui::CalcTextSize(count.c_str()).x + t.gap;
			const bool        showCount = countW > 0.0f && a_room >= bw + countW;
			ImGui::SetCursorPosX(ImGui::GetCursorPosX() + std::max(0.0f, std::floor(a_room - bw - (showCount ? countW : 0.0f))));
			if (showCount) {
				ImGui::AlignTextToFramePadding();
				w::Muted(count.c_str());
				ImGui::SameLine(0.0f, t.gap);
			}
			const std::string tip = a_view.filter.empty() ? std::string("Filter rows") : "Filter rows: " + a_view.filter;
			if (w::BeginPopover("filterbtn", "", w::Icon::Search, 0, tip.c_str(), nullptr, AnyFilter(a_view))) {
				if (ImGui::IsWindowAppearing()) {
					ImGui::SetKeyboardFocusHere();  // the box's text field
				}
				w::SearchBox("filter", a_view.filter, "Filter rows", BoxWidth());
				// The count on the box's row, right-aligned in room kept for the longest it can read: typing never moves
				// the box or resizes the popover.
				{
					ImGui::SameLine(0.0f, t.gap);
					const auto   shown = CountText(a_view);
					const float  room = ImGui::CalcTextSize(std::format("{} of {}", a_view.total, a_view.total).c_str()).x;
					const ImVec2 at = ImGui::GetCursorScreenPos();
					ImGui::Dummy(ImVec2(room, t.inputH));
					if (!shown.empty()) {
						const ImVec2 ts = ImGui::CalcTextSize(shown.c_str());
						ImGui::GetWindowDrawList()->AddText(ImVec2(std::floor(at.x + room - ts.x), std::floor(at.y + (t.inputH - ts.y) * 0.5f)), t.muted, shown.c_str());
					}
				}
				// The first Esc clears the text, the next closes: the popup sees Esc once the field has let it go.
				if (ImGui::IsKeyPressed(ImGuiKey_Escape, false) && !ImGui::IsAnyItemActive() && a_view.filter.empty()) {
					ImGui::CloseCurrentPopup();
				}
				w::EndPopover();
			}
			ImGui::PopID();
			return;
		}
		// Short of room (the Where items go controls share the row): the box narrows for the count, down to 90 px; only
		// then does the count go (LayoutBar, which FilterBarWidth places by).
		const auto l = LayoutBar(a_view, a_room);
		if (l.countW > 0.0f) {
			ImGui::AlignTextToFramePadding();
			w::Muted(CountText(a_view).c_str());
			ImGui::SameLine(0.0f, t.gap);
		}
		// The magnifier in accent while any filter is on, a column's funnel too: the rows read as filtered from the box.
		w::SearchBox("filter", a_view.filter, "Filter rows", l.boxW, AnyFilter(a_view));
		ImGui::PopID();
	}

	std::optional<DrawerTable> ParseTableName(std::string_view a_text)
	{
		for (int i = 0; i < static_cast<int>(DrawerTable::Count_); ++i) {
			if (core::IEquals(a_text, TableName(static_cast<DrawerTable>(i)))) {
				return static_cast<DrawerTable>(i);
			}
		}
		return std::nullopt;
	}

	std::optional<SortArg> ParseSortArg(std::string_view a_text, std::string* a_error)
	{
		auto fail = [&](std::string a_why) -> std::optional<SortArg> {
			if (a_error) {
				*a_error = std::move(a_why);
			}
			return std::nullopt;
		};
		const auto colon = a_text.find(':');
		if (colon == std::string_view::npos) {
			return fail("--sort wants table:column[:desc] (containers, displays, doors or preview)");
		}
		const auto table = ParseTableName(a_text.substr(0, colon));
		if (!table) {
			return fail("--sort: no table named \"" + std::string(a_text.substr(0, colon)) + "\" (containers, displays, doors, preview)");
		}
		auto column = a_text.substr(colon + 1);
		bool desc = false;
		if (const auto last = column.rfind(':'); last != std::string_view::npos) {
			const auto dir = column.substr(last + 1);
			if (core::IEquals(dir, "desc")) {
				desc = true;
			} else if (!core::IEquals(dir, "asc")) {
				return fail("--sort: the direction is asc or desc, not \"" + std::string(dir) + "\"");
			}
			column = column.substr(0, last);
		}
		const auto columns = TableColumns(*table);
		int        index = -1;
		for (std::size_t i = 0; i < columns.size(); ++i) {
			// The header, or the header without its unit: "Height" names "Height (m)".
			const std::string_view name(columns[i]);
			const auto             unit = name.find(" (");
			if (!name.starts_with("##") && (core::IEquals(column, name) || (unit != std::string_view::npos && core::IEquals(column, name.substr(0, unit))))) {
				index = static_cast<int>(i);
			}
		}
		if (index < 0 && !column.empty() && column.size() <= 2 && std::ranges::all_of(column, [](char c) { return c >= '0' && c <= '9'; })) {
			const int n = std::stoi(std::string(column));
			if (n >= 1 && n <= static_cast<int>(columns.size()) && !std::string_view(columns[static_cast<std::size_t>(n - 1)]).starts_with("##")) {
				index = n - 1;
			}
		}
		if (index < 0) {
			std::string names;
			for (const char* c : columns) {
				if (!std::string_view(c).starts_with("##")) {
					names += names.empty() ? "" : ", ";
					names += core::ToLower(c);
				}
			}
			return fail("--sort: " + std::string(TableName(*table)) + " has no column \"" + std::string(column) + "\" (" + names + ")");
		}
		return SortArg{ *table, { index, desc } };
	}

	std::optional<std::uint32_t> QuickFilterBit(DrawerTable a_table, std::string_view a_label)
	{
		for (const auto& q : TableQuickFilters(a_table)) {
			if (core::IEquals(a_label, q.label)) {
				return q.bit;
			}
		}
		return std::nullopt;
	}
}
