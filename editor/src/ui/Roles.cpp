// The template being made (docs/EDITOR.md §3.1, EDITOR-UX.md §2.4): the role editor in the Selection panel
// (master, label, categories, ignored, note; displays used or not, armor sets) shared by the 3D view, the plan
// and the tables, and the Template panel (header, cells, keep rules, save target, save). Everything goes through
// dova::core: the draft comes from home::DraftTemplate or home::DraftHome, validation is core::ValidateTemplate
// (+ ValidateLayoutCategories with the loaded categories), the file is written by home::SaveTemplateFile.

#include <algorithm>
#include <cctype>
#include <chrono>
#include <format>
#include <fstream>
#include <map>

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <Windows.h>

#include <imgui.h>
#include <imgui_internal.h>
#include <imgui_stdlib.h>

#include "Log.h"
#include "Util.h"
#include "dova/core/DisplayCategories.h"
#include "dova/core/Template.h"
#include "dova/core/Version.h"
#include "home/DovaData.h"
#include "home/RefChecks.h"
#include "home/TemplateFile.h"
#include "ui/App.h"
#include "ui/Common.h"

namespace fs = std::filesystem;

namespace dova::editor::ui
{
	using namespace detail;

	namespace
	{
		// A note field that wraps its words, as tall as its wrapped text: 2 to 5 lines, a longer note scrolls.
		bool NoteField(const char* a_id, std::string& a_text)
		{
			const ImGuiStyle& st = ImGui::GetStyle();
			const float       wrap = std::max(ImGui::GetContentRegionAvail().x - 2.0f * st.FramePadding.x - st.ScrollbarSize, 10.0f);
			const float       line = ImGui::GetTextLineHeight();
			const float       wanted = std::ceil(ImGui::CalcTextSize(a_text.c_str(), nullptr, false, wrap).y / line);
			const float       lines = std::clamp(wanted, 2.0f, 5.0f);
			const float       grid = 4.0f * w::Th().scale;  // the frame's height rounded up to the 4 px grid
			const float       h = std::ceil((lines * line + 2.0f * st.FramePadding.y) / grid) * grid;
			const bool        changed = ImGui::InputTextMultiline(a_id, &a_text, ImVec2(-FLT_MIN, h), ImGuiInputTextFlags_WordWrap);
			// A scrolling note: ImGui clips the text to the frame, not to the padded rect, so a sixth line peeks through the
			// padding bands. Cover them in the input's fill, short of the scrollbar. The text is a child window drawn after
			// this one, so the strips go into the child's own draw list (its ChildId is the input's id).
			if (wanted > lines) {
				ImGuiWindow*  parent = ImGui::GetCurrentWindow();
				const ImGuiID id = parent->GetID(a_id);
				for (ImGuiWindow* child : ImGui::GetCurrentContext()->Windows) {
					if (child->ChildId != id || child->ParentWindow != parent) {
						continue;
					}
					// Only a child drawn this frame: a note scrolled out of the panel skips its child, whose draw list then
					// holds last frame's commands, and after a minute ImGui frees it (an empty clip stack: a crash).
					if (child->LastFrameActive != ImGui::GetFrameCount() || child->DrawList->_ClipRectStack.empty()) {
						break;
					}
					const ImVec2 mn = ImGui::GetItemRectMin();
					const ImVec2 mx = ImGui::GetItemRectMax();
					const float  right = mx.x - st.ScrollbarSize;
					ImDrawList*  dl = child->DrawList;
					dl->PushClipRect(mn, mx, true);  // within the child's clip: a panel scrolled past the note hides the bands too
					dl->AddRectFilled(ImVec2(mn.x + 1.0f, mn.y + 1.0f), ImVec2(right, mn.y + st.FramePadding.y), w::Th().bg2);
					dl->AddRectFilled(ImVec2(mn.x + 1.0f, mx.y - st.FramePadding.y), ImVec2(right, mx.y - 1.0f), w::Th().bg2);
					dl->PopClipRect();
					break;
				}
			}
			return changed;
		}
	}

	void EditorApp::LoadCategories()
	{
		if (_categoriesLoaded || !_ws) {
			return;
		}
		_categoriesLoaded = true;
		auto data = home::LoadCategories(*_ws);
		_categories = std::move(data.defs);
		std::vector<std::string> ids;
		for (const auto& c : _categories) {
			ids.push_back(c.id);
		}
		SetCategoryIds(std::move(ids));  // the legend's swatches: siblings told apart by their place
		_categorySet = std::move(data.set);
		_categorySource = std::move(data.source);
		auto rules = home::LoadDraftRules(*_ws);
		_draftRules = std::move(rules.rules);
		_draftRulesSource = std::move(rules.source);
	}

	namespace
	{
		// What a display holds, as the editor reads it: its kind and rack type. Whether a rack's trigger has a
		// crossbow node is not read (it needs the trigger's mesh), so crossbows count as possible.
		std::optional<core::DisplayFit> FitOf(const home::PlacedRef& a_ref)
		{
			if (!a_ref.display) {
				return std::nullopt;
			}
			core::DisplayFit fit{ *a_ref.display, std::nullopt, true };
			if (*a_ref.display == core::DisplayKind::Rack) {
				fit.rack = a_ref.rackType;
			}
			return fit;
		}
	}

	std::vector<std::string> EditorApp::FileProblems(const core::Diagnostics& a_diags)
	{
		std::vector<std::string> out;
		for (const auto& d : a_diags.Items()) {
			if (d.severity == core::Diagnostic::Severity::Error) {
				out.push_back(d.message);
			}
		}
		return out;
	}

	void EditorApp::Revalidate(OpenCell& a_cell)
	{
		LoadCategories();
		a_cell.layout.requiredPlugins = core::ReferencedPlugins(a_cell.layout);
		core::Diagnostics diags;
		core::ValidateTemplate(a_cell.layout, "template", diags);
		// The Template panel's own fields, which core reads without a word (an empty name, a version that sorts below every other).
		if (a_cell.layout.name.empty()) {
			diags.Warn("template", "the template has no name: the game shows a blank where its name goes");
		}
		if (!a_cell.layout.version.empty() && !core::SemVer::Parse(a_cell.layout.version)) {
			diags.Warn("template", std::format("version \"{}\" is not a version number: it sorts below every other", a_cell.layout.version));
		}
		if (_categorySet) {
			core::ValidateLayoutCategories(a_cell.layout, *_categorySet, "template", diags);
			const auto fitOf = [&](const core::DisplayBinding& a_d) -> std::optional<core::DisplayFit> {
				for (const auto& r : a_cell.info.refs) {
					if (r.display && a_cell.lo->ToFormRef(r.key) == a_d.ref) {
						return FitOf(r);
					}
				}
				return std::nullopt;
			};
			core::ValidateDisplayCategories(a_cell.layout, *_categorySet, fitOf, "template", diags);
		}
		// A loaded plugin under "conflicts" rebuilds the home: the game does not offer the template, so what its
		// references say about that rebuild is information under the Checks panel's "Not offered in game", never an
		// error that blocks Save a copy.
		core::Diagnostics refs;
		CheckRefs(a_cell, refs);
		const bool off = !LoadedConflict(a_cell.layout).empty();
		if (!off) {
			diags.Append(refs);
		}
		a_cell.diagnostics.clear();
		for (const auto& d : diags.Items()) {
			a_cell.diagnostics.push_back(d.ToString());
		}
		// What the file had that core could not read: never an error here (it cannot be mended in the window, and Save
		// writes it back as it is), but said, since the game skips it.
		for (const auto& p : a_cell.fileProblems) {
			a_cell.diagnostics.push_back("warning: the file: " + p + ": the game skips this entry; edit the file to mend it");
		}
		if (off) {
			for (const auto& d : refs.Items()) {
				a_cell.diagnostics.push_back("info: " + (d.source.empty() ? std::string{} : d.source + ": ") + d.message);
			}
		}
		a_cell.json = core::SerializeLayout(a_cell.layout);
		ReadHomeCells(a_cell);
	}

	void EditorApp::CheckRefs(const OpenCell& a_cell, core::Diagnostics& a_diags) const
	{
		// The game-data checks (home::CheckTemplateRefs) over the home's cells that are read: the open cell, and the
		// other cells of the home from its draft when it has been made (it is not made here: that is a job).
		const auto& l = a_cell.layout;
		auto inHome = [&](const core::FormRef& a_cell) {
			return (l.cell && *l.cell == a_cell) || std::ranges::any_of(l.cells, [&](const core::HomeCell& c) { return c.cell == a_cell; });
		};
		home::RefIndex           refs;
		std::vector<core::FormRef> read;
		auto add = [&](const esp::LoadOrder& a_lo, const home::CellInfo& a_info) {
			const auto key = a_lo.ToFormRef(a_info.key);
			if (std::ranges::find(read, key) != read.end()) {
				return;
			}
			read.push_back(key);
			for (const auto& r : a_info.refs) {
				refs.emplace(a_lo.ToFormRef(r.key), &r);
			}
		};
		if (inHome(a_cell.lo->ToFormRef(a_cell.info.key))) {
			add(*a_cell.lo, a_cell.info);  // not a cell a door led to that is not part of the home
		}
		if (_cellDraft >= 0 && _homes && static_cast<std::size_t>(_cellDraft) < _homes->entries.size()) {
			if (const auto* d = _homes->entries[static_cast<std::size_t>(_cellDraft)].draft.get()) {
				for (const auto& c : d->cells) {
					if (inHome(_homes->lo->ToFormRef(c.key))) {
						add(*_homes->lo, c);
					}
				}
			}
		}
		for (const auto& c : a_cell.homeCells) {
			if (inHome(a_cell.lo->ToFormRef(c.key))) {
				add(*a_cell.lo, c);  // the others, exteriors too (ReadHomeCells)
			}
		}
		const bool complete = l.cell && std::ranges::find(read, *l.cell) != read.end() &&
		                      std::ranges::all_of(l.cells, [&](const core::HomeCell& c) { return std::ranges::find(read, c.cell) != read.end(); });
		const auto& lo = a_cell.lo;
		home::CheckTemplateRefs(l, { &refs, complete, !l.cells.empty(), [&lo](std::string_view a_plugin) { return lo->PluginIndex(a_plugin).has_value(); } },
			"template", a_diags);
	}

	void EditorApp::ReadHomeCells(OpenCell& a_cell)
	{
		// The template's cells no one has read yet (a Grounds exterior the draft never joins, a cell typed in the
		// file): read once in a job, so the checks know every cell and report a reference that is in none of them.
		const auto& l = a_cell.layout;
		if (&a_cell != _cell.get() || !l.cell || l.cells.empty()) {
			return;
		}
		std::vector<core::FormRef> read{ a_cell.lo->ToFormRef(a_cell.info.key) };
		for (const auto& c : a_cell.homeCells) {
			read.push_back(a_cell.lo->ToFormRef(c.key));
		}
		if (_cellDraft >= 0 && _homes && static_cast<std::size_t>(_cellDraft) < _homes->entries.size()) {
			if (const auto* d = _homes->entries[static_cast<std::size_t>(_cellDraft)].draft.get()) {
				for (const auto& c : d->cells) {
					read.push_back(_homes->lo->ToFormRef(c.key));
				}
			}
		}
		std::vector<core::FormRef> wanted;
		for (const auto& ref : core::HomeCellRefs(*l.cell, l.cells)) {
			if (std::ranges::find(read, ref) == read.end() && std::ranges::find(a_cell.homeCellsAsked, ref) == a_cell.homeCellsAsked.end()) {
				wanted.push_back(ref);
				a_cell.homeCellsAsked.push_back(ref);
			}
		}
		if (wanted.empty()) {
			return;
		}
		Log("checks: reading {} more cells of the home ({})", wanted.size(), wanted.front().ToString());
		const auto* target = &a_cell;
		Queue([this, target, lo = a_cell.lo, wanted] {
			StartJob("Reading the home's cells", [this, target, lo, wanted]() -> std::function<void()> {
				auto cells = std::make_shared<std::vector<home::CellInfo>>();
				for (const auto& ref : wanted) {
					const auto key = lo->ParseFormRef(ref.ToString());
					if (auto cell = key ? home::LoadCell(*lo, *key, home::LoadCellOptions{ .resolveDoors = false }) : std::nullopt) {
						cells->push_back(std::move(*cell));
					} else {
						Log("checks: cell {} cannot be read", ref.ToString());
					}
				}
				return [this, target, lo, cells] {
					if (!_cell || _cell.get() != target || _cell->lo != lo || cells->empty()) {
						return;  // another cell opened meanwhile: it asks again
					}
					for (auto& c : *cells) {
						_cell->homeCells.push_back(std::move(c));
					}
					Revalidate(*_cell);
				};
			});
		});
	}

	std::string EditorApp::HomeRefName(const OpenCell& a_cell, const core::FormRef& a_ref) const
	{
		auto inCell = [&](const esp::LoadOrder& a_lo, const home::CellInfo& a_info) -> std::optional<std::string> {
			for (const auto& p : a_info.refs) {
				if (a_lo.ToFormRef(p.key) == a_ref) {
					return RefLabel(a_cell.layout, a_ref, GameName(p));
				}
			}
			return std::nullopt;
		};
		if (auto name = inCell(*a_cell.lo, a_cell.info)) {
			return *name;
		}
		for (const auto& c : a_cell.homeCells) {
			if (auto name = inCell(*a_cell.lo, c)) {
				return *name;
			}
		}
		if (_cellDraft >= 0 && _homes && static_cast<std::size_t>(_cellDraft) < _homes->entries.size()) {
			if (const auto* d = _homes->entries[static_cast<std::size_t>(_cellDraft)].draft.get()) {
				for (const auto& c : d->cells) {
					if (auto name = inCell(*_homes->lo, c)) {
						return *name;
					}
				}
			}
		}
		return RefLabel(a_cell.layout, a_ref, a_ref.ToString());
	}

	int EditorApp::ErrorCount(const OpenCell& a_cell) const
	{
		return static_cast<int>(std::ranges::count_if(a_cell.diagnostics, [](const std::string& d) { return d.starts_with("error"); }));
	}

	int EditorApp::WarningCount(const OpenCell& a_cell) const
	{
		// The Checks panel's "Not offered in game" line counts too; its information lines do not.
		return static_cast<int>(std::ranges::count_if(a_cell.diagnostics, [](const std::string& d) { return d.starts_with("warning"); })) +
		       (LoadedConflict(a_cell.layout).empty() ? 0 : 1);
	}

	bool EditorApp::CategoryEditor(const char* a_id, std::vector<std::string>& a_patterns, bool a_title, const core::DisplayFit* a_fit)
	{
		bool changed = false;
		ImGui::PushID(a_id);
		if (a_title) {
			w::FieldLabel("Categories");
		}
		const float rightX = ImGui::GetCursorScreenPos().x + ImGui::GetContentRegionAvail().x;
		for (std::size_t i = 0; i < a_patterns.size(); ++i) {
			ImGui::PushID(static_cast<int>(i));
			const auto* cat = _categorySet ? _categorySet->Find(a_patterns[i]) : nullptr;
			// The chip names the category (Swords, Books (all)); its id is in the tooltip. The pattern is the chip's id.
			const auto text = CategoryText(a_patterns[i]) + "##" + a_patterns[i];
			const bool known = cat || a_patterns[i].ends_with("*");
			if (i > 0) {
				w::FlowNext(w::ChipWidth(text.c_str(), true, false, known), rightX);
			}
			// A display's category it can't take: kept, but nothing of it goes up (core::ValidateDisplayCategories).
			const bool unfit = a_fit && _categorySet && core::PatternFitsDisplay(*_categorySet, a_patterns[i], *a_fit) == false;
			if (w::ChipClose(text.c_str(), !known ? w::Kind::Error : unfit ? w::Kind::Warn : w::Kind::Accent, known ? CategoryColour(a_patterns[i]) : 0)) {
				a_patterns.erase(a_patterns.begin() + static_cast<std::ptrdiff_t>(i));
				changed = true;
				ImGui::PopID();
				break;
			}
			const auto why = unfit                        ? core::UnfitCategoryMessage(*_categorySet, a_patterns[i], *a_fit) :
			                 a_patterns[i].ends_with("*") ? std::string("A group and everything below it") :
			                 cat                          ? std::string{} :
			                                                std::string("Unknown category");
			w::Tip((why.empty() ? a_patterns[i] : a_patterns[i] + "\n" + why).c_str());
			ImGui::PopID();
		}
		ImGui::SetNextItemWidth(-FLT_MIN);
		if (std::exchange(_openCategoryPicker, false)) {
			ImGui::OpenPopup(ImHashStr("##ComboPopup", 0, ImGui::GetID("##add")));  // --popover categories
		}
		// A fixed height: filtering shrinks the list, and a shrinking popup would jump from above the field to below it. At
		// most the room on the larger side of the field, so a large text size never runs it under the status row.
		float popupH = std::round(ImGui::GetTextLineHeightWithSpacing() * 16.0f + ImGui::GetStyle().WindowPadding.y * 2.0f);
		{
			const ImGuiViewport* vp = ImGui::GetMainViewport();
			const float          y = ImGui::GetCursorScreenPos().y;
			const float          below = vp->WorkPos.y + vp->WorkSize.y - w::Th().statusH - w::Th().pad - (y + ImGui::GetFrameHeight());
			const float          above = y - vp->WorkPos.y - w::Th().titleH - w::Th().pad;
			popupH = std::max(std::min(popupH, std::floor(std::max(below, above))), 6.0f * ImGui::GetTextLineHeightWithSpacing());
		}
		ImGui::SetNextWindowSizeConstraints(ImVec2(0.0f, popupH), ImVec2(FLT_MAX, popupH));
		if (w::BeginCombo("##add", "Add a category", ImGuiComboFlags_HeightLarge)) {
			auto& filter = _categoryFilter;
			if (ImGui::IsWindowAppearing()) {
				ImGui::SetKeyboardFocusHere();
				filter.clear();  // every opening starts with an empty filter
			}
			ImGui::SetNextItemWidth(-FLT_MIN);
			const bool enter = ImGui::InputTextWithHint("##filter", "Filter by name", &filter, ImGuiInputTextFlags_EnterReturnsTrue);
			// Esc leaves the field and the picker in one press: the popup sees Esc only once the field has let it go.
			if (ImGui::IsItemDeactivated() && ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
				ImGui::CloseCurrentPopup();
			}
			struct Row
			{
				const core::CategoryDef* def;
				std::string              pattern;
				bool                     present;
				std::string              elsewhere;  // another container that has it ("on Poison Crate"): the first listed wins in game
			};
			// Another container of the template with the pattern (not the one being edited).
			auto elsewhere = [&](const std::string& a_pattern) -> std::string {
				if (!_cell || a_fit) {
					return {};
				}
				for (const auto& b : _cell->layout.containers) {
					if (&b.categories != &a_patterns && !b.ignored && std::ranges::find(b.categories, a_pattern) != b.categories.end()) {
						return HomeRefName(*_cell, b.ref);
					}
				}
				return {};
			};
			// A category another container already has, added here: the status row says so, and which of the two sorts first
			// (the first listed wins in game).
			auto noteElsewhere = [&](const std::string& a_pattern, const std::string& a_other) {
				if (a_other.empty() || !_cell) {
					return;
				}
				const auto& list = _cell->layout.containers;
				const auto  self = std::ranges::find_if(list, [&](const core::ContainerBinding& b) { return &b.categories == &a_patterns; });
				const auto  other = std::ranges::find_if(list, [&](const core::ContainerBinding& b) {
					return &b.categories != &a_patterns && !b.ignored && std::ranges::find(b.categories, a_pattern) != b.categories.end();
				});
				const bool otherFirst = other < self;
				SetStatus(otherFirst ? std::format("Also on {}, which sorts first", a_other) : std::format("Also on {}; this one sorts first", a_other), w::Kind::Warn);
			};
			std::vector<Row> rows;
			for (const auto& c : _categories) {
				if (!filter.empty() && !IContains(c.id, filter) && !IContains(c.name, filter)) {
					continue;
				}
				auto pattern = c.match.Empty() ? c.id + ".*" : c.id;
				if (a_fit && _categorySet && core::PatternFitsDisplay(*_categorySet, pattern, *a_fit) != true) {
					continue;  // what this display can't hold (a weapon rack: no soul gems)
				}
				const bool present = std::ranges::find(a_patterns, pattern) != a_patterns.end();
				auto       other = present ? std::string{} : elsewhere(pattern);
				rows.push_back({ &c, std::move(pattern), present, std::move(other) });
			}
			// A filter typed: the best matches first (the name starting with it, then the name holding it, then only the
			// id), so the row Enter takes is the one the words mean ("po": Potions before Weapons (all) by its id).
			if (!filter.empty()) {
				const auto rank = [&](const Row& a_r) {
					const auto name = core::ToLower(a_r.def->name), typed = core::ToLower(filter);
					return name.starts_with(typed) ? 0 : name.contains(typed) ? 1 : 2;
				};
				std::ranges::stable_sort(rows, [&](const Row& a, const Row& b) { return rank(a) < rank(b); });
			}
			// Enter takes the first match not already there; a typed pattern ("weapon.*") only when nothing matches.
			if (enter) {
				const auto top = std::ranges::find_if(rows, [](const Row& r) { return !r.present; });
				const auto typed = core::ToLower(filter);
				if (top != rows.end()) {
					a_patterns.push_back(top->pattern);
					changed = true;
					noteElsewhere(top->pattern, top->elsewhere);
				} else if (rows.empty() && core::IsValidCategoryPattern(typed) && std::ranges::find(a_patterns, typed) == a_patterns.end()) {
					a_patterns.push_back(typed);
					changed = true;
				}
				ImGui::CloseCurrentPopup();
			}
			if (_categories.empty()) {
				w::Muted("No Categories/*.json in Data/SKSE/Plugins/DovaStash");
			} else if (rows.empty()) {
				w::Muted(!filter.empty() ? "Nothing matches" : a_fit ? "No category this display can hold" : "No categories");
			}
			// Name first, indented by depth; the id muted at the right; what is already there is ticked and greyed.
			const w::Theme& t = w::Th();
			const auto       top = std::ranges::find_if(rows, [](const Row& r) { return !r.present; });
			for (auto it = rows.begin(); it != rows.end(); ++it) {
				const Row& r = *it;
				ImGui::PushID(r.pattern.c_str());
				ImGui::BeginDisabled(r.present);
				const ImVec2 p = ImGui::GetCursorScreenPos();
				// With a filter typed, the row Enter takes is highlighted.
				const bool picked = ImGui::Selectable("##row", it == top && !filter.empty(), 0, ImVec2(0.0f, ImGui::GetTextLineHeight()));
				ImGui::EndDisabled();
				if (picked) {
					a_patterns.push_back(r.pattern);
					changed = true;
					noteElsewhere(r.pattern, r.elsewhere);
				}
				ImDrawList*       dl = ImGui::GetWindowDrawList();
				const float       right = ImGui::GetWindowPos().x + ImGui::GetWindowContentRegionMax().x;
				const float       indent = filter.empty() ? static_cast<float>(core::CategoryDepth(r.def->id) - 1) * 12.0f * t.scale : 0.0f;  // ranked: a flat list
				const float       cs = std::round(ImGui::GetTextLineHeight() * 0.8f);
				const float       nameX = p.x + indent + cs + 4.0f * t.scale;
				const std::string name = CategoryText(r.pattern);
				if (r.present) {
					w::DrawIcon(dl, w::Icon::Check, ImVec2(p.x + indent, p.y + std::round((ImGui::GetTextLineHeight() - cs) * 0.5f)), cs, t.disabled);
				}
				// At the right: the container that already has it, else the id. Short of room the name stays whole (pickers
				// lead with names, §3.5): the side is cut, down to 8 characters of it, then left out (a large text size, a
				// narrow inspector); the id stays in the row's tooltip.
				std::string side = r.elsewhere.empty() ? r.pattern : "on " + r.elsewhere;
				const float gapX = 16.0f * t.scale;
				const float nameW = ImGui::CalcTextSize(name.c_str()).x;
				const float nameMin = nameW;
				float       idW = ImGui::CalcTextSize(side.c_str()).x;
				if (nameX + nameMin + gapX + idW > right) {
					const std::string ell = "\xE2\x80\xA6";
					std::size_t       keep = side.size();
					while (keep > 8 && nameX + nameMin + gapX + ImGui::CalcTextSize((side.substr(0, keep) + ell).c_str()).x > right) {
						--keep;
						while (keep > 0 && (static_cast<unsigned char>(side[keep]) & 0xC0) == 0x80) {
							--keep;  // a whole UTF-8 character
						}
					}
					side = side.substr(0, keep) + ell;
					idW = ImGui::CalcTextSize(side.c_str()).x;
				}
				const bool  sideFits = nameX + nameMin + gapX + idW <= right;
				const float nameMax = sideFits ? right - idW - gapX : right;
				ImGui::PushStyleColor(ImGuiCol_Text, r.present ? t.disabled : t.text);
				ImGui::RenderTextEllipsis(dl, ImVec2(nameX, p.y), ImVec2(nameMax, p.y + ImGui::GetTextLineHeight()), nameMax, name.c_str(), nullptr, nullptr);
				ImGui::PopStyleColor();
				if (sideFits) {
					dl->AddText(ImVec2(right - idW, p.y), r.elsewhere.empty() ? t.disabled : t.muted, side.c_str());
				}
				if (!r.elsewhere.empty()) {
					w::Tip(std::format("{}\nAlready on {}: the first one listed wins in game", r.pattern, r.elsewhere).c_str());
				} else if (!sideFits || side != r.pattern) {
					w::Tip(r.pattern.c_str());  // the id the row had no room for
				}
				ImGui::PopID();
			}
			w::EndCombo();
		}
		ImGui::PopID();
		return changed;
	}

	bool EditorApp::ArmorSetEditor(OpenCell& a_cell, std::optional<core::FormRef>& a_set)
	{
		w::FieldLabel("Armor set");
		if (Busy() && !(_armorSets && _armorSetsLo == a_cell.lo)) {
			w::Muted("Reading the armor sets...");  // the load order is busy with a job
			return false;
		}
		const auto& index = ArmorSets(a_cell);
		const auto  label = [&](const core::ArmorSet& a_s) {
            return std::format("{}  ({}/4 slots, {} piece{})", a_s.name, core::SlotGroupCount(a_s.slots), a_s.pieces.size(), a_s.pieces.size() == 1 ? "" : "s");
		};
		std::string current = "Auto: the most complete set the player has";
		if (a_set) {
			const auto s = index.SetOf(*a_set);
			current = s ? label(index.sets[*s]) : a_set->ToString() + " (not in this load order)";
		}
		bool changed = false;
		ImGui::SetNextItemWidth(-FLT_MIN);
		// A fixed height, so filtering never moves the popup from one side of the field to the other.
		const float popupH = std::round(ImGui::GetTextLineHeightWithSpacing() * 16.0f + ImGui::GetStyle().WindowPadding.y * 2.0f);
		ImGui::SetNextWindowSizeConstraints(ImVec2(0.0f, popupH), ImVec2(FLT_MAX, popupH));
		if (w::BeginCombo("##armorset", current.c_str(), ImGuiComboFlags_HeightLarge)) {
			if (ImGui::IsWindowAppearing()) {
				ImGui::SetKeyboardFocusHere();
			}
			ImGui::SetNextItemWidth(-FLT_MIN);
			ImGui::InputTextWithHint("##armorsetfilter", "Set, plugin or piece", &_armorSetFilter);
			if (ImGui::Selectable("Auto: the most complete set the player has", !a_set)) {
				a_set.reset();
				changed = true;
			}
			// A "set" of one piece is a lone helmet or ring: listed only when the filter looks for it (or it is the one chosen).
			const auto               chosen = a_set ? index.SetOf(*a_set) : std::nullopt;
			std::vector<std::size_t> shown;
			std::size_t              single = 0;
			for (std::size_t i = 0; i < index.sets.size(); ++i) {
				if (!core::ArmorSetMatches(index.sets[i], index.pieces, _armorSetFilter)) {
					continue;
				}
				if (index.sets[i].pieces.size() < 2 && _armorSetFilter.empty() && chosen != i) {
					++single;
					continue;
				}
				shown.push_back(i);
			}
			ImGuiListClipper clipper;
			clipper.Begin(static_cast<int>(shown.size()));
			while (clipper.Step()) {
				for (int row = clipper.DisplayStart; row < clipper.DisplayEnd; ++row) {
					const auto  i = shown[static_cast<std::size_t>(row)];
					const auto& s = index.sets[i];
					ImGui::PushID(static_cast<int>(i));
					if (ImGui::Selectable(label(s).c_str(), chosen == i)) {
						a_set = s.id;
						changed = true;
					}
					if (ImGui::BeginItemTooltip()) {
						ImGui::TextUnformatted(s.plugin.c_str());
						for (const auto p : s.pieces) {
							ImGui::BulletText("%s", index.pieces[p].name.c_str());
						}
						ImGui::EndTooltip();
					}
					ImGui::PopID();
				}
			}
			if (shown.empty()) {
				w::Muted("No set matches");
			}
			if (single > 0) {
				w::Muted(std::format("{} single pieces not listed: type to find one", single).c_str());
			}
			w::EndCombo();
		}
		w::Tip(a_set ? "It wears only this set and fills up as the player gets its pieces; nothing is taken off it" :
		               "Auto: the most complete matching set the player has (its categories, if any, narrow it)");
		return changed;
	}

	namespace
	{
		// The entry a container had before it became a master (this session), else a plain one with its game name.
		core::ContainerBinding FormerBinding(const std::map<std::string, core::ContainerBinding>& a_former, const core::FormRef& a_ref, std::string a_label)
		{
			if (const auto it = a_former.find(a_ref.ToString()); it != a_former.end()) {
				auto b = it->second;
				b.ignored = false;
				b.sell = false;
				return b;
			}
			core::ContainerBinding b;
			b.ref = a_ref;
			b.label = std::move(a_label);
			return b;
		}
	}

	EditorApp::ContainerRole EditorApp::RoleOf(const core::Layout& a_layout, const core::FormRef& a_ref)
	{
		if (a_layout.IsMaster(a_ref)) {
			return ContainerRole::Master;
		}
		if (IsAreaMaster(a_layout, a_ref)) {
			return ContainerRole::AreaMaster;
		}
		const auto* b = a_layout.FindContainer(a_ref);
		return !b ? ContainerRole::NotListed : b->ignored ? ContainerRole::OffLimits : b->sell ? ContainerRole::Sell : ContainerRole::Sorted;
	}

	void EditorApp::SetContainerRole(OpenCell& a_cell, int a_index, ContainerRole a_role)
	{
		auto&       layout = a_cell.layout;
		const auto& r = a_cell.info.refs[static_cast<std::size_t>(a_index)];
		const auto  ref = a_cell.lo->ToFormRef(r.key);
		if (RoleOf(layout, ref) == a_role) {
			return;
		}
		if (const auto* b = layout.FindContainer(ref)) {
			_formerBindings[ref.ToString()] = *b;
		}
		if (a_role == ContainerRole::Master) {
			MakeMaster(a_cell, a_index);
			return;
		}
		if (a_role == ContainerRole::AreaMaster) {
			MakeAreaMaster(a_cell, a_index, true);
			return;
		}
		// Out of a master role first: the home's master is gone until another is picked (Checks says so).
		if (layout.IsMaster(ref)) {
			layout.master.reset();
		}
		if (const auto* area = AreaMasterCell(layout, ref)) {
			std::optional<core::FormRef> previous;
			SetAreaMaster(layout, area->cell, std::nullopt, previous);
		}
		if (a_role == ContainerRole::NotListed) {
			std::erase_if(layout.containers, [&](const core::ContainerBinding& b) { return b.ref == ref; });
		} else {
			auto* b = layout.FindContainer(ref);
			if (!b) {
				layout.containers.push_back(FormerBinding(_formerBindings, ref, GameName(r)));
				b = &layout.containers.back();
			}
			b->ignored = a_role == ContainerRole::OffLimits;
			b->sell = a_role == ContainerRole::Sell;
			if (b->ignored && r.respawns && b->note.empty()) {
				b->note = "Respawns: what you store here can disappear.";
			}
			// Something to sell from the start, as the game's Make sell chest does (Controller::SetSellChest).
			if (b->sell && b->categories.empty() && b->forms.empty() && std::ranges::any_of(_categories, [](const auto& c) { return c.id == "misc.clutter"; })) {
				b->categories.push_back("misc.clutter");
			}
		}
		a_cell.dirty = true;
		Revalidate(a_cell);
	}

	void EditorApp::MakeMaster(OpenCell& a_cell, int a_index)
	{
		auto&       layout = a_cell.layout;
		const auto& r = a_cell.info.refs[static_cast<std::size_t>(a_index)];
		const auto  ref = a_cell.lo->ToFormRef(r.key);
		if (layout.IsMaster(ref)) {
			return;
		}
		if (const auto* b = layout.FindContainer(ref)) {
			_formerBindings[ref.ToString()] = *b;  // its label and categories come back if it stops being the master
		}
		std::string demoted;  // said in the status row: the swap is not silent
		if (layout.master) {
			// The old master becomes a plain container again (with what it had before, this session).
			std::string label;
			for (const auto& p : a_cell.info.refs) {
				if (a_cell.lo->ToFormRef(p.key) == *layout.master) {
					label = GameName(p);
					demoted = RefShownName(p);
				}
			}
			layout.containers.push_back(FormerBinding(_formerBindings, *layout.master, label));
			if (demoted.empty()) {
				demoted = label.empty() ? std::string("The old master") : label;
			}
		}
		std::erase_if(layout.containers, [&](const core::ContainerBinding& b) { return b.ref == ref; });
		for (auto& c : layout.cells) {
			if (c.master == ref) {
				c.master.reset();  // the home's master is no area's (core::ValidateHomeCells would ignore it)
			}
		}
		layout.master = ref;
		a_cell.dirty = true;
		Revalidate(a_cell);
		if (!demoted.empty()) {
			SetStatus(std::format("{} is no longer the master (Ctrl+Z brings it back)", demoted));
		}
	}

	void EditorApp::MakeAreaMaster(OpenCell& a_cell, int a_index, bool a_on)
	{
		auto&       layout = a_cell.layout;
		const auto& r = a_cell.info.refs[static_cast<std::size_t>(a_index)];
		const auto  ref = a_cell.lo->ToFormRef(r.key);
		const auto* area = AreaMasterCell(layout, ref);
		const auto  cell = a_on ? a_cell.lo->ToFormRef(a_cell.info.key) : area ? area->cell : core::FormRef{};
		if (a_on) {
			if (const auto* b = layout.FindContainer(ref)) {
				_formerBindings[ref.ToString()] = *b;
			}
			if (layout.IsMaster(ref)) {
				layout.master.reset();  // the home's master is no area's
			}
			std::erase_if(layout.containers, [&](const core::ContainerBinding& b) { return b.ref == ref; });
		}
		std::optional<core::FormRef> previous;
		if (!SetAreaMaster(layout, cell, a_on ? std::optional{ ref } : std::nullopt, previous)) {
			return;
		}
		// The old one (or this one, given up) becomes a plain container again, as with Make master.
		if (const auto back = a_on ? previous : std::optional{ ref }; back && !layout.FindContainer(*back) && !layout.IsAnyMaster(*back)) {
			std::string label;
			for (const auto& p : a_cell.info.refs) {
				if (a_cell.lo->ToFormRef(p.key) == *back) {
					label = GameName(p);
				}
			}
			layout.containers.push_back(FormerBinding(_formerBindings, *back, label));
		}
		a_cell.dirty = true;
		Revalidate(a_cell);
	}

	void EditorApp::DrawRoleEditor(OpenCell& a_cell, int a_index)
	{
		const auto& r = a_cell.info.refs[static_cast<std::size_t>(a_index)];
		const auto  ref = a_cell.lo->ToFormRef(r.key);
		auto&       layout = a_cell.layout;
		bool        changed = false;
		ImGui::PushID(a_index);
		if ((r.IsContainer() || r.display) && !CellInHome(a_cell)) {
			w::SectionHead("Role");
			w::MutedWrapped(std::format("This cell is not part of \"{}\".", layout.name).c_str());
			if (w::Button("Add this cell to the home")) {
				core::HomeCell hc;
				hc.cell = a_cell.lo->ToFormRef(a_cell.info.key);
				hc.label = a_cell.info.name;
				layout.cells.push_back(std::move(hc));
				a_cell.dirty = true;
				Revalidate(a_cell);
			}
			w::Tip("Lists the cell in the template's cells: its containers and displays can then be used");
			ImGui::PopID();
			return;
		}
		if (r.IsContainer()) {
			// One role, picked from the few a container can have (they exclude each other): radios, not buttons that
			// flip state and checkboxes that contradict it.
			w::SectionHead("Role");
			const auto openRef = a_cell.lo->ToFormRef(a_cell.info.key);
			const bool joined = !(layout.cell && *layout.cell == openRef) &&
			                    std::ranges::any_of(layout.cells, [&](const core::HomeCell& c) { return c.cell == openRef; });
			const auto roleNow = RoleOf(layout, ref);
			const bool areaMaster = roleNow == ContainerRole::AreaMaster;
			std::vector<ContainerRole> roles{ ContainerRole::Sorted, ContainerRole::Master };
			if (joined || areaMaster) {
				roles.push_back(ContainerRole::AreaMaster);
			}
			roles.insert(roles.end(), { ContainerRole::Sell, ContainerRole::OffLimits, ContainerRole::NotListed });
			const char* respawnWhy = r.respawns ? "It respawns: what is stored there can disappear" : nullptr;
			std::vector<w::Choice> choices;
			int                    value = 0;
			for (std::size_t k = 0; k < roles.size(); ++k) {
				const auto role = roles[k];
				if (role == roleNow) {
					value = static_cast<int>(k);
				}
				switch (role) {
				case ContainerRole::Sorted:
					choices.push_back({ "Sorted", "Takes the categories below", respawnWhy });
					break;
				case ContainerRole::Master:
					choices.push_back({ "Master", "Takes what has no place of its own; the hotkey's chest", respawnWhy });
					break;
				case ContainerRole::AreaMaster:
					choices.push_back({ "Area master", "The master for this area, while the home's is out of reach", respawnWhy });
					break;
				case ContainerRole::Sell:
					choices.push_back({ "Sell chest", "What lands here is sold when the player says so", respawnWhy });
					break;
				case ContainerRole::OffLimits:
					choices.push_back({ "Off-limits", "Never used, not even by learning" });
					break;
				case ContainerRole::NotListed:
					choices.push_back({ "Not listed", "Left to the player: learning can still use it" });
					break;
				}
			}
			if (w::Choices("role", value, choices)) {
				SetContainerRole(a_cell, a_index, roles[static_cast<std::size_t>(value)]);
			}
			if (r.respawns && (roleNow == ContainerRole::Sorted || roleNow == ContainerRole::Sell)) {
				w::Coloured(w::Kind::Error, "It respawns: make it off-limits");
			}
			if (layout.IsAnyMaster(ref)) {
				w::Spacer(4.0f * w::Th().scale);
				w::Muted("The master has no label or note");  // in place of the fields a plain container shows
			}
			if (auto* b = layout.FindContainer(ref); b && !layout.IsAnyMaster(ref)) {
				if (!b->ignored) {
					w::Spacer(4.0f * w::Th().scale);
					changed |= CategoryEditor("cats", b->categories);
					if (!b->forms.empty()) {
						w::Muted(std::format("{} fixed items (kept)", b->forms.size()).c_str());
					}
				}
				w::FieldLabel("Label");
				changed |= ImGui::InputText("##label", &b->label);
				w::Tip("The name players see in game");
				w::FieldLabel("Note");
				changed |= NoteField("##note", b->note);
				w::Tip("For people reading the file");
			}
		} else if (r.display) {
			w::SectionHead("Role");
			auto* d = layout.FindDisplay(ref);
			// Two states, as in game: Dova Stash fills it, or leaves it alone. "Not used" on a listed display keeps its
			// settings (`ignored`, the game's own Stop using), so picking Filled again brings them back.
			int  value = d && !d->ignored ? 0 : 1;
			const w::Choice choices[] = { { "Filled", "Dova Stash puts the best fitting things on it" }, { "Not used", "Left alone" } };
			if (w::Choices("drole", value, choices)) {
				if (value == 0 && !d) {
					core::DisplayBinding nd;
					nd.ref = ref;
					nd.kind = r.display;
					nd.label = GameName(r);
					if (*r.display == core::DisplayKind::Item || *r.display == core::DisplayKind::Case) {
						for (const auto& item : r.displayItems) {
							nd.items.push_back(a_cell.lo->ToFormRef(item));
						}
					}
					layout.displays.push_back(std::move(nd));
				} else if (d) {
					d->ignored = value == 1;
				}
				changed = true;
				d = layout.FindDisplay(ref);
			}
			if (d && !d->ignored) {
				w::Spacer(4.0f * w::Th().scale);
				// A mannequin with a chosen set wears that set: its categories and "only" are not used (core::PlanDisplays).
				const bool takesCategories = *r.display == core::DisplayKind::Rack || (*r.display == core::DisplayKind::Mannequin && !d->set) ||
				                             *r.display == core::DisplayKind::Bookshelf;
				if (*r.display == core::DisplayKind::Mannequin && !d->ignored) {
					changed |= ArmorSetEditor(a_cell, d->set);
				}
				if (takesCategories && !d->ignored) {
					const auto fit = FitOf(r);
					changed |= CategoryEditor("dcats", d->categories, true, fit ? &*fit : nullptr);
					if (d->categories.empty()) {
						w::Muted(*r.display == core::DisplayKind::Rack      ? "Empty: any weapon that fits" :
						         *r.display == core::DisplayKind::Bookshelf ? "Empty: the books most worth showing" :
						                                                      "Empty: it picks an armor set");
					}
				}
				if (!d->items.empty()) {
					w::Muted(std::format("{} {}{}", d->items.size(), d->items.size() == 1 ? "item" : "items", takesCategories ? "" : " (from its script)").c_str());
					if (takesCategories) {
						changed |= w::Check("Only these items", d->only);
					}
				}
			}
			if (d) {
				w::FieldLabel("Label");
				changed |= ImGui::InputText("##label", &d->label);
				w::Tip("The name players see in game");
				w::FieldLabel("Note");
				changed |= NoteField("##note", d->note);
				w::Tip("For people reading the file");
			}
		} else {
			for (const auto& door : a_cell.info.doors) {
				if (door.door != r.key) {
					continue;
				}
				w::SectionHead("Door");
				ImGui::BeginDisabled(!door.destinationCell || Busy());
				if (w::Button("Open that cell")) {
					OpenCellAsync(a_cell.lo, *door.destinationCell, true, true);
				}
				ImGui::EndDisabled();
				w::Tip("The template comes along; Back returns");
			}
		}
		ImGui::PopID();
		if (changed) {
			a_cell.dirty = true;
			Revalidate(a_cell);
		}
	}

	std::vector<std::string> EditorApp::SaveTargets() const
	{
		// The editor's own mod first, then the enabled mods that already hold templates (cached per workspace). Never
		// the mod that ships Dova Stash itself: an update replaces that folder and would take the author's template.
		if (!_saveTargets) {
			auto& cached = _saveTargets.emplace(1, std::string{});
			if (_ws && _ws->Instance()) {
				std::error_code ec;
				for (auto it = _ws->Mods().rbegin(); it != _ws->Mods().rend(); ++it) {
					if (it->separator || it->unmanaged || !it->enabled || core::IEquals(it->name, home::kTemplatesMod)) {
						continue;
					}
					if (fs::exists(it->dir / L"SKSE" / L"Plugins" / L"DovaStash.dll", ec)) {
						continue;
					}
					if (fs::is_directory(it->dir / L"SKSE" / L"Plugins" / L"DovaStash" / L"Templates", ec)) {
						cached.push_back(it->name);
					}
				}
			}
		}
		return *_saveTargets;
	}

	fs::path EditorApp::SaveBase() const
	{
		if (!_ws) {
			return {};
		}
		if (_ws->Instance() && !_state.saveTarget.empty()) {
			for (const auto& m : _ws->Mods()) {
				if (m.name == _state.saveTarget && !m.separator && !m.unmanaged) {
					return m.dir;
				}
			}
		}
		return home::SaveBase(*_ws);  // the "Dova Stash Templates" mod, else the Data folder
	}

	fs::path EditorApp::TemplatePath(const OpenCell& a_cell) const
	{
		// The file Save writes: under the template's author, else Setup's Author (Save fills it in); with neither, Save
		// asks for a name first, and the path says so ("<your name>.json"), never "Unknown".
		if (!a_cell.layout.author.empty()) {
			return home::TemplatePath(SaveBase(), a_cell.layout, HomeNameFor(a_cell));
		}
		core::Layout named;
		named.name = a_cell.layout.name;
		named.author = _templateAuthor.empty() ? std::string("name") : _templateAuthor;
		const auto path = home::TemplatePath(SaveBase(), named, HomeNameFor(a_cell));
		return _templateAuthor.empty() ? path.parent_path() / L"<your name>.json" : path;
	}

	const home::HomeEntry* EditorApp::HomeEntryFor(const OpenCell& a_cell) const
	{
		if (!_homes) {
			return nullptr;
		}
		if (_cellDraft >= 0 && static_cast<std::size_t>(_cellDraft) < _homes->homes.size()) {
			return &_homes->homes[static_cast<std::size_t>(_cellDraft)];
		}
		// Opened from a file: the rail home whose main cell (or a joined cell) is the template's.
		if (a_cell.layout.cell) {
			const auto main = a_cell.layout.cell->ToString();
			for (const auto& h : _homes->homes) {
				if (core::IEquals(h.cellRef, main) || std::ranges::any_of(h.extra, [&](const auto& e) { return core::IEquals(e.cellRef, main); })) {
					return &h;
				}
			}
		}
		return nullptr;
	}

	std::optional<EditorApp::HomesData::Storage> EditorApp::HomeStorageFor(const OpenCell& a_cell) const
	{
		const auto* h = HomeEntryFor(a_cell);
		if (!h) {
			return std::nullopt;
		}
		const auto i = static_cast<std::size_t>(h - _homes->homes.data());
		return i < _homes->storage.size() ? std::optional(_homes->storage[i]) : std::nullopt;
	}

	std::string EditorApp::HomeNameFor(const OpenCell& a_cell) const
	{
		const auto* h = HomeEntryFor(a_cell);
		return h ? h->name : a_cell.layout.name;
	}

	std::vector<const home::KnownTemplate*> EditorApp::TemplatesFor(const OpenCell& a_cell) const
	{
		std::vector<const home::KnownTemplate*> out;
		if (!_homes || !_homes->lo) {
			return out;
		}
		// A rail home: the rail's list (every cell of the home, HomeTemplates), so the rail and the title row agree.
		if (const auto* h = HomeEntryFor(a_cell)) {
			out = HomeTemplates(*h);
		}
		auto add = [&](const core::FormRef& a_ref) {
			for (const auto* t : _homes->templates.ForCell(a_ref)) {
				if (std::ranges::find(out, t) == out.end()) {
					out.push_back(t);
				}
			}
		};
		if (a_cell.layout.cell) {
			add(*a_cell.layout.cell);
		}
		for (const auto& c : a_cell.layout.cells) {
			add(c.cell);
		}
		add(a_cell.lo->ToFormRef(a_cell.info.key));
		// Made by a person before auto-drafts (whatever the priority), then priority, then yours, then the newest
		// version: the order the game offers them (core::CompareTemplateRank, as core::ResolveLayout ranks).
		std::ranges::stable_sort(out, [](const home::KnownTemplate* a, const home::KnownTemplate* b) {
			return core::CompareTemplateRank(a->layout, a->user, b->layout, b->user) < 0;
		});
		return out;
	}

	void EditorApp::DrawTemplateList(OpenCell& a_cell)
	{
		// Every template this home has, yours and shipped, the open one marked: one home can have several
		// (a shipped one, yours, another author's) and the game offers the first of this order.
		const auto list = TemplatesFor(a_cell);
		if (list.empty()) {
			return;
		}
		const auto& th = w::Th();
		auto        same = [](const fs::path& a, const std::string& b) {
            std::error_code ec;
            return !b.empty() && fs::equivalent(a, PathFromUtf8(b), ec);
		};
		// The open one: the file it was last saved to (a copy of a shipped template is the open one from then on), else
		// the file it was opened from.
		const std::string& current = a_cell.savedPath.empty() ? a_cell.filePath : a_cell.savedPath;
		if (list.size() == 1 && same(list[0]->path, current)) {
			return;  // the home's one template, open: the fields below are it (the title row says whose)
		}
		// The count after the capitals in small untracked text, as the other heads draw theirs.
		const std::string count = list.size() > 1 ? std::to_string(list.size()) : std::string();
		w::SectionHead(list.size() == 1 ? "This home's template" : "This home's templates",
			"Saved in one folder per home. In game the first of this list is offered: one someone made before an auto-draft, then highest priority, then yours, then the newest version",
			count.empty() ? nullptr : count.c_str());
		// The templates of the home's other cells (a cellar) under that cell's name, after the main cell's.
		std::vector<std::pair<std::string, const home::KnownTemplate*>> rows;
		const auto* homeEntry = HomeEntryFor(a_cell);
		auto        groupOf = [&](const home::KnownTemplate* a_tp) -> std::string {
            if (!homeEntry || !a_tp->layout.cell) {
                return {};
            }
            const auto main = a_tp->layout.cell->ToString();
            for (const auto& e : homeEntry->extra) {
                if (core::IEquals(e.cellRef, main) && !core::IEquals(homeEntry->cellRef, main)) {
                    // "Lakeview Manor Cellar" in Lakeview Manor: "Cellar"
                    std::string name = e.name.empty() ? e.editorId : e.name;
                    if (name.size() > homeEntry->name.size() && core::IEquals(name.substr(0, homeEntry->name.size()), homeEntry->name)) {
                        name.erase(0, homeEntry->name.size());
                        while (!name.empty() && (name.front() == ' ' || name.front() == ',' || name.front() == '-' || name.front() == ':')) {
                            name.erase(0, 1);
                        }
                    }
                    return name.empty() ? e.editorId : name;
                }
            }
            return {};
		};
		for (const auto* tp : list) {
			if (groupOf(tp).empty()) {
				rows.emplace_back(std::string{}, tp);
			}
		}
		if (homeEntry) {
			for (const auto& e : homeEntry->extra) {
				for (const auto* tp : list) {
					if (auto g = groupOf(tp); !g.empty() && tp->layout.cell && core::IEquals(tp->layout.cell->ToString(), e.cellRef)) {
						rows.emplace_back(std::move(g), tp);
					}
				}
			}
		}
		for (std::size_t i = 0; i < rows.size(); ++i) {
			const auto* tp = rows[i].second;
			if (!rows[i].first.empty() && (i == 0 || rows[i - 1].first != rows[i].first)) {
				w::Spacer(th.gap * 0.5f);
				w::Muted(rows[i].first.c_str());
			}
			const bool open = same(tp->path, current);
			ImGui::PushID(static_cast<int>(i));
			w::Kind     chipKind = w::Kind::Neutral;
			const char* chip = TemplateWord(*tp, &chipKind);  // the rail's and the title row's words
			// author · version, and the mod folder only when it says something new: not the author's own name again,
			// and not for a shipped template (the status word carries that).
			auto detail = std::format("{} · {}", tp->layout.author.empty() ? "no author" : tp->layout.author, tp->layout.version.empty() ? "no version" : tp->layout.version);
			if (!tp->origin.empty() && !core::IEquals(tp->origin, tp->layout.author) && std::string_view(chip) != "shipped") {
				detail += std::format(" · {}", tp->origin);
			}
			// A rail row (EDITOR-UX.md §3.5: a status down a list is a 6 px dot and a muted word, no pill per row).
			const bool clicked = w::HomeRow("row", tp->layout.name.c_str(), detail.c_str(), detail.c_str(), chip, chipKind, open, false, false, false, nullptr, false, -1, 2);
			if (ImGui::BeginItemTooltip()) {
				ImGui::TextUnformatted(open ? "Open" : "Open this template");
				w::Mono(tp->source.c_str());
				w::Muted(PathToUtf8(tp->path).c_str());
				if (tp->layout.priority != 0) {
					w::Muted(std::format("Priority {}", tp->layout.priority).c_str());
				}
				if (tp->layout.autoDraft) {
					w::Muted("Saved by Draft all homes, not by a person: open it and Save to make it yours");
				}
				ImGui::EndTooltip();
			}
			if (clicked && !open) {
				OpenTemplateAt(PathToUtf8(tp->path));
			}
			ImGui::PopID();
		}
		if (a_cell.filePath.empty() && a_cell.savedPath.empty()) {
			w::Small(a_cell.dirty ? "Open now: a draft, not saved yet." : "Open now: the editor's draft.");
		}
		w::Spacer(th.gap);
	}

	void EditorApp::RequestSave()
	{
		if (!_cell || !_ws) {
			return;
		}
		if (ErrorCount(*_cell) > 0) {
			SetStatus("Not saved: the checks find errors", true);
			_panel = Panel::Checks;
			_state.ui.inspectorOpen = true;
			return;
		}
		std::error_code ec;
		const bool      exists = fs::exists(TemplatePath(*_cell), ec);
		const bool      hasTemplate = _cellDraft >= 0 && _homes && !HomeStatus(_homes->homes[static_cast<std::size_t>(_cellDraft)]).empty() && _cell->filePath.empty();
		const bool      noName = _cell->layout.author.empty() && _templateAuthor.empty();  // the dialog asks for one (never "Unknown")
		if (exists || hasTemplate || noName) {
			_confirmSave = true;  // asks first (DrawSavePopup)
		} else {
			SaveTemplate(*_cell);
		}
	}

	void EditorApp::DrawSavePopup()
	{
		if (_confirmSave && !ImGui::IsPopupOpen("Save the template?")) {
			ImGui::OpenPopup("Save the template?");
		}
		if (ImGui::BeginPopupModal("Save the template?", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
			if (!_cell) {
				_confirmSave = false;
				ImGui::CloseCurrentPopup();
				ImGui::EndPopup();
				return;
			}
			std::error_code ec;
			// No author yet: the name first (the file is named after it), kept as Setup's Author.
			const bool needName = _cell->layout.author.empty() && _templateAuthor.empty();
			const bool named = std::ranges::any_of(_saveName, [](char c) { return !std::isspace(static_cast<unsigned char>(c)); });
			fs::path   path = TemplatePath(*_cell);
			bool       enter = false;  // Enter in the name field saves, as the button does
			// A path is as long as the instance's folder: it wraps, the dialog keeps one width.
			ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + 560.0f * w::Th().scale);
			if (needName) {
				w::FieldLabel("Your name");
				if (ImGui::IsWindowAppearing()) {
					_saveName.clear();
					ImGui::SetKeyboardFocusHere();
				}
				ImGui::SetNextItemWidth(ImGui::GetFontSize() * 18.0f);
				enter = ImGui::InputTextWithHint("##savename", "Shown in game; names the file", &_saveName, ImGuiInputTextFlags_EnterReturnsTrue);
				w::Muted("Kept for later saves (Setup > Author)");
				w::Spacer();
				if (named) {
					core::Layout probe;
					probe.name = _cell->layout.name;
					probe.author = _saveName;
					path = home::TemplatePath(SaveBase(), probe, HomeNameFor(*_cell));
				}
			}
			// The place in words: the file under its home's folder, and the mod it goes into. The whole path follows,
			// muted: alone it wrapped inside "Dova Stash Templates" and read as the Dova Stash mod's own Templates folder.
			const auto place = [&](const fs::path& a_path) -> std::string {
				const auto base = SaveBase();
				const auto rel = a_path.lexically_relative(base / L"SKSE" / L"Plugins" / L"DovaStash" / L"Templates");
				if (base.empty() || rel.empty() || rel.begin()->native() == L"..") {
					return {};  // a file opened from somewhere else: its path says it all
				}
				const auto file = PathToUtf8(fs::path(rel).make_preferred());
				return _ws && _ws->Instance() ? std::format("{} in the MO2 mod \"{}\"", file, PathToUtf8(base.filename())) :
												std::format("{} in the game's Data folder", file);
			};
			if (needName && !named) {
				w::Muted("Save to the home's folder, under your name");
			} else if (fs::exists(path, ec)) {
				const auto in = place(path);
				w::Coloured(w::Kind::Warn, ((in.empty() ? PathToUtf8(path) : in) + " exists.").c_str());
				ImGui::TextUnformatted("Overwrite it? The old file is kept as .bak and the version goes up.");
				if (_homes && std::ranges::any_of(_homes->templates.templates, [&](const home::KnownTemplate& tp) { return tp.layout.autoDraft && fs::equivalent(tp.path, path, ec); })) {
					w::Muted("It is an auto-draft (Draft all homes): saved, it is yours");
				}
				if (!in.empty()) {
					w::MutedWrapped(PathToUtf8(path).c_str());
				}
			} else if (const auto in = place(path); in.empty()) {
				ImGui::Text("Save to %s?", PathToUtf8(path).c_str());
			} else {
				ImGui::Text("Save as %s?", in.c_str());
				w::MutedWrapped(PathToUtf8(path).c_str());
			}
			if (_cellDraft >= 0 && _homes) {
				const auto& h = _homes->homes[static_cast<std::size_t>(_cellDraft)];
				const auto  existing = _homes->templates.ForCell(_homes->lo->ToFormRef(h.cell));
				for (const auto* tp : existing) {
					if (tp->path != path) {
						w::Coloured(w::Kind::Info, std::format("This home already has {}: {} ({}).", tp->layout.autoDraft ? "an auto-draft" : "a template", tp->source, tp->origin).c_str());
					}
				}
				if (std::ranges::any_of(existing, [&](const home::KnownTemplate* tp) { return tp->path != path; })) {
					w::Muted("That file is not touched; in game the higher priority, then the newer version, is offered first");
				}
			}
			ImGui::PopTextWrapPos();
			w::Spacer();
			if (w::PrimaryButton("Save", !needName || named, "Type your name first") || (enter && named)) {
				if (needName) {
					_templateAuthor = _saveName;
					_state.author = _templateAuthor;
					_state.Save();
					_cell->layout.author = _templateAuthor;
				}
				_confirmSave = false;
				ImGui::CloseCurrentPopup();
				SaveTemplate(*_cell);
			}
			ImGui::SameLine();
			if (ImGui::Button("Cancel") || ImGui::IsKeyPressed(ImGuiKey_Escape)) {
				_confirmSave = false;
				ImGui::CloseCurrentPopup();
			}
			ImGui::EndPopup();
		}
	}

	void EditorApp::SaveTemplate(OpenCell& a_cell)
	{
		const bool ownMod = _ws && _ws->Instance() && _state.saveTarget.empty();
		const auto r = home::SaveTemplateFile(SaveBase(), a_cell.layout, { .modMeta = ownMod }, HomeNameFor(a_cell));  // a person's save: no auto-draft mark
		if (r.ok) {
			a_cell.dirty = false;
			a_cell.savedPath = PathToUtf8(r.path);
			a_cell.saveMessage = std::format("Saved version {} to {}{}", r.version, a_cell.savedPath, r.replaced ? " (the old file is kept as .bak)" : "");
			if (ownMod) {
				a_cell.saveMessage += std::format(". In MO2: refresh with F5 and enable the \"{}\" mod", home::kTemplatesMod);
			}
			SetStatus(std::format("Saved version {}", r.version));
			Log("saved: {} version {}{}", a_cell.savedPath, r.version, r.replaced ? " (over the old file, kept as .bak)" : "");
			Revalidate(a_cell);
			if (a_cell.layout.cell) {
				const auto key = _cellDraft >= 0 && _homes ? _homes->homes[static_cast<std::size_t>(_cellDraft)].cellRef : a_cell.layout.cell->ToString();
				_state.Advance(key, a_cell.layout.name, HomeStage::Saved, a_cell.savedPath);
			}
			if (_homes && _ws) {
				_homes->templates = home::LoadTemplateIndex(*_ws);
				if (_cellDraft >= 0 && static_cast<std::size_t>(_cellDraft) < _homes->entries.size() && _homes->entries[static_cast<std::size_t>(_cellDraft)].draft) {
					auto& e = _homes->entries[static_cast<std::size_t>(_cellDraft)];
					if (a_cell.filePath.empty()) {
						e.draft->layout = a_cell.layout;  // the draft was open: saved, it has nothing unsaved
						e.reviewed = false;
					}
					e.saveMessage = a_cell.saveMessage;
				}
			}
		} else {
			a_cell.saveMessage = "Not saved: " + r.error;
			SetStatus(a_cell.saveMessage, true);
		}
	}

	void EditorApp::SaveTemplateAs(OpenCell& a_cell)
	{
		const auto file = PickSaveJsonFile(core::TemplateFileStem(a_cell.layout.name) + ".json");
		if (!file) {
			return;
		}
		a_cell.layout.requiredPlugins = core::ReferencedPlugins(a_cell.layout);
		auto copy = a_cell.layout;
		copy.autoDraft = false;  // a person's copy (DESIGN §6.8)
		if (core::SaveLayoutFile(PathFromUtf8(*file), copy)) {
			a_cell.saveMessage = "Saved a copy to " + *file;
			SetStatus("Saved a copy");
		} else {
			a_cell.saveMessage = "Not saved: cannot write " + *file;
			SetStatus(a_cell.saveMessage, true);
		}
	}

	bool EditorApp::DrawKeepRules(core::Layout& a_layout)
	{
		bool changed = false;
		if (!a_layout.keep) {
			w::Muted("None: the player's own keep rules apply");
			if (w::Button("Add keep rules")) {
				a_layout.keep.emplace();
				changed = true;
			}
			return changed;
		}
		auto& k = *a_layout.keep;
		bool  inherit = k.Inherits();
		if (w::Check("Also the player's global rules", inherit)) {
			k.inherit = inherit ? std::optional<bool>{} : std::optional<bool>{ false };
			changed = true;
		}
		w::Tip("Off writes \"inherit\": false: only these rules apply in this home");
		auto list = [&](const char* a_id, const char* a_label, std::vector<std::string>& a_items) {
			bool focusList = false;
			ImGui::PushID(a_id);
			w::FieldLabel(a_label);
			const float rightX = ImGui::GetCursorScreenPos().x + ImGui::GetContentRegionAvail().x;
			for (std::size_t i = 0; i < a_items.size(); ++i) {
				ImGui::PushID(static_cast<int>(i));
				if (i > 0) {
					w::FlowNext(w::ChipWidth(a_items[i].c_str(), true), rightX);
				}
				// The rule a Checks line was clicked for: in an error-coloured chip, scrolled into sight.
				const bool focus = _keepFocusFrames > 0 && a_items[i] == _keepFocus;
				if (w::ChipClose(a_items[i].c_str(), focus ? w::Kind::Error : w::Kind::Accent)) {
					a_items.erase(a_items.begin() + static_cast<std::ptrdiff_t>(i));
					changed = true;
					ImGui::PopID();
					break;
				}
				if (focus && _keepFocusFrames > kKeepFocusFrames - 3) {
					ImGui::SetScrollHereY(0.35f);  // over the first frames, while the panel lays out
					focusList = true;
				}
				ImGui::PopID();
			}
			static std::map<std::string, std::string> entry;
			auto&                                     text = entry[a_id];
			ImGui::SetNextItemWidth(-FLT_MIN);
			if (focusList && _keepFocusFrames == kKeepFocusFrames - 2) {
				ImGui::SetKeyboardFocusHere();  // its list's field, to pick the item again
			}
			if (ImGui::InputTextWithHint("##add", "+ category, form ref, equipped, favorited, quest", &text, ImGuiInputTextFlags_EnterReturnsTrue) && !Trim(text).empty()) {
				a_items.emplace_back(Trim(text));
				text.clear();
				changed = true;
			}
			ImGui::PopID();
		};
		list("always", "Always keep", k.always);
		list("never", "Never keep", k.never);
		_keepFocusFrames = std::max(_keepFocusFrames - 1, 0);
		w::FieldLabel("Quotas");
		int remove = -1;
		for (std::size_t i = 0; i < k.quotas.size(); ++i) {
			auto& q = k.quotas[i];
			ImGui::PushID(static_cast<int>(i));
			if (q.category || (!q.keywordsAny && !q.forms)) {
				std::string cat = q.category.value_or("");
				ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x * 0.55f);
				if (ImGui::InputTextWithHint("##cat", "category", &cat)) {
					q.category = cat;
					changed = true;
				}
			} else {
				w::Muted(q.keywordsAny ? "by keywords (kept)" : "by forms (kept)");
			}
			ImGui::SameLine();
			ImGui::SetNextItemWidth(ImGui::GetFontSize() * 4.5f);
			changed |= ImGui::InputInt("##quota", &q.quota, 0);
			ImGui::SameLine();
			changed |= ImGui::Checkbox("Restock##restock", &q.restock);
			w::Tip("Also top the player up to this many from the home's containers (Restock)");
			ImGui::SameLine();
			if (w::IconButton("rm", w::Icon::Close, "Remove")) {
				remove = static_cast<int>(i);
			}
			ImGui::PopID();
		}
		if (remove >= 0) {
			k.quotas.erase(k.quotas.begin() + remove);
			changed = true;
		}
		ImGui::PushFont(w::Th().smallFont);
		if (w::LinkButton("+ quota")) {
			core::QuotaRule q;
			q.category = "";
			q.quota = 1;
			q.restock = true;  // as in the game's panel: a new quota is something to carry
			k.quotas.push_back(std::move(q));
			changed = true;
		}
		w::Tip("Keep up to this many items of a category on the player");
		ImGui::SameLine(0.0f, 2.0f * w::Th().pad);
		if (w::LinkButton("Remove keep rules")) {
			a_layout.keep.reset();
			changed = true;
		}
		ImGui::PopFont();
		return changed;
	}

	void EditorApp::DrawTemplate(OpenCell& a_cell)
	{
		auto&       t = a_cell.layout;
		bool        changed = false;
		const auto& th = w::Th();
		// One Save, the title row's (Ctrl+S); Save as... and Copy JSON are in the menu. The panel is the template's fields.
		ImGui::PushItemWidth(-FLT_MIN);
		DrawTemplateList(a_cell);
		w::SectionHead("Template");
		// A field the Checks panel warns about: its border in amber and one line under it saying why.
		const auto fieldWarn = [&](bool a_bad) {
			if (a_bad) {
				ImGui::PushStyleColor(ImGuiCol_Border, th.warn);
			}
			return a_bad;
		};
		const bool untitled = t.name.empty();
		const bool badVersion = !t.version.empty() && !core::SemVer::Parse(t.version);
		w::FieldLabel("Name");
		const bool nameTint = fieldWarn(untitled);
		changed |= ImGui::InputText("##name", &t.name);
		ImGui::PopStyleColor(nameTint ? 1 : 0);
		if (untitled) {
			w::Coloured(w::Kind::Warn, "Give it a name: the game shows it to the player");
		}
		w::FieldLabel("Author");
		if (ImGui::InputTextWithHint("##author", "Your name, shown in the game", &t.author)) {
			_templateAuthor = t.author;
			_state.author = t.author;
			changed = true;
		}
		if (ImGui::IsItemDeactivatedAfterEdit()) {
			_state.Save();
		}
		// Version and Priority side by side: the two labels on one line, the two fields under them, 8 px apart like framed buttons.
		const float gap = ImGui::GetStyle().ItemSpacing.x;
		const float half = std::floor((ImGui::GetContentRegionAvail().x - gap) * 0.5f);
		const float x0 = ImGui::GetCursorPosX();
		w::FieldLabel("Version");
		ImGui::SameLine(x0 + half + gap);
		w::FieldLabel("Priority");
		ImGui::SetNextItemWidth(half);
		const bool versionTint = fieldWarn(badVersion);
		changed |= ImGui::InputText("##version", &t.version);
		ImGui::PopStyleColor(versionTint ? 1 : 0);
		w::Tip("A version number such as 1.0 or 1.2.3: a newer one replaces the player's older copy");
		ImGui::SameLine(x0 + half + gap);
		ImGui::SetNextItemWidth(half);
		changed |= ImGui::InputInt("##priority", &t.priority, 0);
		if (badVersion) {
			w::Coloured(w::Kind::Warn, "Version: write a number such as 1.0 or 1.2.3");
		}
		w::FieldLabel("Note");
		changed |= NoteField("##note", t.note);
		{
			const auto master = std::ranges::find_if(a_cell.info.refs, [&](const home::PlacedRef& p) { return t.master && a_cell.lo->ToFormRef(p.key) == *t.master; });
			const auto withCategories = std::ranges::count_if(t.containers, [](const core::ContainerBinding& b) { return !b.ignored && !b.categories.empty(); });
			const auto ignored = std::ranges::count_if(t.containers, [](const core::ContainerBinding& b) { return b.ignored; });
			// 4 px over the item gap: the summary sits a field gap (16 px) under the Note box, the template's own facts
			// rather than a caption of the note.
			w::Spacer(4.0f * th.scale);
			ImGui::PushTextWrapPos(0.0f);
			// The master alone on its line, then the template's bindings counted together: the containers and the
			// displays, each line short enough that none wraps onto a line beginning with the separator.
			// The master of a home of several areas stands in one of them: named from there too, not "none" in a cellar.
			w::MutedWrapped(std::format("Master: {}", master != a_cell.info.refs.end() ? std::string(GameName(*master)) :
			                                          t.master                         ? HomeRefName(a_cell, *t.master) + ", in another area" :
			                                                                             std::string("none")).c_str());
			// "listed": the template's entries (all its cells), not the cell's objects the drawer's tabs count.
			w::MutedWrapped(std::format("{} container{} listed ({} with categories, {} off-limits)", t.containers.size(), t.containers.size() == 1 ? "" : "s", withCategories, ignored).c_str());
			w::MutedWrapped(std::format("{} display{} listed", t.displays.size(), t.displays.size() == 1 ? "" : "s").c_str());
			w::MutedWrapped(("Requires " + Join(t.requiredPlugins)).c_str());
			ImGui::PopTextWrapPos();
		}
		// "conflicts" (DESIGN §6.2): mods that rebuild this home. The game does not offer the template while one is loaded.
		w::FieldLabel("Conflicts");
		if (!_conflictsActive) {
			_conflictsEdit = Join(t.conflictPlugins);
		}
		ImGui::InputTextWithHint("##conflicts", "Plugins that rebuild this home", &_conflictsEdit);
		_conflictsActive = ImGui::IsItemActive();
		w::Tip("Not offered while one of these is loaded (comma-separated plugin files, e.g. WynterBreezehomeRedux.esp)");
		if (ImGui::IsItemDeactivatedAfterEdit()) {
			std::vector<std::string> plugins;
			for (std::size_t pos = 0; pos <= _conflictsEdit.size();) {
				const auto end = std::min(_conflictsEdit.find(',', pos), _conflictsEdit.size());
				auto       name = Trim(std::string_view(_conflictsEdit).substr(pos, end - pos));
				if (!name.empty() && std::ranges::none_of(plugins, [&](const std::string& p) { return core::IEquals(p, name); })) {
					plugins.emplace_back(name);
				}
				pos = end + 1;
			}
			if (plugins != t.conflictPlugins) {
				t.conflictPlugins = std::move(plugins);
				changed = true;
			}
		}

		// The home's areas: its main cell and the cells joined to it (a cellar, the grounds), by their game names; the
		// form ids are in the tooltips. Plain words: an author reads what each line is for without the spec.
		w::SectionHead("Areas", "A home can span several cells (a cellar, the grounds). Each joined area has a name players see in the hotkey menu, and can have its own master for leftovers");
		{
			const auto openRef = a_cell.lo->ToFormRef(a_cell.info.key);
			// A cell as the Doors table names it ("Skyrim (-3, -17)" for unnamed grounds); the form id if it is not loaded.
			auto cellName = [&](const core::FormRef& a_ref) {
				const auto key = a_cell.lo->ParseFormRef(a_ref.ToString());
				return key ? home::PlaceName(*a_cell.lo, *key) : a_ref.ToString();
			};
			auto areaRow = [&](const core::FormRef& a_ref, const char* a_role) {
				ImGui::TextUnformatted(cellName(a_ref).c_str());
				w::Tip(a_ref.ToString().c_str());
				ImGui::SameLine(0.0f, w::Th().pad);
				w::Muted(a_ref == openRef ? std::format("{} · open now", a_role).c_str() : a_role);
			};
			if (t.cell) {
				areaRow(*t.cell, "main area");
			}
			int remove = -1;
			for (std::size_t i = 0; i < t.cells.size(); ++i) {
				auto& c = t.cells[i];
				ImGui::PushID(static_cast<int>(i));
				w::Spacer(1.0f);
				areaRow(c.cell, "joined");
				changed |= ImGui::InputTextWithHint("##label", "Name players see, e.g. Grounds", &c.label);
				w::Tip("The area's name in the hotkey menu and the panel");
				// Its area master (cells[].master): set from the Selection panel, Role > Area master.
				const std::string master = c.master ? "Leftovers here go to " + HomeRefName(a_cell, *c.master) : std::string("No master here: leftovers wait for the main area's master");
				ImGui::PushTextWrapPos(0.0f);
				w::MutedWrapped(master.c_str());
				ImGui::PopTextWrapPos();
				w::Tip("Items with no container of their own go to this area's master while you are here (select a chest: Role, Area master)");
				ImGui::PushFont(w::Th().smallFont);
				if (w::LinkButton("Take this area out of the home")) {
					remove = static_cast<int>(i);
				}
				ImGui::PopFont();
				ImGui::PopID();
			}
			// Taking an area out asks once (DrawTakeOutPopup: it takes the area's containers and displays with it); Ctrl+Z
			// brings it back. The Doors tab's untick asks the same.
			if (remove >= 0) {
				_confirmTakeOut = remove;
			}
			if (t.cells.empty()) {
				w::Muted("One area. To add a cellar or the grounds, open the Doors tab.");
			}
			if (CellInHome(a_cell) && !(t.cell && *t.cell == openRef)) {
				if (w::Button("List this cell's containers")) {
					// The draft's container entries for this cell (labels, respawning and upgrade containers ignored).
					core::Diagnostics diags;
					const auto        draft = home::DraftTemplate(*a_cell.lo, a_cell.info, diags);
					auto              entries = draft.containers;
					auto              joined = std::ranges::find_if(t.cells, [&](const core::HomeCell& c) { return c.cell == openRef; });
					if (draft.master && joined != t.cells.end() && !joined->master && !t.IsAnyMaster(*draft.master) && !t.FindContainer(*draft.master)) {
						joined->master = draft.master;  // the cell's own draft master: its area master (cells[].master)
					} else if (draft.master) {
						core::ContainerBinding m;
						m.ref = *draft.master;
						for (const auto& p : a_cell.info.refs) {
							if (a_cell.lo->ToFormRef(p.key) == m.ref) {
								m.label = GameName(p);
							}
						}
						entries.push_back(std::move(m));
					}
					for (auto& e : entries) {
						if (!t.FindContainer(e.ref) && !t.IsAnyMaster(e.ref)) {
							t.containers.push_back(std::move(e));
						}
					}
					changed = true;
				}
				w::Tip("Adds every container of the open cell the template does not list yet (its best chest as the area master, when it has none)");
			}
			// The open cell's facts in words (Dova Stash's safety checks use them: an owner who is not the player, or
			// containers that reset, would take stored items back). The raw records are in the tooltip.
			const std::string owner = a_cell.info.ownedByPlayer ? std::string("you") : a_cell.info.owner ? a_cell.info.ownerLabel : std::string("nobody");
			std::string       facts = std::format("Owned by {}. {}.", owner, a_cell.info.neverResets ? "Its containers never reset" : "Its containers may reset");
			facts += std::format("\nLast changed by {}", a_cell.info.lastOverride);
			std::string raw = std::format("{} ({})\nLocation {}", a_cell.info.editorId, a_cell.info.interior ? "interior" : "exterior", a_cell.info.location ? a_cell.info.locationLabel : std::string("none"));
			if (!a_cell.info.locationKeywords.empty()) {
				raw += " [" + Join(a_cell.info.locationKeywords) + "]";
			}
			raw += "\nEncounter zone " + (a_cell.info.encounterZone.empty() ? std::string("none") : a_cell.info.encounterZone);
			w::Spacer(2.0f);
			{
				// The open cell by its name, as the Areas rows above name it (its area label when it has one): in a home of
				// several cells "This cell" would not say which.
				std::string head = cellName(openRef);
				for (const auto& c : t.cells) {
					if (c.cell == openRef && !c.label.empty()) {
						head = c.label;
					}
				}
				w::FieldLabel(head.c_str());
			}
			ImGui::PushFont(w::Th().smallFont);
			ImGui::PushTextWrapPos(0.0f);
			w::MutedWrapped(facts.c_str());
			ImGui::PopTextWrapPos();
			ImGui::PopFont();
			w::Tip(raw.c_str());
		}

		w::SectionHead("Displays");
		{
			// "fillDisplays" (DESIGN §8.4): which displays Deposit fills in this home, over the player's own setting.
			static constexpr std::array<std::pair<std::optional<core::DisplayFill>, const char*>, 4> kFill{ {
				{ std::nullopt, "The player's setting" },
				{ core::DisplayFill::All, "All displays" },
				{ core::DisplayFill::UniquesOnly, "Uniques only" },
				{ core::DisplayFill::Off, "Off" },
			} };
			const auto current = std::ranges::find(kFill, t.fillDisplays, &std::pair<std::optional<core::DisplayFill>, const char*>::first);
			w::FieldLabel("Fill");
			// A set of kinds chosen in game (["rack", "bookshelf"]) has no entry here: picking one replaces it.
			if (w::BeginCombo("##fill", current != kFill.end() ? current->second : t.fillDisplays ? "Some kinds" : kFill[0].second)) {
				for (const auto& [fill, label] : kFill) {
					if (ImGui::Selectable(label, fill == t.fillDisplays) && fill != t.fillDisplays) {
						t.fillDisplays = fill;
						changed = true;
					}
				}
				w::EndCombo();
			}
			w::Tip("Which displays Deposit fills in this home. Uniques only: every plaque and case made for its own items, listed "
			       "here or not; racks, mannequins and bookshelves stay as the player dresses them. A player's own choice in game wins");
		}

		w::SectionHead("Keep rules");
		changed |= DrawKeepRules(t);

		w::SectionHead("Save");
		{
			const auto targets = SaveTargets();
			auto       name = [](const std::string& a_t) { return a_t.empty() ? std::string(home::kTemplatesMod) : a_t; };
			if (std::ranges::find(targets, _state.saveTarget) == targets.end()) {
				_state.saveTarget.clear();  // a mod no longer offered (disabled, or the one that ships Dova Stash)
				_state.Save();
			}
			w::FieldLabel("Save to");
			if (targets.size() <= 1) {
				ImGui::TextUnformatted(name(_state.saveTarget).c_str());  // one place to save: no list to open
			} else if (w::BeginCombo("##target", name(_state.saveTarget).c_str())) {
				for (const auto& tg : targets) {
					if (ImGui::Selectable(name(tg).c_str(), tg == _state.saveTarget)) {
						_state.saveTarget = tg;
						_state.Save();
					}
				}
				w::EndCombo();
			}
			const bool        noName = a_cell.layout.author.empty() && _templateAuthor.empty();
			const std::string targetTip = (_state.saveTarget.empty() ? "A mod of its own, never MO2's overwrite folder: clearing overwrite cannot delete it\n" : "An existing mod that holds templates\n") +
			                              PathToUtf8(TemplatePath(a_cell)) + (noName ? "\nSave asks for your name" : "");
			w::Tip(targetTip.c_str());
			ImGui::PushTextWrapPos(0.0f);
			if (!a_cell.saveMessage.empty()) {
				w::ColouredWrapped(a_cell.saveMessage.starts_with("Not saved") ? w::Kind::Error : w::Kind::Ok, a_cell.saveMessage.c_str());
			}
			ImGui::PopTextWrapPos();
		}
		ImGui::PopItemWidth();
		if (changed) {
			a_cell.dirty = true;
			Revalidate(a_cell);
		}
	}

	void EditorApp::DrawTakeOutPopup()
	{
		// "Take this area out of the home" (the Template panel's Areas) and the Doors tab's untick of a joined area: one ask,
		// drawn with the frame's other dialogs so either place can raise it.
		if (!_cell || _confirmTakeOut < 0 || static_cast<std::size_t>(_confirmTakeOut) >= _cell->layout.cells.size()) {
			_confirmTakeOut = -1;
			if (ImGui::IsPopupOpen("###takeout")) {
				// Nothing to ask about any more (the area went by Ctrl+Z, another home opened): the dialog goes too.
				if (ImGui::BeginPopupModal("###takeout", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
					ImGui::CloseCurrentPopup();
					ImGui::EndPopup();
				}
			}
			return;
		}
		auto& a_cell = *_cell;
		auto& t = a_cell.layout;
		const auto& area = t.cells[static_cast<std::size_t>(_confirmTakeOut)];
		// A cell as the Doors table names it ("Skyrim (-3, -17)" for unnamed grounds); the form id if it is not loaded.
		const auto key = a_cell.lo->ParseFormRef(area.cell.ToString());
		const std::string areaName = !area.label.empty() ? area.label : key ? home::PlaceName(*a_cell.lo, *key) : area.cell.ToString();
		// The refs of the area, from the open cell, the home's cells read for the checks, or (a home opened on its draft)
		// the draft's cells, where a Grounds area the open cell does not reach lives (HomeRefName reads them too).
		std::vector<core::FormRef> refs;
		const auto add = [&](const esp::LoadOrder& a_lo, const home::CellInfo& a_info) {
			if (a_lo.ToFormRef(a_info.key) == area.cell) {
				for (const auto& p : a_info.refs) {
					const auto ref = a_lo.ToFormRef(p.key);
					if (std::ranges::find(refs, ref) == refs.end()) {
						refs.push_back(ref);
					}
				}
			}
		};
		add(*a_cell.lo, a_cell.info);
		for (const auto& c : a_cell.homeCells) {
			add(*a_cell.lo, c);
		}
		if (_cellDraft >= 0 && _homes && _homes->lo && static_cast<std::size_t>(_cellDraft) < _homes->entries.size()) {
			if (const auto* d = _homes->entries[static_cast<std::size_t>(_cellDraft)].draft.get()) {
				for (const auto& c : d->cells) {
					add(*_homes->lo, c);
				}
			}
		}
		const auto inArea = [&](const core::FormRef& a_ref) { return std::ranges::find(refs, a_ref) != refs.end(); };
		if (!ImGui::IsPopupOpen("###takeout")) {
			ImGui::OpenPopup("###takeout");
		}
		// An auto-sized modal fits its body, not its title: the title sets the least width, so a long area name shows whole.
		const std::string takeTitle = std::format("Take {} out of the home?", areaName);
		ImGui::SetNextWindowSizeConstraints(ImVec2(ImGui::CalcTextSize(takeTitle.c_str()).x + ImGui::GetStyle().WindowPadding.x * 2.0f + ImGui::GetStyle().FramePadding.x * 2.0f, 0.0f),
			ImVec2(FLT_MAX, FLT_MAX));
		if (!ImGui::BeginPopupModal((takeTitle + "###takeout").c_str(), nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
			return;
		}
		const auto  containers = std::ranges::count_if(t.containers, [&](const core::ContainerBinding& b) { return inArea(b.ref); });
		const auto  displays = std::ranges::count_if(t.displays, [&](const core::DisplayBinding& d) { return inArea(d.ref); });
		std::string what;
		if (containers > 0 || displays > 0) {
			// "Its container leaves", "Its 3 containers leave", "Its container and 2 displays leave": no "1", and the verb agrees.
			const auto part = [](std::ptrdiff_t a_n, const char* a_one, const char* a_many) { return a_n == 1 ? std::string(a_one) : std::format("{} {}", a_n, a_many); };
			what = "Its ";
			what += containers > 0 ? part(containers, "container", "containers") : "";
			what += containers > 0 && displays > 0 ? " and " : "";
			what += displays > 0 ? part(displays, "display", "displays") : "";
			what += containers + displays == 1 ? " leaves the template too" : " leave the template too";
		} else {
			what = "The area leaves the template";
		}
		ImGui::TextUnformatted(what.c_str());
		w::Muted(containers + displays > 1 ? "Ctrl+Z brings them back" : "Ctrl+Z brings it back");
		w::Spacer();
		const int answer = w::ConfirmAsk("Take it out", "Keep it");
		if (answer == 1) {
			std::erase_if(t.containers, [&](const core::ContainerBinding& b) { return inArea(b.ref); });
			std::erase_if(t.displays, [&](const core::DisplayBinding& d) { return inArea(d.ref); });
			if (t.master && inArea(*t.master)) {
				t.master.reset();
			}
			t.cells.erase(t.cells.begin() + _confirmTakeOut);
			a_cell.dirty = true;
			Revalidate(a_cell);
		}
		if (answer != 0) {
			_confirmTakeOut = -1;
			ImGui::CloseCurrentPopup();
		}
		ImGui::EndPopup();
	}
}
