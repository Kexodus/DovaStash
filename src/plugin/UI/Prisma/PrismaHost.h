#pragma once

// The one Prisma UI view Dova Stash owns (docs/PRISMA-UI.md §3). Every surface (the context card the hotkey opens,
// the home manager, questions, toasts) is a state of this single page: Prisma UI asks for one view per plugin.
//
// Messages are JSON both ways:
//   C++ -> JS  window.dovaReceive(json)   {"t": "home" | "displays" | "sets" | "global" | "icons" | "open" | "close" |
//                                          "toast" | "banner" | "ask" | "captured" | "held", ...}
//   JS -> C++  window.dovaSend(json)      {"t": "ready" | "close" | "act" | "answer" | "refresh" | "typing" | "capture", ...}
//
// Main thread only. Messages sent before the page's DOM is ready wait in a queue.

#include "UI/MessageBox.h"

#include <nlohmann/json.hpp>

namespace dova::ui::prisma
{
	using Json = nlohmann::json;

	class Host
	{
	public:
		[[nodiscard]] static Host& Get();

		// kDataLoaded: creates the view when Prisma UI is installed. True when it did (or had already).
		bool Init();
		[[nodiscard]] bool Ready() const noexcept { return _view != 0; }
		// The page is open and has the input (a card, the manager or a question).
		[[nodiscard]] bool IsOpen() const noexcept { return _open.load(); }

		// Shows `a_context` (the card for what the hotkey found, or the manager) and takes the input. The data it
		// needs goes first (PushAll). The game pauses while it is open only with [UI] bPauseGame (off by default): either
		// way the page takes the keys (Prisma UI's focus menu: no walking, attacking or Favorites; the input handler keeps
		// every key pressed from the game and other mods, DESIGN §11.4), and the guard closes
		// it when the running world takes over (Guard).
		void Open(Json a_context);
		void Close();
		// kPreLoadGame / kNewGame: closes the page and drops a question still up without an answer (it belonged to the game
		// being left: "No" would be stored in the new one).
		void Reset();
		// Esc while the page is open: Prisma UI's focus menu keeps the key from the page, so the input sink forwards it
		// and the page runs its Esc (a picker or question first, then the whole menu).
		void Escape();
		// A key binding on the page (Settings › Hotkey, `capture`) waits for a press. The input sink hands it the next
		// press (CaptureKey: keyboard keys and mouse buttons past right click, or gamepad buttons, as the wait asked) and
		// the page gets it as `captured`: the page's own key events do not name every key in game, and Typing Mode does
		// not hold input sinks.
		[[nodiscard]] bool Capturing() const noexcept { return _capture.has_value(); }
		void               CaptureKey(RE::INPUT_DEVICE a_device, std::int32_t a_code);
		// The hotkey or the quick-key modifier went down or up while the page is open: the page's chords read it as `held`
		// (in game its own key events carry no code, so a key without a character has no other name there).
		void HeldKey(std::int32_t a_code, bool a_down);
		// A line in the corner of the screen, with or without the input (the page draws toasts while closed too), led by
		// the icon of what it is about (`a_icon`; a failure shows the warning mark, nothing done dims it).
		void Toast(std::string_view a_text, Notice a_icon, Outcome a_outcome = Outcome::Done);
		// A persistent unfocused HUD warning banner shown while in a home with unacknowledged category issues,
		// dismissed when the player presses the Dova Stash hotkey (nullopt clears it).
		void SetBanner(std::optional<Json> a_banner);
		// A question with buttons (native message boxes are retired, docs/PRISMA-UI.md §4.4). `a_answer` gets the index
		// of the button, or nullopt when the player closed it without one. False when the view is not there.
		bool Ask(std::string a_text, std::vector<std::string> a_buttons, std::function<void(std::optional<std::size_t>)> a_answer);

		// The snapshots the page renders (PanelModel, DisplaysModel, ArmorSetsModel, settings) as JSON. Each push is
		// skipped while the page is closed unless `a_force`; Open sends them all again.
		void PushHome(bool a_force = false);
		void PushDisplays(bool a_force = false);
		void PushSets(bool a_force = false);
		void PushGlobal(bool a_force = false);
		// The category icons as SVG, once per page load and again after the player picks other SkyUI icons (IconsChanged).
		void PushIcons();
		// SkyUI's icon sources changed (icons::Refresh): send the icons again now if the page is open, else on the next Open.
		void IconsChanged();
		void PushTheme(bool a_force = false);
		void PushAll(bool a_force = false);

		void Send(const Json& a_message);

		// AutoTest only (checks prismaCard / prismaQuestion, steps prismaSend / prismaAnswer / prismaClose): the context
		// Open last sent, the question Ask last sent, a message handled as if the page sent it, and Esc on the page.
		struct Question
		{
			std::uint64_t            id{ 0 };
			std::string              text;
			std::vector<std::string> buttons;
			bool                     alone{ false };    // asked with the page closed: answering it closes the page
			bool                     pending{ false };  // not answered or dismissed yet
		};
		[[nodiscard]] const Json& LastOpened() const noexcept { return _lastOpen; }
		[[nodiscard]] Question    LastQuestion() const;
		// The home (its cell) whose containers and displays the page was last sent; 0: none yet.
		[[nodiscard]] RE::FormID  HomeSent() const noexcept { return _homeSent; }
		[[nodiscard]] RE::FormID  DisplaysSent() const noexcept { return _displaysSent; }
		void                      Inject(const Json& a_message) { Handle(a_message); }
		void                      Dismiss();

	private:
		Host() = default;

		static void OnDomReady(std::uint64_t a_view);
		static void OnMessage(const char* a_json);
		void        Handle(const Json& a_message);
		void        Flush();
		// Takes the input with [UI] bPauseGame (Focus). True when the view took it.
		bool        TakeFocus();
		// Shows the Ultralight view if currently hidden; schedules hiding it again once closed, banner-free,
		// and all toasts have faded out so it consumes no per-frame compositing during normal gameplay.
		void        ShowView();
		void        ScheduleHideIfIdle();

		// While the page is open (paused or not), every 250 ms on the main thread: the page closes (Dismiss: a question
		// counts as not answered) when combat starts, the player dies or changes cell, a load screen or a menu that takes
		// over opens (dialogue, a script's message box), or the card's target unloads, is disabled or deleted. Each is a
		// change since the card opened (Arm): a card opened in combat stays until the next fight. It also applies a
		// changed bPauseGame to the open page. Deposit, Sort and the rest still run as tasks on the main thread.
		void Arm(const Json& a_context);
		void StartGuard();
		void Guard();
		[[nodiscard]] std::optional<std::string_view> GuardReason();

		struct Armed
		{
			RE::FormID    cell{ 0 };          // the player's cell when the card opened
			bool          combat{ false };    // the player was in combat then
			std::uint32_t menus{ 0 };         // the menus of kTakeOver open then (a bit each)
			RE::FormID    ref{ 0 };           // the card's target, when it names one
			bool          refLoaded{ false };  // ... and it was loaded then
		};

		std::uint64_t     _view{ 0 };
		RE::FormID        _homeSent{ 0 };
		RE::FormID        _displaysSent{ 0 };
		bool              _domReady{ false };
		bool              _visible{ true };
		std::atomic<bool> _open{ false };  // read by the input sink
		std::uint64_t     _idleSerial{ 0 };  // bumped on Show/Toast/Open/Banner so an older hide timer is a no-op
		bool              _paused{ false };  // the open page's focus pauses the game (bPauseGame when it took the input)
		Armed             _armed;
		std::atomic<std::uint64_t> _guardSerial{ 0 };  // a new guard loop per open; the older one stops
		std::atomic<bool>          _guardQueued{ false };  // a check is waiting in the task queue (no pile-up in a load)
		std::vector<Json> _queue;  // sent before the DOM was ready
		struct CaptureWait
		{
			bool pad{ false };       // a gamepad button, else a keyboard key or mouse button
			bool keysOnly{ false };  // keyboard keys only (the modifier)
		};
		std::optional<CaptureWait> _capture;  // a key binding waiting for a press (main thread)
		std::optional<Json>        _banner;   // current persistent HUD warning banner, re-sent on DOM ready

		Json        _lastOpen;      // AutoTest: the last context Open sent
		std::string _lastAskText;   // AutoTest: the last question Ask sent
		std::vector<std::string> _lastAskButtons;
		bool        _lastAskAlone{ false };

		std::uint64_t _askSerial{ 0 };
		std::map<std::uint64_t, std::function<void(std::optional<std::size_t>)>> _asks;

		// Serials of the snapshots last sent: an unchanged one is not sent again.
		std::uint64_t _homeSerial{ 0 };
		std::uint64_t _displaysSerial{ 0 };
		std::uint64_t _setsSerial{ 0 };
		std::uint64_t _globalSerial{ 0 };
		bool          _setsAll{ false };  // send every armor set, not only the ones the player has (the picker's "every set")
		bool          _iconsSent{ false };  // this page load has the icons
		std::optional<bool> _themeSentEnabled;  // last bMatchGameUI state sent to this page load
	};
}
