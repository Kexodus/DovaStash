#pragma once

// Internal declarations shared between the SKSE Menu Framework panel pages
// (PanelRender.cpp, PanelHome.cpp, PanelSettings.cpp, PanelAbout.cpp).
// RENDER THREAD ONLY (except CloseWindow, which is atomic).

#include "UI/Panel/PanelModel.h"
#include "UI/Panel/Snapshot.h"

#include <array>
#include <functional>
#include <map>
#include <string>

namespace dova::ui::panel
{
	using KeepNames = std::map<std::string, std::string>;
	enum class DraftAction
	{
		None,
		Save,
		Revert
	};

	void __stdcall RenderHomePage();
	void __stdcall RenderSettingsPage();
	void __stdcall RenderAboutPage();

	void        RenderHome();
	void        CloseWindow();
	void        Do(std::function<void()> a_fn, Refresh a_refresh = Refresh::Light);
	DraftAction DraftButtons(bool a_dirty, bool a_invalid);
	bool        AnyQuotaWithoutSelector(const core::KeepConfig& a_keep);
	void        KeepRulesBody(core::KeepConfig& a_draft, bool& a_dirty, std::array<char, 128>& a_addAlways, std::array<char, 128>& a_addNever, const CategoryTree& a_tree,
	            const std::vector<InventoryEntry>& a_items, const KeepNames& a_names);
	void        ClearKeepInvalid();
}
