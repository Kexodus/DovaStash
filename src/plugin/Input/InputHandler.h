#pragma once

// Hotkey (DESIGN §11): a BSInputDeviceManager sink that watches for the configured keyboard key
// (iHotkey, DirectInput scan code) or gamepad button (iGamepadHotkey, SKSE code 266-281). On a press
// in normal gameplay it enqueues Controller::OnHotkey with the current crosshair target handle.
//
// Ignored while: the game is paused, any menu that pauses / uses the cursor / is modal is open
// (inventory, dialogue, console, message boxes...), text input is active, or the player is not loaded.
// Overlay menus that do neither (HUD, QuickLoot's LootMenu) do not block the hotkey.
//
// Quick keys (DESIGN §11.1): with [Input] iQuickModifier held (the hotkey by default), the keys iQuickDeposit,
// iQuickSortAll, iQuickOpenMaster, iQuickRestock and iQuickSell run Controller::OnQuickKey in a set-up home, under the
// same conditions as the hotkey; the letters C, D, L, H and S open the manager on that tab (Controller::OpenManager).
// iQuickSearch (F) opens the search bar (Controller::OpenSearch) wherever the hotkey works, in a home or not; while the
// page is open the page reads the same chord itself (the manager's search).
// MenuControls' and PlayerControls' ProcessEvent are hooked (vtable) so such a press never reaches the game (K+1 does not
// also use favorite 1); anywhere else the key is left alone. The keyboard hotkey acts on its release: held 0.6 s it
// opens the manager instead, and a quick key pressed while it is held cancels it. Not on VR.
//
// Esc while the Prisma page is open is forwarded to it (Host::Escape): Prisma UI's focus menu keeps it from the page.
// While Typing Mode holds the hotkey mods' keys (Integrations/TypingMode.h), the hotkey and quick keys wait; Esc still
// reaches the page.
//
// TODO(M4): hold-to-highlight managed containers (effect shaders, DESIGN §10.2).
// TODO(VR): sneak + activate on a container (vtable hook on activation, DESIGN §11) — VR has no
//           keyboard and no crosshair event; needs a VR tester.

namespace dova::input
{
	void RegisterInputSink();
	// The in-game tests (AutoTest "key"): one button event for SKSE key code `a_code` (keyboard, mouse 256-265, gamepad
	// 266-281) handed to Dova Stash's own input sink as the game sends it: `a_down` pressed this frame, else let go after
	// being held. No other sink, and not the quick-key hook, sees it. Main thread. False for a code with no device.
	bool SendTestKey(std::int32_t a_code, bool a_down);

	// SKSE key code space: keyboard = scan code, mouse = 256 + button, gamepad = 266 + index.
	[[nodiscard]] std::optional<std::int32_t> ToSKSEKeyCode(RE::INPUT_DEVICE a_device, std::uint32_t a_idCode);

	struct KeyChoice
	{
		std::int32_t     code;
		std::string_view name;
	};
	// Named keyboard keys and mouse buttons (the names KeyName shows).
	[[nodiscard]] std::span<const KeyChoice> KeyboardChoices();
	// Named gamepad buttons (SKSE codes 266-281).
	[[nodiscard]] std::span<const KeyChoice> GamepadChoices();
	// "K", "Mouse 4", "Gamepad LB", or "key 123" for codes without a name.
	[[nodiscard]] std::string KeyName(std::int32_t a_code);
}
