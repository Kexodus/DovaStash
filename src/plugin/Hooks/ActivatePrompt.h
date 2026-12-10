#pragma once

// Activate prompt decoration (DESIGN §10.3): "Chest" becomes "Chest (Weapons, Armor)" for managed
// containers in an enabled home, or shows the categories as an interaction-icon mod's glyphs (UI/PromptLabel.h).
// A vtable hook on TESObjectCONT::GetActivateText (vfunc 0x4C) edits only the displayed string. Nothing is written
// to the reference or the save, so uninstalling leaves no trace. Drawn by the vanilla HUD: the player's HUD skin
// and fonts apply, VR included.

namespace dova::hooks
{
	// kDataLoaded, after the Store. Always installs; [Integrations] bActivatePrompt and iPromptIcons are read on every
	// call (live). Loads the prompt icons (ui::LoadPromptIcons).
	void InstallActivatePrompt();
}
