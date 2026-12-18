#pragma once

// Display kinds (DESIGN §8.4), shared by the layout schema (Layout.h) and the display planner (Display.h).

#include <cstdint>
#include <optional>
#include <string_view>
#include <vector>

namespace dova::core
{
	enum class DisplayKind : std::uint8_t
	{
		Rack,       // vanilla weapon rack, shield plaque or dagger display (WeaponRackActivateSCRIPT)
		Mannequin,  // an actor that wears the armor put into its inventory (MannequinActivatorSCRIPT)
		Item,       // a plaque made for one item: activating it with the item takes it and shows a model
		Case,       // a scripted container that shows models of the items it is made for
		Bookshelf   // a container whose script shows the books put in on its book markers (PlayerBookShelfContainerScript)
	};

	// Which items a vanilla rack takes (WeaponRackActivateSCRIPT.RackType; Patch14COARacks counts as 3).
	enum class RackType : std::uint8_t
	{
		Any = 1,            // every weapon, no shields (crossbows only where the trigger has a crossbow node)
		Shield = 2,         // shields only
		NoDaggerOrBow = 3,  // no daggers, bows or crossbows (coat-of-arms racks)
		Dagger = 4,         // daggers only
		LargeCase = 5       // the Unofficial Patch's large display case: takes what Any takes; the long staves
		                    // its script turns away are refused by the plugin (they need the staff's 3D)
	};

	[[nodiscard]] std::string_view           DisplayKindName(DisplayKind a_kind) noexcept;  // "rack", "mannequin", "item", "case", "bookshelf"
	[[nodiscard]] std::optional<DisplayKind> ParseDisplayKind(std::string_view a_text);      // case-insensitive

	// Which displays Deposit, Sort all and Fill now fill (DESIGN §8.4): one switch per kind of display, and every display goes
	// by exactly one of them (FillSwitchOf). On: Dova Stash fills those displays. Off: it leaves them as the player dresses
	// them. Bits 0-4, one per DisplayKind (1 << kind): weapon racks (and shield plaques), mannequins, item plaques and
	// display cases that are not made for specific items, and bookshelves; a rack slot inside a glass display case goes by
	// Display cases (FillKindOf). Bit 5 (32), Uniques: the displays made for specific items (IsUniqueDisplay: an item
	// plaque or a scripted case whose script names 1 to 32 items). A unique is used in every home without being in the
	// setup (Auto-fill off on its card keeps it off); the other kinds fill the displays the setup uses.
	// The global `[Sorting] iAutoFillDisplays` holds the number (0-63); a home's own `"autoFill"` (layouts and templates) is
	// "All", "Off" or an array of switch names (["unique", "rack", "bookshelf"]). Learned displays (hand-placed,
	// DisplayRoleOf) follow none of the switches.
	enum class DisplayFill : std::uint8_t
	{
		Off = 0,
		Uniques = 32,              // the displays made for specific items
		All = 1 | 2 | 4 | 8 | 16 | 32  // every switch on
	};
	inline constexpr std::uint8_t kDisplayFillKinds = 1 | 2 | 4 | 8 | 16;  // the generic kinds' bits
	inline constexpr std::uint8_t kDisplayFillMask = static_cast<std::uint8_t>(DisplayFill::All);

	[[nodiscard]] constexpr DisplayFill DisplayFillOf(DisplayKind a_kind) noexcept
	{
		return static_cast<DisplayFill>(1u << static_cast<unsigned>(a_kind));
	}
	[[nodiscard]] constexpr DisplayFill DisplayFillBits(int a_bits) noexcept
	{
		return static_cast<DisplayFill>(static_cast<unsigned>(a_bits) & kDisplayFillMask);
	}
	[[nodiscard]] constexpr DisplayFill operator|(DisplayFill a_l, DisplayFill a_r) noexcept
	{
		return static_cast<DisplayFill>(static_cast<unsigned>(a_l) | static_cast<unsigned>(a_r));
	}
	// `a_switches` (one switch or several) are all on in `a_fill`.
	[[nodiscard]] constexpr bool DisplayFillHas(DisplayFill a_fill, DisplayFill a_switches) noexcept
	{
		return (static_cast<unsigned>(a_fill) & static_cast<unsigned>(a_switches)) == static_cast<unsigned>(a_switches);
	}
	// The one switch a display goes by: Uniques for a display made for specific items (`a_unique`, IsUniqueDisplay), else
	// its fill kind's (FillKindOf: a rack slot inside a display case is a case).
	[[nodiscard]] constexpr DisplayFill FillSwitchOf(DisplayKind a_fillKind, bool a_unique) noexcept
	{
		return a_unique ? DisplayFill::Uniques : DisplayFillOf(a_fillKind);
	}

	// Migration (DESIGN §8.4, "Which displays fill"). Before Uniques was a switch of its own, bit 5 was "Uniques only", a
	// mode over the kinds (every unique used and filled, nothing else; the kind bits beside it kept for when it was turned
	// off), and the item plaque and display case bits covered the uniques too. `[Sorting] iFillDisplayKinds` and a home's
	// `"fillDisplays"` hold that older number:
	// - with Uniques only: Uniques alone (what it did);
	// - else the same kinds, and Uniques on only when both Item plaques and Display cases were (every unique filled before;
	//   with one of them off some were not, and a switch off never moves anything).
	[[nodiscard]] constexpr DisplayFill DisplayFillFromKinds(int a_old) noexcept
	{
		if (static_cast<unsigned>(a_old) & 32u) {
			return DisplayFill::Uniques;
		}
		const unsigned kinds = static_cast<unsigned>(a_old) & kDisplayFillKinds;
		return static_cast<DisplayFill>(kinds | ((kinds & (4u | 8u)) == (4u | 8u) ? 32u : 0u));
	}
	// The 0-2 numbers of `[Sorting] iFillDisplays`, before that (0 off, 1 "uniques only", 2 all).
	[[nodiscard]] constexpr DisplayFill DisplayFillFromLegacy(int a_mode) noexcept
	{
		return a_mode <= 0 ? DisplayFill::Off : a_mode == 1 ? DisplayFill::Uniques : DisplayFill::All;
	}

	// "Off", "All"; empty for any other set (written as an array of switch names).
	[[nodiscard]] std::string_view DisplayFillName(DisplayFill a_fill) noexcept;
	// A switch's name in a home's "autoFill": a kind's name (DisplayKindName) or "unique".
	inline constexpr std::string_view kUniqueSwitchName = "unique";
	// "All", "Off", or one switch's name; case-insensitive.
	[[nodiscard]] std::optional<DisplayFill> ParseDisplayFill(std::string_view a_text);
	// The switches of `a_fill` by name, in bit order ("rack" ... "bookshelf", "unique").
	[[nodiscard]] std::vector<std::string_view> DisplayFillSwitchNames(DisplayFill a_fill);
	// The generic kind's switch is on.
	[[nodiscard]] bool DisplayFillHasKind(DisplayFill a_fill, DisplayKind a_kind) noexcept;
	// The setting fills this display once it is in use (DisplayInUse): its one switch (FillSwitchOf) is on.
	[[nodiscard]] bool DisplayFillTakes(DisplayFill a_fill, DisplayKind a_fillKind, bool a_unique) noexcept;
	// The display is in use: the setup lists it and does not ignore it, or it is not listed and its switch
	// (FillSwitchOf) is on. An entry turned off on its card (ignored) stays off.
	[[nodiscard]] bool DisplayInUse(DisplayFill a_fill, DisplayKind a_fillKind, bool a_unique, bool a_listed, bool a_ignored) noexcept;
	// Used automatically by its enabled switch without a setup entry.
	[[nodiscard]] bool DisplayAutoUsed(DisplayFill a_fill, DisplayKind a_fillKind, bool a_unique, bool a_listed) noexcept;

	// What Deposit, Sort all and Fill now do with one display (DESIGN §8.4).
	enum class DisplayRole : std::uint8_t
	{
		Leave,    // not planned at all: it takes nothing and keeps nothing for itself
		Reserve,  // planned as DisplaySpot::reserveOnly: it takes nothing, but what it is made for and its own items stay its
		Fill      // planned: it takes what fits
	};
	// How the setup lists a display.
	struct DisplayUse
	{
		bool listed{ false };   // the layout has an entry for it
		bool ignored{ false };  // that entry is turned off (Auto-fill off)
		bool learned{ false };  // that entry is learned (DisplayBinding::learned: the player placed what it holds)
		bool putBack{ false };  // a learned entry waiting to be put back (DisplayBinding::putBack: brought by a template)
	};
	// - Turned off: Leave.
	// - Learned: follows none of the auto-fill switches (`a_fill`), and puts back nothing but its learned items
	//   (LearnedTakes): Fill unless its kind is set to Fill now only (`a_manual`), in which case it reserves its
	//   learned items until `putBack` or the player asks (`a_asked`: Put back on its card).
	// - Not in use (DisplayInUse): Leave.
	// - Enabled and in use: Fill unless the kind is set to Fill now only. Those displays still reserve their
	//   specific items during a sort. Asking never bypasses a disabled kind.
	[[nodiscard]] DisplayRole DisplayRoleOf(DisplayFill a_fill, DisplayKind a_fillKind, bool a_unique, const DisplayUse& a_use,
		bool a_asked = false, DisplayFill a_manual = DisplayFill::Off) noexcept;
}
