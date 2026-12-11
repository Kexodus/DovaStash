#include "dova/core/KeepRules.h"

#include <algorithm>
#include <format>
#include <limits>
#include <map>
#include <utility>

namespace dova::core
{
	KeepConfig DefaultKeepConfig()
	{
		KeepConfig cfg;
		cfg.always = { kGoldForm.ToString(), kLockpickForm.ToString(), kTorchForm.ToString() };
		return cfg;
	}

	bool RestockApplies(const KeepConfig& a_global, const KeepConfig* a_layoutKeep)
	{
		const auto any = [](const KeepConfig& a_keep) { return std::ranges::any_of(a_keep.quotas, [](const QuotaRule& a_q) { return a_q.restock && a_q.quota > 0; }); };
		if (a_layoutKeep && any(*a_layoutKeep)) {
			return true;
		}
		return (!a_layoutKeep || a_layoutKeep->Inherits()) && any(a_global);
	}

	namespace
	{
		std::vector<KeepSelector> CompileSelectors(const std::vector<std::string>& a_list, const std::string& a_where, Diagnostics& a_diags)
		{
			std::vector<KeepSelector> out;
			for (const auto& e : a_list) {
				auto sel = KeepSelector::Parse(e);
				if (sel.kind == KeepSelector::Kind::Invalid) {
					const auto err = e.find('|') != std::string::npos ? FormRefError(e) : std::string();  // a form reference was meant
					a_diags.Warn(a_where, "ignoring keep entry \"" + e + "\" (not a token, form reference or category pattern)" + (err.empty() ? err : ": " + err));
					continue;
				}
				out.push_back(std::move(sel));
			}
			return out;
		}

		KeepRules::Layer CompileLayer(const KeepConfig& a_cfg, const std::string& a_where, Diagnostics& a_diags)
		{
			KeepRules::Layer layer;
			layer.always = CompileSelectors(a_cfg.always, a_where, a_diags);
			layer.never = CompileSelectors(a_cfg.never, a_where, a_diags);
			// The restock targets first: a target also says how many Deposit leaves (DESIGN §8.7), so a counted keep of the
			// same thing never claims what Restock brings.
			std::vector<const QuotaRule*> order;
			for (const bool restock : { true, false }) {
				for (const auto& q : a_cfg.quotas) {
					if (q.restock == restock) {
						order.push_back(&q);
					}
				}
			}
			for (const auto* qp : order) {
				const auto&      q = *qp;
				KeepRules::Quota quota;
				quota.category = q.category;
				if (q.keywordsAny) {
					std::vector<std::string> kws;
					for (const auto& k : *q.keywordsAny) {
						kws.push_back(ToLower(k));
					}
					quota.keywordsAny = std::move(kws);
				}
				quota.forms = q.forms;
				quota.quota = std::max(0, q.quota);
				quota.keep = quota.quota;
				quota.restock = q.restock;
				layer.quotas.push_back(std::move(quota));
			}
			// "Keep 50 Arrows" and "Restock 20 Arrows" in one layer: the target claims the arrows (it comes first) and Deposit
			// leaves the larger of the two, so neither rule undoes the other.
			for (auto& target : layer.quotas) {
				for (const auto& other : layer.quotas) {
					if (target.restock && !other.restock && other.category == target.category && other.keywordsAny == target.keywordsAny && other.forms == target.forms) {
						target.keep = std::max(target.keep, other.quota);
					}
				}
			}
			return layer;
		}

		struct ItemView
		{
			const ItemInfo*            item{ nullptr };
			std::optional<std::string> primary;
			std::vector<std::string>   filters;   // the player filters it matches (DESIGN §7.3)
			std::vector<std::string>   keywords;  // lower-cased
			std::vector<std::string>   claims;    // the filters, then the primary category: what ClaimOf ranks a pattern by
		};

		// Below every pattern that names a category: "*" for an item without one, a quota of keywords only.
		constexpr Claim kLeastClaim{ Claim::Tier::Category, -1000, 0, false, 0 };

		// How specifically an entry takes the item (DESIGN §7.4): a form (or a token: hard rules anyway) before a filter
		// before a category, the deeper pattern first. Whether it takes the item at all is decided elsewhere.
		Claim ClaimOfPattern(std::string_view a_pattern, const ItemView& a_view)
		{
			return ClaimOf(a_pattern, a_view.claims).value_or(kLeastClaim);
		}

		bool PatternMatchesItem(std::string_view a_pattern, const ItemView& a_view)
		{
			if (a_view.primary ? CategoryPatternMatches(a_pattern, *a_view.primary) : a_pattern == "*") {
				return true;
			}
			// A filter pattern ("user.journals") takes what the filter matches: a filter is never the primary category.
			return IsUserCategoryId(a_pattern) &&
			       std::ranges::any_of(a_view.filters, [&](const std::string& a_id) { return CategoryPatternMatches(a_pattern, a_id); });
		}

		bool SelectorMatches(const KeepSelector& a_sel, const ItemView& a_view)
		{
			const auto& item = *a_view.item;
			switch (a_sel.kind) {
			case KeepSelector::Kind::Equipped:
				return item.equipped;
			case KeepSelector::Kind::Favorited:
				return item.favorited;
			case KeepSelector::Kind::Quest:
				return item.questItem;
			case KeepSelector::Kind::Form:
				return item.form == a_sel.form;
			case KeepSelector::Kind::Category:
				return PatternMatchesItem(a_sel.pattern, a_view);
			case KeepSelector::Kind::Invalid:
			default:
				return false;
			}
		}

		std::string SelectorLabel(const KeepSelector& a_sel)
		{
			switch (a_sel.kind) {
			case KeepSelector::Kind::Equipped:
				return "equipped";
			case KeepSelector::Kind::Favorited:
				return "favorited";
			case KeepSelector::Kind::Quest:
				return "quest";
			case KeepSelector::Kind::Form:
				return a_sel.form.ToString();
			case KeepSelector::Kind::Category:
				return a_sel.pattern;
			case KeepSelector::Kind::Invalid:
			default:
				return "?";
			}
		}

		std::string QuotaLabel(const KeepRules::Quota& a_q)
		{
			std::string out = a_q.restock ? "restock" : "keep";  // "restock ammo.arrows 50", "keep alchemy.potions 5"
			if (a_q.category) {
				out += " " + *a_q.category;
			}
			if (a_q.keywordsAny) {
				for (const auto& k : *a_q.keywordsAny) {
					out += " " + k;
				}
			}
			if (a_q.forms) {
				for (const auto& f : *a_q.forms) {
					out += " " + f.ToString();
				}
			}
			return out + " " + std::to_string(a_q.quota);
		}

		bool QuotaMatches(const KeepRules::Quota& a_q, const ItemView& a_view)
		{
			if (a_q.category && !PatternMatchesItem(*a_q.category, a_view)) {
				return false;
			}
			if (a_q.keywordsAny && std::ranges::none_of(*a_q.keywordsAny, [&](const std::string& k) { return std::ranges::find(a_view.keywords, k) != a_view.keywords.end(); })) {
				return false;
			}
			if (a_q.forms && std::ranges::find(*a_q.forms, a_view.item->form) == a_q.forms->end()) {
				return false;
			}
			return true;
		}

		ItemView MakeView(const ItemInfo& a_item, const CategorySet& a_categories)
		{
			ItemView view;
			view.item = &a_item;
			view.primary = a_categories.Classify(a_item);
			view.filters = a_categories.MatchFilters(a_item);
			for (const auto& k : a_item.keywords) {
				view.keywords.push_back(ToLower(k));
			}
			view.claims = view.filters;
			if (view.primary) {
				view.claims.push_back(*view.primary);
			}
			return view;
		}

		Claim SelectorClaim(const KeepSelector& a_sel, const ItemView& a_view)
		{
			return a_sel.kind == KeepSelector::Kind::Category ? ClaimOfPattern(a_sel.pattern, a_view) : Claim::ItemClaim();
		}

		Claim QuotaClaim(const KeepRules::Quota& a_q, const ItemView& a_view)
		{
			auto claim = a_q.forms ? Claim::ItemClaim() : a_q.category ? ClaimOfPattern(*a_q.category, a_view) : kLeastClaim;
			claim.narrowing = a_q.keywordsAny ? 1 : 0;  // keywords narrow the same pattern
			return claim;
		}

		// The rule of one layer that decides for the item (DESIGN §7.4, §8.3): the most specific one that takes it; equally
		// specific, Keep (always) before Never before a counted entry, and counted entries in their order (restock targets
		// first, then file order). Counted entries take part only with `a_quotas`.
		struct LayerPick
		{
			enum class Kind : std::uint8_t
			{
				Always,
				Never,
				Quota
			};
			Kind        kind{ Kind::Always };
			std::size_t index{ 0 };
			Claim       claim;
		};

		std::optional<LayerPick> Decide(const KeepRules::Layer& a_layer, const ItemView& a_view, bool a_quotas)
		{
			std::optional<LayerPick> best;
			const auto offer = [&](LayerPick::Kind a_kind, std::size_t a_index, const Claim& a_claim) {
				if (!best || a_claim > best->claim) {  // equal claims: the earlier kind and index, offered first, stay
					best = LayerPick{ a_kind, a_index, a_claim };
				}
			};
			for (std::size_t i = 0; i < a_layer.always.size(); ++i) {
				if (SelectorMatches(a_layer.always[i], a_view)) {
					offer(LayerPick::Kind::Always, i, SelectorClaim(a_layer.always[i], a_view));
				}
			}
			for (std::size_t i = 0; i < a_layer.never.size(); ++i) {
				if (SelectorMatches(a_layer.never[i], a_view)) {
					offer(LayerPick::Kind::Never, i, SelectorClaim(a_layer.never[i], a_view));
				}
			}
			for (std::size_t i = 0; a_quotas && i < a_layer.quotas.size(); ++i) {
				if (QuotaMatches(a_layer.quotas[i], a_view)) {
					offer(LayerPick::Kind::Quota, i, QuotaClaim(a_layer.quotas[i], a_view));
				}
			}
			return best;
		}

		// The most specific counted entry of the layer that takes the item (first of equals), if any.
		std::optional<std::size_t> BestQuota(const KeepRules::Layer& a_layer, const ItemView& a_view)
		{
			std::optional<std::size_t> best;
			Claim                      bestClaim;
			for (std::size_t i = 0; i < a_layer.quotas.size(); ++i) {
				if (QuotaMatches(a_layer.quotas[i], a_view)) {
					const auto claim = QuotaClaim(a_layer.quotas[i], a_view);
					if (!best || claim > bestClaim) {
						best = i;
						bestClaim = claim;
					}
				}
			}
			return best;
		}

		// How Deposit sees an inventory: the views, the stacks kept whole (hard rule or `always`) with the rule
		// behind each, and the stacks each quota rule claims.
		struct Evaluation
		{
			std::vector<ItemView>                                                  views;
			std::vector<bool>                                                      keptAll;
			std::vector<std::string>                                               why;
			std::map<std::pair<std::size_t, std::size_t>, std::vector<std::size_t>> claims;  // (layer, quota) -> stacks
		};

		Evaluation Evaluate(std::span<const KeepRules::Layer> a_layers, std::span<const ItemInfo> a_inventory, const CategorySet& a_categories)
		{
			const auto n = a_inventory.size();
			Evaluation ev;
			ev.views.reserve(n);
			for (const auto& item : a_inventory) {
				ev.views.push_back(MakeView(item, a_categories));
			}
			ev.keptAll.assign(n, false);
			ev.why.assign(n, {});

			for (std::size_t i = 0; i < n; ++i) {
				const auto& item = a_inventory[i];
				if (item.count <= 0) {
					continue;
				}
				if (item.questItem || !item.playable || item.returns) {
					ev.keptAll[i] = true;
					ev.why[i] = item.questItem ? "quest item" : item.playable ? "comes back when stored" : "non-playable";
					continue;
				}
				// Worn and favorited stacks are hard rules too (DESIGN §8.3): a layout keep without them still keeps them.
				if (item.equipped || item.favorited) {
					ev.keptAll[i] = true;
					ev.why[i] = item.equipped ? "worn item" : "favorited item";
					continue;
				}
				// The first layer with a rule that takes the item decides; in it, the most specific rule (Decide).
				for (std::size_t l = 0; l < a_layers.size(); ++l) {
					const auto& layer = a_layers[l];
					const auto  pick = Decide(layer, ev.views[i], true);
					if (!pick) {
						continue;
					}
					if (pick->kind == LayerPick::Kind::Always) {
						ev.keptAll[i] = true;
						ev.why[i] = std::format("always {} ({})", SelectorLabel(layer.always[pick->index]), layer.name);
					} else if (pick->kind == LayerPick::Kind::Quota) {
						ev.claims[{ l, pick->index }].push_back(i);
					}
					break;
				}
			}
			return ev;
		}

		// Copies the player carries of a quota rule, as Deposit counts them against it: stacks kept whole that
		// match its selectors, plus the stacks it claims.
		std::int64_t Carried(const Evaluation& a_ev, std::span<const ItemInfo> a_inventory, const KeepRules::Quota& a_quota,
			const std::vector<std::size_t>* a_claimed)
		{
			std::int64_t have = 0;
			for (std::size_t i = 0; i < a_inventory.size(); ++i) {
				if (a_ev.keptAll[i] && a_inventory[i].count > 0 && QuotaMatches(a_quota, a_ev.views[i])) {
					have += a_inventory[i].count;
				}
			}
			if (a_claimed) {
				for (const auto i : *a_claimed) {
					have += a_inventory[i].count;
				}
			}
			return have;
		}
	}

	KeepRules KeepRules::Compile(const KeepConfig& a_global, const KeepConfig* a_layoutKeep, Diagnostics& a_diags)
	{
		KeepRules rules;
		if (a_layoutKeep) {
			rules._layers.push_back(CompileLayer(*a_layoutKeep, "keep (layout)", a_diags));
			rules._layers.back().name = "layout";
		}
		if (!a_layoutKeep || a_layoutKeep->Inherits()) {
			rules._layers.push_back(CompileLayer(a_global, "keep (global)", a_diags));
			rules._layers.back().name = "global";
		}
		return rules;
	}

	bool KeepRules::AlwaysKeeps(const ItemInfo& a_item, const CategorySet& a_categories, std::string* a_why) const
	{
		auto why = [&](std::string a_text) {
			if (a_why) {
				*a_why = std::move(a_text);
			}
			return true;
		};
		if (a_item.questItem) {
			return why("quest item");
		}
		if (!a_item.playable) {
			return why("non-playable");
		}
		if (a_item.returns) {
			return why("comes back when stored");
		}
		if (a_item.equipped) {
			return why("worn item");
		}
		if (a_item.favorited) {
			return why("favorited item");
		}
		ItemView view;
		view.item = &a_item;
		view.primary = a_categories.Classify(a_item);
		view.filters = a_categories.MatchFilters(a_item);
		view.claims = view.filters;
		if (view.primary) {
			view.claims.push_back(*view.primary);
		}
		for (const auto& layer : _layers) {
			if (const auto pick = Decide(layer, view, false)) {
				return pick->kind == LayerPick::Kind::Always && why(std::format("always {} ({})", SelectorLabel(layer.always[pick->index]), layer.name));
			}
		}
		return false;
	}

	std::vector<std::int32_t> KeepRules::ComputeKeepCounts(std::span<const ItemInfo> a_inventory, const CategorySet& a_categories,
		std::vector<std::string>* a_why) const
	{
		const auto n = a_inventory.size();
		auto       ev = Evaluate(_layers, a_inventory, a_categories);
		std::vector<std::int32_t> keep(n, 0);

		for (std::size_t i = 0; i < n; ++i) {
			if (ev.keptAll[i]) {
				keep[i] = a_inventory[i].count;
			}
		}

		for (auto& [key, stacks] : ev.claims) {
			const auto& quota = _layers[key.first].quotas[key.second];
			std::int64_t remaining = quota.keep - Carried(ev, a_inventory, quota, nullptr);
			std::ranges::stable_sort(stacks, [&](std::size_t a_lhs, std::size_t a_rhs) {
				const auto& l = a_inventory[a_lhs];
				const auto& r = a_inventory[a_rhs];
				if (l.value != r.value) {
					return l.value > r.value;
				}
				if (l.count != r.count) {
					return l.count > r.count;
				}
				if (l.form != r.form) {
					return l.form < r.form;
				}
				return l.stackId < r.stackId;
			});
			for (const auto i : stacks) {
				if (remaining <= 0) {
					break;
				}
				const auto k = static_cast<std::int32_t>(std::min<std::int64_t>(remaining, a_inventory[i].count));
				keep[i] = k;
				remaining -= k;
				ev.why[i] = std::format("{} ({})", QuotaLabel(quota), _layers[key.first].name);
			}
		}
		if (a_why) {
			*a_why = std::move(ev.why);
		}
		return keep;
	}

	bool KeepRules::Restocks() const noexcept
	{
		return std::ranges::any_of(_layers, [](const Layer& a_layer) {
			return std::ranges::any_of(a_layer.quotas, [](const Quota& a_q) { return a_q.restock && a_q.quota > 0; });
		});
	}

	std::vector<KeepRules::RestockGoal> KeepRules::RestockGoals(std::span<const ItemInfo> a_inventory, const CategorySet& a_categories) const
	{
		std::vector<RestockGoal> goals;
		if (!Restocks()) {
			return goals;
		}
		const auto ev = Evaluate(_layers, a_inventory, a_categories);
		for (std::size_t l = 0; l < _layers.size(); ++l) {
			for (std::size_t q = 0; q < _layers[l].quotas.size(); ++q) {
				const auto& quota = _layers[l].quotas[q];
				if (!quota.restock) {
					continue;
				}
				const auto it = ev.claims.find({ l, q });
				const auto have = Carried(ev, a_inventory, quota, it != ev.claims.end() ? &it->second : nullptr);
				goals.push_back(RestockGoal{
					.rule = { l, q },
					.quota = quota.quota,
					.have = static_cast<std::int32_t>(std::min<std::int64_t>(have, std::numeric_limits<std::int32_t>::max())),
					.label = std::format("{} ({})", QuotaLabel(quota), _layers[l].name) });
			}
		}
		return goals;
	}

	std::optional<KeepRules::RuleId> KeepRules::RestockRuleFor(const ItemInfo& a_item, const CategorySet& a_categories) const
	{
		if (a_item.count <= 0 || a_item.questItem || !a_item.playable || a_item.returns) {
			return std::nullopt;
		}
		const auto view = MakeView(a_item, a_categories);
		for (std::size_t l = 0; l < _layers.size(); ++l) {
			const auto& layer = _layers[l];
			const auto  pick = Decide(layer, view, true);
			if (!pick) {
				continue;
			}
			if (pick->kind == LayerPick::Kind::Never) {
				return std::nullopt;
			}
			// Keep doesn't block: the most specific counted entry of the layer still owns it (none: the next layer).
			const auto q = pick->kind == LayerPick::Kind::Quota ? std::optional<std::size_t>(pick->index) : BestQuota(layer, view);
			if (!q) {
				continue;
			}
			return layer.quotas[*q].restock ? std::optional<RuleId>(RuleId{ l, *q }) : std::nullopt;
		}
		return std::nullopt;
	}
}
