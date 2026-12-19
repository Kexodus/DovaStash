#pragma once

// FormRef <-> game form conversion (DESIGN §6.1) and small form helpers.
//
// Identity is derived from the form id's load-order byte(s), not from TESForm::GetFile(0): the file
// that *owns* the id is the one whose index is encoded in it (this also gives the right answer for
// records injected into another plugin's id space). Dynamic forms (0xFF......) have no FormRef and are
// never persisted.
//
// All functions are main-thread only and require InitFormUtil() (called at kDataLoaded; the load
// order cannot change afterwards).

namespace dova::game
{
	inline constexpr RE::FormID kPlayerRefID = 0x00000014;
	inline constexpr RE::FormID kPlayerBaseID = 0x00000007;
	inline constexpr RE::FormID kPlayerFactionID = 0x00000DB1;

	// Builds the compile-index -> file tables and the loaded plugin list. Logs the plugin counts.
	void InitFormUtil();
	[[nodiscard]] bool IsFormUtilReady() noexcept;

	// nullopt for null, dynamic (0xFF) forms, or ids whose file cannot be found.
	[[nodiscard]] std::optional<core::FormRef> ToFormRef(const RE::TESForm* a_form);

	// Case-insensitive plugin match. nullptr when the plugin is not loaded or the id does not exist.
	[[nodiscard]] RE::TESForm*       LookupForm(const core::FormRef& a_ref);
	// The runtime form id `a_ref` stands for, whether or not the form is in memory (an exterior cell that is
	// not loaded). nullopt when the plugin is not loaded or the id is not addressable in it.
	[[nodiscard]] std::optional<RE::FormID> FormIdOf(const core::FormRef& a_ref);
	[[nodiscard]] RE::TESObjectREFR* LookupRef(const core::FormRef& a_ref);

	// Names of every loaded plugin (full + light), in load order, original spelling.
	[[nodiscard]] const std::vector<std::string>& LoadedPlugins();

	[[nodiscard]] RE::PlayerCharacter* Player();

	// "Iron Sword [Skyrim.esm|0x00012EB7]" (or "[dynamic 0xFF000801]") — for logs.
	[[nodiscard]] std::string Describe(const RE::TESForm* a_form);
	// Display name of a reference ("Chest"), falling back to the base object's name / editor id.
	[[nodiscard]] std::string RefName(RE::TESObjectREFR* a_ref);
 // The base object's name (else its EditorID), ignoring a custom name on the reference.
 [[nodiscard]] std::string BaseName(RE::TESObjectREFR* a_ref);
	// Gives a reference a name of its own (ExtraTextDisplayData), or takes it away (empty: its base object's name again).
	// The fallback for showing the layout's names where hooks::refnames has no detour (VR): it marks nothing for the save
	// (the name is put back from the layout whenever the home loads). The game interns names case-insensitively, so the
	// old name is dropped before the new one is made: "master" -> "Master" takes. Returns the name the reference shows
	// afterwards; it differs from `a_name` only when the game kept another spelling, because something else holds it.
	std::string SetRefName(RE::TESObjectREFR* a_ref, std::string_view a_name);
	// The name a player (or a script's SetDisplayName) gave the reference itself, kept in the save: its
	// ExtraTextDisplayData set as a custom name, not a quest alias's. "" for none.
	[[nodiscard]] std::string SavedRefName(RE::TESObjectREFR* a_ref);
	// Takes that name off the reference (a quest alias's text stays). True if there was one.
	bool ClearSavedRefName(RE::TESObjectREFR* a_ref);
	// Human-readable name for a display ("Weapon Rack", "Mannequin"), never a raw hex FormID.
	[[nodiscard]] std::string DisplayName(RE::TESObjectREFR* a_ref, std::optional<core::DisplayKind> a_kind = std::nullopt);
	// Cell display name, falling back to its editor id.
	[[nodiscard]] std::string CellName(RE::TESObjectCELL* a_cell);

	// A placed door (its base is a DOOR): load doors and plain ones (DESIGN §8.7, marked doors).
	[[nodiscard]] bool IsDoor(RE::TESObjectREFR* a_ref);
	// The door a load door leads to (its teleport's linked door); null for a plain door.
	[[nodiscard]] RE::NiPointer<RE::TESObjectREFR> LinkedDoor(RE::TESObjectREFR* a_door);
	// A load door the player is looking at within `a_reach` (covers auto-load exits like cave/waterfall portals whose
	// trigger never triggers SKSE's crosshair event). nullptr if none is in front of the camera.
	[[nodiscard]] RE::TESObjectREFR* DoorInView(RE::TESObjectCELL* a_cell, float a_reach);

	// Resolves a reference handle value (as stored from events) to a live reference.
	[[nodiscard]] RE::NiPointer<RE::TESObjectREFR> RefFromHandle(RE::RefHandle a_handle);
}
