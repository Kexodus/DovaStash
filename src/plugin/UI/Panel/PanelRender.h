#pragma once

// ImGui side of the Menu Framework panel. PanelRender.cpp (window shells & registration), PanelHome.cpp,
// PanelSettings.cpp, PanelAbout.cpp, DisplaysPage.cpp, MannequinsPage.cpp, ArmorSetPicker.cpp,
// KeyCapture.cpp and MenuFramework.cpp are the only TUs that include SKSEMenuFramework.h.

#include <dova/core/FormRef.h>

namespace dova::ui::panel
{
	// Main thread, kDataLoaded or later (idempotent). Registers the stash window, the floating mannequin
	// popup window, and the "Dova Stash" section pages.
	[[nodiscard]] bool Register();

	// Shows the main stash window (any thread).
	void OpenWindow();

	// Shows the floating contextual mannequin window focused on `a_mannequin` (main thread).
	void OpenMannequinWindow(std::uint32_t a_cellId, const core::FormRef& a_mannequin);

	// Closes the floating mannequin window (any thread).
	void CloseMannequinWindow();
}
