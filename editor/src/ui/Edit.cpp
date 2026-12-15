// Editing helpers (docs/EDITOR.md §3.7): undo/redo for every change to the template (Ctrl+Z / Ctrl+Y; a text
// field is one step once it loses focus), multi-select (Ctrl+click, box drag) with a bulk editor in the Selection
// panel, and Delete.

#include <algorithm>
#include <format>

#include <imgui.h>
#include <imgui_internal.h>
#include <imgui_stdlib.h>

#include "Util.h"
#include "ui/App.h"
#include "ui/Common.h"

namespace dova::editor::ui
{
	namespace
	{
		constexpr std::size_t kUndoDepth = 200;
	}

	using namespace detail;

	void EditorApp::TrackUndo()
	{
		if (!_cell) {
			return;
		}
		if (!_cell->dirty) {
			_cell->cleanJson = _cell->json;
		}
		if (_undoOwner != _cell.get()) {
			// Another cell: the same home keeps its history (the template came along), a new home starts afresh.
			if (_cell->json != _lastJson) {
				_undo.clear();
				_redo.clear();
			}
			_undoOwner = _cell.get();
			_lastLayout = _cell->layout;
			_lastJson = _cell->json;
			return;
		}
		// A field left for another (Tab, a click straight into the next one) is a step of its own: the next field keeps
		// an item active, so without this two fields would undo as one.
		const ImGuiID active = ImGui::GetActiveID();
		const bool    moved = active != 0 && _lastActiveId != 0 && active != _lastActiveId;
		_lastActiveId = active;
		if ((ImGui::IsAnyItemActive() && !moved) || _cell->json == _lastJson) {
			return;  // typing or dragging: one step when it is done
		}
		_undo.push_back(std::move(_lastLayout));
		if (_undo.size() > kUndoDepth) {
			_undo.erase(_undo.begin());
		}
		_redo.clear();
		++_historyPos;
		_lastLayout = _cell->layout;
		_lastJson = _cell->json;
		// A change that undoes another by hand (a suggestion accepted, then rejected) is clean again, as Undo is.
		_cell->dirty = _cell->json != _cell->cleanJson;
		SyncCellToDraft();  // a home of the rail keeps the change in its draft (Save N drafts, the rail's dot)
		ResetReviewedWhenClean();
	}

	void EditorApp::Undo()
	{
		if (!_cell || _undo.empty()) {
			return;
		}
		_redo.push_back(_cell->layout);
		_cell->layout = std::move(_undo.back());
		_undo.pop_back();
		++_historyPos;
		Revalidate(*_cell);
		_cell->dirty = _cell->json != _cell->cleanJson;  // undone back to what was opened or saved: clean
		_lastLayout = _cell->layout;
		_lastJson = _cell->json;
		ResetReviewedWhenClean();
	}

	void EditorApp::ResetReviewedWhenClean()
	{
		// Undone back to the file (or the draft as made): the home's draft is as it was, and the rail and title drop
		// their unsaved dots with the status row's.
		if (!_cell || _cell->dirty || _cellDraft < 0 || !_homes || static_cast<std::size_t>(_cellDraft) >= _homes->entries.size() || !_cell->filePath.empty()) {
			return;
		}
		auto& e = _homes->entries[static_cast<std::size_t>(_cellDraft)];
		if (e.draft && _cell->layout.cell && e.draft->layout.cell && *_cell->layout.cell == *e.draft->layout.cell) {
			e.draft->layout = _cell->layout;
			e.reviewed = false;
		}
	}

	void EditorApp::Redo()
	{
		if (!_cell || _redo.empty()) {
			return;
		}
		_undo.push_back(_cell->layout);
		_cell->layout = std::move(_redo.back());
		_redo.pop_back();
		++_historyPos;
		Revalidate(*_cell);
		_cell->dirty = _cell->json != _cell->cleanJson;  // undone back to what was opened or saved: clean
		_lastLayout = _cell->layout;
		_lastJson = _cell->json;
		ResetReviewedWhenClean();
	}

	bool EditorApp::IsSelected(int a_index) const
	{
		return a_index >= 0 && (a_index == _selectedRef || std::ranges::find(_multi, a_index) != _multi.end());
	}

	std::vector<int> EditorApp::Selection() const
	{
		std::vector<int> out;
		if (_selectedRef >= 0) {
			out.push_back(_selectedRef);
		}
		for (const int i : _multi) {
			if (i >= 0 && std::ranges::find(out, i) == out.end()) {
				out.push_back(i);
			}
		}
		return out;
	}

	void EditorApp::ToggleMulti(int a_index)
	{
		if (a_index < 0) {
			return;
		}
		if (a_index == _selectedRef) {
			_selectedRef = _multi.empty() ? -1 : _multi.front();
			if (!_multi.empty()) {
				_multi.erase(_multi.begin());
			}
		} else if (const auto it = std::ranges::find(_multi, a_index); it != _multi.end()) {
			_multi.erase(it);
		} else if (_selectedRef < 0) {
			_selectedRef = a_index;
		} else {
			_multi.push_back(a_index);
		}
	}

	void EditorApp::BoxSelect(const std::vector<int>& a_indices, bool a_add)
	{
		if (!a_add) {
			_selectedRef = -1;
			_multi.clear();
		}
		for (const int i : a_indices) {
			if (!IsSelected(i)) {
				if (_selectedRef < 0) {
					_selectedRef = i;
				} else {
					_multi.push_back(i);
				}
			}
		}
		if (!a_indices.empty()) {
			_panel = Panel::Selection;
		}
	}

	void EditorApp::ClickRef(OpenCell& /*a_cell*/, int a_index)
	{
		if (ImGui::GetIO().KeyCtrl) {
			ToggleMulti(a_index);
			_panel = Panel::Selection;
			return;
		}
		SelectInView(a_index);
	}

	void EditorApp::DrawBulkEditor(OpenCell& a_cell)
	{
		const auto sel = Selection();
		auto&      layout = a_cell.layout;
		int        containers = 0, displays = 0;
		std::vector<core::FormRef> refs;
		for (const int i : sel) {
			const auto& r = a_cell.info.refs[static_cast<std::size_t>(i)];
			if (r.IsContainer() && !r.display) {
				++containers;
				refs.push_back(a_cell.lo->ToFormRef(r.key));
			} else if (r.display) {
				++displays;
			}
		}
		w::Heading(std::format("{} selected", sel.size()).c_str());
		{
			// What is there, no zeros ("3 containers", "2 containers · 1 display").
			std::string kinds;
			const auto  part = [&](std::size_t a_n, const char* a_one, const char* a_many) {
				if (a_n > 0) {
					kinds += std::format("{}{} {}", kinds.empty() ? "" : " · ", a_n, a_n == 1 ? a_one : a_many);
				}
			};
			part(static_cast<std::size_t>(containers), "container", "containers");
			part(static_cast<std::size_t>(displays), "display", "displays");
			part(sel.size() - static_cast<std::size_t>(containers + displays), "other", "other");
			w::Muted(kinds.c_str());
		}
		if (containers == 0) {
			w::Spacer();
			w::MutedWrapped("Select containers to edit them together");
			return;
		}
		if (!CellInHome(a_cell)) {
			w::Spacer();
			w::MutedWrapped("This cell is not part of the home");
			// The single selection's way in (Roles.cpp), so the bulk editor is one click away.
			if (w::Button("Add this cell to the home")) {
				core::HomeCell hc;
				hc.cell = a_cell.lo->ToFormRef(a_cell.info.key);
				hc.label = a_cell.info.name;
				layout.cells.push_back(std::move(hc));
				a_cell.dirty = true;
				Revalidate(a_cell);
			}
			w::Tip("Lists the cell in the template's cells: its containers and displays can then be used");
			return;
		}
		bool changed = false;
		// The respawning ones of the selection (the Role list keeps them off-limits).
		std::vector<core::FormRef> respawning;
		for (const int i : sel) {
			const auto& r = a_cell.info.refs[static_cast<std::size_t>(i)];
			if (r.IsContainer() && !r.display && r.respawns) {
				respawning.push_back(a_cell.lo->ToFormRef(r.key));
			}
		}
		// Runs `a_fn` on each container's entry (listing it first when it is not); `a_skipRespawning` leaves the respawning
		// ones as they are, not even listed. Returns how many it ran on.
		auto forEach = [&](const std::function<void(core::ContainerBinding&)>& a_fn, bool a_skipRespawning = false) -> std::size_t {
			std::size_t n = 0;
			for (std::size_t k = 0; k < refs.size(); ++k) {
				if (layout.IsAnyMaster(refs[k]) || (a_skipRespawning && std::ranges::contains(respawning, refs[k]))) {
					continue;
				}
				auto* b = layout.FindContainer(refs[k]);
				if (!b) {
					core::ContainerBinding nb;
					nb.ref = refs[k];
					for (const int i : sel) {
						if (a_cell.lo->ToFormRef(a_cell.info.refs[static_cast<std::size_t>(i)].key) == refs[k]) {
							nb.label = GameName(a_cell.info.refs[static_cast<std::size_t>(i)]);
						}
					}
					layout.containers.push_back(std::move(nb));
					b = &layout.containers.back();
				}
				a_fn(*b);
				++n;
			}
			changed = true;
			return n;
		};
		// The single Selection panel's order (Roles.cpp): Role under its head, then Categories and Note as field labels.
		// The Role list's words; a respawning container stays off-limits, as its own Role list allows.
		std::size_t flagged = 0;     // respawning, or the respawn flag in a cell that never resets (the chip's)
		std::size_t flaggedOff = 0;  // of those, the ones off-limits: safe
		for (const int i : sel) {
			const auto& r = a_cell.info.refs[static_cast<std::size_t>(i)];
			if (r.IsContainer() && !r.display && (r.respawns || r.respawnFlag)) {
				++flagged;
				const auto* b = layout.FindContainer(a_cell.lo->ToFormRef(r.key));
				flaggedOff += b && b->ignored ? 1 : 0;
			}
		}
		w::SectionHead("Role");
		// What they are now, as a choice (Sorted first, as the single Selection panel's Role radios): one segment on when
		// they all agree, none and "Mixed" when they differ or are not listed. A click sets it on all of them.
		int sorted = 0, offLimits = 0, notListed = 0;
		for (const auto& ref : refs) {
			if (layout.IsAnyMaster(ref)) {
				continue;
			}
			const auto* b = layout.FindContainer(ref);
			++(!b ? notListed : b->ignored ? offLimits : sorted);
		}
		const int states = (sorted > 0) + (offLimits > 0) + (notListed > 0);
		int       role = states != 1 || notListed > 0 ? -1 : offLimits == 0 ? 0 : 1;
		static constexpr const char* kRoles[] = { "Sorted", "Off-limits" };
		static constexpr const char* kRoleTips[] = { "Dova Stash sorts into all of them", "Dova Stash never touches any of them" };
		if (w::Segmented("bulkrole", role, kRoles, kRoleTips)) {
			std::size_t set = 0, skipped = 0;
			if (role == 0) {
				// A respawning container stays off-limits (or not listed): skipped, and said so below.
				set = forEach([&](core::ContainerBinding& b) { b.ignored = false; }, true);
				skipped = static_cast<std::size_t>(
					std::ranges::count_if(refs, [&](const core::FormRef& f) { return !layout.IsAnyMaster(f) && std::ranges::contains(respawning, f); }));
			} else {
				set = forEach([&](core::ContainerBinding& b) {
					b.ignored = true;
					if (b.note.empty() && std::ranges::contains(respawning, b.ref)) {
						b.note = "Respawns: what you store here can disappear.";
					}
				});
			}
			SetStatus(skipped > 0 ? std::format("Set {} · skipped {} respawning", set, skipped) : std::format("Set {}", set),
				skipped > 0 ? w::Kind::Warn : w::Kind::Ok);
		}
		if (states > 1 || notListed > 0) {
			std::string mixed;
			const auto  part = [&](int a_n, const char* a_word) {
				if (a_n > 0) {
					mixed += std::format("{}{} {}", mixed.empty() ? "" : ", ", a_n, a_word);
				}
			};
			part(sorted, "sorted");
			part(offLimits, "off-limits");
			part(notListed, "not listed");
			ImGui::SameLine(0.0f, w::Th().pad);
			ImGui::AlignTextToFramePadding();
			w::Muted((states > 1 ? "Mixed: " + mixed : std::string("Not listed")).c_str());
		} else if (states == 0 && !refs.empty()) {
			// Only masters among them (a master and a rack, say): neither segment is on, and this says why.
			ImGui::SameLine(0.0f, w::Th().pad);
			ImGui::AlignTextToFramePadding();
			w::Muted("Master: stays as it is");
		}
		if (!respawning.empty()) {
			w::Tip(std::format("{} of them respawn{} and stay{} off-limits", respawning.size(), respawning.size() == 1 ? "s" : "",
				respawning.size() == 1 ? "s" : "").c_str());
		}
		if (flagged > 0) {
			// In sight, as the single selection's chip: what is stored there can disappear; off-limits, it is safe.
			const bool safe = flaggedOff == flagged;
			const auto text = std::format("{} of them respawn{}{}", flagged, flagged == 1 ? "s" : "", safe ? " · off-limits, safe" : "");
			w::Status(text.c_str(), safe ? w::Kind::Neutral : w::Kind::Warn, ImGui::GetTextLineHeight());
			w::Tip(respawning.empty() ? "The respawn flag, in a cell that never resets: accepted"
			                          : std::format("{} respawn{} and stay{} off-limits; the rest carry the respawn flag in a cell that never resets",
			                                respawning.size(), respawning.size() == 1 ? "s" : "", respawning.size() == 1 ? "s" : "")
			                                .c_str());
		}
		// Every one of them off-limits: nothing to give them (an off-limits container takes no categories), so the categories
		// go and a line says why.
		const bool allOff = offLimits > 0 && sorted == 0 && notListed == 0;
		if (allOff) {
			w::FieldLabel("Categories");
			w::MutedWrapped("Off-limits containers take no categories");
		} else {
		// Categories any of them has, with how many have it: the x takes one away from all.
		w::FieldLabel("Categories");
		std::vector<std::pair<std::string, int>> have;
		for (const auto& ref : refs) {
			if (const auto* b = layout.FindContainer(ref)) {
				for (const auto& c : b->categories) {
					auto it = std::ranges::find_if(have, [&](const auto& h) { return h.first == c; });
					if (it == have.end()) {
						have.emplace_back(c, 1);
					} else {
						++it->second;
					}
				}
			}
		}
		if (have.empty()) {
			w::Muted("none");
		}
		const float rightX = ImGui::GetCursorScreenPos().x + ImGui::GetContentRegionAvail().x;
		for (std::size_t k = 0; k < have.size(); ++k) {
			const auto& [c, n] = have[k];
			ImGui::PushID(static_cast<int>(k));
			// By name, as the single Selection panel's chips ("Poisons 1/3"); the id is in the tooltip.
			const auto text = std::format("{} {}/{}##{}", CategoryText(c), n, containers, c);
			if (k > 0) {
				w::FlowNext(w::ChipWidth(text.c_str(), true, false, true), rightX);
			}
			if (w::ChipClose(text.c_str(), w::Kind::Accent, CategoryColour(c))) {
				const std::string cat = c;
				forEach([&](core::ContainerBinding& b) { std::erase(b.categories, cat); });
			}
			w::Tip(std::format("{}\nTake it away from all of them", c).c_str());
			ImGui::PopID();
		}
		std::vector<std::string> add;
		w::FieldLabel("Give all of them");
		if (CategoryEditor("bulkadd", add, false) && !add.empty()) {
			forEach([&](core::ContainerBinding& b) {
				if (!b.ignored && std::ranges::find(b.categories, add.back()) == b.categories.end()) {
					b.categories.push_back(add.back());
				}
			}, true);  // a respawning one is never given a place to store things
		}
		ImGui::BeginDisabled(have.empty());  // nothing to clear
		if (w::Button("Clear their categories")) {
			forEach([](core::ContainerBinding& b) { b.categories.clear(); });
		}
		ImGui::EndDisabled();
		if (have.empty()) {
			w::Tip("None of them has a category");
		}
		}  // allOff
		// The note box starts on what this selection shares: their note when they all have the same one, else empty. A
		// new selection starts over, so a note typed for the last one never lands on these.
		w::FieldLabel("Note");
		{
			std::size_t key = refs.size();
			for (const auto& ref : refs) {
				key = key * 1000003u ^ std::hash<std::string>{}(ref.ToString());
			}
			// An undo or redo (or another edit) moves the history: the box reads their note again, so a note Ctrl+Z took
			// away is not left in it to be written back.
			key = key * 1000003u ^ _historyPos;
			if (key != _bulkNoteSel) {
				_bulkNoteSel = key;
				std::optional<std::string> shared;
				bool                       same = true;
				for (const auto& ref : refs) {
					const auto* b = layout.FindContainer(ref);
					const auto  n = b ? b->note : std::string{};
					if (!shared) {
						shared = n;
					} else if (*shared != n) {
						same = false;
					}
				}
				_bulkNote = same && shared ? *shared : std::string{};
			}
		}
		ImGui::InputTextMultiline("##bulknote", &_bulkNote, ImVec2(-FLT_MIN, ImGui::GetTextLineHeight() * 2.5f));
		if (w::Button("Set on all")) {
			const std::size_t n = forEach([&](core::ContainerBinding& b) { b.note = _bulkNote; });
			SetStatus(std::format("Set on {}", n));
		}
		w::Spacer();
		if (w::LinkButton("Clear the selection")) {
			Select(-1);
		}
		w::Tip("Esc");
		if (changed) {
			a_cell.dirty = true;
			Revalidate(a_cell);
		}
	}

	void EditorApp::GiveCategoryToSelection(const std::string& a_pattern)
	{
		if (!_cell || !CellInHome(*_cell)) {
			return;
		}
		auto& layout = _cell->layout;
		int   given = 0;
		for (const int i : Selection()) {
			const auto& r = _cell->info.refs[static_cast<std::size_t>(i)];
			if (!r.IsContainer() || r.display) {
				continue;
			}
			const auto ref = _cell->lo->ToFormRef(r.key);
			if (layout.IsAnyMaster(ref)) {
				continue;  // the master takes what has no other place
			}
			auto* b = layout.FindContainer(ref);
			if (!b) {
				core::ContainerBinding nb;
				nb.ref = ref;
				nb.label = GameName(r);
				layout.containers.push_back(std::move(nb));
				b = &layout.containers.back();
			}
			if (!b->ignored && std::ranges::find(b->categories, a_pattern) == b->categories.end()) {
				b->categories.push_back(a_pattern);
				++given;
			}
		}
		if (given > 0) {
			_cell->dirty = true;
			Revalidate(*_cell);
			SetStatus(std::format("Gave {} to {} container{}", CategoryText(a_pattern), given, given == 1 ? "" : "s"));
		}
		_panel = Panel::Selection;
		_panels.ShowInspector(_state.ui, true);
	}

	void EditorApp::RequestDelete()
	{
		if (!_cell || Selection().empty()) {
			return;
		}
		if (Selection().size() > 1) {
			_confirmDelete = true;
		} else {
			DeleteSelection(*_cell);
		}
	}

	void EditorApp::DeleteSelection(OpenCell& a_cell)
	{
		auto& layout = a_cell.layout;
		int   removed = 0;
		for (const int i : Selection()) {
			const auto ref = a_cell.lo->ToFormRef(a_cell.info.refs[static_cast<std::size_t>(i)].key);
			if (layout.IsMaster(ref)) {
				layout.master.reset();
				++removed;
			}
			for (auto& c : layout.cells) {
				if (c.master == ref) {
					c.master.reset();  // an area master
					++removed;
				}
			}
			removed += static_cast<int>(std::erase_if(layout.containers, [&](const core::ContainerBinding& b) { return b.ref == ref; }));
			removed += static_cast<int>(std::erase_if(layout.displays, [&](const core::DisplayBinding& d) { return d.ref == ref; }));
		}
		if (removed > 0) {
			a_cell.dirty = true;
			Revalidate(a_cell);
			SetStatus(std::format("Removed {} from the template (Ctrl+Z brings {} back)", removed, removed == 1 ? "it" : "them"));
		}
	}

	void EditorApp::DrawDeletePopup()
	{
		if (_confirmDelete && !ImGui::IsPopupOpen("Remove from the template?")) {
			ImGui::OpenPopup("Remove from the template?");
		}
		if (ImGui::BeginPopupModal("Remove from the template?", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
			// In the Role list's words; the title asks, the body says what follows.
			const auto sel = Selection();
			const bool containers = _cell && std::ranges::all_of(sel, [&](int i) {
				const auto& r = _cell->info.refs[static_cast<std::size_t>(i)];
				return r.IsContainer() && !r.display;
			});
			ImGui::Text("The %zu selected %s become Not listed", sel.size(), containers ? "containers" : "objects");
			w::Muted("Ctrl+Z brings them back");
			w::Spacer();
			// One look for the asks that lose work (w::ConfirmAsk): the verb first, in the error colour.
			const int answer = w::ConfirmAsk("Remove", "Keep them");
			if (answer == 1) {
				if (_cell) {
					DeleteSelection(*_cell);
				}
				_confirmDelete = false;
				ImGui::CloseCurrentPopup();
			}
			if (answer == 2) {
				_confirmDelete = false;
				ImGui::CloseCurrentPopup();
			}
			ImGui::EndPopup();
		}
	}
}
