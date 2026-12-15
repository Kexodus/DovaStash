// The inspector (docs/EDITOR-UX.md §2.4): Selection · Template · Draft · Checks. Selection is what is selected
// (one muted block for its reference and base record), its role in the template and where its items go; a
// multi-selection gets the bulk editor. Checks lists the template's problems, errors first, a click selects the
// object, and what the template still lacks as muted suggestions.

#include <algorithm>
#include <cmath>
#include <cstring>
#include <format>
#include <numbers>

#include <imgui.h>

#include "Util.h"
#include "render/Thumbnail.h"
#include "ui/App.h"
#include "ui/Common.h"

namespace dova::editor::ui
{
	using namespace detail;

	namespace
	{
		// A Checks line's way out, in the panel's words (the line says what is wrong; a click selects the object, so the
		// tip says what to do with it). Empty: nothing to add.
		std::string CheckFix(const std::string& a_text, bool a_selectable)
		{
			struct Fix
			{
				const char* has;
				const char* fix;
			};
			static constexpr Fix kFixes[] = {
				{ "respawns: never bind it", "Set its Role to Off-limits, or use another container" },
				{ "accepted because its cell never resets", "Nothing to do: its contents stay, as in game" },
				{ "is not a container", "Set its Role to Not listed" },
				{ "is deleted", "Remove it from the template (Del)" },
				{ "is not a reference in", "Remove it from the template (Del), or join the cell it is in from the Doors tab" },
				{ "scripted bookshelf", "List it as a display instead: its Displays row" },
				{ "disappears when its enable parent", "Pick a container that stays, or set it to Off-limits" },
				{ "starts disabled", "Make a chest that is there from the start the master" },
				{ "no \"master\" container", "Select a chest and pick Master as its Role (Still to do: No master)" },
				// A keep rule's unknown category: the Template panel's Keep rules, not a container's chips (the click goes there).
				{ "keep.always:", "Pick the item again in Keep rules" },
				{ "keep.never:", "Pick the item again in Keep rules" },
				{ "keep quota: category", "Pick the item again in Keep rules" },
				{ "matches no known category", "Remove that category's chip and pick one from Add a category" },
				{ "nothing goes on it", "Remove the categories it cannot hold, or leave it empty: it picks for itself" },
				{ "only used by racks, mannequins and bookshelves", "Remove its categories: this display takes its own items" },
				{ "is also listed as ignored", "Give it one Role: Master or Off-limits" },
				{ "can't be the sell chest", "Pick another container as the sell chest" },
				{ "is also listed in \"containers\"", "Nothing to do: it stays the catch-all and uses its categories too" },
				{ "duplicate", "Remove the extra entry: the first one is used" },
				{ "which is not listed in \"requires\"", "Nothing to do: Save lists the plugin" },
				{ "never offered", "Take the plugin out of Conflicts in the Template panel" },
				{ "is not a plugin file name", "Write the plugin's file name (.esp, .esm or .esl) in Conflicts" },
				{ "Not offered in game", "Disable the mod that rebuilds the home, or take it out of Conflicts" },
				{ "the template has no name", "Type a name in the Template panel" },
				{ "is not a version number", "Write the Version in the Template panel as 1.0 or 1.2.3" },
			};
			for (const auto& f : kFixes) {
				if (a_text.contains(f.has)) {
					return f.fix;
				}
			}
			return a_selectable ? "Click to select it, then change its Role" : std::string{};
		}
	}

	int EditorApp::RefIndexOf(const OpenCell& a_cell, std::string_view a_ref) const
	{
		const auto parsed = core::FormRef::Parse(a_ref);
		for (std::size_t i = 0; i < a_cell.info.refs.size(); ++i) {
			if (parsed ? a_cell.lo->ToFormRef(a_cell.info.refs[i].key) == *parsed : core::IEquals(a_cell.refText[i], a_ref)) {
				return static_cast<int>(i);
			}
		}
		return -1;
	}

	void EditorApp::DrawInspector()
	{
		const auto& t = w::Th();
		// The same bound as the frame's layout (App.cpp): from the window, not from the space left for the inspector
		// (that is the inspector's own width and would shrink the saved width every run).
		const float maxW = InspectorMaxWidth();
		bool open = _panels.InspectorOpen(_state.ui);
		if (!w::BeginRail("inspector", w::Side::Right, _state.ui.inspectorWidth, open, 280.0f * t.scale, maxW, "Inspector", "inspector", "Ctrl+3")) {
			_panels.ShowInspector(_state.ui, open);
			return;
		}
		if (w::BeginPadded("inspad", ImVec2(0, 0), ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse)) {
			int        panel = static_cast<int>(_panel);
			const int  problems = _cell ? ErrorCount(*_cell) + WarningCount(*_cell) : 0;
			const auto checks = problems > 0 ? std::format("Checks {}###checks", problems) : std::string("Checks###checks");
			const char* labels[] = { "Selection", "Template", "Draft", checks.c_str() };
			const char* tips[] = { "What is selected", "Name, author, cells, keep rules, save", "Suggestions for this home", "Problems, errors first" };
			const char* noHome[] = { "Open a home first", "Open a home first", "Open a home first", "Open a home first" };
			// Grey with no home open: the four tabs would all show the same empty state (§3.5).
			ImGui::BeginDisabled(!_cell);
			if (w::Segmented("panel", panel, labels, _cell ? std::span<const char* const>(tips) : std::span<const char* const>(noHome))) {
				_panel = static_cast<Panel>(panel);
			}
			ImGui::EndDisabled();
			w::Spacer(4.0f * t.scale);
			// Ends above the strip that holds the collapse chevron, so nothing scrolls under it.
			// One body per panel (and the bulk editor its own): each keeps its own scroll, so a panel opens where it was left,
			// never part-way down another's.
			const int bodyId = static_cast<int>(_panel) * 2 + (_panel == Panel::Selection && Selection().size() > 1 ? 1 : 0);
			char body[24];
			std::snprintf(body, sizeof(body), "panelbody%d", bodyId);
			ImGui::BeginChild(body, ImVec2(0, -std::round(32.0f * t.scale)), ImGuiChildFlags_None, ImGuiWindowFlags_None);
			ImGui::PushItemWidth(-FLT_MIN);
			if (!_cell) {
				// The look of the Selection panel's empty state (heading and line from the top), not a second one.
				w::Heading("No home open");
				w::MutedWrapped("Open one from the rail or the start panel, then click a chest");
			} else {
				auto& c = *_cell;
				switch (_panel) {
				case Panel::Selection:
					DrawSelectionPanel(c);
					break;
				case Panel::Template:
					DrawTemplate(c);
					break;
				case Panel::Draft:
					DrawDraftPanel(c);
					break;
				case Panel::Checks:
					DrawChecksPanel(c);
					break;
				}
			}
			ImGui::PopItemWidth();
			ImGui::EndChild();
		}
		w::EndPadded();
		w::EndRail();
		if (!open) {
			_panels.ShowInspector(_state.ui, false);
		}
	}

	void EditorApp::DrawSelectionPanel(OpenCell& a_cell)
	{
		const auto sel = Selection();
		if (sel.size() > 1) {
			DrawBulkEditor(a_cell);
			return;
		}
		if (_selectedRef >= 0 && static_cast<std::size_t>(_selectedRef) < a_cell.info.refs.size()) {
			DrawRefDetails(a_cell, _selectedRef);
			return;
		}
		// Empty: what to do first, from the panel's top line like the other panels.
		w::Heading("Nothing selected");
		w::MutedWrapped("Click a chest, rack or mannequin in the view, or a row of the lists below. Ctrl+click adds; drag a box for several.");
		w::Spacer();
		// The one next step this template needs, as a sentence with its shortcut (not a stack of buttons).
		const bool sorted = std::ranges::any_of(a_cell.layout.containers, [](const core::ContainerBinding& c) { return !c.categories.empty(); });
		if (!a_cell.layout.master) {
			ImGui::TextWrapped("No master yet: the chest that takes what has no place of its own. Select a chest and pick Master as its role.");
			ImGui::BeginDisabled(Busy());
			if (w::LinkButton("Use the nearest chest")) {
				MakeNearestMaster(a_cell);
			}
			w::Tip("The usable chest nearest the camera (3D) or the plan's middle");
			ImGui::EndDisabled();
		} else if (!sorted) {
			ImGui::TextWrapped("No container takes a category yet. The draft suggests some for each container.");
			if (w::LinkButton("Open the draft")) {
				DraftThisHome();
			}
		}
	}

	void EditorApp::DrawRefDetails(OpenCell& a_cell, int a_index)
	{
		const auto& t = w::Th();
		const auto& r = a_cell.info.refs[static_cast<std::size_t>(a_index)];
		// The object's own mesh (docs/EDITOR-UX.md §3.4) at the left of its name, once the scene has loaded.
		ImTextureID thumb{};
		// An activator (a rack's or a plaque's trigger) has no mesh of its own to show: its picture would be a box.
		if (_scene && _device && esp::SigToString(r.baseType) != "ACTI") {
			if (!_thumbs) {
				_thumbs = std::make_unique<render::Thumbnails>(_device, _context);
			}
			if (_thumbs->Background() != t.bg2) {  // another theme: the pictures are drawn again on its panel colour
				_thumbs->Clear();
				_thumbs->SetBackground(t.bg2);
			}
			thumb = _thumbs->For(*_scene, a_index);
		}
		if (thumb) {
			const float  s = std::round(96.0f * t.scale);
			const ImVec2 p = ImGui::GetCursorScreenPos();
			ImGui::GetWindowDrawList()->AddImageRounded(ImTextureRef(thumb), p, ImVec2(p.x + s, p.y + s), ImVec2(0, 0), ImVec2(1, 1), IM_COL32_WHITE, t.radius);
			ImGui::GetWindowDrawList()->AddRect(p, ImVec2(p.x + s, p.y + s), t.line, t.radius);
			ImGui::Dummy(ImVec2(s, s));
			ImGui::SameLine(0.0f, t.pad);
		}
		ImGui::BeginGroup();
		// The heading in words (an unnamed activator by its kind, not its EditorID: that is in Record details).
		// Something the game gives no name (a plaque's static, picked with Pick anything): by its EditorID in words, the
		// record's kind ("Static") in the muted line under it, never the kind as the heading.
		auto shownName = RefShownName(r);
		if (!r.IsContainer() && !r.display && r.baseName.empty() && shownName == BaseKindName(r.baseType)) {
			const auto& id = !r.baseEditorId.empty() ? r.baseEditorId : r.editorId;
			if (!id.empty()) {
				shownName = EditorIdWords(id);
			}
		}
		const auto title = RefLabel(a_cell.layout, a_cell.lo->ToFormRef(r.key), shownName);
		ImGui::PushTextWrapPos(0.0f);
		w::Heading(title.c_str());
		ImGui::PopTextWrapPos();
		{
			// A container names its kind as the Containers table does (Basket, Chest...); "Container" when unrecognised.
			std::string kind = r.display ? home::DisplayLabel(r) : r.IsContainer() ? ContainerKind(r) : BaseKindName(r.baseType);
			if (!r.display && r.IsContainer() && kind == "Other") {
				kind = "Container";
			}
			for (const auto& d : a_cell.info.doors) {
				if (d.door == r.key) {
					kind = "Door to " + d.destinationLabel;
				}
			}
			if (!core::IEquals(kind, title)) {  // "Chest" under "Chest" says nothing
				w::IconInline(IconOf(r), t.muted);
				ImGui::SameLine(0.0f, t.gap);
				w::Muted(kind.c_str());
			}
		}
		// Facts that matter for a template, as statuses (a dot and a word, no pills: EDITOR-UX.md §3.5).
		const float rightX = ImGui::GetCursorScreenPos().x + ImGui::GetContentRegionAvail().x;
		bool        chips = false;
		auto chip = [&](const char* a_text, w::Kind a_kind, const char* a_tip) {
			if (chips && ImGui::GetItemRectMax().x + 2.0f * t.pad + w::StatusWidth(a_text, a_kind) <= rightX) {
				ImGui::SameLine(0.0f, 2.0f * t.pad);  // two statuses read as two, not one word
			}
			w::Status(a_text, a_kind, ImGui::GetTextLineHeight());
			w::Tip(a_tip);
			chips = true;
		};
		// Off-limits settles the risk: the word stays, its tint goes.
		const auto* bound = r.IsContainer() ? a_cell.layout.FindContainer(a_cell.lo->ToFormRef(r.key)) : nullptr;
		if (bound && bound->ignored && (r.respawns || r.respawnFlag)) {
			chip("respawns", w::Kind::Neutral, "Its contents reset; it is off-limits, so nothing is stored there");
		} else if (r.respawns) {
			chip("respawns", w::Kind::Error, "Its contents reset: never bind it");
		} else if (r.respawnFlag) {
			chip("respawns", w::Kind::Warn, "It has the respawn flag, but this cell never resets, so its contents stay (as in game): usable");
		}
		if (r.RemovedByMod()) {
			chip("removed by a mod", w::Kind::Warn, "Disabled in this load order. Choose a different destination.");
		} else if (r.initiallyDisabled) {
			chip("appears later", w::Kind::Neutral, "Initially disabled: an upgrade or a quest enables it");
		}
		if (r.enableParent && !r.RemovedByMod()) {
			chip(r.enableOpposite ? "removed by an upgrade" : "comes with an upgrade", w::Kind::Warn,
				r.enableOpposite ? "Goes away when something else in the home appears (its enable parent, often an upgrade)" :
			                       "Appears together with something else in the home (its enable parent, often an upgrade)");
		}
		if (r.opens) {
			chip("opens a container", w::Kind::Info, "Dova Stash binds the container behind it");
		}
		if (r.ownedByOther) {
			chip("owned", w::Kind::Warn, "Owned by someone else");
		}
		ImGui::EndGroup();
		w::Spacer(chips || thumb ? 4.0f * t.scale : 2.0f);
		DrawRoleEditor(a_cell, a_index);
		DrawPreviewDetails(a_cell, a_index);
		// The record behind it (form ref, base, mesh, position, scripts): for authors who need it, folded away.
		w::Spacer(8.0f * t.scale);
		if (!w::Disclosure("Record details", _state.ui.recordOpen, "The reference, its base record, mesh, position and scripts")) {
			return;
		}
		std::string lines = a_cell.refText[static_cast<std::size_t>(a_index)];
		if (!r.editorId.empty()) {
			lines += "  " + r.editorId;
		}
		lines += std::format("\n{} {}", esp::SigToString(r.baseType), r.baseEditorId);
		if (!r.model.empty()) {
			lines += "\n" + r.model;
		}
		lines += std::format("\n{:.0f}, {:.0f}, {:.0f} · {:.0f}° · x{:.2f}", r.position[0], r.position[1], r.position[2], r.rotation[2] * 180.0f / std::numbers::pi_v<float>, r.scale);
		if (std::abs(r.rotation[0]) > 1e-4f || std::abs(r.rotation[1]) > 1e-4f) {
			lines += std::format(" · tilt {:.0f}°, {:.0f}°", r.rotation[0] * 180.0f / std::numbers::pi_v<float>, r.rotation[1] * 180.0f / std::numbers::pi_v<float>);
		}
		for (const auto& s : r.scripts) {
			lines += "\n" + s;
		}
		w::RefBlock("ref", lines, a_cell.refText[static_cast<std::size_t>(a_index)]);
	}

	void EditorApp::DrawChecksPanel(OpenCell& a_cell)
	{
		const auto& t = w::Th();
		std::vector<const std::string*> sorted;
		for (const auto& d : a_cell.diagnostics) {
			sorted.push_back(&d);
		}
		// The game's own check, not the template's: a loaded plugin under "conflicts" switches it off.
		const auto conflict = LoadedConflict(a_cell.layout);
		const auto conflictText = std::format("warning: Not offered in game: {} {} this home", conflict,
			a_cell.layout.conflictPlugins.size() > 1 && conflict.find(',') != std::string::npos ? "rebuild" : "rebuilds");
		if (!conflict.empty()) {
			sorted.insert(sorted.begin(), &conflictText);
		}
		// Errors, the "Not offered in game" line with the reference checks it turns into information, then warnings.
		auto rank = [&](const std::string* a_text) { return a_text->starts_with("error") ? 0 : a_text == &conflictText ? 1 : a_text->starts_with("info") ? 2 : 3; };
		std::ranges::stable_sort(sorted, [&](const std::string* a, const std::string* b) { return rank(a) < rank(b); });
		if (sorted.empty()) {
			w::Coloured(w::Kind::Ok, "No problems");
		}
		// The object a problem is about: "containers[3]", "displays[2]" or a form ref in the text (its form ref).
		auto refTextOf = [&](const std::string& a_text) -> std::string {
			for (const auto& [key, isDisplay] : { std::pair{ std::string("containers["), false }, std::pair{ std::string("displays["), true } }) {
				if (const auto at = a_text.find(key); at != std::string::npos) {
					const auto n = static_cast<std::size_t>(std::strtoul(a_text.c_str() + at + key.size(), nullptr, 10));
					const auto& l = a_cell.layout;
					if (!isDisplay && n < l.containers.size()) {
						return l.containers[n].ref.ToString();
					}
					if (isDisplay && n < l.displays.size()) {
						return l.displays[n].ref.ToString();
					}
				}
			}
			if (const auto& m = a_cell.layout.master; m && a_text.contains(m->ToString())) {
				return m->ToString();  // "master: <ref> ..." (a plugin name may have spaces)
			}
			if (const auto bar = a_text.find("|0x"); bar != std::string::npos) {
				const auto open = a_text.find_last_of("\"'( ", bar);
				const auto from = open == std::string::npos ? 0 : open + 1;
				const auto to = a_text.find_first_of(" \"'),;", bar);
				return std::string(Trim(std::string_view(a_text).substr(from, to == std::string::npos ? std::string::npos : to - from)));
			}
			return {};
		};
		// The line as the panel shows it: no "error:" nor "template:", and the container's name (the rail's and the
		// drawer's label) for "containers[N]: <ref>"; the form ref goes in the tooltip.
		auto shown = [&](const std::string& a_text, const std::string& a_ref, int a_target) {
			std::string body(Trim(std::string_view(a_text).substr(a_text.find(':') + 1)));
			if (body.starts_with("template:")) {
				body = std::string(Trim(std::string_view(body).substr(9)));
			}
			// The keep rules by the Template panel's words, not the file's keys.
			for (const auto& [key, words] : { std::pair<std::string_view, std::string_view>{ "keep.always:", "Always keep:" }, { "keep.never:", "Never keep:" } }) {
				if (body.starts_with(key)) {
					body = std::string(words) + body.substr(key.size());
				}
			}
			if (a_ref.empty()) {
				return body;
			}
			const auto form = core::FormRef::Parse(a_ref);
			auto       game = a_target >= 0 ? RefTitle(a_cell.info.refs[static_cast<std::size_t>(a_target)]) : a_ref;
			if (a_target < 0 && form && _cellDraft >= 0 && _homes && static_cast<std::size_t>(_cellDraft) < _homes->entries.size()) {
				// In another cell of the home: its name from the home's draft, which has read every cell.
				if (const auto* d = _homes->entries[static_cast<std::size_t>(_cellDraft)].draft.get()) {
					for (const auto& c : d->cells) {
						for (const auto& r : c.refs) {
							if (_homes->lo->ToFormRef(r.key) == *form) {
								game = RefTitle(r);
							}
						}
					}
				}
			}
			auto name = form ? RefLabel(a_cell.layout, *form, game) : game;
			// The tables' rule: a name another container here shares gets its height ("Chest · 3.1 m").
			if (a_target >= 0 && form && name == game) {
				const auto& r = a_cell.info.refs[static_cast<std::size_t>(a_target)];
				const auto  same = std::ranges::count_if(a_cell.info.refs, [&](const home::PlacedRef& o) { return o.IsContainer() && !o.display && RefTitle(o) == game; });
				if (same > 1) {
					const auto  floor = FloorOf(a_cell.info);
					const float m = floor.Metres(floor.SeenAt(r)[2]);  // a container behind a front: the front's height
					// Out of the home: the tables' Height reads "outside", so the name does too.
					name += floor.OutsideAt(floor.SeenAt(r)) ? std::string(" · outside") : std::format(" · {:.1f} m", std::abs(m) < 0.05f ? 0.0f : m);
				}
			}
			// The base's EditorID ("(TreasBanditChestBoss)") is the console's; here the tooltip has it.
			if (a_target >= 0) {
				const auto& base = a_cell.info.refs[static_cast<std::size_t>(a_target)].baseEditorId;
				if (const auto at = body.find(a_ref + " (" + base + ")"); !base.empty() && at != std::string::npos) {
					body.erase(at + a_ref.size(), base.size() + 3);
				}
			}
			for (const auto* master : { "master: ", "master " }) {
				if (body.starts_with(std::string(master) + a_ref)) {
					return "The master" + body.substr(std::strlen(master) + a_ref.size());  // "The master starts disabled"
				}
			}
			if ((body.starts_with("containers[") || body.starts_with("displays[")) && body.find("]:") != std::string::npos) {
				const std::string rest(Trim(std::string_view(body).substr(body.find("]:") + 2)));
				return rest.starts_with(a_ref) ? name + rest.substr(a_ref.size()) : name + ": " + rest;  // "Cupboard is not a container"
			}
			if (const auto at = body.find(a_ref); at != std::string::npos && name != a_ref) {
				body.replace(at, a_ref.size(), name);
			}
			return body;
		};
		for (std::size_t k = 0; k < sorted.size(); ++k) {
			const auto& text = *sorted[k];
			const bool  error = text.starts_with("error");
			const bool  info = text.starts_with("info");
			const auto  refText = refTextOf(text);
			const int   target = refText.empty() ? -1 : RefIndexOf(a_cell, refText);
			const auto  body = shown(text, refText, target);
			ImGui::PushID(static_cast<int>(k));
			const ImVec2 p = ImGui::GetCursorScreenPos();
			const float  is = 14.0f * t.scale;
			ImGui::BeginGroup();
			ImGui::Dummy(ImVec2(is, is));
			ImGui::SameLine(0.0f, t.gap);
			ImGui::PushTextWrapPos(0.0f);
			ImGui::TextUnformatted(body.c_str());
			ImGui::PopTextWrapPos();
			ImGui::EndGroup();
			w::DrawIcon(ImGui::GetWindowDrawList(), error ? w::Icon::Error : info ? w::Icon::Info : w::Icon::Warning, ImVec2(p.x, p.y + 2.0f * t.scale), is,
				error ? t.error : info ? t.muted : t.warn);
			// A keep rule's line goes to its chip in the Template panel's Keep rules (the entry is the quoted pattern).
			const bool keepRule = text.contains("keep.always:") || text.contains("keep.never:") || text.contains("keep quota: category");
			std::string keepEntry;
			if (keepRule) {
				if (const auto q = text.find('"'); q != std::string::npos) {
					keepEntry = text.substr(q + 1, text.find('"', q + 1) - q - 1);
				}
			}
			if ((target >= 0 || keepRule) && ImGui::IsItemHovered()) {
				ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
			}
			{
				// The way out first (a click selects the object, so the tip says what to do with it), then the reference.
				const auto  base = target >= 0 ? a_cell.info.refs[static_cast<std::size_t>(target)].baseEditorId : std::string{};
				std::string tip = CheckFix(text, target >= 0);
				if (!refText.empty()) {
					tip += (tip.empty() ? "" : "\n") + refText + (base.empty() ? "" : "  " + base);
				}
				w::Tip(tip.c_str());
			}
			if (target >= 0 && ImGui::IsItemClicked()) {
				SelectInView(target, true);  // and the Selection panel shows it: the line's object is what the click is for
			} else if (keepRule && ImGui::IsItemClicked()) {
				_panel = Panel::Template;
				_keepFocus = keepEntry;
				_keepFocusFrames = kKeepFocusFrames;  // DrawKeepRules scrolls to its chip while the panel lays out
			}
			ImGui::PopID();
			w::Spacer(2.0f * t.scale);
		}

		// What the template still lacks. Containers left out: those there from the start, and apart those that come with
		// an upgrade (initially disabled or behind an enable parent).
		int listedBare = 0, unlisted = 0, unlistedLater = 0;
		for (const auto& r : a_cell.info.refs) {
			if (!r.IsContainer() || r.display || r.respawns || r.RemovedByMod()) {
				continue;
			}
			const auto ref = a_cell.lo->ToFormRef(r.key);
			if (a_cell.layout.IsAnyMaster(ref)) {
				continue;  // the home's master or a joined cell's area master: listed, not in containers
			}
			if (const auto* b = a_cell.layout.FindContainer(ref)) {
				listedBare += !b->ignored && b->categories.empty() && b->forms.empty() ? 1 : 0;
			} else if (CellInHome(a_cell)) {
				++(r.initiallyDisabled || r.enableParent ? unlistedLater : unlisted);
			}
		}
		// A shipped or saved template leaves containers out on purpose: a quieter heading of their own.
		const bool saved = !a_cell.filePath.empty() || (!a_cell.savedPath.empty() && !a_cell.dirty);
		// The count walks this cell alone, so a home of more than one cell names its scope (as the Draft head does).
		const auto* homeEntry = HomeEntryFor(a_cell);
		const char* scope = homeEntry && !homeEntry->extra.empty() ? " in this cell" : "";
		auto        notListed = [&]() {
			const auto text = unlisted == 0     ? std::format("{} container{}{} not listed: {} with upgrades", unlistedLater, unlistedLater == 1 ? "" : "s", scope, unlistedLater == 1 ? "it comes" : "they come")
			                  : unlistedLater > 0 ? std::format("{} container{}{} not listed ({} more come{} with upgrades)", unlisted, unlisted == 1 ? "" : "s", scope, unlistedLater, unlistedLater == 1 ? "s" : "")
			                                      : std::format("{} container{}{} not listed", unlisted, unlisted == 1 ? "" : "s", scope);
			if (w::LinkButton(text.c_str())) {
				_drawerTab = DrawerTab::Containers;
				_state.ui.drawerOpen = true;
				if (const auto bit = QuickFilterBit(DrawerTable::Containers, "Not listed")) {
					Table(DrawerTab::Containers).quick = *bit;
				}
			}
			w::Tip("Show them in the Containers tab");
		};
		const bool anyUnlisted = unlisted + unlistedLater > 0;
		if (!a_cell.layout.master || listedBare > 0 || (!saved && anyUnlisted)) {
			w::SectionHead("Still to do");
			ImGui::PushFont(t.smallFont);
			if (!a_cell.layout.master) {
				if (w::LinkButton("No master")) {
					MakeNearestMaster(a_cell);
				}
				w::Tip("Make the nearest chest the master");
			}
			if (listedBare > 0) {
				// The Role column's and the filter's words ("no categories"): one name for the state.
				if (w::LinkButton(std::format("{} container{} with no categories", listedBare, listedBare == 1 ? "" : "s").c_str())) {
					_drawerTab = DrawerTab::Containers;
					_state.ui.drawerOpen = true;
					if (const auto bit = QuickFilterBit(DrawerTable::Containers, "No categories")) {
						Table(DrawerTab::Containers).quick = *bit;  // listed with nothing to receive: the rows to fix, as notListed shows its own
					}
					// A link filters, nothing more: no selection, so Checks stays open on the list being worked through.
				}
				w::Tip("Neither categories nor items, not ignored: they receive nothing");
			}
			if (!saved && anyUnlisted) {
				notListed();
			}
			ImGui::PopFont();
		}
		if (saved && anyUnlisted) {
			w::SectionHead("Not listed");
			ImGui::PushFont(t.smallFont);
			notListed();
			ImGui::PopFont();
		}
	}

	void EditorApp::MakeNearestMaster(OpenCell& a_cell)
	{
		if (!CellInHome(a_cell)) {
			SetStatus("This cell is not part of the home: add it from the Doors tab first", true);
			return;
		}
		// From the camera (3D) or the plan's middle; chests first, any usable container else.
		float x = _centerX - _panX / std::max(_zoom, 1e-4f), y = _centerY + _panY / std::max(_zoom, 1e-4f), z = 0.0f;
		const bool threeD = _state.ui.view == 0 && _scene;
		if (threeD) {
			x = _camera.position.x;
			y = _camera.position.y;
			z = _camera.position.z;
		}
		int   best = -1;
		float bestD = 0.0f;
		bool  bestChest = false;
		for (std::size_t i = 0; i < a_cell.info.refs.size(); ++i) {
			const auto& r = a_cell.info.refs[i];
			if (!home::UsableContainer(r)) {
				continue;
			}
			const bool  chest = IContains(r.baseName, "chest") || IContains(r.baseEditorId, "chest");
			const float dx = r.position[0] - x, dy = r.position[1] - y, dz = threeD ? r.position[2] - z : 0.0f;
			const float d = dx * dx + dy * dy + dz * dz;
			if (best < 0 || (chest && !bestChest) || (chest == bestChest && d < bestD)) {
				best = static_cast<int>(i);
				bestD = d;
				bestChest = chest;
			}
		}
		if (best < 0) {
			SetStatus("No usable container in this cell", true);
			return;
		}
		MakeMaster(a_cell, best);
		SelectInView(best, true);  // selected and framed: the pick is in sight
		const auto& picked = a_cell.info.refs[static_cast<std::size_t>(best)];
		SetStatus(std::format("Using {} as the master", RefLabel(a_cell.layout, a_cell.lo->ToFormRef(picked.key), RefShownName(picked))));
	}
}
