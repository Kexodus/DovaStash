#include "Sort/SortEngine.h"

#include <unordered_map>

#include "Game/ArmorIndex.h"
#include "Game/Eligibility.h"
#include "Game/FormUtil.h"
#include "Game/ItemAdapter.h"
#include "Game/ItemMover.h"
#include "Home/Store.h"
#include "Hooks/QuietHooks.h"
#include "Settings.h"
#include "Sort/DisplayFiller.h"
#include "Sort/HomeStock.h"
#include "Sort/DisplayWatch.h"
#include "Icons/IconService.h"
#include "dova/core/Filter.h"
#include "dova/core/Preview.h"

namespace dova::sort
{
	namespace
	{
		// Per-operation container availability (DESIGN §9 "templates bypass none of these checks"). In a
		// multi-cell home, containers in the home's other cells count when they can be reached from here
		// (home::CheckHomeContainer, DESIGN §6.7); the others are skipped like unbuilt ones.
		// Copyable (core stores it in a std::function); the cache is shared.
		class Availability
		{
		public:
			// `a_quiet`: log unavailable containers at debug level only (frequent read-only queries such
			// as CountByCategory would otherwise repeat the warning for every unbuilt Hearthfire wing).
			explicit Availability(const home::Home& a_home, bool a_quiet = false) :
				_home(&a_home),
				_quiet(a_quiet),
				_cache(std::make_shared<std::map<core::FormRef, bool>>()),
				_unvisited(std::make_shared<std::set<core::FormRef>>())
			{}

			// Refused only because its area has not been visited this session (a persistent reference whose cell
			// was never loaded): it takes items again once the player has been there. Asked after operator().
			[[nodiscard]] bool Unvisited(const core::FormRef& a_ref) const { return _unvisited->contains(a_ref); }
			[[nodiscard]] bool AnyUnvisited() const { return !_unvisited->empty(); }

			bool operator()(const core::FormRef& a_ref) const
			{
				if (const auto it = _cache->find(a_ref); it != _cache->end()) {
					return it->second;
				}
				auto*      ref = game::LookupRef(a_ref);
				core::Reach reach = core::Reach::Here;
				const auto verdict = ref ? home::CheckHomeContainer(ref, *_home, &reach) : home::MissingContainer(a_ref, *_home);
				if (verdict.ok) {
					home::HomeRegistry::Get().RememberContainer(*_home, a_ref, ref);
				}
				if (!verdict.ok && ref && !ref->GetParentCell() && reach == core::Reach::Unreachable) {
					_unvisited->insert(a_ref);
				}
				if (!verdict.ok) {
					// Out of reach from this area of a multi-cell home is expected, not a problem, and so is furniture
					// not built yet (Hearthfire): debug. Use template reports those once (Controller CheckSetupContainers).
					if (_quiet || reach == core::Reach::Unreachable || (!ref && _home->MultiCell()) || verdict.notBuilt) {
						logger::debug("Container {} unavailable: {}", a_ref.ToString(), verdict.LogReason());
					} else {
						logger::warn("Container {} unavailable: {}", a_ref.ToString(), verdict.LogReason());
					}
				} else if (!verdict.warning.empty()) {
					logger::debug("{}: {}", game::Describe(ref), verdict.warning);
				}
				_cache->emplace(a_ref, verdict.ok);
				return verdict.ok;
			}

		private:
			const home::Home*                             _home;
			bool                                          _quiet{ false };
			std::shared_ptr<std::map<core::FormRef, bool>> _cache;
			std::shared_ptr<std::set<core::FormRef>>       _unvisited;
		};

		// Name of the area an unvisited container stands in (its editor location: an interior area by cell, an
		// exterior one by worldspace and grid, once known), else "".
		std::string AreaOfUnvisited(const home::Home& a_home, const core::FormRef& a_container)
		{
			auto* ref = game::LookupRef(a_container);
			if (!ref) {
				return {};
			}
			RE::NiPoint3 pos;
			RE::NiPoint3 rot;
			RE::TESForm* where = nullptr;
			if (!ref->GetEditorLocation(pos, rot, where, nullptr) || !where) {
				return {};
			}
			if (const auto* cell = where->As<RE::TESObjectCELL>()) {
				const auto* area = a_home.AreaById(cell->GetFormID());
				return area ? area->name : std::string{};
			}
			const auto grid = core::GridOf(pos.x, pos.y);
			for (const auto& area : a_home.areas) {
				if (area.grid && *area.grid == grid && area.worldspace == where->GetFormID()) {
					return area.name;
				}
			}
			return {};
		}

		// Why Deposit leaves stranded items with the player (DESIGN §6.7): "visit <area> first" when a container they
		// belong in waits for its area to be visited, else the master is away, else nothing here takes them.
		std::string StrandedReason(const home::Home& a_home, const core::Layout& a_layout, const Availability& a_available,
			const std::optional<core::FormRef>& a_waitsFor)
		{
			if (a_waitsFor) {
				const auto area = AreaOfUnvisited(a_home, *a_waitsFor);
				return area.empty() ? "visit its area first"s : std::format("visit {} first", area);
			}
			return a_layout.master && !a_available(*a_layout.master) ? "master not here"s : "no container here takes them"s;
		}

		std::vector<core::ContainerContents> SnapshotManaged(const core::Layout& a_layout, const Availability& a_available, game::StackTable& a_stacks,
			const core::ContainerContents* a_preSnapshotted = nullptr)
		{
			std::vector<core::ContainerContents> out;
			if (a_preSnapshotted) {
				out.push_back(*a_preSnapshotted);
			}
			auto add = [&](const core::FormRef& a_ref) {
				if (std::ranges::any_of(out, [&](const core::ContainerContents& c) { return c.ref == a_ref; })) {
					return;
				}
				if (!a_available(a_ref)) {
					return;
				}
				auto* ref = game::LookupRef(a_ref);
				if (!ref) {
					return;
				}
				auto items = game::SnapshotInventory(ref, a_stacks);
				game::SubtractBaseStock(ref, items, &a_stacks);
				out.push_back(core::ContainerContents{ a_ref, std::move(items) });
			};
			if (a_layout.master) {
				add(*a_layout.master);
			}
			for (const auto& m : core::AreaMasters(a_layout.cells, a_layout.master)) {
				add(m);
			}
			for (const auto& c : a_layout.containers) {
				if (home::IsActiveStorageContainer(a_layout, c)) {
					add(c.ref);
				}
			}
			return out;
		}

		// Every stack in the snapshots, as display stock (SnapshotManaged already excludes base-record stock
		// and unbound/sell/ignored containers).
		void AddStock(std::vector<core::DisplayStock>& a_stocks, const std::vector<core::ContainerContents>& a_contents)
		{
			for (const auto& c : a_contents) {
				for (const auto& item : c.items) {
					if (item.count > 0) {
						a_stocks.push_back(core::DisplayStock{ core::ContainerRef(c.ref), item, item.count });
					}
				}
			}
		}

		core::KeepRules CompileKeep(const core::Layout& a_layout)
		{
			core::Diagnostics diags;
			auto              keep = core::KeepRules::Compile(home::Store::Get().GlobalKeep(), a_layout.keep ? &*a_layout.keep : nullptr, diags);
			for (const auto& d : diags.Items()) {
				logger::debug("Keep rules: {}", d.ToString());
			}
			return keep;
		}

		// What Deposit would move off the player may go on display instead, and so may what has no home here (no container
		// takes it: it would stay on the player) and what is already stored. Never what keep rules keep on the player
		// (`kept`), worn or favorited items, or what Dova Stash never moves (quest items...): Deposit leaves those out. Of
		// a stored item a restocking rule wants, the last copy stays in storage (2026-12-11: books the player carried with
		// no container for them never went on a shelf).
		std::vector<core::DisplayStock> DepositStock(std::span<const core::ItemInfo> a_inventory, std::span<const core::StackDecision> a_why,
			const std::vector<core::ContainerContents>& a_stored, const core::KeepRules& a_keep)
		{
			using enum core::StackDecision::Outcome;
			std::vector<core::DisplayStock> stock;
			for (std::size_t i = 0; i < a_inventory.size() && i < a_why.size(); ++i) {
				const auto& why = a_why[i];
				const auto  spare = why.outcome == Move ? why.moved : why.outcome == NoDestination ? a_inventory[i].count - why.kept : 0;
				if (spare > 0) {
					stock.push_back(core::DisplayStock{ core::ContainerRef::Player(), a_inventory[i], spare });
				}
			}
			const auto first = stock.size();
			AddStock(stock, a_stored);
			const auto&                       categories = home::Store::Get().Categories();
			std::map<core::FormRef, bool>     restocked;  // form -> a restocking rule wants it
			std::map<core::FormRef, std::int32_t> stored;  // form -> stored copies left to offer
			for (auto i = first; i < stock.size(); ++i) {
				const auto& item = stock[i].item;
				auto [it, added] = restocked.try_emplace(item.form, false);
				if (added) {
					it->second = a_keep.RestockRuleFor(item, categories).has_value();
				}
				stored[item.form] += stock[i].available;
			}
			for (auto i = stock.size(); i-- > first;) {  // the last copy of each restocked form stays (from the last stack)
				auto& s = stock[i];
				if (restocked[s.item.form] && stored[s.item.form] > 0) {
					stored[s.item.form] = 0;
					--s.available;
				}
			}
			std::erase_if(stock, [](const core::DisplayStock& a_stock) { return a_stock.available <= 0; });
			return stock;
		}

		std::string Plural(std::int32_t a_n, std::string_view a_word)
		{
			return std::format("{} {}{}", a_n, a_word, a_n == 1 ? "" : "s");
		}

		// Restock (DESIGN §8.7): what to take from `a_stored` so the player carries every restocking quota.
		// Stored copies the display plan takes are left out. Logs one line per rule and per move at debug.
		std::vector<core::Move> PlanRestock(const core::SortPlanner& a_planner, std::span<const core::ItemInfo> a_inventory,
			std::vector<core::ContainerContents> a_stored, const core::KeepRules& a_keep, const display::Prepared& a_displays)
		{
			std::map<std::uint32_t, std::int32_t> reserved;  // stored stack id -> copies going on display
			for (const auto& a : a_displays.plan) {
				if (a.stock < a_displays.stocks.size() && !a_displays.stocks[a.stock].from.IsPlayer()) {
					reserved[a_displays.stocks[a.stock].item.stackId] += a.count;
				}
			}
			for (auto& c : a_stored) {
				for (auto& item : c.items) {
					if (const auto it = reserved.find(item.stackId); it != reserved.end()) {
						item.count = std::max(0, item.count - it->second);
					}
				}
			}
			std::vector<core::RestockLine> lines;
			auto                           moves = a_planner.Restock(a_inventory, a_stored, a_keep, &lines);
			for (const auto& line : lines) {
				logger::debug("Restock: {}: carried {}, taking {}{}", line.label, line.have, line.taken,
					line.have + line.taken < line.quota ? " (storage ran short)" : "");
			}
			if (spdlog::should_log(spdlog::level::debug)) {
				for (const auto& m : moves) {
					const auto c = std::ranges::find_if(a_stored, [&](const core::ContainerContents& a_c) { return a_c.ref == m.from.Ref(); });
					if (c == a_stored.end()) {
						continue;
					}
					const auto item = std::ranges::find_if(c->items, [&](const core::ItemInfo& a_i) { return a_i.stackId == m.stackId; });
					if (item != c->items.end()) {
						logger::debug("Restock: {} [{}] x{} from {}", item->name, item->form.ToString(), m.count, game::Describe(game::LookupRef(c->ref)));
					}
				}
			}
			return moves;
		}

		// One line per stack: where it goes and why, or why it stays (debug; homeless stays in the
		// master at trace, they repeat on every Distribute), then a summary at info.
		void LogDecisions(Op a_op, std::span<const core::ItemInfo> a_items, std::span<const core::StackDecision> a_why)
		{
			using enum core::StackDecision::Outcome;
			const bool                                           debugLog = spdlog::should_log(spdlog::level::debug);
			const bool                                           traceLog = spdlog::should_log(spdlog::level::trace);
			std::map<core::StackDecision::Outcome, std::int32_t> stacks;
			for (std::size_t i = 0; i < a_items.size() && i < a_why.size(); ++i) {
				const auto& d = a_why[i];
				++stacks[d.outcome];
				if (!debugLog && !(traceLog && d.outcome == Homeless)) {
					continue;
				}
				const auto& item = a_items[i];
				const auto  what = std::format("{} [{}] x{}", item.name.empty() ? "<nameless>" : item.name, item.form.ToString(), item.count);
				const auto  kept = d.kept > 0 ? std::format("; {} kept by {}", d.kept, d.keepRule) : std::string{};
				if (d.outcome == Move && d.destination) {
					const auto& dest = *d.destination;
					const auto  container = game::Describe(game::LookupRef(dest.container));
					const auto  reason = dest.reason == core::Destination::Reason::Category ? std::format("category {}", dest.category) :
					                                                                          std::string(core::DestinationReasonName(dest.reason));
					logger::debug("{}: {} -> {} x{} ({}){}", OpName(a_op), what, container, d.moved, reason, kept);
				} else if (d.outcome == Kept) {
					logger::debug("{}: {} stays: kept by {}", OpName(a_op), what, d.keepRule);
				} else if (d.outcome == Homeless) {
					logger::trace("{}: {} stays: homeless", OpName(a_op), what);
				} else {
					logger::debug("{}: {} stays: {}{}", OpName(a_op), what, core::StackDecision::OutcomeName(d.outcome), kept);
				}
			}
			std::string summary;
			for (const auto& [outcome, n] : stacks) {
				summary += std::format("{}{} {}", summary.empty() ? "" : ", ", n, core::StackDecision::OutcomeName(outcome));
			}
			logger::info("{} plan: {} ({})", OpName(a_op), Plural(static_cast<std::int32_t>(a_items.size()), "stack"),
				summary.empty() ? "nothing" : summary);
		}
	}

	std::string_view OpName(Op a_op) noexcept
	{
		switch (a_op) {
		case Op::Deposit:
			return "Deposit";
		case Op::Distribute:
			return "Distribute";
		case Op::SortAll:
			return "Sort all";
		case Op::Retrieve:
			return "Retrieve";
		case Op::Restock:
			return "Restock";
		default:
			return "?";
		}
	}

	Result Run(home::Home& a_home, Op a_op, std::string_view a_pattern, const std::optional<core::FormRef>& a_source)
	{
		Result result;
		if (!a_home.layout) {
			result.message = "Dova Stash: this home is not set up yet";
			return result;
		}
		auto* player = game::Player();
		auto* cell = player ? player->GetParentCell() : nullptr;
		if (!cell || cell->GetFormID() != a_home.cellId) {
			result.message = "Dova Stash: you are no longer in this home";
			result.failed = true;
			return result;
		}

		const auto& layout = *a_home.layout;
		const auto& categories = home::Store::Get().Categories();
		Availability available(a_home);
		core::SortPlanner planner(layout, categories, available);
		if (a_home.extra) {
			planner.SetPlayerArea(a_home.here);  // this area's master takes the leftovers while the home's is away
		}
		game::StackTable  stacks;
		std::vector<core::Move> moves;
		std::optional<core::FormRef> waitsFor;  // Deposit: a container stranded items belong in, its area not visited yet
		std::vector<core::Move> restock;  // Deposit: what Restock after Deposit takes (bRestockAfterDeposit)
		display::Prepared displays;
		const auto        sorting = Settings::GetSingleton().GetSorting();
		// Which ones: display::Prepare. Even with auto-fill switches off, a learned display with items still puts them back.
		const bool        fill = layout.FillDisplays(sorting.FillMode()) != core::DisplayFill::Off ||
		                  std::ranges::any_of(layout.displays, [](const core::DisplayBinding& b) {
		                      return b.IsLearned() && !b.ignored && (b.putBack || !b.learned->empty());
		                  });
		std::int32_t      stranded = 0;  // Deposit: items no reachable container takes (their area is not loaded)

		logger::info("{} in {} ({}){}", OpName(a_op), a_home.name, a_home.cell.ToString(),
			a_op == Op::Retrieve ? std::format(" pattern '{}'", a_pattern) : "");
		const auto started = std::chrono::steady_clock::now();
		struct Timer
		{
			std::chrono::steady_clock::time_point start;
			Op                                    op;
			~Timer()
			{
				const auto ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
				logger::debug("{} took {:.1f} ms", OpName(op), ms);
			}
		} timer{ started, a_op };

		switch (a_op) {
		case Op::Deposit:
			{
				const auto                       inventory = game::SnapshotInventory(player, stacks);
				const auto                       keep = CompileKeep(layout);
				std::vector<core::StackDecision> why;
				const bool                       explain = spdlog::should_log(spdlog::level::info);
				const bool                       restocks = sorting.restockAfterDeposit && keep.Restocks();
				moves = planner.Deposit(inventory, keep, &why);
				if (explain) {
					LogDecisions(a_op, inventory, why);
				}
				for (std::size_t i = 0; i < why.size() && i < inventory.size(); ++i) {
					if (why[i].outcome == core::StackDecision::Outcome::NoDestination) {
						stranded += inventory[i].count;
					}
				}
				if (stranded > 0 && available.AnyUnvisited()) {
					// Planned again as if the unvisited containers were here: where the stranded items would go. Only
					// the reason the HUD gives comes from it; nothing is moved by this plan.
					core::SortPlanner wide(layout, categories, [available](const core::FormRef& a_ref) { return available(a_ref) || available.Unvisited(a_ref); });
					if (a_home.extra) {
						wide.SetPlayerArea(a_home.here);
					}
					std::vector<core::StackDecision> whyWide;
					(void)wide.Deposit(inventory, keep, &whyWide);
					for (std::size_t i = 0; i < why.size() && i < whyWide.size(); ++i) {
						if (why[i].outcome == core::StackDecision::Outcome::NoDestination && whyWide[i].outcome == core::StackDecision::Outcome::Move &&
							whyWide[i].destination && available.Unvisited(whyWide[i].destination->container)) {
							waitsFor = whyWide[i].destination->container;
							break;
						}
					}
				}
				std::vector<core::ContainerContents> stored;
				if (fill || restocks) {
					stored = SnapshotManaged(layout, available, stacks);
				}
				if (fill) {
					displays = display::Prepare(a_home, cell, DepositStock(inventory, why, stored, keep), {}, false, &stacks);
					core::ReserveForDisplays(moves, displays.stocks, displays.plan);
				}
				// Planned from the same snapshots: what Deposit keeps is what Restock counts (a quota the player is
				// short of had nothing of it deposited), and what goes on display stays out of it.
				if (restocks) {
					restock = PlanRestock(planner, inventory, std::move(stored), keep, displays);
				}
			}
			break;
		case Op::Distribute:
			{
				// The home's master, or an area master (an inbox too, DESIGN §6.7): its leftovers stay in it.
				const auto source = a_source ? a_source : layout.master;
				if (!source || !layout.IsAnyMaster(*source) || !available(*source)) {
					result.message = "Dova Stash: the master container is unavailable";
					result.failed = true;
					return result;
				}
				auto* master = game::LookupRef(*source);
				auto  contents = game::SnapshotInventory(master, stacks);
				game::SubtractBaseStock(master, contents, &stacks);
				std::vector<core::StackDecision> why;
				const bool                       explain = spdlog::should_log(spdlog::level::info);
				moves = planner.Distribute(contents, *source, explain ? &why : nullptr);
				if (explain) {
					LogDecisions(a_op, contents, why);
				}
				// Let open displays/mannequins pull matching gear before it gets stashed into generic containers.
				// Reuse `contents` for `*source` so `ReserveForDisplays` matches the exact same stack IDs as `moves`.
				if (fill) {
					std::vector<core::DisplayStock> stock;
					const core::ContainerContents   masterSnapshot{ *source, contents };
					const auto                      managed = SnapshotManaged(layout, available, stacks, &masterSnapshot);
					AddStock(stock, managed);
					displays = display::Prepare(a_home, cell, std::move(stock), {}, false, &stacks);
					core::ReserveForDisplays(moves, displays.stocks, displays.plan);
				}
			}
			break;
		case Op::SortAll:
			{
				const auto contents = SnapshotManaged(layout, available, stacks);
				moves = planner.SortAll(contents);
				if (fill) {
					std::vector<core::DisplayStock> stock;
					AddStock(stock, contents);
					displays = display::Prepare(a_home, cell, std::move(stock), {}, false, &stacks);
					core::ReserveForDisplays(moves, displays.stocks, displays.plan);
				}
				// What the containers came with (DESIGN §8.1a): the base record's share of a stack, which `contents` leaves out,
				// so no copy is planned twice and none goes on display; from a sell chest also gold and what it would not take.
				std::ranges::move(sort::stock::Plan(a_home, planner, stacks, core::StockScope::SortAll), std::back_inserter(moves));
			}
			break;
		case Op::Retrieve:
			moves = planner.Retrieve(SnapshotManaged(layout, available, stacks), a_pattern);
			break;
		case Op::Restock:
			{
				const auto keep = CompileKeep(layout);
				if (!keep.Restocks()) {
					result.message = "Dova Stash: no restock targets here";
					return result;
				}
				const auto inventory = game::SnapshotInventory(player, stacks);
				moves = PlanRestock(planner, inventory, SnapshotManaged(layout, available, stacks), keep, displays);
			}
			break;
		}

		result.ran = true;
		if (moves.empty() && restock.empty() && !displays.plan.empty()) {
			logger::info("{}: no moves", OpName(a_op));
			result.displaysStarted = display::Fill(a_home.cellId, displays, stacks);
			return result;  // Fill tells the player what went on display
		}
		if (moves.empty() && restock.empty()) {
			switch (a_op) {
			case Op::Deposit:
				if (stranded > 0) {
					// Everything waits for an area that is not loaded (DESIGN §6.7): say so, not "nothing to deposit".
					result.message = std::format("Dova Stash: nothing deposited ({} left: {})", Plural(stranded, "item"), StrandedReason(a_home, layout, available, waitsFor));
				} else {
					result.message = "Dova Stash: nothing to deposit";
				}
				break;
			case Op::Distribute:
				result.message = {};  // closing the master with nothing to sort: stay quiet
				break;
			case Op::SortAll:
				result.message = "Dova Stash: everything is already in place";
				break;
			case Op::Retrieve:
				result.message = "Dova Stash: nothing to retrieve";
				break;
			case Op::Restock:
				result.message = "Dova Stash: nothing to restock";
				break;
			}
			logger::info("{}: no moves", OpName(a_op));
			return result;
		}

		const game::EndpointResolver resolve = [&](const core::ContainerRef& a_end) -> RE::TESObjectREFR* {
			if (a_end.IsPlayer()) {
				return player;
			}
			return available(a_end.Ref()) ? game::LookupRef(a_end.Ref()) : nullptr;
		};
		const auto report = moves.empty() ? game::MoveReport{} : game::ItemMover::Execute(moves, stacks, resolve);
		// Restock after Deposit: other stacks (stored ones; the deposit's are the player's), moved after it.
		const auto restocked = restock.empty() ? game::MoveReport{} : game::ItemMover::Execute(restock, stacks, resolve);
		if (!restock.empty()) {
			logger::info("Restock after Deposit: {} in {}", Plural(restocked.items, "item"), Plural(restocked.stacks, "stack"));
		}
		result.items = report.items + restocked.items;
		result.displaysStarted = display::Fill(a_home.cellId, displays, stacks);

		const auto containers = static_cast<std::int32_t>(a_op == Op::Retrieve ? report.sources.size() : report.targets.size());
		switch (a_op) {
		case Op::Deposit:
			if (moves.empty()) {
				result.message = std::format("Dova Stash: restocked {}", Plural(restocked.items, "item"));
			} else {
				result.message = std::format("Dova Stash: deposited {} into {}", Plural(report.items, "item"), Plural(containers, "container"));
				if (restocked.items > 0) {
					result.message += std::format(", restocked {}", restocked.items);
				}
			}
			if (stranded > 0) {
				// The master and their containers are in an area that is not loaded (DESIGN §6.7): they wait for it.
				result.message += std::format(" ({} left: {})", Plural(stranded, "item"), StrandedReason(a_home, layout, available, waitsFor));
			}
			break;
		case Op::Distribute:
			result.message = std::format("Dova Stash: sorted {} into {}", Plural(report.items, "item"), Plural(containers, "container"));
			break;
		case Op::SortAll:
			result.message = std::format("Dova Stash: re-sorted {} into {}", Plural(report.items, "item"), Plural(containers, "container"));
			break;
		case Op::Retrieve:
			result.message = std::format("Dova Stash: retrieved {} from {}", Plural(report.items, "item"), Plural(containers, "container"));
			break;
		case Op::Restock:
			result.message = std::format("Dova Stash: restocked {}", Plural(report.items, "item"));
			break;
		}
		if (const auto skipped = report.skipped + report.errors + restocked.skipped + restocked.errors; skipped > 0) {
			result.message += std::format(" ({} skipped, see DovaStash.log)", skipped);
		}
		return result;
	}

	bool Restocks(const home::Home& a_home)
	{
		return a_home.layout && core::RestockApplies(home::Store::Get().GlobalKeep(), a_home.layout->keep ? &*a_home.layout->keep : nullptr);
	}

	Result RestockLeft(home::Home& a_home)
	{
		Result result;
		auto*  player = game::Player();
		if (!a_home.layout || !player) {
			return result;
		}
		const auto& layout = *a_home.layout;
		const auto  keep = CompileKeep(layout);
		if (!keep.Restocks()) {
			return result;
		}
		// Quiet: a non-persistent container of a cell that is no longer loaded is expected here, not a problem.
		Availability      available(a_home, true);
		core::SortPlanner planner(layout, home::Store::Get().Categories(), available);
		game::StackTable  stacks;
		const auto        inventory = game::SnapshotInventory(player, stacks);
		auto              stored = SnapshotManaged(layout, available, stacks);
		logger::info("Restock on leaving {} ({}): {} still in reach", a_home.name, a_home.cell.ToString(),
			Plural(static_cast<std::int32_t>(stored.size()), "container"));
		result.ran = true;
		const auto moves = stored.empty() ? std::vector<core::Move>{} : PlanRestock(planner, inventory, std::move(stored), keep, display::Prepared{});
		if (moves.empty()) {
			logger::info("Restock: no moves");
			return result;
		}
		const game::EndpointResolver resolve = [&](const core::ContainerRef& a_end) -> RE::TESObjectREFR* {
			if (a_end.IsPlayer()) {
				return player;
			}
			return available(a_end.Ref()) ? game::LookupRef(a_end.Ref()) : nullptr;
		};
		const auto report = game::ItemMover::Execute(moves, stacks, resolve);
		result.items = report.items;
		result.message = std::format("Dova Stash: restocked {}", Plural(report.items, "item"));
		if (const auto skipped = report.skipped + report.errors; skipped > 0) {
			result.message += std::format(" ({} skipped, see DovaStash.log)", skipped);
		}
		return result;
	}

	Result FillDisplay(home::Home& a_home, const core::FormRef& a_display, bool a_force)
	{
		Result result;
		auto*  player = game::Player();
		auto*  cell = player ? player->GetParentCell() : nullptr;
		auto*  ref = game::LookupRef(a_display);
		if (!a_home.layout || !ref || !cell || cell->GetFormID() != a_home.cellId) {
			return result;
		}
		const auto  found = game::DisplayAt(ref);
		// A shield plaque is one display: its slots fill together (game::PlaqueSlots).
		const auto  slots = found && found->plaqueRef ? game::PlaqueSlots(*found) : std::vector<game::FoundDisplay>{};
		const auto* binding = slots.empty() ? a_home.layout->FindDisplay(a_display) : game::PlaqueBinding(slots, *a_home.layout);
		const auto  kind = found ? std::optional{ found->kind } : binding ? binding->kind : std::nullopt;
		// A rack slot inside a display case goes by the Display cases switch (DisplayAt knows its case).
		const auto  fillKind = found ? std::optional{ game::FillKindOf(*found) } : kind;
		const auto  name = slots.empty() ? game::DisplayName(ref, kind) : game::PlaqueName(slots, &*a_home.layout);
		const auto  mode = a_force ? core::DisplayFill::All : a_home.layout->FillDisplays(Settings::GetSingleton().GetSorting().FillMode());
		const auto  where = a_home.layout->fillDisplays ? "in this home" : "in the settings";
		if (display::Busy()) {
			result.message = "Dova Stash: still putting things on display; try again in a moment";
			result.failed = true;
			return result;
		}
		// Learned (core/DisplayLearn.h): Put back, whatever the switches say: only what the player placed and is missing (a
		// plaque: each slot by its own entry).
		std::vector<std::pair<game::FoundDisplay, std::vector<core::FormRef>>> missing;
		bool                                                                     learned = false;
		for (const auto& d : slots.empty() && found ? std::vector{ *found } : slots) {
			const auto  dref = game::ToFormRef(RE::TESForm::LookupByID(d.ref));
			const auto* own = dref ? a_home.layout->FindDisplay(*dref) : nullptr;
			if (!own || !own->IsLearned() || own->ignored) {
				continue;
			}
			learned = true;
			const auto holds = game::DisplayContents(d);
			auto       lack = core::LearnedMissing(*own->learned, holds.value_or(std::vector<core::FormRef>{}));
			if (holds && !lack.empty()) {
				missing.emplace_back(d, std::move(lack));
			}
		}
		if (learned && !a_force) {
			if (missing.empty()) {
				result.message = std::format("Dova Stash: {} holds everything you placed", name);
				return result;
			}
		} else {
			if (mode == core::DisplayFill::Off) {
				result.message = std::format("Dova Stash: putting gear on displays is off {}", where);
				result.failed = true;
				return result;
			}
			// A display declared by `kind` alone is unique by its entry's items (as display::Prepare judges it).
			const bool unique = found ? found->unique : binding && binding->kind && core::IsUniqueDisplay(*binding->kind, binding->items.size());
			if (fillKind && !core::DisplayFillTakes(mode, *fillKind, unique)) {
				result.message = std::format("Dova Stash: only {} are filled {}", display::FillKindsText(mode), where);
				result.failed = true;
				return result;
			}
		}
		std::vector<RE::FormID> only{ ref->GetFormID() };
		if (learned && !a_force) {
			only.clear();
			for (const auto& [d, lack] : missing) {
				only.push_back(d.ref);
			}
		} else if (!slots.empty()) {
			// The plaque's slots that are built and take something; the others stay as they are.
			only.clear();
			bool built = false;
			for (const auto& s : slots) {
				if (game::DisplayAvailable(s)) {
					built = true;
					if (!game::DisplayFull(s)) {
						only.push_back(s.ref);
					}
				}
			}
			if (!built) {
				result.message = std::format("Dova Stash: {} isn't built yet", name);
				result.failed = true;
				return result;
			}
			if (only.empty()) {
				result.message = std::format("Dova Stash: {} is full", name);
				return result;
			}
		} else if (found) {
			if (!game::DisplayAvailable(*found)) {
				result.message = std::format("Dova Stash: {} isn't built yet", name);
				result.failed = true;
				return result;
			}
			if (game::DisplayFullFor(*found, binding)) {
				result.message = std::format("Dova Stash: {} is full", name);
				return result;
			}
		}

		const auto&       layout = *a_home.layout;
		Availability      available(a_home);
		core::SortPlanner planner(layout, home::Store::Get().Categories(), available);
		if (a_home.extra) {
			planner.SetPlayerArea(a_home.here);
		}
		game::StackTable stacks;
		const auto       inventory = game::SnapshotInventory(player, stacks);
		const auto       stored = SnapshotManaged(layout, available, stacks);
		std::vector<core::DisplayStock> stock;
		if (a_force) {
			// Explicit redress: any movable, unequipped, unfavorited item in player inventory (matching HaveArmor)
			// plus active stash containers, so Deposit keep rules never silently block a chosen outfit.
			for (const auto& item : inventory) {
				if (item.count > 0 && core::SortPlanner::CanMove(item) && !item.equipped && !item.favorited) {
					stock.push_back(core::DisplayStock{ core::ContainerRef::Player(), item, item.count });
				}
			}
			AddStock(stock, stored);
		} else {
			std::vector<core::StackDecision> why;
			const auto                       keep = CompileKeep(layout);
			(void)planner.Deposit(inventory, keep, &why);
			stock = DepositStock(inventory, why, stored, keep);
		}
		const auto displays = display::Prepare(a_home, cell, std::move(stock), only, a_force, &stacks);
		if (displays.plan.empty()) {
			if (learned && !a_force) {
				// Nothing it misses is on the player or in the stash: it stays as it is, and its entry keeps every item.
				std::vector<std::string> names;
				for (const auto& [d, lack] : missing) {
					for (const auto& f : lack) {
						const auto* form = game::LookupForm(f);
						names.push_back(form && form->GetName() && *form->GetName() ? form->GetName() : f.ToString());
					}
				}
				result.message = names.size() == 1 ? std::format("Dova Stash: {} is not on you or in your stash", names[0]) :
				                                     std::format("Dova Stash: none of the {} missing items is on you or in your stash", names.size());
				result.failed = true;
			} else if (kind == core::DisplayKind::Mannequin && binding && binding->set) {
				const auto index = game::GetArmorIndex();
				result.message = std::format("Dova Stash: no pieces of {} found in your inventory or stash", game::SetName(*index, *binding->set));
			} else {
				result.message = std::format("Dova Stash: nothing you have or store fits {}", name);
			}
			return result;
		}
		result.ran = true;
		display::Fill(a_home.cellId, displays, stacks);  // tells the player what went up
		return result;
	}

	Result StashMannequinArmor(home::Home& a_home, const core::FormRef& a_mannequin, const std::set<core::FormRef>& a_keepForms)
	{
		Result result;
		auto*  player = game::Player();
		auto*  cell = player ? player->GetParentCell() : nullptr;
		auto*  ref = game::LookupRef(a_mannequin);
		auto*  actor = ref ? ref->As<RE::Actor>() : nullptr;
		if (!a_home.layout || !actor || !cell || cell->GetFormID() != a_home.cellId) {
			return result;
		}
		game::StackTable            stacks;
		const auto                  inventory = game::SnapshotInventory(ref, stacks);
		std::vector<core::ItemInfo> toStash;
		for (auto item : inventory) {
			if (item.type != core::ItemType::Armor || item.count <= 0 || item.questItem || !item.form.IsValid()) {
				continue;
			}
			if (a_keepForms.contains(item.form)) {
				continue;
			}
			// Worn/favorited flags on a mannequin actor must not block explicit stashing.
			item.equipped = false;
			item.favorited = false;
			toStash.push_back(std::move(item));
		}
		if (toStash.empty()) {
			return result;
		}
		display::watch::Ours("redress");  // taking its armor off is Dova Stash's, not the player's

		const auto&       layout = *a_home.layout;
		Availability      available(a_home);
		core::SortPlanner planner(layout, home::Store::Get().Categories(), available);
		if (a_home.extra) {
			planner.SetPlayerArea(a_home.here);
		}
		std::vector<core::StackDecision> why;
		const auto                       planned = planner.Deposit(toStash, core::KeepRules{}, &why);

		std::map<std::uint64_t, core::ContainerRef> destByStack;
		for (const auto& m : planned) {
			destByStack.emplace(m.stackId, m.to);
		}
		auto* fallbackMaster = home::CatchAllHere(a_home);
		auto* equipMgr = RE::ActorEquipManager::GetSingleton();

		std::set<RE::FormID> targets;
		std::int32_t         moved = 0;
		{
			auto                           moveLock = game::ItemMover::AcquireMoveLock();
			game::ItemMover::SuppressScope suppress;
			hooks::quiet::Expect(actor, nullptr);  // its script re-equips what is left after OnItemRemoved: silent too
			for (const auto& item : toStash) {
				const auto* stack = stacks.Find(item.stackId);
				if (!stack || !stack->object || stack->count <= 0) {
					continue;
				}
				const auto live = game::FindLiveStack(ref, stack->object, stack->extra);
				if (!live.found || live.count <= 0) {
					continue;
				}
				const auto count = std::min(stack->count, live.count);
				RE::TESObjectREFR* dest = nullptr;
				if (const auto it = destByStack.find(item.stackId); it != destByStack.end()) {
					dest = it->second.IsPlayer() ? static_cast<RE::TESObjectREFR*>(player) : game::LookupRef(it->second.Ref());
				}
				if (!dest) {
					dest = fallbackMaster ? fallbackMaster : static_cast<RE::TESObjectREFR*>(player);
				}
				if (!dest || dest == ref || dest->IsDeleted() || dest->IsDisabled()) {
					continue;
				}
				if (equipMgr) {
					// No unequip sound (DESIGN §8.2): the arguments after the extra list are UnequipObject's defaults but a_playSounds.
					equipMgr->UnequipObject(actor, stack->object, stack->extra, 1, nullptr, true, false, false);
				}
				const auto before = game::LiveCount(dest, stack->object);
				game::ClearSpuriousOwner(stack->extra, item.name);
				const auto reason = dest == player ? RE::ITEM_REMOVE_REASON::kRemove : RE::ITEM_REMOVE_REASON::kStoreInContainer;
				ref->RemoveItem(stack->object, count, reason, stack->extra, dest);
				const auto after = game::LiveCount(dest, stack->object);
				if (after > before) {
					moved += after - before;
					targets.insert(dest->GetFormID());
				} else {
					logger::warn("Mannequin stash: {} did not arrive in {}", item.name, game::Describe(dest));
				}
			}
		}

		result.ran = moved > 0;
		result.items = moved;
		if (moved > 0) {
			result.message = std::format("Dova Stash: stashed {} piece{} from mannequin into {} container{}", moved, moved == 1 ? "" : "s",
				targets.size(), targets.size() == 1 ? "" : "s");
		}
		return result;
	}

	namespace
	{
		// What a container holds that a move may take: its own stock, never a quest item or an unplayable token.
		std::vector<core::ItemInfo> MovableItems(RE::TESObjectREFR* a_ref, game::StackTable& a_stacks)
		{
			auto items = game::SnapshotInventory(a_ref, a_stacks);
			game::SubtractBaseStock(a_ref, items, &a_stacks);
			std::erase_if(items, [](const core::ItemInfo& a_item) { return a_item.count <= 0 || a_item.questItem || !a_item.playable; });
			return items;
		}

		struct Recovery
		{
			RE::TESObjectREFR*      source{ nullptr };
			game::StackTable        stacks;
			std::vector<core::Move> moves;
			std::int32_t            count{ 0 };
		};

		Recovery PlanRecovery(const home::Home& a_home, const core::FormRef& a_container)
		{
			Recovery plan;
			plan.source = home::HomeRegistry::Get().RecoverySource(a_home, a_container);
			// A player deposit always creates inventory changes. Do not generate leveled loot by
			// inspecting a disabled container whose inventory has never been initialized.
			if (!plan.source || !plan.source->GetInventoryChanges(true)) {
				return plan;
			}
			for (const auto& item : MovableItems(plan.source, plan.stacks)) {
				if (item.equipped || item.favorited) {
					continue;
				}
				if (item.count > std::numeric_limits<std::int32_t>::max() - plan.count) {
					return {};
				}
				plan.moves.push_back({ item.stackId, item.form, item.count, core::ContainerRef(a_container), core::ContainerRef::Player() });
				plan.count += item.count;
			}
			return plan;
		}
	}

	std::int32_t RecoverableCount(const home::Home& a_home, const core::FormRef& a_container)
	{
		return PlanRecovery(a_home, a_container).count;
	}

	Result RecoverContents(const home::Home& a_home, const core::FormRef& a_container, std::int32_t a_confirmed)
	{
		const auto plan = PlanRecovery(a_home, a_container);
		if (!plan.source) {
			return { .message = "Dova Stash: that container is no longer eligible for recovery", .failed = true };
		}
		if (plan.count <= 0 || plan.count != a_confirmed) {
			return { .message = "Dova Stash: the contents changed. Check the container again.", .failed = true };
		}
		auto* player = game::Player();
		const auto report = game::ItemMover::Execute(plan.moves, plan.stacks, [&](const core::ContainerRef& a_end) -> RE::TESObjectREFR* {
			return a_end.IsPlayer() ? player : a_end.Ref() == a_container ? plan.source : nullptr;
		});
		logger::info("Recovery: {} of {} items from {} to player in {}", report.items, plan.count, a_container.ToString(), a_home.name);
		if (report.items != plan.count || report.errors || report.skipped) {
			return { .ran = true, .items = report.items,
				.message = std::format("Dova Stash: recovered {} of {} items. Check your inventory and DovaStash.log.", report.items, plan.count),
				.failed = true };
		}
		return { .ran = true, .items = report.items,
			.message = std::format("Dova Stash: recovered {} to your inventory", Plural(report.items, "item")) };
	}

	std::int32_t MovableCount(RE::TESObjectREFR* a_container)
	{
		if (!a_container) {
			return 0;
		}
		game::StackTable stacks;
		std::int32_t     count = 0;
		for (const auto& item : MovableItems(a_container, stacks)) {
			count += item.count;
		}
		return count;
	}

	Result EmptyToMaster(home::Home& a_home, const core::FormRef& a_container)
	{
		Result result;
		auto*  player = game::Player();
		auto*  cell = player ? player->GetParentCell() : nullptr;
		if (!a_home.layout || !cell || cell->GetFormID() != a_home.cellId) {
			result.message = "Dova Stash: you are no longer in this home";
			result.failed = true;
			return result;
		}
		const auto&  layout = *a_home.layout;
		Availability available(a_home);
		auto*        master = layout.master && !(*layout.master == a_container) && available(*layout.master) ? game::LookupRef(*layout.master) : nullptr;
		auto*        source = available(a_container) ? game::LookupRef(a_container) : nullptr;
		if (!master || !source) {
			result.message = !master ? "Dova Stash: the master container is out of reach" : "Dova Stash: that container is out of reach";
			result.failed = true;
			return result;
		}

		game::StackTable        stacks;
		const auto              items = MovableItems(source, stacks);
		std::vector<core::Move> moves;
		std::int32_t            wanted = 0;
		for (const auto& item : items) {
			moves.push_back(core::Move{ item.stackId, item.form, item.count, core::ContainerRef(a_container), core::ContainerRef(*layout.master) });
			wanted += item.count;
		}
		result.ran = true;
		const auto masterName = game::RefName(master);
		if (moves.empty()) {
			result.message = std::format("Dova Stash: nothing to send to {}", masterName);
			return result;
		}
		logger::info("Empty to master: {} from {} to {} in {}", Plural(wanted, "item"), game::Describe(source), game::Describe(master), a_home.name);
		const game::EndpointResolver resolve = [&](const core::ContainerRef& a_end) -> RE::TESObjectREFR* {
			if (a_end.IsPlayer()) {
				return nullptr;  // never the player: this moves between two containers only
			}
			return a_end.Ref() == a_container ? source : a_end.Ref() == *layout.master ? master : nullptr;
		};
		const auto report = game::ItemMover::Execute(moves, stacks, resolve);
		result.items = report.items;
		if (report.items == 0) {
			// Nothing could move: the container keeps its items and stays set up (the caller removes nothing).
			result.message = std::format("Dova Stash: nothing could be sent to {} (see DovaStash.log)", masterName);
			result.failed = true;
			return result;
		}
		result.message = std::format("Dova Stash: sent {} to {}", Plural(report.items, "item"), masterName);
		if (const auto left = report.skipped + report.errors; left > 0) {
			result.message += std::format(" ({} skipped, see DovaStash.log)", left);
		}
		return result;
	}

	std::map<std::string, std::int32_t> LearnedByCategory(const core::Layout& a_layout, const core::FormRef& a_container)
	{
		std::map<std::string, std::int32_t> out;
		const auto                          categoriesPtr = home::Store::Get().CategoriesSnapshot();
		const auto&                         categories = *categoriesPtr;
		for (const auto& [item, container] : a_layout.learned) {
			if (!(container == a_container)) {
				continue;
			}
			auto*          form = game::LookupForm(item);
			auto*          object = form ? form->As<RE::TESBoundObject>() : nullptr;
			core::ItemInfo info;
			if (!object || !game::FillBaseInfo(info, object)) {
				continue;
			}
			if (const auto category = categories.Classify(info)) {
				++out[*category];
			}
		}
		return out;
	}

	std::map<std::string, std::int32_t> CountByCategory(home::Home& a_home)
	{
		std::map<std::string, std::int32_t> counts;
		if (!a_home.layout) {
			return counts;
		}
		auto* player = game::Player();
		auto* cell = player ? player->GetParentCell() : nullptr;
		if (!cell || cell->GetFormID() != a_home.cellId) {
			return counts;
		}
		const auto&      categories = home::Store::Get().Categories();
		Availability     available(a_home, true);
		game::StackTable stacks;
		for (const auto& contents : SnapshotManaged(*a_home.layout, available, stacks)) {
			for (const auto& item : contents.items) {
				if (!core::SortPlanner::CanMove(item)) {
					continue;
				}
				counts[categories.Classify(item).value_or(std::string{})] += item.count;
				for (const auto& filter : categories.MatchFilters(item)) {
					counts[filter] += item.count;
				}
			}
		}
		return counts;
	}

	namespace
	{
		// Every category the planner knows with the filter being built in it as "user.preview" (`a_replaces`: the saved
		// filter it edits, left out so its old form doesn't answer for it).
		core::CategorySet WithPreviewFilter(const core::CategoryDef& a_filter, std::string_view a_replaces)
		{
			std::vector<core::CategoryDef> defs;
			for (const auto& c : home::Store::Get().Categories().Categories()) {
				if (!core::IEquals(c.id, a_replaces)) {
					defs.push_back(core::CategoryDefOf(c));
				}
			}
			auto def = a_filter;
			def.id = "user.preview";
			defs.push_back(std::move(def));
			core::Diagnostics diags;
			const auto        resolveFormList = [](const core::FormRef& a_listRef) {
				std::vector<core::FormRef> out;
				auto*                      form = game::LookupForm(a_listRef);
				auto*                      list = form ? form->As<RE::BGSListForm>() : nullptr;
				if (!list) {
					return out;
				}
				list->ForEachForm([&](RE::TESForm* a_entry) {
					if (auto ref = game::ToFormRef(a_entry)) {
						out.push_back(std::move(*ref));
					}
					return RE::BSContainer::ForEachResult::kContinue;
				});
				return out;
			};
			return core::CategorySet::Compile(std::move(defs), resolveFormList, diags);
		}

		std::string ContainerName(const core::Layout& a_layout, const core::FormRef& a_ref)
		{
			if (const auto it = std::ranges::find_if(a_layout.containers, [&](const core::ContainerBinding& c) { return c.ref == a_ref; });
				it != a_layout.containers.end() && !it->label.empty()) {
				return it->label;
			}
			auto* ref = game::LookupRef(a_ref);
			return ref ? game::RefName(ref) : a_ref.ToString();
		}
	}

	FilterPreview PreviewFilter(home::Home& a_home, const core::CategoryDef& a_filter, const std::optional<core::FormRef>& a_target, std::string_view a_replaces,
		std::size_t a_names, std::size_t a_lines)
	{
		FilterPreview preview;
		auto*         player = game::Player();
		if (!player) {
			return preview;
		}
		const auto       set = WithPreviewFilter(a_filter, a_replaces);
		game::StackTable stacks;
		std::vector<core::FilterBacktestSource> sources;
		sources.push_back({ core::ContainerRef::Player(), game::SnapshotInventory(player, stacks) });
		auto*                       cell = player->GetParentCell();
		std::optional<Availability> available;
		if (a_home.layout && cell && cell->GetFormID() == a_home.cellId) {
			available.emplace(a_home, true);
			for (auto& contents : SnapshotManaged(*a_home.layout, *available, stacks)) {
				sources.push_back({ core::ContainerRef(contents.ref), std::move(contents.items) });
			}
		}
		for (const auto& source : sources) {
			for (const auto& item : source.items) {
				if (!core::SortPlanner::CanMove(item) || !set.ItemMatches("user.preview", item)) {
					continue;
				}
				preview.items += item.count;
				if (preview.names.size() < a_names && std::ranges::find(preview.names, item.name) == preview.names.end()) {
					preview.names.push_back(item.name);
				}
			}
		}
		// What Sort all and Deposit would do with it bound to the container the builder is for (nothing moves).
		if (!a_target || !a_home.layout) {
			return preview;
		}
		core::ContainerAvailability availableFn;
		if (available) {
			availableFn = [&](const core::FormRef& a_ref) { return (*available)(a_ref); };
		}
		for (const auto& line : core::BacktestFilter(*a_home.layout, set, "user.preview", *a_target, sources, availableFn)) {
			const auto& source = sources[line.source];
			const auto& item = source.items[line.item];
			(line.comes ? preview.comes : preview.stays) += line.count;
			if (preview.lines.size() >= a_lines) {
				++preview.more;
				continue;
			}
			FilterPreviewLine row;
			row.name = item.name;
			row.count = line.count;
			row.from = source.from.IsPlayer() ? std::string() : ContainerName(*a_home.layout, source.from.Ref());
			row.comes = line.comes;
			row.icon = icons::ForInventoryItem(item);
			if (!line.comes) {
				using R = core::Destination::Reason;
				const auto where = line.elsewhere ? ContainerName(*a_home.layout, *line.elsewhere) : row.from.empty() ? "you"s : row.from;
				// Another filter that ranks first (DESIGN §7.4) is named: nothing else beats a filter but an item route.
				const auto* first = line.reason == R::Category && core::IsUserCategoryId(line.category) ? set.Find(line.category) : nullptr;
				row.why = line.reason == R::Learned  ? std::format("Learned: stays in {}", where) :
				          line.reason == R::Explicit ? std::format("Set by hand: stays in {}", where) :
				          first                      ? std::format("{} comes first: goes to {}", first->name, where) :
				                                       std::format("Goes to {}", where);
				row.beatsLearned = line.beatsLearned;
			}
			preview.lines.push_back(std::move(row));
		}
		return preview;
	}

	bool RefreshFilterIcons(home::Home* a_home)
	{
		const auto& categories = home::Store::Get().Categories();
		std::vector<const core::CategorySet::Category*> filters;
		for (const auto& c : categories.Categories()) {
			if (c.user) {
				filters.push_back(&c);
			}
		}
		auto* player = game::Player();
		if (!player) {
			return false;
		}
		game::StackTable                   stacks;
		std::vector<std::vector<core::ItemInfo>> piles;
		if (!filters.empty()) {
			piles.push_back(game::SnapshotInventory(player, stacks));
			auto* cell = player->GetParentCell();
			if (a_home && a_home->layout && cell && cell->GetFormID() == a_home->cellId) {
				Availability available(*a_home, true);
				for (auto& contents : SnapshotManaged(*a_home->layout, available, stacks)) {
					piles.push_back(std::move(contents.items));
				}
			}
		}
		std::unordered_map<std::string, core::IconRef> out;
		for (const auto* filter : filters) {
			std::vector<core::IconRef> worn;
			for (const auto& pile : piles) {
				for (const auto& item : pile) {
					if (core::SortPlanner::CanMove(item) && categories.ItemMatches(filter->id, item)) {
						worn.push_back(icons::ForInventoryItem(item));
					}
				}
			}
			if (auto icon = core::DominantIcon(worn)) {
				const auto share = std::ranges::count(worn, *icon);
				logger::debug("Filter icons: {} wears {} ({} of {} stacks)", filter->id, icon->label, share, worn.size());
				out.emplace(filter->id, std::move(*icon));
			} else if (!worn.empty()) {
				logger::debug("Filter icons: {} has no icon most of its {} stacks wear; its group's stands", filter->id, worn.size());
			}
		}
		return icons::SetFilterIcons(std::move(out));
	}
}
