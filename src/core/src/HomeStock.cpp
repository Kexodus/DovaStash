#include "dova/core/HomeStock.h"

#include <algorithm>
#include <unordered_map>

#include "dova/core/KeepRules.h"

namespace dova::core
{
	bool IsCurrency(const ItemInfo& a_item) noexcept
	{
		return a_item.form == kGoldForm;
	}

	std::string_view StockDecision::OutcomeName(Outcome a_outcome) noexcept
	{
		switch (a_outcome) {
		case Outcome::Move:
			return "move";
		case Outcome::InPlace:
			return "in place";
		case Outcome::Player:
			return "the player's";
		case Outcome::Unmovable:
			return "never moved";
		case Outcome::NoDestination:
			return "no destination";
		case Outcome::NotSource:
			return "container not swept";
		default:
			return "?";
		}
	}

	bool IsHomeStockSource(const SortPlanner& a_planner, const Layout& a_layout, const FormRef& a_container)
	{
		if (!a_planner.IsManaged(a_container) || !a_planner.IsAvailable(a_container) || a_layout.FindDisplay(a_container)) {
			return false;
		}
		return a_layout.IsSellChest(a_container) || a_planner.IsSortSource(a_container);
	}

	std::vector<Move> PlanHomeStock(const SortPlanner& a_planner, const Layout& a_layout, std::span<const StockContents> a_stock, StockScope a_scope,
		std::vector<std::vector<StockDecision>>* a_explain)
	{
		using O = StockDecision::Outcome;
		std::vector<Move> moves;
		if (a_explain) {
			a_explain->assign(a_stock.size(), {});
		}
		const auto planner = a_planner.WithoutSellChests();  // this sort never sends anything to be sold
		for (std::size_t c = 0; c < a_stock.size(); ++c) {
			const auto& contents = a_stock[c];
			// The master and area masters are inboxes: Distribute and Sort all sort them, a setup leaves them as they are.
			const bool  source = IsHomeStockSource(a_planner, a_layout, contents.ref) && !(a_scope == StockScope::Setup && a_layout.IsAnyMaster(contents.ref));
			const bool  sell = a_layout.IsSellChest(contents.ref);
			const bool  areaMaster = a_layout.IsAnyMaster(contents.ref) && !a_layout.IsMaster(contents.ref);
			// Whether the sort takes this stack at all: everything at setup and the home's own share; of the rest, in a sell
			// chest, gold and what the chest would not take itself.
			const auto takes = [&](const ItemInfo& a_item, bool a_own) {
				if (a_scope == StockScope::Setup || a_own) {
					return true;
				}
				if (!sell) {
					return false;
				}
				if (IsCurrency(a_item)) {
					return true;
				}
				const auto normal = a_planner.ResolveDestination(a_item);
				return !normal || normal->container != contents.ref;
			};
			std::unordered_map<std::uint64_t, std::size_t> moveByStack;
			const auto decide = [&](const ItemInfo& a_item, bool a_own) {
				StockDecision d;
				if (!source) {
					d.outcome = O::NotSource;
				} else if (!SortPlanner::CanMove(a_item)) {
					d.outcome = O::Unmovable;
				} else if (!takes(a_item, a_own)) {
					d.outcome = O::Player;
				} else if (d.destination = planner.ResolveDestination(a_item); !d.destination) {
					d.outcome = O::NoDestination;
				} else if (d.destination->container == contents.ref || (areaMaster && d.destination->reason == Destination::Reason::Master)) {
					d.outcome = O::InPlace;  // homeless items stay in an area master, never passed on to another master (DESIGN §6.7)
				} else {
					d.outcome = O::Move;
					const ContainerRef from(contents.ref);
					const ContainerRef to(d.destination->container);
					// A stack whose copies are split between `own` and `rest` goes as one move.
					if (const auto it = moveByStack.find(a_item.stackId);
						it != moveByStack.end() && moves[it->second].from == from && moves[it->second].to == to) {
						moves[it->second].count += a_item.count;
					} else {
						moveByStack[a_item.stackId] = moves.size();
						moves.push_back(Move{ a_item.stackId, a_item.form, a_item.count, from, to });
					}
				}
				if (a_explain) {
					(*a_explain)[c].push_back(std::move(d));
				}
			};
			for (const auto& item : contents.own) {
				decide(item, true);
			}
			for (const auto& item : contents.rest) {
				decide(item, false);
			}
		}
		return moves;
	}

	bool HomeStockSorted(const Layout& a_layout) noexcept
	{
		if (!a_layout.extra.is_object()) {
			return false;
		}
		const auto it = a_layout.extra.find(std::string(kSetupSortedKey));
		return it != a_layout.extra.end() && it->is_boolean() && it->get<bool>();
	}

	void MarkHomeStockSorted(Layout& a_layout)
	{
		if (!a_layout.extra.is_object()) {
			a_layout.extra = nlohmann::json::object();
		}
		a_layout.extra[std::string(kSetupSortedKey)] = true;
	}
}
