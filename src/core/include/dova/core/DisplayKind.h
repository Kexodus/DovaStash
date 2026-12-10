#pragma once

// Display kinds (DESIGN §8.4), shared by the layout schema (Layout.h) and the display planner (Display.h).

#include <cstdint>
#include <optional>
#include <string_view>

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

	// Which displays Deposit, Sort all and Fill now fill (DESIGN §8.4). Bits 0-4: a set of display kinds, one bit per
	// DisplayKind (1 << kind): the displays in use (in the setup, not ignored) of those kinds fill. Bit 5 (32): Uniques
	// only: every display bound to specific items (IsUniqueDisplay, Display.h) is used and filled without being in the
	// setup, and nothing else fills; the kind bits beside it are kept (Settings' switches come back when it is turned
	// off) but do not count. The global `[Sorting] iFillDisplayKinds` holds the number (0-63); a home's own
	// `"fillDisplays"` (layouts and templates) is a name below or an array of kind names (["rack", "bookshelf"]).
	enum class DisplayFill : std::uint8_t
	{
		Off = 0,                  // none
		All = 1 | 2 | 4 | 8 | 16,  // every display in use
		UniquesOnly = 32          // every item-bound display, used or not; nothing else
	};
	inline constexpr std::uint8_t kDisplayFillKinds = static_cast<std::uint8_t>(DisplayFill::All);  // the kind bits
	inline constexpr std::uint8_t kDisplayFillMask = kDisplayFillKinds | static_cast<std::uint8_t>(DisplayFill::UniquesOnly);
	// Item plaques and display cases: what the name "UniquesOnly" meant in 1.0.0 (now a set of kinds like any other).
	inline constexpr std::uint8_t kDisplayFillPlaquesAndCases = 4 | 8;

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
	// Uniques only is on (whatever kind bits are kept beside it).
	[[nodiscard]] constexpr bool IsUniquesOnly(DisplayFill a_fill) noexcept
	{
		return (static_cast<unsigned>(a_fill) & static_cast<unsigned>(DisplayFill::UniquesOnly)) != 0;
	}
	// The mode as it acts: Uniques only without the kind bits kept beside it; a set of kinds as it is.
	[[nodiscard]] constexpr DisplayFill DisplayFillMode(DisplayFill a_fill) noexcept
	{
		return IsUniquesOnly(a_fill) ? DisplayFill::UniquesOnly : DisplayFillBits(static_cast<int>(a_fill) & kDisplayFillKinds);
	}
	// The old 0-2 numbers of `[Sorting] iFillDisplays` (0 off, 1 "uniques only", 2 all). 1 was the named Uniques only
	// choice, so it becomes today's (every item-bound display, used automatically).
	[[nodiscard]] constexpr DisplayFill DisplayFillFromLegacy(int a_mode) noexcept
	{
		return a_mode <= 0 ? DisplayFill::Off : a_mode == 1 ? DisplayFill::UniquesOnly : DisplayFill::All;
	}

	// "Off", "UniquesOnly" (any value with the Uniques only bit), "All"; empty for any other set (written as an array of
	// kind names).
	[[nodiscard]] std::string_view           DisplayFillName(DisplayFill a_fill) noexcept;
	[[nodiscard]] std::optional<DisplayFill> ParseDisplayFill(std::string_view a_text);  // a name above or a kind name; case-insensitive
	// The kind bits include this kind (the set of kinds itself; Uniques only is not looked at).
	[[nodiscard]] bool DisplayFillHasKind(DisplayFill a_fill, DisplayKind a_kind) noexcept;
	// The mode fills this display, once it is in use (DisplayInUse): under Uniques only, a display bound to specific
	// items (`a_unique`, IsUniqueDisplay) and nothing else; otherwise one whose fill kind (FillKindOf: a rack slot inside
	// a display case goes by Display cases) the set includes.
	[[nodiscard]] bool DisplayFillTakes(DisplayFill a_fill, DisplayKind a_fillKind, bool a_unique) noexcept;
	// The display is in use: the setup lists it and does not ignore it, or Uniques only uses it automatically (it is
	// unique and the setup does not list it as ignored: Auto-fill off on it stays off).
	[[nodiscard]] bool DisplayInUse(DisplayFill a_fill, bool a_unique, bool a_listed, bool a_ignored) noexcept;
	// Used by Uniques only and not listed in the setup (the page and the card say "Automatic").
	[[nodiscard]] bool DisplayAutoUsed(DisplayFill a_fill, bool a_unique, bool a_listed) noexcept;
}
