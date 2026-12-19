#pragma once

// Displays (DESIGN §8.4): weapon racks, shield plaques, mannequins, plaques made for one item (masks,
// claws, Elder Scrolls) and scripted display cases. Deposit and Sort all put gear on the empty ones, so a
// home looks as if the player had placed it by hand. Core picks what goes where; the plugin finds the
// displays in the cell, places the items and never takes anything off a display.
//
// Decisions:
// - One copy of each base form on display in the whole home: forms already shown (loose weapons and
//   armor in the cell, mannequin outfits, full plaques, case contents) are not put up again. Bookshelves
//   go by their script instead (below).
// - Items a plaque or a case is made for are reserved for it: racks and mannequins never take them.
// - A rack or mannequin with categories (patterns, as for containers) only takes items in one of them; the
//   item's categories are every category it matches (CategorySet::MatchAll), like containers use.
// - Item plaques swap the item for a model and recreate it when taken back, so they only get copies
//   without extra data of their own (`ItemInfo::customized`). Racks, mannequins and cases keep the very
//   copy (tempering, enchantment, name).
// - Racks take what WeaponRackActivateSCRIPT takes (RackTakes), on the node it picks from the item's
//   keywords (RackPivot). Crossbows only go on racks whose trigger has a crossbow node (the Unofficial
//   Patch's), and a rack never gets a form its script refuses there (DisplaySpot::refuses: the plugin
//   reads that from the rack's script and its trigger's nodes).
// - Order: item plaques, cases, mannequins (one matching set each), shield plaques, dagger racks, racks
//   without daggers or bows, large display cases, racks for any weapon, then bookshelves. Each takes the best remaining item: preferred
//   items (the display's `items`) first, then Daedric artifacts, then the highest value; the player's
//   own copy before a stored one; ties keep input order.
// - Mannequins take one set (ArmorSets.h: same plugin and material keyword or name stem): the one with a
//   body piece covering the most slot groups (head, body, hands, feet), then the highest total value. Each
//   slot is filled once (no overlapping slot masks). Shields, jewelry other than circlets, and armor
//   without a standard slot are left for other displays.
// - A mannequin with a chosen set (DisplaySpot::set, the layout's `set`) takes only pieces of it, and
//   goes before the others. It takes more while it wears nothing else and has free slots (`holds`,
//   `worn`), so a set fills up as the pieces arrive.
// - A rack or mannequin with `only` (DisplaySpot::only) takes nothing but its `items`, and those are kept
//   for it like a plaque's: no other rack or mannequin takes them. Such a mannequin is filled like one with
//   a chosen set made of its items (unless it has a chosen set, which decides). With none of its items
//   here (or in the load order) it gets nothing: it waits for them, as a chosen set does.
// - A spot with `reserveOnly` (the other displays while "Fill now" plans one) takes nothing, but what it
//   is made for and its `only` items stay kept for it, so filling one display never robs another.
// - Bookshelves (PlayerBookShelfContainerScript and home mods' copies) take what their script takes (any
//   book, BookshelfRefusal), never more than the room it leaves (BookshelfRoom). Never an Elder Scroll, never a
//   copy with extra data of its own (the script shows a plain copy and destroys the stored one when the book
//   is taken off the shelf), never a book a plaque or case still waits for; without categories no notes or
//   letters. Its preferred `items` first (every shelf takes its own before any shelf fills up), then titles
//   the home does not show yet, then copies of titles shown elsewhere (a book on another shelf is no reason
//   to leave one off: 2026-12-11, three books the player could place by hand never went up). One copy of a
//   title per shelf (`holds`, and what goes up in this plan). Within each step: skill books, then spell
//   tomes, then the highest value. With `only` it takes nothing but its `items`.

#include <cstdint>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "dova/core/Category.h"
#include "dova/core/DisplayKind.h"
#include "dova/core/FormRef.h"
#include "dova/core/Item.h"
#include "dova/core/SortPlanner.h"

namespace dova::core
{
	// Node of a rack trigger that holds `a_item` ("SwordPivot01"), empty when no rack takes it. Like
	// WeaponRackActivateSCRIPT: by the first WeapType* keyword in the script's order (sword, war axe, mace,
	// greatsword, battleaxe, warhammer, bow, staff, dagger), else by the weapon type; ArmorShield is a
	// shield. Crossbows (WeapTypeBow) get BowPivot01. The Unofficial Patch's script picks other nodes for
	// some bows, staves and shields from the item's own 3D; the plugin refines this choice
	// (game::RackNode).
	[[nodiscard]] std::string_view RackPivot(const ItemInfo& a_item);
	// Whether a rack of type `a_rack` takes `a_item`. `a_crossbows`: its trigger has a crossbow node (the
	// Unofficial Patch's racks); crossbows go nowhere else.
	[[nodiscard]] bool             RackTakes(RackType a_rack, const ItemInfo& a_item, bool a_crossbows = false);
	[[nodiscard]] bool             MannequinTakes(const ItemInfo& a_item);
	// Why a bookshelf never shows `a_item`, nullopt when it may. Its script (OnItemAdded) keeps any BOOK while it has
	// room; Dova Stash leaves out what it never moves (SortPlanner::CanMove: quest items, script tokens, non-playable
	// items, items that come back when stored), a copy with extra data of its own (the script would destroy it) and
	// an Elder Scroll (its own display holds it). Notes and letters may go up: a shelf without categories leaves
	// them out, see PlanDisplays.
	[[nodiscard]] std::optional<std::string_view> BookshelfRefusal(const ItemInfo& a_item);
	[[nodiscard]] bool                            BookshelfTakes(const ItemInfo& a_item);  // no BookshelfRefusal

	// What a bookshelf's script holds, as the plugin reads it (PlayerBookShelfContainerScript: OnItemAdded
	// accepts a book while CurrentBookAmount + count <= MaxBooksAllowed and writes it into the first empty
	// PlacedBookNN slot; a book over the limit goes back to the player).
	struct BookshelfState
	{
		std::int32_t      capacity{ 0 };  // MaxBooksAllowed: its book markers, counted by the script on its first cell load
		std::int32_t      markers{ -1 };  // book markers linked to the shelf (BookShelfBook01... in a row), counted by the plugin; -1 unknown
		std::int32_t      counted{ 0 };   // CurrentBookAmount: the books the script counts
		std::vector<bool> slots;          // PlacedBook01...: which slots hold a book
		std::int32_t      inside{ 0 };    // books in the shelf's container
	};
	// How many more books the shelf takes without its script handing any back or placing one on a slot
	// without a marker: the smallest of what its count allows (capacity - counted), its empty slots among the
	// first `capacity` (a slot it lacks counts as empty), and capacity - inside. `capacity` is never more
	// than `markers` when they are known. Never negative.
	[[nodiscard]] std::int32_t BookshelfRoom(const BookshelfState& a_state);

	// Vanilla display cases (DESIGN §8.4): a glass lid, a DOOR (DisplayCaseLgAngled01, DisplayCaseSmAngled01, and home
	// mods' copies), over the rack slots inside it (WeaponRackActivateSCRIPT activators, filled as racks). The case
	// only groups its slots: each slot keeps its own layout entry, keyed by its own ref.
	// - A lid: a DOOR whose model file name or EditorID contains "DisplayCase" (case-insensitive; only the file
	//   name counts, not its folder).
	// - A slot is in a case when its position lies in the lid's object bounds (OBND, in the lid's frame, turned by
	//   its Z angle; cases stand upright) grown by kCaseMargin. Vanilla places the slot on the lid's own origin;
	//   the margin stays well under the 28 units between Whitepeak Tower's back-to-back dagger cases and the 48
	//   between Hjerim's stacked ones.
	// - A slot inside a case follows the Display cases fill switch, not Weapon racks (FillKindOf).
	struct CaseBounds
	{
		float min[3]{};  // OBND boundMin
		float max[3]{};  // OBND boundMax
	};
	inline constexpr float kCaseMargin = 8.0f;
	[[nodiscard]] bool IsDisplayCaseName(std::string_view a_modelOrEditorId);
	// `a_offset`: the slot's position minus the lid's; `a_angleZ`: the lid's Z angle in radians (clockwise from above).
	[[nodiscard]] bool InCaseBounds(const float (&a_offset)[3], float a_angleZ, const CaseBounds& a_bounds, float a_margin = kCaseMargin) noexcept;
	// The kind whose fill switch governs a display: a rack slot inside a display case is a case.
	[[nodiscard]] constexpr DisplayKind FillKindOf(DisplayKind a_kind, bool a_inCase) noexcept
	{
		return a_inCase && a_kind == DisplayKind::Rack ? DisplayKind::Case : a_kind;
	}

	// Uniques (DESIGN §8.4, "Which displays fill"): a display bound to specific items. Decided from the display reference
	// itself: the plugin reads the values of every property of every script bound to it (game::FindDisplays: inherited
	// properties too, form lists and arrays opened, a form from a plugin not loaded is None and so absent) and hands
	// core each form they hold, resolved through the load order. No script, property, EditorID or display name decides
	// whether a display is unique; the names only say how to fill it (the display's kind).
	struct BoundForm
	{
		FormRef  form;
		ItemType type{ ItemType::Other };  // Other: no item (a keyword, a marker, a leveled list, a spell, a reference...)
		bool     playable{ false };         // not flagged non-playable
		bool     named{ false };            // has a name the player sees (an inventory item has one)
	};
	// An item a display can expect: a playable, named weapon, armor, ammo, potion or food, ingredient, book, scroll, soul
	// gem or misc item. Never a key or a torch (a door's key or a sconce's torch in a script is no display's item) nor a
	// leveled list.
	[[nodiscard]] bool IsExpectedItem(const BoundForm& a_form) noexcept;
	// The items among `a_forms` (IsExpectedItem), each once, in order.
	[[nodiscard]] std::vector<FormRef> ExpectedItems(std::span<const BoundForm> a_forms);
	// More expected items than this is a sorting chest or a collection, not a showcase: not unique (still filled when the
	// setup uses it and its kind fills).
	inline constexpr std::size_t kUniqueItemsMax = 32;
	// Unique: an item plaque or a scripted display case (the kinds filled with what they expect: Item, Case) expecting 1 to
	// kUniqueItemsMax items. Racks, mannequins and bookshelves never are: what their scripts hold is state (the weapon on a
	// rack, a shelf's PlacedBookNN) or what they refuse (the Unofficial Patch's Forsworn staves), and they take whatever
	// fits. A rack slot inside a glass display case is a rack.
	[[nodiscard]] bool IsUniqueDisplay(DisplayKind a_kind, std::size_t a_expected) noexcept;
	[[nodiscard]] bool IsUniqueDisplay(DisplayKind a_kind, std::span<const BoundForm> a_forms);

	// Shield plaques (DESIGN §8.4): the vanilla coat-of-arms plaque is one display made of up to three rack slots, a
	// shield rack (RackType 2, WeaponRackCOAMid*) between two weapon racks (RackType 3 or Patch14COARacks,
	// WeaponRackCOALeft*/Right*). Nothing in the data links them (no linked ref, no enable parent, no shared script
	// property, form IDs not always in a row, a patch may add the side racks: the Unofficial Creation Club Patch does
	// for Bloodchill Manor); what they share is their origin: the three models are authored around one point, so the
	// three activators are placed on it. Across 3,500 placed racks of a 1,800-plugin load order the slots of one plaque
	// lie 0 to 6 units apart (Hjalmar Manor's hand-placed one), separate plaques at least 48 (stacked) and lone shield
	// racks 59 (Creation Club homes).
	// - Slots: racks of the two plaque types (IsPlaqueRack). Plain racks never join one (some dungeons place two
	//   copies of one rack on the same spot), nor does a slot inside a display case (the plugin leaves those out).
	// - Two slots within kPlaqueReach of each other are one plaque (and so on, transitively).
	// - Each slot keeps its own layout entry, keyed by its own ref (saves and templates keep working); the plaque groups
	//   them in menus, and one Auto-fill and one category set apply to all of them (each still takes only what it can
	//   hold: the shield rack shields). Its key is its shield rack (the lowest form ID without one); two shield racks on
	//   one spot (two plaques placed over each other) make two plaques, each side rack going to the shield rack nearest
	//   by form ID.
	inline constexpr float            kPlaqueReach = 16.0f;
	inline constexpr std::string_view kPlaqueName = "Shield Plaque";
	[[nodiscard]] constexpr bool IsPlaqueRack(RackType a_rack) noexcept
	{
		return a_rack == RackType::Shield || a_rack == RackType::NoDaggerOrBow;
	}
	struct PlaqueSlot
	{
		std::uint32_t id{ 0 };   // the rack's form ID (only compared)
		float         pos[3]{};  // its position
		RackType      rack{ RackType::Any };
	};
	// Per slot of `a_slots`, the key of the plaque it belongs to (0: it stands alone). A slot that is no plaque rack
	// gets 0; a plaque has at least two slots.
	[[nodiscard]] std::vector<std::uint32_t> GroupPlaques(std::span<const PlaqueSlot> a_slots);
	// The order a plaque's slots are shown in: by form ID, the shield rack between the first two others (weapon,
	// shield, weapon), as they hang.
	[[nodiscard]] std::vector<std::size_t> PlaqueOrder(std::span<const PlaqueSlot> a_slots);
	// The name a plaque goes by, from its slots' layout labels (shield rack first; "" when unlabelled) and the names
	// the game gives its slots ("Shield Rack", "Left Weapon Rack"): the first label of the player's own; else, from
	// labels that name a slot's kind and a place ("Left weapon rack (by the bed)", as the shipped templates label each
	// slot), "Shield Plaque (by the bed)"; else kPlaqueName. Labels that are just a slot's game name (written when a
	// slot was turned on) or kPlaqueName say nothing.
	[[nodiscard]] std::string PlaqueName(std::span<const std::string> a_labels, std::span<const std::string> a_gameNames);

	struct DisplaySpot
	{
		FormRef                  ref;
		DisplayKind              kind{ DisplayKind::Rack };
		RackType                 rack{ RackType::Any };  // Rack only
		std::vector<FormRef>     items;       // Item/Case: what it is made for. Rack/Mannequin/Bookshelf: preferred items
		std::vector<std::string> categories;  // Rack/Mannequin/Bookshelf: patterns it takes (empty: anything that fits)
		bool                     full{ false };  // Rack/Mannequin/Item: something is on it already. Bookshelf: no room
		std::vector<FormRef>     holds;  // Case/Bookshelf: what is inside already. Mannequin: the armor it wears
		bool                     crossbows{ false };  // Rack: its trigger has a crossbow node
		std::vector<FormRef>     refuses;  // Rack: forms its script refuses here (staves that do not fit)
		std::vector<FormRef>     set;  // Mannequin: the pieces of its chosen set (empty: it picks a set itself)
		std::uint32_t            worn{ 0 };  // Mannequin with a set: slots taken by what it wears (`holds`)
		bool                     chosen{ false };  // Mannequin: it has a chosen set (even one with no known pieces)
		bool                     only{ false };  // Rack/Mannequin/Bookshelf: takes nothing but its `items` (the layout's "only"),
		                                         // which are kept for it; with no `items` left it gets nothing
		std::int32_t             room{ 0 };  // Bookshelf: how many more books it takes (BookshelfRoom)
		bool                     reserveOnly{ false };  // Takes nothing this time, but what it is made for (Item/Case) and its "only"
		                                                // items stay kept for it: "Fill now" plans one display among the others
	};

	// A stack that may go on display: `available` copies of `item`, held by `from`.
	struct DisplayStock
	{
		ContainerRef             from;
		ItemInfo                 item;
		std::int32_t             available{ 0 };
		std::vector<std::string> categories;  // category ids the item matches (needed by spots with categories & shelves)
		std::optional<Claim>     containerClaim;  // strongest claim an active storage container has on this item (shelves yield to stronger claims)
		bool                     plaqueOnly{ false };  // pulled from an auto-managed bookshelf: only dedicated Item/Case displays may take it
	};

	struct DisplayAssignment
	{
		std::size_t  spot{ 0 };   // index into the spots
		std::size_t  stock{ 0 };  // index into the stocks
		std::int32_t count{ 1 };

		friend bool operator==(const DisplayAssignment&, const DisplayAssignment&) = default;
	};

	// A book no bookshelf took, and why (for the plugin's debug log: one line per stock and plan).
	struct ShelfMiss
	{
		std::size_t stock{ 0 };  // index into the stocks
		std::string why;         // "quest item", "a copy is on this shelf", "no room left"...; several joined by "; "
	};

	// What goes on which display. `a_shown`: base forms already on display in the home. `a_shelfMisses`: when bookshelves
	// were filled, the books among the stocks that none took, with the reason.
	[[nodiscard]] std::vector<DisplayAssignment> PlanDisplays(std::span<const DisplaySpot> a_spots, std::span<const DisplayStock> a_stocks,
		const std::set<FormRef>& a_shown, std::vector<ShelfMiss>* a_shelfMisses = nullptr);

	// Takes what goes on display out of the moves: every assignment lowers the move of its stack (same
	// stack id and holder; dropped at zero).
	void ReserveForDisplays(std::vector<Move>& a_moves, std::span<const DisplayStock> a_stocks, std::span<const DisplayAssignment> a_assignments);
}
