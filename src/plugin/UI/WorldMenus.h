#pragma once

// Shared in-world menu model (UIExtensions lists and native message boxes).
//
// WorldMenuUI builds every in-world menu once (setup prompt, home/master menu, Advanced, container menu,
// Container setup, Retrieve, Browse, category pickers, learned items) and hands a WorldMenu to the
// concrete renderer (ListUI or MessageBoxUI). Both surfaces therefore stay in sync with one codebase.

#include "UI/IStashUI.h"

namespace dova::ui
{
	struct WorldItem
	{
		std::string           text;     // label in ListUI (and in MessageBoxUI when boxText is empty)
		std::string           boxText;  // optional shorter label in MessageBoxUI (whose body already has context)
		std::function<void()> action;   // nullptr = does nothing when chosen
		core::IconRef         icon;     // left of the text in ListUI when supported
		bool                  toggle{ false };  // flips something this menu shows (in-place update in ListUI; reopen same page in MessageBoxUI)
		std::string           group;    // optional grouping key for long MessageBoxUI lists (Browse containers)

		[[nodiscard]] const std::string& BoxLabel() const noexcept { return boxText.empty() ? text : boxText; }
	};

	struct WorldMenu
	{
		std::string           title;  // ListUI header ("-- <title> --")
		std::string           body;   // MessageBoxUI body ("Dova Stash: ...")
		std::vector<WorldItem> items;
		std::function<void()> onBack;
		// Menus with toggles: rebuilds the menu from current state after a toggle runs.
		std::function<std::shared_ptr<const WorldMenu>()> rebuild;
		// MessageBoxUI groups items by `WorldItem::group` when longer than 3 pages (Browse containers).
		bool groupWhenLong{ false };
	};

	class WorldMenuUI : public IStashUI
	{
	public:
		WorldMenuUI(std::shared_ptr<IStashUI> a_panel, std::shared_ptr<IStashUI> a_fallback = {});

		void OpenSetupPrompt(home::Home& a_home, RE::TESObjectREFR* a_container) override;
		void OpenMasterMenu(home::Home& a_home, RE::TESObjectREFR* a_master) override;
		void OpenContainerMenu(home::Home& a_home, RE::TESObjectREFR* a_container) override;
		void Notify(std::string_view a_message, bool a_failed = false) override;
		void OnHomeChanged() override;

	protected:
		// Renders `a_menu`. Returns false if the menu could not open (ListUI falls back to _fallback on top-level
		// menus, or notifies "close the open menu first" on sub-menus).
		virtual bool Present(std::shared_ptr<const WorldMenu> a_menu, bool a_topLevel, std::size_t a_page = 0) = 0;
		// False when a top-level hotkey press should be ignored (e.g. a UIExtensions list is already opening).
		[[nodiscard]] virtual bool CanOpenTopLevel() const { return true; }

		void OpenAdvanced(RE::FormID a_cellId);
		void OpenRetrieve(RE::FormID a_cellId);
		void OpenRetrieveGroup(RE::FormID a_cellId, const std::string& a_root);
		void OpenBrowse(RE::FormID a_cellId);
		void OpenContainerSetup(RE::FormID a_cellId, const core::FormRef& a_container);
		void OpenAssignGroups(RE::FormID a_cellId, const core::FormRef& a_container, std::size_t a_page = 0);
		void OpenAssignGroup(RE::FormID a_cellId, const core::FormRef& a_container, const std::string& a_root, std::size_t a_rootPage, std::size_t a_page = 0);
		void OpenLearned(RE::FormID a_cellId, const core::FormRef& a_container, std::size_t a_page = 0);
		void OpenRename(RE::FormID a_cellId, const core::FormRef& a_container);
		void OpenEditor(RE::FormID a_cellId, std::optional<core::FormRef> a_container);
		void ReopenMaster(RE::FormID a_cellId);
		void ReopenContainer(RE::FormID a_cellId, const core::FormRef& a_container);

		static void Confirm(std::string a_question, std::function<void()> a_onYes, std::function<void()> a_onNo = {});

		std::shared_ptr<IStashUI> _panel;
		std::shared_ptr<IStashUI> _fallback;
	};
}
