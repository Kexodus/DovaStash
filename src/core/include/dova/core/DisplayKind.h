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

	// Which displays Deposit, Sort all and Fill now fill (DESIGN §8.4): a set of display kinds, one bit per
	// DisplayKind (1 << kind). The global `[Sorting] iFillDisplayKinds` holds the bits; a home's own
	// `"fillDisplays"` (layouts and templates) is a name below or an array of kind names (["rack", "bookshelf"]).
	enum class DisplayFill : std::uint8_t
	{
		Off = 0,                // none
		UniquesOnly = 4 | 8,    // only the displays made for their own items: item plaques and display cases
		All = 1 | 2 | 4 | 8 | 16  // every display in use
	};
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
	// The old 0-2 numbers of `[Sorting] iFillDisplays` (0 off, 1 uniques only, 2 all).
	[[nodiscard]] constexpr DisplayFill DisplayFillFromLegacy(int a_mode) noexcept
	{
		return a_mode <= 0 ? DisplayFill::Off : a_mode == 1 ? DisplayFill::UniquesOnly : DisplayFill::All;
	}

	// "Off", "UniquesOnly", "All"; empty for any other set (written as an array of kind names).
	[[nodiscard]] std::string_view           DisplayFillName(DisplayFill a_fill) noexcept;
	[[nodiscard]] std::optional<DisplayFill> ParseDisplayFill(std::string_view a_text);  // a name above or a kind name; case-insensitive
	// The set fills this kind of display.
	[[nodiscard]] bool DisplayFillTakes(DisplayFill a_fill, DisplayKind a_kind) noexcept;
}
