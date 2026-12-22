#include "UI/Panel/PanelModel.h"

#include "UI/Panel/ModelEvents.h"

#include "Controller.h"
#include "Events/EventSinks.h"
#include "Game/Displays.h"
#include "Game/Eligibility.h"
#include "Game/ItemAdapter.h"
#include "Game/FormUtil.h"
#include "Home/HomeRegistry.h"
#include "Home/Store.h"
#include "Home/TemplateDisplays.h"
#include "Icons/IconService.h"
#include "Settings.h"
#include "Integrations/QuickLoot.h"
#include "Sort/SellChest.h"
#include "Sort/CraftingStorage.h"
#include "Sort/SortEngine.h"
#include "UI/Panel/KeyCapture.h"
#include "UI/Panel/Strings.h"

#include <DovaStash/Version.h>

namespace dova::ui::panel
{
	namespace
	{
		std::string Capitalize(std::string a_text)
		{
			if (!a_text.empty() && a_text[0] >= 'a' && a_text[0] <= 'z') {
				a_text[0] = static_cast<char>(a_text[0] - 'a' + 'A');
			}
			return a_text;
		}

		std::string CategoryName(std::string_view a_id)
		{
			const auto* cat = home::Store::Get().Categories().Find(a_id);
			if (cat && !cat->name.empty()) {
				return cat->name;
			}
			const auto dot = a_id.rfind('.');
			return Capitalize(std::string(dot == std::string_view::npos ? a_id : a_id.substr(dot + 1)));
		}

		std::string PatternLabel(std::string_view a_pattern)
		{
			return PatternName(a_pattern, [](std::string_view a_id) -> std::optional<std::string> { return CategoryName(a_id); });
		}

		std::vector<core::Diagnostic> Dedupe(const std::vector<core::Diagnostic>& a_items)
		{
			std::vector<core::Diagnostic> out;
			std::set<std::string>         seen;
			for (const auto& d : a_items) {
				if (seen.insert(d.ToString()).second) {
					out.push_back(d);
				}
			}
			return out;
		}

		std::string RuntimeName()
		{
			switch (REL::Module::GetRuntime()) {
			case REL::Module::Runtime::AE:
				return text::kRuntimeAE;
			case REL::Module::Runtime::SE:
				return text::kRuntimeSE;
			case REL::Module::Runtime::VR:
				return text::kRuntimeVR;
			default:
				return text::kRuntimeOther;
			}
		}
	}

	std::string PatternName(std::string_view a_pattern, const std::function<std::optional<std::string>(std::string_view)>& a_nameOf)
	{
		if (a_pattern == "*") {
			return text::kEverything;
		}
		if (a_pattern.ends_with(".*")) {
			const auto name = a_nameOf(a_pattern.substr(0, a_pattern.size() - 2));
			return name ? std::format(text::kAllOf, *name) : std::string(a_pattern);
		}
		const auto name = a_nameOf(a_pattern);
		return name ? *name : std::string(a_pattern);
	}

	std::string PatternName(const CategoryTree& a_tree, std::string_view a_pattern)
	{
		return PatternName(a_pattern, [&](std::string_view a_id) -> std::optional<std::string> {
			const auto it = std::ranges::find_if(a_tree.nodes, [&](const CategoryNode& n) { return core::IEquals(n.id, a_id); });
			return it != a_tree.nodes.end() ? std::optional<std::string>(it->name) : std::nullopt;
		});
	}

	PanelModel& PanelModel::Get()
	{
		static PanelModel model;
		return model;
	}

	// --- any thread ------------------------------------------------------------------------------------

	std::shared_ptr<const HomeSnapshot> PanelModel::Home() const
	{
		std::scoped_lock lock(_lock);
		return _home;
	}

	std::shared_ptr<const GlobalSnapshot> PanelModel::Global() const
	{
		std::scoped_lock lock(_lock);
		return _global;
	}

	void PanelModel::RequestRefresh(Refresh a_refresh)
	{
		if (a_refresh == Refresh::Full) {
			_fullQueued = true;
		}
		if (_refreshQueued.exchange(true)) {
			return;  // a rebuild is already queued; it picks up _fullQueued
		}
		auto* tasks = SKSE::GetTaskInterface();
		if (!tasks) {
			_refreshQueued = false;
			return;
		}
		tasks->AddTask([this]() {
			_refreshQueued = false;
			Rebuild(_fullQueued.exchange(false) ? Refresh::Full : Refresh::Light);
		});
	}

	// --- main thread -----------------------------------------------------------------------------------

	void PanelModel::Focus(std::uint32_t a_cellId, std::optional<core::FormRef> a_container, Tab a_tab)
	{
		_focusCell = a_cellId;
		_focus = std::move(a_container);
		_focusTab = a_tab;
		++_focusSerial;
		Rebuild(Refresh::Full);
	}

	std::shared_ptr<const CategoryTree> PanelModel::Categories()
	{
		if (_categories && _categoriesSerial == home::Store::Get().CategoriesSerial()) {
			return _categories;
		}
		_categoriesSerial = home::Store::Get().CategoriesSerial();
		auto tree = std::make_shared<CategoryTree>();

		std::unordered_map<std::string, std::size_t> index;
		std::function<std::size_t(const std::string&)> ensure = [&](const std::string& a_id) -> std::size_t {
			if (const auto it = index.find(a_id); it != index.end()) {
				return it->second;
			}
			std::optional<std::size_t> parent;
			if (const auto dot = a_id.rfind('.'); dot != std::string::npos) {
				parent = ensure(a_id.substr(0, dot));
			}
			const auto self = tree->nodes.size();
			tree->nodes.push_back(CategoryNode{ a_id, CategoryName(a_id), {} });
			index.emplace(a_id, self);
			if (parent) {
				tree->nodes[*parent].children.push_back(self);
			} else {
				tree->roots.push_back(self);
			}
			return self;
		};
		const auto& set = home::Store::Get().Categories();
		for (const auto& c : set.Categories()) {
			if (!c.user) {
				ensure(c.id);
			}
		}
		// The player's filters (DESIGN §7.3) after the shipped ones: under the group they name ("Books" > "Journals"),
		// else under one "Filters" group. Their ids stay "user.<slug>".
		for (const auto& c : set.Categories()) {
			if (!c.user || index.contains(c.id)) {
				continue;
			}
			const auto parent = !c.parent.empty() && index.contains(c.parent) ? index.at(c.parent) : ensure(std::string(core::kUserCategoryRoot));
			const auto self = tree->nodes.size();
			tree->nodes.push_back(CategoryNode{ c.id, c.name.empty() ? c.id : c.name, {} });
			index.emplace(c.id, self);
			tree->nodes[parent].children.push_back(self);
		}
		if (const auto it = index.find(std::string(core::kUserCategoryRoot)); it != index.end() && !set.Find(core::kUserCategoryRoot)) {
			tree->nodes[it->second].name = text::kFiltersGroup;
		}
		_categories = std::move(tree);
		return _categories;
	}

	void PanelModel::Rebuild(Refresh a_refresh)
	{
		auto snap = std::make_shared<HomeSnapshot>();
		snap->serial = ++_serial;
		snap->categories = Categories();
		{
			auto& store = home::Store::Get();
			// Where each is used (a filter is an object, DESIGN §7.3): worked out afresh from every home's layout, the homes in
			// memory and the global keep rules, so it never drifts.
			const auto& registry = home::HomeRegistry::Get();
			const auto  uses = registry.FilterUses();
			std::map<core::FormRef, std::string> homeNames;
			const auto homeName = [&](const core::FormRef& a_cell) -> const std::string& {
				auto it = homeNames.find(a_cell);
				if (it == homeNames.end()) {
					it = homeNames.emplace(a_cell, registry.HomeNameOf(a_cell)).first;
				}
				return it->second;
			};
			for (const auto& c : store.Categories().Categories()) {
				if (c.user) {
					FilterRow row{ c.id, c.name, c.parent, core::FilterFromCategory(c), {} };
					for (const auto& u : core::UsesOf(uses, c.id)) {
						row.uses.push_back(FilterUseRow{ std::string(core::ToString(u.kind)), u.label, u.home ? homeName(*u.home) : std::string{},
							u.home ? u.home->ToString() : std::string{}, u.ref ? u.ref->ToString() : std::string{} });
					}
					snap->filters.push_back(std::move(row));
				}
			}
			switch (store.FilterFileState()) {
			case home::Store::FiltersState::Missing:
				snap->filtersProblem = "missing";
				break;
			case home::Store::FiltersState::Broken:
				snap->filtersProblem = "broken";
				break;
			case home::Store::FiltersState::Ok:
				break;
			}
			if (!snap->filtersProblem.empty()) {
				snap->filtersBackup = store.FiltersBackupDate();
			}
		}
		snap->focusSerial = _focusSerial;
		snap->focusTab = _focusTab;
		snap->globalKeep = home::Store::Get().GlobalKeep();
		if (auto* player = game::Player()) {
			std::set<std::string> seen;
			for (const auto& [object, count] : player->GetInventoryCounts()) {
				const char* name = object && count > 0 ? object->GetName() : nullptr;
				const auto  ref = name && *name ? game::ToFormRef(object) : std::nullopt;
				if (ref && seen.insert(ref->ToString()).second) {
					snap->inventory.push_back(InventoryEntry{ name, ref->ToString() });
				}
			}
			std::ranges::sort(snap->inventory, {}, &InventoryEntry::name);
		}
		auto nameKeep = [&](const core::KeepConfig& a_keep) {
			std::vector<core::FormRef> refs;
			for (const auto* list : { &a_keep.always, &a_keep.never }) {
				for (const auto& entry : *list) {
					if (const auto selector = core::KeepSelector::Parse(entry); selector.kind == core::KeepSelector::Kind::Form) {
						refs.push_back(selector.form);
					}
				}
			}
			for (const auto& q : a_keep.quotas) {  // counted entries and restock targets naming items ("10 Lockpicks")
				if (q.forms) {
					refs.insert(refs.end(), q.forms->begin(), q.forms->end());
				}
			}
			for (const auto& ref : refs) {
				const auto* form = game::LookupForm(ref);
				const char* name = form ? form->GetName() : nullptr;
				snap->keepNames.try_emplace(ref.ToString(), name && *name ? name : (form ? ref.ToString() : ""s));
				auto*          object = form ? const_cast<RE::TESBoundObject*>(form->As<RE::TESBoundObject>()) : nullptr;
				core::ItemInfo info;
				if (object && game::FillBaseInfo(info, object)) {
					if (auto category = home::Store::Get().Categories().Classify(info)) {
						snap->keepCategories.try_emplace(ref.ToString(), std::move(*category));
					}
					snap->keepIcons.try_emplace(ref.ToString(), icons::ForInventoryItem(info));
				}
			}
		};
		nameKeep(snap->globalKeep);

		const auto previous = Home();
		auto       publish = [&]() {
			{
				std::scoped_lock lock(_lock);
				_home = std::move(snap);
			}
			NotifyRebuilt(Model::Home);
		};

		std::string reason;
		auto*       home = home::HomeRegistry::Get().Current(&reason);
		// Multi-cell homes (DESIGN §6.7): this cell can join the home the player just came from.
		if (const auto offer = home::HomeRegistry::Get().OfferArea()) {
			snap->addAreaTo = offer->homeName;
			snap->addAreaCell = offer->cellId;
			snap->addAreaName = home::AreaName(RE::TESForm::LookupByID<RE::TESObjectCELL>(offer->cellId), offer->cell);
			home = home::HomeRegistry::Get().Current(&reason);  // OfferArea may have loaded the cell
		}
		if (!home) {
			snap->notHomeReason = reason.empty() ? std::string(text::kNotAHome) : reason;
			publish();
			return;
		}

		snap->inHome = true;
		snap->cellId = home->cellId;
		snap->cellText = home->cell.ToString();
		snap->homeName = home->name;
		snap->enabled = home->layout.has_value();
		snap->layoutBroken = home->layoutBroken;
		if (home->MultiCell() || home->extra) {
			for (const auto& area : home->areas) {
				snap->areas.push_back(AreaRow{ area.cell, area.cell.ToString(), area.name, area.main, area.id == home->cellId });
			}
			if (const auto* here = home->extra ? home->HereArea() : nullptr) {
				snap->hereArea = here->name;
			}
		}
		for (const auto& excluded : home->areasExcluded) {
			snap->areasExcluded.push_back(home::ListedCellName(*home, excluded));
		}

		const auto* layout = home->layout ? &*home->layout : nullptr;
		std::map<core::FormRef, std::size_t> learnedPerContainer;
		const auto                           display = home::HomeRegistry::Get().Display();  // learned categories, worked out once per change
		if (layout) {
			snap->layoutName = layout->name;
			snap->layoutAuthor = layout->author;
			snap->layoutVersion = layout->version;
			snap->basedOn = layout->basedOn;
			if (layout->basedOn) {
				// "<source>@<version>" (core::MakeBasedOn): the template's name and version, when it is loaded.
				const auto& based = *layout->basedOn;
				const auto  at = based.rfind('@');
				const auto  source = based.substr(0, at);
				const auto  templates = home::Store::Get().Templates();
				const auto  it = std::ranges::find_if(templates, [&](const core::TemplateCandidate& t) { return core::IEquals(t.source, source); });
				snap->basedOnText = it != templates.end() && at != std::string::npos ? std::format(text::kHeaderBasedOnName, it->layout.name, based.substr(at + 1)) : based;
			}
			snap->keep = layout->keep;
			if (layout->keep) {
				nameKeep(*layout->keep);
			}
			for (const auto& [item, container] : layout->learned) {
				++learnedPerContainer[container];
			}
			// Marked doors (DESIGN §8.7). One not in the game keeps its entry and shows by its label.
			for (const auto& door : layout->doors) {
				if (door.restock == core::DoorRestock::Auto) {
					continue;
				}
				auto*   ref = game::LookupRef(door.ref);
				DoorRow row{ door.ref.ToString(), ref ? home::DoorName(*home, ref) : door.label, std::string(core::DoorRestockName(door.restock)) };
				if (row.name.empty()) {
					row.name = row.refText;
				}
				snap->doors.push_back(std::move(row));
			}
		}

		auto addRow = [&](const core::FormRef& a_ref, const core::ContainerBinding* a_binding, bool a_master) {
			ContainerRow row;
			row.ref = a_ref;
			row.refText = a_ref.ToString();
			row.master = a_master;
			row.managed = a_master || a_binding != nullptr;
			auto* ref = game::LookupRef(a_ref);
			row.gameName = ref ? game::RefName(ref) : std::string{};
			row.originalName = ref ? game::BaseName(ref) : std::string{};
			// The name the player (or the template) gave it (`names`, DESIGN §6.4; also for a reference not in memory),
			// then the setup's label, then the game's.
			const std::string* named = nullptr;
			if (layout) {
				if (const auto it = layout->names.find(a_ref); it != layout->names.end()) {
					named = &it->second;
				}
			}
			row.label = named                                  ? *named
			          : a_binding && !a_binding->label.empty() ? a_binding->label
			          : !row.gameName.empty()                  ? row.gameName
			                                                   : row.refText;
			if (a_binding) {
				row.patterns = a_binding->categories;
				row.ignored = a_binding->ignored;
				row.sell = layout && layout->IsSellChest(a_ref);
				row.note = a_binding->note;
				row.explicitForms = a_binding->forms.size();
			}
			if (const auto it = learnedPerContainer.find(a_ref); it != learnedPerContainer.end()) {
				row.learnedCount = it->second;
			}
			if (display) {
				if (const auto it = display->learnedCategories.find(a_ref); it != display->learnedCategories.end()) {
					for (const auto& [id, count] : it->second) {
						row.learnedByCategory[id] = count;
						row.learnedText += (row.learnedText.empty() ? "" : ", ") + CategoryName(id);
					}
				}
			}
			if (a_binding && !a_master && !a_binding->ignored && layout) {
				// The category question the HUD asks after a few learns, also answerable here (DESIGN §8.6). From
				// the published copy's learned categories: no form is classified here.
				const auto threshold = Settings::GetSingleton().GetSorting().suggestCategoryAfter;
				if (display) {
					if (const auto it = display->learnedCategories.find(a_ref); it != display->learnedCategories.end()) {
						if (const auto suggestion = core::SuggestCategory(*layout, a_ref, it->second, threshold)) {
							row.suggestionCategory = suggestion->category;
							row.suggestionName = CategoryName(suggestion->category);
							row.suggestionCount = suggestion->count;
						}
					}
				}
			}
			// Declined suggestions, for every role: making the container the master or removing it forgets them.
			if (a_binding && !a_master && layout) {
				if (const auto it = layout->declined.find(a_ref); it != layout->declined.end()) {
					for (const auto& id : it->second) {
						row.declined.emplace_back(id, CategoryName(id));
					}
				}
			}
			core::Reach reach = core::Reach::Here;
			const auto  verdict = ref ? home::CheckHomeContainer(ref, *home, &reach) : home::MissingContainer(a_ref, *home);
			row.available = verdict.ok;
			row.reason = verdict.reason;
			if (row.managed) {
				auto& registry = home::HomeRegistry::Get();
				if (verdict.ok && !row.ignored) {
					registry.RememberContainer(*home, a_ref, ref);
				} else if ((verdict.notBuilt || !ref) && registry.WasAvailable(*home, a_ref, !ref)) {
					row.wasAvailable = true;
					if (verdict.notBuilt) {
						row.reason = "disabled";
						row.recoverable = sort::RecoverableCount(*home, a_ref);
					}
				}
			}
			row.warning = verdict.warning;
			if (verdict.ok && !a_master && ref) {
				if (a_refresh == Refresh::Full || !previous || previous->cellId != snap->cellId) {
					row.items = sort::MovableCount(ref);
				} else if (const auto prev = std::ranges::find(previous->containers, a_ref, &ContainerRow::ref); prev != previous->containers.end()) {
					row.items = prev->items;  // carry over on Light refresh (avoids snapshotting every chest)
				} else {
					row.items = sort::MovableCount(ref);
				}
			}
			if (home->MultiCell() && ref && reach != core::Reach::Here) {
				const auto* area = home::AreaOf(*home, ref);
				row.area = area ? area->name : std::string{};
				row.remote = verdict.ok;
			}
			if (home->MultiCell() && ref) {
				if (const auto* area = home::AreaOf(*home, ref); area && !area->main) {
					row.extraArea = area->cell;
					row.extraAreaName = area->name;
				}
			}
			snap->containers.push_back(std::move(row));
		};

		if (layout) {
			if (layout->master) {
				snap->masterRow = snap->containers.size();
				addRow(*layout->master, nullptr, true);
				if (home->extra && snap->containers.back().area.empty()) {
					snap->containers.back().area = home->name;
				}
			}
			// Area inboxes are managed even without a container binding or a crosshair target.
			// Keep their declared area when the reference is unloaded or the furniture disappears.
			for (const auto& cell : layout->cells) {
				if (!cell.master || std::ranges::find(snap->containers, *cell.master, &ContainerRow::ref) != snap->containers.end()) {
					continue;
				}
				addRow(*cell.master, nullptr, true);
				auto& row = snap->containers.back();
				row.extraArea = cell.cell;
				row.extraAreaName = home::ListedCellName(*home, cell.cell);
				if (cell.cell != home->here) {
					row.area = row.extraAreaName;
				}
			}
			for (const auto& c : layout->containers) {
				if (!layout->IsAnyMaster(c.ref)) {
					addRow(c.ref, &c, false);
				}
			}
		}
		const bool focusHere = _focus && _focusCell == home->cellId;
		if (focusHere && std::ranges::none_of(snap->containers, [&](const ContainerRow& r) { return r.ref == *_focus; })) {
			addRow(*_focus, nullptr, false);
		}
		if (focusHere) {
			for (std::size_t i = 0; i < snap->containers.size(); ++i) {
				if (snap->containers[i].ref == *_focus) {
					snap->focusRow = i;
					break;
				}
			}
		}

		// The container in the crosshair (the panel as an in-game editor): resolved like the hotkey's target, only
		// when the target changes. A container of the player's cell that is not in the setup yet gets a row.
		if (const auto handle = events::CrosshairTarget(); handle != _aimedHandle) {
			_aimedHandle = handle;
			_aimed.reset();
			auto  hold = game::RefFromHandle(handle);
			auto* target = hold.get();
			if (target && target->GetParentCell() == RE::PlayerCharacter::GetSingleton()->GetParentCell()) {
				if (auto* behind = game::ContainerBehind(target); behind && behind != target) {
					target = behind;
				} else if (auto* shelf = game::BookshelfAt(target); shelf && shelf != target) {
					target = shelf;
				}
				if (game::IsContainerRef(target)) {
					_aimed = game::ToFormRef(target);
				}
			}
		}
		if (_aimed) {
			auto it = std::ranges::find(snap->containers, *_aimed, &ContainerRow::ref);
			if (it == snap->containers.end()) {
				addRow(*_aimed, nullptr, false);
				it = std::prev(snap->containers.end());
			}
			snap->aimedRow = static_cast<std::size_t>(it - snap->containers.begin());
		}

		// The sell chest (DESIGN §8.8): what Sell now would do (one look into the sell chests), the buy-back, the log.
		if (layout && !home->layoutBroken) {
			auto& sell = snap->sell;
			sell.chest = layout->HasSellChest();
			if (sell.chest) {
				const auto quote = sort::selling::QuoteSale(*home, std::nullopt);
				sell.reachable = !quote.chests.empty();
				sell.items = quote.items;
				sell.gold = quote.gold;
				sell.what = quote.what;
				sell.stays = quote.stays;
				for (std::size_t i = 0; i < quote.chests.size() && i < quote.chestItems.size(); ++i) {
					sell.byChest.emplace_back(quote.chests[i].ToString(), quote.chestItems[i]);
				}
			}
			// Buy back returns items to the original chests even if the player has unmarked them.
			if (const auto offer = sort::selling::BuyBackOffer(*home)) {
				sell.buyBack = std::pair{ offer->items, offer->gold };
				sell.buyBackWhat = offer->what;
			}
		}
		for (const auto& sale : sort::selling::SaleLog()) {
			SaleRow row{ sale.time, sale.home, sale.chests, sale.timed, sale.boughtBack, sale.items, sale.gold, {} };
			for (const auto& line : sale.lines) {
				row.lines.emplace_back(line.name, line.count, line.gold);
			}
			snap->sell.log.push_back(std::move(row));
		}

		if (layout) {
			for (const auto& [item, container] : layout->learned) {
				LearnedRow row;
				row.item = item;
				row.itemText = item.ToString();
				auto*       form = game::LookupForm(item);
				const char* name = form ? form->GetName() : nullptr;
				row.itemName = name && *name ? std::string(name) : (form ? row.itemText : row.itemText + text::kNotLoadedSuffix);
				row.containerText = container.ToString();
				const auto* binding = layout->FindContainer(container);
				row.containerManaged = binding != nullptr;
				auto* containerRef = game::LookupRef(container);
				if (binding && !binding->label.empty()) {
					row.containerLabel = binding->label;
				} else if (containerRef) {
					row.containerLabel = game::RefName(containerRef);
				} else {
					row.containerLabel = row.containerText;
				}
				// Stale entries (DESIGN §8.6): the planner never uses them as they are.
				if (layout->IsAnyMaster(container)) {
					row.stale = text::kStaleMaster;
					row.unused = true;
				} else if (!binding) {
					row.stale = text::kStaleNotInSetup;
					row.unused = true;
				} else if (binding->ignored) {
					row.stale = text::kStaleIgnored;
					row.unused = true;
				} else if (!containerRef) {
					row.stale = home::MissingContainer(container, *home).reason;
				} else {
					core::Reach reach = core::Reach::Here;
					const auto  verdict = home::CheckHomeContainer(containerRef, *home, &reach);
					if (!verdict.ok && reach != core::Reach::Unreachable) {
						row.stale = verdict.notBuilt && home::HomeRegistry::Get().WasAvailable(*home, container, false) ?
						                "disabled" : verdict.reason;
					}
				}
				if (!row.stale.empty()) {
					++snap->learnedStale;
				}
				if (row.unused) {
					++snap->learnedUnused;
				}
				snap->learned.push_back(std::move(row));
			}
			std::ranges::sort(snap->learned, [](const LearnedRow& a, const LearnedRow& b) { return core::ICompare(a.itemName, b.itemName) < 0; });

			core::Diagnostics diags;
			core::ValidateLayoutCategories(*layout, home::Store::Get().Categories(), core::LayoutFileName(home->cell), diags);
			for (const auto& d : diags.Items()) {
				snap->layoutWarnings.push_back(d.ToString());
			}
			const auto& store = home::Store::Get();
			auto        analysis = core::AnalyzeLayoutCategories(*layout, store.Categories(), store.DroppedCategories(), layout->basedOn.has_value());
			snap->categoryIssues = std::move(analysis.issues);
			for (auto& p : analysis.patterns) {
				auto key = p.pattern;
				snap->unresolvedPatterns.emplace(std::move(key), std::move(p));
			}
		}

		// Eligible templates for this cell: best first, then the alternatives (already ranked).
		const auto& store = home::Store::Get();
		const auto  templates = store.Templates();
		auto        addTemplate = [&](std::size_t a_index, bool a_best, bool a_hidden = false) {
			if (a_index >= templates.size()) {
				return;
			}
			const auto&    t = templates[a_index];
			TemplateOption option;
			option.source = t.source;
			option.name = t.layout.name;
			option.author = t.layout.author;
			option.version = t.layout.version;
			option.priority = t.layout.priority;
			option.best = a_best;
			option.applied = layout && layout->basedOn && *layout->basedOn == core::MakeBasedOn(t.source, t.layout.version);
			option.autoDraft = t.layout.autoDraft;
			option.hidden = a_hidden;
			const auto tplIssues = core::AnalyzeLayoutCategories(t.layout, store.Categories(), store.DroppedCategories(), true);
			for (const auto& issue : tplIssues.issues) {
				if (!issue.shortNote.empty()) {
					option.warnings.push_back(issue.shortNote);
				}
				if (!issue.message.empty()) {
					if (!option.warningDetail.empty()) {
						option.warningDetail += '\n';
					}
					// The question asks about a template before it is used: it is not the active one yet.
					constexpr auto kActive = "The active Dova Stash template"sv;
					option.warningDetail += issue.message.starts_with(kActive) ? "This template" + issue.message.substr(kActive.size()) : issue.message;
				}
			}
			snap->templates.push_back(std::move(option));
		};
		if (home->resolution.chosen) {
			addTemplate(*home->resolution.chosen, true);
		}
		for (const auto index : home->resolution.alternatives) {
			addTemplate(index, false);
		}
		for (const auto index : home->resolution.hidden) {
			addTemplate(index, false, true);
		}
		// Would switching templates replace something the player did? Re-applies the template the setup is based on
		// to a copy, with the step every apply is followed by (what plaques and cases are made for, read from their
		// scripts; quiet), and compares. Worked out again on Full, or when the setup or the template list changed.
		if (layout && !home->layoutBroken && !snap->templates.empty()) {
			auto key = std::format("{}|{}|{}|", snap->cellText, static_cast<const void*>(templates.data()), templates.size()) + core::SerializeLayout(*layout);
			if (a_refresh == Refresh::Full || key != _ownChangesKey) {
				_ownChanges = core::HasOwnChanges(*layout, core::FindBasedOn(*layout, templates), [](core::Layout& a_copy) { home::RecordDisplayItems(a_copy, false); });
				_ownChangesKey = std::move(key);
			}
			snap->ownChanges = _ownChanges;
		}

		// The setup's history (DESIGN §6.6; a folder listing): on Full, or when the home changed; otherwise carried over.
		if (a_refresh == Refresh::Full || !previous || previous->cellId != snap->cellId) {
			for (auto& b : home::Store::Get().HomeBackups(home->cell)) {
				// A copy is only worth offering when it differs from the setup as it is now (one file read each, five at most;
				// DESIGN §6.6). Without a setup, or with a broken file, every copy is.
				const bool same = layout && !home->layoutBroken && home::Store::Get().HomeBackupMatches(b.path, *layout);
				snap->backups.push_back(BackupOption{ std::move(b.path), std::move(b.date), b.history, same });
			}
		} else {
			snap->backups = previous->backups;
		}

		// Item counts per category (Retrieve). Only recomputed on Full; otherwise carried over.
		if (layout && a_refresh == Refresh::Full) {
			const auto counts = sort::CountByCategory(*home);
			const auto& tree = *snap->categories;
			snap->nodeCounts.assign(tree.nodes.size(), 0);
			for (const auto& [id, n] : counts) {
				if (!core::IsUserCategoryId(id)) {
					snap->totalCount += n;  // a filter's items are counted under their primary category too
				}
				if (id.empty()) {
					continue;
				}
				for (std::size_t i = 0; i < tree.nodes.size(); ++i) {
					if (core::CategoryPatternMatches(tree.nodes[i].id + ".*", id)) {
						snap->nodeCounts[i] += n;
					}
				}
			}
			snap->countsValid = true;
		} else if (layout && previous && previous->countsValid && previous->cellId == snap->cellId && previous->categories == snap->categories) {
			snap->nodeCounts = previous->nodeCounts;
			snap->totalCount = previous->totalCount;
			snap->countsValid = true;
		}

		publish();
	}

	void PanelModel::BuildGlobal()
	{
		auto        global = std::make_shared<GlobalSnapshot>();
		global->serial = ++_globalSerial;
		const auto& settings = Settings::GetSingleton();
		global->settings = settings.Get();
		global->isVR = REL::Module::IsVR();
		global->quickLootReady = integrations::quickloot::IsReady();
		{
			const auto crafting = sort::crafting::Mode();
			global->craftingMode = std::string(core::crafting::SupplyModeName(crafting.resolution.mode));
			global->craftingWhy = crafting.resolution.why;
			global->craftingFromStorage = crafting.hooksAvailable;
		}
		global->hotkeyName = Controller::HotkeyName();
		key_capture::RefreshClashes(global->settings.input.hotkey, global->settings.input.gamepadHotkey);  // main thread
		global->globalKeep = home::Store::Get().GlobalKeep();

		const auto& store = home::Store::Get();
		global->categoryCount = store.Categories().Size();
		global->categoryDiagnostics = Dedupe(store.CategoryDiagnostics().Items());
		global->templateDiagnostics = Dedupe(store.TemplateDiagnostics().Items());
		global->settingsDiagnostics = Dedupe(store.SettingsDiagnostics().Items());
		global->selfSortingDiagnostics = Dedupe(store.SelfSortingDiagnostics().Items());

		const auto& loaded = game::LoadedPlugins();
		for (const auto& t : store.Templates()) {
			TemplateInfo info;
			info.source = t.source;
			info.name = t.layout.name;
			info.author = t.layout.author;
			info.version = t.layout.version;
			info.priority = t.layout.priority;
			info.autoDraft = t.layout.autoDraft;
			if (t.layout.cell) {
				info.cellText = t.layout.cell->ToString();
				auto* form = game::LookupForm(*t.layout.cell);
				auto* cell = form ? form->As<RE::TESObjectCELL>() : nullptr;
				info.cellName = cell ? game::CellName(cell) : std::string{};
				info.homeLoaded = cell != nullptr;
			}
			info.required = t.layout.requiredPlugins;
			info.missing = core::MissingRequirements(t.layout, loaded);
			info.conflicting = core::LoadedConflicts(t.layout, loaded);
			for (const auto& d : global->templateDiagnostics) {
				if (d.source == t.source) {
					info.diagnostics.push_back(d.ToString());
				}
			}
			global->templates.push_back(std::move(info));
		}

		global->version = std::string(version::kString);
		global->runtime = std::format("{} {}", RuntimeName(), REL::Module::get().version().string());

		{
			std::scoped_lock lock(_lock);
			_global = std::move(global);
		}
		NotifyRebuilt(Model::Global);
	}
}
