#pragma once

#include <dova/core/FilterUsage.h>
#include <dova/core/PlayerData.h>

// JSON data I/O (DESIGN §6): categories, templates, global keep defaults, player layouts.
//
// What the mod ships (read-only), under Data:
//   Data/SKSE/Plugins/DovaStash/Categories/*.json   merged in file-name order
//   Data/SKSE/Plugins/DovaStash/Templates/**.json   community / shipped templates (Templates/User/ there is legacy, below)
//   Data/SKSE/Plugins/DovaStash/SelfSorting/*.json  homes that sort themselves (DESIGN §9.1), file-name order
//
// What the mod writes for the player (DESIGN §6.6), in the player data folder PlayerDir(): Documents/My Games/<edition>/
// SKSE/DovaStash, the log's folder (VR and GOG included). MO2 does not virtualise Documents, so clearing its overwrite
// folder or reinstalling the mod loses none of it:
//   Layouts/<cell>.json             player layouts
//   Availability/<character>.json   last known areas of storage containers (display only)
//   Templates/User/<name>.json      Save as template (DESIGN §6.5), offered with the templates under Data
//   Filters.json, Outfits.json      the player's filters (DESIGN §7.3; Home/Filters.cpp) and saved outfits (Home/Outfits.cpp)
//   Settings.json                   optional: { "keep": { ...global keep defaults... } }
//   <file>.<YYYYMMDD-HHMMSS>.bak    each file's history, next to it: the newest 5, never two alike in a row (KeepInHistory)
//   Migration.json                  which legacy files were brought over (core/PlayerData.h)
// Before, these lived under Data/SKSE/Plugins/DovaStash (in MO2's overwrite folder), with copies in DovaStash/Backups.
// Load() brings them over once (MigrateLegacy): nothing under Data is changed, nothing newer is replaced, and a home the
// player reset stays reset. Without Documents, everything stays under Data as before.
//
// Load() runs once at kDataLoaded (forms must exist for formList resolution). Main thread only.

namespace dova::home
{
	class Store
	{
	public:
		static constexpr auto kRoot = "Data/SKSE/Plugins/DovaStash"sv;

		[[nodiscard]] static Store& Get();

		void Load();
		// Scans Templates/** again (after an export), so a new template is offered without a restart.
		// Indices into Templates() (LayoutResolution) are stale afterwards: re-resolve the current home
		// (HomeRegistry::RefreshTemplates). Main thread.
		void ReloadTemplates();
		// AutoTest only (AutoTest.cpp, at each plan's start): Templates/AutoTest/*.json other than `a_keep` (file names,
		// any case) are left out of Templates() from the next (Re)load on, so a test template only shadows a shipped one
		// in the plan that declares it. Call ReloadTemplates() after.
		void ScopeTestTemplates(std::vector<std::string> a_keep);

		[[nodiscard]] const core::CategorySet&                 Categories() const noexcept { return *_categories; }
		[[nodiscard]] std::span<const core::DroppedCategory>   DroppedCategories() const noexcept { return _droppedCategories; }
		// Thread-safe immutable snapshot for UI-thread readers (ActivatePrompt, QuickLoot, Overlay, IconService).
		[[nodiscard]] std::shared_ptr<const core::CategorySet> CategoriesSnapshot() const noexcept { return _categoriesShared.load(std::memory_order_acquire); }
		[[nodiscard]] std::span<const core::TemplateCandidate> Templates() const noexcept { return _templates; }
		[[nodiscard]] const core::KeepConfig&                  GlobalKeep() const noexcept { return _globalKeep; }
		// Homes that sort themselves (DESIGN §9.1): the entries whose plugin is loaded. Never changes after Load(),
		// so any thread may read it.
		[[nodiscard]] const core::SelfSortingHomes& SelfSorting() const noexcept { return _selfSorting; }
		// Writes the "keep" block of Settings.json (other keys in the file are kept) and makes it current.
		bool SaveGlobalKeep(core::KeepConfig a_keep);

		// Diagnostics from the last Load() (shown under Diagnostics on the Menu Framework UI's About page).
		[[nodiscard]] const core::Diagnostics& CategoryDiagnostics() const noexcept { return _categoryDiags; }
		[[nodiscard]] const core::Diagnostics& TemplateDiagnostics() const noexcept { return _templateDiags; }
		[[nodiscard]] const core::Diagnostics& SettingsDiagnostics() const noexcept { return _settingsDiags; }
		[[nodiscard]] const core::Diagnostics& SelfSortingDiagnostics() const noexcept { return _selfSortingDiags; }

		static constexpr std::size_t kMaxBackups = core::kHistoryKept;  // history entries kept per file

		// --- the player data folder (see the header comment; DESIGN §6.6) ------------------------------------------
		// Documents/My Games/<edition>/SKSE/DovaStash, or kRoot when Documents cannot be found. Any thread.
		[[nodiscard]] static std::filesystem::path PlayerDir();
		// Where the player's data was kept before (kRoot): read by MigrateLegacy only.
		[[nodiscard]] static std::filesystem::path LegacyDir();
		// The player's data lives outside Data (false only without Documents).
		[[nodiscard]] static bool PlayerDataOutsideData();
		// PlayerDir() / `a_relative` ("Templates/User", "Filters.json"; UTF-8, forward slashes).
		[[nodiscard]] static std::filesystem::path PlayerFile(std::string_view a_relative);
		[[nodiscard]] static std::optional<core::ContainerHistory> LoadContainerHistory(std::uint32_t a_character);
		[[nodiscard]] static bool SaveContainerHistory(std::uint32_t a_character, const core::ContainerHistory& a_history);
		// The in-game test harness (AutoTest/AutoTest.h) keeps a test run's data apart from the player's: `a_dir` stands for
		// PlayerDir() and `a_legacy` for LegacyDir(). Called at plugin load, before anything is written. Nothing else calls it.
		static void RedirectPlayerData(std::filesystem::path a_dir, std::filesystem::path a_legacy);
		// Brings the files kept under Data before (and their copies in DovaStash/Backups) over to PlayerDir(), once
		// (core::DecideMigration): never replacing anything newer, never bringing back a file the player reset. Load()
		// runs it first; the in-game tests again (AutoTest "migrate").
		void MigrateLegacy() const;
		// Deletes the history of files gone for more than core::kRemovedHistoryDays (a home reset, a template removed by
		// hand), in Layouts/ and Templates/User/. Load() runs it after MigrateLegacy; the in-game tests again (AutoTest
		// "expireHistory").
		void ExpireRemovedHistory() const;

		// One history entry ("<file>.<YYYYMMDD-HHMMSS>[-n].bak" next to the file) of any file the mod writes.
		struct HomeBackup
		{
			std::filesystem::path path;
			std::string           date;               // local time its content was saved: "2026-10-12 14:03"
			std::int64_t          time{ 0 };          // the same, as a time_t
			bool                  history{ false };   // false only for the newest entry of a home without a setup (Restore last setup)
		};
		// The file's history, newest first. Lists the folder.
		[[nodiscard]] static std::vector<HomeBackup> History(const std::filesystem::path& a_file);
		// Puts the file's content in its history: a copy, or the file itself with `a_remove` (Reset home). Skipped when the
		// newest entry has the same bytes (with `a_remove` the file is then just deleted), so a player who saves without
		// changing anything never piles up copies. The newest kMaxBackups are kept. True when nothing can be lost: no file,
		// or its content is in the history now.
		static bool KeepInHistory(const std::filesystem::path& a_file, bool a_remove, std::string_view a_context);

		[[nodiscard]] std::filesystem::path LayoutPath(const core::FormRef& a_cell) const;
		// `a_broken` is set when a layout file exists but cannot be parsed, or when its existence cannot be
		// determined (it must then never be overwritten). The returned layout's `cell` is always `a_cell`.
		[[nodiscard]] std::optional<core::Layout> LoadPlayerLayout(const core::FormRef& a_cell, bool& a_broken) const;
		enum class LayoutSave { Saved, RecoveryCopy, MemoryOnly };
		// A failed write survives changing cells. Until a retry succeeds, reads and membership use the pending layout.
		[[nodiscard]] bool LayoutPending(const core::FormRef& a_cell) const { return _pendingLayouts.contains(a_cell); }
		[[nodiscard]] LayoutSave LayoutStatus(const core::FormRef& a_cell) const;
		[[nodiscard]] bool LayoutBusy(const core::FormRef& a_cell) const;
		[[nodiscard]] std::vector<core::FormRef> PendingLayoutCells() const;
		// Always writes LayoutPath(a_cell), whatever `a_layout.cell` says (it is forced to `a_cell`). The first write of
		// a session for a home (and the first after KeepHomeBackupHistoryNext) keeps the previous file in its history.
		// On failure, also attempt a recovery copy under Data for the next startup's migration.
		[[nodiscard]] LayoutSave SavePlayerLayout(const core::FormRef& a_cell, const core::Layout& a_layout) const;
		// Keeps the player layout in its history (KeepInHistory). True if there is no file or it is kept.
		bool BackupPlayerLayout(const core::FormRef& a_cell) const;
		// Moves the player layout to its history (Reset home). True if nothing is left behind.
		bool BackupAndRemovePlayerLayout(const core::FormRef& a_cell) const;
		// KeepInHistory(a_path, copy): any file the mod writes (an exported template about to be replaced, Filters.json).
		static bool BackupFile(const std::filesystem::path& a_path, std::string_view a_context);

		// --- multi-cell homes (DESIGN §6.7; Home/Areas.cpp) ----------------------------------------------
		// A player layout file exists for the cell (parsed or not). One file check.
		[[nodiscard]] bool HasPlayerLayoutFile(const core::FormRef& a_cell) const;
		// Which home the cell belongs to: its own (a layout of its own, or no layout lists it), or the home
		// whose layout lists it in `cells` (core::ResolveCellMembership). From an index of every player
		// layout's cells: built by Load(), kept current by every layout load, save and reset.
		[[nodiscard]] core::CellMembership MembershipOf(const core::FormRef& a_cell) const;

		// --- a home's setup history (DESIGN §6.6) ---------------------------------------------------------------
		// The newest entry of this home's layout history, when the home has no layout file (it was reset): what Restore last
		// setup brings back, and why no template is enabled on its own there. Main thread (lists the folder).
		[[nodiscard]] std::optional<HomeBackup> LatestHomeBackup(const core::FormRef& a_cell) const;
		// The layout's history, newest first (the newest marked history = false when the home has no layout file). Main
		// thread (lists the folder).
		[[nodiscard]] std::vector<HomeBackup> HomeBackups(const core::FormRef& a_cell) const;
		// Loads a backup with the layout loader (so a broken one is never used: nullopt, logged). The
		// returned layout's `cell` is `a_cell`.
		[[nodiscard]] std::optional<core::Layout> LoadHomeBackup(const core::FormRef& a_cell, const std::filesystem::path& a_path) const;
		// The copy at `a_path` says the same as `a_layout` (core::SameSetup: formatting does not count), so
		// restoring it would change nothing. False when it cannot be read or parsed (quiet: debug only). One file
		// read; for the panel's refresh, never per frame.
		[[nodiscard]] bool HomeBackupMatches(const std::filesystem::path& a_path, const core::Layout& a_layout) const;
		// The next layout write for this home first keeps the file there in its history (as the session's first does).
		void KeepHomeBackupHistoryNext(const core::FormRef& a_cell) const;

		// UTF-8 text of a path for logs and the UI (never throws, unlike path::string() with characters the
		// code page lacks: Documents can have any name).
		[[nodiscard]] static std::string PathText(const std::filesystem::path& a_path);

		static void LogDiagnostics(const core::Diagnostics& a_diags, std::string_view a_context);

		// --- the player's filters (DESIGN §7.3; Home/Filters.cpp) ----------------------------------------------
		enum class FiltersState : std::uint8_t
		{
			Ok,
			Missing,  // no Filters.json (deleted by hand), but its history has a copy: offered
			Broken    // Filters.json does not parse (or has errors): left untouched, never written; its newest copy offered
		};
		[[nodiscard]] FiltersState FilterFileState() const noexcept { return _filtersState; }
		// "2026-12-08 14:03" of the newest copy in Filters.json's history, empty when there is none.
		[[nodiscard]] std::string FiltersBackupDate() const;
		[[nodiscard]] std::span<const core::CategoryDef> Filters() const noexcept { return _filters; }
		// Adds the filter, or replaces the one with its id, writes Filters.json (the session's first write keeps the old
		// file in its history), and recompiles the categories. The reason when it cannot (a broken file is never overwritten).
		[[nodiscard]] std::optional<std::string> SaveFilter(core::CategoryDef a_filter);
		[[nodiscard]] std::optional<std::string> DeleteFilter(std::string_view a_id);
		// The filters a template carries beside the player's (core::ImportFilters): the new ones are added to Filters.json,
		// the player's own are never changed. Returns the import (the template's references follow `relinked`); nothing
		// added when the file is broken or cannot be written.
		core::FilterImport ImportFilters(std::span<const core::CategoryDef> a_filters);
		// The newest copy in its history back over Filters.json (the file there, broken or not, goes to history first).
		bool RestoreFilters();
		// Bumps whenever the categories are compiled again (a filter saved, deleted, restored or imported).
		[[nodiscard]] std::uint64_t CategoriesSerial() const noexcept { return _categoriesSerial; }

		// --- where the filters are used (core/FilterUsage.h, DESIGN §7.3) -------------------------------------------
		// Per home (its main cell): the uses its layout file yields and the name the layout gives the home. Built by Load()
		// from every Layouts/*.json, and kept current by every read, write and removal of a layout file; a file that does
		// not parse counts by its text. The homes in memory and the global keep rules are added by HomeRegistry::FilterUses.
		struct HomeFilterUses
		{
			std::string                   name;  // the layout's "name" ("" when it has none)
			std::vector<core::FilterUse>  uses;
		};
		[[nodiscard]] const std::map<core::FormRef, HomeFilterUses>& FilterUsesByHome() const noexcept { return _filterUses; }

		// --- the player's saved outfits (core/Outfit.h; Home/Outfits.cpp), kept as Filters.json is -------------------
		[[nodiscard]] FiltersState            OutfitFileState() const noexcept { return _outfitsState; }
		[[nodiscard]] std::string             OutfitsBackupDate() const;
		[[nodiscard]] const core::OutfitList& Outfits() const noexcept { return _outfits; }
		// Writes Outfits.json with `a_list` (the session's first write keeps the old file in its history). The reason when
		// it cannot (a broken file is never overwritten).
		[[nodiscard]] std::optional<std::string> SaveOutfits(core::OutfitList a_list);
		// The outfits a template carries that the player lacks (core::ImportOutfits); the player's own never change.
		core::OutfitImport ImportOutfits(const core::OutfitList& a_carried);
		// The newest copy in its history back over Outfits.json (the file there, broken or not, goes to history first).
		bool RestoreOutfits();

		// --- persisted warning acknowledgements (WarningAcks.json) ---------------------------------------------
		// Keyed by home cell FormRef -> signature of the acknowledged category issue set (core/CategoryIssues.h).
		[[nodiscard]] bool IsWarningAcknowledged(const core::FormRef& a_cell, std::string_view a_signature) const;
		[[nodiscard]] bool HasWarningAck(const core::FormRef& a_cell) const;
		void               AcknowledgeWarning(const core::FormRef& a_cell, std::string_view a_signature);
		void               ClearWarningAck(const core::FormRef& a_cell);

	private:
		Store() = default;

		void LoadCategories();
		void LoadFilters();
		void LoadOutfits();
		void CompileCategories();
		[[nodiscard]] bool WriteCollection(const std::filesystem::path& a_path, const std::string& a_text);
		[[nodiscard]] bool WriteFilters(std::vector<core::CategoryDef> a_filters);
		void LoadTemplates();
		void LoadGlobalKeep();
		void LoadSelfSorting();
		void LoadWarningAcks();
		void SaveWarningAcks();
		// Load(): reads every Layouts/*.json once for its `cells` (Home/Areas.cpp).
		void LoadHomeCellIndex();
		// Records the cells a player layout lists (nullptr: the cell has no layout any more).
		void IndexHomeCells(const core::FormRef& a_cell, const core::Layout* a_layout) const;
		// Records the filters a player layout uses (nullptr: no layout file any more); IndexFilterUsesOfFile: of a file that
		// does not parse, by its text (Home/Filters.cpp).
		void IndexFilterUses(const core::FormRef& a_cell, const core::Layout* a_layout) const;
		void IndexFilterUsesOfFile(const core::FormRef& a_cell, const std::filesystem::path& a_path) const;
		// Load(): the filters named somewhere that no filter has (an older DLL's Delete, a hand edit), logged once.
		void LogMissingFilters() const;

		struct PendingLayout
		{
			core::Layout layout;
			LayoutSave   status;
			bool         busy;
		};
		mutable std::map<core::FormRef, PendingLayout> _pendingLayouts;  // main thread, only failed saves
		mutable std::map<core::FormRef, HomeFilterUses> _filterUses;  // main thread

		mutable std::vector<core::HomeCellsEntry> _homeCells;  // player layouts that list extra cells (main thread)
		std::shared_ptr<const core::CategorySet>              _categories{ std::make_shared<core::CategorySet>() };
		std::atomic<std::shared_ptr<const core::CategorySet>> _categoriesShared{ _categories };
		std::vector<core::CategoryDef>       _shippedCategories;  // Categories/*.json, merged
		std::vector<core::DroppedCategory>   _droppedCategories;  // dropped by DropUnmetRequirements (missing required plugin)
		std::vector<core::CategoryDef>       _filters;            // Filters.json
		FiltersState                         _filtersState{ FiltersState::Ok };
		bool                                 _filtersBackedUp{ false };  // this session's first write kept the old copy
		core::OutfitList                     _outfits;                   // Outfits.json
		FiltersState                         _outfitsState{ FiltersState::Ok };
		bool                                 _outfitsBackedUp{ false };
		std::uint64_t                        _categoriesSerial{ 0 };
		std::map<std::filesystem::path, std::uint64_t> _collectionRevision;  // supersedes older filter/outfit retries
		std::vector<core::TemplateCandidate> _templates;
		std::optional<std::vector<std::string>> _testTemplates;  // ScopeTestTemplates (lower case); nullopt = all
		core::KeepConfig                     _globalKeep;
		core::Diagnostics                    _categoryDiags;
		core::Diagnostics                    _templateDiags;
		core::Diagnostics                    _settingsDiags;
		core::SelfSortingHomes               _selfSorting;
		core::Diagnostics                    _selfSortingDiags;
		std::map<std::string, std::string>   _warningAcks;  // lower-cased cell FormRef -> acknowledged issue signature
	};
}
