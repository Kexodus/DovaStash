#include "UI/MessageBoxUI.h"

#include "UI/MessageBox.h"

namespace dova::ui
{
	void MessageBoxUI::OpenDisplayMenu(const DisplayMenu& a_menu)
	{
		if (a_menu.kind == core::DisplayKind::Mannequin && _mannequinPopup && _panel) {
			_panel->OpenDisplayMenu(a_menu);
			return;
		}
		IStashUI::OpenDisplayMenu(a_menu);
	}

	bool MessageBoxUI::Present(std::shared_ptr<const WorldMenu> a_menu, bool a_topLevel, std::size_t a_page)
	{
		(void)a_topLevel;
		if (!a_menu) {
			return false;
		}
		auto makeOption = [this, a_menu](const WorldItem& a_item, std::size_t a_index) {
			auto action = a_item.action;
			if (a_item.toggle && a_menu->rebuild) {
				const auto page = a_index / kOptionsPerPage;
				action = [this, act = std::move(action), rebuild = a_menu->rebuild, page]() {
					if (act) {
						act();
					}
					if (auto rebuilt = rebuild()) {
						Present(std::move(rebuilt), false, page);
					}
				};
			}
			return MenuOption{ a_item.BoxLabel(), std::move(action) };
		};

		// Long Browse lists (> 3 pages): keep ungrouped entries (masters) at top, then one "<group> (N)..." per group.
		if (a_menu->groupWhenLong && a_menu->items.size() > 3 * kOptionsPerPage) {
			std::vector<MenuOption>                                      options;
			std::vector<std::pair<std::string, std::vector<MenuOption>>> groups;
			std::size_t                                                  groupedCount = 0;
			for (std::size_t i = 0; i < a_menu->items.size(); ++i) {
				const auto& item = a_menu->items[i];
				if (item.group.empty()) {
					options.push_back(makeOption(item, i));
					continue;
				}
				++groupedCount;
				auto it = std::ranges::find_if(groups, [&](const auto& a_group) { return a_group.first == item.group; });
				if (it == groups.end()) {
					groups.emplace_back(item.group, std::vector<MenuOption>{});
					it = std::prev(groups.end());
				}
				it->second.push_back(makeOption(item, i));
			}
			for (auto& [group, members] : groups) {
				options.push_back({ std::format("{} ({})...", group, members.size()),
					[this, a_menu, group, members]() {
						ShowOptions(std::format("{}: {}", a_menu->body, group), members, [this, a_menu]() { Present(a_menu, false); });
					} });
			}
			logger::debug("Browse containers: {} containers in {} groups", groupedCount, groups.size());
			ShowOptions(a_menu->body, std::move(options), a_menu->onBack, a_page);
			return true;
		}

		std::vector<MenuOption> options;
		options.reserve(a_menu->items.size());
		for (std::size_t i = 0; i < a_menu->items.size(); ++i) {
			options.push_back(makeOption(a_menu->items[i], i));
		}
		ShowOptions(a_menu->body, std::move(options), a_menu->onBack, a_page);
		return true;
	}
}
