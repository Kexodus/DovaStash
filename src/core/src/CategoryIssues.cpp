#include "dova/core/CategoryIssues.h"

#include <algorithm>
#include <cstdint>
#include <format>
#include <map>
#include <set>
#include <utility>

#include "JsonUtil.h"
#include "dova/core/KeepRules.h"

namespace dova::core
{
	namespace
	{
		std::string StripWildcard(std::string_view a_pattern)
		{
			if (a_pattern.ends_with(".*")) {
				return std::string(a_pattern.substr(0, a_pattern.size() - 2));
			}
			return std::string(a_pattern);
		}

		std::string FilterWords(std::string_view a_pattern)
		{
			auto id = StripWildcard(a_pattern);
			if (id.size() <= kUserCategoryRoot.size() + 1) {
				return id;
			}
			auto words = id.substr(kUserCategoryRoot.size() + 1);
			for (char& c : words) {
				if (c == '-' || c == '_') {
					c = ' ';
				}
			}
			if (!words.empty() && words[0] >= 'a' && words[0] <= 'z') {
				words[0] = static_cast<char>(words[0] - 'a' + 'A');
			}
			return words;
		}

		std::vector<std::string> NormalizedPlugins(std::span<const std::string> a_plugins)
		{
			std::vector<std::string> out;
			for (const auto& p : a_plugins) {
				if (std::ranges::none_of(out, [&](const std::string& e) { return IEquals(e, p); })) {
					out.push_back(p);
				}
			}
			std::ranges::sort(out, [](const std::string& a, const std::string& b) { return ICompare(a, b) < 0; });
			return out;
		}

		std::string JoinStrings(std::span<const std::string> a_items, std::string_view a_sep)
		{
			std::string out;
			for (std::size_t i = 0; i < a_items.size(); ++i) {
				if (i > 0) {
					out += a_sep;
				}
				out += a_items[i];
			}
			return out;
		}

		std::string ModDisplayName(std::span<const std::string> a_plugins)
		{
			std::vector<std::string> names;
			for (const auto& p : a_plugins) {
				auto friendly = CategoryModName(p);
				if (std::ranges::none_of(names, [&](const std::string& e) { return IEquals(e, friendly); })) {
					names.push_back(std::move(friendly));
				}
			}
			return JoinStrings(names, " or ");
		}

		std::string ModGroupKey(std::span<const std::string> a_plugins)
		{
			std::vector<std::string> lower;
			lower.reserve(a_plugins.size());
			for (const auto& p : a_plugins) {
				lower.push_back(ToLower(p));
			}
			std::ranges::sort(lower);
			return "mod:" + JoinStrings(lower, "|");
		}

		bool ContainsPlugin(std::span<const std::string> a_plugins, std::string_view a_plugin)
		{
			return std::ranges::any_of(a_plugins, [&](const std::string& p) { return IEquals(p, a_plugin); });
		}

		// True if `a_narrow` is a strict subset of `a_broad` (e.g. ["OCF.esp"] vs ["KIT.esp", "OCF.esp"]):
		// installing any plugin in `a_narrow` automatically satisfies `a_broad` too.
		bool NarrowerRequirement(std::span<const std::string> a_narrow, std::span<const std::string> a_broad)
		{
			if (a_narrow.empty() || a_narrow.size() >= a_broad.size()) {
				return false;
			}
			return std::ranges::all_of(a_narrow, [&](const std::string& p) { return ContainsPlugin(a_broad, p); });
		}

		// True when at least one non-ignored container in `a_layout` binds a loaded ancestor or wildcard
		// that catches items belonging to `a_pattern` (e.g. "armor.jewelry" or "armor.*" for "armor.jewelry.rings",
		// or "weapons.*" / "*" for "weapons.katanas").
		bool HasContainerFallback(std::string_view a_pattern, const Layout& a_layout, const CategorySet& a_categories)
		{
			const auto base = StripWildcard(a_pattern);
			std::vector<std::string> ancestors;
			for (auto pos = base.rfind('.'); pos != std::string::npos; pos = base.rfind('.', pos - 1)) {
				ancestors.push_back(base.substr(0, pos));
				if (pos == 0) {
					break;
				}
			}
			for (const auto& c : a_layout.containers) {
				if (c.ignored) {
					continue;
				}
				for (const auto& bound : c.categories) {
					if (!a_categories.AnyMatches(bound)) {
						continue;
					}
					if (bound == "*") {
						return true;
					}
					if (bound.ends_with(".*")) {
						const auto prefix = bound.substr(0, bound.size() - 2);
						if (std::ranges::any_of(ancestors, [&](const std::string& anc) { return IEquals(prefix, anc); })) {
							return true;
						}
					} else {
						// Exact parent binding only catches items if that parent itself has a match predicate
						// (e.g. "armor.jewelry" does, whereas "weapons" is a pure grouping node with no match).
						if (std::ranges::any_of(ancestors, [&](const std::string& anc) { return IEquals(bound, anc); })) {
							if (const auto* def = a_categories.Find(bound); def && !def->match.Empty()) {
								return true;
							}
						}
					}
				}
			}
			return false;
		}

		std::string JoinImpacts(std::span<const std::string> a_parts)
		{
			if (a_parts.empty()) {
				return {};
			}
			if (a_parts.size() == 1) {
				return a_parts.front();
			}
			if (a_parts.size() == 2) {
				return a_parts[0] + ", and " + a_parts[1];
			}
			std::string out;
			for (std::size_t i = 0; i < a_parts.size(); ++i) {
				if (i > 0) {
					out += (i + 1 == a_parts.size()) ? ", and " : ", ";
				}
				out += a_parts[i];
			}
			return out;
		}

		std::string BuildImpactText(const CategoryIssue& a_issue)
		{
			std::vector<std::string> parts;
			if (a_issue.containersWithoutFallback > 0) {
				parts.push_back("not all items will be sorted");
			} else if (a_issue.containers > 0) {
				parts.push_back("some items will fall back to broader containers");
			}
			if (a_issue.displays > 0) {
				parts.push_back("some displays will not auto-fill");
			}
			if (a_issue.keepRules > 0) {
				parts.push_back("some Keep/Restock rules will not apply (items may be deposited instead of kept)");
			}
			auto text = JoinImpacts(parts);
			if (!text.empty()) {
				text += "!";
			}
			return text;
		}

		std::string BuildIssueMessage(const CategoryIssue& a_issue, bool a_fromTemplate)
		{
			const std::string subject = a_fromTemplate ? "The active Dova Stash template" : "The active Dova Stash setup";
			const auto        impact = BuildImpactText(a_issue);
			std::string       lead;
			switch (a_issue.kind) {
			case CategoryIssue::Kind::MissingMod:
				lead = std::format("{} uses {}, which is currently not installed", subject, a_issue.modName);
				break;
			case CategoryIssue::Kind::MissingFilter:
				if (a_issue.patterns.size() == 1) {
					lead = std::format("{} uses a missing custom filter ({})", subject, FilterWords(a_issue.patterns.front()));
				} else {
					lead = std::format("{} uses {} missing custom filters", subject, a_issue.patterns.size());
				}
				break;
			case CategoryIssue::Kind::Unknown:
				if (a_issue.patterns.size() == 1) {
					lead = std::format("{} uses an unknown category ({})", subject, a_issue.patterns.front());
				} else {
					lead = std::format("{} uses {} unknown categories", subject, a_issue.patterns.size());
				}
				break;
			}
			return impact.empty() ? lead + "." : std::format("{} - {}", lead, impact);
		}

		std::string BuildShortNote(const CategoryIssue& a_issue)
		{
			switch (a_issue.kind) {
			case CategoryIssue::Kind::MissingMod:
				return std::format("Uses {} (not installed)", a_issue.modName);
			case CategoryIssue::Kind::MissingFilter:
				return a_issue.patterns.size() == 1 ? std::format("Uses missing custom filter ({})", FilterWords(a_issue.patterns.front())) :
				                                      std::format("Uses {} missing custom filters", a_issue.patterns.size());
			case CategoryIssue::Kind::Unknown:
				return a_issue.patterns.size() == 1 ? std::format("Uses unknown category ({})", a_issue.patterns.front()) :
				                                      std::format("Uses {} unknown categories", a_issue.patterns.size());
			}
			return {};
		}

		std::string BuildPatternReason(const UnresolvedPattern& a_info)
		{
			switch (a_info.kind) {
			case CategoryIssue::Kind::MissingMod: {
				const auto pluginList = JoinStrings(a_info.plugins, " or ");
				if (!IEquals(a_info.modName, pluginList)) {
					return std::format("Needs {} ({}) — matches nothing until installed", a_info.modName, pluginList);
				}
				return std::format("Needs {} — matches nothing until installed", a_info.modName);
			}
			case CategoryIssue::Kind::MissingFilter:
				return "This custom filter is missing — matches nothing until recreated or restored";
			case CategoryIssue::Kind::Unknown:
				return "Unknown category — matches nothing in this load order";
			}
			return {};
		}

		std::uint64_t Fnv1a64(std::string_view a_text) noexcept
		{
			std::uint64_t hash = 14695981039346656037ull;
			for (const unsigned char c : a_text) {
				hash ^= c;
				hash *= 1099511628211ull;
			}
			return hash;
		}
	}

	std::string CategoryModName(std::string_view a_plugin)
	{
		if (IEquals(a_plugin, "OCF.esp")) {
			return "Object Categorization Framework";
		}
		if (IEquals(a_plugin, "KIT.esp")) {
			return "Kome's Inventory Tweaks";
		}
		return std::string(a_plugin);
	}

	LayoutCategoryAnalysis AnalyzeLayoutCategories(const Layout& a_layout, const CategorySet& a_categories,
		std::span<const DroppedCategory> a_dropped, bool a_fromTemplate)
	{
		LayoutCategoryAnalysis out;

		// Filters carried by a template's own "categories" block are installed on apply, so they are known.
		std::vector<std::string> carried;
		if (a_layout.categories.is_array()) {
			for (const auto& entry : a_layout.categories) {
				if (const auto it = entry.find("id"); entry.is_object() && it != entry.end() && it->is_string()) {
					carried.push_back(ToLower(it->get<std::string>()));
				}
			}
		}
		const auto isKnown = [&](std::string_view a_pattern) {
			return a_categories.AnyMatches(a_pattern) ||
			       std::ranges::any_of(carried, [&](const std::string& a_id) { return CategoryPatternMatches(a_pattern, a_id); });
		};

		struct PatternClassification
		{
			CategoryIssue::Kind      kind{ CategoryIssue::Kind::Unknown };
			std::string              groupKey;
			std::vector<std::string> plugins;
			std::string              name;
		};

		const auto classify = [&](std::string_view a_pattern) -> PatternClassification {
			PatternClassification res;
			const auto            base = StripWildcard(a_pattern);

			// Exact or wildcard match against categories dropped for missing required plugins.
			const DroppedCategory* exactDrop = nullptr;
			const DroppedCategory* anyDrop = nullptr;
			for (const auto& d : a_dropped) {
				if (IEquals(d.id, base)) {
					exactDrop = &d;
					break;
				}
				if (!anyDrop && CategoryPatternMatches(a_pattern, d.id)) {
					anyDrop = &d;
				}
			}
			if (const auto* match = exactDrop ? exactDrop : anyDrop) {
				res.kind = CategoryIssue::Kind::MissingMod;
				res.plugins = NormalizedPlugins(match->requiresPlugins);
				res.groupKey = ModGroupKey(res.plugins);
				if (exactDrop) {
					res.name = exactDrop->name;
				}
				return res;
			}

			if (IsUserCategoryId(base)) {
				res.kind = CategoryIssue::Kind::MissingFilter;
				res.groupKey = "filter";
				return res;
			}

			res.kind = CategoryIssue::Kind::Unknown;
			res.groupKey = "unknown";
			return res;
		};

		struct GroupAccum
		{
			CategoryIssue::Kind      kind{ CategoryIssue::Kind::Unknown };
			std::string              key;
			std::vector<std::string> plugins;
			std::set<std::string>    patterns;
			std::set<std::size_t>    containerIndices;
			std::set<std::size_t>    containerNoFallbackIndices;
			std::set<std::size_t>    displayIndices;
			std::size_t              keepRules{ 0 };
		};

		std::map<std::string, GroupAccum>        groups;
		std::map<std::string, UnresolvedPattern> patternMap;

		const auto recordPattern = [&](std::string_view a_pattern, const PatternClassification& a_cls) -> GroupAccum& {
			const auto lower = ToLower(a_pattern);
			auto&      g = groups[a_cls.groupKey];
			if (g.key.empty()) {
				g.kind = a_cls.kind;
				g.key = a_cls.groupKey;
				g.plugins = a_cls.plugins;
			}
			g.patterns.insert(lower);

			if (!patternMap.contains(lower)) {
				UnresolvedPattern info;
				info.kind = a_cls.kind;
				info.pattern = lower;
				info.name = a_cls.name;
				info.plugins = a_cls.plugins;
				info.modName = a_cls.kind == CategoryIssue::Kind::MissingMod ? ModDisplayName(a_cls.plugins) : std::string{};
				info.reason = BuildPatternReason(info);
				patternMap.emplace(lower, std::move(info));
			}
			return g;
		};

		for (std::size_t i = 0; i < a_layout.containers.size(); ++i) {
			const auto& c = a_layout.containers[i];
			if (c.ignored) {
				continue;
			}
			for (const auto& p : c.categories) {
				if (isKnown(p)) {
					continue;
				}
				const auto cls = classify(p);
				auto&      g = recordPattern(p, cls);
				g.containerIndices.insert(i);
				if (!HasContainerFallback(p, a_layout, a_categories)) {
					g.containerNoFallbackIndices.insert(i);
				}
			}
		}

		for (std::size_t i = 0; i < a_layout.displays.size(); ++i) {
			const auto& d = a_layout.displays[i];
			if (d.ignored) {
				continue;
			}
			for (const auto& p : d.categories) {
				if (isKnown(p)) {
					continue;
				}
				const auto cls = classify(p);
				auto&      g = recordPattern(p, cls);
				g.displayIndices.insert(i);
			}
		}

		if (a_layout.keep) {
			auto scanKeepList = [&](const std::vector<std::string>& a_list) {
				for (const auto& entry : a_list) {
					const auto sel = KeepSelector::Parse(entry);
					if (sel.kind != KeepSelector::Kind::Category || isKnown(sel.pattern)) {
						continue;
					}
					const auto cls = classify(sel.pattern);
					auto&      g = recordPattern(sel.pattern, cls);
					++g.keepRules;
				}
			};
			scanKeepList(a_layout.keep->always);
			scanKeepList(a_layout.keep->never);
			for (const auto& q : a_layout.keep->quotas) {
				if (!q.category || isKnown(*q.category)) {
					continue;
				}
				const auto cls = classify(*q.category);
				auto&      g = recordPattern(*q.category, cls);
				++g.keepRules;
			}
		}

		if (groups.empty()) {
			return out;
		}

		// Merge broader MissingMod groups into narrower ones when both appear in the same layout
		// (e.g. "OCF.esp or KIT.esp" folds into "OCF.esp" so the player gets one clear OCF warning).
		std::vector<std::string> mergeKeys;
		for (const auto& [key, g] : groups) {
			if (g.kind == CategoryIssue::Kind::MissingMod) {
				mergeKeys.push_back(key);
			}
		}
		for (const auto& broadKey : mergeKeys) {
			const auto broadIt = groups.find(broadKey);
			if (broadIt == groups.end()) {
				continue;
			}
			std::string targetKey;
			for (const auto& [candKey, cand] : groups) {
				if (candKey != broadKey && cand.kind == CategoryIssue::Kind::MissingMod && NarrowerRequirement(cand.plugins, broadIt->second.plugins)) {
					if (targetKey.empty() || cand.plugins.size() < groups[targetKey].plugins.size() ||
						(cand.plugins.size() == groups[targetKey].plugins.size() && candKey < targetKey)) {
						targetKey = candKey;
					}
				}
			}
			if (!targetKey.empty()) {
				auto& dst = groups[targetKey];
				auto& src = broadIt->second;
				dst.patterns.insert(src.patterns.begin(), src.patterns.end());
				dst.containerIndices.insert(src.containerIndices.begin(), src.containerIndices.end());
				dst.containerNoFallbackIndices.insert(src.containerNoFallbackIndices.begin(), src.containerNoFallbackIndices.end());
				dst.displayIndices.insert(src.displayIndices.begin(), src.displayIndices.end());
				dst.keepRules += src.keepRules;
				groups.erase(broadIt);
			}
		}

		// Emit issues in deterministic priority order: MissingMod (sorted by key), MissingFilter, Unknown.
		auto rankOf = [](CategoryIssue::Kind a_kind) -> int {
			switch (a_kind) {
			case CategoryIssue::Kind::MissingMod:
				return 0;
			case CategoryIssue::Kind::MissingFilter:
				return 1;
			case CategoryIssue::Kind::Unknown:
				return 2;
			}
			return 3;
		};

		std::vector<GroupAccum> ordered;
		ordered.reserve(groups.size());
		for (auto& [_, g] : groups) {
			ordered.push_back(std::move(g));
		}
		std::ranges::sort(ordered, [&](const GroupAccum& a, const GroupAccum& b) {
			if (rankOf(a.kind) != rankOf(b.kind)) {
				return rankOf(a.kind) < rankOf(b.kind);
			}
			return a.key < b.key;
		});

		std::string sigSeed;
		sigSeed += a_fromTemplate ? "T|" : "S|";
		for (const auto& g : ordered) {
			CategoryIssue issue;
			issue.kind = g.kind;
			issue.key = g.key;
			issue.plugins = g.plugins;
			issue.modName = g.kind == CategoryIssue::Kind::MissingMod ? ModDisplayName(g.plugins) : std::string{};
			issue.patterns.assign(g.patterns.begin(), g.patterns.end());
			issue.containers = g.containerIndices.size();
			issue.containersWithoutFallback = g.containerNoFallbackIndices.size();
			issue.displays = g.displayIndices.size();
			issue.keepRules = g.keepRules;
			issue.message = BuildIssueMessage(issue, a_fromTemplate);
			issue.shortNote = BuildShortNote(issue);

			sigSeed += std::format("{}:{}:{}:{}:{}:", issue.key, issue.containers > 0 ? 1 : 0, issue.containersWithoutFallback > 0 ? 1 : 0,
				issue.displays > 0 ? 1 : 0, issue.keepRules > 0 ? 1 : 0);
			for (const auto& p : issue.patterns) {
				sigSeed += p;
				sigSeed += ',';
			}
			sigSeed += ';';

			out.issues.push_back(std::move(issue));
		}

		out.patterns.reserve(patternMap.size());
		for (auto& [_, p] : patternMap) {
			out.patterns.push_back(std::move(p));
		}

		out.signature = std::format("{:016x}", Fnv1a64(sigSeed));
		if (!out.issues.empty()) {
			out.headline = out.issues.front().message;
		}
		return out;
	}
}
