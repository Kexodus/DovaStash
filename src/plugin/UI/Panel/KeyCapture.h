#pragma once

// What else the hotkeys do: the Settings page warns when [Input] iHotkey or iGamepadHotkey is also one of the game's
// gameplay controls ("Activate"). The key is bound anyway (the page's own press-to-bind, app.js KeyBind, sets it).

namespace dova::ui::panel::key_capture
{
	enum class Target : int
	{
		Keyboard = 1,  // [Input] iHotkey: keyboard scan codes and mouse buttons
		Gamepad = 2    // [Input] iGamepadHotkey: SKSE gamepad codes 266-281
	};

	// Main thread (ControlMap): works out the clashes of the hotkeys as set now, so the warning also shows after a
	// restart. Called with every global snapshot.
	void RefreshClashes(std::int32_t a_hotkey, std::int32_t a_gamepad);
	// Any thread: the game's gameplay control the key bound to `a_target` also has, as RefreshClashes last worked it
	// out for `a_code`; "" when none.
	[[nodiscard]] std::string Clash(Target a_target, std::int32_t a_code);
}
