#include "UI/Panel/PanelInternal.h"

#include "Controller.h"
#include "Input/InputHandler.h"
#include "UI/Panel/KeyCapture.h"
#include "UI/Panel/PanelModel.h"
#include "UI/Panel/Strings.h"

#include <dova/core/CraftingStorage.h>

// The vendored header uses std::filesystem without including it and includes <windows.h>
// (WIN32_LEAN_AND_MEAN / NOMINMAX come from CMake). Keep it the last include of this file.
#include <filesystem>

#include <SKSEMenuFramework.h>

#include "UI/Panel/Widgets.h"  // needs ImGuiMCP from the header above

// RENDER THREAD ONLY: Settings page (General, HUD & Integrations, Default keep rules, Troubleshooting).

namespace dova::ui::panel
{
	namespace
	{
		namespace ImGui = ImGuiMCP;
		using namespace widgets;

		struct SettingsDraft
		{
			std::optional<Settings::Values> draft;
			std::optional<Settings::Values> seen;
			std::string                     confirm;
		};
		SettingsDraft g_settings;

		struct GlobalKeepState
		{
			bool                  loaded{ false };
			bool                  dirty{ false };
			std::string           loadedJson;
			core::KeepConfig      draft;
			std::array<char, 128> addAlways{};
			std::array<char, 128> addNever{};
		};
		GlobalKeepState g_globalKeep;

		void ApplySettings(const Settings::Values& a_values)
		{
			Do([a_values]() {
				Controller::Get().ApplySettings(a_values);
				PanelModel::Get().BuildGlobal();
			});
		}

		void Help(std::string_view a_text, std::string_view a_iniKey)
		{
			if (ImGui::IsItemHovered(ImGui::ImGuiHoveredFlags_AllowWhenDisabled)) {
				const auto tip = std::format(text::kIniKeyTip, a_text, a_iniKey);
				ImGui::SetTooltip("%s", tip.c_str());
			}
		}

		void Unavailable(std::string_view a_why)
		{
			ImGui::Indent();
			Disabled(std::string(a_why));
			ImGui::Unindent();
		}

		bool Released()
		{
			return ImGui::IsItemDeactivatedAfterEdit();
		}

		bool IndexCombo(const char* a_label, std::int32_t& a_value, std::span<const char* const> a_names)
		{
			int  index = std::clamp<int>(a_value, 0, static_cast<int>(a_names.size()) - 1);
			bool changed = ImGui::Combo(a_label, &index, a_names.data(), static_cast<int>(a_names.size()));
			if (changed) {
				a_value = index;
			}
			return changed;
		}

		bool KeyBind(const char* a_label, std::int32_t& a_code, key_capture::Target a_target, bool a_allowOff, std::string_view a_tip, std::string_view a_iniKey)
		{
			ImGui::PushID(a_label);
			bool changed = false;
			if (const auto code = key_capture::TakeResult(a_target)) {
				changed = *code != a_code;
				a_code = *code;
			}
			const bool waiting = key_capture::Waiting() == a_target;
			if (waiting) {
				key_capture::KeepAlive();
			}
			const bool  showClear = a_allowOff && !waiting && a_code != Settings::kNoKey;
			const auto* style = ImGui::GetStyle();
			float       width = ImGui::CalcItemWidth();
			if (showClear) {
				width -= ImGui::CalcTextSize(text::kSetKeyClear).x + style->FramePadding.x * 2.0f + style->ItemSpacing.x;
			}
			if (waiting) {
				const auto label = std::format("{}###bind", a_target == key_capture::Target::Gamepad ? text::kSetKeyWaitButton : text::kSetKeyWaitKey);
				ImGui::PushStyleColor(ImGui::ImGuiCol_Text, kYellow);
				const bool cancel = ImGui::Button(label.c_str(), ImGui::ImVec2{ width, 0.0f });
				ImGui::PopStyleColor();
				Tooltip(text::kSetKeyWaitTip);
				if (cancel) {
					key_capture::Cancel();
				}
			} else {
				const auto name = a_code == Settings::kNoKey ? std::string(text::kSetKeyOff) : input::KeyName(a_code);
				if (ImGui::Button(std::format("{}###bind", name).c_str(), ImGui::ImVec2{ width, 0.0f })) {
					key_capture::Begin(a_target);
				}
				Help(a_tip, a_iniKey);
			}
			if (showClear) {
				ImGui::SameLine();
				if (ImGui::Button(text::kSetKeyClear)) {
					a_code = Settings::kNoKey;
					changed = true;
				}
				Help(text::kSetKeyClearTip, a_iniKey);
			}
			ImGui::SameLine(0.0f, style->ItemInnerSpacing.x);
			ImGui::TextUnformatted(a_label);
			Help(a_tip, a_iniKey);
			if (const auto clash = a_code == Settings::kNoKey ? std::string{} : key_capture::Clash(a_target, a_code); !clash.empty()) {
				Colored(kYellow, std::format(text::kSetKeyClash, input::KeyName(a_code), clash));
			}
			ImGui::PopID();
			return changed;
		}

		void RenderGlobalKeep(const GlobalSnapshot& a_global)
		{
			const auto home = PanelModel::Get().Home();
			if (!home || !home->categories) {
				Disabled(text::kLoading);
				PanelModel::Get().RequestRefresh(Refresh::Light);
				return;
			}
			auto& st = g_globalKeep;
			if (!st.loaded || (!st.dirty && st.loadedJson != a_global.globalKeepJson)) {
				st.draft = a_global.globalKeep;
				st.loadedJson = a_global.globalKeepJson;
				st.dirty = false;
				st.loaded = true;
			}
			Hint(text::kKeepGlobalIntro);
			ImGui::PushID("globalkeep");
			KeepRulesBody(st.draft, st.dirty, st.addAlways, st.addNever, *home->categories, home->inventory, home->keepNames);
			switch (DraftButtons(st.dirty, AnyQuotaWithoutSelector(st.draft))) {
			case DraftAction::Save:
				Do([keep = st.draft]() {
					Controller::Get().SetGlobalKeep(keep);
					PanelModel::Get().BuildGlobal();
				});
				st.dirty = false;
				break;
			case DraftAction::Revert:
				st.loaded = false;
				ClearKeepInvalid();
				break;
			default:
				break;
			}
			ImGui::PopID();
		}

		template <class F>
		void SettingsTab(const char* a_label, F&& a_body)
		{
			if (ImGui::BeginTabItem(a_label)) {
				if (ImGui::BeginChild("##settingstab")) {
					a_body();
				}
				ImGui::EndChild();
				ImGui::EndTabItem();
			}
		}
	}

	void __stdcall RenderSettingsPage()
	{
		PanelModel::Get().MarkRendered(Page::Settings);
		const auto global = PanelModel::Get().Global();
		if (!global) {
			Disabled(text::kLoading);
			return;
		}
		if (!g_settings.seen || !(*g_settings.seen == global->settings)) {
			g_settings.seen = global->settings;
			g_settings.draft = global->settings;
		}
		auto& v = *g_settings.draft;
		bool  apply = false;

		Hint(text::kSettingsNote);
		StatusLine(PanelModel::Get().Status(Page::Settings), PanelModel::Get().StatusIsError());

		if (ImGui::BeginTabBar("##DovaStashSettingsTabs")) {
			SettingsTab(text::kSetTabGeneral, [&]() {
				ImGui::SeparatorText(text::kSetHotkeyHeader);
				apply |= KeyBind(text::kSetHotkey, v.input.hotkey, key_capture::Target::Keyboard, false, text::kSetHotkeyTip, "[Input] iHotkey");
				apply |= KeyBind(text::kSetGamepad, v.input.gamepadHotkey, key_capture::Target::Gamepad, true, text::kSetGamepadTip, "[Input] iGamepadHotkey");

				ImGui::SeparatorText(text::kSetMenusHeader);
				{
					// iMode 3 (legacy "always UIExtensions") behaves like 0 (Auto); iMode 4 (Prisma UI) is the 4th choice.
					static constexpr std::array kModes{ text::kSetModeAuto, text::kSetModeMessageBoxes, text::kSetModePanel, text::kSetModePrisma };
					std::int32_t                displayMode = v.ui.mode == 3 ? 0 : v.ui.mode == 4 ? 3 : v.ui.mode;
					if (IndexCombo(text::kSetMode, displayMode, kModes)) {
						v.ui.mode = displayMode == 3 ? 4 : displayMode;
						apply = true;
					}
					Help(text::kSetModeTip, "[UI] iMode");
				}
				ImGui::BeginDisabled(!global->uiExtensions);
				apply |= ImGui::Checkbox(text::kSetCenter, &v.ui.centerMenus);
				Help(text::kSetCenterTip, "[UI] bCenterMenus");
				ImGui::EndDisabled();
				if (!global->uiExtensions) {
					Unavailable(global->isVR ? text::kSetNoUIExtensionsVR : text::kSetNoUIExtensions);
				}

				ImGui::SeparatorText(text::kSetTemplatesHeader);
				apply |= ImGui::Checkbox(text::kSetAutoEnable, &v.templates.autoEnable);
				Help(text::kSetAutoEnableTip, "[General] bAutoEnableTemplates");

				ImGui::SeparatorText(text::kSetSortingHeader);
				apply |= ImGui::Checkbox(text::kSetSortOnArrival, &v.sorting.sortOnArrival);
				Help(text::kSetSortOnArrivalTip, "[Sorting] bSortOnArrival");
				apply |= ImGui::Checkbox(text::kSetSortOnClose, &v.sorting.distributeOnMasterClose);
				Help(text::kSetSortOnCloseTip, "[Sorting] bDistributeOnMasterClose");
				apply |= ImGui::Checkbox(text::kSetRestock, &v.sorting.restockAfterDeposit);
				Help(text::kSetRestockTip, "[Sorting] bRestockAfterDeposit");
				{
					const std::array<const char*, 3> kFillModes{ text::kSetFillOff, text::kSetFillUniques, text::kSetFillAll };
					apply |= IndexCombo(text::kSetFillDisplays, v.sorting.fillDisplays, kFillModes);
					Help(text::kSetFillDisplaysTip, "[Sorting] iFillDisplays");
				}

				ImGui::SeparatorText(text::kSetLearningHeader);
				apply |= ImGui::Checkbox(text::kSetLearn, &v.sorting.learn);
				Help(text::kSetLearnTip, "[Sorting] bLearn");
				ImGui::BeginDisabled(!v.sorting.learn);
				ImGui::Indent();
				ImGui::SliderInt(text::kSetSuggest, &v.sorting.suggestCategoryAfter, 0, 20, v.sorting.suggestCategoryAfter == 0 ? text::kSetSuggestNever : text::kSetSuggestFormat);
				apply |= Released();
				Help(text::kSetSuggestTip, "[Sorting] iSuggestCategoryAfter");
				ImGui::SliderInt(text::kSetUndo, &v.sorting.learnUndoSeconds, 0, 30, v.sorting.learnUndoSeconds == 0 ? text::kSetUndoOff : text::kSetUndoFormat);
				apply |= Released();
				Help(text::kSetUndoTip, "[Sorting] iLearnUndoSeconds");
				ImGui::Unindent();
				ImGui::EndDisabled();

				ImGui::SeparatorText(text::kSetCraftingHeader);
				{
					const auto autoLabel = v.sorting.craftingSupply == 0 && !global->craftingMode.empty() ? std::format(text::kSetCraftAutoNow, global->craftingMode) :
					                                                                                         std::string(text::kSetCraftAuto);
					const std::array<const char*, 4> kSupply{ autoLabel.c_str(), text::kSetCraftOff, text::kSetCraftMove, text::kSetCraftStorage };
					apply |= IndexCombo(text::kSetCrafting, v.sorting.craftingSupply, kSupply);
					Help(text::kSetCraftingTip, "[Sorting] iCraftingSupply");
					const std::array<const char*, 4> kSupplyHint{ text::kSetCraftAutoHint, text::kSetCraftOffHint, text::kSetCraftMoveHint, text::kSetCraftStorageHint };
					Hint(kSupplyHint[static_cast<std::size_t>(std::clamp(v.sorting.craftingSupply, 0, 3))]);
					if (!global->craftingWhy.empty()) {
						Unavailable(std::format(text::kSetCraftNow, global->craftingMode, global->craftingWhy));
					}
				}
				ImGui::BeginDisabled(global->craftingMode == core::crafting::SupplyModeName(core::crafting::SupplyMode::Off));
				ImGui::Indent();
				apply |= ImGui::Checkbox(text::kSetCraftingGear, &v.sorting.craftingSupplyGear);
				Help(text::kSetCraftingGearTip, "[Sorting] bCraftingSupplyGear");
				ImGui::Unindent();
				ImGui::EndDisabled();

				ImGui::SeparatorText(text::kSetSellHeader);
				ImGui::SliderInt(text::kSetSellPrice, &v.selling.pricePercent, 10, 200, text::kSetSellPriceFormat);
				apply |= Released();
				Help(text::kSetSellPriceTip, "[Selling] iSellPricePercent");
				ImGui::SliderInt(text::kSetAutoSell, &v.selling.autoSellHours, 0, 168, v.selling.autoSellHours == 0 ? text::kSetAutoSellOff : text::kSetAutoSellFormat);
				apply |= Released();
				Help(text::kSetAutoSellTip, "[Selling] iAutoSellHours");
			});

			SettingsTab(text::kSetTabHud, [&]() {
				ImGui::SeparatorText(text::kSetQuickLootHeader);
				ImGui::BeginDisabled(!global->quickLootReady);
				apply |= ImGui::Checkbox(text::kSetQuickLoot, &v.integrations.quickLoot);
				Help(text::kSetQuickLootTip, "[Integrations] bQuickLoot");
				ImGui::BeginDisabled(!v.integrations.quickLoot);
				ImGui::Indent();
				apply |= ImGui::Checkbox(text::kSetItemTags, &v.integrations.quickLootItemTags);
				Help(text::kSetItemTagsTip, "[Integrations] bQuickLootItemTags");
				apply |= ImGui::Checkbox(text::kSetQuickLootIcons, &v.integrations.quickLootIcons);
				Help(text::kSetQuickLootIconsTip, "[Integrations] bQuickLootIcons");
				ImGui::Unindent();
				ImGui::EndDisabled();
				ImGui::EndDisabled();
				if (!global->quickLootReady) {
					Unavailable(text::kSetNoQuickLoot);
				}

				ImGui::SeparatorText(text::kSetWorldHeader);
				apply |= ImGui::Checkbox(text::kSetPrompt, &v.integrations.activatePrompt);
				Help(text::kSetPromptTip, "[Integrations] bActivatePrompt");
				ImGui::BeginDisabled(global->isVR);
				apply |= ImGui::Checkbox(text::kSetOverlay, &v.overlay.enabled);
				Help(text::kSetOverlayTip, "[Overlay] bEnabled");
				ImGui::BeginDisabled(!v.overlay.enabled);
				ImGui::Indent();
				apply |= ImGui::Checkbox(text::kSetLineOfSight, &v.overlay.requireLineOfSight);
				Help(text::kSetLineOfSightTip, "[Overlay] bRequireLineOfSight");
				ImGui::SliderFloat(text::kSetRange, &v.overlay.radius, 100.0f, 5000.0f, text::kSetRangeFormat);
				apply |= Released();
				Help(text::kSetRangeTip, "[Overlay] fRadius");
				ImGui::SliderInt(text::kSetMaxIcons, &v.overlay.maxIcons, 1, 32);
				apply |= Released();
				Help(text::kSetMaxIconsTip, "[Overlay] iMaxIcons");
				ImGui::SliderFloat(text::kSetIconSize, &v.overlay.iconSize, 8.0f, 128.0f, text::kSetIconSizeFormat);
				apply |= Released();
				Help(text::kSetIconSizeTip, "[Overlay] fIconSize");
				ImGui::Unindent();
				ImGui::EndDisabled();
				ImGui::EndDisabled();
				if (global->isVR) {
					Unavailable(text::kSetNoOverlayVR);
				}
			});

			SettingsTab(text::kSetTabKeep, [&]() { RenderGlobalKeep(*global); });

			SettingsTab(text::kSetTabTroubleshoot, [&]() {
				ImGui::SeparatorText(text::kSetLogHeader);
				static constexpr std::array kLevels{ text::kSetLogTrace, text::kSetLogDebug, text::kSetLogInfo, text::kSetLogWarnings, text::kSetLogErrors,
					text::kSetLogCritical, text::kSetLogOff };
				apply |= IndexCombo(text::kSetLogLevel, v.general.logLevel, kLevels);
				Help(text::kSetLogLevelTip, "[General] iLogLevel");

				ImGui::SeparatorText(text::kSetResetHeader);
				if (widgets::ConfirmButton(g_settings.confirm, text::kSetReset, "settings-reset", text::kSetConfirmReset, false, text::kSetResetTip)) {
					auto defaults = Settings::Values{};
					defaults.input = v.input;  // never lose the player's hotkey to a reset
					v = defaults;
					apply = true;
				}
			});

			ImGui::EndTabBar();
		}

		if (apply) {
			ApplySettings(v);
		}
	}
}
