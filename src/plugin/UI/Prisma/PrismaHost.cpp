#include "UI/Prisma/PrismaHost.h"

#include "Controller.h"
#include "Game/FormUtil.h"
#include "Home/Store.h"
#include "Icons/IconService.h"
#include "Input/InputHandler.h"
#include "Integrations/TypingMode.h"
#include "Settings.h"
#include "Sort/SortEngine.h"
#include "Timer.h"
#include "UI/Panel/ArmorSetsModel.h"
#include "UI/Panel/DisplaysModel.h"
#include "UI/Panel/ModelEvents.h"
#include "UI/Panel/PanelModel.h"
#include "UI/Prisma/PrismaActions.h"
#include "UI/Prisma/PrismaApi.h"
#include "UI/Prisma/PrismaJson.h"
#include "UI/Prisma/PrismaTheme.h"

#include <DovaStash/Version.h>

#include <cctype>
#include <fstream>
#include <thread>

namespace dova::ui::prisma
{
	namespace
	{
		constexpr auto kViewPath = "DovaStash/index.html";  // under Data/PrismaUI/views/

		// "send all Books to End Table?" once "Dova Stash: " is taken off: the page shows it as a sentence.
		void Capitalise(std::string& a_text)
		{
			if (!a_text.empty()) {
				a_text[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(a_text[0])));
			}
		}

		void OnRebuilt(panel::Model a_model)
		{
			auto& host = Host::Get();
			switch (a_model) {
			case panel::Model::Home:
				host.PushHome();
				break;
			case panel::Model::Displays:
				host.PushDisplays();
				break;
			case panel::Model::Sets:
				host.PushSets();
				break;
			case panel::Model::Global:
				host.PushGlobal();
				break;
			}
		}

		// The page's own files: in the player data folder (Documents/My Games/<edition>/SKSE/DovaStash, DESIGN §6.6) with the
		// player's setups, so they survive a mod reinstall. Not without Documents (they are only conveniences).
		std::optional<std::filesystem::path> PageFilePath(std::string_view a_file)
		{
			if (!home::Store::PlayerDataOutsideData()) {
				return std::nullopt;
			}
			return home::Store::PlayerFile(a_file);
		}

		// PrismaLayout.json: where the player moved and sized each window kind. PrismaView.json: what the player left the
		// menus showing (tab, filters, folds; docs/PRISMA-UI.md §2), so a menu opens the way it was closed, also after a
		// restart. The page owns both shapes; these only store them.
		constexpr std::string_view kLayoutFile = "PrismaLayout.json";
		constexpr std::string_view kViewFile = "PrismaView.json";

		Json LoadPageFile(std::string_view a_file)
		{
			const auto path = PageFilePath(a_file);
			std::error_code ec;
			if (!path || !std::filesystem::exists(*path, ec)) {
				return Json::object();
			}
			std::ifstream in(*path, std::ios::binary);
			auto data = Json::parse(in, nullptr, false);
			if (data.is_discarded() || !data.is_object()) {
				logger::warn("Prisma UI: {} is not a JSON object; the menus start as shipped", home::Store::PathText(*path));
				return Json::object();
			}
			return data;
		}

		void SavePageFile(std::string_view a_file, const Json& a_data)
		{
			const auto path = PageFilePath(a_file);
			if (!path || !a_data.is_object()) {
				return;
			}
			std::error_code ec;
			std::filesystem::create_directories(path->parent_path(), ec);
			std::ofstream out(*path, std::ios::binary | std::ios::trunc);
			if (!out) {
				logger::warn("Prisma UI: could not write {}", home::Store::PathText(*path));
				return;
			}
			out << a_data.dump(1, '	');
			logger::debug("Prisma UI: {} saved", a_file);
		}

		// Menus that take over from the page while the world runs (Host::Guard): a load screen (a script moved the
		// player), a dialogue (an NPC greets the player), a script's message box. A bit each in TakeOverMenus.
		constexpr std::array<std::string_view, 3> kTakeOver{ RE::LoadingMenu::MENU_NAME, RE::DialogueMenu::MENU_NAME,
			RE::MessageBoxMenu::MENU_NAME };

		std::uint32_t TakeOverMenus()
		{
			std::uint32_t menus = 0;
			if (auto* ui = RE::UI::GetSingleton()) {
				for (std::uint32_t i = 0; i < kTakeOver.size(); ++i) {
					if (ui->IsMenuOpen(kTakeOver[i])) {
						menus |= 1u << i;
					}
				}
			}
			return menus;
		}

		// A card's target is still there to act on: loaded (its cell attached), not disabled or deleted.
		bool RefLoaded(RE::TESObjectREFR* a_ref)
		{
			if (!a_ref || a_ref->IsDisabled() || a_ref->IsDeleted() || a_ref->IsMarkedForDeletion()) {
				return false;
			}
			const auto* cell = a_ref->GetParentCell();
			return cell && cell->IsAttached();
		}

		Json LoadLayout() { return LoadPageFile(kLayoutFile); }
		void SaveLayout(const Json& a_layout) { SavePageFile(kLayoutFile, a_layout); }

		Json InitMessage()
		{
			const auto input = Settings::GetSingleton().GetInput();
			return {
				{ "t", "init" },
				{ "version", version::kString },
				{ "hotkey", { { "code", input.hotkey }, { "name", input::KeyName(input.hotkey) } } },
				{ "gamepadHotkey", input.gamepadHotkey },
				{ "quick", { { "modifier", Settings::QuickModifierKey(input) }, { "quickDeposit", input.quickDeposit }, { "quickSortAll", input.quickSortAll },
					{ "quickOpenMaster", input.quickOpenMaster }, { "quickRestock", input.quickRestock }, { "quickSell", input.quickSell },
					{ "quickSearch", input.quickSearch } } },
				{ "vr", REL::Module::IsVR() },
				{ "scale", Settings::GetSingleton().GetUI().scale },
				{ "layout", LoadLayout() },
				{ "prefs", LoadPageFile(kViewFile) },
			};
		}
	}

	Host& Host::Get()
	{
		static Host host;
		return host;
	}

	bool Host::Init()
	{
		if (_view) {
			return true;
		}
		if (!Available()) {
			return false;
		}
		_view = CreateView(kViewPath, &Host::OnDomReady);
		if (!_view) {
			logger::warn("Prisma UI: could not create the view {}", kViewPath);
			return false;
		}
		Listen(_view, "dovaSend", &Host::OnMessage);
		ForwardConsole(_view);
		panel::SetRebuiltHook(&OnRebuilt);
		logger::info("Prisma UI: view {} created", kViewPath);
		return true;
	}

	void Host::OnDomReady(std::uint64_t a_view)
	{
		auto& host = Get();
		if (a_view != host._view) {
			return;
		}
		logger::debug("Prisma UI: page ready");
		host._domReady = true;
		host._iconsSent = false;
		host._themeSentEnabled.reset();
		host.Send(InitMessage());
		host.PushTheme(true);
		if (host._banner) {
			host.ShowView();
			host.Send({ { "t", "banner" }, { "data", *host._banner } });
		}
		host.Flush();
		if (!host._open && !host._banner && host._idleSerial == 0) {
			Hide(host._view);
			host._visible = false;
		}
	}

	void Host::OnMessage(const char* a_json)
	{
		// Prisma calls back on the main thread; the message is still handled from the task queue, so a Controller
		// action never runs inside Prisma's own callback (and may call back into the view).
		std::string text = a_json ? a_json : "";
		SKSE::GetTaskInterface()->AddTask([text = std::move(text)]() {
			auto message = Json::parse(text, nullptr, false);
			if (message.is_discarded() || !message.is_object()) {
				logger::warn("Prisma UI: a message that is not JSON: {}", text.substr(0, 200));
				return;
			}
			Get().Handle(message);
		});
	}

	void Host::Handle(const Json& a_message)
	{
		const auto type = a_message.value("t", ""s);
		if (type == "close") {
			integrations::typingmode::SetTyping(false);
			_capture.reset();
			if (_open) {
				Unfocus(_view);
				_open = false;
				logger::debug("Prisma UI: closed");
				ScheduleHideIfIdle();
			}
			// A question closed with the page counts as dismissed.
			for (auto& [id, answer] : std::exchange(_asks, {})) {
				if (answer) {
					answer(std::nullopt);
				}
			}
		} else if (type == "act") {
			if (a_message.value("close", false)) {
				Close();
			}
			Dispatch(a_message);
		} else if (type == "answer") {
			const auto id = a_message.value("id", std::uint64_t{ 0 });
			const auto it = _asks.find(id);
			if (it == _asks.end()) {
				return;
			}
			auto answer = std::move(it->second);
			_asks.erase(it);
			std::optional<std::size_t> button;
			if (const auto b = a_message.find("button"); b != a_message.end() && b->is_number_unsigned()) {
				button = b->get<std::size_t>();
			}
			if (a_message.value("close", false)) {
				Close();
			}
			if (answer) {
				answer(button);
			}
		} else if (type == "refresh") {
			const auto what = a_message.value("what", ""s);
			if (what == "counts") {
				panel::PanelModel::Get().RequestRefresh(panel::Refresh::Full);
			} else if (what == "displays") {
				panel::DisplaysModel::Get().RequestRefresh(true, a_message.value("rescan", false));
			} else if (what == "sets") {
				_setsAll = a_message.value("all", _setsAll);
				_setsSerial = 0;
				panel::ArmorSetsModel::Get().RequestRefresh(true);
			} else {
				panel::PanelModel::Get().RequestRefresh(panel::Refresh::Light);
			}
		} else if (type == "layout") {
			SaveLayout(a_message.value("layout", Json::object()));
		} else if (type == "prefs") {
			SavePageFile(kViewFile, a_message.value("prefs", Json::object()));
		} else if (type == "typing") {
			// A text field on the page has the keys, or lost them: Typing Mode holds other mods' hotkeys meanwhile.
			integrations::typingmode::SetTyping(_open && a_message.value("on", false));
		} else if (type == "capture") {
			// A key binding waits for a press (`on`), or stopped waiting: CaptureKey.
			if (_open && a_message.value("on", false)) {
				_capture = CaptureWait{ a_message.value("pad", false), a_message.value("keysOnly", false) };
			} else {
				_capture.reset();
			}
		} else if (type == "ready") {
			// The DOM-ready callback already sent init; a reloaded page (the inspector's reload) asks again.
			_domReady = true;
			_iconsSent = false;
			_themeSentEnabled.reset();
			Send(InitMessage());
			PushTheme(true);
			PushAll(true);
			if (_banner) {
				Send({ { "t", "banner" }, { "data", *_banner } });
			}
		} else {
			logger::debug("Prisma UI: unknown message {}", type);
		}
	}

	void Host::Open(Json a_context)
	{
		if (!_view) {
			return;
		}
		if (!panel::PanelModel::Get().Global()) {
			panel::PanelModel::Get().BuildGlobal();  // the Settings tab's data, built once (then on every settings change)
		}
		ShowView();
		// A filter's icon is what most of its items wear (DESIGN §7.3): worked out on open, never per frame.
		if (sort::RefreshFilterIcons(home::HomeRegistry::Get().Current())) {
			_iconsSent = false;
		}
		PushAll(true);  // forced: _open is still false here, and the page may hold another home's data
		_lastOpen = a_context;
		Arm(a_context);
		Send({ { "t", "open" }, { "ctx", std::move(a_context) } });
		if (!_open) {
			_open = TakeFocus();
			if (!_open) {
				logger::warn("Prisma UI: the view did not take the focus");
			}
		}
		// Every card can open the manager or the search on the page, so every open brings the home's models up to date.
		// Each rebuild pushes itself (OnRebuilt). The armor sets wait for the page's set picker (`refresh`), which scans all
		// ARMO and COBJ once.
		panel::PanelModel::Get().RequestRefresh(panel::Refresh::Light);
		panel::DisplaysModel::Get().RequestRefresh(true);
	}

	void Host::Close()
	{
		if (!_view || !_open) {
			return;
		}
		Unfocus(_view);
		_open = false;
		integrations::typingmode::SetTyping(false);
		_capture.reset();
		Send({ { "t", "close" } });
		ScheduleHideIfIdle();
	}

	void Host::Reset()
	{
		_asks.clear();
		Close();
	}

	void Host::ShowView()
	{
		++_idleSerial;
		if (_view && !_visible) {
			Show(_view);
			_visible = true;
		}
	}

	void Host::ScheduleHideIfIdle()
	{
		if (!_view || _open || _banner) {
			return;
		}
		const auto serial = ++_idleSerial;
		// Wait past toast fade-out (~4.1s) before hiding the transparent WebView surface.
		timer::After(std::chrono::milliseconds(4600), [serial]() {
			auto& host = Get();
			if (host._view && host._visible && !host._open && !host._banner && host._idleSerial == serial) {
				Hide(host._view);
				host._visible = false;
			}
		});
	}

	Host::Question Host::LastQuestion() const
	{
		return { _askSerial, _lastAskText, _lastAskButtons, _lastAskAlone, _asks.contains(_askSerial) };
	}

	void Host::Escape()
	{
		if (_open.load()) {
			Send({ { "t", "escape" } });
		}
	}

	void Host::CaptureKey(RE::INPUT_DEVICE a_device, std::int32_t a_code)
	{
		if (!_capture || !_open) {
			return;
		}
		// The wait's own device: a gamepad button, or a keyboard key or a mouse button past right click (left and right
		// click use the page; the wheel is not a key); keysOnly, a keyboard key. Esc never comes here: it cancels (Escape).
		const bool pad = a_device == RE::INPUT_DEVICE::kGamepad;
		const bool mouse = a_device == RE::INPUT_DEVICE::kMouse;
		if (pad != _capture->pad || (mouse && (_capture->keysOnly || a_code < 258 || a_code > 263))) {
			return;
		}
		_capture.reset();
		logger::debug("Prisma UI: key binding took {}", input::KeyName(a_code));
		Send({ { "t", "captured" }, { "code", a_code } });
	}

	void Host::HeldKey(std::int32_t a_code, bool a_down)
	{
		if (_open.load()) {
			Send({ { "t", "held" }, { "code", a_code }, { "down", a_down } });
		}
	}

	void Host::Dismiss()
	{
		// Esc on the page: it closes, and a question still up counts as dismissed (its last button).
		Close();
		Handle({ { "t", "close" } });
	}

	void Host::Toast(std::string_view a_text, Notice a_icon, Outcome a_outcome)
	{
		if (a_text.empty()) {
			return;
		}
		ShowView();
		// "Dova Stash: " opens every HUD line; the page is Dova Stash's own, so it goes.
		auto text = std::string(a_text);
		if (text.starts_with("Dova Stash: ")) {
			text.erase(0, 12);
			Capitalise(text);
		}
		Send({ { "t", "toast" }, { "text", std::move(text) }, { "icon", NoticeIcon(a_icon) }, { "failed", a_outcome == Outcome::Failed },
			{ "idle", a_outcome == Outcome::Nothing } });
		if (!_open) {
			ScheduleHideIfIdle();
		}
	}

	void Host::SetBanner(std::optional<Json> a_banner)
	{
		if (a_banner == _banner) {
			return;
		}
		_banner = std::move(a_banner);
		if (!_view) {
			return;
		}
		if (_banner) {
			ShowView();
		}
		Send({ { "t", "banner" }, { "data", _banner ? *_banner : Json(nullptr) } });
		if (!_banner && !_open) {
			ScheduleHideIfIdle();
		}
	}

	bool Host::Ask(std::string a_text, std::vector<std::string> a_buttons, std::function<void(std::optional<std::size_t>)> a_answer)
	{
		if (!_view || a_buttons.empty()) {
			return false;
		}
		ShowView();
		if (a_text.starts_with("Dova Stash: ")) {
			a_text.erase(0, 12);
			Capitalise(a_text);
		}
		const auto id = ++_askSerial;
		_asks.emplace(id, std::move(a_answer));
		const bool wasOpen = _open;
		_lastAskText = a_text;
		_lastAskButtons = a_buttons;
		_lastAskAlone = !wasOpen;
		Send({ { "t", "ask" }, { "id", id }, { "text", std::move(a_text) }, { "buttons", std::move(a_buttons) }, { "alone", !wasOpen } });
		if (!wasOpen) {
			Arm(Json::object());  // the question window names no target
			_open = TakeFocus();
		}
		return true;
	}

	bool Host::TakeFocus()
	{
		_paused = Settings::GetSingleton().GetUI().pauseGame;
		const bool focused = Focus(_view, _paused);
		if (focused) {
			input::HoldPageKeysFirst();  // the page's keys reach no one else (DESIGN §11.4)
			logger::debug("Prisma UI: open{}", _paused ? ", the game paused (bPauseGame)" : "");
			StartGuard();
		}
		return focused;
	}

	void Host::Arm(const Json& a_context)
	{
		auto* player = RE::PlayerCharacter::GetSingleton();
		auto* cell = player ? player->GetParentCell() : nullptr;
		_armed = {};
		_armed.cell = cell ? cell->GetFormID() : 0;
		_armed.combat = player && player->IsInCombat();
		_armed.menus = TakeOverMenus();
		if (const auto ref = a_context.is_object() ? core::FormRef::Parse(a_context.value("ref", ""s)) : std::nullopt) {
			if (auto* object = game::LookupRef(*ref)) {
				_armed.ref = object->GetFormID();
				_armed.refLoaded = RefLoaded(object);
			}
		}
	}

	void Host::StartGuard()
	{
		const auto serial = ++_guardSerial;
		const auto scheduleNext = [](const auto& a_self, std::uint64_t a_serial) -> void {
			timer::After(std::chrono::milliseconds(250), [a_self, a_serial]() {
				auto& host = Get();
				if (host._guardSerial.load() != a_serial || !host._open.load()) {
					return;
				}
				host.Guard();
				if (host._guardSerial.load() == a_serial && host._open.load()) {
					a_self(a_self, a_serial);
				}
			});
		};
		scheduleNext(scheduleNext, serial);
	}

	void Host::Guard()
	{
		if (!_open) {
			return;
		}
		if (const auto reason = GuardReason()) {
			logger::debug("Prisma UI: closed, {}", *reason);
			Dismiss();
			return;
		}
		// Settings › Menus › Pause the game, switched with the page open: the focus is taken again the new way.
		const bool pause = Settings::GetSingleton().GetUI().pauseGame;
		if (pause != _paused) {
			Unfocus(_view);
			_paused = pause;
			_open = Focus(_view, pause);
			logger::debug("Prisma UI: the open page {} the game now", pause ? "pauses" : "no longer pauses");
			if (!_open) {
				logger::warn("Prisma UI: the view did not take the focus again");
				Send({ { "t", "close" } });
				Handle({ { "t", "close" } });
			}
		}
	}

	std::optional<std::string_view> Host::GuardReason()
	{
		auto* player = RE::PlayerCharacter::GetSingleton();
		if (!player) {
			return "no player"sv;
		}
		if (player->IsDead()) {
			return "the player died"sv;
		}
		// One of kTakeOver open when the card opened does not count.
		const auto menus = TakeOverMenus();
		const bool newMenu = (menus & ~_armed.menus) != 0;
		_armed.menus = menus;  // one closed and opened again later counts again
		if (newMenu) {
			return "a game menu took over"sv;
		}
		const auto* cell = player->GetParentCell();
		if ((cell ? cell->GetFormID() : 0) != _armed.cell) {
			return "the player changed cell"sv;
		}
		const bool combat = player->IsInCombat();
		if (combat && !_armed.combat) {
			return "combat started"sv;
		}
		_armed.combat = combat;  // a fight that ended: the next one closes it
		if (_armed.ref && _armed.refLoaded && !RefLoaded(RE::TESForm::LookupByID<RE::TESObjectREFR>(_armed.ref))) {
			return "its target unloaded"sv;
		}
		return std::nullopt;
	}

	void Host::PushHome(bool a_force)
	{
		if (!_view || (!_open && !a_force)) {
			return;
		}
		const auto home = panel::PanelModel::Get().Home();
		if (!home || (home->serial == _homeSerial && !a_force)) {
			return;
		}
		_homeSerial = home->serial;
		_homeSent = home->cellId;
		Send({ { "t", "home" }, { "data", HomeJson(*home) } });
	}

	void Host::PushDisplays(bool a_force)
	{
		if (!_view || (!_open && !a_force)) {
			return;
		}
		const auto displays = panel::DisplaysModel::Get().Snapshot();
		if (!displays || (displays->serial == _displaysSerial && !a_force)) {
			return;
		}
		_displaysSerial = displays->serial;
		_displaysSent = displays->cellId;
		Send({ { "t", "displays" }, { "data", DisplaysJson(*displays) } });
		icons::ReleaseSwfMovies();
	}

	void Host::PushSets(bool a_force)
	{
		if (!_view || (!_open && !a_force)) {
			return;
		}
		const auto sets = panel::ArmorSetsModel::Get().Snapshot();
		if (!sets || (sets->serial == _setsSerial && !a_force)) {
			return;
		}
		_setsSerial = sets->serial;
		Send({ { "t", "sets" }, { "data", SetsJson(*sets, _setsAll) } });
	}

	void Host::PushGlobal(bool a_force)
	{
		if (!_view || (!_open && !a_force)) {
			return;
		}
		PushTheme();
		const auto global = panel::PanelModel::Get().Global();
		if (!global || (global->serial == _globalSerial && !a_force)) {
			return;
		}
		_globalSerial = global->serial;
		Send({ { "t", "global" }, { "data", GlobalJson(*global) } });
		icons::ReleaseSwfMovies();
	}

	void Host::PushTheme(bool a_force)
	{
		if (!_view) {
			return;
		}
		const bool enabled = Settings::GetSingleton().GetUI().matchGameUI;
		if (!a_force && _themeSentEnabled && *_themeSentEnabled == enabled) {
			return;
		}
		_themeSentEnabled = enabled;
		Send({ { "t", "theme" }, { "data", ThemePayload(enabled) } });
	}

	void Host::PushIcons()
	{
		if (!_view || _iconsSent) {
			return;
		}
		_iconsSent = true;
		Send({ { "t", "icons" }, { "data", IconsJson() } });
		icons::ReleaseSwfMovies();
	}

	void Host::IconsChanged()
	{
		_iconsSent = false;
		if (_open) {
			PushIcons();
		}
	}

	void Host::PushAll(bool a_force)
	{
		PushTheme(a_force);
		PushIcons();
		PushHome(a_force);
		PushDisplays(a_force);
		PushSets(a_force);
		PushGlobal(a_force);
	}

	void Host::Send(const Json& a_message)
	{
		if (!_view) {
			return;
		}
		if (!_domReady) {
			_queue.push_back(a_message);
			return;
		}
		Call(_view, "dovaReceive", a_message.dump(-1, ' ', false, Json::error_handler_t::replace));
	}

	void Host::Flush()
	{
		for (const auto& message : std::exchange(_queue, {})) {
			Send(message);
		}
	}
}
