#include "Input/InputHandler.h"

#include "Controller.h"
#include "Events/EventSinks.h"
#include "Game/FormUtil.h"
#include "Home/HomeRegistry.h"
#include "Integrations/TypingMode.h"
#include "Settings.h"
#include "UI/Prisma/PrismaHost.h"

namespace dova::input
{
	namespace
	{
		using Control = RE::BSEventNotifyControl;
		using Pad = RE::BSWin32GamepadDevice::Key;

		std::optional<std::int32_t> GamepadCode(std::uint32_t a_idCode)
		{
			// Same mapping SKSE uses for its gamepad key codes (266 = DPad Up ... 281 = RT).
			switch (a_idCode) {
			case Pad::kUp:
				return 266;
			case Pad::kDown:
				return 267;
			case Pad::kLeft:
				return 268;
			case Pad::kRight:
				return 269;
			case Pad::kStart:
				return 270;
			case Pad::kBack:
				return 271;
			case Pad::kLeftThumb:
				return 272;
			case Pad::kRightThumb:
				return 273;
			case Pad::kLeftShoulder:
				return 274;
			case Pad::kRightShoulder:
				return 275;
			case Pad::kA:
				return 276;
			case Pad::kB:
				return 277;
			case Pad::kX:
				return 278;
			case Pad::kY:
				return 279;
			case Pad::kLeftTrigger:
				return 280;
			case Pad::kRightTrigger:
				return 281;
			default:
				return std::nullopt;
			}
		}

		bool GameplayAcceptsHotkey()
		{
			if (!game::Player() || !game::Player()->GetParentCell()) {
				return false;
			}
			auto* ui = RE::UI::GetSingleton();
			if (!ui || ui->GameIsPaused()) {
				return false;
			}
			for (const auto& menu : ui->menuStack) {
				if (menu && menu->menuFlags.any(RE::IMenu::Flag::kPausesGame, RE::IMenu::Flag::kUsesCursor, RE::IMenu::Flag::kModal)) {
					return false;
				}
			}
			// Dova Stash's own page, also when it does not pause the game ([UI] bPauseGame off): its keys are the page's.
			if (dova::ui::prisma::Host::Get().IsOpen()) {
				return false;
			}
			if (ui->IsMenuOpen(RE::Console::MENU_NAME) || ui->IsMenuOpen(RE::MessageBoxMenu::MENU_NAME)) {
				return false;
			}
			if (const auto* controls = RE::ControlMap::GetSingleton(); controls && controls->GetRuntimeData().textEntryCount > 0) {
				return false;
			}
			return true;
		}

		bool SameModifier(std::int32_t a_bound, std::int32_t a_code)
		{
			// Shift, Ctrl and Alt: either side.
			const auto side = [](std::int32_t a_key) {
				switch (a_key) {
				case 0x36: return 0x2A;  // Right Shift
				case 0x9D: return 0x1D;  // Right Ctrl
				case 0xB8: return 0x38;  // Right Alt
				default: return a_key;
				}
			};
			return side(a_bound) == side(a_code);
		}

		bool InSetUpHome()
		{
			const auto display = home::HomeRegistry::Get().Display();
			return display && display->layout.has_value();
		}

		bool g_quickKeysOn = false;  // the quick-key hook is in (not VR, installed)

		// The keyboard hotkey acts on its release (DESIGN §11.1): a tap does its job, holding it kLongPressSecs opens the
		// manager, and a quick key pressed while it is held (it is also the modifier by default) does only that. Set from
		// its press to its release (or the long press), with what the crosshair was on at the press.
		std::optional<RE::RefHandle> g_heldHotkey;
		constexpr float              kLongPressSecs = 0.6f;
		constexpr std::int32_t       kEscapeKey = 0x01;

		// The manager's tabs by their underlined letter: K+C Containers, K+D Displays, K+L Learned, K+H Home, K+S Settings.
		std::optional<std::string_view> QuickTabOf(std::int32_t a_code)
		{
			switch (a_code) {
			case 0x2E: return "containers"sv;
			case 0x20: return "displays"sv;
			case 0x26: return "learned"sv;
			case 0x23: return "home"sv;
			case 0x1F: return "settings"sv;
			default: return std::nullopt;
			}
		}

		class InputSink final : public RE::BSTEventSink<RE::InputEvent*>
		{
		public:
			Control ProcessEvent(RE::InputEvent* const* a_events, RE::BSTEventSource<RE::InputEvent*>*) override
			{
				if (!a_events) {
					return Control::kContinue;
				}
				const auto& input = Settings::GetSingleton().GetInput();
				for (auto* event = *a_events; event; event = event->next) {
					if (event->GetEventType() != RE::INPUT_EVENT_TYPE::kButton) {
						continue;
					}
					const auto* button = event->AsButtonEvent();
					const auto  code = button ? ToSKSEKeyCode(event->GetDevice(), button->GetIDCode()) : std::nullopt;
					if (!code) {
						continue;
					}
					if (*code == kEscapeKey && event->GetDevice() == RE::INPUT_DEVICE::kKeyboard && button->IsDown() && ui::prisma::Host::Get().IsOpen()) {
						SKSE::GetTaskInterface()->AddTask([]() { ui::prisma::Host::Get().Escape(); });
						continue;
					}
					if (button->IsDown() && ui::prisma::Host::Get().Capturing()) {
						// A key binding on the page waits for a press: it gets it from here (Host::CaptureKey), Typing Mode or not.
						SKSE::GetTaskInterface()->AddTask([device = event->GetDevice(), taken = *code]() { ui::prisma::Host::Get().CaptureKey(device, taken); });
						continue;
					}
					if ((button->IsDown() || button->IsUp()) && event->GetDevice() != RE::INPUT_DEVICE::kGamepad && ui::prisma::Host::Get().IsOpen() &&
						(*code == input.hotkey || *code == Settings::QuickModifierKey(input))) {
						// The page's chords (the hotkey + Enter, the modifier + the search key) read these two from here (Host::HeldKey):
						// Ultralight's key events carry no code in game, and Typing Mode does not hold input sinks. The page gets
						// the key as well.
						SKSE::GetTaskInterface()->AddTask([taken = *code, down = button->IsDown()]() { ui::prisma::Host::Get().HeldKey(taken, down); });
					}
					if (integrations::typingmode::HoldsKeys()) {
						// Typing Mode holds the hotkey mods' keys (a text box has them, or its own key): Dova Stash's wait too.
						g_heldHotkey.reset();
						continue;
					}
					if (g_heldHotkey && *code == input.hotkey && event->GetDevice() == RE::INPUT_DEVICE::kKeyboard && button->IsHeld() &&
						button->HeldDuration() >= kLongPressSecs) {
						// Held down: the manager, on the tab it was left on (outside a set-up home, what a tap does).
						const auto target = *g_heldHotkey;
						g_heldHotkey.reset();
						if (GameplayAcceptsHotkey()) {
							logger::debug("Hotkey held {:.1f} s: manager", button->HeldDuration());
							SKSE::GetTaskInterface()->AddTask([target]() { Controller::Get().OpenManager({}, target); });
						}
						break;
					}
					if (g_heldHotkey && *code == input.hotkey && event->GetDevice() == RE::INPUT_DEVICE::kKeyboard && button->IsUp()) {
						// Let go without a quick key: the hotkey's own job, on what was aimed at when it went down.
						const auto target = *g_heldHotkey;
						g_heldHotkey.reset();
						if (!GameplayAcceptsHotkey()) {
							logger::debug("Hotkey ignored (menu open / paused / text input)");
							break;
						}
						SKSE::GetTaskInterface()->AddTask([target]() { Controller::Get().OnHotkey(target); });
						break;
					}
					if (!button->IsDown() || (*code != input.hotkey && *code != input.gamepadHotkey)) {
						continue;
					}
					if (ui::prisma::Host::Get().IsOpen()) {
						// Esc (gamepad B) closes menus; the hotkey starts quick-key chords and long presses, so it does
						// nothing of its own while the page is open (a menu key bound as the hotkey keeps its menu job).
						continue;
					}
					if (!GameplayAcceptsHotkey()) {
						logger::debug("Hotkey ignored (menu open / paused / text input)");
						break;
					}
					const auto target = events::CrosshairTarget();
					if (*code == input.hotkey && event->GetDevice() == RE::INPUT_DEVICE::kKeyboard) {
						g_heldHotkey = target;  // a tap acts on release; held, the manager; unless a quick key comes first
						break;
					}
					g_heldHotkey.reset();
					SKSE::GetTaskInterface()->AddTask([target]() { Controller::Get().OnHotkey(target); });
					break;
				}
				return Control::kContinue;
			}
		};

		InputSink g_inputSink;

		// --- quick keys -----------------------------------------------------------------------------------
		// The game's own controls (MenuControls: favorites 1-8, quick save...; PlayerControls: activate, movement...)
		// are input sinks registered before ours, so a quick key is taken out before they run: their ProcessEvent is
		// hooked, and the key's events are blanked (no value, no held time: not down, held or up to anyone after).

		void Blank(RE::ButtonEvent* a_button)
		{
			a_button->GetRuntimeData().value = 0.0f;
			a_button->GetRuntimeData().heldDownSecs = 0.0f;
		}

		// Keys whose press was a quick key: their held and up events are blanked too, until the key is let go.
		std::vector<std::int32_t> g_taken;

		void TakeQuickKeys(RE::InputEvent* const* a_events)
		{
			if (!a_events || !*a_events) {
				return;
			}
			const auto input = Settings::GetSingleton().GetInput();
			const auto modifierKey = Settings::QuickModifierKey(input);
			bool       modifier = false;  // held keys send an event every frame, so a held modifier is in this batch
			for (auto* event = *a_events; event; event = event->next) {
				if (event->GetEventType() != RE::INPUT_EVENT_TYPE::kButton || event->GetDevice() != RE::INPUT_DEVICE::kKeyboard) {
					continue;
				}
				const auto* button = event->AsButtonEvent();
				if (button && button->IsPressed() && modifierKey != Settings::kNoKey &&
					SameModifier(modifierKey, static_cast<std::int32_t>(button->GetIDCode()))) {
					modifier = true;
				}
			}
			for (auto* event = *a_events; event; event = event->next) {
				if (event->GetEventType() != RE::INPUT_EVENT_TYPE::kButton) {
					continue;
				}
				auto*      button = event->AsButtonEvent();
				const auto code = button ? ToSKSEKeyCode(event->GetDevice(), button->GetIDCode()) : std::nullopt;
				if (!code) {
					continue;
				}
				if (const auto taken = std::ranges::find(g_taken, *code); taken != g_taken.end()) {
					if (!button->IsPressed()) {
						g_taken.erase(taken);  // let go: the next press is the game's again
					}
					Blank(button);
					continue;
				}
				if (!modifier || !button->IsDown() || integrations::typingmode::HoldsKeys()) {
					continue;
				}
				const auto verb = Settings::QuickVerbOf(input, *code);
				const auto tab = verb ? std::nullopt : QuickTabOf(*code);  // a verb bound to the letter wins
				// Search is not a verb: it opens the spotlight wherever the hotkey works, in a home or not (PRISMA-UI §4.5).
				const bool search = !verb && *code == input.quickSearch;
				if (search && GameplayAcceptsHotkey()) {
					g_taken.push_back(*code);
					g_heldHotkey.reset();
					Blank(button);
					logger::debug("Quick key {} + {}: search", KeyName(modifierKey), KeyName(*code));
					SKSE::GetTaskInterface()->AddTask([]() { Controller::Get().OpenSearch(); });
					continue;
				}
				if ((!verb && !tab) || !GameplayAcceptsHotkey() || !InSetUpHome()) {
					continue;  // outside a set-up home (or in a menu) the key is the game's: Shift+1 uses favorite 1
				}
				g_taken.push_back(*code);
				g_heldHotkey.reset();  // the hotkey held as the modifier: a quick key, so its release opens nothing
				Blank(button);
				logger::debug("Quick key {} + {}", KeyName(modifierKey), KeyName(*code));
				if (verb) {
					SKSE::GetTaskInterface()->AddTask([verb = *verb]() { Controller::Get().OnQuickKey(verb); });
				} else {
					SKSE::GetTaskInterface()->AddTask([tab = *tab]() { Controller::Get().OpenManager(tab); });
				}
			}
		}

		template <class T>
		struct ProcessEventHook
		{
			using Fn = Control (*)(T*, RE::InputEvent* const*, RE::BSTEventSource<RE::InputEvent*>*);
			static inline Fn original{ nullptr };

			static Control Thunk(T* a_this, RE::InputEvent* const* a_events, RE::BSTEventSource<RE::InputEvent*>* a_source)
			{
				TakeQuickKeys(a_events);  // whichever of the two runs first blanks the key; the second finds nothing
				return original(a_this, a_events, a_source);
			}

			static void Install(REL::VariantID a_vtable, std::string_view a_name)
			{
				REL::Relocation<std::uintptr_t> vtable{ a_vtable };
				original = reinterpret_cast<Fn>(vtable.write_vfunc(0x1, &Thunk));
				logger::debug("Input: quick keys hooked into {}::ProcessEvent", a_name);
			}
		};

		void InstallQuickKeys()
		{
			if (REL::Module::IsVR()) {
				logger::info("Input: no quick keys on VR (no keyboard)");
				return;
			}
			try {
				ProcessEventHook<RE::MenuControls>::Install(RE::VTABLE_MenuControls[0], "MenuControls");
				ProcessEventHook<RE::PlayerControls>::Install(RE::VTABLE_PlayerControls[0], "PlayerControls");
				g_quickKeysOn = true;
			} catch (const std::exception& e) {
				logger::warn("Input: quick keys not installed ({})", e.what());
			}
		}
	}

	std::optional<std::int32_t> ToSKSEKeyCode(RE::INPUT_DEVICE a_device, std::uint32_t a_idCode)
	{
		switch (a_device) {
		case RE::INPUT_DEVICE::kKeyboard:
			return static_cast<std::int32_t>(a_idCode);
		case RE::INPUT_DEVICE::kMouse:
			return 256 + static_cast<std::int32_t>(a_idCode);
		case RE::INPUT_DEVICE::kGamepad:
			return GamepadCode(a_idCode);
		default:
			return std::nullopt;
		}
	}

	std::span<const KeyChoice> KeyboardChoices()
	{
		// DirectInput scan codes. Letters/digits/F-keys/navigation first, then the rest. Keys missing here still
		// bind (Settings > Hotkey takes any key pressed); they show as "key 123".
		static constexpr std::array kKeys{
			KeyChoice{ 0x10, "Q" }, KeyChoice{ 0x11, "W" }, KeyChoice{ 0x12, "E" }, KeyChoice{ 0x13, "R" }, KeyChoice{ 0x14, "T" },
			KeyChoice{ 0x15, "Y" }, KeyChoice{ 0x16, "U" }, KeyChoice{ 0x17, "I" }, KeyChoice{ 0x18, "O" }, KeyChoice{ 0x19, "P" },
			KeyChoice{ 0x1E, "A" }, KeyChoice{ 0x1F, "S" }, KeyChoice{ 0x20, "D" }, KeyChoice{ 0x21, "F" }, KeyChoice{ 0x22, "G" },
			KeyChoice{ 0x23, "H" }, KeyChoice{ 0x24, "J" }, KeyChoice{ 0x25, "K" }, KeyChoice{ 0x26, "L" }, KeyChoice{ 0x2C, "Z" },
			KeyChoice{ 0x2D, "X" }, KeyChoice{ 0x2E, "C" }, KeyChoice{ 0x2F, "V" }, KeyChoice{ 0x30, "B" }, KeyChoice{ 0x31, "N" },
			KeyChoice{ 0x32, "M" }, KeyChoice{ 0x02, "1" }, KeyChoice{ 0x03, "2" }, KeyChoice{ 0x04, "3" }, KeyChoice{ 0x05, "4" },
			KeyChoice{ 0x06, "5" }, KeyChoice{ 0x07, "6" }, KeyChoice{ 0x08, "7" }, KeyChoice{ 0x09, "8" }, KeyChoice{ 0x0A, "9" },
			KeyChoice{ 0x0B, "0" }, KeyChoice{ 0x0C, "-" }, KeyChoice{ 0x0D, "=" }, KeyChoice{ 0x1A, "[" }, KeyChoice{ 0x1B, "]" },
			KeyChoice{ 0x27, ";" }, KeyChoice{ 0x28, "'" }, KeyChoice{ 0x2B, "\\" }, KeyChoice{ 0x33, "," }, KeyChoice{ 0x34, "." },
			KeyChoice{ 0x35, "/" }, KeyChoice{ 0x3B, "F1" }, KeyChoice{ 0x3C, "F2" }, KeyChoice{ 0x3D, "F3" }, KeyChoice{ 0x3E, "F4" },
			KeyChoice{ 0x3F, "F5" }, KeyChoice{ 0x40, "F6" }, KeyChoice{ 0x41, "F7" }, KeyChoice{ 0x42, "F8" }, KeyChoice{ 0x43, "F9" },
			KeyChoice{ 0x44, "F10" }, KeyChoice{ 0x57, "F11" }, KeyChoice{ 0x58, "F12" }, KeyChoice{ 0xC7, "Home" }, KeyChoice{ 0xCF, "End" },
			KeyChoice{ 0xC9, "Page Up" }, KeyChoice{ 0xD1, "Page Down" }, KeyChoice{ 0xD2, "Insert" }, KeyChoice{ 0xD3, "Delete" },
			KeyChoice{ 0xC8, "Up" }, KeyChoice{ 0xD0, "Down" }, KeyChoice{ 0xCB, "Left" }, KeyChoice{ 0xCD, "Right" },
			KeyChoice{ 0x47, "Num 7" }, KeyChoice{ 0x48, "Num 8" }, KeyChoice{ 0x49, "Num 9" }, KeyChoice{ 0x4B, "Num 4" },
			KeyChoice{ 0x4C, "Num 5" }, KeyChoice{ 0x4D, "Num 6" }, KeyChoice{ 0x4F, "Num 1" }, KeyChoice{ 0x50, "Num 2" },
			KeyChoice{ 0x51, "Num 3" }, KeyChoice{ 0x52, "Num 0" }, KeyChoice{ 0x4A, "Num -" }, KeyChoice{ 0x4E, "Num +" },
			KeyChoice{ 0x37, "Num *" }, KeyChoice{ 0xB5, "Num /" }, KeyChoice{ 0x9C, "Num Enter" }, KeyChoice{ 0x53, "Num ." },
			KeyChoice{ 0x0F, "Tab" }, KeyChoice{ 0x3A, "Caps Lock" }, KeyChoice{ 0x2A, "Left Shift" }, KeyChoice{ 0x36, "Right Shift" },
			KeyChoice{ 0x1D, "Left Ctrl" }, KeyChoice{ 0x9D, "Right Ctrl" }, KeyChoice{ 0x38, "Left Alt" }, KeyChoice{ 0xB8, "Right Alt" },
			KeyChoice{ 0x39, "Space" }, KeyChoice{ 0x1C, "Enter" }, KeyChoice{ 0x0E, "Backspace" }, KeyChoice{ 0x29, "~" },
			KeyChoice{ 0x45, "Num Lock" }, KeyChoice{ 0x46, "Scroll Lock" }, KeyChoice{ 0xC5, "Pause" }, KeyChoice{ 0xB7, "Print Screen" },
			KeyChoice{ 258, "Middle mouse" }, KeyChoice{ 259, "Mouse 4" }, KeyChoice{ 260, "Mouse 5" }, KeyChoice{ 261, "Mouse 6" },
			KeyChoice{ 262, "Mouse 7" }, KeyChoice{ 263, "Mouse 8" },
		};
		return kKeys;
	}

	std::span<const KeyChoice> GamepadChoices()
	{
		static constexpr std::array kButtons{
			KeyChoice{ 266, "D-pad Up" }, KeyChoice{ 267, "D-pad Down" }, KeyChoice{ 268, "D-pad Left" }, KeyChoice{ 269, "D-pad Right" },
			KeyChoice{ 270, "Start" }, KeyChoice{ 271, "Back" }, KeyChoice{ 272, "Left stick" }, KeyChoice{ 273, "Right stick" },
			KeyChoice{ 274, "LB" }, KeyChoice{ 275, "RB" }, KeyChoice{ 276, "A" }, KeyChoice{ 277, "B" }, KeyChoice{ 278, "X" },
			KeyChoice{ 279, "Y" }, KeyChoice{ 280, "LT" }, KeyChoice{ 281, "RT" },
		};
		return kButtons;
	}

	std::string KeyName(std::int32_t a_code)
	{
		for (const auto& k : KeyboardChoices()) {
			if (k.code == a_code) {
				return std::string(k.name);
			}
		}
		for (const auto& k : GamepadChoices()) {
			if (k.code == a_code) {
				return std::format("Gamepad {}", k.name);
			}
		}
		return std::format("key {}", a_code);
	}

	void RegisterInputSink()
	{
		if (auto* manager = RE::BSInputDeviceManager::GetSingleton()) {
			manager->AddEventSink(&g_inputSink);
			logger::info("Input: hotkey sink registered (key {}, gamepad {})", Settings::GetSingleton().GetInput().hotkey,
				Settings::GetSingleton().GetInput().gamepadHotkey);
			InstallQuickKeys();
		} else {
			logger::error("Input: BSInputDeviceManager unavailable");
		}
	}

	bool SendTestKey(std::int32_t a_code, bool a_down)
	{
		// ToSKSEKeyCode backwards: the device and the id the game would send.
		auto          device = RE::INPUT_DEVICE::kKeyboard;
		std::uint32_t id = static_cast<std::uint32_t>(a_code);
		if (a_code >= 266) {
			device = RE::INPUT_DEVICE::kGamepad;
			id = 0;
			for (const auto candidate : { Pad::kUp, Pad::kDown, Pad::kLeft, Pad::kRight, Pad::kStart, Pad::kBack, Pad::kLeftThumb, Pad::kRightThumb,
					 Pad::kLeftShoulder, Pad::kRightShoulder, Pad::kA, Pad::kB, Pad::kX, Pad::kY, Pad::kLeftTrigger, Pad::kRightTrigger }) {
				if (GamepadCode(candidate) == a_code) {
					id = candidate;
				}
			}
			if (id == 0) {
				return false;
			}
		} else if (a_code >= 256) {
			device = RE::INPUT_DEVICE::kMouse;
			id = static_cast<std::uint32_t>(a_code - 256);
		} else if (a_code <= 0) {
			return false;
		}
		auto* event = RE::ButtonEvent::Create(device, RE::BSFixedString{ "" }, id, a_down ? 1.0f : 0.0f, a_down ? 0.0f : 0.1f);
		if (!event) {
			return false;
		}
		RE::InputEvent* events = event;
		g_inputSink.ProcessEvent(&events, nullptr);
		RE::free(event);
		return true;
	}
}
