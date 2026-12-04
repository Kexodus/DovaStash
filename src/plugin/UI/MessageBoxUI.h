#pragma once

// Native MessageBox implementation of WorldMenuUI (DESIGN §10.1): the fallback and the VR path.
// Menus are chains of message boxes; long lists are paginated ("More..." / "Back").

#include "UI/WorldMenus.h"

namespace dova::ui
{
	class MessageBoxUI final : public WorldMenuUI
	{
	public:
		explicit MessageBoxUI(std::shared_ptr<IStashUI> a_panel = {}, bool a_mannequinPopup = false) :
			WorldMenuUI(std::move(a_panel)),
			_mannequinPopup(a_mannequinPopup)
		{}

		void OpenDisplayMenu(const DisplayMenu& a_menu) override;

	protected:
		bool Present(std::shared_ptr<const WorldMenu> a_menu, bool a_topLevel, std::size_t a_page = 0) override;

	private:
		bool _mannequinPopup{ false };
	};
}
