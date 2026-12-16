#pragma once

// Typing Mode (Nexus 164851, QTR; sources github.com/vinymayan/0_Type-Mode and Type-Mode), a soft dependency with no
// API (DESIGN §11.3). Its two DLLs hook the call in BSInputDeviceManager::PollInputDevices that hands each frame's
// input events to their sinks, the call hotkey mods (Wheeler, SKSE Menu Framework, dMenu...) hook too:
// aaaa_TypeMode.dll first, keeping the game's function, zzzz_TypeMode.dll last (at the first game load). While Typing
// Mode is on (its key, a message box, or a menu named in its list is open), zzzz calls the game's function directly,
// so every hook in between is skipped; input sinks, Dova Stash's included, still get the events.
//   - Dova Stash's keys wait while it is on: Dova Stash hooks the same call in between (the input handler does, at
//     kDataLoaded: input::DispatchHooked), and HoldsKeys() is true for the events of a frame that skipped it.
//   - Typing Mode knows when Dova Stash is typing: while a text field on the page has the keys, the page says so
//     (`typing`) and the empty menu kMenuName is open; Typing Mode holds the other mods' keys for it once the player
//     adds that name to its list (Menu Input Exceptions).
// Typing Mode never holds input sinks (the game's controls, many mods' hotkeys): while the page has the keys, Dova
// Stash holds those itself, Typing Mode or not (input::RegisterInputSink, the page's keys).
// Without Typing Mode (and on VR) nothing is registered or opened.

namespace dova::integrations::typingmode
{
	inline constexpr std::string_view kMenuName = "DovaStash_Typing";

	// kDataLoaded: after aaaa_TypeMode.dll hooked (at its load), before zzzz_TypeMode.dll does. Logs once at debug when
	// Typing Mode is found.
	void Init();
	// Main thread, inside the input dispatch (an input sink, MenuControls or PlayerControls): Typing Mode holds hotkeys
	// for this frame's events. Logs a change at debug.
	[[nodiscard]] bool HoldsKeys();
	// Main thread: a Dova Stash text field has the keys, or no longer has them. Opens or closes kMenuName.
	void SetTyping(bool a_typing);
}
