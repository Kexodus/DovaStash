#include "dova/core/FilterUsage.h"

#include <algorithm>
#include <format>
#include <iterator>
#include <set>

#include "dova/core/Filter.h"

namespace dova::core
{
	namespace
	{
		constexpr std::string_view kWildSuffix = ".*";

		void AddOnce(std::vector<FilterUse>& a_out, FilterUse a_use)
		{
			if (std::ranges::find(a_out, a_use) == a_out.end()) {
				a_out.push_back(std::move(a_use));
			}
		}

		// The name a container or display goes by in the layout: the player's rename, else the entry's label.
		std::string LabelOf(const Layout& a_layout, const FormRef& a_ref, const std::string& a_label)
		{
			if (const auto it = a_layout.names.find(a_ref); it != a_layout.names.end() && !it->second.empty()) {
				return it->second;
			}
			return a_label;
		}

		// Each quoted "user.<slug>" (or "user.<slug>.*") in `a_text`, lower case, each once.
		std::vector<std::string> QuotedFilterIds(std::string_view a_text)
		{
			std::vector<std::string> ids;
			for (std::size_t at = a_text.find('"'); at != std::string_view::npos; at = a_text.find('"', at + 1)) {
				const auto end = a_text.find('"', at + 1);
				if (end == std::string_view::npos) {
					break;
				}
				if (const auto id = FilterNamedBy(a_text.substr(at + 1, end - at - 1)); !id.empty() && IsValidCategoryId(id) &&
																						  std::ranges::find(ids, id) == ids.end()) {
					ids.push_back(id);
				}
				at = end;
			}
			return ids;
		}

		// A categories entry without what doesn't change which items it takes.
		nlohmann::ordered_json MeaningOf(const CategoryDef& a_def)
		{
			auto j = CategoryToJson(a_def);
			for (const auto* key : { "id", "name", "parent", "icon", "source" }) {
				j.erase(key);
			}
			return j;
		}

		std::string Trimmed(std::string_view a_text)
		{
			const auto first = a_text.find_first_not_of(" \t\r\n");
			if (first == std::string_view::npos) {
				return {};
			}
			const auto last = a_text.find_last_not_of(" \t\r\n");
			return std::string(a_text.substr(first, last - first + 1));
		}

		std::string Relinked(const std::string& a_pattern, const std::map<std::string, std::string>& a_relinked)
		{
			const auto id = FilterNamedBy(a_pattern);
			if (id.empty()) {
				return a_pattern;
			}
			const auto it = a_relinked.find(id);
			if (it == a_relinked.end()) {
				return a_pattern;
			}
			return a_pattern.ends_with(kWildSuffix) ? it->second + std::string(kWildSuffix) : it->second;
		}
	}

	std::string_view ToString(FilterUseKind a_kind) noexcept
	{
		switch (a_kind) {
		case FilterUseKind::Container:
			return "container";
		case FilterUseKind::SellChest:
			return "sell";
		case FilterUseKind::Display:
			return "display";
		case FilterUseKind::Keep:
			return "keep";
		case FilterUseKind::GlobalKeep:
			return "everyHome";
		case FilterUseKind::File:
			return "file";
		}
		return "container";
	}

	std::string FilterNamedBy(std::string_view a_pattern)
	{
		auto id = ToLower(a_pattern);
		if (id.ends_with(kWildSuffix)) {
			id.resize(id.size() - kWildSuffix.size());
		}
		const std::string_view root = kUserCategoryRoot;
		if (id.size() <= root.size() + 1 || !id.starts_with(root) || id[root.size()] != '.' || id.find('*') != std::string::npos) {
			return {};
		}
		return id;
	}

	std::vector<FilterUse> FilterUsesOf(const Layout& a_layout, const FormRef& a_home)
	{
		std::vector<FilterUse> out;
		for (const auto& c : a_layout.containers) {
			const auto kind = c.sell && !c.ignored && !a_layout.IsAnyMaster(c.ref) ? FilterUseKind::SellChest : FilterUseKind::Container;
			for (const auto& p : c.categories) {
				if (auto id = FilterNamedBy(p); !id.empty()) {
					AddOnce(out, { std::move(id), kind, a_home, c.ref, LabelOf(a_layout, c.ref, c.label) });
				}
			}
		}
		for (const auto& d : a_layout.displays) {
			for (const auto& p : d.categories) {
				if (auto id = FilterNamedBy(p); !id.empty()) {
					AddOnce(out, { std::move(id), FilterUseKind::Display, a_home, d.ref, LabelOf(a_layout, d.ref, d.label) });
				}
			}
		}
		if (a_layout.keep) {
			for (auto& u : FilterUsesOf(*a_layout.keep, a_home)) {
				AddOnce(out, std::move(u));
			}
		}
		// Entries kept verbatim because they don't parse: whoever fixes them by hand finds their filters still there.
		for (const auto* raw : { &a_layout.unparsedContainers, &a_layout.unparsedDisplays }) {
			if (!raw->empty()) {
				for (auto& id : QuotedFilterIds(raw->dump())) {
					AddOnce(out, { std::move(id), FilterUseKind::File, a_home, std::nullopt, {} });
				}
			}
		}
		return out;
	}

	std::vector<FilterUse> FilterUsesOf(const KeepConfig& a_keep, const std::optional<FormRef>& a_home)
	{
		std::vector<FilterUse> out;
		const auto             kind = a_home ? FilterUseKind::Keep : FilterUseKind::GlobalKeep;
		const auto             add = [&](std::string_view a_pattern) {
            if (auto id = FilterNamedBy(a_pattern); !id.empty()) {
                AddOnce(out, { std::move(id), kind, a_home, std::nullopt, {} });
            }
		};
		for (const auto* list : { &a_keep.always, &a_keep.never }) {
			for (const auto& e : *list) {
				if (const auto sel = KeepSelector::Parse(e); sel.kind == KeepSelector::Kind::Category) {
					add(sel.pattern);
				}
			}
		}
		for (const auto& q : a_keep.quotas) {
			if (q.category) {
				add(*q.category);
			}
		}
		if (!a_keep.unparsed.empty()) {
			for (const auto& id : QuotedFilterIds(a_keep.unparsed.dump())) {
				add(id);
			}
		}
		return out;
	}

	std::vector<FilterUse> FilterUsesInText(std::string_view a_text, const FormRef& a_home)
	{
		std::vector<FilterUse> out;
		for (auto& id : QuotedFilterIds(a_text)) {
			out.push_back({ std::move(id), FilterUseKind::File, a_home, std::nullopt, {} });
		}
		return out;
	}

	std::vector<FilterUse> UsesOf(std::span<const FilterUse> a_uses, std::string_view a_id)
	{
		const auto             id = ToLower(a_id);
		std::vector<FilterUse> out;
		std::ranges::copy_if(a_uses, std::back_inserter(out), [&](const FilterUse& u) { return u.filter == id; });
		return out;
	}

	bool CanDeleteFilter(std::span<const FilterUse> a_uses, std::string_view a_id)
	{
		const auto id = ToLower(a_id);
		return std::ranges::none_of(a_uses, [&](const FilterUse& u) { return u.filter == id; });
	}

	bool RemoveFilterUse(Layout& a_layout, const FormRef& a_ref, std::string_view a_id)
	{
		const auto id = ToLower(a_id);
		if (FilterNamedBy(id) != id) {
			return false;
		}
		const auto names = [&](const std::string& p) { return FilterNamedBy(p) == id; };
		std::size_t removed = 0;
		if (auto* c = a_layout.FindContainer(a_ref)) {
			removed += std::erase_if(c->categories, names);
		}
		if (auto* d = a_layout.FindDisplay(a_ref)) {
			removed += std::erase_if(d->categories, names);
		}
		return removed > 0;
	}

	std::vector<std::string> MissingFilters(std::span<const FilterUse> a_uses, const CategorySet& a_categories)
	{
		std::set<std::string> missing;
		for (const auto& u : a_uses) {
			const auto* c = a_categories.Find(u.filter);
			if (!c || !c->user) {
				missing.insert(u.filter);
			}
		}
		return { missing.begin(), missing.end() };
	}

	bool SameFilterMeaning(const CategoryDef& a_lhs, const CategoryDef& a_rhs)
	{
		return MeaningOf(a_lhs) == MeaningOf(a_rhs);
	}

	FilterImport ImportFilters(std::span<const CategoryDef> a_player, std::span<const CategoryDef> a_carried)
	{
		FilterImport result;
		const auto   find = [&](std::string_view a_id) -> const CategoryDef* {
            for (const auto& d : a_player) {
                if (IEquals(d.id, a_id)) {
                    return &d;
                }
            }
            for (const auto& d : result.added) {
                if (IEquals(d.id, a_id)) {
                    return &d;
                }
            }
            return nullptr;
		};
		const auto nameTaken = [&](std::string_view a_name) {
			const auto folded = ToLower(Trimmed(a_name));
			const auto same = [&](const CategoryDef& d) { return ToLower(Trimmed(d.name)) == folded; };
			return std::ranges::any_of(a_player, same) || std::ranges::any_of(result.added, same);
		};
		for (const auto& carried : a_carried) {
			if (!IsUserCategoryId(carried.id)) {
				continue;
			}
			const auto carriedId = ToLower(carried.id);
			if (const auto* same = find(carriedId); same && SameFilterMeaning(*same, carried)) {
				continue;  // the player's own: kept as the player has it
			}
			const auto meaning = [&](const CategoryDef& d) { return SameFilterMeaning(d, carried); };
			const CategoryDef* saved = nullptr;
			if (const auto it = std::ranges::find_if(a_player, meaning); it != a_player.end()) {
				saved = &*it;
			} else if (const auto added = std::ranges::find_if(result.added, meaning); added != result.added.end()) {
				saved = &*added;
			}
			if (saved) {
				result.relinked.emplace(carriedId, ToLower(saved->id));  // saved before under another id
				continue;
			}
			auto copy = carried;
			copy.id = carriedId;
			if (find(copy.id)) {
				copy.id = NewFilterId(copy.name.empty() ? std::string_view(copy.id).substr(kUserCategoryRoot.size() + 1) : std::string_view(copy.name),
					[&](std::string_view a_id) { return find(a_id) != nullptr; });
				result.relinked.emplace(carriedId, copy.id);
			}
			if (!copy.name.empty()) {
				const auto base = Trimmed(copy.name);
				copy.name = base;
				for (int n = 2; nameTaken(copy.name); ++n) {
					copy.name = std::format("{} ({})", base, n);
				}
			}
			result.added.push_back(std::move(copy));
		}
		return result;
	}

	void RelinkFilters(Layout& a_layout, const std::map<std::string, std::string>& a_relinked)
	{
		if (a_relinked.empty()) {
			return;
		}
		const auto relink = [&](std::vector<std::string>& a_patterns) {
			for (auto& p : a_patterns) {
				p = Relinked(p, a_relinked);
			}
		};
		for (auto& c : a_layout.containers) {
			relink(c.categories);
		}
		for (auto& d : a_layout.displays) {
			relink(d.categories);
		}
		if (a_layout.keep) {
			// A keep entry is a pattern only when it parses as one (a token or a form reference stays as written).
			for (auto* list : { &a_layout.keep->always, &a_layout.keep->never }) {
				for (auto& e : *list) {
					if (KeepSelector::Parse(e).kind == KeepSelector::Kind::Category) {
						e = Relinked(e, a_relinked);
					}
				}
			}
			for (auto& q : a_layout.keep->quotas) {
				if (q.category) {
					*q.category = Relinked(*q.category, a_relinked);
				}
			}
		}
		if (a_layout.categories.is_array()) {
			for (auto& entry : a_layout.categories) {
				if (entry.is_object() && entry.contains("id") && entry["id"].is_string()) {
					entry["id"] = Relinked(entry["id"].get<std::string>(), a_relinked);
				}
			}
		}
	}
}
