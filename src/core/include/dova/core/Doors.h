#pragma once

// Doors marked to restock (DESIGN §8.7 "Marked doors", the layout's "doors", §6.3): the player picks, per door of a
// home, what taking it does about Restock. The automatic rule (Restock on leaving, Departure.h) restocks at a load
// door only when it can tell the door leads out of the home; a door into the home's own grounds before they loaded
// this session, or one between parts of the home, does nothing. A mark settles it for that door:
// - Always ("restock": true): taking the door runs the quick key's Restock, before the door moves the player, whatever
//   it leads to (out, another cell of the home, nowhere: a plain door inside the home) and whatever the setting.
// - Never ("restock": false): the automatic rule skips the door, at the door and after the move it makes.
// - Automatic (no mark, the default): the automatic rule decides, as before.
//
// In the layout: "doors": [{"ref": "Skyrim.esm|0x0001A6F5", "label": "Whiterun", "restock": true}], one entry per
// door, in any cell of the home. `label` is the door's name when it was marked (where it leads), for people reading
// the file and for the manager when the door is not in the game. Never lose data: an entry whose ref cannot be read
// is an error and kept verbatim; a door whose plugin is not loaded is kept and does nothing; a `restock` that is not
// true or false is a warning and kept verbatim (the door is then Automatic); unknown keys are kept.

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include <nlohmann/json.hpp>

#include "dova/core/Departure.h"
#include "dova/core/Diagnostics.h"
#include "dova/core/FormRef.h"

namespace dova::core
{
	enum class DoorRestock : std::uint8_t
	{
		Auto,    // no mark: Restock on leaving ([Sorting] bRestockOnLeave) decides
		Always,  // "restock": true: Restock whenever the player takes this door
		Never    // "restock": false: never because of this door
	};

	// "auto", "always", "never": the page's values (and the log's).
	[[nodiscard]] std::string_view           DoorRestockName(DoorRestock a_mark) noexcept;
	[[nodiscard]] std::optional<DoorRestock> ParseDoorRestock(std::string_view a_name) noexcept;

	struct DoorMark
	{
		FormRef        ref;  // the door reference (a REFR whose base is a DOOR)
		std::string    label;
		DoorRestock    restock{ DoorRestock::Auto };
		std::string    note;  // for people reading the file
		nlohmann::json extra = nlohmann::json::object();  // unknown keys (and a `restock` of the wrong type), kept
	};

	// Reads "doors" (an array of entries; a single entry is accepted). Bad entries go to `a_unparsed` (kept verbatim);
	// a second entry for the same door is a warning and kept verbatim too (the first one counts). False, with an error,
	// when the value is not a list at all (the caller keeps it verbatim).
	bool ParseDoorMarks(const nlohmann::json& a_value, std::string_view a_source, std::vector<DoorMark>& a_out, nlohmann::json& a_unparsed,
		Diagnostics& a_diags);
	// ref, label, restock (only when marked), note, then unknown keys; the unparsed entries last.
	[[nodiscard]] nlohmann::ordered_json DoorMarksToJson(std::span<const DoorMark> a_doors, const nlohmann::json& a_unparsed);

	[[nodiscard]] const DoorMark* FindDoorMark(std::span<const DoorMark> a_doors, const FormRef& a_door);
	// The door's mark; Auto when it is not listed.
	[[nodiscard]] DoorRestock DoorRestockOf(std::span<const DoorMark> a_doors, const FormRef& a_door);
	// Marks the door (Auto takes the mark off: the entry goes unless a note or unknown keys of it are left). `a_label`
	// replaces the entry's label when not empty. Returns whether the list changed.
	bool SetDoorMark(std::vector<DoorMark>& a_doors, const FormRef& a_door, DoorRestock a_mark, std::string_view a_label);
	// A template applied over the player's setup (Template.h ApplyTemplate): the template's doors, the player's entry
	// replacing the template's for a door both list (the player's mark wins), then the doors only the player lists.
	[[nodiscard]] std::vector<DoorMark> MergeDoorMarks(std::span<const DoorMark> a_template, std::span<const DoorMark> a_player);

	// --- What taking a door does (the plugin's activate-event path) ---------------------------------------------

	// A door the player takes in a set-up home.
	struct DoorUse
	{
		DoorRestock mark{ DoorRestock::Auto };
		bool        loadDoor{ false };       // it has a teleport: it leads to another cell
		bool        locked{ false };         // the player is not going through (yet): lockpicking or a key
		bool        restockOnLeave{ true };  // [Sorting] bRestockOnLeave
		bool        visited{ true };         // DepartureWatch: the player has really been in this home
		DoorExit    exit{ DoorExit::Unknown };  // where a load door leads (JudgeDoorExit)
	};

	struct DoorDecision
	{
		bool             restock{ false };
		std::string_view why;  // for the debug log, after "Door <door> in <home> ": "is marked Restock when used", "may stay in the home", ...
	};

	// A locked door never restocks. Always restocks and Never does not, whatever the rest says; Automatic restocks a
	// load door that leads out of a home the player really visited, while Restock on leaving is on.
	[[nodiscard]] DoorDecision DecideDoorRestock(const DoorUse& a_use) noexcept;

	// The cell change after the player went through a door of the home they left (Controller::CheckDeparture): the
	// automatic restock from what is still in reach runs only after an unmarked door. Always restocked at the door,
	// with everything in reach; Never means none.
	[[nodiscard]] bool RestockAfterDoor(DoorRestock a_doorTaken) noexcept;
}
