#include "Home/HomeRegistry.h"

#include "Controller.h"
#include "Game/Eligibility.h"
#include "Game/FormUtil.h"
#include "Game/ItemAdapter.h"
#include "Home/Store.h"
#include "Home/TemplateDisplays.h"
#include "Hooks/RefNames.h"
#include "Log.h"
#include "Sort/DisplayWatch.h"

#include <list>

namespace dova::home
{
	namespace
	{
		// Keep the latest area operation until the primary write actually succeeds. A rename or
		// removal made while a retry is pending supersedes the previous notice for that area.
		struct AreaEdit
		{
			ui::Notice  action;
			std::string name;
		};
		std::map<core::FormRef, std::map<core::FormRef, AreaEdit>> pendingAreaEdits;  // main thread

		bool ConfirmAreaEdits(const core::FormRef& a_cell, const core::Layout& a_layout, std::string_view a_homeName)
		{
			const auto edits = pendingAreaEdits.extract(a_cell);
			if (edits.empty()) {
				return false;
			}
			bool confirmed = false;
			for (const auto& [cell, edit] : edits.mapped()) {
				const auto area = std::ranges::find(a_layout.cells, cell, &core::HomeCell::cell);
				if ((area == a_layout.cells.end()) != (edit.action == ui::Notice::Remove)) {
					continue;  // only confirm membership that made it into the saved setup
				}
				std::string message;
				if (edit.action == ui::Notice::Add) {
					const auto& label = area->label;
					logger::info("Add area: {} ({}{}) is now part of {} ({})", edit.name, cell.ToString(),
						label.empty() ? ""s : std::format(", named \"{}\"", label), a_homeName, a_cell.ToString());
					message = std::format("Dova Stash: {} is now part of {}", label.empty() ? "this area"s : label, a_homeName);
				} else if (edit.action == ui::Notice::Rename) {
					logger::info("Rename area: {} of {} is now \"{}\"", cell.ToString(), a_homeName, edit.name);
					message = std::format("Dova Stash: area renamed to \"{}\"", edit.name);
				} else {
					logger::info("Remove area: {} is no longer part of {}", cell.ToString(), a_homeName);
					message = std::format("Dova Stash: {} is no longer part of {}", edit.name, a_homeName);
				}
				Controller::Get().Notify(edit.action, message);
				confirmed = true;
			}
			return confirmed;
		}

		// All layout saves pass here, including deferred learning and edits made from an adjacent area.
		bool SaveSetup(const core::FormRef& a_cell, const core::Layout& a_layout, std::string_view a_name)
		{
			auto&      store = Store::Get();
			const auto previous = store.LayoutStatus(a_cell);
			const auto result = store.SavePlayerLayout(a_cell, a_layout);
			if (result == Store::LayoutSave::Saved) {
				const bool confirmed = Controller::Get().ConfirmSavedEdits(a_cell, a_layout, previous != result);
				if (!ConfirmAreaEdits(a_cell, a_layout, a_name) && !confirmed && previous != result) {
					Controller::Get().Notify(std::format("Dova Stash: {} setup saved on retry", a_name));
				}
				return true;
			}
			if (store.LayoutBusy(a_cell)) {
				Controller::Get().ScheduleLayoutRetry(a_cell);
			}
			if (previous != result) {
				const bool memoryOnly = result == Store::LayoutSave::MemoryOnly;
				const auto where = memoryOnly ? "in memory" : "in a recovery copy";
				Controller::Get().Notify(ui::Notice::Warn, std::format("Dova Stash: {} setup only {}. Will retry saving.", a_name, where),
					memoryOnly ? ui::Outcome::Failed : ui::Outcome::Nothing);
			}
			return false;
		}

		// Whole-home templates (DESIGN §6.7): a cell the home's layout lists whose own setup is only what a template
		// made by itself (auto-enable on the first visit: Lakeview Manor Cellar; core::AbsorbableCells) joins the
		// home. Its file moves to its history, the Reset path (DESIGN §6.6). Anything of the player's in it, or a file
		// that cannot be read, keeps it a
		// home of its own. Only the setup changes: no item is moved. The number of cells taken in.
		std::size_t TakeInUntouchedCells(const Home& a_home)
		{
			if (!a_home.layout || a_home.layout->cells.empty()) {
				return 0;
			}
			auto&                   store = Store::Get();
			std::list<core::Layout> loaded;  // stable addresses for the lookup's pointers
			const auto              lookup = [&](const core::FormRef& a_cell) -> const core::Layout* {
				if (a_cell == a_home.cell || !store.HasPlayerLayoutFile(a_cell)) {
					return nullptr;
				}
				bool broken = false;
				auto layout = store.LoadPlayerLayout(a_cell, broken);
				if (!layout || broken) {
					return nullptr;
				}
				return &loaded.emplace_back(std::move(*layout));
			};
			// The cell's setup was made with its displays' script items recorded on arrival: count those as the
			// template's (a display that is not loaded from here is not recorded, so its cell stays its own).
			const auto record = [](core::Layout& a_copy) { (void)RecordDisplayItems(a_copy, false); };
			std::size_t taken = 0;
			for (const auto& cell : core::AbsorbableCells(*a_home.layout, lookup, store.Templates(), record)) {
				const auto name = ListedCellName(a_home, cell);
				if (!store.BackupAndRemovePlayerLayout(cell)) {
					logger::warn("{}: could not back up the setup of {} ({}); it stays a home of its own", a_home.name, name, cell.ToString());
					continue;
				}
				store.KeepHomeBackupHistoryNext(cell);
				logger::info("{}: took in {} (untouched template setup)", a_home.name, name);
				++taken;
			}
			return taken;
		}

		// An extra cell of a multi-cell home: nobody else's (CheckExtraCell), and the home's main cell still
		// eligible when it is in memory (interior cells always are).
		game::Verdict CheckExtraArea(const Home& a_home, RE::TESObjectCELL* a_cell)
		{
			auto verdict = CheckExtraCell(a_cell);
			if (!verdict.ok) {
				return verdict;
			}
			auto* form = game::LookupForm(a_home.cell);
			if (auto* main = form ? form->As<RE::TESObjectCELL>() : nullptr) {
				if (const auto mainVerdict = game::CheckCell(main); !mainVerdict.ok) {
					return game::Verdict::Reject(std::format("{}: {}", a_home.name, mainVerdict.reason));
				}
			}
			return verdict;
		}

		// Rebuilds Home::areas when the layout's cells differ from the ones they were built from. True if rebuilt.
		bool RebuildAreasIfChanged(Home& a_home)
		{
			const std::span<const core::HomeCell> cells = a_home.layout ? std::span<const core::HomeCell>(a_home.layout->cells) :
			                                                              std::span<const core::HomeCell>{};
			if (core::HomeCellRefs(a_home.cell, cells) == a_home.areasFrom) {
				return false;
			}
			BuildAreas(a_home);
			LogAreas(a_home);
			return true;
		}

		std::string MainCellName(const Home& a_home)
		{
			auto* form = game::LookupForm(a_home.cell);
			if (auto* main = form ? form->As<RE::TESObjectCELL>() : nullptr) {
				return game::CellName(main);
			}
			return a_home.layout && !a_home.layout->name.empty() ? a_home.layout->name : a_home.cell.ToString();
		}
	}

	core::TemplateFit CheckTemplateFit(const core::Layout& a_template, RE::TESObjectCELL* a_cell)
	{
		std::vector<RE::TESObjectCELL*> templateCells;  // the other cells it names that are in memory
		for (const auto& c : a_template.cells) {
			auto* form = game::LookupForm(c.cell);
			if (auto* cell = form ? form->As<RE::TESObjectCELL>() : nullptr) {
				templateCells.push_back(cell);
			}
		}
		const auto storage = [&](const core::FormRef& a_ref) { return a_template.IsMaster(a_ref) || a_template.FindContainer(a_ref); };
		const auto probe = [&](const core::FormRef& a_ref) {
			using enum core::RefPresence;
			auto* ref = game::LookupRef(a_ref);
			if (!ref) {
				// Every reference of an attached cell is in memory; one of another cell may just not be loaded.
				return a_template.cells.empty() ? Missing : Unknown;
			}
			if (ref->IsDeleted() || ref->IsMarkedForDeletion()) {
				return Disabled;
			}
			auto* cell = ref->GetParentCell();
			if (cell != a_cell) {
				if (!cell || (std::ranges::find(templateCells, cell) != templateCells.end() && !cell->IsAttached())) {
					return Unknown;
				}
				if (std::ranges::find(templateCells, cell) == templateCells.end()) {
					return Missing;  // moved to a place the template does not name
				}
			}
			if (storage(a_ref) && !game::ContainerBehind(ref)) {
				return Missing;  // replaced by something that is no container
			}
			if (!game::IsEffectivelyDisabled(ref)) {
				return Present;
			}
			return game::IsUndeletedRef(ref) ? Disabled : NotBuilt;
		};
		return core::JudgeTemplateFit(a_template, probe);
	}

	const core::TemplateCandidate* Home::BestTemplate() const
	{
		if (!resolution.chosen) {
			return nullptr;
		}
		const auto templates = Store::Get().Templates();
		return *resolution.chosen < templates.size() ? &templates[*resolution.chosen] : nullptr;
	}

	const core::TemplateCandidate* Home::PartOfTemplate() const
	{
		if (layout || !resolution.partOf) {
			return nullptr;
		}
		const auto templates = Store::Get().Templates();
		return *resolution.partOf < templates.size() ? &templates[*resolution.partOf] : nullptr;
	}

	HomeRegistry& HomeRegistry::Get()
	{
		static HomeRegistry registry;
		return registry;
	}

	void HomeRegistry::LoadContainerHistory()
	{
		if (_historyCharacter) {
			return;
		}
		const auto* manager = RE::BGSSaveLoadManager::GetSingleton();
		const auto id = manager ? manager->currentCharacterID : 0;
		if (!id || id == 0xFFFFFFFF) {
			return;  // no character yet: keep observations in memory only
		}
		_historyCharacter = id;
		auto saved = Store::LoadContainerHistory(id);
		_historyWritable = saved.has_value();
		if (saved) {
			logger::debug("Availability: read {} container(s) for character {:08X}", saved->size(), id);
			_containerHistory.merge(*saved);  // observations before the first save take precedence
		}
	}

	void HomeRegistry::RememberContainer(const Home& a_home, const core::FormRef& a_ref, RE::TESObjectREFR* a_object)
	{
		const auto* area = AreaOf(a_home, a_object);
		if (!area) {
			return;
		}
		LoadContainerHistory();
		const auto [it, added] = _containerHistory.try_emplace(a_ref, area->cell);
		if (added || it->second != area->cell) {
			it->second = area->cell;
			_historyDirty = true;
			logger::debug("Availability: {} seen in {}", a_ref.ToString(), area->cell.ToString());
		}
	}

	bool HomeRegistry::WasAvailable(const Home& a_home, const core::FormRef& a_ref, bool a_missing)
	{
		LoadContainerHistory();
		const auto it = _containerHistory.find(a_ref);
		if (it == _containerHistory.end()) {
			return false;
		}
		if (!a_missing || !game::FormIdOf(a_ref)) {
			return true;
		}
		// A non-persistent chest in another area normally disappears from memory on leaving it.
		auto* cell = game::Player() ? game::Player()->GetParentCell() : nullptr;
		return it->second == a_home.here && cell && cell->GetFormID() == a_home.cellId && cell->IsAttached();
	}

	RE::TESObjectREFR* HomeRegistry::RecoverySource(const Home& a_home, const core::FormRef& a_ref)
	{
		if (!a_home.layout || a_home.layoutBroken) {
			return nullptr;
		}
		const auto* binding = a_home.layout->FindContainer(a_ref);
		if ((!binding && !a_home.layout->IsAnyMaster(a_ref)) || (binding && binding->ignored)) {
			return nullptr;
		}
		// Never inspect an unloaded area's inventory. Recheck the actual reference, even if the
		// manager recently offered recovery: a room swap may have finished while the page was open.
		auto* player = game::Player();
		auto* cell = player ? player->GetParentCell() : nullptr;
		if (!cell || !cell->IsAttached() || cell->GetFormID() != a_home.cellId || !game::CheckCell(cell).ok) {
			return nullptr;
		}
		LoadContainerHistory();
		const auto seen = _containerHistory.find(a_ref);
		if (seen == _containerHistory.end() || seen->second != a_home.here) {
			return nullptr;
		}
		auto* source = game::LookupRef(a_ref);
		return game::CheckContainer(source, cell, game::ContainerUse::Recovery).ok ? source : nullptr;
	}

	void HomeRegistry::SaveContainerHistory()
	{
		if (!_historyDirty || _forgetVisits) {
			return;
		}
		LoadContainerHistory();
		if (!_historyCharacter) {
			logger::debug("Availability: no character ID at save, keeping history in memory");
		}
		if (_historyCharacter && _historyWritable && Store::SaveContainerHistory(_historyCharacter, _containerHistory)) {
			_historyDirty = false;
		}
	}

	Home* HomeRegistry::Current(std::string* a_reason)
	{
		auto* player = game::Player();
		auto* cell = player ? player->GetParentCell() : nullptr;
		if (!cell) {
			if (a_reason) {
				*a_reason = "no current cell";
			}
			return nullptr;
		}

		if (_forgetVisits.exchange(false)) {
			_home.reset();
			_notified.clear();
			_cameFrom.reset();
			_departed.reset();
			_containerHistory.clear();
			_historyCharacter = 0;
			_historyDirty = false;
			_historyWritable = true;
			Publish();
		}
		const bool moved = !_home || _home->cellId != cell->GetFormID();
		if (moved || _stale) {
			if (moved) {
				// The home the player just left, if it is set up: this cell can be offered to it (OfferArea).
				_cameFrom = _home && _home->layout && !_home->layoutBroken ? std::optional<Visit>(Visit{ _home->cell, _home->DisplayName() }) : std::nullopt;
			}
			_stale = false;
			Flush();
			if (moved) {
				// Kept for Restock on leaving (Departed): the cells it was loaded with stay valid until the next move.
				if (_home && _home->layout && !_home->layoutBroken) {
					_departed = std::move(_home);
				} else {
					_departed.reset();
				}
			}
			_home.reset();
			auto cellRef = game::ToFormRef(cell);
			if (!cellRef) {
				Publish();
				if (a_reason) {
					*a_reason = "temporary cell";
				}
				return nullptr;
			}
			// Fast path for ineligible cells (wilderness exterior crossings, dungeons, taverns): check membership
			// and cell eligibility before scanning Layouts/ backups, resolving templates, or walking cell refs.
			const auto membership = Store::Get().MembershipOf(*cellRef);
			if (membership.kind != core::CellMembership::Kind::Extra) {
				if (const auto verdict = game::CheckCell(cell); !verdict.ok) {
					Home placeholder;
					placeholder.cellId = cell->GetFormID();
					placeholder.here = *cellRef;
					placeholder.cell = std::move(*cellRef);
					placeholder.name = game::CellName(cell);
					placeholder.loaded = false;
					_home = std::move(placeholder);
					Publish();
					if (a_reason) {
						*a_reason = verdict.reason;
					}
					return nullptr;
				}
			}
			Load(cell, std::move(*cellRef));
		}

		// Eligibility can change while standing in a previously ineligible cell (e.g. house purchased via console/script):
		// lazily load the full Home if CheckCell now succeeds.
		if (!_home->loaded) {
			if (const auto verdict = game::CheckCell(cell); !verdict.ok) {
				if (a_reason) {
					*a_reason = verdict.reason;
				}
				return nullptr;
			}
			auto cellRef = _home->here;
			Load(cell, std::move(cellRef));
		}

		if (!_home->frontsScanned && cell->IsAttached()) {
			_home->fronts = game::FindFronts(cell);
			_home->frontsScanned = true;
			if (!_home->fronts.empty() && spdlog::should_log(spdlog::level::debug)) {
				logger::debug("Cell {}: {} activator(s) open a hidden container", _home->name, _home->fronts.size());
				for (const auto& [front, container] : _home->fronts) {
					logger::trace("  {} -> {}", game::Describe(RE::TESForm::LookupByID(front)), game::Describe(RE::TESForm::LookupByID(container)));
				}
			}
			Publish();
		}

		// Eligibility can change while we stand here (house purchased, faction joined), so check every time.
		// An extra cell of a multi-cell home (DESIGN §6.7) only needs to be nobody else's, and the home itself
		// still eligible: the layout lists it on purpose (an exterior cell included).
		const auto verdict = _home->extra ? CheckExtraArea(*_home, cell) : game::CheckCell(cell);
		if (!verdict.ok) {
			if (a_reason) {
				*a_reason = verdict.reason;
			}
			return nullptr;
		}
		return &*_home;
	}

	Home* HomeRegistry::Departed(const core::FormRef& a_home)
	{
		if (_forgetVisits.load() || !_departed || _departed->cell != a_home) {
			return nullptr;
		}
		return &*_departed;
	}

	Home* HomeRegistry::CurrentIf(RE::FormID a_cellId)
	{
		auto* home = Current();
		return home && home->cellId == a_cellId ? home : nullptr;
	}

	std::shared_ptr<const DisplayHome> HomeRegistry::Display() const
	{
		auto        display = _display.load();
		const auto* player = game::Player();
		const auto* cell = player ? player->GetParentCell() : nullptr;
		if (!display || !cell || display->cellId != cell->GetFormID()) {
			return nullptr;
		}
		return display;
	}

	void HomeRegistry::Publish()
	{
		// The names the player gave references (layouts' `names`, DESIGN §6.4): the home's and the one just left (its
		// doors and grounds may still be in view). hooks::refnames shows them.
		{
			std::vector<std::pair<RE::FormID, std::string>> names;
			for (const auto* home : { _home ? &*_home : nullptr, _departed ? &*_departed : nullptr }) {
				if (!home || !home->layout) {
					continue;
				}
				for (const auto& [ref, name] : home->layout->names) {
					if (const auto id = game::FormIdOf(ref)) {
						names.emplace_back(*id, name);
					}
				}
			}
			hooks::refnames::Set(std::move(names));
		}
		if (!_home) {
			_display.store(nullptr);
			return;
		}
		auto display = std::make_shared<DisplayHome>();
		display->cellId = _home->cellId;
		display->name = _home->name;
		display->layout = _home->layout;
		for (const auto& area : _home->areas) {
			if (area.id != 0) {
				display->areaCells.push_back(area.id);
			}
		}
		display->fronts = _home->fronts;
		for (const auto& [front, container] : _home->fronts) {
			auto& anchor = display->frontOf[container];
			if (!anchor || front < anchor) {
				anchor = front;  // several fronts for one container: any stable one
			}
			display->frontsOf[container].push_back(front);
		}
		for (auto& [container, list] : display->frontsOf) {
			std::ranges::sort(list);
		}
		if (display->layout) {
			auto addMaster = [&](const core::FormRef& a_ref) {
				if (const auto id = game::FormIdOf(a_ref); id && *id != 0 && std::ranges::find(display->masters, *id) == display->masters.end()) {
					display->masters.push_back(*id);
				}
			};
			if (display->layout->master) {
				addMaster(*display->layout->master);
			}
			for (const auto& m : core::AreaMasters(display->layout->cells, display->layout->master)) {
				addMaster(m);
			}
			std::map<core::FormRef, std::map<std::string, std::int32_t>> counts;
			for (const auto& [item, container] : display->layout->learned) {
				if (const auto& category = LearnedCategory(item); !category.empty()) {
					++counts[container][category];
				}
			}
			for (const auto& [container, perCategory] : counts) {
				auto& sorted = display->learnedCategories[container];
				sorted.assign(perCategory.begin(), perCategory.end());  // id order
				std::ranges::stable_sort(sorted, [](const auto& a_lhs, const auto& a_rhs) { return a_lhs.second > a_rhs.second; });
			}
		}
		_display.store(std::move(display));
	}

	const std::string& HomeRegistry::LearnedCategory(const core::FormRef& a_item)
	{
		const auto serial = Store::Get().CategoriesSerial();
		if (_learnedCategorySerial != serial) {
			_learnedCategory.clear();
			_learnedCategorySerial = serial;
		}
		if (const auto it = _learnedCategory.find(a_item); it != _learnedCategory.end()) {
			return it->second;
		}
		std::string    category;
		auto*          form = game::LookupForm(a_item);
		auto*          object = form ? form->As<RE::TESBoundObject>() : nullptr;
		core::ItemInfo info;
		if (object && game::FillBaseInfo(info, object)) {
			if (auto classified = Store::Get().Categories().Classify(info)) {
				category = std::move(*classified);
			}
		}
		return _learnedCategory.emplace(a_item, std::move(category)).first->second;
	}

	void HomeRegistry::ForgetVisits() noexcept
	{
		_forgetVisits = true;
		_display.store(nullptr, std::memory_order_release);
		hooks::refnames::Set({});
	}

	void HomeRegistry::MarkDirty(Home& a_home)
	{
		a_home.dirty = true;
		Publish();
	}

	void HomeRegistry::Load(RE::TESObjectCELL* a_cell, core::FormRef a_cellRef)
	{
		Home home;
		home.cellId = a_cell->GetFormID();
		home.here = a_cellRef;
		home.loaded = true;
		// Multi-cell homes (DESIGN §6.7): a cell another home's layout lists is part of that home.
		const auto membership = Store::Get().MembershipOf(a_cellRef);
		home.extra = membership.kind == core::CellMembership::Kind::Extra;
		home.cell = home.extra ? membership.home : a_cellRef;
		home.layout = Store::Get().LoadPlayerLayout(home.cell, home.layoutBroken);
		if (home.extra && !home.layout && !home.layoutBroken) {
			// The layout that listed this cell is gone (deleted by hand): the cell is its own again.
			logger::info("Cell {}: the setup of {} that listed it is gone", home.here.ToString(), home.cell.ToString());
			home.extra = false;
			home.cell = home.here;
			home.layout = Store::Get().LoadPlayerLayout(home.cell, home.layoutBroken);
		}
		home.name = home.extra ? MainCellName(home) : game::CellName(a_cell);
		BuildAreas(home);
		home.backup = Store::Get().LatestHomeBackup(home.cell);
		Resolve(home);
		_home = std::move(home);
		if (Store::Get().LayoutPending(_home->cell)) {
			Save(*_home);  // retry the latest setup on re-entry, even without another edit
		} else {
			Publish();
		}

		const auto& h = *_home;
		if (h.extra) {
			const auto* area = h.HereArea();
			logger::info("Cell {} ({}): part of {} ({})", area ? area->name : game::CellName(a_cell), h.here.ToString(), h.name, h.cell.ToString());
		}
		LogAreas(h);
		logger::info("Cell {} ({}): {}", h.name, h.cell.ToString(),
			h.layout                                                        ? "player layout"s :
			h.layoutBroken                                                  ? "player layout file is broken (left untouched)"s :
			h.resolution.kind == core::LayoutResolution::Kind::Template ? "template available"s :
			                                                                  "no layout"s);
		if (!h.layout && h.backup) {
			// Only a reset leaves a home without its file and with a history (DESIGN §6.6): it stays reset; Restore last
			// setup can bring it back.
			logger::info("  reset; its last setup ({}) can be restored: {}", h.backup->date, Store::PathText(h.backup->path));
		}
	}

	void HomeRegistry::Resolve(Home& a_home)
	{
		a_home.bestFit.reset();
		const auto templates = Store::Get().Templates();
		a_home.resolution = core::ResolveLayout(a_home.layout ? &*a_home.layout : nullptr, templates, a_home.cell, game::LoadedPlugins());
		if (const auto* best = a_home.BestTemplate()) {
			logger::info("  template: {} v{} by {} ({}), {} alternative(s)", best->layout.name, best->layout.version, best->layout.author,
				best->source, a_home.resolution.alternatives.size());
		}
		for (const auto& rejected : a_home.resolution.rejected) {
			if (rejected.index < templates.size()) {
				std::string missing;
				for (const auto& p : rejected.missingPlugins) {
					missing += missing.empty() ? p : ", " + p;
				}
				std::string conflicting;
				for (const auto& p : rejected.conflictingPlugins) {
					conflicting += conflicting.empty() ? p : ", " + p;
				}
				if (!missing.empty()) {
					logger::info("  template {} not offered: missing {}", templates[rejected.index].source, missing);
				}
				if (!conflicting.empty()) {
					logger::info("  template {} not offered: {} rebuilds this home (conflicts)", templates[rejected.index].source, conflicting);
				}
			}
		}
	}

	bool HomeRegistry::Save(Home& a_home)
	{
		if (!a_home.layout) {
			return false;
		}
		if (a_home.layoutBroken) {
			logger::error("Not saving {}: the existing layout file could not be parsed. Fix or delete it first.", a_home.cell.ToString());
			return false;
		}
		// The cell being edited decides the file, never what the layout itself claims.
		a_home.layout->cell = a_home.cell;
		const bool ok = SaveSetup(a_home.cell, *a_home.layout, a_home.DisplayName());
		a_home.dirty = !ok;
		// Cell membership follows the live layout, including edits waiting for a retry.
		if (RebuildAreasIfChanged(a_home) && a_home.extra && !a_home.HereArea()) {
			_stale = true;
		}
		Publish();  // in-memory edits are what the display shows, saved or not
		return ok;
	}

	void HomeRegistry::Flush(bool a_all)
	{
		if (_home && _home->dirty) {
			Save(*_home);
		}
		if (a_all) {
			// A player can leave while both locations are locked and save the game somewhere else.
			// Copy the keys first: a successful retry erases that entry.
			for (const auto& cell : Store::Get().PendingLayoutCells()) {
				if (!_home || cell != _home->cell) {
					RetryPendingLayout(cell);
				}
			}
		}
	}

	void HomeRegistry::RetryPendingLayout(const core::FormRef& a_cell)
	{
		auto& store = Store::Get();
		if (!store.LayoutPending(a_cell)) {
			return;  // saved or reset while the task was waiting
		}
		if (_home && _home->cell == a_cell) {
			Save(*_home);  // learned destinations may have changed since the failed write
			return;
		}
		bool broken = false;
		if (const auto layout = store.LoadPlayerLayout(a_cell, broken)) {
			SaveSetup(a_cell, *layout, HomeNameOf(a_cell));
		}
	}

	core::Layout& HomeRegistry::EnsureLayout(Home& a_home)
	{
		if (!a_home.layout) {
			core::Layout layout;
			layout.name = a_home.name;
			layout.author = "Player";
			layout.version = "1.0.0";
			layout.cell = a_home.cell;
			a_home.layout = std::move(layout);
			Resolve(a_home);
			display::watch::OnCell("setup");  // the arrival read may have run before the first manual setup
		}
		return *a_home.layout;
	}

	bool HomeRegistry::ApplyBestTemplate(Home& a_home)
	{
		const auto* best = a_home.BestTemplate();
		if (!best) {
			return false;
		}
		return ApplyTemplate(a_home, *best);
	}

	const core::TemplateFit* HomeRegistry::BestTemplateFit(Home& a_home)
	{
		if (a_home.bestFit) {
			return &*a_home.bestFit;
		}
		const auto* best = a_home.BestTemplate();
		auto*       player = game::Player();
		auto*       cell = player ? player->GetParentCell() : nullptr;
		if (!best || a_home.extra || !cell || cell->GetFormID() != a_home.cellId || !cell->IsAttached()) {
			return nullptr;
		}
		const auto& fit = a_home.bestFit.emplace(CheckTemplateFit(best->layout, cell));
		if (log::FirstTime(std::format("template-fit:{}:{}", a_home.cell.ToString(), best->source))) {
			const auto counts = std::format("{} of {} references there ({} present, {} not built yet, {} disabled or deleted, {} missing; {} not checked)",
				fit.present + fit.notBuilt, fit.checked, fit.present, fit.notBuilt, fit.disabled, fit.missing, fit.unknown);
			if (fit.fits) {
				logger::debug("{}: template {} fits: {}", a_home.name, best->source, counts);
			} else {
				logger::info("{}: template {} may not fit this home (another mod may have rebuilt it): {}; offered, not enabled automatically",
					a_home.name, best->source, counts);
			}
		}
		return &fit;
	}

	bool HomeRegistry::ApplyTemplate(Home& a_home, const core::TemplateCandidate& a_template)
	{
		if (a_home.layoutBroken) {
			logger::error("Not applying template {} to {}: the existing layout file could not be parsed", a_template.source, a_home.name);
			return false;
		}
		// What is there now is kept: unsaved changes are written, then the file goes to its history (DESIGN §6.6), so
		// Saved setups can bring it back.
		if (a_home.layout && a_home.dirty && !Save(a_home)) {
			return false;
		}
		if (!Store::Get().BackupPlayerLayout(a_home.cell)) {
			logger::error("Not applying template {} to {}: the current layout could not be backed up", a_template.source, a_home.name);
			return false;
		}
		if (a_home.layout) {
			Store::Get().KeepHomeBackupHistoryNext(a_home.cell);
		}
		const auto source = a_template.source;  // a_template may live in the store; copy what we log
		const auto version = a_template.layout.version;
		const auto before = !a_home.layout ? "no setup"s : a_home.layout->basedOn ? *a_home.layout->basedOn : "a custom setup"s;
		// The filters the template carries (DESIGN §7.3) join the player's own, which are never replaced: one with the same
		// id and meaning is the player's, one whose id the player uses for another filter comes in under a new id, and the
		// template follows it (core::ImportFilters).
		std::optional<core::TemplateCandidate> relinked;
		{
			core::Diagnostics filterDiags;
			const auto        carried = core::CarriedFilters(a_template.layout, a_template.source, filterDiags);
			Store::LogDiagnostics(filterDiags, "Template filters");
			if (const auto import = Store::Get().ImportFilters(carried); !import.added.empty() || !import.relinked.empty()) {
				logger::info("Template {}: {} filter(s) added to Filters.json, {} relinked", source, import.added.size(), import.relinked.size());
				relinked = a_template;
				core::RelinkFilters(relinked->layout, import.relinked);
			}
		}
		// The saved outfits its mannequins wear (core/Outfit.h) join the player's; the template follows any new id.
		{
			core::Diagnostics outfitDiags;
			const auto        carried = core::CarriedOutfits(a_template.layout, a_template.source, outfitDiags);
			Store::LogDiagnostics(outfitDiags, "Template outfits");
			if (const auto import = Store::Get().ImportOutfits(carried); import.added > 0 || !import.relinked.empty()) {
				logger::info("Template {}: {} outfit(s) added to Outfits.json, {} relinked", source, import.added, import.relinked.size());
				if (!relinked) {
					relinked = a_template;
				}
				core::RelinkOutfits(relinked->layout, import.relinked);
			}
		}
		auto       layout = core::ApplyTemplate(relinked ? *relinked : a_template, a_home.layout ? &*a_home.layout : nullptr);
		layout.cell = a_home.cell;
		a_home.layout = std::move(layout);
		Resolve(a_home);
		display::watch::OnCell("setup");  // includes a whole-home template applied from an extra cell
		logger::info("Applied template {} v{} to {} (player data merged)", source, version, a_home.name);
		logger::debug("{}: template switched from {} to {}", a_home.name, before, core::MakeBasedOn(source, version));
		if (!Save(a_home) && Store::Get().LayoutStatus(a_home.cell) != Store::LayoutSave::RecoveryCopy) {
			return false;  // do not remove another cell's setup until this one is durable
		}
		if (TakeInUntouchedCells(a_home) > 0) {
			BuildAreas(a_home);  // the cells taken in are areas now, even when the layout lists the same cells as before
			LogAreas(a_home);
			Publish();
		}
		return true;
	}

	std::vector<core::FilterUse> HomeRegistry::FilterUses() const
	{
		const auto& store = Store::Get();
		std::vector<core::FilterUse> uses;
		const auto inMemory = [&](const core::FormRef& a_cell) -> const Home* {
			for (const auto* h : { _home ? &*_home : nullptr, _departed ? &*_departed : nullptr }) {
				if (h && h->cell == a_cell && !h->layoutBroken) {
					return h;
				}
			}
			return nullptr;
		};
		for (const auto& [cell, file] : store.FilterUsesByHome()) {
			if (!inMemory(cell)) {
				uses.insert(uses.end(), file.uses.begin(), file.uses.end());
			}
		}
		for (const auto* h : { _home ? &*_home : nullptr, _departed ? &*_departed : nullptr }) {
			if (!h || h->layoutBroken || (h == (_departed ? &*_departed : nullptr) && _home && _home->cell == h->cell)) {
				continue;
			}
			if (h->layout) {
				const auto own = core::FilterUsesOf(*h->layout, h->cell);
				uses.insert(uses.end(), own.begin(), own.end());
			}
		}
		const auto global = core::FilterUsesOf(store.GlobalKeep(), std::nullopt);
		uses.insert(uses.end(), global.begin(), global.end());
		return uses;
	}

	std::string HomeRegistry::HomeNameOf(const core::FormRef& a_cell) const
	{
		for (const auto* h : { _home ? &*_home : nullptr, _departed ? &*_departed : nullptr }) {
			if (h && h->cell == a_cell) {
				return h->DisplayName();
			}
		}
		const auto& byHome = Store::Get().FilterUsesByHome();
		if (const auto it = byHome.find(a_cell); it != byHome.end() && !it->second.name.empty()) {
			return it->second.name;
		}
		auto* form = game::LookupForm(a_cell);
		if (auto* cell = form ? form->As<RE::TESObjectCELL>() : nullptr) {
			return game::CellName(cell);
		}
		return a_cell.ToString();
	}

	bool HomeRegistry::CanSetUpMainCell(const core::TemplateCandidate& a_whole) const
	{
		return a_whole.layout.cell && !Store::Get().HasPlayerLayoutFile(*a_whole.layout.cell);
	}

	bool HomeRegistry::ApplyTemplateToMainCell(const core::TemplateCandidate& a_whole)
	{
		if (!CanSetUpMainCell(a_whole)) {
			logger::info("Template {}: its main cell has a setup file (or names none); not applied from {}", a_whole.source, _home ? _home->name : "here"s);
			return false;
		}
		const auto whole = a_whole;  // a_whole lives in the store, which the save may rescan
		Home       main;
		main.cell = *whole.layout.cell;
		main.here = main.cell;
		main.name = MainCellName(main);
		BuildAreas(main);
		logger::info("Template {}: set up {} ({}) from {}", whole.source, main.name, main.cell.ToString(), _home ? _home->name : "here"s);
		if (!ApplyTemplate(main, whole)) {
			if (Store::Get().LayoutPending(main.cell)) {
				_stale = true;
			}
			return false;
		}
		_stale = true;  // the next Current() loads this cell as an area of that home
		return true;
	}

	bool HomeRegistry::SetTemplateHidden(Home& a_home, std::string_view a_source, bool a_hidden)
	{
		if (!a_home.layout || a_home.layoutBroken) {
			return false;
		}
		if (!(a_hidden ? core::HideTemplate(*a_home.layout, a_source) : core::UnhideTemplate(*a_home.layout, a_source))) {
			return false;
		}
		Resolve(a_home);
		logger::info("{}: template {} {}", a_home.name, a_source, a_hidden ? "removed from this home" : "added back");
		return Save(a_home);
	}

	void HomeRegistry::RefreshTemplates()
	{
		if (_home) {
			Resolve(*_home);
			logger::debug("Cell {}: templates resolved again ({} eligible)", _home->name,
				_home->resolution.alternatives.size() + (_home->resolution.chosen ? 1u : 0u));
		}
	}

	bool HomeRegistry::Reset(Home& a_home)
	{
		if (a_home.layout && a_home.dirty && !Save(a_home)) {
			return false;
		}
		if (!Store::Get().BackupAndRemovePlayerLayout(a_home.cell)) {
			return false;
		}
		a_home.layout.reset();
		display::watch::OnCell("reset");
		a_home.layoutBroken = false;
		a_home.dirty = false;
		// The setup is the newest entry of its history now (Restore last setup); nothing brings it back on its own.
		Store::Get().KeepHomeBackupHistoryNext(a_home.cell);
		a_home.backup = Store::Get().LatestHomeBackup(a_home.cell);
		RebuildAreasIfChanged(a_home);  // only the main cell is left
		if (a_home.extra) {
			_stale = true;  // the player's cell belonged to the home through that layout: on its own from now on
		}
		Resolve(a_home);
		Publish();
		logger::info("Reset home {}", a_home.name);
		return true;
	}

	HomeRegistry::RestoreResult HomeRegistry::RestoreBackup(Home& a_home, const std::filesystem::path& a_backup)
	{
		auto restored = Store::Get().LoadHomeBackup(a_home.cell, a_backup);
		if (!restored) {
			return RestoreResult::Broken;
		}
		// What is there now is kept: unsaved changes are written, then the file is copied to a .bak.
		if (a_home.layout && a_home.dirty && !a_home.layoutBroken && !Save(a_home)) {
			return RestoreResult::Failed;
		}
		if (!Store::Get().BackupPlayerLayout(a_home.cell)) {
			logger::error("Not restoring {}: the current layout file could not be backed up", a_home.name);
			return RestoreResult::Failed;
		}
		const auto before = a_home.layout.has_value() ? "replacing its layout"s : a_home.layoutBroken ? "replacing its broken layout file"s : "it had no layout"s;
		a_home.layout = std::move(restored);
		display::watch::OnCell("restore");
		a_home.layoutBroken = false;
		a_home.dirty = true;  // until saved
		Resolve(a_home);
		logger::info("Restored {} from {} ({})", a_home.name, Store::PathText(a_backup), before);
		const bool saved = Save(a_home);
		a_home.backup = Store::Get().LatestHomeBackup(a_home.cell);
		return saved ? RestoreResult::Restored : RestoreResult::Failed;
	}

	// --- multi-cell homes (DESIGN §6.7) ------------------------------------------------------------------------

	std::optional<HomeRegistry::AreaOffer> HomeRegistry::OfferArea()
	{
		auto* player = game::Player();
		auto* cell = player ? player->GetParentCell() : nullptr;
		(void)Current();  // loads the player's cell (and updates where they came from)
		if (!cell || !_cameFrom || !_home || _home->cellId != cell->GetFormID()) {
			return std::nullopt;
		}
		// A setup of its own (or a broken file) wins, and a cell already part of a home stays where it is.
		if (_home->layout || _home->layoutBroken || _home->extra || _cameFrom->home == _home->cell) {
			return std::nullopt;
		}
		if (!CheckExtraCell(cell).ok) {
			return std::nullopt;
		}
		return AreaOffer{ _cameFrom->home, _cameFrom->name, _home->here, _home->cellId };
	}

	bool HomeRegistry::AddArea(const AreaOffer& a_offer, std::string_view a_label)
	{
		const auto offer = OfferArea();
		if (!offer || offer->home != a_offer.home || offer->cellId != a_offer.cellId) {
			logger::info("Add area: the offer to add {} to {} is no longer valid", a_offer.cell.ToString(), a_offer.homeName);
			return false;
		}
		bool broken = false;
		auto layout = Store::Get().LoadPlayerLayout(offer->home, broken);
		if (!layout || broken) {
			logger::warn("Add area: {} has no readable setup; {} not added", offer->homeName, offer->cell.ToString());
			return false;
		}
		if (std::ranges::find(layout->cells, offer->cell, &core::HomeCell::cell) == layout->cells.end()) {
			layout->cells.push_back(core::HomeCell{ offer->cell });
		}
		core::SetHomeCellLabel(layout->cells, offer->cell, a_label);  // the entry is there now
		layout->cell = offer->home;
		pendingAreaEdits[offer->home][offer->cell] = { ui::Notice::Add, _home ? _home->name : ""s };
		const bool saved = SaveSetup(offer->home, *layout, offer->homeName);
		// Only now does the store know the new membership, a pending write included: anything that asks for Current()
		// before the save (display::watch::OnCell does) would load the cell on its own again and use the flag up.
		_stale = true;
		display::watch::OnCell("add area");
		return saved;
	}

	bool HomeRegistry::RenameArea(Home& a_home, const core::FormRef& a_cell, std::string_view a_label)
	{
		if (!a_home.layout || a_home.layoutBroken || a_cell == a_home.cell) {
			return false;
		}
		if (!core::SetHomeCellLabel(a_home.layout->cells, a_cell, a_label)) {
			return false;
		}
		pendingAreaEdits[a_home.cell][a_cell] = { ui::Notice::Rename, ListedCellName(a_home, a_cell) };
		const bool saved = Save(a_home);
		BuildAreas(a_home);  // the same cells, new names (Save only rebuilds when the cells change)
		Publish();
		return saved;
	}

	bool HomeRegistry::RemoveArea(Home& a_home, const core::FormRef& a_cell)
	{
		if (!a_home.layout || a_home.layoutBroken || a_cell == a_home.cell) {
			return false;
		}
		const auto name = ListedCellName(a_home, a_cell);
		const auto removed = std::erase_if(a_home.layout->cells, [&](const core::HomeCell& c) { return c.cell == a_cell; });
		if (removed == 0) {
			return false;
		}
		pendingAreaEdits[a_home.cell][a_cell] = { ui::Notice::Remove, name };
		return Save(a_home);  // rebuilds the areas; the player's cell, if it was that one, is on its own again
	}
}
