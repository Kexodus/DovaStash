#pragma once

// Activate prompt decoration (DESIGN §10.3): "Chest" becomes "Chest (Weapons, Armor)" for managed
// containers in an enabled home: plain text on the name's line, so an interaction-icon mod's own lines (Oblivion
// Interaction Icons: its glyph above, "Empty" below) stay as it wrote them. A vtable hook on
// TESObjectCONT::GetActivateText (vfunc 0x4C) edits only the displayed string. Nothing is written to the reference or
// the save, so uninstalling leaves no trace. Drawn by the vanilla HUD: the player's HUD skin and fonts apply, VR
// included.

namespace dova::hooks
{
	// kDataLoaded, after the Store. Always installs; [Integrations] bActivatePrompt is read on every call (live).
	void InstallActivatePrompt();
}
