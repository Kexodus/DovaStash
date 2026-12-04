#include "UI/WorldMenus.h"

#include "Controller.h"
#include "Game/FormUtil.h"
#include "Home/Areas.h"
#include "Icons/IconService.h"
#include "Sort/SortEngine.h"
#include "UI/AreaPrompt.h"
#include "UI/Labels.h"
#include "UI/MessageBox.h"
#include "UI/SaveTemplate.h"
#include "UI/UIExtensions.h"

namespace dova::ui
{
	namespace
	{
		std::shared_ptr<const WorldMenu> Rebuildable(std::function<std::shared_ptr<WorldMenu>()> a_build)
		{
			auto menu = a_build();
			if (menu) {
				menu->rebuild = [a_build]() { return Rebuildable(a_build); };
			}
			return menu;
		}

		const core::ContainerBinding* FindBinding(RE::FormID a_cellId, const core::FormRef& a_container)
		{
			auto* home = home::HomeRegistry::Get().CurrentIf(a_cellId);
			return home && home->layout ? home->layout->FindContainer(a_container) : nullptr;
		}

		std::string NameOf(const core::FormRef& a_ref)
		{
			auto* ref = game::LookupRef(a_ref);
			return ref ? game::RefName(ref) : a_ref.ToString();
		}

		std::string ContainerStateText(const home::Home& a_home, RE::TESObjectREFR* a_container, const core::FormRef& a_ref)
		{
			const auto* binding = a_home.layout->FindContainer(a_ref);
			if (!binding) {
				std::string state{ kNotManaged };
				state[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(state[0])));
				return state + " (put items in by hand to teach it, or assign categories)";
			}
			if (a_home.layout->IsSellChest(a_ref)) {
				return RoleSummary(DescribeContainer(a_container), 3);
			}
			if (binding->ignored) {
				return "Ignored by Dova Stash";
			}
			if (binding->categories.empty()) {
				const auto summary = RoleSummary(DescribeContainer(a_container), 3);
				return summary.empty() ? "No categories"s : summary;
			}
			std::string state;
			for (const auto& p : binding->categories) {
				state += state.empty() ? PatternLabel(p) : ", " + PatternLabel(p);
			}
			return state;
		}
	}

	WorldMenuUI::WorldMenuUI(std::shared_ptr<IStashUI> a_panel, std::shared_ptr<IStashUI> a_fallback) :
		_panel(std::move(a_panel)),
		_fallback(std::move(a_fallback))
	{}

	void WorldMenuUI::Notify(std::string_view a_message, bool a_failed)
	{
		logger::info("Notify: {}", a_message);
		(void)a_failed;  // the HUD shows a failure like any other line
		ShowNotification(a_message);
	}

	void WorldMenuUI::OnHomeChanged()
	{
		if (_panel) {
			_panel->OnHomeChanged();
		}
	}

	void WorldMenuUI::Confirm(std::string a_question, std::function<void()> a_onYes, std::function<void()> a_onNo)
	{
		ShowMessageBox(a_question, { "Yes", "No" }, [onYes = std::move(a_onYes), onNo = std::move(a_onNo)](std::size_t a_index) {
			if (a_index == 0 && onYes) {
				onYes();
			} else if (a_index != 0 && onNo) {
				onNo();
			}
		});
	}

	void WorldMenuUI::OpenEditor(RE::FormID a_cellId, std::optional<core::FormRef> a_container)
	{
		auto* home = home::HomeRegistry::Get().CurrentIf(a_cellId);
		if (!home || !_panel) {
			return;
		}
		auto* ref = a_container ? game::LookupRef(*a_container) : nullptr;
		if (!home->layout) {
			_panel->OpenSetupPrompt(*home, ref);
		} else if (ref && !home->layout->IsAnyMaster(*a_container)) {
			_panel->OpenContainerMenu(*home, ref);
		} else {
			_panel->OpenMasterMenu(*home, ref);
		}
	}

	void WorldMenuUI::ReopenMaster(RE::FormID a_cellId)
	{
		if (auto* home = home::HomeRegistry::Get().CurrentIf(a_cellId)) {
			OpenMasterMenu(*home, home::CatchAllHere(*home));
		}
	}

	void WorldMenuUI::ReopenContainer(RE::FormID a_cellId, const core::FormRef& a_container)
	{
		auto* home = home::HomeRegistry::Get().CurrentIf(a_cellId);
		auto* ref = game::LookupRef(a_container);
		if (home && ref) {
			OpenContainerMenu(*home, ref);
		}
	}

	void WorldMenuUI::OpenSetupPrompt(home::Home& a_home, RE::TESObjectREFR* a_container)
	{
		if (!CanOpenTopLevel()) {
			return;
		}
		const auto cellId = a_home.cellId;
		const auto ref = game::ToFormRef(a_container);
		auto       menu = std::make_shared<WorldMenu>();
		menu->title = a_home.name;
		std::string note;

		if (a_home.backup) {
			menu->items.push_back({ .text = std::format(kRestoreLastSetup, a_home.backup->date),
				.action = [cellId]() { Controller::Get().RestoreBackup(cellId); } });
		}
		if (ref) {
			menu->items.push_back({ .text = std::format(kMakeMasterSetup, game::RefName(a_container)),
				.action = [cellId, ref = *ref]() { Controller::Get().MakeMaster(cellId, ref); } });
		}
		if (const auto* best = a_home.BestTemplate()) {
			const auto  author = AuthorOf(best->layout);
			const auto* fit = home::HomeRegistry::Get().BestTemplateFit(a_home);
			const bool  mayNotFit = fit && !fit->fits;
			note = std::format("\nTemplate available: {} (by {}){}", best->layout.name, author, mayNotFit ? std::format(", {}", kMayNotFit) : ""s);
			menu->items.push_back({
				.text = std::format("Use template \"{}\" ({})", best->layout.name, mayNotFit ? std::string(kMayNotFit) : "by " + author),
				.boxText = std::format("Use template \"{}\"", best->layout.name),
				.action = [this, cellId, mayNotFit, question = TemplateQuestion(a_home), ref]() {
					if (!mayNotFit) {
						Controller::Get().UseTemplate(cellId);
						return;
					}
					Confirm(question, [cellId]() { Controller::Get().UseTemplate(cellId); }, [this, cellId, ref]() {
						if (auto* current = home::HomeRegistry::Get().CurrentIf(cellId)) {
							OpenSetupPrompt(*current, ref ? game::LookupRef(*ref) : nullptr);
						}
					});
				},
			});
		}
		menu->body = menu->items.empty() ? std::format("Dova Stash: {}", a_home.name) : std::format("Dova Stash: set up {}?{}", a_home.name, note);
		if (const auto offer = home::HomeRegistry::Get().OfferArea()) {
			menu->items.push_back({ .text = std::format(kAddArea, offer->homeName), .action = [cellId]() { AddAreaNamed(cellId); } });
		}
		if (menu->items.empty()) {
			Notify(std::format("Dova Stash: press {} at a container to set up this home", Controller::HotkeyName()));
			return;
		}
		if (_panel) {
			menu->items.push_back({ .text = kOpenPanel, .action = [this, cellId, ref]() { OpenEditor(cellId, ref); } });
		}
		if (!Present(std::move(menu), true) && _fallback) {
			_fallback->OpenSetupPrompt(a_home, a_container);
		}
	}

	void WorldMenuUI::OpenMasterMenu(home::Home& a_home, RE::TESObjectREFR* a_master)
	{
		if (!CanOpenTopLevel()) {
			return;
		}
		const auto cellId = a_home.cellId;
		const bool masterAway = !a_master && a_home.layout && a_home.layout->master;
		auto       menu = std::make_shared<WorldMenu>();
		menu->title = masterAway ? std::format("{} ({})", a_home.name, kMasterNotHere) : a_home.name;
		menu->body = masterAway ? std::format("Dova Stash: {} ({})", a_home.name, kMasterNotHere) : std::format("Dova Stash: {}", a_home.name);

		// Top-level home menu stays focused on daily actions so it fits one page cleanly.
		menu->items.push_back({ .text = "Deposit", .action = [cellId]() { Controller::Get().RunOperation(cellId, sort::Op::Deposit); } });
		if (sort::Restocks(a_home)) {
			menu->items.push_back({ .text = "Restock", .action = [cellId]() { Controller::Get().RunOperation(cellId, sort::Op::Restock); } });
		}
		menu->items.push_back({ .text = "Sort all", .action = [cellId]() { Controller::Get().RunOperation(cellId, sort::Op::SortAll); } });
		menu->items.push_back({ .text = "Retrieve...", .action = [this, cellId]() { OpenRetrieve(cellId); } });
		menu->items.push_back({ .text = "Advanced...", .action = [this, cellId]() { OpenAdvanced(cellId); } });
		if (a_home.layout && a_home.layout->HasSellChest()) {
			for (auto& [text, action] : SellEntries(a_home, std::nullopt, [this, cellId]() { ReopenMaster(cellId); })) {
				menu->items.push_back({ .text = std::move(text), .action = std::move(action) });
			}
		}

		if (!Present(std::move(menu), true) && _fallback) {
			_fallback->OpenMasterMenu(a_home, a_master);
		}
	}

	void WorldMenuUI::OpenAdvanced(RE::FormID a_cellId)
	{
		auto* home = home::HomeRegistry::Get().CurrentIf(a_cellId);
		if (!home || !home->layout) {
			return;
		}
		auto menu = std::make_shared<WorldMenu>();
		menu->title = "Advanced";
		menu->body = std::format("Dova Stash: {}: Advanced", home->name);
		menu->onBack = [this, a_cellId]() { ReopenMaster(a_cellId); };

		menu->items.push_back({ .text = "Browse containers...", .action = [this, a_cellId]() { OpenBrowse(a_cellId); } });
		if (home->BestTemplate()) {
			menu->items.push_back({ .text = TemplateEntry(*home),
				.action = [this, a_cellId, ask = AskBeforeTemplate(*home), question = TemplateQuestion(*home)]() {
					if (ask) {
						Confirm(question, [a_cellId]() { Controller::Get().UseTemplate(a_cellId); }, [this, a_cellId]() { OpenAdvanced(a_cellId); });
					} else {
						Controller::Get().UseTemplate(a_cellId);
					}
				} });
		}
		menu->items.push_back({ .text = kSaveAsTemplate, .action = [this, a_cellId]() { SaveAsTemplate(a_cellId, [this, a_cellId]() { OpenAdvanced(a_cellId); }); } });

		const bool textBox = uiext::IsInstalled();
		if (auto* master = home::CatchAllHere(*home); master && textBox) {
			if (const auto masterRef = game::ToFormRef(master)) {
				menu->items.push_back({ .text = std::format("Rename {}...", game::RefName(master)),
					.action = [this, a_cellId, ref = *masterRef]() { OpenRename(a_cellId, ref); } });
				if (HasCustomName(master)) {
					menu->items.push_back({ .text = "Restore original name",
						.action = [a_cellId, ref = *masterRef]() { Controller::Get().SetLabel(a_cellId, ref, {}); } });
				}
			}
		}
		if (const auto* area = home->extra ? home->HereArea() : nullptr) {
			if (textBox) {
				menu->items.push_back({ .text = std::format(kRenameArea, area->name),
					.action = [this, a_cellId, cell = area->cell, name = area->name]() {
						if (!RenameAreaNamed(a_cellId, cell, name)) {
							Notify("Dova Stash: close the open menu first", true);
						}
					} });
			}
			menu->items.push_back({ .text = std::format(kRemoveArea, home->DisplayName()),
				.action = [this, a_cellId, cell = area->cell, question = std::format(kConfirmRemoveArea, area->name, home->DisplayName())]() {
					Confirm(question, [a_cellId, cell]() { Controller::Get().RemoveArea(a_cellId, cell); }, [this, a_cellId]() { OpenAdvanced(a_cellId); });
				} });
		}
		menu->items.push_back({ .text = "Reset home...",
			.action = [this, a_cellId, name = home->name]() {
				Confirm(std::format(kConfirmResetHome, name), [a_cellId]() { Controller::Get().ResetHome(a_cellId); }, [this, a_cellId]() { OpenAdvanced(a_cellId); });
			} });
		if (_panel) {
			menu->items.push_back({ .text = kOpenPanel, .action = [this, a_cellId, master = home->layout->master]() { OpenEditor(a_cellId, master); } });
		}
		Present(std::move(menu), false);
	}

	void WorldMenuUI::OpenContainerMenu(home::Home& a_home, RE::TESObjectREFR* a_container)
	{
		const auto ref = game::ToFormRef(a_container);
		if (!ref || !a_home.layout || !CanOpenTopLevel()) {
			return;
		}
		const auto  cellId = a_home.cellId;
		const auto& layout = *a_home.layout;
		const auto* binding = layout.FindContainer(*ref);
		const auto  name = game::RefName(a_container);
		const bool  sellChest = layout.IsSellChest(*ref);
		const auto  learned = static_cast<std::size_t>(std::ranges::count_if(layout.learned, [&](const auto& p) { return p.second == *ref; }));

		auto summary = RoleSummaryFitting(DescribeContainer(a_container));
		if (summary.empty()) {
			summary = binding && binding->ignored ? "ignored" : kNotManaged;
		}

		auto menu = std::make_shared<WorldMenu>();
		menu->title = name;
		menu->body = std::format("Dova Stash: {}\n{}", name, ContainerStateText(a_home, a_container, *ref));

		// Top-level container menu stays tight: daily actions first, rare setup grouped under Container setup...
		menu->items.push_back({
			.text = std::format("{} ({})", kCategoriesEntry, summary),
			.boxText = kCategoriesEntry,
			.action = [this, cellId, ref = *ref]() { OpenAssignGroups(cellId, ref); },
			.icon = icons::ForContainer(layout, a_container),
		});
		menu->items.push_back({ .text = std::format("Open {}", name), .action = [cellId, ref = *ref]() { Controller::Get().Browse(cellId, ref); } });
		if (sellChest) {
			for (auto& [text, action] : SellEntries(a_home, *ref, [this, cellId, ref = *ref]() { ReopenContainer(cellId, ref); })) {
				menu->items.push_back({ .text = std::move(text), .action = std::move(action) });
			}
		}
		if (learned > 0) {
			menu->items.push_back({ .text = std::format(kLearnedEntry, learned), .action = [this, cellId, ref = *ref]() { OpenLearned(cellId, ref); } });
		}
		menu->items.push_back({ .text = kContainerSetupEntry, .action = [this, cellId, ref = *ref]() { OpenContainerSetup(cellId, ref); } });
		if (_panel) {
			menu->items.push_back({ .text = kOpenPanel, .action = [this, cellId, ref = *ref]() { OpenEditor(cellId, ref); } });
		}

		if (!Present(std::move(menu), true) && _fallback) {
			_fallback->OpenContainerMenu(a_home, a_container);
		}
	}

	void WorldMenuUI::OpenContainerSetup(RE::FormID a_cellId, const core::FormRef& a_container)
	{
		auto* home = home::HomeRegistry::Get().CurrentIf(a_cellId);
		auto* container = game::LookupRef(a_container);
		if (!home || !home->layout || !container) {
			return;
		}
		const auto& layout = *home->layout;
		const auto* binding = layout.FindContainer(a_container);
		const auto  name = game::RefName(container);
		const bool  sellChest = layout.IsSellChest(a_container);
		const bool  ignored = binding && binding->ignored;
		const auto  learned = static_cast<std::size_t>(std::ranges::count_if(layout.learned, [&](const auto& p) { return p.second == a_container; }));
		const auto  backHere = [this, a_cellId, a_container]() { OpenContainerSetup(a_cellId, a_container); };

		auto menu = std::make_shared<WorldMenu>();
		menu->title = std::format("{}: Setup", name);
		menu->body = std::format("Dova Stash: {}: Setup", name);
		menu->onBack = [this, a_cellId, a_container]() { ReopenContainer(a_cellId, a_container); };

		if (uiext::IsInstalled()) {
			menu->items.push_back({ .text = "Rename...", .action = [this, a_cellId, a_container]() { OpenRename(a_cellId, a_container); } });
			if (HasCustomName(container)) {
				menu->items.push_back({ .text = "Restore original name", .action = [a_cellId, a_container]() { Controller::Get().SetLabel(a_cellId, a_container, {}); } });
			}
		}
		if (binding && !binding->categories.empty()) {
			menu->items.push_back({ .text = kClearCategoriesEntry,
				.action = [a_cellId, a_container, backHere, question = std::format(kConfirmClearCategories, name)]() {
					Confirm(question, [a_cellId, a_container]() { Controller::Get().ClearCategories(a_cellId, a_container); }, backHere);
				} });
		}
		menu->items.push_back({ .text = ignored ? "Stop ignoring" : "Ignore",
			.action = [a_cellId, a_container, ignored]() { Controller::Get().SetIgnored(a_cellId, a_container, !ignored); } });
		if (sellChest) {
			menu->items.push_back({ .text = kNotSellChest, .action = [a_cellId, a_container]() { Controller::Get().SetSellChest(a_cellId, a_container, false); } });
		} else if (!ignored) {
			menu->items.push_back({ .text = kMakeSellChest,
				.action = [a_cellId, a_container, backHere, question = SellChestQuestion(name)]() {
					Confirm(question, [a_cellId, a_container]() { Controller::Get().SetSellChest(a_cellId, a_container, true); }, backHere);
				} });
		}
		if (binding || learned > 0) {
			menu->items.push_back({ .text = "Remove...",
				.action = [a_cellId, a_container, backHere, question = std::format(kConfirmRemove, name, kRemoveExplained)]() {
					Confirm(question, [a_cellId, a_container]() { Controller::Get().RemoveContainer(a_cellId, a_container); }, backHere);
				} });
		}
		const auto* area = home->MultiCell() ? home::AreaOf(*home, container) : nullptr;
		if (area && !area->main) {
			menu->items.push_back({ .text = std::format(kMakeAreaMasterEntry, area->name),
				.action = [a_cellId, a_container, areaCell = area->cell, backHere, question = MakeAreaMasterQuestion(name, area->name, binding || learned > 0)]() {
					Confirm(question, [a_cellId, a_container, areaCell]() { Controller::Get().MakeAreaMaster(a_cellId, a_container, areaCell); }, backHere);
				} });
		} else {
			menu->items.push_back({ .text = kMakeMasterEntry,
				.action = [a_cellId, a_container, backHere, question = MakeMasterQuestion(name, binding || learned > 0)]() {
					Confirm(question, [a_cellId, a_container]() { Controller::Get().MakeMaster(a_cellId, a_container); }, backHere);
				} });
		}

		Present(std::move(menu), false);
	}

	void WorldMenuUI::OpenRetrieve(RE::FormID a_cellId)
	{
		auto* home = home::HomeRegistry::Get().CurrentIf(a_cellId);
		if (!home || !home->layout) {
			return;
		}
		const auto   counts = sort::CountByCategory(*home);
		std::int32_t total = 0;
		for (const auto& [id, n] : counts) {
			total += n;
		}
		if (total == 0) {
			Notify("Dova Stash: nothing to retrieve");
			return;
		}

		auto menu = std::make_shared<WorldMenu>();
		menu->title = "Retrieve";
		menu->body = "Dova Stash: Retrieve";
		menu->onBack = [this, a_cellId]() { ReopenMaster(a_cellId); };

		menu->items.push_back({
			.text = std::format("Everything ({})", total),
			.action = [this, a_cellId, total]() {
				if (total <= kRetrieveAllAskAbove) {
					Controller::Get().RunOperation(a_cellId, sort::Op::Retrieve, "*");
					return;
				}
				Confirm(std::format(kConfirmRetrieveAll, total), [a_cellId]() { Controller::Get().RunOperation(a_cellId, sort::Op::Retrieve, "*"); },
					[this, a_cellId]() { OpenRetrieve(a_cellId); });
			},
			.icon = icons::ForPattern("*"),
		});
		for (const auto& root : RootCategories()) {
			const auto all = root + ".*";
			const auto n = CountMatching(counts, all);
			if (n == 0) {
				continue;
			}
			const auto children = ChildCategories(root);
			const auto populated = std::ranges::count_if(children, [&](const std::string& id) { return CountMatching(counts, id + ".*") > 0; });
			if (populated <= 1) {
				menu->items.push_back({ .text = std::format("{} ({})", CategoryName(root), n),
					.action = [a_cellId, all]() { Controller::Get().RunOperation(a_cellId, sort::Op::Retrieve, all); },
					.icon = icons::ForCategory(root) });
			} else {
				menu->items.push_back({ .text = std::format("{}... ({})", CategoryName(root), n),
					.action = [this, a_cellId, root]() { OpenRetrieveGroup(a_cellId, root); },
					.icon = icons::ForCategory(root) });
			}
		}
		Present(std::move(menu), false);
	}

	void WorldMenuUI::OpenRetrieveGroup(RE::FormID a_cellId, const std::string& a_root)
	{
		auto* home = home::HomeRegistry::Get().CurrentIf(a_cellId);
		if (!home || !home->layout) {
			return;
		}
		const auto counts = sort::CountByCategory(*home);
		const auto all = a_root + ".*";
		auto       menu = std::make_shared<WorldMenu>();
		menu->title = std::format("Retrieve: {}", CategoryName(a_root));
		menu->body = std::format("Dova Stash: Retrieve: {}", CategoryName(a_root));
		menu->onBack = [this, a_cellId]() { OpenRetrieve(a_cellId); };

		menu->items.push_back({ .text = std::format("All {} ({})", CategoryName(a_root), CountMatching(counts, all)),
			.action = [a_cellId, all]() { Controller::Get().RunOperation(a_cellId, sort::Op::Retrieve, all); },
			.icon = icons::ForCategory(a_root) });
		for (const auto& id : ChildCategories(a_root)) {
			const auto pattern = id + ".*";
			if (const auto n = CountMatching(counts, pattern); n > 0) {
				menu->items.push_back({ .text = std::format("{} ({})", CategoryName(id), n),
					.action = [a_cellId, pattern]() { Controller::Get().RunOperation(a_cellId, sort::Op::Retrieve, pattern); },
					.icon = icons::ForCategory(id) });
			}
		}
		Present(std::move(menu), false);
	}

	void WorldMenuUI::OpenBrowse(RE::FormID a_cellId)
	{
		auto* home = home::HomeRegistry::Get().CurrentIf(a_cellId);
		if (!home || !home->layout) {
			return;
		}
		auto       menu = std::make_shared<WorldMenu>();
		menu->title = "Browse containers";
		menu->body = "Dova Stash: Browse containers";
		menu->onBack = [this, a_cellId]() { OpenAdvanced(a_cellId); };
		menu->groupWhenLong = true;

		const bool byArea = home->areas.size() > 1;
		auto       add = [&](const core::FormRef& a_ref, const std::string& a_what, std::string a_group) {
            auto* ref = game::LookupRef(a_ref);
            if (!ref || ref->IsDisabled()) {
                return;
            }
            menu->items.push_back({
                .text = BrowseEntryText(ref, a_what),
                .action = [a_cellId, a_ref]() { Controller::Get().Browse(a_cellId, a_ref); },
                .icon = icons::ForContainer(*home->layout, ref),
                .group = std::move(a_group),
            });
		};
		if (home->layout->master) {
			add(*home->layout->master, "master", {});
		}
		for (const auto& [m, role] : AreaMasterRoles(*home)) {
			add(m, role, {});
		}
		for (const auto& c : home->layout->containers) {
			if (c.ignored) {
				continue;
			}
			auto*      ref = game::LookupRef(c.ref);
			const auto summary = RoleSummary(DescribeContainer(ref), 2);
			std::string group = "Other";
			if (const auto* area = byArea ? home::AreaOf(*home, ref) : nullptr) {
				group = area->name;
			} else if (!byArea && !c.categories.empty()) {
				auto id = std::string_view(c.categories.front());
				if (id.ends_with(".*")) {
					id.remove_suffix(2);
				}
				if (!id.empty() && id != "*") {
					group = CategoryName(RootOf(id));
				}
			}
			add(c.ref, summary.empty() ? c.label : summary, std::move(group));
		}
		if (menu->items.empty()) {
			Notify("Dova Stash: no containers to open");
			return;
		}
		Present(std::move(menu), false);
	}

	void WorldMenuUI::OpenAssignGroups(RE::FormID a_cellId, const core::FormRef& a_container, std::size_t a_page)
	{
		if (RootCategories().empty()) {
			Notify("Dova Stash: no categories are loaded (see DovaStash.log)", true);
			return;
		}
		const auto menu = Rebuildable([this, a_cellId, a_container]() {
			const auto* binding = FindBinding(a_cellId, a_container);
			const auto  learned = LearnedOf(a_cellId, a_container);
			const auto  roots = RootCategories();
			const auto  name = NameOf(a_container);
			auto        m = std::make_shared<WorldMenu>();
			m->title = std::format("{}: Categories", name);
			m->body = std::format("Dova Stash: {}: Categories", name);
			m->onBack = [this, a_cellId, a_container]() { ReopenContainer(a_cellId, a_container); };

			for (std::size_t i = 0; i < roots.size(); ++i) {
				const auto& root = roots[i];
				const auto  children = ChildCategories(root);
				const auto  all = root + ".*";
				auto        mark = kMarkNone;
				if (HasPattern(binding, all) || HasPattern(binding, "*") || (children.empty() && Covers(binding, root))) {
					mark = kMarkAll;
				} else if (Covers(binding, root) || std::ranges::any_of(children, [&](const std::string& id) { return Covers(binding, id); })) {
					mark = kMarkSome;
				}
				if (children.empty()) {
					m->items.push_back({ .text = std::format("{} {}{}", mark, CategoryName(root), LearnedSuffix(learned, all)),
						.action = [a_cellId, a_container, all]() { Controller::Get().ToggleCategory(a_cellId, a_container, all); },
						.icon = icons::ForCategory(root),
						.toggle = true });
				} else {
					const auto rootPage = i / kOptionsPerPage;
					m->items.push_back({ .text = std::format("{} {}...{}", mark, CategoryName(root), LearnedSuffix(learned, all)),
						.action = [this, a_cellId, a_container, root, rootPage]() { OpenAssignGroup(a_cellId, a_container, root, rootPage); },
						.icon = icons::ForCategory(root) });
				}
			}
			return m;
		});
		Present(menu, false, a_page);
	}

	void WorldMenuUI::OpenAssignGroup(RE::FormID a_cellId, const core::FormRef& a_container, const std::string& a_root, std::size_t a_rootPage, std::size_t a_page)
	{
		const auto menu = Rebuildable([this, a_cellId, a_container, a_root, a_rootPage]() {
			const auto* binding = FindBinding(a_cellId, a_container);
			const auto  all = a_root + ".*";
			const auto  learned = LearnedOf(a_cellId, a_container);
			const auto  name = NameOf(a_container);
			const auto  toggle = [a_cellId, a_container](std::string a_pattern) {
                return [a_cellId, a_container, pattern = std::move(a_pattern)]() { Controller::Get().ToggleCategory(a_cellId, a_container, pattern); };
			};

			auto m = std::make_shared<WorldMenu>();
			m->title = std::format("{}: {}", name, CategoryName(a_root));
			m->body = std::format("Dova Stash: {}: {}", name, CategoryName(a_root));
			m->onBack = [this, a_cellId, a_container, a_rootPage]() { OpenAssignGroups(a_cellId, a_container, a_rootPage); };

			const auto allMark = HasPattern(binding, all) ? "[x]" : Covers(binding, a_root) ? "[+]" : "[ ]";
			m->items.push_back({ .text = std::format("{} All {}", allMark, CategoryName(a_root)), .action = toggle(all), .icon = icons::ForCategory(a_root), .toggle = true });
			for (const auto& id : ChildCategories(a_root)) {
				const auto mark = HasPattern(binding, id) ? "[x]" : Covers(binding, id) ? "[+]" : "[ ]";
				m->items.push_back({ .text = std::format("{} {}{}", mark, CategoryName(id), LearnedSuffix(learned, id + ".*")),
					.action = toggle(id),
					.icon = icons::ForCategory(id),
					.toggle = true });
			}
			return m;
		});
		Present(menu, false, a_page);
	}

	void WorldMenuUI::OpenRename(RE::FormID a_cellId, const core::FormRef& a_container)
	{
		if (game::LookupRef(a_container) && !RenameContainerNamed(a_cellId, a_container)) {
			Notify("Dova Stash: close the open menu first", true);
		}
	}

	void WorldMenuUI::OpenLearned(RE::FormID a_cellId, const core::FormRef& a_container, std::size_t a_page)
	{
		auto* home = home::HomeRegistry::Get().CurrentIf(a_cellId);
		if (!home || !home->layout) {
			return;
		}
		auto        menu = std::make_shared<WorldMenu>();
		std::size_t count = 0;
		for (const auto& [item, container] : home->layout->learned) {
			if (!(container == a_container)) {
				continue;
			}
			++count;
			auto*       form = game::LookupForm(item);
			std::string name = form && form->GetName() && *form->GetName() ? form->GetName() : item.ToString();
			const auto  page = count / kOptionsPerPage;
			menu->items.push_back({ .text = std::format("Forget {}", name),
				.action = [this, a_cellId, a_container, item, page]() {
					Controller::Get().RemoveLearned(a_cellId, item);
					OpenLearned(a_cellId, a_container, page);
				} });
		}
		if (count == 0) {
			ReopenContainer(a_cellId, a_container);
			return;
		}
		const auto name = NameOf(a_container);
		menu->title = std::format("{}: Learned items", name);
		menu->body = std::format("Dova Stash: {}: Learned items", name);
		menu->onBack = [this, a_cellId, a_container]() { ReopenContainer(a_cellId, a_container); };
		menu->items.insert(menu->items.begin(), WorldItem{ .text = ForgetAllEntry(count),
													.action = [this, a_cellId, a_container, count, name]() {
														Confirm(ForgetLearnedQuestion(count, name),
															[this, a_cellId, a_container]() {
																Controller::Get().ForgetLearned(a_cellId, a_container);
																ReopenContainer(a_cellId, a_container);
															},
															[this, a_cellId, a_container]() { OpenLearned(a_cellId, a_container); });
													} });
		Present(std::move(menu), false, a_page);
	}
}
