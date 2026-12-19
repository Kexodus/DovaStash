#pragma once

// Floating container icons (DESIGN §10.3). While the player is in an enabled home, each nearby managed
// container gets its icon drawn above it on the HUD.
//
// No art of ours: the icon is the player's own (core::IconRef from icons::ForContainer: I4 rules and
// icon packs when installed, else SkyUI's icon SWF). We create empty movie clips on the vanilla HUD
// movie, loadMovie() the icon SWF into them and gotoAndStop() the label: the same thing SkyUI does for
// inventory icons. Skin-agnostic: nothing depends on how the HUD is skinned. Two images are ours, as the user asked:
// the master's logo (icons::MasterIcon) and a marked display's kind (SetMarked, icons::ForDisplayMark), the game having
// no icon for a weapon rack or a mannequin.
//
// Driven from a vtable hook on HUDMenu::AdvanceMovie (main thread, once per frame). Not on VR.

namespace dova::ui::overlay
{
	// kDataLoaded. No-op on VR. [Overlay] settings are read every frame (live changes).
	void Install();
	// kPreLoadGame / kNewGame: clears marked displays and per-session caches. Any thread.
	void Reset();

	// Marks a display so the player can find it (the Displays tab's "Mark in the world"): its kind's icon (MarkIconKey,
	// icons::ForDisplayMark: the rack, mannequin, plaque, case or bookshelf the page shows beside the switch) floats over
	// it at full size wherever it is loaded, with no range, sight or icon limit, and whether or not the container icons
	// are on. Without that image, the player's icon for what it holds (its first category's, else its kind's). For this
	// game session; any thread.
	void SetMarked(const core::FormRef& a_display, bool a_on);
	[[nodiscard]] bool IsMarked(const core::FormRef& a_display);
	// Which kind's icon a display's mark floats, as the page's KIND_ICONS key (a display row's `markIcon`): a slot of a
	// glass display case floats the case's (over its lid), anything else its own kind's.
	[[nodiscard]] std::string_view MarkIconKey(core::DisplayKind a_kind, bool a_inCase) noexcept;
}
