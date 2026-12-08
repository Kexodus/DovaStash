#pragma once

// Text the models put into their snapshots (PanelModel, DisplaysModel), kept in one place so it can be translated
// later. The Prisma UI page (dist/Data/PrismaUI/views/DovaStash/app.js) holds its own words. Strings with "{}" are
// std::format patterns (positional arguments in the order documented).
//
// Words: the game's US English, in players' words ("setup", not "layout"); status words are lower case ("full").

namespace dova::ui::panel::text
{
	inline constexpr auto kNotLoadedSuffix = " (not loaded)";  // after a form reference whose plugin is missing
	inline constexpr auto kRuntimeAE = "Skyrim AE";
	inline constexpr auto kRuntimeSE = "Skyrim SE";
	inline constexpr auto kRuntimeVR = "Skyrim VR";
	inline constexpr auto kRuntimeOther = "Skyrim";
	inline constexpr auto kNotAHome = "not a player home";  // the reason when the game gives none
	// Why a container row is unavailable when its reference is not in memory.
	inline constexpr auto kRefNotInMemory = "not loaded here (another area, or plugin missing)";
	inline constexpr auto kRefNotFound = "reference not found (plugin missing?)";
	inline constexpr auto kAuto = "Auto";

	inline constexpr std::string_view kHeaderBasedOnName = "{} v{}";  // template name, version

	// A category pattern reads as its name.
	inline constexpr auto             kEverything = "Everything";
	inline constexpr std::string_view kAllOf = "All {}";  // category name
	inline constexpr auto             kFiltersGroup = "Filters";  // the player filters that name no group (DESIGN §7.3)

	// Why a learned destination is no longer used (ForgetStaleLearned).
	inline constexpr auto kStaleMaster = "the master";
	inline constexpr auto kStaleNotInSetup = "not set up";
	inline constexpr auto kStaleIgnored = "ignored";
	inline constexpr auto kStaleNotLoaded = "not loaded (plugin missing?)";

	// Displays (DisplaysModel).
	inline constexpr auto kDispKindRack = "Rack";
	inline constexpr auto kDispKindMannequin = "Mannequin";
	inline constexpr auto kDispKindItem = "Plaque";
	inline constexpr auto kDispKindCase = "Display case";
	inline constexpr auto kDispKindBookshelf = "Bookshelf";
	// The plurals, lower case, in sentences ("Use all 3 bookshelves...").
	inline constexpr auto             kDispKindRacks = "racks";
	inline constexpr auto             kDispKindMannequins = "mannequins";
	inline constexpr auto             kDispKindPlaques = "plaques";
	inline constexpr auto             kDispKindCases = "display cases";
	inline constexpr auto             kDispKindBookshelves = "bookshelves";
	inline constexpr auto             kDispAnyWeapon = "any weapon";
	inline constexpr auto             kDispAnyWeaponOrShield = "any weapon or shield";  // a shield plaque's slots
	inline constexpr auto             kDispAnyArmor = "any armor";
	inline constexpr std::string_view kDispSet = "set: {}";
	inline constexpr std::string_view kDispPrefers = "prefers {}";
	inline constexpr std::string_view kDispOnly = "only {}";
	inline constexpr auto             kDispFull = "full";
	inline constexpr auto             kDispEmpty = "empty";
}
