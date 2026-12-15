// The title row and the status row (docs/EDITOR-UX.md §2.1, §2.7, §2.10): the ≡ menu, the emblem (start panel),
// the home switcher (the rail's list in compact form), 3D | Plan, Draft ▾, Save, the Setup popover; and below
// everything the open home, the checks' count, the background work and the one useful shortcut.

#include <algorithm>
#include <format>

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <Windows.h>
#include <shellapi.h>

#include <imgui.h>
#include <imgui_stdlib.h>

#include "Util.h"
#include "home/TemplateFile.h"
#include "ui/App.h"
#include "ui/Common.h"
#include "ui/Themes.h"

namespace dova::editor::ui
{
	using namespace detail;

	namespace
	{
		// A vertical divider between groups of the title row: one crisp 1 px column on a whole pixel, like ToolbarDivider.
		void Divider()
		{
			const auto&  t = w::Th();
			const ImVec2 p = ImGui::GetCursorScreenPos();
			const float  h = ImGui::GetFrameHeight();
			const float  x = std::floor(p.x);
			ImGui::GetWindowDrawList()->AddRectFilled(ImVec2(x, p.y + 4.0f * t.scale), ImVec2(x + 1.0f, p.y + h - 4.0f * t.scale), t.line);
			ImGui::Dummy(ImVec2(1.0f, h));
		}
	}

	void EditorApp::DrawTitleRow()
	{
		const auto& t = w::Th();
		const float W = ImGui::GetContentRegionAvail().x;
		ImGui::PushStyleColor(ImGuiCol_ChildBg, t.bg1);
		ImGui::BeginChild("titlerow", ImVec2(W, t.titleH), ImGuiChildFlags_None, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
		ImGui::PopStyleColor();
		const ImVec2 o = ImGui::GetWindowPos();
		ImGui::GetWindowDrawList()->AddLine(ImVec2(o.x, o.y + t.titleH - 1.0f), ImVec2(o.x + W, o.y + t.titleH - 1.0f), t.line);
		const float y = (t.titleH - ImGui::GetFrameHeight()) * 0.5f;
		ImGui::SetCursorPos(ImVec2(t.pad, y));  // the menu icon's box over the rail's search box, on the 16 px keyline
		const float leftStart = ImGui::GetCursorScreenPos().x;

		// ≡
		if (w::BeginPopover("menu", nullptr, w::Icon::Menu, 0, "Menu")) {
			DrawMainMenu();
			w::EndPopover();
		}
		// Emblem and name: the start panel.
		ImGui::SameLine(0.0f, t.gap);
		{
			// Narrow windows (under ~1400 px) keep the emblem only.
			const bool   named = W >= 1400.0f * t.scale;
			const ImVec2 p = ImGui::GetCursorScreenPos();
			const float  es = 20.0f * t.scale;
			const float  px = w::kBodyPx * t.scale;  // the wordmark in the title row: Cinzel at the body size
			const ImVec2 ts = named ? ImVec2(w::Wordmark(nullptr, ImVec2(0, 0), px, 0, "Dova Stash Editor"), px) : ImVec2(0, 0);
			const float  h = ImGui::GetFrameHeight();
			if (ImGui::InvisibleButton("emblem", ImVec2(es + (named ? t.pad + ts.x : 0.0f), h))) {
				_showStart = _cell ? !_showStart : true;
			}
			const bool hov = ImGui::IsItemHovered();
			w::Tip(named ? "Start" : "Dova Stash Editor: start");
			ImDrawList* dl = ImGui::GetWindowDrawList();
			w::DrawIcon(dl, w::Icon::Emblem, ImVec2(p.x, p.y + (h - es) * 0.5f), es, hov ? t.text : t.accent);
			if (named) {
				w::Wordmark(dl, ImVec2(p.x + es + t.pad, std::floor(p.y + (h - ts.y) * 0.5f)), px, hov ? t.text : t.accent, "Dova Stash Editor");
			}
		}
		ImGui::SameLine(0.0f, 12.0f * t.scale);  // the wordmark's last letter ends 12 px before the rule
		Divider();
		ImGui::SameLine(0.0f, 3.0f * t.scale);  // with the switcher's 8 px padding and its icon's 1 px side bearing, the icon's ink starts 12 px past the rule

		// Back (the cell opened before), the home switcher, the unsaved dot and the template's status.
		// Once used in this home, Back keeps its place (greyed with nothing to go back to): the switcher never slides under
		// the pointer and a second click lands on Back, not on the switcher.
		if (!_history.empty() || _backSlot) {
			ImGui::BeginDisabled(Busy() || _history.empty());
			// Named by where it goes, as the Doors table names a cell.
			std::string backTip = "Nothing to go back to";
			if (!_history.empty()) {
				const auto& back = _history.back();
				backTip = back.lo ? "Back to " + home::PlaceName(*back.lo, back.cell) : std::string("Back");
			}
			if (w::IconButton("back", w::Icon::ChevronLeft, backTip.c_str()) && !_history.empty()) {
				GoBack();
			}
			ImGui::EndDisabled();
			ImGui::SameLine(0.0f, 2.0f * t.scale);
		}
		std::string homeName = "Open a home";
		std::string areaId;  // the open area's EditorID, for the switcher's tooltip
		if (_cell) {
			homeName = _cellDraft >= 0 && _homes ? _homes->homes[static_cast<std::size_t>(_cellDraft)].name
			           : !_cell->layout.name.empty() ? _cell->layout.name
			           : !_cell->info.name.empty()   ? _cell->info.name
			                                         : _cell->info.editorId;
			const bool other = !CellInHome(*_cell);
			if (other || (_cell->layout.cell && _cell->lo->ToFormRef(_cell->info.key) != *_cell->layout.cell)) {
				// Another cell of the home by the name the Doors tab gives it: the area's own label ("Grounds"), else its
				// place name ("Skyrim (-3, -18)"), without the home's name again ("Lakeview Manor, Cellar" -> "Cellar").
				// The EditorID only in the tooltip.
				const auto  openRef = _cell->lo->ToFormRef(_cell->info.key);
				const auto  area = std::ranges::find_if(_cell->layout.cells, [&](const core::HomeCell& c) { return c.cell == openRef; });
				std::string cellName = area != _cell->layout.cells.end() && !area->label.empty() ? area->label : home::PlaceName(*_cell->lo, _cell->info.key);
				areaId = _cell->info.editorId;
				if (cellName.size() > homeName.size() && core::IEquals(cellName.substr(0, homeName.size()), homeName)) {
					const auto rest = cellName.find_first_not_of(" ,-:", homeName.size());
					if (rest != std::string::npos) {
						cellName.erase(0, rest);
					}
				}
				homeName += " · " + cellName;
			}
		}
		// A long name ends in "..." so the row never runs into 3D | Plan and the right group.
		const std::string fullName = homeName;
		const float       maxNameW = std::clamp(W * 0.22f, 120.0f * t.scale, 360.0f * t.scale);
		if (ImGui::CalcTextSize(homeName.c_str()).x > maxNameW) {
			while (homeName.size() > 4 && ImGui::CalcTextSize((homeName + "...").c_str()).x > maxNameW) {
				homeName.pop_back();
				while (!homeName.empty() && (static_cast<unsigned char>(homeName.back()) & 0xC0) == 0x80) {
					homeName.pop_back();  // a whole UTF-8 character
				}
			}
			homeName += "...";
		}
		const std::string switcherTip = (fullName != homeName ? fullName : std::string("Homes  (type to filter)")) + (areaId.empty() ? "" : "\n" + areaId);
		if (w::BeginPopover("switcher", (homeName + "###switcher").c_str(), w::Icon::Home, 0, switcherTip.c_str())) {
			if (ImGui::IsWindowAppearing()) {
				_switcherSearch.clear();
				_switcherReveal = 3;  // the open home's row centred, over the frames the list's scroll limit takes to settle
			}
			// The search box above the list, not in it: centring the open home scrolls only the rows, the box stays in sight.
			if (ImGui::IsWindowAppearing()) {
				ImGui::SetKeyboardFocusHere();
			}
			w::SearchBox("switchsearch", _switcherSearch, "Home, mod, plugin, Nexus id", std::round(380.0f * t.scale));
			w::Spacer(2.0f * t.scale);
			const float listH = std::round(440.0f * t.scale - t.inputH - 2.0f * t.scale - 2.0f * ImGui::GetStyle().ItemSpacing.y);
			ImGui::BeginChild("switchlist", ImVec2(std::round(380.0f * t.scale), listH), ImGuiChildFlags_None, ImGuiWindowFlags_None);
			DrawHomeList(true, _switcherSearch);
			const bool scrolled = ImGui::GetScrollY() > 0.0f;
			ImGui::EndChild();
			if (scrolled) {
				// As the rail's list: a row the scroll cuts at the top ends on a hairline under the box.
				const ImVec2 lmin = ImGui::GetItemRectMin(), lmax = ImGui::GetItemRectMax();
				const float  top = std::floor(lmin.y) - 1.0f;
				ImGui::GetWindowDrawList()->AddLine(ImVec2(lmin.x, top), ImVec2(lmax.x, top), t.line);
			}
			_switcherReveal = std::max(_switcherReveal - 1, 0);
			w::EndPopover();
		}
		if (_cell) {
			// The template's status in one word, the rail's vocabulary: yours, shipped, auto-draft, draft or no template.
			std::string chip = "no template";
			w::Kind     kind = w::Kind::Neutral;
			const auto  all = TemplatesFor(*_cell);
			const bool  user = std::ranges::any_of(all, [](const home::KnownTemplate* tp) { return tp->user && !tp->layout.autoDraft; });
			const bool  shipped = std::ranges::any_of(all, [](const home::KnownTemplate* tp) { return !tp->user && !tp->layout.autoDraft; });
			const bool  autoDraft = std::ranges::any_of(all, [](const home::KnownTemplate* tp) { return tp->layout.autoDraft; });
			const auto  existing = user && shipped ? std::string("yours + shipped") : user ? std::string("yours") : shipped ? std::string("shipped") : std::string{};
			if (_cell->layout.autoDraft && !_cell->dirty && (!_cell->filePath.empty() || existing.empty())) {
				chip = "auto-draft";  // the open file, or the home's only template, is Draft all homes' (DESIGN §6.8)
				kind = w::Kind::Warn;
			} else if (!_cell->filePath.empty()) {
				// A shipped template saved as a copy: the copy is the open one from then on (the Template panel marks it).
				const auto& openFile = _cell->savedPath.empty() ? _cell->filePath : _cell->savedPath;
				const bool  mine = IContains(openFile, home::kTemplatesMod) || IContains(openFile, "Templates\\User") || IContains(openFile, "Templates/User") ||
				                   (!_state.saveTarget.empty() && IContains(openFile, "\\mods\\" + _state.saveTarget + "\\"));
				chip = mine ? "yours" : "shipped";
				kind = mine ? w::Kind::Ok : w::Kind::Neutral;
			} else if (!_cell->savedPath.empty()) {
				chip = "yours";  // saved, then changed: still yours, with the unsaved dot (as the rail's row)
				kind = w::Kind::Ok;
			} else if (_cell->dirty) {
				chip = "draft";
				kind = w::Kind::Warn;
			} else if (!existing.empty() || autoDraft || (_cellDraft >= 0 && HomeHasDraft(_cellDraft)) || _cell->layout.master ||
			           !_cell->layout.containers.empty() || !_cell->layout.displays.empty()) {
				// The editor's draft is open, not the home's template (the Template panel opens it). Decided by the open
				// layout too, so a rescan that rebuilds the home list leaves the word alone.
				chip = "draft";
				kind = w::Kind::Warn;
			}
			// The open template names a loaded plugin under "conflicts": the game does not offer it (DESIGN §6.2).
			const auto conflict = chip == "draft" || chip == "no template" ? std::string{} : LoadedConflict(_cell->layout);
			if (!conflict.empty()) {
				chip = "rebuilt";
				kind = w::Kind::Warn;
			}
			// One mark for one state: the unsaved dot only beside a word that does not say it already ("draft" does).
			if (_cell->dirty && chip != "draft") {
				ImGui::SameLine(0.0f, t.gap);  // StatusDot centres itself on the row's text (SameLine keeps the frame's text offset)
				w::StatusDot(w::Kind::Warn, "Unsaved changes");
			}
			ImGui::SameLine(0.0f, t.pad);
			ImGui::SetCursorPosY(y);
			// The template's state as the rail shows it: a dot in its colour and a muted word (no pill, EDITOR-UX.md
			// §3.5); a click opens the Template panel.
			if (w::Status(chip.c_str(), kind, ImGui::GetFrameHeight()) && _cell) {
				_panel = Panel::Template;
				_panels.ShowInspector(_state.ui, true);
			}
			if (ImGui::IsItemHovered()) {
				ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
			}
			// The tooltip adds what the word does not say: whose, and which file.
			const auto& file = !_cell->savedPath.empty() ? _cell->savedPath : _cell->filePath;
			auto        tip = chip == "draft"         ? (_cell->dirty                 ? std::string("Changed, not saved yet")
			                                             : existing.empty() && !autoDraft ? std::string("The editor's draft, not saved yet")
			                                                                              : "The editor's draft, not saved. This home has " + (existing.empty() ? std::string("an auto-draft") : existing))
			                  : chip == "rebuilt"     ? "Not offered: a mod that rebuilds this home is loaded.\n" + conflict
			                  : chip == "auto-draft"  ? std::string("Saved by Draft all homes, not by a person: Save makes it yours")
			                  : chip == "no template" ? std::string("This home has no template yet: Draft suggests one")
			                  : chip == "shipped"     ? (existing.empty() || !_cell->filePath.empty() ? std::string("Shipped with Dova Stash or a mod") : "This home has " + existing)
			                                          : std::string("Made by you");
			if (!file.empty() && chip != "draft") {
				tip += "\n" + file;
			}
			w::Tip(tip.c_str());
			// More than one template: how many, in words, and the list one click away (click one to open it).
			if (all.size() > 1) {
				ImGui::SameLine(0.0f, t.gap);
				ImGui::SetCursorPosY(y);
				const auto label = _panels.compact ? std::format("{}###templates", all.size()) : std::format("{} templates###templates", all.size());
				if (w::BeginPopover("templates", label.c_str(), w::Icon::ChevronDown, 0, "This home's templates: in game the first is offered")) {
					ImGui::BeginChild("templatelist", ImVec2(460.0f * t.scale, 0.0f), ImGuiChildFlags_AutoResizeY, ImGuiWindowFlags_None);
					DrawTemplateList(*_cell);
					ImGui::EndChild();
					if (ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows) && ImGui::IsMouseReleased(ImGuiMouseButton_Left)) {
						ImGui::CloseCurrentPopup();  // a template picked (it opens in the background)
					}
					w::EndPopover();
				}
			}
		}
		ImGui::SameLine();
		_titleLeftW = ImGui::GetCursorScreenPos().x - leftStart;

		// Right: Draft ▾, Save, ⚙ (placed with last frame's width).
		const float rightX = W - _titleRightW - t.pad;  // the gear's right edge over the inspector's content edge
		// Centre: 3D | Plan, unless it would touch either side.
		{
			static constexpr const char* views[] = { "3D", "Plan" };
			static constexpr const char* tips[] = { "3D view  1", "Floor plan  2" };
			const float segW = ImGui::CalcTextSize("3D").x + ImGui::CalcTextSize("Plan").x + 48.0f * t.scale;  // Segmented: 12 px each side
			float       x = (W - segW) * 0.5f;
			x = std::max(x, _titleLeftW + t.pad * 1.5f);
			if (_cell && x + segW < rightX - t.pad) {  // no home open: nothing to view
				ImGui::SetCursorPos(ImVec2(x, y));
				w::Segmented("view", _state.ui.view, views, tips);
			}
		}
		ImGui::SetCursorPos(ImVec2(std::max(rightX, _titleLeftW + t.pad), y));
		const float rightStart = ImGui::GetCursorScreenPos().x;
		if (w::BeginPopover("draftmenu", _panels.compact ? nullptr : "Draft", w::Icon::Draft, 0, "Draft suggestions for the containers", "Ctrl+D all homes")) {
			DrawDraftMenu();
			w::EndPopover();
		}
		if (_cell) {  // no home open: nothing to save
			ImGui::SameLine(0.0f, t.gap);
			DrawSaveButton();
		}
		ImGui::SameLine(0.0f, t.gap);
		const bool setupOpen = w::BeginPopover("setup", nullptr, w::Icon::Settings, 0, "Setup");
		if (setupOpen) {
			if (!_setupWasOpen) {
				_setupPathAtOpen = _mo2Path;
			}
			DrawSetupPopover();
			w::EndPopover();
		} else if (_setupWasOpen && _setupPathAtOpen != _mo2Path) {
			// Closing applies (EDITOR-UX.md §2.7): another instance folder.
			ApplySetup(_mo2Path[0] ? std::optional(PathFromUtf8(_mo2Path)) : std::nullopt, std::nullopt);
		}
		_setupWasOpen = setupOpen;
		ImGui::SameLine(0.0f, 0.0f);
		_titleRightW = ImGui::GetCursorScreenPos().x - rightStart;
		ImGui::EndChild();
	}

	bool EditorApp::SaveMakesCopy()
	{
		if (!_cell || ErrorCount(*_cell) > 0 || _cell->dirty || (_cell->filePath.empty() && _cell->savedPath.empty())) {
			return false;
		}
		const auto      target = TemplatePath(*_cell);
		std::error_code ec;
		return !(!_cell->filePath.empty() && std::filesystem::equivalent(target, PathFromUtf8(_cell->filePath), ec)) &&
		       !(!_cell->savedPath.empty() && std::filesystem::equivalent(target, PathFromUtf8(_cell->savedPath), ec));
	}

	void EditorApp::DrawSaveButton()
	{
		const int errors = _cell ? ErrorCount(*_cell) : 0;
		// The filled button only when there is something to save: a change, or a draft not saved yet. An unchanged
		// template is a plain button: "Save a copy" when it is not already the file Save writes (a shipped one,
		// SaveMakesCopy; the palette's entry says the same).
		const bool unsavedWork = _cell && (_cell->dirty || (_cell->filePath.empty() && _cell->savedPath.empty()));
		if (!_cell || errors > 0 || unsavedWork) {
			if (w::PrimaryButton("Save", _cell != nullptr && errors == 0, !_cell ? "Open a home first" : "The checks find errors: see Checks")) {
				RequestSave();
			}
			if (_cell && errors == 0) {
				const bool noName = _cell->layout.author.empty() && _templateAuthor.empty();
				w::Tip(std::format("Save the template  Ctrl+S\n{}{}", PathToUtf8(TemplatePath(*_cell)), noName ? "\nSave asks for your name" : "").c_str());
			}
		} else {
			const auto      target = TemplatePath(*_cell);
			std::error_code ec;
			const bool      same = (!_cell->filePath.empty() && std::filesystem::equivalent(target, PathFromUtf8(_cell->filePath), ec)) ||
			                  (!_cell->savedPath.empty() && std::filesystem::equivalent(target, PathFromUtf8(_cell->savedPath), ec));
			const auto tip = same ? std::format("Save the template\n{}", PathToUtf8(target)) : std::format("Saves a copy into your templates folder\n{}", PathToUtf8(target));
			const char* label = same ? "Save###save" : "Save a copy###save";
			if (w::Button(label, tip.c_str(), "Ctrl+S")) {
				RequestSave();
			}
		}
	}

	void EditorApp::DrawMainMenu()
	{
		const bool busy = Busy();
		if (w::MenuRow("Open a template...", "Ctrl+O", _ws && !busy)) {
			OpenTemplateFile();
		}
		if (w::MenuRow("Save as...", nullptr, _cell != nullptr && !busy)) {
			SaveTemplateAs(*_cell);
		}
		w::Tip("A copy anywhere; the template stays where it is saved");
		if (w::MenuRow("Copy JSON", nullptr, _cell != nullptr)) {
			ImGui::SetClipboardText(_cell->json.c_str());
			SetStatus("The template's JSON is on the clipboard");
		}
		ImGui::Separator();
		if (w::MenuRow("Rescan load order", "F5", _ws != nullptr)) {
			Rescan();
		}
		ImGui::Separator();
		if (w::MenuRow("Undo", "Ctrl+Z", !_undo.empty())) {
			Undo();
		}
		if (w::MenuRow("Redo", "Ctrl+Y", !_redo.empty())) {
			Redo();
		}
		ImGui::Separator();
		if (w::MenuRow("Commands...", "Ctrl+K")) {
			_paletteOpen = true;
			_paletteFocus = true;
			_palette.clear();
			_paletteSel = 0;
		}
		if (w::MenuRow("Shortcuts...")) {
			_showShortcuts = true;
		}
		if (w::MenuRow("About")) {
			_showAbout = true;
		}
	}

	void EditorApp::DrawDraftMenu()
	{
		// Accept all, Reject the weak ones and Draft again live in the Draft panel, next to the suggestions they change.
		if (w::MenuRow("Draft this home", nullptr, _cell != nullptr)) {
			DraftThisHome();
		}
		if (w::MenuRow("Draft all homes", "Ctrl+D", _ws != nullptr)) {
			StartBulkDraft();
		}
		const int saveable = SaveableDrafts();
		if (w::MenuRow(saveable > 0 ? std::format("Save {} draft{}...", saveable, saveable == 1 ? "" : "s").c_str() : "Save drafts...", nullptr, saveable > 0)) {
			_confirmSaveAll = true;
		}
	}

	void EditorApp::SetTextScale(float a_setting)
	{
		_state.ui.textScale = a_setting;
		if (_state.uiOnDisk) {
			_state.uiOnDisk->textScale = a_setting;  // a one-run layout (--tab) still remembers the size
		}
		_state.Save();
		w::RequestTextScale(a_setting);
	}

	void EditorApp::StepTextScale(int a_dir)
	{
		// To the next 10 % mark, 100 to 250 % (135 goes to 140 or 130). Always a size of its own, not Auto, even at a bound.
		const float current = w::Th().textScale;
		const float mark = a_dir > 0 ? std::ceil((current + 0.001f) * 10.0f) : std::floor((current - 0.001f) * 10.0f);
		SetTextScale(std::clamp(mark / 10.0f, 1.0f, 2.5f));
	}

	void EditorApp::PickTheme(const std::string& a_name)
	{
		// Stored by name; Dova Stash (the default) as empty so a renamed default never strands anyone.
		const std::string stored = a_name == w::BuiltInThemes().front().name ? std::string{} : a_name;
		_state.ui.theme = stored;
		if (_state.uiOnDisk) {
			_state.uiOnDisk->theme = stored;  // a one-run layout (--tab) still remembers the theme
		}
		_state.Save();
		w::RequestTheme(a_name);
	}

	void EditorApp::ExportTheme()
	{
		// A shipped theme is written under a name of its own ("My Carbon"), so the file shows under Yours next to it.
		// An existing file is never overwritten (it may hold the player's edits): the folder opens on it instead.
		w::ThemeColours out = w::CurrentTheme();
		if (!out.user) {
			out.name = "My " + out.name;
		}
		std::string file = out.name;
		for (char& c : file) {
			if (std::string_view("<>:\"/\\|?*").find(c) != std::string_view::npos || static_cast<unsigned char>(c) < 32) {
				c = '_';
			}
		}
		const auto path = out.user && !out.file.empty() ? out.file : w::UserThemesDir() / PathFromUtf8(file + ".json");
		std::error_code ec;
		if (!std::filesystem::exists(path, ec) && !w::SaveThemeFile(out, path)) {
			return;
		}
		w::RescanThemes();
		const auto args = L"/select,\"" + path.wstring() + L"\"";
		::ShellExecuteW(nullptr, L"open", L"explorer.exe", args.c_str(), nullptr, SW_SHOWNORMAL);
	}

	void EditorApp::DrawSetupPopover()
	{
		const auto& t = w::Th();
		ImGui::PushItemWidth(360.0f * t.scale);
		w::FieldLabel("MO2 instance or Data folder");
		ImGui::InputTextWithHint("##mo2", "MO2 instance or Skyrim Data folder", _mo2Path, sizeof(_mo2Path));
		w::Tip("The folder that holds ModOrganizer.ini, or a game's Data folder without MO2. Browse... picks one");
		ImGui::SameLine();  // framed controls: parted by the item spacing
		// Browse... and Export... are stacked in one column beside their fields: one width, one right edge.
		const float sideW = std::ceil(std::max(w::TextWidth("Browse..."), w::TextWidth("Export...")) + 24.0f * t.scale);  // a framed Button's 12 px sides
		if (w::Button("Browse...", nullptr, nullptr, w::Kind::Neutral, sideW)) {
			if (auto p = PickFolder()) {
				std::snprintf(_mo2Path, sizeof(_mo2Path), "%s", p->c_str());
			}
		}
		w::Tip("Pick the MO2 instance folder");
		if (_ws && _ws->Instance() && !_ws->Instance()->profiles.empty()) {
			w::FieldLabel("Profile");
			if (w::BeginCombo("##profile", _ws->Profile().c_str())) {
				for (const auto& p : _ws->Instance()->profiles) {
					if (ImGui::Selectable(p.c_str(), p == _ws->Profile()) && p != _ws->Profile()) {
						ApplySetup(_ws->Instance()->root, p);
						break;
					}
				}
				w::EndCombo();
			}
			w::Tip("The MO2 profile whose mods and load order the editor reads; a change reads them again");
		}
		w::FieldLabel("Author");
		if (ImGui::InputTextWithHint("##author", "Your name (the template folder)", &_templateAuthor)) {
			_state.author = _templateAuthor;
			_state.Save();
			if (_cell) {
				_cell->layout.author = _templateAuthor;
				_cell->dirty = true;
				Revalidate(*_cell);
			}
		}
		w::Tip("Written into every template you save, and the name of its folder under Templates");
		w::FieldLabel("Save templates to");
		{
			const auto targets = SaveTargets();
			auto       name = [](const std::string& a_t) { return a_t.empty() ? std::string(home::kTemplatesMod) + " (its own mod)" : a_t; };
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
			w::Tip(PathToUtf8(SaveBase()).c_str());
		}
		w::FieldLabel("Theme");
		{
			// Grouped like xEdit's UI Theme menu; the player's files are read again each time the list opens.
			const std::string current = w::CurrentTheme().name;
			if (w::BeginCombo("##theme", current.c_str(), ImGuiComboFlags_HeightLargest)) {
				if (ImGui::IsWindowAppearing()) {
					w::RescanThemes();
				}
				const auto& all = w::AllThemes();
				std::string picked;
				auto group = [&](const char* a_head, auto a_pred) {
					std::size_t members = 0;
					for (std::size_t i = 0; i < all.size(); ++i) {
						members += a_pred(i, all[i]) ? 1 : 0;
					}
					bool headed = members < 2;  // one theme: its own row says it, no head repeating its name
					for (std::size_t i = 0; i < all.size(); ++i) {
						if (!a_pred(i, all[i])) {
							continue;
						}
						if (!headed) {
							w::SectionHead(a_head);
							headed = true;
						}
						if (ImGui::Selectable(all[i].name.c_str(), all[i].name == current)) {
							picked = all[i].name;
						}
						if (all[i].user) {
							w::Tip(PathToUtf8(all[i].file).c_str());
						}
					}
				};
				group("Dova Stash", [](std::size_t a_i, const w::ThemeColours&) { return a_i == 0; });
				ImGui::Separator();
				group("Dark", [](std::size_t a_i, const w::ThemeColours& a_t) { return a_i > 0 && !a_t.user && a_t.dark; });
				group("Light", [](std::size_t a_i, const w::ThemeColours& a_t) { return a_i > 0 && !a_t.user && !a_t.dark; });
				group("Yours", [](std::size_t, const w::ThemeColours& a_t) { return a_t.user; });
				w::EndCombo();
				if (!picked.empty()) {
					PickTheme(picked);  // picking the one in effect again reloads its file
				}
			}
			w::Tip("The editor's colours; the 3D view stays dark in every theme");
			ImGui::SameLine();  // beside its field, the shape of the path row's Browse...
			if (w::Button("Export...", nullptr, nullptr, w::Kind::Neutral, sideW)) {
				ExportTheme();
			}
			w::Tip("Writes this theme to a file in the Themes folder and shows it. Edit its hex colours, then pick it under Yours");
		}
		w::Spacer(4.0f * t.scale);  // a field label's 8 px above: the slider's head row is its label
		{
			// The slider shows the size in effect, except while it is held: a drag (or a click on the track) applies
			// when the button is let go, the wheel at once (each change rebuilds the fonts). Not resynced on the frame
			// the button comes up, or the release would apply the old size again.
			if (!_uiSizeHeld) {
				_uiSizeDrag = w::Th().textScale * 100.0f;
			}
			// Auto only when the size in effect is Auto's (a run's --text-size, or a step, is a size of its own).
			const bool  isAuto = _state.ui.textScale <= 0.0f && std::abs(w::Th().textScale - w::AutoTextScale()) < 0.001f;
			const bool  moved = w::Slider("UI size", _uiSizeDrag, 100.0f, 250.0f, isAuto ? "Auto · %.0f%%" : "%.0f%%", false, "Everything in the window, on top of Windows' scaling. Ctrl+= and Ctrl+- step it; Ctrl+0 is back to Auto");
			_uiSizeHeld = ImGui::IsItemActive();
			if (ImGui::IsItemDeactivatedAfterEdit() || (moved && !_uiSizeHeld)) {
				SetTextScale(std::round(_uiSizeDrag / 5.0f) * 0.05f);
			}
			if (!isAuto) {
				ImGui::SameLine(0.0f, t.gap);
				if (w::LinkButton("Auto")) {
					SetTextScale(0.0f);
				}
				w::Tip(std::format("{:.0f}% for this monitor", w::AutoTextScale() * 100.0f).c_str());
			}
		}
		ImGui::PopItemWidth();
		w::Spacer();
		if (w::Button("Rescan", w::Icon::Refresh, w::Kind::Neutral)) {  // framed, on the fields' keyline
			Rescan();
		}
		w::TipShortcut(RescanTip().c_str(), "F5");  // the rail's words and look: the key as a cap
		if (_ws) {
			int enabled = 0, total = 0;
			for (const auto& m : _ws->Mods()) {
				if (!m.separator && !m.unmanaged) {
					++total;
					enabled += m.enabled ? 1 : 0;
				}
			}
			ImGui::SameLine(0.0f, t.pad);
			w::Muted(_ws->Instance() ? std::format("{} of {} mods enabled", enabled, total).c_str() : "Data folder only");
			w::Tip(_ws->Describe().c_str());
		} else if (_wsError.starts_with(Workspace::kNoInstance)) {
			ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + 440.0f * t.scale);
			w::MutedWrapped(kPickSetup);
			ImGui::PopTextWrapPos();
		} else if (!_wsError.empty()) {
			ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + 440.0f * t.scale);
			w::ColouredWrapped(w::Kind::Error, _wsError.c_str());
			ImGui::PopTextWrapPos();
		}
	}

	void EditorApp::ApplySetup(std::optional<std::filesystem::path> a_mo2, std::optional<std::string> a_profile)
	{
		if (AnyUnsaved()) {
			_pendingSetup = std::pair{ std::move(a_mo2), std::move(a_profile) };
			return;
		}
		// A job of the old setup: waited for, its result dropped with the workspace (it may hold the old load order).
		_queue.clear();
		if (_job.valid()) {
			_job.wait();
			(void)_job.get();
			_jobLabel.clear();
		}
		SetSetupFolder(std::move(a_mo2));
		_options.profile = std::move(a_profile);
		OpenWorkspace();
		if (_ws) {
			ScanHomes();
		}
	}

	void EditorApp::SetSetupFolder(std::optional<std::filesystem::path> a_folder)
	{
		namespace fs = std::filesystem;
		_options.mo2.reset();
		_options.data.reset();
		_dataPicked = false;
		if (!a_folder) {
			return;  // found from MO2
		}
		std::error_code ec;
		if (fs::exists(*a_folder / L"ModOrganizer.ini", ec)) {
			_options.mo2 = std::move(a_folder);
		} else if (fs::exists(*a_folder / L"Skyrim.esm", ec)) {
			_options.data = std::move(a_folder);
			_dataPicked = true;
		} else if (fs::exists(*a_folder / L"Data" / L"Skyrim.esm", ec)) {
			_options.data = *a_folder / L"Data";
			_dataPicked = true;
		} else {
			_options.mo2 = std::move(a_folder);
		}
	}

	void EditorApp::DrawSetupConfirm()
	{
		if (_pendingSetup && !ImGui::IsPopupOpen("Change the setup?")) {
			ImGui::OpenPopup("Change the setup?");
		}
		if (ImGui::BeginPopupModal("Change the setup?", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
			ImGui::TextUnformatted("The template or reviewed drafts have unsaved changes");
			w::Muted("Open the other setup and drop them?");
			w::Spacer();
			// One look for the asks that lose work (w::ConfirmAsk): the verb first, in the error colour.
			const int answer = w::ConfirmAsk("Drop the changes", "Keep editing");
			if (answer == 1) {
				auto setup = *std::exchange(_pendingSetup, std::nullopt);
				if (_cell) {
					_cell->dirty = false;
				}
				if (_homes) {
					for (auto& e : _homes->entries) {
						e.reviewed = false;
					}
				}
				ImGui::CloseCurrentPopup();
				ApplySetup(std::move(setup.first), std::move(setup.second));
			}
			if (answer == 2) {
				_pendingSetup.reset();
				std::snprintf(_mo2Path, sizeof(_mo2Path), "%s", _setupPathAtOpen.c_str());
				ImGui::CloseCurrentPopup();
			}
			ImGui::EndPopup();
		}
	}

	void EditorApp::DrawHelpPopups()
	{
		if (_showShortcuts) {
			ImGui::OpenPopup("Shortcuts");
			_showShortcuts = false;
		}
		// Fits the window (150 % text in a short one): the keys scroll, Close stays in sight.
		const ImGuiViewport* vp = ImGui::GetMainViewport();
		const float          maxH = vp->WorkSize.y * 0.8f;
		ImGui::SetNextWindowSizeConstraints(ImVec2(0.0f, 0.0f), ImVec2(FLT_MAX, maxH));
		ImGui::SetNextWindowPos(vp->GetCenter(), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
		if (ImGui::BeginPopupModal("Shortcuts", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
			// Each key a key cap; " / " parts alternatives (one cap each).
			static constexpr const char* keys[][2] = { { "Ctrl+K", "commands" }, { "Ctrl+F", "find a home" }, { "Up / Down / Enter", "walk the homes rail, open the home" },
				{ "Ctrl+1 / Ctrl+2 / Ctrl+3", "rail / drawer / inspector" }, { "1 / 2", "3D / plan" }, { "P", "3D: pick anything · plan: left drag pans" },
				{ "C / V", "colours by category / by fill" }, { "F / Home", "frame selection / overview" }, { "L", "layers" },
				{ "Ctrl+S / Ctrl+O / Ctrl+D", "save / open template / draft all" }, { "Ctrl+Z / Ctrl+Y", "undo / redo" }, { "Ctrl+click / Drag", "add to selection / box select" },
				{ "Esc", "close, then clear the selection" }, { "F5", "rescan" }, { "Delete", "remove the selection from the template" },
				{ "Ctrl+= / Ctrl+- / Ctrl+0", "UI size larger / smaller / auto" }, { "Right mouse + WASD / QE", "fly (3D)" }, { "Alt+drag", "orbit (3D)" },
				{ "Middle drag", "pan (3D and plan)" }, { "Right drag", "pan (plan)" } };
			const auto& t = w::Th();
			const auto& st = ImGui::GetStyle();
			// A row is a key cap's height or a text line's, whichever is taller, with the table's cell padding.
			const float rowH = std::max(t.chipH, ImGui::GetTextLineHeight()) + 2.0f * st.CellPadding.y;
			const float tableH = static_cast<float>(std::size(keys)) * rowH;
			const float room = maxH - 2.0f * ImGui::GetFrameHeight() - 2.0f * st.WindowPadding.y - 3.0f * st.ItemSpacing.y - 8.0f * t.scale;
			ImGui::BeginChild("keylist", ImVec2(0.0f, std::max(std::min(tableH, room), 3.0f * t.rowH)), ImGuiChildFlags_AutoResizeX);
			if (ImGui::BeginTable("keys", 2, ImGuiTableFlags_SizingFixedFit)) {
				for (const auto& k : keys) {
					ImGui::TableNextRow();
					ImGui::TableNextColumn();
					std::string_view rest = k[0];
					for (bool first = true; !rest.empty(); first = false) {
						const auto        cut = rest.find(" / ");
						const std::string key(rest.substr(0, cut));
						rest = cut == std::string_view::npos ? std::string_view{} : rest.substr(cut + 3);
						if (!first) {
							ImGui::SameLine(0.0f, t.gap);
							w::Muted("/");
							ImGui::SameLine(0.0f, t.gap);
						}
						w::KeyCapInline(key.c_str());
					}
					ImGui::TableNextColumn();
					// On the caps' middle: the table carries the row's text baseline (KeyCapInline's) into this cell.
					ImGui::TextUnformatted(k[1]);
					if (tableH > room) {
						// The list scrolls: room for the scrollbar after the longest line, so it never runs under it.
						ImGui::SameLine(0.0f, 0.0f);
						ImGui::Dummy(ImVec2(st.ScrollbarSize + t.gap, 0.0f));
					}
				}
				ImGui::EndTable();
			}
			ImGui::EndChild();
			w::Spacer();
			if (w::Button("Close", nullptr, "Esc") || ImGui::IsKeyPressed(ImGuiKey_Escape)) {
				ImGui::CloseCurrentPopup();
			}
			ImGui::EndPopup();
		}
		if (_showAbout) {
			ImGui::OpenPopup("About");
			_showAbout = false;
		}
		if (ImGui::BeginPopupModal("About", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
			w::Title("Dova Stash Editor");
			w::Muted("Home templates for Dova Stash, made outside the game");
			if (!_categorySource.empty()) {
				w::Small(std::format("{} categories from {}", _categories.size(), _categorySource).c_str());
			}
			if (!_draftRulesSource.empty()) {
				w::Small(("Draft rules: " + _draftRulesSource).c_str());
			}
			w::Spacer();
			if (ImGui::Button("Close") || ImGui::IsKeyPressed(ImGuiKey_Escape)) {
				ImGui::CloseCurrentPopup();
			}
			ImGui::EndPopup();
		}
	}

	void EditorApp::DrawStatusRow()
	{
		const auto& t = w::Th();
		const float W = ImGui::GetContentRegionAvail().x;
		ImGui::PushStyleColor(ImGuiCol_ChildBg, t.bg1);
		ImGui::BeginChild("statusrow", ImVec2(W, t.statusH), ImGuiChildFlags_None, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
		ImGui::PopStyleColor();
		const ImVec2 o = ImGui::GetWindowPos();
		ImGui::GetWindowDrawList()->AddLine(o, ImVec2(o.x + W, o.y), t.line);
		ImGui::PushFont(t.smallFont);
		const float y = (t.statusH - ImGui::GetTextLineHeight()) * 0.5f;
		ImGui::SetCursorPos(ImVec2(2.0f * t.pad, y));  // on the rail's 16 px keyline

		// Left: home · cell, the unsaved dot.
		if (_cell) {
			const std::string home = _cellDraft >= 0 && _homes ? _homes->homes[static_cast<std::size_t>(_cellDraft)].name : _cell->layout.name;
			// The cell by the name the rail and the Template panel give it (its area label, else its in-game name); the
			// EditorID is in the tooltip. A one-cell home whose cell is named as the home shows the name once.
			std::string cellLabel = _cell->info.name;
			const auto  openRef = _cell->lo->ToFormRef(_cell->info.key);
			for (const auto& c : _cell->layout.cells) {
				if (c.cell == openRef && !c.label.empty()) {
					cellLabel = c.label;
				}
			}
			if (cellLabel.empty()) {
				cellLabel = _cell->info.editorId;
			}
			ImGui::TextUnformatted(home.c_str());
			if (cellLabel != home) {
				ImGui::SameLine(0.0f, 0.0f);
				w::Muted((" · " + cellLabel).c_str());  // one text space each side, like the middle segment
			}
			w::Tip(std::format("{}  {}\n{}, last edited by {}, {} ms", _cell->cellText, _cell->info.editorId, _cell->info.interior ? "interior" : "exterior",
				_cell->info.lastOverride, _cell->ms)
					.c_str());
			if (_cell->dirty) {
				ImGui::SameLine(0.0f, t.gap);
				w::StatusDot(w::Kind::Warn, "Unsaved changes");
			}
		} else if (_ws) {
			w::Muted("No home open");  // the count is the start heading's and the rail footer's
		} else {
			w::Muted("No MO2 instance");
		}

		// Middle: the checks (click: the Checks panel), or the last result for a few seconds, on the viewport's keyline
		// (its left edge plus the floating toolbar's inset).
		const float mid = _viewportMin.x - ImGui::GetWindowPos().x + t.pad;
		ImGui::SameLine();
		ImGui::SetCursorPosX(std::max(ImGui::GetCursorPosX() + t.pad, mid));
		if (!_status.empty() && _statusTime < 0.0) {
			_statusTime = ImGui::GetTime();
		}
		if (!_status.empty() && ImGui::GetTime() - _statusTime < 8.0) {
			w::Coloured(_statusKind, _status.c_str());
			w::Tip(_status.c_str());
		} else if (_cell) {
			const int  errors = ErrorCount(*_cell);
			const int  warnings = WarningCount(*_cell);
			// Each count in its own hue only when it is not 0: "0 errors" is never an alert.
			const auto errorText = std::format("{} {}", errors, errors == 1 ? "error" : "errors");
			const auto warningText = std::format("{} {}", warnings, warnings == 1 ? "warning" : "warnings");
			ImGui::BeginGroup();
			ImGui::PushStyleColor(ImGuiCol_Text, errors > 0 ? t.error : t.muted);
			ImGui::TextUnformatted(errorText.c_str());
			ImGui::PopStyleColor();
			ImGui::SameLine(0.0f, 0.0f);
			w::Muted(" · ");
			ImGui::SameLine(0.0f, 0.0f);
			ImGui::PushStyleColor(ImGuiCol_Text, warnings > 0 ? t.warn : t.muted);
			ImGui::TextUnformatted(warningText.c_str());
			ImGui::PopStyleColor();
			ImGui::EndGroup();
			if (ImGui::IsItemHovered()) {
				ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
			}
			if (ImGui::IsItemClicked()) {
				_panel = Panel::Checks;
				_panels.ShowInspector(_state.ui, true);
			}
			w::Tip("Checks");
		}

		// Right: background work, then the one most useful shortcut.
		const bool  unsavedWork = _cell && (_cell->dirty || (_cell->filePath.empty() && _cell->savedPath.empty()));  // DrawSaveButton's
		const char* hintKey = unsavedWork ? "Ctrl+S" : "Ctrl+K";
		const char* hintText = unsavedWork ? "save" : "commands";
		const float keyW = std::round(std::max(t.chipH, ImGui::CalcTextSize(hintKey).x + 10.0f * t.scale));  // KeyCap's width
		const float hintW = keyW + t.gap + ImGui::CalcTextSize(hintText).x;
		float       workW = 0.0f;
		std::string work;
		std::size_t done = 0, total = 0;
		if (Busy()) {
			work = _jobLabel;
			if (_progress && (_jobLabel == "Finding homes" || _jobLabel == "Drafting all homes")) {
				done = _progress->done.load();
				total = _progress->total.load();
				std::scoped_lock lock(_progress->mutex);
				if (!_progress->stage.empty() && _jobLabel == "Finding homes") {
					work = _progress->stage;
				}
			}
		} else if (_scene && _cell && !_showStart) {
			const auto p = _scene->Progress();
			if (!p.finished) {
				if (p.archivesTotal == 0 || p.archivesDone < p.archivesTotal) {
					work = "opening archives";
					done = p.archivesDone;
					total = p.archivesTotal;
				} else if (p.modelsDone < p.modelsTotal) {
					work = "loading meshes";
					done = p.modelsDone;
					total = p.modelsTotal;
				} else {
					work = "loading textures";
					done = p.texturesDone;
					total = p.texturesTotal;
				}
			}
		}
		const float barW = 80.0f * t.scale;
		if (!work.empty()) {
			workW = ImGui::CalcTextSize(total > 0 ? std::format("{} {}/{}", work, done, total).c_str() : work.c_str()).x + 8.0f * t.scale + barW;
		}
		float x = W - 2.0f * t.pad - hintW;
		// Missing meshes or textures of the open cell (the list in the tooltip).
		if (_scene && _cell && work.empty()) {
			const auto p = _scene->Progress();
			const auto missing = p.missingModels + p.missingTextures, unreadable = p.unreadableModels + p.unreadableTextures;
			// "1 texture missing", "2 meshes, 1 texture unreadable": only the counts that are not 0.
			auto counts = [](std::size_t a_meshes, std::size_t a_textures) {
				std::string s;
				if (a_meshes > 0) {
					s = std::format("{} {}", a_meshes, a_meshes == 1 ? "mesh" : "meshes");
				}
				if (a_textures > 0) {
					s += std::format("{}{} {}", s.empty() ? "" : ", ", a_textures, a_textures == 1 ? "texture" : "textures");
				}
				return s;
			};
			if (p.finished && missing + unreadable > 0) {
				const auto lost = counts(p.missingModels, p.missingTextures) + " missing";
				const auto bad = counts(p.unreadableModels, p.unreadableTextures) + " unreadable";
				const auto miss = missing && unreadable ? lost + " · " + bad : missing ? lost : bad;
				const float mw = ImGui::CalcTextSize(miss.c_str()).x;
				x -= mw + 2.0f * t.pad;
				ImGui::SameLine();
				ImGui::SetCursorPosX(x);
				w::Coloured(w::Kind::Warn, miss.c_str());
				if (ImGui::IsItemHovered()) {
					ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);  // a click always does something: the boxes, else the copy
				}
				// Click: the Missing meshes layer (off by default: a mod's missing roofs would hide the home); right-click: copy.
				// With no mesh missing (textures only) the click copies too, so it is never a dead click.
				if (ImGui::IsItemClicked() && p.missingModels > 0) {
					_view.showMissing = !_view.showMissing;
					SetStatus(_view.showMissing ? "Missing meshes shown as boxes" : "Missing meshes hidden");
				}
				if (ImGui::IsItemClicked(ImGuiMouseButton_Right) || (ImGui::IsItemClicked() && p.missingModels == 0)) {
					std::string text;
					const auto  problems = _scene->Problems();
					for (const auto& line : problems) {
						text += line + "\n";
					}
					ImGui::SetClipboardText(text.c_str());
					SetStatus(std::format("Copied {} {}", problems.size(), problems.size() == 1 ? "line" : "lines"));
				}
				if (ImGui::BeginItemTooltip()) {
					if (missing > 0) {
						const char* boxes = _view.showMissing ? "boxes" : "hidden";
						ImGui::Text("%s missing: %s", counts(p.missingModels, p.missingTextures).c_str(),
							p.missingModels && p.missingTextures ? (_view.showMissing ? "boxes and a gray checker" : "hidden, and a gray checker")
							: p.missingModels                    ? boxes
							                                     : "a gray checker");
					}
					if (unreadable > 0) {
						ImGui::Text("%s found but unreadable", counts(p.unreadableModels, p.unreadableTextures).c_str());
					}
					w::Muted(p.missingModels > 0 ? "Click: show or hide the boxes · Right-click: copy the list. Changed files in MO2? Rescan (F5)."
					                             : "Click: copy the list. Changed files in MO2? Rescan (F5) reads them again.");
					const auto problems = _scene->Problems();
					for (std::size_t i = 0; i < problems.size() && i < 5; ++i) {
						ImGui::TextUnformatted(problems[i].c_str());
					}
					if (problems.size() > 5) {
						w::Muted(std::format("+{} more (right-click copies them all)", problems.size() - 5).c_str());
					}
					ImGui::EndTooltip();
				}
			}
		}
		if (!work.empty()) {
			x -= workW + 2.0f * t.pad;
			ImGui::SameLine();
			ImGui::SetCursorPos(ImVec2(x, y));
			w::Progress(work.c_str(), done, total, barW);
		}
		ImGui::SameLine();
		// The keycap centred in the row, its word placed on the row's text line (y) like the left and middle text:
		// a SameLine after the keycap would keep the line's first y and add the keycap's baseline on top.
		ImGui::SetCursorPos(ImVec2(W - 2.0f * t.pad - hintW, std::round((t.statusH - t.chipH) * 0.5f)));
		w::KeyCap(hintKey);
		ImGui::SetCursorPos(ImVec2(W - 2.0f * t.pad - hintW + keyW + t.gap, y));
		w::Muted(hintText);
		ImGui::PopFont();
		ImGui::EndChild();
	}
}
