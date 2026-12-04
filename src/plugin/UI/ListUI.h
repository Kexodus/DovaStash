#pragma once

// In-world UI on UIExtensions' list menu (DESIGN §10.3): renders WorldMenuUI specs as plain top-down,
// scrollable lists with optional SkyUI category icons, in-place toggles, and the Dova Stash logo.

#include "UI/WorldMenus.h"

namespace dova::ui
{
	class ListUI final : public WorldMenuUI
	{
	public:
		// `a_panel` is the Menu Framework panel (or null); `a_fallback` is used when a top-level list
		// cannot open (another custom menu is up); `a_mannequinPopup`: use the floating SMF mannequin
		// window when pressing the hotkey at a mannequin (on in Auto mode when SMF is loaded).
		ListUI(std::shared_ptr<IStashUI> a_panel, std::shared_ptr<IStashUI> a_fallback, bool a_mannequinPopup = true);

		void OpenPartOfPrompt(home::Home& a_home, std::string_view a_template) override;
		void OpenDisplayMenu(const DisplayMenu& a_menu) override;
		void OpenArmorSetMenu(const ArmorSetMenu& a_menu) override;

	protected:
		bool               Present(std::shared_ptr<const WorldMenu> a_menu, bool a_topLevel, std::size_t a_page = 0) override;
		[[nodiscard]] bool CanOpenTopLevel() const override;

	private:
		void OpenDisplayCategories(RE::FormID a_cellId, const core::FormRef& a_display, const core::DisplayFit& a_fit, const std::string& a_name);

		bool _mannequinPopup{ true };
	};
}
