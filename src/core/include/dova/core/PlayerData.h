#pragma once

// Where the player's own data lives, and how it got there (DESIGN §6.6). Pure rules; the plugin's Store does the I/O.
//
// Everything Dova Stash writes for the player (layouts, Save as template, filters, saved outfits, keep defaults) lives in
// the player data folder: <log folder>/DovaStash, that is Documents/My Games/<edition>/SKSE/DovaStash. MO2 does not
// virtualise Documents, so clearing its overwrite folder or reinstalling the mod loses none of it. Before, the same files
// lived under Data/SKSE/Plugins/DovaStash (the "legacy" folder, in overwrite under MO2), with a copy of each layout,
// Filters.json and Outfits.json in Documents/.../DovaStash/Backups. Those are read once at game start and brought over
// (DecideMigration); nothing under Data is changed or deleted.
//
// History: "<file>.<YYYYMMDD-HHMMSS>[-n].bak" next to the file (the stamp says when it went to history), one set per
// file, the newest kHistoryKept kept, never two alike in a row. A file that is gone (Reset home) keeps its history for
// kRemovedHistoryDays, so the reset can be undone, then the history goes too (ExpiredHistory).

#include <cstdint>
#include <filesystem>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "dova/core/FormRef.h"

namespace dova::core
{
	inline constexpr std::string_view kPlayerDataFolder = "DovaStash";      // under the log folder
	inline constexpr std::string_view kLegacyBackupsFolder = "Backups";     // the copies kept before, in the player data folder
	inline constexpr std::string_view kMigrationFileName = "Migration.json";  // which legacy files were brought over
	inline constexpr std::size_t      kHistoryKept = 5;
	inline constexpr int              kRemovedHistoryDays = 30;

	// The player data folder: <a_logDir>/DovaStash, or `a_legacyDir` (everything stays where it was) when the log folder
	// is unknown (no Documents).
	[[nodiscard]] std::filesystem::path PlayerDataDir(const std::optional<std::filesystem::path>& a_logDir, const std::filesystem::path& a_legacyDir);

	// --- history ----------------------------------------------------------------------------------------------------

	struct HistoryKey
	{
		std::string stamp;  // "YYYYMMDD-HHMMSS": when the entry went to history
		int         n{ 0 };  // "-n" of entries made within the same second
		auto operator<=>(const HistoryKey&) const = default;
	};

	// `a_name` is a history entry of `a_file` ("<a_file>.<stamp>[-n].bak", the file name compared exactly).
	[[nodiscard]] std::optional<HistoryKey> ParseHistoryName(std::string_view a_file, std::string_view a_name);
	// The file a history entry belongs to ("Filters.json" for "Filters.json.20261210-101500.bak"), or nullopt.
	[[nodiscard]] std::optional<std::string> HistoryFileOf(std::string_view a_name);
	// The history of `a_file` among `a_names` (a folder listing), oldest first.
	[[nodiscard]] std::vector<std::string> HistoryOf(std::string_view a_file, std::span<const std::string> a_names);
	// The entries to delete so that `a_keep` remain (the oldest go first).
	[[nodiscard]] std::vector<std::string> HistoryToPrune(std::string_view a_file, std::span<const std::string> a_names, std::size_t a_keep);
	// Every history entry in `a_names` whose file is gone (not in `a_names`) and whose newest entry went to history before
	// `a_cutoff` (a stamp): the history of a home reset (or a template removed) more than kRemovedHistoryDays ago.
	[[nodiscard]] std::vector<std::string> ExpiredHistory(std::span<const std::string> a_names, std::string_view a_cutoff);
	// "YYYYMMDD-HHMMSS" `a_days` calendar days before `a_stamp` (same time of day); `a_stamp` unchanged when it is no stamp.
	[[nodiscard]] std::string StampDaysBefore(std::string_view a_stamp, int a_days);

	// --- migration from the legacy folder ---------------------------------------------------------------------------

	// Which legacy copy of a file to bring over. Times are file write times (any one clock).
	struct LegacyFiles
	{
		std::optional<std::int64_t> data;              // Data/SKSE/Plugins/DovaStash/<file>
		bool                        dataHistory{ false };  // Data has "<file>.<stamp>.bak" entries
		std::optional<std::int64_t> backups;           // Documents/.../DovaStash/Backups/<file>
	};
	enum class LegacySource : std::uint8_t
	{
		None,
		Data,
		Backups
	};
	// The newer of the two. Without the Data file, the Backups copy only when Data has no history of it either: a file
	// gone from Data with its .bak still there was reset by the player (the old Reset home renamed it to a .bak), while
	// one gone with its history too was lost (MO2's overwrite folder cleared): that is the copy to bring back.
	[[nodiscard]] LegacySource PickLegacySource(const LegacyFiles& a_files);

	struct MigrationState
	{
		std::optional<std::int64_t> legacy;         // the legacy file's write time (nullopt: there is none)
		std::optional<std::int64_t> recorded;       // its write time when it was last looked at (Migration.json)
		std::optional<std::int64_t> primary;        // the file in the player data folder
		std::optional<std::int64_t> newestHistory;  // the newest entry of its history (the time its content was saved)
	};
	enum class MigrationStep : std::uint8_t
	{
		Keep,             // nothing to bring over
		Copy,             // the legacy file becomes the file
		CopyOverPrimary   // the same, after the file there goes to history (the legacy file is newer: an older DLL wrote it)
	};
	// A legacy file is brought over once, and again only when it changed since and is newer than anything the player
	// data folder holds for it (file or history). So a file the player reset or deleted in the player data folder is
	// never brought back by the old copy under Data, and nothing newer is ever replaced.
	[[nodiscard]] MigrationStep DecideMigration(const MigrationState& a_state);

	// Migration.json: legacy file ("Data/Layouts/x.json", "Backups/x.json") -> its write time when it was looked at.
	using MigrationRecord = std::map<std::string, std::int64_t>;
	// Unreadable text reads as an empty record (everything is looked at again; DecideMigration still never replaces newer).
	[[nodiscard]] MigrationRecord ParseMigrationRecord(std::string_view a_text);
	[[nodiscard]] std::string     SerializeMigrationRecord(const MigrationRecord& a_record);

	// One character's last known area for each usable storage reference. Used for status and manual recovery only.
	using ContainerHistory = std::map<FormRef, FormRef>;
	[[nodiscard]] std::optional<ContainerHistory> ParseContainerHistory(std::string_view a_text);
	[[nodiscard]] std::string SerializeContainerHistory(const ContainerHistory& a_history);
}
