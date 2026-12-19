#include "Hooks/QuietHooks.h"

#include "Game/ItemMover.h"

#include <MinHook.h>

namespace dova::hooks::quiet
{
	namespace
	{
		using Clock = std::chrono::steady_clock;

		// How long a display's script may take to answer a move (Papyrus runs a few frames later; a busy VM more).
		constexpr auto kScriptWindow = std::chrono::seconds(10);

		using PlayPickUpSound_t = void (*)(RE::Actor*, RE::TESBoundObject*, bool, bool);
		using ShowHUDMessage_t = void (*)(const char*, const char*, bool);

		PlayPickUpSound_t g_playerSound{ nullptr };
		PlayPickUpSound_t g_characterSound{ nullptr };
		ShowHUDMessage_t  g_showHUDMessage{ nullptr };
		bool              g_installed{ false };

		struct Expected
		{
			RE::FormID        actor{ 0 };
			RE::FormID        object{ 0 };  // 0: any
			std::string       name;         // the object's name (the HUD line names it)
			Clock::time_point until;
		};
		std::mutex                g_lock;
		std::vector<Expected>     g_expected;
		std::atomic<std::uint32_t> g_expectedCount{ 0 };
		std::string               g_addedPhrase;
		std::string               g_removedPhrase;

		bool IsPlayer(const RE::TESObjectREFR* a_ref) noexcept
		{
			return a_ref && a_ref == RE::PlayerCharacter::GetSingleton();
		}

		bool IsExpected(RE::FormID a_actor, RE::FormID a_object)
		{
			if (g_expectedCount.load(std::memory_order_relaxed) == 0) {
				return false;
			}
			const auto       now = Clock::now();
			std::scoped_lock lock(g_lock);
			std::erase_if(g_expected, [&](const Expected& e) { return e.until < now; });
			g_expectedCount.store(static_cast<std::uint32_t>(g_expected.size()), std::memory_order_relaxed);
			return std::ranges::any_of(g_expected, [&](const Expected& e) {
				return e.actor == a_actor && (e.object == 0 || e.object == a_object);
			});
		}

		bool Mute(RE::Actor* a_actor, RE::TESBoundObject* a_object)
		{
			if (!a_actor) {
				return false;
			}
			if (IsPlayer(a_actor) && game::ItemMover::Moving()) {
				return true;
			}
			return IsExpected(a_actor->GetFormID(), a_object ? a_object->GetFormID() : 0);
		}

		void PlayerSound(RE::Actor* a_this, RE::TESBoundObject* a_object, bool a_pickup, bool a_use)
		{
			if (Mute(a_this, a_object)) {
				logger::trace("Quiet: muted the player's {} sound of {:08X}", a_pickup ? "pick-up" : "put-down", a_object ? a_object->GetFormID() : 0);
				return;
			}
			g_playerSound(a_this, a_object, a_pickup, a_use);
		}

		void CharacterSound(RE::Actor* a_this, RE::TESBoundObject* a_object, bool a_pickup, bool a_use)
		{
			if (Mute(a_this, a_object)) {
				logger::trace("Quiet: muted {:08X}'s {} sound of {:08X}", a_this->GetFormID(), a_pickup ? "pick-up/equip" : "put-down/unequip",
					a_object ? a_object->GetFormID() : 0);
				return;
			}
			g_characterSound(a_this, a_object, a_pickup, a_use);
		}

		const char* GameString(const char* a_name)
		{
			auto* settings = RE::GameSettingCollection::GetSingleton();
			auto* setting = settings ? settings->GetSetting(a_name) : nullptr;
			return setting && setting->GetType() == RE::Setting::Type::kString && setting->data.s ? setting->data.s : nullptr;
		}

		// "<name> <phrase>" or "<name> (<count>) <phrase>", as the game words an inventory change.
		bool NamesItem(std::string_view a_text, std::string_view a_name, std::string_view a_phrase)
		{
			if (a_name.empty() || a_phrase.empty() || !a_text.starts_with(a_name) || !a_text.ends_with(a_phrase)) {
				return false;
			}
			auto middle = a_text.substr(a_name.size(), a_text.size() - a_name.size() - a_phrase.size());
			if (middle == " ") {
				return true;
			}
			if (!middle.starts_with(" (") || !middle.ends_with(") ") || middle.size() <= 4) {
				return false;
			}
			middle = middle.substr(2, middle.size() - 4);
			return std::ranges::all_of(middle, [](char c) { return c >= '0' && c <= '9'; });
		}

		bool InventoryLine(std::string_view a_text, std::string_view a_phrase)
		{
			return !a_phrase.empty() && a_text.size() > a_phrase.size() + 1 && a_text.ends_with(a_phrase) &&
			       a_text[a_text.size() - a_phrase.size() - 1] == ' ';
		}

		bool MuteLine(const char* a_text)
		{
			if (!a_text || !*a_text) {
				return false;
			}
			const bool moving = game::ItemMover::Moving();
			if (!moving && g_expectedCount.load(std::memory_order_relaxed) == 0) {
				return false;
			}
			const std::string_view text{ a_text };
			const std::string_view phrases[]{ g_addedPhrase, g_removedPhrase };
			if (moving) {
				return std::ranges::any_of(phrases, [&](std::string_view p) { return InventoryLine(text, p); });
			}
			const auto       player = RE::PlayerCharacter::GetSingleton();
			const auto       playerId = player ? player->GetFormID() : 0x14;
			const auto       now = Clock::now();
			std::scoped_lock lock(g_lock);
			std::erase_if(g_expected, [&](const Expected& e) { return e.until < now; });
			g_expectedCount.store(static_cast<std::uint32_t>(g_expected.size()), std::memory_order_relaxed);
			return std::ranges::any_of(g_expected, [&](const Expected& e) {
				return e.actor == playerId &&
				       std::ranges::any_of(phrases, [&](std::string_view p) { return NamesItem(text, e.name, p); });
			});
		}

		void ShowHUDMessage(const char* a_text, const char* a_sound, bool a_cancelIfQueued)
		{
			if (MuteLine(a_text)) {
				logger::trace("Quiet: dropped the HUD line \"{}\"", a_text);
				return;
			}
			g_showHUDMessage(a_text, a_sound, a_cancelIfQueued);
		}

		void HookSound(REL::VariantID a_vtable, std::size_t a_slot, PlayPickUpSound_t a_hook, PlayPickUpSound_t& a_original, const char* a_name)
		{
			REL::Relocation<std::uintptr_t> vtable{ a_vtable };
			a_original = reinterpret_cast<PlayPickUpSound_t>(vtable.write_vfunc(a_slot, a_hook));
			logger::debug("Quiet: {}::PlayPickUpSound hooked", a_name);
		}
	}

	void Install()
	{
		if (g_installed) {
			return;
		}
		g_installed = true;
		if (const char* added = GameString("sAddItemtoInventory")) {
			g_addedPhrase = added;
		}
		if (const char* removed = GameString("sRemoveItemfromInventory")) {
			g_removedPhrase = removed;
		}
		try {
			const std::size_t slot = REL::Module::IsVR() ? 0xA4 : 0xA3;
			HookSound(RE::VTABLE_PlayerCharacter[0], slot, &PlayerSound, g_playerSound, "PlayerCharacter");
			HookSound(RE::VTABLE_Character[0], slot, &CharacterSound, g_characterSound, "Character");
		} catch (const std::exception& e) {
			logger::warn("Quiet: pick-up sound hooks not installed ({})", e.what());
		}
		if (REL::Module::IsVR()) {
			// The SE ID is not checked against the VR Address Library, and a missing ID ends the game: never resolved here.
			logger::info("Quiet: sounds muted; inventory HUD lines are not filtered on VR");
			return;
		}
		try {
			const auto address = REL::Relocation<std::uintptr_t>{ RELOCATION_ID(52050, 52933) }.address();
			if (const auto status = MH_Initialize(); status != MH_OK && status != MH_ERROR_ALREADY_INITIALIZED) {
				logger::warn("Quiet: MinHook could not start ({}); inventory HUD lines are not filtered", MH_StatusToString(status));
				return;
			}
			const auto target = reinterpret_cast<void*>(address);
			if (MH_CreateHook(target, reinterpret_cast<void*>(&ShowHUDMessage), reinterpret_cast<void**>(&g_showHUDMessage)) != MH_OK ||
				MH_EnableHook(target) != MH_OK) {
				MH_RemoveHook(target);
				g_showHUDMessage = nullptr;
				logger::warn("Quiet: ShowHUDMessage at {:X} could not be hooked; inventory HUD lines are not filtered", address);
				return;
			}
			logger::info("Quiet: installed (pick-up sounds, inventory HUD lines)");
		} catch (const std::exception& e) {
			logger::warn("Quiet: inventory HUD lines are not filtered ({})", e.what());
		}
	}

	void Expect(const RE::TESObjectREFR* a_actor, const RE::TESBoundObject* a_object)
	{
		if (!a_actor) {
			return;
		}
		const char*      name = a_object ? a_object->GetName() : nullptr;
		const auto       now = Clock::now();
		std::scoped_lock lock(g_lock);
		std::erase_if(g_expected, [&](const Expected& e) { return e.until < now; });
		g_expected.push_back(Expected{ a_actor->GetFormID(), a_object ? a_object->GetFormID() : 0, name ? name : "", now + kScriptWindow });
		g_expectedCount.store(static_cast<std::uint32_t>(g_expected.size()), std::memory_order_relaxed);
	}
}
