#pragma once

// Structured analysis of unresolved category bindings in a layout or template.
//
// Complements ValidateLayoutCategories (plain log diagnostics): groups unresolved category patterns by
// cause — missing category mods (OCF, KIT, or any Categories/*.json with "requires"), missing custom
// filters (user.*), or unknown categories — tracks which scopes are affected (containers with or without
// a loaded parent fallback, displays, keep/restock rules), builds tailored user-facing messages, and
// produces a deterministic signature for persistent warning acknowledgement.

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "dova/core/Category.h"
#include "dova/core/Layout.h"

namespace dova::core
{
	// Friendly mod name for a category pack's plugin ("OCF.esp" -> "Object Categorization Framework"),
	// falling back to the plugin filename as written for unknown packs.
	[[nodiscard]] std::string CategoryModName(std::string_view a_plugin);

	struct CategoryIssue
	{
		enum class Kind : std::uint8_t
		{
			MissingMod,     // dropped category from a Categories/*.json whose "requires" plugin(s) are not loaded
			MissingFilter,  // user.* filter not loaded (deleted or Filters.json missing/broken)
			Unknown         // category pattern matching no loaded category, dropped pack, or carried filter
		};

		Kind                     kind{ Kind::Unknown };
		std::string              key;       // stable group key: "mod:ocf.esp", "filter", "unknown"
		std::vector<std::string> plugins;   // for MissingMod: required plugin(s), any one of which satisfies it
		std::string              modName;   // friendly mod name(s) joined with " or "
		std::vector<std::string> patterns;  // distinct unresolved patterns in this issue group

		std::size_t containers{ 0 };                 // non-ignored containers referencing these patterns
		std::size_t containersWithoutFallback{ 0 };  // containers with a pattern not covered by a loaded ancestor binding
		std::size_t displays{ 0 };                   // non-ignored displays referencing these patterns
		std::size_t keepRules{ 0 };                  // keep.always / keep.never / keep.quotas entries referencing these patterns

		std::string message;    // full tailored warning line for the HUD banner and Home tab
		std::string shortNote;  // concise note for Home -> Templates and pre-apply prompts
	};

	struct UnresolvedPattern
	{
		CategoryIssue::Kind      kind{ CategoryIssue::Kind::Unknown };
		std::string              pattern;  // lower-cased pattern key
		std::string              name;     // friendly category name from DroppedCategory when known (e.g. "Rings")
		std::vector<std::string> plugins;  // for MissingMod
		std::string              modName;  // friendly mod name(s)
		std::string              reason;   // concise chip tooltip explaining why the binding is inactive
	};

	struct LayoutCategoryAnalysis
	{
		std::vector<CategoryIssue>     issues;
		std::vector<UnresolvedPattern> patterns;
		std::string                    signature;  // stable hex signature of active issues (empty when issues.empty())
		std::string                    headline;   // primary issue message (or joined summary)
	};

	// Analyzes `a_layout` against the loaded `a_categories` and the `a_dropped` category definitions whose
	// plugin requirements were not met. `a_fromTemplate` chooses wording ("template" vs "setup").
	// Ignored containers and ignored displays are skipped; filters carried in `a_layout.categories` count as known.
	[[nodiscard]] LayoutCategoryAnalysis AnalyzeLayoutCategories(const Layout& a_layout, const CategorySet& a_categories,
		std::span<const DroppedCategory> a_dropped, bool a_fromTemplate);
}
