#include "Integrations/TypingMode.h"

#include <Windows.h>

#include <fstream>
#include <nlohmann/json.hpp>

namespace dova::integrations::typingmode
{
	namespace
	{
		using Dispatch = void(RE::BSTEventSource<RE::InputEvent*>*, RE::InputEvent* const*);

		bool      g_found = false;     // Typing Mode is loaded (not on VR)
		bool      g_hooked = false;    // the dispatch call is hooked
		bool      g_inDispatch = false;  // main thread: this frame's events came through the hook (Typing Mode is off)
		bool      g_held = false;      // the last HoldsKeys, for its log
		bool      g_typing = false;    // kMenuName is open
		Dispatch* g_next = nullptr;

		void Thunk(RE::BSTEventSource<RE::InputEvent*>* a_source, RE::InputEvent* const* a_events)
		{
			const bool outer = std::exchange(g_inDispatch, true);
			g_next(a_source, a_events);
			g_inDispatch = outer;
		}

		// Nothing to see and no input of its own: its opening and closing is what Typing Mode reads. It loads a hidden
		// movie, as Prisma UI's focus menu does, for mods that walk the menu stack and use each menu's movie.
		class TypingMenu final : public RE::IMenu
		{
		public:
			TypingMenu()
			{
				menuFlags.set(RE::UI_MENU_FLAGS::kAllowSaving);
				depthPriority = 0;
				auto* scaleform = RE::BSScaleformManager::GetSingleton();
				if (scaleform && scaleform->LoadMovieEx(this, "cursormenu", [](RE::GFxMovieDef*) {}) && uiMovie) {
					uiMovie->SetVisible(false);
				}
			}

			RE::UI_MESSAGE_RESULTS ProcessMessage(RE::UIMessage& a_message) override
			{
				return a_message.menu == kMenuName ? RE::UI_MESSAGE_RESULTS::kHandled : RE::UI_MESSAGE_RESULTS::kPassOn;
			}

			void AdvanceMovie(float, std::uint32_t) override {}

			static RE::IMenu* Create() { return new TypingMenu(); }
		};

		// Whether Typing Mode's menu list names kMenuName (its SKSE Menu Framework page saves the list to
		// Data/SKSE/Plugins/TypeMode_Settings.json). Read once, for the log; nullopt when it never saved one.
		std::optional<bool> Listed()
		{
			std::ifstream file("Data/SKSE/Plugins/TypeMode_Settings.json");
			if (!file) {
				return std::nullopt;
			}
			const auto json = nlohmann::json::parse(file, nullptr, false);
			if (json.is_discarded() || !json.is_object() || !json.contains("MenuExceptions") || !json["MenuExceptions"].is_array()) {
				return std::nullopt;
			}
			for (const auto& entry : json["MenuExceptions"]) {
				if (entry.is_object() && entry.contains("MenuName") && entry["MenuName"].is_string() && entry["MenuName"].get<std::string>() == kMenuName) {
					return true;
				}
			}
			return false;
		}
	}

	void Init()
	{
		const auto first = GetModuleHandleW(L"aaaa_TypeMode.dll");
		if (!first || !GetModuleHandleW(L"zzzz_TypeMode.dll") || !GetProcAddress(first, "GetVanillaFunctionPointer")) {
			return;  // not installed: nothing hooked, nothing opened
		}
		if (REL::Module::IsVR()) {
			logger::debug("Typing Mode found; not used on VR (no keyboard)");
			return;
		}
		g_found = true;
		// BSInputDeviceManager::PollInputDevices' call that sends the frame's input events: where Typing Mode and the
		// hotkey mods hook (the same id and offsets as Typing Mode).
		const auto call = REL::RelocationID(67315, 68617).address() + REL::Relocate(0x7B, 0x7B, 0x81);
		if (*reinterpret_cast<const std::uint8_t*>(call) == 0xE8) {
			SKSE::AllocTrampoline(14);
			g_next = reinterpret_cast<Dispatch*>(SKSE::GetTrampoline().write_call<5>(call, Thunk));
			g_hooked = true;
		} else {
			logger::warn("Typing Mode: the input call is not where Typing Mode hooks it; Dova Stash's keys will not wait for it");
		}
		if (auto* ui = RE::UI::GetSingleton()) {
			ui->Register(kMenuName, TypingMenu::Create);
		}
		const auto listed = Listed();
		logger::debug("Typing Mode found: Dova Stash's keys wait while it holds hotkeys ({}); a Dova Stash field opens {}, {}",
			g_hooked ? "input hooked" : "not hooked", kMenuName,
			listed.value_or(false) ? "which its list names" : "which its list does not name yet (add it in its Menu Input Exceptions)");
	}

	bool HoldsKeys()
	{
		const bool held = g_hooked && !g_inDispatch;
		if (held != g_held) {
			g_held = held;
			logger::debug("Typing Mode {} hotkeys: Dova Stash's keys {}", held ? "holds" : "lets go of", held ? "wait" : "work again");
		}
		return held;
	}

	void SetTyping(bool a_typing)
	{
		if (!g_found || a_typing == g_typing) {
			return;
		}
		g_typing = a_typing;
		if (auto* queue = RE::UIMessageQueue::GetSingleton()) {
			queue->AddMessage(RE::BSFixedString(kMenuName), a_typing ? RE::UI_MESSAGE_TYPE::kShow : RE::UI_MESSAGE_TYPE::kHide, nullptr);
		}
		logger::debug("Typing Mode: a Dova Stash field {} the keys ({} {})", a_typing ? "has" : "no longer has", kMenuName,
			a_typing ? "opens" : "closes");
	}
}
