#include "Sort/HomeStock.h"

#include "Game/Eligibility.h"
#include "Game/FormUtil.h"
#include "Game/ItemMover.h"
#include "Home/Areas.h"
#include "Home/Store.h"

#include <unordered_map>

namespace dova::sort::stock
{
	namespace
	{
		std::string Plural(std::int32_t a_n, std::string_view a_word)
		{
			return std::format("{} {}{}", a_n, a_word, a_n == 1 ? "" : "s");
		}

		// The containers the home's sort may take from, in planning order: the master, the area masters, then the layout's
		// containers (core::IsHomeStockSource decides which of them).
		std::vector<core::FormRef> Candidates(const core::Layout& a_layout, const std::optional<core::FormRef>& a_only)
		{
			std::vector<core::FormRef> out;
			const auto add = [&](const core::FormRef& a_ref) {
				if ((!a_only || *a_only == a_ref) && std::ranges::find(out, a_ref) == out.end()) {
					out.push_back(a_ref);
				}
			};
			if (a_layout.master) {
				add(*a_layout.master);
			}
			for (const auto& m : core::AreaMasters(a_layout.cells, a_layout.master)) {
				add(m);
			}
			for (const auto& c : a_layout.containers) {
				add(c.ref);
			}
			return out;
		}

		// Who a stack belongs to, when that is someone other than the player (taking it would be stealing): its name, else "".
		// A container base form (TESObjectCONT) is never a legitimate owner (spurious artifact of container drops).
		std::string ForeignOwner(const game::StackRef* a_stack)
		{
			auto* owner = a_stack && a_stack->extra ? a_stack->extra->GetOwner() : nullptr;
			if (!owner || game::IsPlayerOwner(owner) || owner->Is(RE::FormType::Container)) {
				return {};
			}
			return game::Describe(owner);
		}
	}

	std::vector<core::Move> Plan(const home::Home& a_home, const core::SortPlanner& a_planner, game::StackTable& a_stacks, core::StockScope a_scope,
		const std::optional<core::FormRef>& a_only)
	{
		if (!a_home.layout || a_home.layoutBroken) {
			return {};
		}
		const auto&                          layout = *a_home.layout;
		std::vector<core::StockContents>     stock;
		for (const auto& ref : Candidates(layout, a_only)) {
			if (!core::IsHomeStockSource(a_planner, layout, ref) || (a_scope == core::StockScope::Setup && layout.IsAnyMaster(ref))) {
				continue;  // no job, ignored, a display, out of reach, or an inbox at setup
			}
			auto* object = game::LookupRef(ref);
			if (!object) {
				continue;
			}
			if (const auto verdict = home::CheckHomeContainer(object, a_home); !verdict.ok || verdict.scripted) {
				// A script may reject, return or count what it holds: its stock is left as it is.
				logger::info("Home stock: {} skipped ({})", game::Describe(object), verdict.ok ? verdict.warning : verdict.LogReason());
				continue;
			}
			auto full = game::SnapshotInventory(object, a_stacks);
			auto players = full;
			game::SubtractBaseStock(object, players, &a_stacks);
			std::unordered_map<std::uint32_t, std::int32_t> rest;  // stack id -> copies that are not the base record's
			for (const auto& item : players) {
				rest[item.stackId] = item.count;
			}
			core::StockContents mine{ ref, {}, {} };
			for (auto& item : full) {
				const auto it = rest.find(item.stackId);
				const auto others = it != rest.end() ? it->second : 0;
				const auto own = item.count - others;
				if (const auto owner = ForeignOwner(a_stacks.Find(item.stackId)); !owner.empty()) {
					logger::info("Home stock: {} [{}] x{} in {} stays: owned by {}", item.name, item.form.ToString(), item.count, game::Describe(object), owner);
					continue;
				}
				if (own > 0) {
					auto part = item;
					part.count = own;
					mine.own.push_back(std::move(part));
				}
				if (others > 0) {
					item.count = others;
					mine.rest.push_back(std::move(item));
				}
			}
			if (!mine.own.empty() || !mine.rest.empty()) {
				stock.push_back(std::move(mine));
			}
		}
		if (stock.empty()) {
			logger::debug("Home stock in {}: nothing{}", a_home.name, a_only ? std::format(" in {}", a_only->ToString()) : "");
			return {};
		}

		std::vector<std::vector<core::StockDecision>> why;
		auto                                          moves = core::PlanHomeStock(a_planner, layout, stock, a_scope, &why);
		const bool                                           debugLog = spdlog::should_log(spdlog::level::debug);
		std::map<core::StockDecision::Outcome, std::int32_t> stacks;
		std::int32_t                                         total = 0;
		for (std::size_t c = 0; c < stock.size() && c < why.size(); ++c) {
			const auto where = debugLog ? game::Describe(game::LookupRef(stock[c].ref)) : std::string{};
			const auto own = stock[c].own.size();
			for (std::size_t i = 0; i < why[c].size() && i < own + stock[c].rest.size(); ++i) {
				const auto& d = why[c][i];
				++stacks[d.outcome];
				++total;
				if (!debugLog) {
					continue;
				}
				const auto& item = i < own ? stock[c].own[i] : stock[c].rest[i - own];
				const auto  what = std::format("{} [{}] x{} in {}{}", item.name.empty() ? "<nameless>" : item.name, item.form.ToString(), item.count, where,
					i < own ? " (base record)" : "");
				if (d.outcome == core::StockDecision::Outcome::Move && d.destination) {
					const auto& dest = *d.destination;
					logger::debug("Home stock: {} -> {} ({})", what, game::Describe(game::LookupRef(dest.container)),
						dest.reason == core::Destination::Reason::Category ? std::format("category {}", dest.category) : std::string(core::DestinationReasonName(dest.reason)));
				} else if (d.outcome != core::StockDecision::Outcome::Player) {  // the player's: Sort all's own log says what it does
					logger::debug("Home stock: {} stays: {}", what, core::StockDecision::OutcomeName(d.outcome));
				}
			}
		}
		std::string summary;
		for (const auto& [outcome, n] : stacks) {
			summary += std::format("{}{} {}", summary.empty() ? "" : ", ", n, core::StockDecision::OutcomeName(outcome));
		}
		logger::info("Home stock ({}) in {}: {} in {} ({})", a_scope == core::StockScope::Setup ? "setup" : "Sort all", a_home.name, Plural(total, "stack"),
			Plural(static_cast<std::int32_t>(stock.size()), "container"), summary);
		return moves;
	}

	Result Run(home::Home& a_home, core::StockScope a_scope, const std::optional<core::FormRef>& a_only)
	{
		Result result;
		auto*  player = game::Player();
		auto*  cell = player ? player->GetParentCell() : nullptr;
		if (!a_home.layout || a_home.layoutBroken || !cell || cell->GetFormID() != a_home.cellId) {
			return result;
		}
		auto cache = std::make_shared<std::map<core::FormRef, bool>>();
		const core::ContainerAvailability available = [&a_home, cache](const core::FormRef& a_ref) {
			if (const auto it = cache->find(a_ref); it != cache->end()) {
				return it->second;
			}
			auto*      ref = game::LookupRef(a_ref);
			const auto verdict = ref ? home::CheckHomeContainer(ref, a_home) : home::MissingContainer(a_ref, a_home);
			if (!verdict.ok) {
				logger::debug("Home stock: container {} unavailable: {}", a_ref.ToString(), verdict.LogReason());
			}
			cache->emplace(a_ref, verdict.ok);
			return verdict.ok;
		};
		const auto&       categories = home::Store::Get().Categories();
		core::SortPlanner planner(*a_home.layout, categories, available);
		if (a_home.extra) {
			planner.SetPlayerArea(a_home.here);
		}
		game::StackTable stacks;
		const auto       moves = Plan(a_home, planner, stacks, a_scope, a_only);
		if (!a_only && a_scope == core::StockScope::Setup) {
			core::MarkHomeStockSorted(*a_home.layout);  // once per setup: the caller saves it
		}
		result.ran = true;
		if (moves.empty()) {
			return result;
		}
		const game::EndpointResolver resolve = [&](const core::ContainerRef& a_end) -> RE::TESObjectREFR* {
			if (a_end.IsPlayer()) {
				return nullptr;  // the home's sort never gives the player anything
			}
			return available(a_end.Ref()) ? game::LookupRef(a_end.Ref()) : nullptr;
		};
		const auto report = game::ItemMover::Execute(moves, stacks, resolve);
		result.items = report.items;
		logger::info("Home stock in {}: moved {} in {}", a_home.name, Plural(report.items, "item"), Plural(report.stacks, "stack"));
		if (report.items > 0) {
			const auto* binding = a_only ? a_home.layout->FindContainer(*a_only) : nullptr;
			const auto  whose = binding && !binding->label.empty() ? binding->label :
			                    a_only                            ? game::RefName(game::LookupRef(*a_only)) :
			                                                        "the home"s;
			result.message = std::format("Dova Stash: moved {} {} came with into their containers", Plural(report.items, "item"), whose);
			if (const auto skipped = report.skipped + report.errors; skipped > 0) {
				result.message += std::format(" ({} skipped, see DovaStash.log)", skipped);
			}
		}
		return result;
	}
}
