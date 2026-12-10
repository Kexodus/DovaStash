#pragma once

// Player filters (DESIGN §7.3): categories of the player's own, built in the category picker's Advanced builder.
//
// A filter IS a category ("user.<slug>", priority kFilterPriority, an optional "parent" group and "overLearned"),
// saved in Data/SKSE/Plugins/DovaStash/Filters.json in the categories file format. The builder edits a FilterSpec:
// groups of condition rows, each group All or Any, the groups ANDed. FilterToCategory writes the plainest match that
// says the same (one group of distinct fields is one flat match, as a person would write it); FilterFromCategory reads
// any match the builder can show back into groups, and returns nullopt for one it cannot (a hand-written filter with
// formLists, say: it still works, it just isn't editable in the builder).
//
// Rows (field, operator, value) and what they write:
//   Category is / is not <id>     categories / not {categories}     (a shipped category and what lies below it: "books.notes")
//   Type is / is not <REC>        formTypes / not {formTypes}       (values are record signatures: "BOOK")
//   Name contains / doesn't <s>   nameContains / nameNone           (case-insensitive)
//   Keyword is / is not <EDID>    keywordsAll (keywordsAny in an Any group) / keywordsNone
//   Plugin is / is not <file>     plugins / not {plugins}
//   Enchanted is / is not <bool>  enchanted
//   Weapon type, Armor type       weaponTypes, armorTypes / not {...}  (Item.h enumerator names)

#include <functional>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include <nlohmann/json_fwd.hpp>

#include "dova/core/Category.h"
#include "dova/core/Diagnostics.h"
#include "dova/core/Layout.h"

namespace dova::core
{
	inline constexpr std::string_view kFiltersFileName = "Filters.json";

	enum class FilterField : std::uint8_t
	{
		Category,
		Type,
		Name,
		Keyword,
		Plugin,
		Enchanted,
		WeaponType,
		ArmorType
	};

	// "category", "type", "name", "keyword", "plugin", "enchanted", "weaponType", "armorType" (the page's names).
	[[nodiscard]] std::string_view           ToString(FilterField a_field) noexcept;
	[[nodiscard]] std::optional<FilterField> ParseFilterField(std::string_view a_name);

	struct FilterCondition
	{
		FilterField field{ FilterField::Type };
		bool        negate{ false };  // is not / doesn't contain
		std::string value;            // "books.notes", "BOOK", "journal", "VendorItemGem", "Skyrim.esm", "true", "Bow", "Heavy"

		bool operator==(const FilterCondition&) const = default;
	};

	struct FilterGroup
	{
		bool                         any{ false };  // Any (OR) instead of All (AND)
		std::vector<FilterCondition> conditions;

		bool operator==(const FilterGroup&) const = default;
	};

	struct FilterSpec
	{
		std::string              id;    // "user.journals"; empty for a new filter (NewFilterId)
		std::string              name;  // "Journals"
		bool                     overLearned{ false };  // Beats learned
		std::vector<FilterGroup> groups;  // ANDed together

		bool operator==(const FilterSpec&) const = default;
	};

	// Why the builder's filter cannot be saved (no name, no condition, an unknown value), or nullopt.
	[[nodiscard]] std::optional<std::string> FilterProblem(const FilterSpec& a_spec);

	// The group a filter shows under: the group of its first "Category is" (books.notes -> "books") or "Type is" (Book ->
	// "books"), or of a weapon or armor type, when `a_categories` has it; else empty.
	[[nodiscard]] std::string FilterParent(const FilterSpec& a_spec, const CategorySet& a_categories);

	// The category the builder's filter is (`a_spec.id` must be set). Its parent is FilterParent's.
	[[nodiscard]] CategoryDef FilterToCategory(const FilterSpec& a_spec, const CategorySet& a_categories);
	// The builder's view of a category, or nullopt when its match holds something the builder has no row for.
	[[nodiscard]] std::optional<FilterSpec> FilterFromCategory(const CategoryDef& a_def);
	[[nodiscard]] std::optional<FilterSpec> FilterFromCategory(const CategorySet::Category& a_category);

	// "user.<slug>" for a new filter called `a_name` ("Old journals" -> "user.old-journals"), with "-2", "-3"... when
	// `a_taken` says the id is in use.
	[[nodiscard]] std::string NewFilterId(std::string_view a_name, const std::function<bool(std::string_view)>& a_taken);

	// The page's JSON: {id, name, overLearned, groups: [{any, conditions: [{field, op: "is" | "not", value}]}]}.
	[[nodiscard]] nlohmann::json            FilterSpecToJson(const FilterSpec& a_spec);
	[[nodiscard]] std::optional<FilterSpec> FilterSpecFromJson(const nlohmann::json& a_json);

	// A compiled category as a definition again (what Filters.json and a template's "categories" hold).
	[[nodiscard]] CategoryDef CategoryDefOf(const CategorySet::Category& a_category);

	// Filters.json's text: a categories document holding `a_filters`, tab-indented, trailing newline.
	[[nodiscard]] std::string SerializeFilters(std::span<const CategoryDef> a_filters);

	// Templates carry the filters they use (DESIGN §7.3): sets `a_layout.categories` to the definitions of the player
	// filters its containers, displays and keep rules name (by id or "user.*"), in definition order. Returns how many.
	std::size_t CarryFilters(Layout& a_layout, const CategorySet& a_categories);
	// The filters a template carries (its "categories" block); entries that are not player filters ("user.*") are
	// skipped with a warning (a template never redefines a shipped category).
	[[nodiscard]] std::vector<CategoryDef> CarriedFilters(const Layout& a_layout, std::string_view a_source, Diagnostics& a_diags);
}
