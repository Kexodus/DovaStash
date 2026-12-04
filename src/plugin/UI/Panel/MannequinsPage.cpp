#include "UI/Panel/MannequinsPage.h"

#include "Controller.h"
#include "UI/ArmorSetMenu.h"
#include "UI/Panel/ArmorSetPicker.h"
#include "UI/Panel/ArmorSetsModel.h"
#include "UI/Panel/PanelInternal.h"
#include "UI/Panel/PanelModel.h"
#include "UI/Panel/PanelRender.h"
#include "UI/Panel/Strings.h"

#include <algorithm>
#include <mutex>

// The vendored header uses std::filesystem without including it and includes <windows.h>
// (WIN32_LEAN_AND_MEAN / NOMINMAX come from CMake). Keep it the last include of this file.
#include <filesystem>

#include <SKSEMenuFramework.h>

#include "UI/Panel/Widgets.h"  // needs ImGuiMCP from the header above

// Dedicated Mannequins UI:
// - Floating contextual window on K when SKSE Menu Framework is loaded (RenderMannequinWindow).
// - Mannequins tab inside the Displays page (RenderMannequinsTab).
// Both share RenderMannequinEditor: active mode badge, direct action bar, and 3 crisp mode tabs.

namespace dova::ui::panel
{
	namespace
	{
		namespace ImGui = ImGuiMCP;
		using namespace widgets;

		enum class ViewMode : std::uint8_t
		{
			ArmorSet,
			Auto,
			Custom
		};

		// Shared state between main thread (FocusMannequinWindow) and render thread (RenderMannequinWindow).
		struct PopupFocus
		{
			std::mutex                   lock;
			std::uint64_t                serial{ 0 };
			std::uint32_t                cellId{ 0 };
			std::optional<core::FormRef> ref;
		};
		PopupFocus g_popupFocus;

		struct PopupRenderState
		{
			std::uint64_t           seenSerial{ 0 };
			std::optional<ViewMode> pendingTab;
		};
		PopupRenderState g_popupState;

		struct TabRenderState
		{
			std::uint32_t                cellId{ 0 };
			std::optional<core::FormRef> selected;
			std::optional<core::FormRef> aimedSeen;
			std::optional<ViewMode>      pendingTab;
			std::string                  confirm;
		};
		TabRenderState g_tabState;

		void Post(std::function<void()> a_fn)
		{
			DisplaysModel::Get().Post([fn = std::move(a_fn)]() {
				fn();
				ArmorSetsModel::Get().RequestRefresh(true);
			});
		}

		ViewMode ActualModeOf(const DisplayRow& a_row)
		{
			if (a_row.hasSet) {
				return ViewMode::ArmorSet;
			}
			if (a_row.only && !a_row.madeFor.empty()) {
				return ViewMode::Custom;
			}
			return ViewMode::Auto;
		}

		std::string ModeLabelOf(const DisplayRow& a_row)
		{
			if (!a_row.used) {
				return a_row.ignored ? text::kDispIgnored : text::kDispNotUsed;
			}
			if (a_row.hasSet) {
				return std::format(text::kMqModeSetShort, a_row.setName);
			}
			if (a_row.only && !a_row.madeFor.empty()) {
				return std::format(text::kMqModeCustomShort, a_row.madeFor.size());
			}
			return a_row.categoriesText.empty() ? std::string(text::kMqModeAutoAny) : std::format(text::kMqModeAutoShort, a_row.categoriesText);
		}

		void RenderCategories(const DisplaysSnapshot& a_snap, const DisplayRow& a_row)
		{
			const auto it = a_row.fit ? a_snap.choices.find(*a_row.fit) : a_snap.choices.end();
			if (it == a_snap.choices.end()) {
				return;
			}
			const auto  cellId = a_snap.cellId;
			const auto  ref = a_row.ref;
			std::string root;
			for (const auto& choice : it->second) {
				const bool isRoot = choice.pattern.ends_with(".*");
				const auto id = isRoot ? choice.pattern.substr(0, choice.pattern.size() - 2) : choice.pattern;
				const bool below = !isRoot && !root.empty() && core::CategoryPatternMatches(root, id);
				if (isRoot) {
					root = choice.pattern;
				}
				bool       exact = std::ranges::any_of(a_row.categories, [&](const std::string& p) { return core::IEquals(p, choice.pattern); });
				const bool covered = !exact && std::ranges::any_of(a_row.categories, [&](const std::string& p) { return core::CategoryPatternMatches(p, id); });
				if (below) {
					ImGui::Indent();
				}
				ImGui::PushID(choice.pattern.c_str());
				if (ImGui::Checkbox(choice.label.c_str(), &exact)) {
					Post([cellId, ref, pattern = choice.pattern]() { Controller::Get().ToggleDisplayCategory(cellId, ref, pattern); });
				}
				Tooltip(std::format(text::kPatternIdTip, choice.pattern));
				ImGui::PopID();
				if (covered) {
					ImGui::SameLine();
					Disabled(text::kViaWider);
				}
				if (below) {
					ImGui::Unindent();
				}
			}
		}

		// Shared mannequin workspace used by both the floating K popup window and the Displays > Mannequins tab.
		void RenderMannequinEditor(const DisplaysSnapshot& a_snap, const DisplayRow& a_row, bool a_canEdit, std::optional<ViewMode>& a_pendingTab, bool a_inPopup)
		{
			const auto cellId = a_snap.cellId;
			const auto ref = a_row.ref;
			const bool wearing = a_row.loaded && !a_row.empty;

			if (!a_inPopup) {
				ImGui::SeparatorText(a_row.name.c_str());
				Tooltip(a_row.refText);
				if (!a_row.area.empty()) {
					Disabled(a_row.area);
				}
			}
			Text(std::format(text::kMqWearingLine, a_row.holdsText.empty() ? std::string(text::kDispEmpty) : a_row.holdsText));
			if (!a_canEdit) {
				return;
			}

			ImGui::Spacing();
			if (!a_row.used) {
				if (ImGui::Button(text::kDispUse)) {
					Post([cellId, ref]() { Controller::Get().SetDisplayUsed(cellId, ref, true); });
				}
				Tooltip(text::kDispUseTip);
				if (wearing && a_row.here) {
					ImGui::SameLine();
					if (ImGui::Button(text::kMqRemember)) {
						Post([cellId, ref]() { Controller::Get().RememberMannequinOutfit(cellId, ref); });
					}
					Tooltip(text::kMqRememberTip);
				}
				if (a_row.here && a_row.available) {
					ImGui::SameLine();
					if (ImGui::Button(text::kMqDressByHand)) {
						CloseWindow();
						Post([cellId, ref]() { Controller::Get().OpenMannequinInventory(cellId, ref); });
					}
					Tooltip(text::kMqDressByHandTip);
				}
				ImGui::Spacing();
				Disabled(text::kDispSetNeedsUse);
				return;
			}

			// Direct action strip.
			const char* whyCantDress = !a_row.loaded || !a_row.here ? text::kDispFillElsewhere : !a_row.available ? text::kDispFillNotBuilt : nullptr;
			ImGui::BeginDisabled(whyCantDress != nullptr);
			if (ImGui::Button(text::kMqRedress)) {
				Post([cellId, ref]() { Controller::Get().RedressMannequin(cellId, ref); });
			}
			ImGui::EndDisabled();
			Tooltip(whyCantDress ? whyCantDress : text::kMqRedressTip);

			ImGui::SameLine();
			ImGui::BeginDisabled(whyCantDress != nullptr);
			if (ImGui::Button(text::kMqDressByHand)) {
				CloseWindow();
				Post([cellId, ref]() { Controller::Get().OpenMannequinInventory(cellId, ref); });
			}
			ImGui::EndDisabled();
			Tooltip(whyCantDress ? whyCantDress : text::kMqDressByHandTip);

			ImGui::SameLine();
			ImGui::BeginDisabled(!wearing || !a_row.here);
			if (ImGui::Button(text::kMqRemember)) {
				Post([cellId, ref]() { Controller::Get().RememberMannequinOutfit(cellId, ref); });
			}
			ImGui::EndDisabled();
			Tooltip(text::kMqRememberTip);

			ImGui::SameLine();
			ImGui::BeginDisabled(!wearing || !a_row.here);
			if (ImGui::Button(text::kMqStash)) {
				Post([cellId, ref]() { Controller::Get().StashMannequinArmor(cellId, ref); });
			}
			ImGui::EndDisabled();
			Tooltip(text::kMqStashTip);

			ImGui::SameLine();
			if (ImGui::Button(text::kDispStopUsing)) {
				Post([cellId, ref]() { Controller::Get().SetDisplayUsed(cellId, ref, false); });
			}
			Tooltip(text::kDispStopTip);

			ImGui::Spacing();
			const auto actual = ActualModeOf(a_row);
			Colored(kGreen, std::format(text::kMqActiveMode, ModeLabelOf(a_row)));
			ImGui::Spacing();

			const auto tabFlags = [&](ViewMode a_mode) { return a_pendingTab == a_mode ? ImGui::ImGuiTabItemFlags_SetSelected : 0; };
			if (ImGui::BeginTabBar(a_inPopup ? "##mqpopuptabs" : "##mqtabmodes")) {
				if (ImGui::BeginTabItem(text::kDispModeSet, nullptr, tabFlags(ViewMode::ArmorSet))) {
					ImGui::Spacing();
					Hint(text::kDispPickSetHint);
					RenderArmorSetPicker(cellId, ref, a_row.hasSet ? a_row.set : std::nullopt, [](std::function<void()> a_fn) { Post(std::move(a_fn)); });
					ImGui::EndTabItem();
				}
				if (ImGui::BeginTabItem(text::kDispModeCategory, nullptr, tabFlags(ViewMode::Auto))) {
					ImGui::Spacing();
					Hint(text::kMqAutoHint);
					if (actual != ViewMode::Auto) {
						if (ImGui::Button(text::kMqUseAuto)) {
							Post([cellId, ref]() { Controller::Get().ClearMannequinMode(cellId, ref); });
						}
						Tooltip(text::kMqUseAutoTip);
						ImGui::Spacing();
					}
					RenderCategories(a_snap, a_row);
					ImGui::EndTabItem();
				}
				if (ImGui::BeginTabItem(text::kMqModeCustom, nullptr, tabFlags(ViewMode::Custom))) {
					ImGui::Spacing();
					Hint(text::kMqCustomHint);
					if (a_row.only && !a_row.madeFor.empty()) {
						for (const auto& piece : a_row.madeFor) {
							ImGui::Bullet();
							Text(piece);
						}
					} else {
						Disabled(text::kMqCustomEmpty);
					}
					ImGui::EndTabItem();
				}
				ImGui::EndTabBar();
			}
			a_pendingTab.reset();
		}
	}

	void FocusMannequinWindow(std::uint32_t a_cellId, const core::FormRef& a_mannequin)
	{
		{
			std::scoped_lock lock(g_popupFocus.lock);
			++g_popupFocus.serial;
			g_popupFocus.cellId = a_cellId;
			g_popupFocus.ref = a_mannequin;
		}
		PanelModel::Get().ClearStatus();
		DisplaysModel::Get().RequestRefresh(true);
		ArmorSetsModel::Get().RequestRefresh(true);
	}

	void __stdcall RenderMannequinWindow()
	{
		PanelModel::Get().MarkRendered(Page::Displays);
		DisplaysModel::Get().RequestRefresh();

		if (auto* viewport = ImGui::GetMainViewport()) {
			const ImGui::ImVec2 center{ viewport->Pos.x + viewport->Size.x * 0.5f, viewport->Pos.y + viewport->Size.y * 0.5f };
			ImGui::SetNextWindowPos(center, ImGui::ImGuiCond_Appearing, ImGui::ImVec2{ 0.5f, 0.5f });
			const ImGui::ImVec2 maxSize{ viewport->Size.x * 0.85f, viewport->Size.y * 0.8f };
			ImGui::SetNextWindowSize(ImGui::ImVec2{ std::min(640.0f, maxSize.x), std::min(540.0f, maxSize.y) }, ImGui::ImGuiCond_Appearing);
			ImGui::SetNextWindowSizeConstraints(ImGui::ImVec2{ 420.0f, 320.0f }, maxSize);
		}

		bool open = true;
		if (ImGui::Begin(text::kMannequinWindowTitle, &open, ImGui::ImGuiWindowFlags_NoCollapse)) {
			if (ImGui::Button(text::kClose)) {
				open = false;
			}
			ImGui::SameLine();
			Disabled(text::kCloseKey);
			if (ImGui::IsKeyPressed(ImGui::ImGuiKey_Escape, false)) {
				open = false;
			}

			std::uint64_t                serial = 0;
			std::optional<core::FormRef> focusRef;
			{
				std::scoped_lock lock(g_popupFocus.lock);
				serial = g_popupFocus.serial;
				focusRef = g_popupFocus.ref;
			}

			const auto snap = DisplaysModel::Get().Snapshot();
			if (!snap || !focusRef) {
				Disabled(text::kLoading);
			} else if (!snap->inHome) {
				Disabled(text::kDispNotInHome);
			} else {
				const auto it = std::ranges::find(snap->rows, *focusRef, &DisplayRow::ref);
				if (it == snap->rows.end()) {
					Disabled(text::kLoading);
					DisplaysModel::Get().RequestRefresh(true, true);
				} else {
					if (g_popupState.seenSerial != serial) {
						g_popupState.seenSerial = serial;
						g_popupState.pendingTab = ActualModeOf(*it);
					}
					ImGui::Separator();
					Colored(kAccent, it->area.empty() ? it->name : std::format(text::kNameDetail, it->name, it->area));
					Tooltip(it->refText);
					StatusLine(PanelModel::Get().Status(Page::Displays), PanelModel::Get().StatusIsError());
					if (ImGui::BeginChild("##mqpopupbody")) {
						const bool canEdit = snap->enabled && !snap->broken;
						RenderMannequinEditor(*snap, *it, canEdit, g_popupState.pendingTab, true);
					}
					ImGui::EndChild();
				}
			}
		}
		ImGui::End();
		if (!open) {
			CloseMannequinWindow();
		}
	}

	void RenderMannequinsTab(const DisplaysSnapshot& a_snap, bool a_canEdit)
	{
		if (a_snap.cellId != g_tabState.cellId) {
			g_tabState.cellId = a_snap.cellId;
			g_tabState.selected.reset();
			g_tabState.aimedSeen.reset();
			g_tabState.pendingTab.reset();
			g_tabState.confirm.clear();
		}

		std::vector<std::size_t> indices;
		for (std::size_t i = 0; i < a_snap.rows.size(); ++i) {
			if (a_snap.rows[i].mannequin) {
				indices.push_back(i);
			}
		}
		if (indices.empty()) {
			Disabled(text::kMqNone);
			return;
		}

		Hint(text::kMqIntro);

		const std::optional<core::FormRef> aimedRef =
			a_snap.aimedRow && *a_snap.aimedRow < a_snap.rows.size() && a_snap.rows[*a_snap.aimedRow].mannequin ? std::optional{ a_snap.rows[*a_snap.aimedRow].ref } : std::nullopt;
		if (aimedRef && !g_tabState.selected && g_tabState.aimedSeen != aimedRef) {
			g_tabState.selected = aimedRef;
		}
		if (!g_tabState.selected) {
			g_tabState.selected = a_snap.rows[indices.front()].ref;
		}

		const int cols = a_snap.multiCell ? 4 : 3;
		if (ImGui::BeginTable("##mannequins", cols, kScrollTableFlags, ImGui::ImVec2{ 0.0f, TableHeight(indices.size(), 8) })) {
			ImGui::TableSetupScrollFreeze(0, 1);
			ImGui::TableSetupColumn(text::kColDisplay, ImGui::ImGuiTableColumnFlags_WidthStretch, a_snap.multiCell ? 0.24f : 0.28f);
			if (a_snap.multiCell) {
				ImGui::TableSetupColumn(text::kColArea, ImGui::ImGuiTableColumnFlags_WidthStretch, 0.16f);
			}
			ImGui::TableSetupColumn(text::kMqColMode, ImGui::ImGuiTableColumnFlags_WidthStretch, 0.28f);
			ImGui::TableSetupColumn(text::kColHolds, ImGui::ImGuiTableColumnFlags_WidthStretch, a_snap.multiCell ? 0.32f : 0.44f);
			ImGui::TableHeadersRow();

			for (const auto idx : indices) {
				const auto& row = a_snap.rows[idx];
				const bool  aimed = aimedRef && row.ref == *aimedRef;
				const bool  selected = g_tabState.selected && *g_tabState.selected == row.ref;
				ImGui::PushID(row.refText.c_str());
				ImGui::TableNextRow();
				ImGui::TableNextColumn();
				const auto label = aimed ? std::format("{} {}", row.name, text::kStatusAimed) : row.name;
				if (ImGui::Selectable(label.c_str(), selected, ImGui::ImGuiSelectableFlags_SpanAllColumns)) {
					g_tabState.selected = row.ref;
					g_tabState.pendingTab = ActualModeOf(row);
				}
				Tooltip(row.refText);
				if (aimed && g_tabState.aimedSeen != row.ref) {
					ImGui::SetScrollHereY();
					g_tabState.aimedSeen = row.ref;
				}
				if (a_snap.multiCell) {
					ImGui::TableNextColumn();
					row.area.empty() ? Disabled(text::kNone) : Text(row.area);
				}
				ImGui::TableNextColumn();
				const auto modeStr = ModeLabelOf(row);
				if (!row.used) {
					Disabled(modeStr);
				} else if (row.hasSet || (row.only && !row.madeFor.empty())) {
					Colored(kGreen, modeStr);
				} else {
					Text(modeStr);
				}
				ImGui::TableNextColumn();
				row.holdsText.empty() ? Disabled(text::kDispEmpty) : Text(row.holdsText);
				ImGui::PopID();
			}
			ImGui::EndTable();
		}

		if (a_canEdit) {
			for (const auto& k : a_snap.kinds) {
				if (k.kind == core::DisplayKind::Mannequin && k.unlisted > 0) {
					auto question = std::format(text::kDispConfirmUseAll, k.unlisted, k.plural);
					if (k.ignored > 0) {
						question += ' ' + std::format(text::kDispIgnoredStayOff, k.ignored);
					}
					if (widgets::ConfirmButton(g_tabState.confirm, std::format(text::kDispUseAll, k.unlisted, k.plural), "useall-mq", question, false, text::kDispUseAllTip)) {
						Post([cellId = a_snap.cellId, refs = k.unlistedRefs]() { Controller::Get().UseDisplays(cellId, refs); });
					}
				}
			}
		}

		if (g_tabState.selected) {
			const auto it = std::ranges::find(a_snap.rows, *g_tabState.selected, &DisplayRow::ref);
			if (it != a_snap.rows.end() && it->mannequin) {
				RenderMannequinEditor(a_snap, *it, a_canEdit, g_tabState.pendingTab, false);
			}
		}
	}
}
