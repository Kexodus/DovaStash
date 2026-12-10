#pragma once

// Saved outfits (DESIGN §8.4 *Saved outfits*): armor the player dressed a mannequin in, kept by name so any
// mannequin can wear it, in any home, and a template can carry it. The model is the player's filters' (§7.3).
//
//   Documents/My Games/<edition>/SKSE/DovaStash/Outfits.json   written by the mod, beside Filters.json (the player
//                                                              data folder, DESIGN §6.6), with its history (.bak)
//
//   {"$schema": "dovastash-outfits-1",
//    "outfits": [{"id": "dawnguard-heavy", "name": "Dawnguard heavy", "pieces": ["Dawnguard.esm|0x0000F3F7", ...]}]}
//
// A mannequin wears an outfit as before: its display entry's `items` with `"only": true` (Layout.h). The entry also
// names the saved outfit those pieces came from (`"outfit": "<id>"`), so the card can call it by its name. The pieces
// stay in the entry, so a mannequin never depends on the list: a deleted or missing outfit leaves it wearing its
// own copy (nothing is lost), and a template is complete without it. A saved outfit's pieces never change once saved
// (a name another outfit has is refused), so an entry's copy and the list never disagree; renaming touches only the
// list.
//
// Pieces are soft references, like a mannequin's items: one from a plugin that is not loaded is kept and skipped. An
// entry that cannot be read is kept verbatim and written back; a piece that is not a form reference is kept as text.
//
// Templates carry the saved outfits their mannequins name in a top-level "outfits" block of the same entries
// (CarryOutfits). Applying a template adds the ones the player lacks (ImportOutfits): one with the same id and pieces
// is the same outfit; one whose id or name is taken by different pieces comes in under a new id or name, and the
// template's entries follow the new id (RelinkOutfits).

#include <functional>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include <nlohmann/json.hpp>

#include "dova/core/Diagnostics.h"
#include "dova/core/FormRef.h"
#include "dova/core/Layout.h"

namespace dova::core
{
	inline constexpr std::string_view kOutfitsFileName = "Outfits.json";
	inline constexpr std::string_view kOutfitsSchema = "dovastash-outfits-1";

	struct Outfit
	{
		std::string              id;    // "dawnguard-heavy": lower case letters, digits and '-'
		std::string              name;  // "Dawnguard heavy", what the player called it
		std::vector<FormRef>     pieces;  // ARMO base forms, in the order they were worn
		std::vector<std::string> unparsedPieces;  // pieces that are not form references, written back verbatim
		nlohmann::json           extra = nlohmann::json::object();  // unknown keys, preserved
	};

	struct OutfitList
	{
		std::vector<Outfit> outfits;
		nlohmann::json      unparsed = nlohmann::json::array();  // entries that could not be read, written back verbatim
	};

	// A usable outfit id ("dawnguard-heavy").
	[[nodiscard]] bool IsValidOutfitId(std::string_view a_id) noexcept;
	// "<slug>" of `a_name` ("Dawnguard heavy" -> "dawnguard-heavy"), "-2", "-3"... while `a_taken` says it is in use.
	[[nodiscard]] std::string NewOutfitId(std::string_view a_name, const std::function<bool(std::string_view)>& a_taken);

	// The entries of an "outfits" list (the file's and a template's). `a_where` names the list in diagnostics.
	[[nodiscard]] OutfitList ParseOutfitEntries(const nlohmann::json& a_list, std::string_view a_source, std::string_view a_where, Diagnostics& a_diags);
	// Outfits.json. Nullopt when the document is unusable (not JSON, not an object, another $schema, "outfits" not a list).
	[[nodiscard]] std::optional<OutfitList> ParseOutfitsText(std::string_view a_text, std::string_view a_source, Diagnostics& a_diags);
	[[nodiscard]] nlohmann::ordered_json OutfitEntriesToJson(const OutfitList& a_list);
	// Outfits.json's text: tab-indented, one line per outfit where it fits, trailing newline.
	[[nodiscard]] std::string SerializeOutfits(const OutfitList& a_list);

	[[nodiscard]] const Outfit* FindOutfit(const OutfitList& a_list, std::string_view a_id) noexcept;
	[[nodiscard]] Outfit*       FindOutfit(OutfitList& a_list, std::string_view a_id) noexcept;
	// The saved outfit with exactly these pieces (order and repeats do not count), or nullptr.
	[[nodiscard]] const Outfit* OutfitWithPieces(const OutfitList& a_list, std::span<const FormRef> a_pieces) noexcept;
	[[nodiscard]] bool          SamePieces(std::span<const FormRef> a_lhs, std::span<const FormRef> a_rhs);

	// Why `a_name` cannot name an outfit, or nullopt: "Name the outfit first", "An outfit named X already exists"
	// (case-insensitive; `a_self` is the outfit being renamed, whose own name does not count).
	[[nodiscard]] std::optional<std::string> OutfitNameProblem(const OutfitList& a_list, std::string_view a_name, std::string_view a_self = {});

	// --- a mannequin's entry ---------------------------------------------------------------------------------------

	// The mannequin wears `a_outfit`: its pieces become the entry's items, "only", linked by id; a chosen set and
	// categories go (they would decide instead).
	void WearOutfit(DisplayBinding& a_binding, const Outfit& a_outfit);
	// The entry's own outfit (items with "only", no set), or none.
	[[nodiscard]] bool HasOwnOutfit(const DisplayBinding& a_binding) noexcept;
	// The saved outfit the entry wears: linked by id and with the same pieces, else nullptr.
	[[nodiscard]] const Outfit* WornOutfit(const DisplayBinding& a_binding, const OutfitList& a_list) noexcept;

	// --- templates -------------------------------------------------------------------------------------------------

	// Sets `a_layout.outfits` to the saved outfits its mannequins wear (WornOutfit), in list order. Returns how many.
	std::size_t CarryOutfits(Layout& a_layout, const OutfitList& a_list);
	// The outfits a template carries (its "outfits" block).
	[[nodiscard]] OutfitList CarriedOutfits(const Layout& a_layout, std::string_view a_source, Diagnostics& a_diags);

	struct OutfitImport
	{
		std::size_t                        added{ 0 };
		std::map<std::string, std::string> relinked;  // carried id -> the id it has in the player's list
	};
	// Adds the carried outfits the player lacks to `a_list`. The same id with the same pieces is the player's own
	// (kept as the player has it, name included); a carried outfit whose pieces the player already saved under another
	// id links to that one; one whose id is taken by other pieces gets a new id, one whose name is taken a new name
	// ("Name (2)"). Entries of `a_list` are never changed or removed.
	OutfitImport ImportOutfits(OutfitList& a_list, const OutfitList& a_carried);
	// Points the layout's display entries at the ids ImportOutfits gave the carried outfits.
	void RelinkOutfits(Layout& a_layout, const std::map<std::string, std::string>& a_relinked);
}
