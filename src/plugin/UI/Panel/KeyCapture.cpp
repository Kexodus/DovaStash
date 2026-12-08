#include "UI/Panel/KeyCapture.h"

#include "Input/InputHandler.h"

#include <mutex>

namespace dova::ui::panel::key_capture
{
	namespace
	{
		std::mutex g_lock;
		// The key RefreshClashes saw for each target and the gameplay control it also has ("Activate").
		std::map<Target, std::pair<std::int32_t, std::string>> g_clash;

		// The game's gameplay control on SKSE key code `a_code` ("Activate"), "" when none (main thread: ControlMap).
		std::string GameControlOf(std::int32_t a_code)
		{
			auto* controls = RE::ControlMap::GetSingleton();
			if (!controls) {
				return {};
			}
			if (a_code >= 1 && a_code <= 255) {
				return std::string(controls->GetUserEventName(static_cast<std::uint32_t>(a_code), RE::INPUT_DEVICE::kKeyboard));
			}
			if (a_code >= 256 && a_code <= 265) {
				return std::string(controls->GetUserEventName(static_cast<std::uint32_t>(a_code - 256), RE::INPUT_DEVICE::kMouse));
			}
			if (a_code >= 266 && a_code <= 281) {
				// Gamepad buttons are bit masks (BSWin32GamepadDevice::Key), the triggers 0x9 and 0xA.
				for (std::uint32_t i = 0; i < 18; ++i) {
					const auto id = i < 16 ? 1u << i : 0x9u + (i - 16);
					if (input::ToSKSEKeyCode(RE::INPUT_DEVICE::kGamepad, id) == a_code) {
						return std::string(controls->GetUserEventName(id, RE::INPUT_DEVICE::kGamepad));
					}
				}
			}
			return {};
		}
	}

	void RefreshClashes(std::int32_t a_hotkey, std::int32_t a_gamepad)
	{
		if (!RE::ControlMap::GetSingleton()) {
			return;
		}
		auto keyboard = GameControlOf(a_hotkey);
		auto gamepad = GameControlOf(a_gamepad);
		std::scoped_lock lock(g_lock);
		g_clash[Target::Keyboard] = { a_hotkey, std::move(keyboard) };
		g_clash[Target::Gamepad] = { a_gamepad, std::move(gamepad) };
	}

	std::string Clash(Target a_target, std::int32_t a_code)
	{
		std::scoped_lock lock(g_lock);
		const auto       it = g_clash.find(a_target);
		return it != g_clash.end() && it->second.first == a_code ? it->second.second : std::string{};
	}
}
