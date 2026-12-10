#pragma once

// The Controller's questions (sell, buy back, add an area, category suggestions) with a C++ callback. Prisma UI's page
// asks them (PrismaStashUI::Init sets the question handler); without Prisma UI, a native message box (MessageBoxMenu)
// does. The callback is invoked on the main thread (via the SKSE task queue) with the 0-based index of the pressed
// button; Esc/cancel maps to the last button. Keep the buttons few (the vanilla box wraps badly above ~8).

namespace dova::ui
{
	using MessageBoxCallback = std::function<void(std::size_t a_button)>;

	bool ShowMessageBox(std::string_view a_body, const std::vector<std::string>& a_buttons, MessageBoxCallback a_callback);
	// While another UI asks the questions (Prisma UI, docs/PRISMA-UI.md §4.4), ShowMessageBox hands every box to it
	// first; it returns false when it could not show it (the native box is used). Null: native boxes. Main thread.
	using QuestionHandler = std::function<bool(std::string_view a_body, const std::vector<std::string>& a_buttons, MessageBoxCallback a_callback)>;
	void SetQuestionHandler(QuestionHandler a_handler);
	// The buttons of the last question ShowMessageBox asked (AutoTest answers a native box left open with its last).
	[[nodiscard]] std::vector<std::string> LastMessageBoxButtons();

	// HUD notification (top-left), one line.
	void ShowNotification(std::string_view a_message);

	// What a notice is about: the icon its toast shows before the text (docs/PRISMA-UI.md §4.3), the page's UI_ICONS of
	// the verb that made it (Deposit's lines the deposit icon). The HUD line without Prisma UI stays plain text.
	enum class Notice : std::uint8_t
	{
		Info,  // nothing more fitting: a hint
		Warn,  // a warning that is not a failure (a failure always shows the warning mark)
		Deposit,
		Retrieve,
		Sort,
		Restock,
		Sell,
		Undo,  // buy back, undo a learn
		Master,
		Home,
		Template,
		Share,  // saved as a template
		Restore,
		Reset,
		Add,
		Remove,
		Rename,
		Off,
		Fill,
		Dress,
		Remember,  // learned items and outfits
		Hide,
		Done  // saved
	};
	// How it went: Done; Nothing (nothing to do, the icon dimmed: "Nothing to deposit"); Failed (the warning mark and a
	// red rule, whatever the icon).
	enum class Outcome : std::uint8_t
	{
		Done,
		Nothing,
		Failed
	};
	// The page's UI_ICONS name.
	[[nodiscard]] constexpr std::string_view NoticeIcon(Notice a_notice) noexcept
	{
		constexpr std::string_view names[]{ "info", "warn", "deposit", "retrieve", "sort", "restock", "sell", "undo", "master", "home", "template",
			"share", "restore", "reset", "add", "remove", "rename", "off", "fill", "dress", "remember", "hide", "done" };
		const auto i = static_cast<std::size_t>(a_notice);
		return i < std::size(names) ? names[i] : names[0];
	}
}
