#pragma once

// Where the player's filters are used (DESIGN §7.3, "A filter is an object"). The user's rule (2026-12-11): a filter is
// an object that is fully removed only once nothing uses it, so taking it off one place never breaks the others.
//
// A use is a reference to a filter's id ("user.journals", or "user.journals.*") in:
//   - a home's layout: a container's categories (the sell chest's too), a display's categories (racks, mannequins,
//     bookshelves), the home's keep block (always, never, a counted entry's or a restock target's category);
//   - the global keep rules (Settings.json);
//   - a layout file that does not parse: every quoted "user.<slug>" in its text counts, so a file the player will fix by
//     hand never loses its filters.
// "user.*" (every filter) names no one filter and is no use of any. A template is no use either: it carries the
// definitions it names (CarryFilters) and brings them back when applied.
//
// Nothing here is stored: the plugin keeps the uses each layout file yields (recomputed whenever the file is read,
// written or removed) and adds the homes in memory and the global keep rules each time it asks.

#include <cstdint>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "dova/core/Category.h"
#include "dova/core/FormRef.h"
#include "dova/core/Layout.h"

namespace dova::core
{
	enum class FilterUseKind : std::uint8_t
	{
		Container,  // a container's categories
		SellChest,  // the same, on the sell chest
		Display,    // a display's categories
		Keep,       // a home's keep block (any of its lists)
		GlobalKeep, // the global keep rules (Settings.json)
		File        // a layout file that does not parse names it
	};

	// "container", "sell", "display", "keep", "everyHome", "file" (the page's names).
	[[nodiscard]] std::string_view ToString(FilterUseKind a_kind) noexcept;

	struct FilterUse
	{
		std::string            filter;  // the filter's id, lower case ("user.journals")
		FilterUseKind          kind{ FilterUseKind::Container };
		std::optional<FormRef> home;    // the home's main cell; nullopt for the global keep rules
		std::optional<FormRef> ref;     // Container, SellChest, Display: the reference
		std::string            label;   // its name in the layout (`names`, else the entry's label); may be empty

		bool operator==(const FilterUse&) const = default;
	};

	// The filter a pattern names: "user.journals" for "user.journals" or "user.journals.*" (any case), else empty
	// ("user.*", "books", "user").
	[[nodiscard]] std::string FilterNamedBy(std::string_view a_pattern);

	// Every use in a home's layout. One entry per container or display per filter (a pattern written twice is one use),
	// one per filter for the keep block.
	[[nodiscard]] std::vector<FilterUse> FilterUsesOf(const Layout& a_layout, const FormRef& a_home);
	// Every use in a keep block: Keep for a home's (`a_home` set), GlobalKeep for the global rules (nullopt).
	[[nodiscard]] std::vector<FilterUse> FilterUsesOf(const KeepConfig& a_keep, const std::optional<FormRef>& a_home);
	// The filters a layout file that does not parse names: each quoted "user.<slug>" in its text (File uses).
	[[nodiscard]] std::vector<FilterUse> FilterUsesInText(std::string_view a_text, const FormRef& a_home);

	// The uses of one filter (`a_id`, any case) among `a_uses`.
	[[nodiscard]] std::vector<FilterUse> UsesOf(std::span<const FilterUse> a_uses, std::string_view a_id);
	// A filter may be deleted only when nothing uses it.
	[[nodiscard]] bool CanDeleteFilter(std::span<const FilterUse> a_uses, std::string_view a_id);

	// Takes the filter off the container or display at `a_ref` (its id and its id + ".*"), and nothing else: the
	// definition, the home's keep rules and every other place keep it. True when something was removed.
	bool RemoveFilterUse(Layout& a_layout, const FormRef& a_ref, std::string_view a_id);

	// The ids `a_uses` name that `a_categories` has no filter for: references left by an older DLL's Delete, a hand-edited
	// file or a shared layout. Kept as they are (they match nothing); sorted, each once.
	[[nodiscard]] std::vector<std::string> MissingFilters(std::span<const FilterUse> a_uses, const CategorySet& a_categories);

	// --- templates ---------------------------------------------------------------------------------------------------

	// Two filters take the same items: the same match, priority and Beats learned (the name, id and group don't count).
	[[nodiscard]] bool SameFilterMeaning(const CategoryDef& a_lhs, const CategoryDef& a_rhs);

	struct FilterImport
	{
		std::vector<CategoryDef>           added;     // to append to Filters.json, in the template's order
		std::map<std::string, std::string> relinked;  // carried id -> the id it has in the player's filters
	};
	// What applying a template does with the filters it carries (`a_carried`) beside the player's (`a_player`). The
	// player's filters are never changed or replaced:
	//   - the same id with the same meaning is the player's own (kept as the player has it, name included);
	//   - a carried filter whose meaning the player saved under another id links to that one;
	//   - one whose id the player uses for a different filter comes in under a new id ("user.journals-2"), one whose name
	//     is taken under a new name ("Journals (2)"), and the template's references follow the new id (RelinkFilters).
	[[nodiscard]] FilterImport ImportFilters(std::span<const CategoryDef> a_player, std::span<const CategoryDef> a_carried);
	// Points the layout's containers, displays and keep rules at the ids ImportFilters gave the carried filters (a pattern's
	// ".*" kept), and its carried definitions too.
	void RelinkFilters(Layout& a_layout, const std::map<std::string, std::string>& a_relinked);
}
