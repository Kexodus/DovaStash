#pragma once

// Dedicated Mannequins UI component:
// - RenderMannequinsTab: embedded inside the Displays page (Mannequins | Racks, Shelves & Plaques).
// - RenderMannequinWindow: focused floating SKSE Menu Framework window popped directly on K at a mannequin.

#include "UI/Panel/DisplaysModel.h"

namespace dova::ui::panel
{
	// Main thread: focus the floating mannequin window on `a_mannequin` and trigger immediate snapshot refreshes.
	void FocusMannequinWindow(std::uint32_t a_cellId, const core::FormRef& a_mannequin);

	// Render thread: SKSE Menu Framework AddWindow callback for the floating mannequin popup.
	void __stdcall RenderMannequinWindow();

	// Render thread: the Mannequins tab inside the Displays page.
	void RenderMannequinsTab(const DisplaysSnapshot& a_snap, bool a_canEdit);
}
