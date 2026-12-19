// The player's data outside Data (DESIGN §6.6, dova/core/PlayerData.h): where it lives, its history, and how the files
// kept under Data before are brought over without undoing a reset or replacing anything newer.

#include <catch2/catch_test_macros.hpp>

#include <dova/core/PlayerData.h>

using namespace dova::core;

TEST_CASE("Container history remembers the placed reference and its area across load orders", "[playerdata][containers]")
{
	const FormRef safe{ "HearthFires.esm", 0x80F0 };
	const FormRef hall{ "HearthFires.esm", 0x2FEC };
	const auto history = ParseContainerHistory(SerializeContainerHistory({ { safe, hall } }));
	REQUIRE(history);
	CHECK(history->at(FormRef{ "hearthfires.esm", 0x80F0 }) == hall);
	CHECK_FALSE(history->contains(FormRef{ "Other.esp", 0x80F0 }));
	CHECK_FALSE(history->contains(FormRef{ "HearthFires.esm", 0x5129 }));
	CHECK(ParseContainerHistory(SerializeContainerHistory({}))->empty());
	CHECK_FALSE(ParseContainerHistory("{"));
	CHECK_FALSE(ParseContainerHistory(R"({"containers":{"HearthFires.esm|0x80F0":null}})"));
	CHECK_FALSE(ParseContainerHistory(R"({"containers":{"bad":"HearthFires.esm|0x2FEC"}})"));
}

TEST_CASE("PlayerData: the folder is the log folder's DovaStash, else the legacy Data folder", "[playerdata]")
{
	const std::filesystem::path legacy = "Data/SKSE/Plugins/DovaStash";
	const std::filesystem::path logDir = "C:/Users/x/Documents/My Games/Skyrim Special Edition/SKSE";
	CHECK(PlayerDataDir(logDir, legacy) == logDir / "DovaStash");
	CHECK(PlayerDataDir(std::filesystem::path{ "D:/My Games/Skyrim VR/SKSE" }, legacy) == std::filesystem::path{ "D:/My Games/Skyrim VR/SKSE/DovaStash" });
	CHECK(PlayerDataDir(std::nullopt, legacy) == legacy);  // no Documents: everything stays where it was
	CHECK(PlayerDataDir(std::filesystem::path{}, legacy) == legacy);
}

TEST_CASE("PlayerData: history names belong to their file only", "[playerdata]")
{
	const std::string file = "Skyrim.esm_000165A8.json";
	CHECK(ParseHistoryName(file, file + ".20261210-101500.bak") == HistoryKey{ "20261210-101500", 0 });
	CHECK(ParseHistoryName(file, file + ".20261210-101500-3.bak") == HistoryKey{ "20261210-101500", 3 });
	CHECK_FALSE(ParseHistoryName(file, file));
	CHECK_FALSE(ParseHistoryName(file, file + ".bak"));                       // a hand-made .bak is never pruned
	CHECK_FALSE(ParseHistoryName(file, file + ".tmp"));
	CHECK_FALSE(ParseHistoryName(file, file + ".2026121-101500.bak"));
	CHECK_FALSE(ParseHistoryName(file, file + ".20261210-101500-.bak"));
	CHECK_FALSE(ParseHistoryName(file, file + ".20261210-101500x.bak"));
	CHECK_FALSE(ParseHistoryName(file, "Skyrim.esm_000165A80.json.20261210-101500.bak"));  // another file
	CHECK_FALSE(ParseHistoryName("Filters.json", "Outfits.json.20261210-101500.bak"));

	CHECK(HistoryFileOf(file + ".20261210-101500.bak") == file);
	CHECK(HistoryFileOf(file + ".20261210-101500-12.bak") == file);
	CHECK(HistoryFileOf("AutoTest Breezehome.json.20261210-101500.bak") == "AutoTest Breezehome.json");
	CHECK_FALSE(HistoryFileOf(file));
	CHECK_FALSE(HistoryFileOf(file + ".bak"));
	CHECK_FALSE(HistoryFileOf(".20261210-101500.bak"));
	CHECK_FALSE(HistoryFileOf("x.json.20261210-10150.bak"));
}

TEST_CASE("PlayerData: history is ordered by stamp, then by the same-second suffix; the oldest are pruned", "[playerdata]")
{
	const std::string              file = "Filters.json";
	const std::vector<std::string> names{
		"Filters.json",
		"Filters.json.20261210-101500-1.bak",
		"Filters.json.20261209-090000.bak",
		"Filters.json.20261210-101500.bak",
		"Filters.json.20261210-101500-10.bak",
		"Filters.json.20261210-101500-2.bak",
		"Outfits.json.20260101-000000.bak",
		"Filters.json.bak",
	};
	const auto history = HistoryOf(file, names);
	REQUIRE(history.size() == 5);
	CHECK(history[0] == "Filters.json.20261209-090000.bak");
	CHECK(history[1] == "Filters.json.20261210-101500.bak");
	CHECK(history[2] == "Filters.json.20261210-101500-1.bak");
	CHECK(history[3] == "Filters.json.20261210-101500-2.bak");
	CHECK(history[4] == "Filters.json.20261210-101500-10.bak");  // numerically, not as text

	CHECK(HistoryToPrune(file, names, 5).empty());
	CHECK(HistoryToPrune(file, names, 3) == std::vector<std::string>{ "Filters.json.20261209-090000.bak", "Filters.json.20261210-101500.bak" });
	CHECK(HistoryToPrune(file, names, 0).size() == 5);
}

TEST_CASE("PlayerData: a removed file's history expires after the grace period, a kept file's never", "[playerdata]")
{
	CHECK(StampDaysBefore("20261210-101500", 30) == "20261110-101500");
	CHECK(StampDaysBefore("20260301-000000", 1) == "20260228-000000");
	CHECK(StampDaysBefore("20280301-235959", 1) == "20280229-235959");  // leap year
	CHECK(StampDaysBefore("20270115-080000", 30) == "20261216-080000");
	CHECK(StampDaysBefore("not a stamp", 30) == "not a stamp");

	const std::string              cutoff = StampDaysBefore("20261210-120000", kRemovedHistoryDays);
	const std::vector<std::string> names{
		// Breezehome: still set up, old history stays (pruned only by count)
		"Skyrim.esm_000165A8.json",
		"Skyrim.esm_000165A8.json.20250101-000000.bak",
		// Honeyside: reset two months ago
		"Skyrim.esm_00016BDF.json.20261001-090000.bak",
		"Skyrim.esm_00016BDF.json.20261005-090000-1.bak",
		// Hjerim: reset last week; an old entry goes with the newer one only when the whole set expires
		"Skyrim.esm_00016783.json.20260101-000000.bak",
		"Skyrim.esm_00016783.json.20261203-090000.bak",
		"notes.txt",
	};
	const auto expired = ExpiredHistory(names, cutoff);
	CHECK(expired == std::vector<std::string>{ "Skyrim.esm_00016BDF.json.20261001-090000.bak", "Skyrim.esm_00016BDF.json.20261005-090000-1.bak" });

	// Case-insensitive filename matching on Windows: a plugin casing change must never orphan or expire live backups.
	const std::vector<std::string> mixedCase{
		"MyHome.esp_00001234.json",
		"myhome.esp_00001234.json.20250101-000000.bak",
	};
	CHECK(HistoryOf("myhome.esp_00001234.json", mixedCase) == std::vector<std::string>{ "myhome.esp_00001234.json.20250101-000000.bak" });
	CHECK(HistoryOf("MyHome.esp_00001234.json", mixedCase) == std::vector<std::string>{ "myhome.esp_00001234.json.20250101-000000.bak" });
	CHECK(ExpiredHistory(mixedCase, cutoff).empty());
}

TEST_CASE("PlayerData: which legacy copy to bring over", "[playerdata]")
{
	using enum LegacySource;
	CHECK(PickLegacySource({}) == None);
	CHECK(PickLegacySource({ .data = 100 }) == Data);
	CHECK(PickLegacySource({ .data = 100, .backups = 90 }) == Data);
	CHECK(PickLegacySource({ .data = 100, .backups = 100 }) == Data);
	CHECK(PickLegacySource({ .data = 100, .backups = 110 }) == Backups);  // the Data write had failed, the copy is newer
	// MO2's overwrite folder was cleared: the layout and its .bak files are gone, the copy in Documents is the setup.
	CHECK(PickLegacySource({ .backups = 90 }) == Backups);
	// The player reset the home with the old DLL (the layout became a .bak): never brought back.
	CHECK(PickLegacySource({ .dataHistory = true, .backups = 90 }) == None);
	CHECK(PickLegacySource({ .data = 100, .dataHistory = true }) == Data);
}

TEST_CASE("PlayerData: migration brings a file over once and never replaces anything newer", "[playerdata]")
{
	using enum MigrationStep;
	// First start: the file only exists under Data.
	CHECK(DecideMigration({ .legacy = 100 }) == Copy);
	// Nothing under Data.
	CHECK(DecideMigration({ .primary = 100 }) == Keep);
	CHECK(DecideMigration({}) == Keep);
	// Brought over before (the copy keeps the write time): the same file, whatever happened to the player's since.
	CHECK(DecideMigration({ .legacy = 100, .recorded = 100, .primary = 100 }) == Keep);
	CHECK(DecideMigration({ .legacy = 100, .recorded = 100, .primary = 250 }) == Keep);
	// Reset home since (the file went to history): the old copy under Data never undoes it, record or not.
	CHECK(DecideMigration({ .legacy = 100, .recorded = 100, .newestHistory = 250 }) == Keep);
	CHECK(DecideMigration({ .legacy = 100, .newestHistory = 250 }) == Keep);
	CHECK(DecideMigration({ .legacy = 100, .newestHistory = 100 }) == Keep);
	// The player data folder has the same or newer: never replaced.
	CHECK(DecideMigration({ .legacy = 100, .primary = 100 }) == Keep);
	CHECK(DecideMigration({ .legacy = 100, .primary = 200 }) == Keep);
	CHECK(DecideMigration({ .legacy = 100, .primary = 50, .newestHistory = 200 }) == Keep);
	// An older DLL (or a failed write's fallback) wrote under Data after: newer than anything here, so it is taken,
	// the file here going to history first.
	CHECK(DecideMigration({ .legacy = 300, .recorded = 100, .primary = 200 }) == CopyOverPrimary);
	CHECK(DecideMigration({ .legacy = 300, .recorded = 100, .newestHistory = 200 }) == Copy);
	CHECK(DecideMigration({ .legacy = 300, .primary = 200, .newestHistory = 250 }) == CopyOverPrimary);
}

TEST_CASE("PlayerData: Migration.json round trip; a broken record reads as empty", "[playerdata]")
{
	const MigrationRecord record{ { "Data/Layouts/Skyrim.esm_000165A8.json", 133'790'000'000'000'000 }, { "Backups/Filters.json", 42 } };
	CHECK(ParseMigrationRecord(SerializeMigrationRecord(record)) == record);
	CHECK(ParseMigrationRecord("").empty());
	CHECK(ParseMigrationRecord("{").empty());
	CHECK(ParseMigrationRecord("[]").empty());
	CHECK(ParseMigrationRecord(R"({"files": {"a": "x", "b": 7}})") == MigrationRecord{ { "b", 7 } });
}
