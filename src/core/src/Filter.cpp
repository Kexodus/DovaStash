#include "dova/core/Filter.h"

#include <algorithm>
#include <format>

#include "JsonUtil.h"
#include "dova/core/Enums.h"

namespace dova::core
{
	using detail::json;

	std::string_view ToString(FilterField a_field) noexcept
	{
		switch (a_field) {
		case FilterField::Category:
			return "category";
		case FilterField::Type:
			return "type";
		case FilterField::Name:
			return "name";
		case FilterField::Keyword:
			return "keyword";
		case FilterField::Plugin:
			return "plugin";
		case FilterField::Enchanted:
			return "enchanted";
		case FilterField::WeaponType:
			return "weaponType";
		case FilterField::ArmorType:
			return "armorType";
		}
		return "";
	}

	std::optional<FilterField> ParseFilterField(std::string_view a_name)
	{
		for (const auto f : { FilterField::Category, FilterField::Type, FilterField::Name, FilterField::Keyword, FilterField::Plugin, FilterField::Enchanted,
				 FilterField::WeaponType, FilterField::ArmorType }) {
			if (IEquals(ToString(f), a_name)) {
				return f;
			}
		}
		return std::nullopt;
	}

	namespace
	{
		std::string Trim(std::string_view a_text)
		{
			const auto first = a_text.find_first_not_of(" \t\r\n");
			if (first == std::string_view::npos) {
				return {};
			}
			const auto last = a_text.find_last_not_of(" \t\r\n");
			return std::string(a_text.substr(first, last - first + 1));
		}

		std::optional<bool> ParseBool(std::string_view a_value)
		{
			if (IEquals(a_value, "true") || IEquals(a_value, "yes")) {
				return true;
			}
			if (IEquals(a_value, "false") || IEquals(a_value, "no")) {
				return false;
			}
			return std::nullopt;
		}

		// The value as written in a category file ("book" -> "BOOK", "bow" -> "Bow"), or empty when it is not one.
		std::string Canonical(const FilterCondition& a_c)
		{
			const auto value = Trim(a_c.value);
			switch (a_c.field) {
			case FilterField::Category:
				{
					// "books.notes" or "books.notes.*" (the picker's group pattern); never a filter (no filter tests a filter).
					auto id = ToLower(value);
					if (id.size() > 2 && id.ends_with(".*")) {
						id.resize(id.size() - 2);
					}
					return IsValidCategoryId(id) && !IsUserCategoryId(id) ? id : std::string();
				}
			case FilterField::Type:
				if (const auto t = ParseItemType(value)) {
					return std::string(ToString(*t));
				}
				return {};
			case FilterField::WeaponType:
				if (const auto t = ParseWeaponType(value)) {
					return std::string(ToString(*t));
				}
				return {};
			case FilterField::ArmorType:
				if (const auto t = ParseArmorType(value)) {
					return std::string(ToString(*t));
				}
				return {};
			case FilterField::Enchanted:
				if (const auto b = ParseBool(value)) {
					return *b ? "true" : "false";
				}
				return {};
			case FilterField::Name:
			case FilterField::Keyword:
			case FilterField::Plugin:
				return value;
			}
			return {};
		}

		// One row as a match of one predicate (Keyword is: keywordsAll).
		CategoryMatch RowMatch(const FilterCondition& a_c)
		{
			CategoryMatch m;
			const auto    value = Canonical(a_c);
			CategoryMatch positive;
			switch (a_c.field) {
			case FilterField::Category:
				positive.categories = std::vector{ value };
				break;
			case FilterField::Type:
				positive.formTypes = std::vector{ *ParseItemType(value) };
				break;
			case FilterField::WeaponType:
				positive.weaponTypes = std::vector{ *ParseWeaponType(value) };
				break;
			case FilterField::ArmorType:
				positive.armorTypes = std::vector{ *ParseArmorType(value) };
				break;
			case FilterField::Plugin:
				positive.plugins = std::vector{ value };
				break;
			case FilterField::Name:
				(a_c.negate ? m.nameNone : m.nameContains) = std::vector{ value };
				return m;
			case FilterField::Keyword:
				(a_c.negate ? m.keywordsNone : m.keywordsAll) = std::vector{ value };
				return m;
			case FilterField::Enchanted:
				m.enchanted = (value == "true") != a_c.negate;
				return m;
			}
			if (a_c.negate) {
				m.none.push_back(std::move(positive));
				return m;
			}
			return positive;
		}

		// An "All" row folded into `a_top` where it fits (a field not set yet, or a list whose entries all must hold);
		// otherwise it goes into `all` as its own match.
		void MergeAll(CategoryMatch& a_top, const FilterCondition& a_c)
		{
			const auto value = Canonical(a_c);
			const auto fits = [&]<class T>(std::optional<std::vector<T>>& a_slot, T a_value) {
				if (a_slot) {
					return false;
				}
				a_slot = std::vector{ std::move(a_value) };
				return true;
			};
			bool merged = false;
			if (a_c.negate) {
				switch (a_c.field) {
				case FilterField::Name:
					(a_top.nameNone ? *a_top.nameNone : a_top.nameNone.emplace()).push_back(value);
					return;
				case FilterField::Keyword:
					(a_top.keywordsNone ? *a_top.keywordsNone : a_top.keywordsNone.emplace()).push_back(value);
					return;
				case FilterField::Enchanted:
					break;
				default:
					a_top.none.push_back(RowMatch(FilterCondition{ a_c.field, false, a_c.value }));
					return;
				}
			}
			switch (a_c.field) {
			case FilterField::Category:
				merged = fits(a_top.categories, value);
				break;
			case FilterField::Type:
				merged = fits(a_top.formTypes, *ParseItemType(value));
				break;
			case FilterField::WeaponType:
				merged = fits(a_top.weaponTypes, *ParseWeaponType(value));
				break;
			case FilterField::ArmorType:
				merged = fits(a_top.armorTypes, *ParseArmorType(value));
				break;
			case FilterField::Plugin:
				merged = fits(a_top.plugins, value);
				break;
			case FilterField::Name:
				merged = fits(a_top.nameContains, value);
				break;
			case FilterField::Keyword:
				(a_top.keywordsAll ? *a_top.keywordsAll : a_top.keywordsAll.emplace()).push_back(value);
				return;
			case FilterField::Enchanted:
				{
					const bool want = (value == "true") != a_c.negate;
					if (!a_top.enchanted) {
						a_top.enchanted = want;
						merged = true;
					} else {
						merged = *a_top.enchanted == want;  // the same row twice says nothing more
					}
				}
				break;
			}
			if (!merged) {
				a_top.all.push_back(RowMatch(a_c));
			}
		}

		// An "Any" group of rows of one positive field is one list ("Type is Book or Misc": formTypes [BOOK, MISC]).
		std::optional<CategoryMatch> AnyAsList(const std::vector<FilterCondition>& a_rows)
		{
			const auto field = a_rows.front().field;
			if (field == FilterField::Enchanted || std::ranges::any_of(a_rows, [&](const FilterCondition& c) { return c.negate || c.field != field; })) {
				return std::nullopt;
			}
			CategoryMatch m;
			for (const auto& c : a_rows) {
				const auto value = Canonical(c);
				const auto add = [&]<class T>(std::optional<std::vector<T>>& a_slot, T a_value) {
					auto& list = a_slot ? *a_slot : a_slot.emplace();
					if (std::ranges::find(list, a_value) == list.end()) {
						list.push_back(std::move(a_value));
					}
				};
				switch (field) {
				case FilterField::Category:
					add(m.categories, value);
					break;
				case FilterField::Type:
					add(m.formTypes, *ParseItemType(value));
					break;
				case FilterField::WeaponType:
					add(m.weaponTypes, *ParseWeaponType(value));
					break;
				case FilterField::ArmorType:
					add(m.armorTypes, *ParseArmorType(value));
					break;
				case FilterField::Plugin:
					add(m.plugins, value);
					break;
				case FilterField::Name:
					add(m.nameContains, value);
					break;
				case FilterField::Keyword:
					add(m.keywordsAny, value);
					break;
				case FilterField::Enchanted:
					break;
				}
			}
			return m;
		}

		// Is the match's only predicate set? (For folding an Any list into the top match.)
		bool TakeSlot(CategoryMatch& a_top, CategoryMatch&& a_list)
		{
			const auto move = [](auto& a_to, auto& a_from) {
				if (!a_from) {
					return true;
				}
				if (a_to) {
					return false;
				}
				a_to = std::move(a_from);
				return true;
			};
			CategoryMatch probe = a_top;
			if (!move(probe.categories, a_list.categories) || !move(probe.formTypes, a_list.formTypes) || !move(probe.weaponTypes, a_list.weaponTypes) || !move(probe.armorTypes, a_list.armorTypes) ||
				!move(probe.plugins, a_list.plugins) || !move(probe.nameContains, a_list.nameContains) || !move(probe.keywordsAny, a_list.keywordsAny)) {
				return false;
			}
			a_top = std::move(probe);
			return true;
		}

		// --- reading a match back into groups --------------------------------------------------------------------

		struct Groups
		{
			std::vector<FilterCondition> all;
			std::vector<FilterGroup>     anyGroups;
		};

		template <class E>
		std::vector<std::string> Names(const std::vector<E>& a_list)
		{
			std::vector<std::string> out;
			for (const auto v : a_list) {
				out.emplace_back(ToString(v));
			}
			return out;
		}

		bool Read(const CategoryMatch& a_m, Groups& a_out);

		// A list predicate: one value is an All row, several an Any group of rows.
		void ListRows(FilterField a_field, const std::vector<std::string>& a_values, Groups& a_out)
		{
			if (a_values.size() == 1) {
				a_out.all.push_back(FilterCondition{ a_field, false, a_values.front() });
				return;
			}
			FilterGroup group{ true, {} };
			for (const auto& v : a_values) {
				group.conditions.push_back(FilterCondition{ a_field, false, v });
			}
			a_out.anyGroups.push_back(std::move(group));
		}

		// One "not" entry: rows that are each negated (not (A or B) = not A and not B). False when it holds anything else.
		bool ReadNot(const CategoryMatch& a_m, Groups& a_out)
		{
			Groups inner;
			if (!Read(a_m, inner) || !inner.anyGroups.empty() || inner.all.size() != 1) {
				// not {formTypes: [A, B]} reads as an Any group of A, B: every one negated.
				if (inner.anyGroups.size() == 1 && inner.all.empty()) {
					for (auto c : inner.anyGroups.front().conditions) {
						if (c.negate || c.field == FilterField::Enchanted) {
							return false;
						}
						c.negate = true;
						a_out.all.push_back(std::move(c));
					}
					return true;
				}
				return false;
			}
			auto c = inner.all.front();
			if (c.negate) {
				return false;  // not {not ...}: not a row
			}
			if (c.field == FilterField::Enchanted) {
				c.value = c.value == "true" ? "false" : "true";
			} else {
				c.negate = true;
			}
			a_out.all.push_back(std::move(c));
			return true;
		}

		bool Read(const CategoryMatch& a_m, Groups& a_out)
		{
			if (a_m.forms || a_m.formLists || a_m.bookTeaches || a_m.alchemy || a_m.soulGem || a_m.ammo) {
				return false;  // no row for these
			}
			if (a_m.categories) {
				ListRows(FilterField::Category, *a_m.categories, a_out);
			}
			if (a_m.formTypes) {
				ListRows(FilterField::Type, Names(*a_m.formTypes), a_out);
			}
			if (a_m.weaponTypes) {
				ListRows(FilterField::WeaponType, Names(*a_m.weaponTypes), a_out);
			}
			if (a_m.armorTypes) {
				ListRows(FilterField::ArmorType, Names(*a_m.armorTypes), a_out);
			}
			if (a_m.nameContains) {
				ListRows(FilterField::Name, *a_m.nameContains, a_out);
			}
			if (a_m.nameNone) {
				for (const auto& v : *a_m.nameNone) {
					a_out.all.push_back(FilterCondition{ FilterField::Name, true, v });
				}
			}
			if (a_m.keywordsAny) {
				ListRows(FilterField::Keyword, *a_m.keywordsAny, a_out);
			}
			if (a_m.keywordsAll) {
				for (const auto& v : *a_m.keywordsAll) {
					a_out.all.push_back(FilterCondition{ FilterField::Keyword, false, v });
				}
			}
			if (a_m.keywordsNone) {
				for (const auto& v : *a_m.keywordsNone) {
					a_out.all.push_back(FilterCondition{ FilterField::Keyword, true, v });
				}
			}
			if (a_m.plugins) {
				ListRows(FilterField::Plugin, *a_m.plugins, a_out);
			}
			if (a_m.enchanted) {
				a_out.all.push_back(FilterCondition{ FilterField::Enchanted, false, *a_m.enchanted ? "true" : "false" });
			}
			for (const auto& n : a_m.none) {
				if (!ReadNot(n, a_out)) {
					return false;
				}
			}
			if (!a_m.any.empty()) {
				FilterGroup group{ true, {} };
				for (const auto& alt : a_m.any) {
					Groups inner;
					if (!Read(alt, inner) || !inner.anyGroups.empty() || inner.all.size() != 1) {
						return false;  // an alternative of several rows: no group shape holds it
					}
					group.conditions.push_back(inner.all.front());
				}
				if (group.conditions.size() == 1) {
					a_out.all.push_back(group.conditions.front());
				} else {
					a_out.anyGroups.push_back(std::move(group));
				}
			}
			for (const auto& sub : a_m.all) {
				if (!Read(sub, a_out)) {
					return false;
				}
			}
			return true;
		}

		std::string_view GroupOf(ItemType a_type)
		{
			switch (a_type) {
			case ItemType::Weapon:
				return "weapons";
			case ItemType::Armor:
				return "armor";
			case ItemType::Ammo:
				return "ammo";
			case ItemType::Alchemy:
			case ItemType::Ingredient:
				return "alchemy";
			case ItemType::Book:
				return "books";
			case ItemType::Scroll:
				return "scrolls";
			case ItemType::SoulGem:
				return "soulgems";
			case ItemType::Misc:
			case ItemType::Light:
				return "misc";
			case ItemType::Key:
				return "keys";
			case ItemType::Other:
				break;
			}
			return {};
		}
	}

	std::optional<std::string> FilterProblem(const FilterSpec& a_spec)
	{
		if (Trim(a_spec.name).empty()) {
			return "no name";
		}
		std::size_t rows = 0;
		for (const auto& g : a_spec.groups) {
			for (const auto& c : g.conditions) {
				++rows;
				if (Canonical(c).empty()) {
					return std::format("{} \"{}\" is not a value it can have", ToString(c.field), c.value);
				}
			}
		}
		if (rows == 0) {
			return "no condition";
		}
		return std::nullopt;
	}

	std::string FilterParent(const FilterSpec& a_spec, const CategorySet& a_categories)
	{
		std::string      root;  // a Category row's group ("books" of "books.notes")
		std::string_view group;
		for (const auto& g : a_spec.groups) {
			for (const auto& c : g.conditions) {
				if (c.negate || !group.empty()) {
					continue;
				}
				if (c.field == FilterField::Category) {
					if (const auto id = Canonical(c); !id.empty()) {
						root = id.substr(0, id.find('.'));
						group = root;
					}
				} else if (c.field == FilterField::Type) {
					if (const auto t = ParseItemType(Trim(c.value))) {
						group = GroupOf(*t);
					}
				} else if (c.field == FilterField::WeaponType) {
					group = "weapons";
				} else if (c.field == FilterField::ArmorType) {
					group = "armor";
				}
			}
		}
		return !group.empty() && a_categories.Find(group) ? std::string(group) : std::string();
	}

	CategoryDef FilterToCategory(const FilterSpec& a_spec, const CategorySet& a_categories)
	{
		CategoryDef def;
		def.id = ToLower(a_spec.id);
		def.name = Trim(a_spec.name);
		def.priority = kFilterPriority;
		def.overLearned = a_spec.overLearned;
		def.parent = FilterParent(a_spec, a_categories);
		def.source = std::string(kFiltersFileName);

		CategoryMatch top;
		for (const auto& g : a_spec.groups) {
			std::vector<FilterCondition> rows;
			for (const auto& c : g.conditions) {
				if (!Canonical(c).empty()) {
					rows.push_back(c);
				}
			}
			if (rows.empty()) {
				continue;
			}
			if (!g.any || rows.size() == 1) {
				for (const auto& c : rows) {
					MergeAll(top, c);
				}
				continue;
			}
			if (auto list = AnyAsList(rows)) {
				if (!TakeSlot(top, CategoryMatch(*list))) {
					top.all.push_back(std::move(*list));
				}
				continue;
			}
			std::vector<CategoryMatch> alternatives;
			for (const auto& c : rows) {
				alternatives.push_back(RowMatch(c));
			}
			if (top.any.empty()) {
				top.any = std::move(alternatives);
			} else {
				CategoryMatch nested;
				nested.any = std::move(alternatives);
				top.all.push_back(std::move(nested));
			}
		}
		def.match = std::move(top);
		return def;
	}

	std::optional<FilterSpec> FilterFromCategory(const CategoryDef& a_def)
	{
		Groups groups;
		if (a_def.match.Empty() || !Read(a_def.match, groups)) {
			return std::nullopt;
		}
		FilterSpec spec;
		spec.id = a_def.id;
		spec.name = a_def.name;
		spec.overLearned = a_def.overLearned;
		if (!groups.all.empty()) {
			spec.groups.push_back(FilterGroup{ false, std::move(groups.all) });
		}
		for (auto& g : groups.anyGroups) {
			spec.groups.push_back(std::move(g));
		}
		return spec;
	}

	CategoryDef CategoryDefOf(const CategorySet::Category& a_category)
	{
		CategoryDef def;
		def.id = a_category.id;
		def.name = a_category.name;
		def.priority = a_category.priority;
		def.match = a_category.match;
		def.source = a_category.source;
		def.parent = a_category.parent;
		def.overLearned = a_category.overLearned;
		def.icon = a_category.icon;
		return def;
	}

	std::optional<FilterSpec> FilterFromCategory(const CategorySet::Category& a_category)
	{
		return FilterFromCategory(CategoryDefOf(a_category));
	}

	std::string NewFilterId(std::string_view a_name, const std::function<bool(std::string_view)>& a_taken)
	{
		std::string slug;
		for (const char ch : FoldName(a_name)) {
			if ((ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9')) {
				slug.push_back(ch);
			} else if (!slug.empty() && slug.back() != '-') {
				slug.push_back('-');
			}
			if (slug.size() >= 40) {
				break;
			}
		}
		while (!slug.empty() && slug.back() == '-') {
			slug.pop_back();
		}
		if (slug.empty()) {
			slug = "filter";
		}
		const auto base = std::string(kUserCategoryRoot) + "." + slug;
		auto       id = base;
		for (int n = 2; a_taken && a_taken(id); ++n) {
			id = base + "-" + std::to_string(n);
		}
		return id;
	}

	json FilterSpecToJson(const FilterSpec& a_spec)
	{
		json groups = json::array();
		for (const auto& g : a_spec.groups) {
			json rows = json::array();
			for (const auto& c : g.conditions) {
				rows.push_back({ { "field", ToString(c.field) }, { "op", c.negate ? "not" : "is" }, { "value", c.value } });
			}
			groups.push_back({ { "any", g.any }, { "conditions", std::move(rows) } });
		}
		return { { "id", a_spec.id }, { "name", a_spec.name }, { "overLearned", a_spec.overLearned }, { "groups", std::move(groups) } };
	}

	std::optional<FilterSpec> FilterSpecFromJson(const json& a_json)
	{
		if (!a_json.is_object()) {
			return std::nullopt;
		}
		FilterSpec spec;
		spec.id = a_json.value("id", std::string());
		spec.name = a_json.value("name", std::string());
		spec.overLearned = a_json.value("overLearned", false);
		const auto groups = a_json.find("groups");
		if (groups == a_json.end() || !groups->is_array()) {
			return std::nullopt;
		}
		for (const auto& g : *groups) {
			if (!g.is_object()) {
				return std::nullopt;
			}
			FilterGroup group;
			group.any = g.value("any", false);
			const auto rows = g.find("conditions");
			if (rows == g.end() || !rows->is_array()) {
				return std::nullopt;
			}
			for (const auto& r : *rows) {
				const auto field = r.is_object() ? ParseFilterField(r.value("field", std::string())) : std::nullopt;
				if (!field) {
					return std::nullopt;
				}
				const auto value = r.find("value");
				FilterCondition c;
				c.field = *field;
				c.negate = r.value("op", std::string("is")) == "not";
				c.value = value == r.end() ? std::string() : value->is_string() ? value->get<std::string>() : value->is_boolean() ? (value->get<bool>() ? "true" : "false") : std::string();
				group.conditions.push_back(std::move(c));
			}
			spec.groups.push_back(std::move(group));
		}
		return spec;
	}

	std::string SerializeFilters(std::span<const CategoryDef> a_filters)
	{
		nlohmann::ordered_json doc = nlohmann::ordered_json::object();
		doc["$schema"] = std::string(kCategoriesSchema);
		auto& list = doc["categories"] = nlohmann::ordered_json::array();
		for (const auto& def : a_filters) {
			list.push_back(CategoryToJson(def));
		}
		return detail::Dump(doc);
	}

	std::size_t CarryFilters(Layout& a_layout, const CategorySet& a_categories)
	{
		std::vector<std::string> patterns;
		const auto               add = [&](const std::string& a_pattern) {
			if (IsUserCategoryId(a_pattern)) {
				patterns.push_back(a_pattern);
			}
		};
		for (const auto& c : a_layout.containers) {
			std::ranges::for_each(c.categories, add);
		}
		for (const auto& d : a_layout.displays) {
			std::ranges::for_each(d.categories, add);
		}
		if (a_layout.keep) {
			for (const auto* list : { &a_layout.keep->always, &a_layout.keep->never }) {
				for (const auto& e : *list) {
					if (const auto sel = KeepSelector::Parse(e); sel.kind == KeepSelector::Kind::Category) {
						add(sel.pattern);
					}
				}
			}
			for (const auto& q : a_layout.keep->quotas) {
				if (q.category) {
					add(*q.category);
				}
			}
		}
		a_layout.categories = json::array();
		std::size_t carried = 0;
		for (const auto& c : a_categories.Categories()) {
			if (c.user && std::ranges::any_of(patterns, [&](const std::string& p) { return CategoryPatternMatches(p, c.id); })) {
				a_layout.categories.push_back(json::parse(CategoryToJson(CategoryDefOf(c)).dump()));
				++carried;
			}
		}
		return carried;
	}

	std::vector<CategoryDef> CarriedFilters(const Layout& a_layout, std::string_view a_source, Diagnostics& a_diags)
	{
		if (!a_layout.categories.is_array() || a_layout.categories.empty()) {
			return {};
		}
		const json doc{ { "$schema", std::string(kCategoriesSchema) }, { "categories", a_layout.categories } };
		auto       defs = ParseCategoryDocument(doc, a_source, a_diags);
		std::erase_if(defs, [&](const CategoryDef& d) {
			if (IsUserCategoryId(d.id)) {
				return false;
			}
			a_diags.Warn(std::string(a_source), "categories: \"" + d.id + "\" is not a player filter (user.*); a template never redefines a category (skipped)");
			return true;
		});
		return defs;
	}
}
