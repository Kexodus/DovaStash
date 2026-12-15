// The command palette (docs/EDITOR-UX.md §2.9, Ctrl+K): one text field over the viewport. Typing matches, in
// this order, commands, homes (opens), the open home's containers and displays (selects and frames), categories (gives
// one to the selected containers). A word that starts with the query first, then the query inside a word, then the
// letters in order, those only while nothing matches better. It opens with no row chosen, so Enter runs nothing until a
// query or an arrow picks one; a query changed in any way puts the choice back on its first row. Esc closes.

#include <algorithm>
#include <array>
#include <cmath>
#include <format>
#include <numbers>
#include <unordered_map>

#include <imgui.h>
#include <imgui_internal.h>  // GetActiveID: characters typed into the box this frame
#include <imgui_stdlib.h>

#include "Util.h"
#include "ui/App.h"
#include "ui/Common.h"
#include "ui/Themes.h"

namespace dova::editor::ui
{
	using namespace detail;

	namespace
	{
		// 3: a word of the text starts with the query ("save" in "Save as..."), 2: inside a word, 1: the letters in
		// order ("rfc" in "Restfell Cave"), 0: no match.
		int Match(std::string_view a_text, std::string_view a_query)
		{
			if (a_query.empty()) {
				return 3;
			}
			if (IContains(a_text, a_query)) {
				const auto lower = [](std::string_view a_s) {
					std::string out(a_s);
					std::ranges::transform(out, out.begin(), [](char c) { return static_cast<char>(std::tolower(static_cast<unsigned char>(c))); });
					return out;
				};
				const auto text = lower(a_text), query = lower(a_query);
				for (auto at = text.find(query); at != std::string::npos; at = text.find(query, at + 1)) {
					if (at == 0 || !std::isalnum(static_cast<unsigned char>(text[at - 1]))) {
						return 3;
					}
				}
				return 2;
			}
			std::size_t k = 0;
			for (const char c : a_text) {
				if (k < a_query.size() && std::tolower(static_cast<unsigned char>(c)) == std::tolower(static_cast<unsigned char>(a_query[k]))) {
					++k;
				}
			}
			return k == a_query.size() ? 1 : 0;
		}
	}

	std::vector<EditorApp::Command> EditorApp::Commands()
	{
		const bool cell = _cell != nullptr;
		const bool idle = !Busy();
		std::vector<Command> out;
		auto add = [&](std::string a_label, std::string a_key, bool a_enabled, std::function<void()> a_run) {
			out.push_back({ std::move(a_label), std::move(a_key), a_enabled, std::move(a_run) });
		};
		add(SaveMakesCopy() ? "Save a copy" : "Save", "Ctrl+S", cell, [this] { RequestSave(); });  // as the title row's button
		add("Save as...", "", cell, [this] { SaveTemplateAs(*_cell); });
		add("Open a home", "Ctrl+F", _ws != nullptr, [this] { FindAHome(); });  // the rail's search: the start screen's first card's name
		add("Open a template...", "Ctrl+O", _ws != nullptr, [this] { OpenTemplateFile(); });  // as the start screen's card
		add("Rescan load order", "F5", _ws != nullptr, [this] { Rescan(); });
		add("Draft this home", "", cell, [this] { DraftThisHome(); });
		add("Draft all homes", "Ctrl+D", _ws != nullptr, [this] { StartBulkDraft(); });
		if (cell) {  // each makes the draft when there is none yet (OpenDraft)
			add("Accept all", "", cell && idle, [this] { AcceptAll(); });
			add("Reject the weak ones", "", cell && idle, [this] { RejectWeak(); });
			add("Draft again", "", cell && idle, [this] { DraftAgain(); });
		}
		if (const auto n = SaveableDrafts(); n > 0) {
			add(std::format("Save {} draft{}...", n, n == 1 ? "" : "s"), "", true, [this] { _confirmSaveAll = true; });
		}
		add("Undo", "Ctrl+Z", !_undo.empty(), [this] { Undo(); });
		add("Redo", "Ctrl+Y", !_redo.empty(), [this] { Redo(); });
		add("3D view", "1", cell, [this] { _state.ui.view = 0; });
		add("Plan", "2", cell, [this] { _state.ui.view = 1; });
		add("Overview", "Home", cell, [this] { Overview(); });
		add("Frame selection", "F", cell && _selectedRef >= 0, [this] { FrameSelected(); });
		add("Pick only what the template uses", "P", cell, [this] { _selectMode = true; });
		add("Pick anything (walls, clutter)", "P", cell, [this] { _selectMode = false; });
		add("Colours off", "", cell, [this] { _colours = Colours::None; });
		add("Colours by category", "C", cell, [this] { _colours = Colours::Category; });
		add("Colours by fill", "V", cell, [this] { _colours = Colours::Fill; });
		add("Layers off: containers and displays only", "", cell, [this] {
			_view.showStructure = _view.showDoors = _view.showFurniture = _view.showActors = _view.showEffects = _planEffects = false;
			_showMarkers = false;
			_view.showContainers = _view.showDisplays = true;
		});
		add("Layers on: everything", "", cell, [this] {
			_view.showStructure = _view.showContainers = _view.showDisplays = _view.showDoors = _view.showFurniture = _view.showActors = _view.showEffects =
				_planEffects = _view.showMissing = true;
		});
		add("Layers...", "L", cell, [this] { w::OpenPopover("layers"); });
		// Each layer of the Layers popover by its name ("roof", "furniture"): the command says what running it does.
		auto layer = [&](const char* a_name, bool& a_on, bool a_there = true) {
			if (cell && a_there) {
				add(std::format("{} {}", a_on ? "Hide" : "Show", a_name), "layer", true, [&a_on] { a_on = !a_on; });
			}
		};
		const bool view3d = _state.ui.view == 0;
		layer("structure", _view.showStructure);
		layer("containers", _view.showContainers);
		layer("displays", _view.showDisplays);
		layer("doors", _view.showDoors);
		layer("furniture", _view.showFurniture);
		layer("people", _view.showActors);
		layer("disabled references", _view.showDisabled);
		layer("effects", view3d ? _view.showEffects : _planEffects);
		layer("missing meshes", _view.showMissing, view3d);
		layer("the roof", _showRoof, view3d && cell && _cell->info.interior && _roofZ < 1e9f);
		add("Homes rail", "Ctrl+1", true, [this] { _panels.ShowHomes(_state.ui, !_panels.HomesOpen(_state.ui)); });
		add("Drawer", "Ctrl+2", cell, [this] { _state.ui.drawerOpen = !_state.ui.drawerOpen; });
		add("Inspector", "Ctrl+3", true, [this] { _panels.ShowInspector(_state.ui, !_panels.InspectorOpen(_state.ui)); });
		auto drawer = [this](DrawerTab a_tab) {
			return [this, a_tab] {
				_drawerTab = a_tab;
				_state.ui.drawerOpen = true;
			};
		};
		add("Containers list", "", cell, drawer(DrawerTab::Containers));
		add("Displays list", "", cell, drawer(DrawerTab::Displays));
		add("Doors", "", cell, drawer(DrawerTab::Doors));
		add("Where items go", "", cell, drawer(DrawerTab::Preview));
		auto panel = [this](Panel a_panel) {
			return [this, a_panel] {
				_panel = a_panel;
				_panels.ShowInspector(_state.ui, true);
			};
		};
		add("Selection panel", "", cell, panel(Panel::Selection));
		add("Template panel", "", cell, panel(Panel::Template));
		add("Draft panel", "", cell, panel(Panel::Draft));
		add("Checks", "", cell, panel(Panel::Checks));
		add("Back to the cell before", "", !_history.empty() && idle, [this] { GoBack(); });  // as the title row's Back
		add("Clear the selection", "Esc", !Selection().empty(), [this] { Select(-1); });
		add("Remove the selection from the template", "Delete", cell && !Selection().empty(), [this] { RequestDelete(); });
		add("Make the nearest chest the master", "", cell && idle, [this] { MakeNearestMaster(*_cell); });
		add("Start", "", true, [this] { _showStart = true; });
		add("Setup", "", true, [this] { w::OpenPopover("setup"); });
		add("UI size: larger", "Ctrl+=", true, [this] { StepTextScale(1); });
		add("UI size: smaller", "Ctrl+-", true, [this] { StepTextScale(-1); });
		add("UI size: auto", "Ctrl+0", true, [this] { SetTextScale(0.0f); });
		for (const auto& theme : w::AllThemes()) {
			add("Theme: " + theme.name, "", true, [this, name = theme.name] { PickTheme(name); });
		}
		add("Shortcuts", "", true, [this] { _showShortcuts = true; });
		return out;
	}

	void EditorApp::DrawPalette()
	{
		if (!_paletteOpen) {
			return;
		}
		const auto& t = w::Th();
		struct Item
		{
			std::string           label;
			std::string           detail;  // muted, after the label
			std::string           right;   // shortcut or kind
			bool                  enabled{ true };
			int                   score{ 0 };
			std::function<void()> run;
			const char*           disabledTip{ nullptr };  // why it is greyed
			int                   order{ 2 };              // among rows of one score: go-to rows (0 objects, 1 homes) before commands (2), categories last (3)
		};
		std::vector<Item> items;
		const std::string query = std::string(Trim(_palette));
		for (auto& c : Commands()) {
			if (const int s = Match(c.label, query); s > 0) {
				items.push_back({ c.label, {}, c.shortcut, c.enabled, s, std::move(c.run) });
			}
		}
		if (!query.empty()) {
			if (_homes) {
				int n = 0;
				for (std::size_t i = 0; i < _homes->homes.size() && n < 40; ++i) {
					const auto& h = _homes->homes[i];
					if (const int s = std::max(Match(h.name, query), IContains(h.plugin, query) ? 2 : 0); s > 0) {
						items.push_back({ h.name, h.plugin, "home", true, s, [this, i] { OpenHome(static_cast<int>(i)); }, nullptr, 1 });
						++n;
					}
				}
			}
			if (_cell) {
				int        n = 0;
				const auto floor = FloorOf(_cell->info);
				// The open area's name in a home of several (the Doors tab's: its label, else the place).
				std::string area;
				if (!_cell->layout.cells.empty()) {
					const auto openRef = _cell->lo->ToFormRef(_cell->info.key);
					const auto it = std::ranges::find_if(_cell->layout.cells, [&](const core::HomeCell& c) { return c.cell == openRef; });
					area = it != _cell->layout.cells.end() && !it->label.empty() ? it->label : home::PlaceName(*_cell->lo, _cell->info.key);
				}
				// A row's words: the template's label with the game's name after it, else the game's name. A label with its
				// own brackets takes the name after a dot ("Barrel (by the bedroom wardrobe) · Barrel"), and a label that
				// starts with the name says it already ("Barrel (by the bedroom wardrobe)").
				const auto rowLabel = [&](const home::PlacedRef& a_r) {
					std::string label = RefTitle(a_r);
					if (const auto* b = _cell->layout.FindContainer(_cell->lo->ToFormRef(a_r.key)); b && !b->label.empty() && b->label != label) {
						const std::string_view first = std::string_view(b->label).substr(0, b->label.find_first_of(" ("));
						if (first.size() == label.size() && IContains(first, label)) {
							label = b->label;
						} else {
							label = b->label.find('(') != std::string::npos ? b->label + " · " + label : b->label + " (" + label + ")";
						}
					}
					return label;
				};
				// Rows whose words repeat told apart as the Selection panel does: the height ("Chest · 3.1 m"); when the
				// height ties too, the side of the room it stands on ("Chest · 0.0 m · north-east"), then a number.
				const auto heightOf = [&](const home::PlacedRef& a_r) -> std::string {
					if (floor.OutsideAt(floor.SeenAt(a_r))) {
						return " · outside";  // the tables' Height for one out of the home
					}
					const float m = floor.Metres(floor.SeenAt(a_r)[2]);
					return std::format(" · {:.1f} m", std::abs(m) < 0.05f ? 0.0f : m);
				};
				std::array<float, 2>                 centre{};
				int                                  placed = 0;
				std::unordered_map<std::string, int> repeats;  // each row's words, counted once per frame
				for (const auto& o : _cell->info.refs) {
					if (o.IsContainer() || o.display) {
						++repeats[rowLabel(o)];
						centre[0] += floor.SeenAt(o)[0];
						centre[1] += floor.SeenAt(o)[1];
						++placed;
					}
				}
				if (placed > 0) {
					centre[0] /= static_cast<float>(placed);
					centre[1] /= static_cast<float>(placed);
				}
				const auto sideOf = [&](const home::PlacedRef& a_r) -> std::string {
					const float dx = floor.SeenAt(a_r)[0] - centre[0], dy = floor.SeenAt(a_r)[1] - centre[1];  // +y is north
					if (std::abs(dx) < 64.0f && std::abs(dy) < 64.0f) {
						return "middle";
					}
					static constexpr const char* kSides[] = { "east", "north-east", "north", "north-west", "west", "south-west", "south", "south-east" };
					const float turn = std::atan2(dy, dx) / (2.0f * std::numbers::pi_v<float>);  // -0.5..0.5, 0 east
					return kSides[static_cast<int>(std::floor(turn * 8.0f + 0.5f + 8.0f)) % 8];
				};
				std::unordered_map<std::string, int> withHeight, seen;  // the words with the height, and the rows given each so far
				for (const auto& o : _cell->info.refs) {
					if ((o.IsContainer() || o.display) && repeats[rowLabel(o)] > 1) {
						++withHeight[rowLabel(o) + heightOf(o)];
					}
				}
				for (std::size_t i = 0; i < _cell->info.refs.size() && n < 40; ++i) {
					const auto& r = _cell->info.refs[i];
					if (!r.IsContainer() && !r.display) {
						continue;
					}
					std::string label = rowLabel(r);
					if (const int s = std::max(Match(label, query), IContains(_cell->refText[i], query) ? 2 : 0); s > 0) {
						// Rows whose words repeat told apart as the Selection panel does: the height ("Chest · 3.1 m"), and
						// in a home of several areas the area before the form ref. A row its label already names stays plain.
						if (repeats[label] > 1) {
							label += heightOf(r);
							if (withHeight[label] > 1) {
								const auto side = label + " · " + sideOf(r);
								label = ++seen[side] > 1 ? std::format("{} {}", side, seen[side]) : side;
							}
						}
						const std::string detail = area.empty() ? _cell->refText[i] : area + " · " + _cell->refText[i];
						items.push_back({ label, detail, r.display ? "display" : "container", true, s, [this, i] { SelectInView(static_cast<int>(i), true); }, nullptr, 0 });
						++n;
					}
				}
				// Categories: given to every selected container, as the bulk editor's Give all of them.
				LoadCategories();
				const bool selected = std::ranges::any_of(Selection(), [this](int a_i) {
					const auto& r = _cell->info.refs[static_cast<std::size_t>(a_i)];
					return r.IsContainer() && !r.display;
				});
				int k = 0;
				for (const auto& c : _categories) {
					if (k >= 40) {
						break;
					}
					if (const int s = std::max(Match(c.name, query), IContains(c.id, query) ? 1 : 0); s > 0) {
						auto pattern = c.match.Empty() ? c.id + ".*" : c.id;
						items.push_back({ c.name, pattern, "category", selected && CellInHome(*_cell), s, [this, pattern] { GiveCategoryToSelection(pattern); },
							selected ? "This cell is not part of the home: add it from the Doors tab first" : "Select a container first", 3 });
						++k;
					}
				}
			}
			// Better matches first; among equal ones the rows that go somewhere (objects, then homes) before the commands
			// that change something, categories last, so the row Enter takes on "chest" is a chest, never Make the nearest
			// chest the master. The letters-in-order rows only while no row has the query whole.
			if (std::ranges::any_of(items, [](const Item& a_i) { return a_i.score >= 2; })) {
				std::erase_if(items, [](const Item& a_i) { return a_i.score < 2; });
			}
			std::ranges::stable_sort(items, [](const Item& a, const Item& b) { return a.score != b.score ? a.score > b.score : a.order < b.order; });
		}
		_paletteSel = std::clamp(_paletteSel, -1, static_cast<int>(items.size()) - 1);  // -1: no row chosen

		const float  vw = _viewportMax.x - _viewportMin.x;
		const float  width = std::clamp(vw - 40.0f * t.scale, 300.0f * t.scale, 600.0f * t.scale);
		const ImVec2 pos(_viewportMin.x + std::max((vw - width) * 0.5f, 0.0f), _viewportMin.y + 48.0f * t.scale);
		ImGui::SetNextWindowPos(pos);
		ImGui::SetNextWindowSize(ImVec2(width, 0));
		if (_paletteFocus) {
			ImGui::SetNextWindowFocus();
		}
		ImGui::PushStyleColor(ImGuiCol_WindowBg, t.bg2);
		ImGui::PushStyleColor(ImGuiCol_Border, t.accentDim);
		ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 1.0f);
		ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(t.pad, t.pad));
		ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 4.0f * t.scale);
		ImGui::Begin("##palette", nullptr,
			ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoNavInputs);
		ImGui::PopStyleVar(3);
		ImGui::PopStyleColor(2);
		if (_paletteFocus) {
			ImGui::SetKeyboardFocusHere();
		}
		bool run = false;
		// A query picks its first row; an empty one picks none, so a reflexive Enter never saves. Any change of the query
		// (typed over a selection with the same letters too) starts on the first row again.
		ImGui::PushID("palette");
		const bool keys = ImGui::GetActiveID() == ImGui::GetID("##s") && ImGui::GetIO().InputQueueCharacters.Size > 0;  // before the field takes them
		ImGui::PopID();
		const bool typed = w::SearchBox("palette", _palette, "Command, home, container, category") || keys;
		if (typed || _palette != _paletteLastQuery) {
			_paletteSel = Trim(_palette).empty() ? -1 : 0;
		}
		_paletteLastQuery = _palette;
		const bool justOpened = std::exchange(_paletteFocus, false);
		const int  count = static_cast<int>(items.size());
		if (ImGui::IsKeyPressed(ImGuiKey_DownArrow)) {
			_paletteSel = count == 0 ? -1 : (_paletteSel + 1) % count;
		} else if (ImGui::IsKeyPressed(ImGuiKey_UpArrow)) {
			_paletteSel = count == 0 ? -1 : _paletteSel <= 0 ? count - 1 : _paletteSel - 1;
		} else if (ImGui::IsKeyPressed(ImGuiKey_Enter) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter)) {
			run = true;
		}
		w::Spacer(2.0f);
		const float rowH = t.rowH;
		// Whole rows only: each row is rowH plus the spacing under it, the last one without; at most 12, and no more
		// than fit above the status row (150 % text in a short window).
		const float spaceY = ImGui::GetStyle().ItemSpacing.y;
		const ImGuiViewport* vp = ImGui::GetMainViewport();
		const float          room = vp->WorkPos.y + vp->WorkSize.y - t.statusH - ImGui::GetCursorScreenPos().y - 2.0f * t.pad;
		const int   fit = std::clamp(static_cast<int>((room + spaceY) / (rowH + spaceY)), 1, 12);
		const float listH = static_cast<float>(std::min(count, fit)) * (rowH + spaceY) - spaceY;
		int         clicked = -1;
		if (!items.empty()) {
			ImGui::BeginChild("paletteitems", ImVec2(0, listH), ImGuiChildFlags_None, ImGuiWindowFlags_NoNavInputs);
			for (int i = 0; i < static_cast<int>(items.size()); ++i) {
				const auto& it = items[static_cast<std::size_t>(i)];
				ImGui::PushID(i);
				ImGui::BeginDisabled(!it.enabled);
				if (w::Row("item", it.label.c_str(), i == _paletteSel, it.right.c_str())) {
					clicked = i;
				}
				ImGui::EndDisabled();
				if (!it.enabled && it.disabledTip && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
					ImGui::SetTooltip("%s", it.disabledTip);
				}
				// A greyed row says why in its detail, for the keyboard that reaches it with no pointer ("Select a container first").
				const std::string& detailText = !it.enabled && it.disabledTip ? std::string(it.disabledTip) : it.detail;
				if (!detailText.empty()) {
					// The label is measured in its own (body) font, before the small one; the detail stops short of the
					// kind word at the right.
					const ImVec2 mn = ImGui::GetItemRectMin(), mx = ImGui::GetItemRectMax();
					const float  labelW = ImGui::CalcTextSize(it.label.c_str()).x;
					const float  rightW = it.right.empty() ? 0.0f : ImGui::CalcTextSize(it.right.c_str()).x + t.gap;
					ImGui::PushFont(t.smallFont);
					const float x = mn.x + t.pad + labelW + t.gap;
					const float clipX = mx.x - t.pad - rightW;
					if (x < clipX) {
						// Cut with an ellipsis, never mid-letter (150 % text in a narrow window).
						ImGui::PushStyleColor(ImGuiCol_Text, t.muted);
						ImGui::RenderTextEllipsis(ImGui::GetWindowDrawList(), ImVec2(x, mn.y + (rowH - ImGui::GetTextLineHeight()) * 0.5f), ImVec2(clipX, mx.y), clipX,
							detailText.c_str(), nullptr, nullptr);
						ImGui::PopStyleColor();
					}
					ImGui::PopFont();
				}
				if (i == _paletteSel && (ImGui::IsKeyPressed(ImGuiKey_DownArrow) || ImGui::IsKeyPressed(ImGuiKey_UpArrow))) {
					ImGui::SetScrollHereY(0.5f);
				}
				ImGui::PopID();
			}
			ImGui::EndChild();
		} else {
			w::Muted("Nothing matches");
		}
		const bool lostFocus = !justOpened && !ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows);
		ImGui::End();
		if (clicked >= 0) {
			_paletteSel = clicked;
			run = true;
		}
		if (run && _paletteSel >= 0 && _paletteSel < static_cast<int>(items.size()) && items[static_cast<std::size_t>(_paletteSel)].enabled) {
			_paletteOpen = false;
			items[static_cast<std::size_t>(_paletteSel)].run();
		} else if (ImGui::IsKeyPressed(ImGuiKey_Escape) || lostFocus) {
			_paletteOpen = false;
		}
	}
}
