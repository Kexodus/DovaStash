#include "UI/ListUI.h"

#include "Controller.h"
#include "Icons/IconService.h"
#include "UI/ArmorSetMenu.h"
#include "UI/DisplayMenu.h"
#include "UI/Labels.h"
#include "UI/MessageBox.h"
#include "UI/UIExtensions.h"

namespace dova::ui
{
	namespace
	{
		std::size_t FirstItem(const WorldMenu& a_menu)
		{
			return a_menu.onBack ? 2 : 1;  // after the header and "< Back"
		}

		// The header ("-- Whitepeak Tower --"; UIListMenu has no unselectable rows, so choosing it does
		// nothing), "< Back" when there is an `onBack`, then the items.
		std::vector<uiext::ListEntry> Entries(const WorldMenu& a_menu)
		{
			std::vector<uiext::ListEntry> entries;
			entries.reserve(a_menu.items.size() + FirstItem(a_menu));
			entries.push_back({ .text = std::format("-- {} --", a_menu.title.empty() ? "Dova Stash"s : a_menu.title), .stayOpen = true });
			if (a_menu.onBack) {
				entries.push_back({ .text = "< Back" });
			}
			for (const auto& item : a_menu.items) {
				entries.push_back({ .text = item.text, .icon = item.icon, .stayOpen = item.toggle && a_menu.rebuild != nullptr });
			}
			return entries;
		}

		bool Show(std::shared_ptr<const WorldMenu> a_menu, std::int32_t a_select = -1);

		// Pages a list longer than uiext::kMaxListEntries (128): ends with "More...", whose "< Back" returns here.
		std::shared_ptr<const WorldMenu> PageOf(const std::shared_ptr<const WorldMenu>& a_all, std::size_t a_start, std::function<void()> a_onBack)
		{
			auto page = std::make_shared<WorldMenu>();
			page->title = a_all->title;
			page->onBack = std::move(a_onBack);
			const auto room = uiext::kMaxListEntries - FirstItem(*page);
			const auto begin = a_all->items.begin() + static_cast<std::ptrdiff_t>(std::min(a_start, a_all->items.size()));
			if (static_cast<std::size_t>(a_all->items.end() - begin) <= room) {
				page->items.assign(begin, a_all->items.end());
				return page;
			}
			const auto shown = room - 1;
			page->items.assign(begin, begin + static_cast<std::ptrdiff_t>(shown));
			page->items.push_back({ .text = "More...",
				.action = [a_all, a_start, shown, back = page->onBack]() {
					const auto again = [a_all, a_start, back]() { Show(PageOf(a_all, a_start, back)); };
					Show(PageOf(a_all, a_start + shown, again));
				} });
			return page;
		}

		bool Show(std::shared_ptr<const WorldMenu> a_menu, std::int32_t a_select)
		{
			if (!a_menu->rebuild && FirstItem(*a_menu) + a_menu->items.size() > uiext::kMaxListEntries) {
				logger::debug("List: \"{}\" has {} items; shown in pages", a_menu->title, a_menu->items.size());
				return Show(PageOf(a_menu, 0, a_menu->onBack), a_select);
			}
			auto               current = std::make_shared<std::shared_ptr<const WorldMenu>>(a_menu);
			uiext::ListOptions options;
			options.logo = true;
			options.select = a_select;
			options.onStay = [current](std::int32_t a_index) {
				const auto menu = *current;
				const auto first = FirstItem(*menu);
				if (a_index >= static_cast<std::int32_t>(first) && static_cast<std::size_t>(a_index) < first + menu->items.size()) {
					const auto& item = menu->items[static_cast<std::size_t>(a_index) - first];
					logger::info("List: toggled \"{}\"", item.text);
					if (item.action) {
						item.action();
					}
					if (auto rebuilt = menu->rebuild ? menu->rebuild() : nullptr) {
						*current = std::move(rebuilt);
					}
				}
				return Entries(**current);
			};
			return uiext::OpenList(
				Entries(*a_menu),
				[current](std::int32_t a_index) {
					const auto menu = *current;
					const auto first = FirstItem(*menu);
					if (a_index == uiext::kNotShown) {
						constexpr auto kMessage = "Dova Stash: the list menu did not open (see DovaStash.log)"sv;
						logger::info("Notify: {}", kMessage);
						ShowNotification(kMessage);
						return;
					}
					if (a_index == 0) {
						logger::info("List: chose the header \"{}\"", menu->title);
						if (!Show(menu, 0)) {
							logger::info("List: \"{}\" could not reopen", menu->title);
						}
						return;
					}
					const bool back = menu->onBack && a_index == 1;
					if (back || a_index < 0 || static_cast<std::size_t>(a_index) >= first + menu->items.size()) {
						logger::info("List: {}", back ? "back" : menu->onBack ? "cancelled (back)" : "cancelled");
						if (menu->onBack) {
							menu->onBack();
						}
						return;
					}
					const auto& item = menu->items[static_cast<std::size_t>(a_index) - first];
					logger::info("List: chose \"{}\"", item.text);
					if (item.action) {
						item.action();
					}
					if (item.toggle && menu->rebuild) {
						if (auto rebuilt = menu->rebuild(); !rebuilt || !Show(std::move(rebuilt), a_index)) {
							logger::info("List: \"{}\" could not reopen", menu->title);
						}
					}
				},
				std::move(options));
		}

		std::shared_ptr<const WorldMenu> RebuildableMenu(std::function<std::shared_ptr<WorldMenu>()> a_build)
		{
			auto menu = a_build();
			if (menu) {
				menu->rebuild = [a_build]() { return RebuildableMenu(a_build); };
			}
			return menu;
		}
	}

	ListUI::ListUI(std::shared_ptr<IStashUI> a_panel, std::shared_ptr<IStashUI> a_fallback, bool a_mannequinPopup) :
		WorldMenuUI(std::move(a_panel), std::move(a_fallback)),
		_mannequinPopup(a_mannequinPopup)
	{}

	bool ListUI::CanOpenTopLevel() const
	{
		if (!uiext::IsBusy()) {
			return true;
		}
		logger::debug("Hotkey: a list is already opening");
		return false;
	}

	bool ListUI::Present(std::shared_ptr<const WorldMenu> a_menu, bool a_topLevel, std::size_t a_page)
	{
		(void)a_page;
		if (Show(std::move(a_menu))) {
			return true;
		}
		if (!a_topLevel) {
			Notify("Dova Stash: close the open menu first", true);
		}
		return false;
	}

	void ListUI::OpenPartOfPrompt(home::Home& a_home, std::string_view a_template)
	{
		if (!CanOpenTopLevel()) {
			return;
		}
		auto menu = std::make_shared<WorldMenu>();
		menu->title = a_home.name;
		menu->items.push_back({ .text = std::format(kUsePartOfTemplate, a_template),
			.action = [cellId = a_home.cellId]() { Controller::Get().UsePartOfTemplate(cellId); } });
		if (!Show(std::move(menu))) {
			IStashUI::OpenPartOfPrompt(a_home, a_template);
		}
	}

	void ListUI::OpenDisplayMenu(const DisplayMenu& a_menu)
	{
		if (a_menu.kind == core::DisplayKind::Mannequin && _mannequinPopup && _panel) {
			_panel->OpenDisplayMenu(a_menu);
			return;
		}
		if (!CanOpenTopLevel()) {
			return;
		}
		const auto openCategories = [this, cellId = a_menu.cellId, ref = a_menu.ref, fit = a_menu.fit, name = a_menu.name]() {
			OpenDisplayCategories(cellId, ref, fit, name);
		};
		auto menu = std::make_shared<WorldMenu>();
		menu->title = a_menu.name;
		for (auto& o : DisplayMenuOptions(a_menu, openCategories)) {
			menu->items.push_back({ .text = std::move(o.text), .action = std::move(o.action), .icon = std::move(o.icon) });
		}
		if (!Show(std::move(menu))) {
			IStashUI::OpenDisplayMenu(a_menu);
		}
	}

	void ListUI::OpenArmorSetMenu(const ArmorSetMenu& a_menu)
	{
		auto menu = std::make_shared<WorldMenu>();
		menu->title = std::format("{}: Armor set", a_menu.name);
		menu->onBack = [cellId = a_menu.cellId, ref = a_menu.ref]() { Controller::Get().ReopenDisplayMenu(cellId, ref); };
		for (const auto& c : a_menu.choices) {
			menu->items.push_back({ .text = c.text,
				.action = [cellId = a_menu.cellId, ref = a_menu.ref, set = c.set]() {
					ChooseArmorSet(cellId, ref, set);
					Controller::Get().ReopenDisplayMenu(cellId, ref);
				} });
		}
		if (a_menu.notShown > 0) {
			menu->items.push_back({ .text = _panel ? "More sets: Dova Stash > Displays"s : std::format("({} more sets)", a_menu.notShown),
				.action = [cellId = a_menu.cellId, ref = a_menu.ref]() { OpenArmorSets(cellId, ref); } });
		}
		if (!Show(std::move(menu))) {
			IStashUI::OpenArmorSetMenu(a_menu);
		}
	}

	void ListUI::OpenDisplayCategories(RE::FormID a_cellId, const core::FormRef& a_display, const core::DisplayFit& a_fit, const std::string& a_name)
	{
		const auto menu = RebuildableMenu([a_cellId, a_display, a_fit, a_name]() {
			const auto patterns = DisplayCategories(a_cellId, a_display);
			auto       m = std::make_shared<WorldMenu>();
			m->title = std::format("{}: Categories", a_name);
			m->onBack = [a_cellId, a_display]() { Controller::Get().ReopenDisplayMenu(a_cellId, a_display); };
			for (const auto& choice : DisplayCategoryChoices(a_fit)) {
				m->items.push_back({ .text = DisplayCategoryEntry(patterns, choice),
					.action = [a_cellId, a_display, choice]() { Controller::Get().ToggleDisplayCategory(a_cellId, a_display, choice); },
					.icon = icons::ForPattern(choice),
					.toggle = true });
			}
			return m;
		});
		Present(menu, false);
	}
}
