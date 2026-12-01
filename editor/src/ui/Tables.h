#pragma once

// The drawer's tables (docs/EDITOR-UX.md §2.5): sort by any column (Shift+click adds a column), a filter box and
// quick filters per table, remembered for the session. A table builds one TableRow per object with a value per
// column; FilterAndSort gives the rows to draw in order. Each row keeps its own index (a reference, a door, a
// preview container), so selection, Ctrl+click and double-click never depend on the row's position.

#include <array>
#include <cstdint>
#include <limits>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <imgui.h>

namespace dova::editor::ui
{
	// The drawer's tables, in the tab order (EditorApp::DrawerTab).
	enum class DrawerTable
	{
		Containers,
		Displays,
		Doors,
		Preview,
		Count_
	};

	// One column's value in a row: the text (what the filter box searches; text columns sort by it, ignoring case),
	// a number (sorts numerically when set) and a group that orders before the value in either direction (1: after
	// every real value, such as "ignored" or an empty note; -1: before, the master).
	struct TableCell
	{
		std::string text;
		double      number{ std::numeric_limits<double>::quiet_NaN() };
		int         group{ 0 };
	};

	// A cell that sorts before (-1) or after (1) the real values, whichever the direction.
	[[nodiscard]] inline TableCell Grouped(std::string a_text, int a_group)
	{
		TableCell c;
		c.text = std::move(a_text);
		c.group = a_group;
		return c;
	}

	struct TableRow
	{
		int                    index{ -1 };  // what the row shows (a reference index, a door index, a preview container)
		std::vector<TableCell> cells;        // one per column
		std::uint32_t          tags{ 0 };    // the quick filters it matches (bits)
		std::string            kind;         // the object's kind (its base name) for the Kind popover; empty: none
		bool                   held{ false };  // FilterAndSort: the filters hide it, kept as the selected row (draw it muted)
	};

	struct SortKey
	{
		int  column{ 0 };
		bool descending{ false };
	};

	// A quick filter: a check in the funnel popover of the column it describes (`column`; EDITOR-UX.md §2.5). Filters
	// of one group combine with "or" (a role, a kind), groups with "and". `ifPresent`: shown only when a row matches
	// it (the display kinds of the home).
	struct QuickFilter
	{
		const char*   label;
		std::uint32_t bit;
		int           group;
		int           column;
		const char*   tip;
		bool          ifPresent{ false };
	};

	// One table's sort and filter, for the session (not in state.json).
	struct TableView
	{
		std::vector<SortKey> sort;             // empty: the table's own order
		bool                 synced{ false };  // `sort` given to ImGui's table (its first draw, or --sort)
		std::string          filter;           // the box: every word must be in one of the row's columns
		std::uint32_t        quick{ 0 };       // the quick filters on
		std::uint32_t        present{ 0 };     // the quick filters some row matches (last frame)
		std::vector<std::string> kinds;        // the Kind popover's picks (none: every kind)
		std::vector<std::pair<std::string, int>> kindList;  // the kinds in the table and their rows (last frame)
		int                  shown{ 0 }, total{ 0 };  // rows after the filters, rows in all (last frame: "N of M")
		int                  openFilter{ -1 };        // a column whose funnel opens on the next header draw (--popover kind: 1)
		std::vector<std::string> headerTips;          // per column, the header's tooltip (empty: none); the table sets it each frame
		bool                 narrow{ false };         // last frame: the drawer too narrow for Reference and Notes (Drawer.cpp)
		std::array<int, 32>  quickCount{};            // per quick filter bit: the rows that match it (last frame), the funnels' counts
		int                  held{ -1 };              // the selected row's index while the filters would hide it after an edit (HoldSelectedRow)
		int                  heldFor{ -2 };           // the selection `held` was decided for
		const void*          shownFor{ nullptr };     // the cell the table last showed: another starts at the top
	};

	// The table's column headers (TableSetupColumn uses them; --sort names them) and quick filters.
	[[nodiscard]] std::span<const char* const> TableColumns(DrawerTable a_table);
	[[nodiscard]] std::span<const QuickFilter> TableQuickFilters(DrawerTable a_table);
	[[nodiscard]] const char*                  TableName(DrawerTable a_table);  // containers, displays, doors, preview (--tab)

	// The flags every drawer table adds: sortable, Shift+click for more columns, a third click back to the table's order.
	inline constexpr ImGuiTableFlags kSortableTable = ImGuiTableFlags_Sortable | ImGuiTableFlags_SortMulti | ImGuiTableFlags_SortTristate;

	// Call between TableSetupColumn and the rows: the first time it gives `a_view.sort` to ImGui's table, afterwards
	// it takes the header clicks into it.
	void SyncSort(TableView& a_view);
	// BeginTable for a drawer table that scrolls: the rows' width never changes with the scrollbar (a filter that brings
	// it or takes it away would slide the headers and their funnels under the pointer), the scrollbar's room kept free.
	bool BeginDrawerTable(DrawerTable a_table, const char* a_id, int a_columns, ImGuiTableFlags a_flags);
	// The header row (TableHeadersRow) with the table's filters in it: a column with quick filters (and the Kind
	// column of Containers, with the objects' kinds) ends in a funnel, accent while a filter of its is on, that opens
	// the checks. The columns in `a_rightMask` (bit n: column n) are right-aligned, as their cells are: numbers sit
	// on one right edge (EDITOR-UX.md §3.5), the sort arrow at the name's left. Draw those cells with RightText.
	void TableHeaders(DrawerTable a_table, TableView& a_view, std::uint32_t a_rightMask);
	void RightText(const char* a_text);
	// A cell's text on one line in `a_colour`, cut with "..." at the column's edge rather than running under the next
	// column (the row's tooltip and the Selection panel have all of it).
	void CellText(const char* a_text, ImU32 a_colour);
	// A row's first cell: the whole row selects, and its name is cut with "..." at the column's edge, as CellText.
	// `a_muted` (a door's "interior", the master's "master") follows the name in muted, a gap after it; the name is cut
	// first, so the word keeps its room, unless that would leave the name under three font sizes: then the word goes.
	bool RowSelectable(const char* a_text, bool a_selected, ImGuiSelectableFlags a_flags, const char* a_muted = nullptr);
	// After FilterAndSort: when the selected row (`a_selected`, a ref index) is a new one, its RowSelectable scrolls it into
	// view if it is out of it, and so does the selected row an edit moves (`a_edits`: the undo history's position, which
	// every edit, undo and redo moves). A sort or a filter that only moves it leaves the scroll alone (the top stays in sight).
	void TrackSelectedRow(DrawerTable a_table, const std::vector<TableRow>& a_rows, int a_selected, std::size_t a_edits = 0);
	// After FilterAndSort: the selected row the filters showed when it was selected stays in the table (FilterAndSort keeps
	// it, `held`) until the selection changes, so an edit that takes it out of the filter never loses it from sight.
	void HoldSelectedRow(TableView& a_view, const std::vector<TableRow>& a_rows, int a_selected);
	// After BeginDrawerTable: a table showing another cell than last frame starts scrolled to its top.
	void ScrollTopOnNewCell(TableView& a_view, const void* a_cell);
	// Drops the rows the box and the quick filters hide, then sorts the rest stably by `a_view.sort` (the rows come
	// in the table's own order). Updates the view's counts.
	void FilterAndSort(TableView& a_view, std::vector<TableRow>& a_rows, DrawerTable a_table);
	// The box's words, all found (ignoring case) in the row's text.
	[[nodiscard]] bool MatchesText(const TableRow& a_row, std::string_view a_filter);

	// The tab row's right side: "N of M" when rows are hidden, then the box (the filters are in the headers). Width
	// first (to right-align it), then Draw at the cursor.
	[[nodiscard]] float FilterBarWidth(const TableView& a_view, float a_room);  // what DrawFilterBar draws in `a_room`
	void                DrawFilterBar(TableView& a_view, DrawerTable a_table, float a_room);  // a_room: the width it may take
	// What hides the rows, in the funnels' words ("Plaque, \"moth\""), and the way back (an empty table's link).
	[[nodiscard]] std::string FilterSummary(const TableView& a_view, DrawerTable a_table);
	void                      ClearFilters(TableView& a_view);
	[[nodiscard]] bool        AnyFilter(const TableView& a_view);  // a quick filter, a kind or words in the box: rows may be hidden

	// The command line: "--sort table:column[:desc]" (column by header or number from 1) and "--quick chip".
	struct SortArg
	{
		DrawerTable table{ DrawerTable::Containers };
		SortKey     key;
	};
	[[nodiscard]] std::optional<SortArg>      ParseSortArg(std::string_view a_text, std::string* a_error = nullptr);
	[[nodiscard]] std::optional<DrawerTable>  ParseTableName(std::string_view a_text);
	[[nodiscard]] std::optional<std::uint32_t> QuickFilterBit(DrawerTable a_table, std::string_view a_label);  // nullopt: none of that name
}
