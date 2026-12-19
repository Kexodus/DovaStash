#include "Home/Store.h"

#include <dova/core/TextFile.h>

#include "Controller.h"
#include "Game/FormUtil.h"
#include "Log.h"
#include "Settings.h"

#include <cctype>
#include <charconv>
#include <ctime>
#include <thread>

namespace dova::home
{
	namespace
	{
		std::filesystem::path Root()
		{
			return std::filesystem::path{ Store::kRoot };
		}

		std::string Utf8(const std::filesystem::path& a_path)
		{
			try {
				const auto text = a_path.generic_u8string();
				return std::string(text.begin(), text.end());
			} catch (...) {
				return "(unprintable path)"s;
			}
		}

		// Layout file name for a cell as a path element: FormRef plugin names are UTF-8 (FormUtil), so the
		// name must not go through the narrow (ANSI) path constructor.
		std::filesystem::path LayoutFile(const core::FormRef& a_cell)
		{
			const auto name = core::LayoutFileName(a_cell);
			return std::filesystem::path(std::u8string(name.begin(), name.end()));
		}

		std::vector<core::FormRef> ResolveFormList(const core::FormRef& a_ref)
		{
			std::vector<core::FormRef> out;
			auto*                      form = game::LookupForm(a_ref);
			auto*                      list = form ? form->As<RE::BGSListForm>() : nullptr;
			if (!list) {
				return out;
			}
			for (auto* member : list->forms) {
				if (auto ref = game::ToFormRef(member)) {
					out.push_back(std::move(*ref));
				}
			}
			if (list->scriptAddedTempForms) {
				for (const auto id : *list->scriptAddedTempForms) {
					if (auto ref = game::ToFormRef(RE::TESForm::LookupByID(id))) {
						out.push_back(std::move(*ref));
					}
				}
			}
			return out;
		}
	}

	Store& Store::Get()
	{
		static Store store;
		return store;
	}

	void Store::LogDiagnostics(const core::Diagnostics& a_diags, std::string_view a_context)
	{
		for (const auto& d : a_diags.Items()) {
			if (d.severity == core::Diagnostic::Severity::Error) {
				logger::error("{}: {}", a_context, d.ToString());
			} else {
				logger::warn("{}: {}", a_context, d.ToString());
			}
		}
	}

	void Store::Load()
	{
		// First: everything below reads the player's files from the player data folder (DESIGN §6.6).
		MigrateLegacy();
		ExpireRemovedHistory();
		Settings::GetSingleton().KeepCopy();  // DovaStash.ini stays under Data; its copy lives with the player's data
		LoadCategories();
		LoadTemplates();
		LoadGlobalKeep();
		LoadSelfSorting();
		LoadHomeCellIndex();
		LoadWarningAcks();
		LogMissingFilters();
	}

	void Store::LoadSelfSorting()
	{
		core::Diagnostics                  diags;
		std::vector<core::SelfSortingHome> entries;
		try {
			entries = core::LoadSelfSortingDirectory(Root() / "SelfSorting", diags);
		} catch (const std::exception& e) {
			logger::error("Homes that sort themselves: failed to load: {}", e.what());
			entries.clear();
		}
		if (entries.empty()) {
			// The shipped list is missing or unreadable: never let Dova Stash and these two sort the same items, nor put
			// anything into a container Legacy of the Dragonborn ships to the museum.
			logger::warn("Homes that sort themselves: no list loaded; leaving Clockwork and Legacy of the Dragonborn alone");
			entries = core::BuiltInSelfSorting();
		}
		LogDiagnostics(diags, "Homes that sort themselves");
		const auto listed = entries.size();
		_selfSorting = core::SelfSortingHomes(std::move(entries), game::LoadedPlugins());
		logger::info("Homes that sort themselves: {} listed, {} apply in this game ({} errors, {} warnings)", listed, _selfSorting.Entries().size(),
			diags.ErrorCount(), diags.WarningCount());
		for (const auto& e : _selfSorting.Entries()) {
			logger::info("  {} ({}): {}", e.name.empty() ? e.plugin : e.name, e.plugin,
				e.WholePlugin() ? "its cells are left alone"s :
				                  std::format("{} cell(s) left alone, {} container(s) not used", e.cells.size(), e.containers.size()));
		}
		_selfSortingDiags = std::move(diags);
	}

	void Store::LoadCategories()
	{
		core::Diagnostics diags;
		try {
			_shippedCategories = core::LoadCategoryDirectory(Root() / "Categories", diags);
		} catch (const std::exception& e) {
			logger::error("Categories: failed to load: {}", e.what());
			_shippedCategories.clear();
		}
		// A set made for a mod (50_OCF.json: "requires": "OCF.esp") is left out without it: never matched, never shown
		// in a picker (DESIGN §7.2).
		const auto loaded = [](std::string_view a_plugin) {
			return std::ranges::any_of(game::LoadedPlugins(), [&](const std::string& p) {
				return std::ranges::equal(p, a_plugin, [](char a, char b) { return std::tolower(static_cast<unsigned char>(a)) == std::tolower(static_cast<unsigned char>(b)); });
			});
		};
		_droppedCategories.clear();
		if (const auto dropped = core::DropUnmetRequirements(_shippedCategories, loaded, &_droppedCategories); dropped > 0) {
			logger::info("Categories: {} left out (the plugins they require are not loaded)", dropped);
		}
		LoadFilters();
		LoadOutfits();
		try {
			auto defs = _shippedCategories;
			defs.insert(defs.end(), _filters.begin(), _filters.end());
			auto compiled = std::make_shared<const core::CategorySet>(core::CategorySet::Compile(std::move(defs), ResolveFormList, diags));
			_categories = compiled;
			_categoriesShared.store(std::move(compiled), std::memory_order_release);
			++_categoriesSerial;
		} catch (const std::exception& e) {
			logger::error("Categories: failed to compile: {}", e.what());
			auto empty = std::make_shared<const core::CategorySet>();
			_categories = empty;
			_categoriesShared.store(std::move(empty), std::memory_order_release);
		}
		LogDiagnostics(diags, "Categories");
		logger::info("Categories: {} loaded ({} errors, {} warnings)", _categories->Size(), diags.ErrorCount(), diags.WarningCount());
		_categoryDiags = std::move(diags);
		if (_categories->Size() == 0) {
			logger::warn("Categories: none loaded; everything will be treated as homeless (master container)");
		}
	}

	void Store::CompileCategories()
	{
		core::Diagnostics diags;
		auto              defs = _shippedCategories;
		defs.insert(defs.end(), _filters.begin(), _filters.end());
		auto compiled = std::make_shared<const core::CategorySet>(core::CategorySet::Compile(std::move(defs), ResolveFormList, diags));
		_categories = compiled;
		_categoriesShared.store(std::move(compiled), std::memory_order_release);
		++_categoriesSerial;
		LogDiagnostics(diags, "Categories");
		logger::debug("Categories: compiled again ({} with {} filters)", _categories->Size(), _filters.size());
	}

	void Store::ReloadTemplates()
	{
		const auto before = _templates.size();
		LoadTemplates();
		logger::debug("Templates: rescanned ({} before, {} now)", before, _templates.size());
	}

	void Store::ScopeTestTemplates(std::vector<std::string> a_keep)
	{
		for (auto& name : a_keep) {
			std::ranges::transform(name, name.begin(), [](unsigned char a_c) { return static_cast<char>(std::tolower(a_c)); });
		}
		_testTemplates = std::move(a_keep);
	}

	void Store::LoadTemplates()
	{
		core::Diagnostics diags;
		try {
			// A temporary I/O failure must not replace a working catalog with an empty one. A removed
			// directory or a malformed template is still reflected on the next scan as before.
			auto load = [&](const std::filesystem::path& a_dir, core::Diagnostics& a_diags, std::string_view a_prefix) {
				bool failed = false;
				auto entries = core::LoadTemplateDirectory(a_dir, a_diags, a_prefix, &failed);
				if (failed && entries.empty()) {
					for (const auto& previous : _templates) {
						if (!PlayerDataOutsideData() || core::IsUserTemplate(previous.source) == (a_prefix == core::kUserTemplatePrefix)) {
							entries.push_back(previous);
						}
					}
					logger::warn("Templates: could not rescan {}, retaining {} previous entries", PathText(a_dir), entries.size());
				}
				return entries;
			};
			std::vector<core::TemplateCandidate> templates;
			if (!PlayerDataOutsideData()) {
				templates = load(Root() / "Templates", diags, "Templates/");
			} else {
				// The shipped and community templates under Data, without Data's Templates/User/ (legacy: brought over to the
				// player data folder by MigrateLegacy, and a file the player removed there must not come back from here)...
				core::Diagnostics dataDiags;
				templates = load(Root() / "Templates", dataDiags, "Templates/");
				std::erase_if(templates, [](const core::TemplateCandidate& a_t) { return core::IsUserTemplate(a_t.source); });
				for (const auto& d : dataDiags.Items()) {
					if (!core::IsUserTemplate(d.source)) {
						d.severity == core::Diagnostic::Severity::Error ? diags.Error(d.source, d.message) : diags.Warn(d.source, d.message);
					}
				}
				// ...and the player's own, under the same sources ("Templates/User/<name>.json"), so a layout's basedOn and
				// hiddenTemplates name them as before.
				auto user = load(PlayerFile("Templates/User"), diags, core::kUserTemplatePrefix);
				templates.insert(templates.end(), std::make_move_iterator(user.begin()), std::make_move_iterator(user.end()));
				std::ranges::sort(templates, [](const auto& a_lhs, const auto& a_rhs) { return core::ICompare(a_lhs.source, a_rhs.source) < 0; });
			}
			if (_testTemplates) {
				constexpr auto kTestDir = "templates/autotest/"sv;
				std::erase_if(templates, [&](const core::TemplateCandidate& a_t) {
					std::string source = a_t.source;
					std::ranges::transform(source, source.begin(), [](unsigned char a_c) { return static_cast<char>(std::tolower(a_c)); });
					return source.starts_with(kTestDir) && std::ranges::find(*_testTemplates, source.substr(kTestDir.size())) == _testTemplates->end();
				});
			}
			// LoadTemplateDirectory already ran ValidateTemplate; only the category check is left.
			for (const auto& t : templates) {
				core::ValidateLayoutCategories(t.layout, *_categories, t.source, diags);
			}
			_templates = std::move(templates);
		} catch (const std::exception& e) {
			logger::error("Templates: failed to load: {}", e.what());
		}
		LogDiagnostics(diags, "Templates");
		logger::info("Templates: {} loaded ({} errors, {} warnings)", _templates.size(), diags.ErrorCount(), diags.WarningCount());
		_templateDiags = std::move(diags);
	}

	bool Store::SaveGlobalKeep(core::KeepConfig a_keep)
	{
		const auto      path = PlayerFile("Settings.json");
		nlohmann::json  doc = nlohmann::json::object();
		std::error_code ec;
		std::string     error;
		if (std::filesystem::exists(path, ec)) {
			// Never overwrite a file we cannot read: the player may have other settings in it.
			try {
				const auto text = core::ReadTextFile(path, &error);
				if (!text) {
					logger::error("Keep defaults: cannot read {}: {}", PathText(path), error);
					return false;
				}
				doc = nlohmann::json::parse(*text, nullptr, true, true);
			} catch (const std::exception& e) {
				logger::error("Keep defaults: not saved, {} cannot be read ({}). Fix or delete it first.", PathText(path), e.what());
				return false;
			}
			if (!doc.is_object()) {
				logger::error("Keep defaults: not saved, {} is not a JSON object. Fix or delete it first.", PathText(path));
				return false;
			}
		} else if (ec) {
			logger::error("Keep defaults: cannot inspect {}: {}", PathText(path), ec.message());
			return false;
		}
		doc["keep"] = core::KeepConfigToJson(a_keep);
		// Write a temporary file, then replace: a crash mid-write never leaves a half-written file.
		// (JSON comments in an existing file are not kept: nlohmann::json does not preserve them.)
		try {
			if (!core::WriteTextFileAtomic(path, doc.dump(2) + '\n', &error)) {
				logger::error("Keep defaults: could not write {}: {}", PathText(path), error);
				return false;
			}
		} catch (const std::exception& e) {
			logger::error("Keep defaults: could not write {}: {}", PathText(path), e.what());
			return false;
		}
		_globalKeep = std::move(a_keep);
		_settingsDiags.Clear();
		logger::info("Keep defaults: saved to {} (always {}, never {}, counted and restock {})", PathText(path), _globalKeep.always.size(),
			_globalKeep.never.size(), _globalKeep.quotas.size());
		return true;
	}

	void Store::LoadGlobalKeep()
	{
		_globalKeep = core::DefaultKeepConfig();
		_settingsDiags.Clear();

		const auto path = PlayerFile("Settings.json");
		std::error_code ec;
		if (!std::filesystem::exists(path, ec)) {
			logger::info("Keep defaults: built-in (no {})", PathText(path));
			return;
		}

		try {
			std::string error;
			const auto text = core::ReadTextFile(path, &error);
			if (!text) {
				_settingsDiags.Error("Settings.json", error);
				logger::error("Keep defaults: cannot read {}: {}", PathText(path), error);
				return;
			}
			const auto doc = nlohmann::json::parse(*text, nullptr, true, true);  // allow comments
			if (!doc.is_object() || !doc.contains("keep")) {
				logger::info("Keep defaults: built-in ({} has no \"keep\" object)", PathText(path));
				return;
			}
			core::Diagnostics diags;
			auto              keep = core::ParseKeepConfig(doc.at("keep"), "Settings.json", diags);
			if (keep) {
				// Category patterns that match nothing (a typo makes a rule do nothing): the layouts' check, on a
				// layout that holds only this keep block. The categories are loaded first (Load()).
				core::Layout keepOnly;
				keepOnly.keep = *keep;
				core::ValidateLayoutCategories(keepOnly, *_categories, "Settings.json", diags);
			}
			LogDiagnostics(diags, "Settings.json");
			_settingsDiags = diags;
			if (keep) {
				_globalKeep = std::move(*keep);
				logger::info("Keep defaults: loaded from Settings.json (always {}, never {}, counted and restock {})",
					_globalKeep.always.size(), _globalKeep.never.size(), _globalKeep.quotas.size());
			} else {
				logger::warn("Keep defaults: Settings.json keep block unusable, using built-in defaults");
			}
		} catch (const std::exception& e) {
			logger::error("Keep defaults: cannot read {}: {}; using built-in defaults", PathText(path), e.what());
		}
	}

	std::filesystem::path Store::LayoutPath(const core::FormRef& a_cell) const
	{
		return PlayerFile("Layouts") / LayoutFile(a_cell);
	}

	namespace
	{
		// Layout files whose previous content went to history this session (the first save of a session keeps it; main thread).
		std::set<std::string>& HistoryKept()
		{
			static std::set<std::string> kept;
			return kept;
		}
	}

	std::optional<core::Layout> Store::LoadPlayerLayout(const core::FormRef& a_cell, bool& a_broken) const
	{
		a_broken = false;
		if (const auto it = _pendingLayouts.find(a_cell); it != _pendingLayouts.end()) {
			return it->second.layout;
		}
		const auto      path = LayoutPath(a_cell);
		std::error_code ec;
		const bool      exists = std::filesystem::exists(path, ec);
		if (ec) {
			// Unknown state: treat as broken so a later save cannot overwrite a file we failed to see.
			logger::error("Layout {}: cannot check the file ({}); leaving it untouched", PathText(path), ec.message());
			a_broken = true;
			return std::nullopt;
		}
		if (!exists) {
			IndexFilterUses(a_cell, nullptr);  // removed by hand since Load()
			return std::nullopt;
		}
		core::Diagnostics diags;
		std::optional<core::Layout> layout;
		try {
			layout = core::LoadLayoutFile(path, "Layouts/" + core::LayoutFileName(a_cell), diags);
		} catch (const std::exception& e) {
			logger::error("Layout {}: {}", PathText(path), e.what());
		}
		LogDiagnostics(diags, "Layout");
		if (!layout) {
			// Do not touch the file: the player can fix it by hand. The home behaves as not set up,
			// and saving is refused for this cell (see HomeRegistry) so we never overwrite it.
			logger::error("Layout {} could not be parsed; leaving it untouched", PathText(path));
			a_broken = true;
			IndexFilterUsesOfFile(a_cell, path);  // the filters it names stay in use until it is fixed
		} else {
			if (layout->cell && *layout->cell != a_cell) {
				logger::warn("Layout {} declares cell {} but is stored for {}; it is used (and saved) for {}", PathText(path),
					layout->cell->ToString(), a_cell.ToString(), a_cell.ToString());
			}
			layout->cell = a_cell;  // the file name decides which home a layout belongs to
			core::Diagnostics catDiags;
			core::ValidateLayoutCategories(*layout, *_categories, PathText(path.filename()), catDiags);
			LogDiagnostics(catDiags, "Layout");
			IndexHomeCells(a_cell, &*layout);  // the file may have been edited by hand since Load()
			IndexFilterUses(a_cell, &*layout);
		}
		return layout;
	}

	Store::LayoutSave Store::LayoutStatus(const core::FormRef& a_cell) const
	{
		const auto it = _pendingLayouts.find(a_cell);
		return it == _pendingLayouts.end() ? LayoutSave::Saved : it->second.status;
	}

	bool Store::LayoutBusy(const core::FormRef& a_cell) const
	{
		const auto it = _pendingLayouts.find(a_cell);
		return it != _pendingLayouts.end() && it->second.busy;
	}

	std::vector<core::FormRef> Store::PendingLayoutCells() const
	{
		std::vector<core::FormRef> cells;
		for (const auto& [cell, layout] : _pendingLayouts) {
			cells.push_back(cell);
		}
		return cells;
	}

	Store::LayoutSave Store::SavePlayerLayout(const core::FormRef& a_cell, const core::Layout& a_layout) const
	{
		const auto path = LayoutPath(a_cell);
		// The session's first write keeps what the last session left in the history (skipped when the newest entry says
		// the same), so Saved setups can go back a session. One try a session: the setup being saved matters more.
		if (HistoryKept().insert(core::LayoutFileName(a_cell)).second && !KeepInHistory(path, false, "Backup")) {
			logger::warn("{}: the previous setup could not be kept in its history; saving anyway", PathText(path.filename()));
		}
		auto copy = a_layout;
		copy.cell = a_cell;
		// The indexes must agree with LoadPlayerLayout even while the file is locked.
		IndexHomeCells(a_cell, &copy);
		IndexFilterUses(a_cell, &copy);
		// A busy file must not sleep the game thread. Save the same bytes to the fallback and let
		// Controller schedule later attempts. Report the outcome only once we know what survived.
		using Result = core::AtomicWriteResult;
		const auto previous = LayoutStatus(a_cell);
		const auto fallback = LegacyDir() / "Layouts" / LayoutFile(a_cell);
		auto primary = Result::Failed;
		auto recovery = Result::Failed;
		std::string error;
		std::string recoveryError = "no separate recovery folder";
		try {
			const auto text = core::SerializeLayout(copy);
			if (previous != LayoutSave::Saved) {
				// Pending layouts bypass the disk reader on re-entry. Check the target again in case
				// it became unreadable or malformed while another process held the file.
				std::error_code ec;
				if (std::filesystem::exists(path, ec)) {
					core::Diagnostics diags;
					const auto current = core::ReadTextFile(path, &error);
					if (!current) {
						primary = Result::Busy;  // an exclusive lock can also deny reads
					} else if (!core::ParseLayoutText(*current, core::LayoutFileName(a_cell), diags)) {
						error = "existing setup is broken, left untouched";
					}
				} else if (ec) {
					error = ec.message();
				}
			}
			if (error.empty()) {
				primary = core::TryWriteTextFileAtomic(path, text, &error);
			}
			if (primary != Result::Saved && PlayerDataOutsideData()) {
				// A retry of the same change must not rewrite, or downgrade, an intact recovery copy.
				recovery = previous == LayoutSave::RecoveryCopy && core::ReadTextFile(fallback) == text ?
				               Result::Saved : core::TryWriteTextFileAtomic(fallback, text, &recoveryError);
			}
		} catch (const std::exception& e) {
			(error.empty() ? error : recoveryError) = e.what();
		}
		if (primary == Result::Saved) {
			_pendingLayouts.erase(a_cell);
			logger::info("Saved layout {}", PathText(path));
			return LayoutSave::Saved;
		}
		// The home can be evicted before the next successful save. Keep only the most recent edits.
		const auto result = recovery == Result::Saved ? LayoutSave::RecoveryCopy : LayoutSave::MemoryOnly;
		const bool busy = primary == Result::Busy || recovery == Result::Busy;
		_pendingLayouts.insert_or_assign(a_cell, PendingLayout{ std::move(copy), result, busy });
		if (result == previous && busy) {
			logger::debug("Saving {} still pending: {}", PathText(path), error);
		} else if (result == LayoutSave::RecoveryCopy) {
			logger::warn("Saving {} deferred ({}); recovery copy saved to {}", PathText(path), error, PathText(fallback));
		} else {
			logger::error("Saving {} failed ({}); recovery copy {} failed ({}); latest setup held in memory only",
				PathText(path), error, PathText(fallback), recoveryError);
		}
		return result;
	}

	namespace
	{
		std::string Timestamp()
		{
			const auto now = std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());
			std::tm    local{};
			localtime_s(&local, &now);
			char buffer[32]{};
			std::strftime(buffer, sizeof(buffer), "%Y%m%d-%H%M%S", &local);
			return buffer;
		}

		std::filesystem::path PathIn(const std::filesystem::path& a_dir, std::string_view a_name)
		{
			return a_dir / std::filesystem::path(std::u8string(a_name.begin(), a_name.end()));
		}

		// The file names in a folder (UTF-8); empty when it cannot be listed.
		std::vector<std::string> FolderNames(const std::filesystem::path& a_dir)
		{
			std::vector<std::string> names;
			std::error_code          ec;
			for (auto it = std::filesystem::directory_iterator(a_dir, ec); !ec && it != std::filesystem::directory_iterator(); it.increment(ec)) {
				std::error_code fileEc;
				if (it->is_regular_file(fileEc)) {
					names.push_back(Utf8(it->path().filename()));
				}
			}
			return names;
		}

		std::optional<std::string> ReadBytes(const std::filesystem::path& a_path)
		{
			return core::ReadTextFile(a_path);
		}

		// "<file>.<stamp>.bak" next to the file, made unique if an entry was already made in that second.
		std::filesystem::path NewHistoryPath(const std::filesystem::path& a_path, const std::string& a_stamp)
		{
			for (int i = 0; i < 100; ++i) {
				auto candidate = a_path;
				candidate += i == 0 ? std::format(".{}.bak", a_stamp) : std::format(".{}-{}.bak", a_stamp, i);
				std::error_code ec;
				if (!std::filesystem::exists(candidate, ec) && !ec) {
					return candidate;
				}
			}
			return {};
		}

		// The newest history entry of a file, if any.
		std::optional<std::filesystem::path> NewestHistory(const std::filesystem::path& a_file)
		{
			const auto names = FolderNames(a_file.parent_path());
			const auto history = core::HistoryOf(Utf8(a_file.filename()), names);
			if (history.empty()) {
				return std::nullopt;
			}
			return PathIn(a_file.parent_path(), history.back());
		}

		// Deletes all but the newest `a_keep` entries of a file's history (a hand-made "<file>.bak" is left alone).
		void PruneHistory(const std::filesystem::path& a_file, std::size_t a_keep)
		{
			const auto names = FolderNames(a_file.parent_path());
			for (const auto& name : core::HistoryToPrune(Utf8(a_file.filename()), names, a_keep)) {
				std::error_code ec;
				std::filesystem::remove(PathIn(a_file.parent_path(), name), ec);
				if (ec) {
					logger::warn("Could not delete old backup {}: {}", name, ec.message());
				} else {
					logger::debug("Deleted old backup {}", name);
				}
			}
		}

		// Puts `a_source` (the file itself, or a copy of another file: a legacy copy being adopted) in `a_file`'s history,
		// stamped `a_stamp`, unless the newest entry has the same bytes (then a moved file is just deleted). Copies keep
		// the write time (the time the content was saved). True when the content is in the history now.
		bool AddToHistory(const std::filesystem::path& a_file, const std::filesystem::path& a_source, bool a_move, const std::string& a_stamp,
			std::string_view a_context)
		{
			if (const auto newest = NewestHistory(a_file)) {
				const auto mine = ReadBytes(a_source);
				const auto theirs = ReadBytes(*newest);
				if (mine && theirs && *mine == *theirs) {
					std::error_code ec;
					if (a_move) {
						std::filesystem::remove(a_source, ec);
						if (ec) {
							logger::error("{}: could not remove {}: {}", a_context, Utf8(a_source), ec.message());
							return false;
						}
					}
					logger::debug("{}: {} is the same as its newest backup {}; no new one", a_context, Utf8(a_source.filename()), Utf8(newest->filename()));
					return true;
				}
			}
			const auto backup = NewHistoryPath(a_file, a_stamp);
			if (backup.empty()) {
				logger::error("{}: no free backup name for {}", a_context, Utf8(a_file));
				return false;
			}
			std::error_code ec;
			if (a_move) {
				std::filesystem::rename(a_source, backup, ec);
			} else {
				std::filesystem::copy_file(a_source, backup, std::filesystem::copy_options::none, ec);
			}
			if (ec) {
				logger::error("{}: could not back up {} to {}: {}", a_context, Utf8(a_source), Utf8(backup), ec.message());
				return false;
			}
			logger::info("{}: {} backed up to {}", a_context, Utf8(a_source.filename()), Utf8(backup));
			PruneHistory(a_file, Store::kMaxBackups);
			return true;
		}
	}

	bool Store::WriteCollection(const std::filesystem::path& a_path, const std::string& a_text)
	{
		using Result = core::AtomicWriteResult;
		const auto previous = core::ReadTextFile(a_path);
		std::string error;
		const auto result = core::TryWriteTextFileAtomic(a_path, a_text, &error);
		auto& revision = _collectionRevision[a_path];
		if (result == Result::Saved) {
			++revision;
			return true;
		}
		if (result != Result::Busy || !previous) {
			logger::error("Could not write {}: {}", PathText(a_path), error);
			return false;
		}

		// A reader can temporarily deny rename. Publish a complete, recoverable history entry
		// before allowing the filter/outfit change to take effect, then promote it on a later tick.
		const auto copy = NewHistoryPath(a_path, Timestamp());
		std::string recoveryError;
		if (copy.empty() || core::TryWriteTextFileAtomic(copy, a_text, &recoveryError) != Result::Saved) {
			logger::error("Could not write {}: {}. Recovery failed: {}", PathText(a_path), error, recoveryError);
			return false;
		}
		const auto name = PathText(a_path.filename());
		logger::warn("Saving {} deferred ({}), recovery copy saved to {}", name, error, PathText(copy));
		Controller::Get().Notify(std::format("Dova Stash: {} saved to a recovery copy. Will retry.", name), true);
		Controller::SchedulePlayerFileRetry([this, path = a_path, version = ++revision, copy, previous, text = a_text, name](bool last) {
			if (_collectionRevision[path] != version) {
				PruneHistory(path, kMaxBackups);
				return true;  // another save or restore has superseded this one
			}
			// A delayed action must never overwrite an edit made outside the game or promote
			// a history entry that was changed in the meantime.
			const auto current = core::ReadTextFile(path);
			const auto staged = core::ReadTextFile(copy);
			if (current == previous && staged == text) {
				std::error_code ec;
				std::filesystem::rename(copy, path, ec);
				if (!ec) {
					logger::info("{} saved on retry", name);
					Controller::Get().Notify(std::format("Dova Stash: {} saved on retry", name));
					return true;
				}
			}
			if (!last && (!current || current == previous) && (!staged || staged == text)) {
				return false;
			}
			PruneHistory(path, kMaxBackups);
			logger::warn("Could not promote {} to {}. Left both files untouched", PathText(copy), PathText(path));
			Controller::Get().Notify(std::format("Dova Stash: {} still unsaved. Check {}.", name, PathText(copy.filename())), true);
			return true;
		});
		return true;
	}

	bool Store::KeepInHistory(const std::filesystem::path& a_file, bool a_remove, std::string_view a_context)
	{
		std::error_code ec;
		const bool      exists = std::filesystem::exists(a_file, ec);
		if (ec) {
			logger::error("{}: cannot check {}: {}", a_context, Utf8(a_file), ec.message());
			return false;
		}
		return !exists || AddToHistory(a_file, a_file, a_remove, Timestamp(), a_context);
	}

	bool Store::BackupPlayerLayout(const core::FormRef& a_cell) const
	{
		return !LayoutPending(a_cell) && KeepInHistory(LayoutPath(a_cell), false, "Backup");
	}

	bool Store::BackupAndRemovePlayerLayout(const core::FormRef& a_cell) const
	{
		const bool ok = !LayoutPending(a_cell) && KeepInHistory(LayoutPath(a_cell), true, "Reset");
		if (ok) {
			IndexHomeCells(a_cell, nullptr);  // its extra cells belong to no home any more
			IndexFilterUses(a_cell, nullptr);  // a reset home uses no filter
		}
		return ok;
	}

	bool Store::BackupFile(const std::filesystem::path& a_path, std::string_view a_context)
	{
		return KeepInHistory(a_path, false, a_context);
	}

	// --- the player data folder (DESIGN §6.6) -----------------------------------------------------------

	namespace
	{
		// A file's last write in the file clock's own ticks (exact: a copy keeps it), or nullopt when there is no file.
		std::optional<std::int64_t> FileTicks(const std::filesystem::path& a_path)
		{
			std::error_code ec;
			if (!std::filesystem::is_regular_file(a_path, ec) || ec) {
				return std::nullopt;
			}
			const auto time = std::filesystem::last_write_time(a_path, ec);
			if (ec) {
				return std::nullopt;
			}
			return static_cast<std::int64_t>(time.time_since_epoch().count());
		}

		// Seconds since 1970 of a file's last write. MSVC's file clock counts 100 ns ticks from 1601 (FILETIME);
		// converted by hand, as clock_cast would load the time zone database.
		std::optional<std::int64_t> WriteTime(const std::filesystem::path& a_path)
		{
			std::error_code ec;
			const auto      time = std::filesystem::last_write_time(a_path, ec);
			if (ec) {
				return std::nullopt;
			}
			constexpr std::int64_t kFrom1601To1970 = 11644473600;
			return std::chrono::duration_cast<std::chrono::seconds>(time.time_since_epoch()).count() - kFrom1601To1970;
		}

		std::string LocalDate(std::int64_t a_time)
		{
			const auto time = static_cast<std::time_t>(a_time);
			std::tm    local{};
			if (localtime_s(&local, &time) != 0) {
				return "?"s;
			}
			char buffer[32]{};
			std::strftime(buffer, sizeof(buffer), "%Y-%m-%d %H:%M", &local);
			return buffer;
		}

		// The history stamp of a file's last write (a legacy copy adopted into the history keeps its own time).
		std::string StampOf(const std::filesystem::path& a_path)
		{
			const auto seconds = WriteTime(a_path);
			if (!seconds) {
				return Timestamp();
			}
			const auto time = static_cast<std::time_t>(*seconds);
			std::tm    local{};
			if (localtime_s(&local, &time) != 0) {
				return Timestamp();
			}
			char buffer[32]{};
			std::strftime(buffer, sizeof(buffer), "%Y%m%d-%H%M%S", &local);
			return buffer;
		}

		std::optional<Store::HomeBackup> DescribeBackup(const std::filesystem::path& a_path, bool a_history)
		{
			std::error_code ec;
			if (!std::filesystem::is_regular_file(a_path, ec) || ec) {
				return std::nullopt;
			}
			Store::HomeBackup backup;
			backup.path = a_path;
			backup.history = a_history;
			backup.time = WriteTime(a_path).value_or(0);
			backup.date = backup.time > 0 ? LocalDate(backup.time) : "?"s;
			return backup;
		}

		// Temp file + rename (retried while a sync client such as OneDrive holds the target): never half a file.
		bool ReplaceFile(const std::filesystem::path& a_temp, const std::filesystem::path& a_path)
		{
			std::error_code ec;
			for (int attempt = 0; attempt < 4; ++attempt) {
				if (attempt > 0) {
					std::this_thread::sleep_for(std::chrono::milliseconds(50));
				}
				ec.clear();
				std::filesystem::rename(a_temp, a_path, ec);
				if (!ec) {
					return true;
				}
			}
			std::filesystem::remove(a_temp, ec);
			return false;
		}

		bool WriteTextAtomic(const std::filesystem::path& a_path, std::string_view a_text)
		{
			std::string error;
			if (!core::WriteTextFileAtomic(a_path, a_text, &error)) {
				logger::error("Could not write {}: {}", Store::PathText(a_path), error);
				return false;
			}
			return true;
		}

		// A copy that keeps the source's write time (CopyFile does), written as a temp file and renamed.
		bool CopyAtomic(const std::filesystem::path& a_from, const std::filesystem::path& a_to)
		{
			std::error_code ec;
			std::filesystem::create_directories(a_to.parent_path(), ec);
			auto temp = a_to;
			temp += ".tmp";
			if (!std::filesystem::copy_file(a_from, temp, std::filesystem::copy_options::overwrite_existing, ec) || ec) {
				std::filesystem::remove(temp, ec);
				return false;
			}
			return ReplaceFile(temp, a_to);
		}

		struct Redirect
		{
			std::optional<std::filesystem::path> dir;
			std::optional<std::filesystem::path> legacy;
		};

		Redirect& Redirected()
		{
			static Redirect redirect;
			return redirect;
		}

		const std::filesystem::path& DocumentsPlayerDir()
		{
			static const std::filesystem::path dir = [] {
				auto path = core::PlayerDataDir(SKSE::log::log_directory(), Root());  // Documents/My Games/<edition>/SKSE, as for the log
				if (path == Root()) {
					logger::warn("Player data: Documents not found; setups, templates and filters stay under {} (under MO2: the overwrite folder)",
						Store::kRoot);
				} else {
					logger::info("Player data: {}", Utf8(path));
				}
				return path;
			}();
			return dir;
		}
	}

	std::string Store::PathText(const std::filesystem::path& a_path)
	{
		return Utf8(a_path);
	}

	void Store::RedirectPlayerData(std::filesystem::path a_dir, std::filesystem::path a_legacy)
	{
		logger::info("Player data: {} (test run; legacy files from {})", Utf8(a_dir), Utf8(a_legacy));
		Redirected() = Redirect{ std::move(a_dir), std::move(a_legacy) };
	}

	std::filesystem::path Store::PlayerDir()
	{
		const auto& redirect = Redirected();
		return redirect.dir ? *redirect.dir : DocumentsPlayerDir();
	}

	std::filesystem::path Store::LegacyDir()
	{
		const auto& redirect = Redirected();
		return redirect.legacy ? *redirect.legacy : Root();
	}

	bool Store::PlayerDataOutsideData()
	{
		return PlayerDir() != LegacyDir();
	}

	std::filesystem::path Store::PlayerFile(std::string_view a_relative)
	{
		auto path = PlayerDir() / std::filesystem::path(std::u8string(a_relative.begin(), a_relative.end()));
		return path.make_preferred();
	}

	std::optional<core::ContainerHistory> Store::LoadContainerHistory(std::uint32_t a_character)
	{
		const auto path = PlayerFile(std::format("Availability/{:08X}.json", a_character));
		std::error_code ec;
		if (!std::filesystem::exists(path, ec) && !ec) {
			return core::ContainerHistory{};
		}
		auto record = core::ParseContainerHistory(ReadBytes(path).value_or(""s));
		if (!record) {
			logger::warn("Availability: cannot read {}, leaving it untouched", Utf8(path));
		}
		return record;
	}

	bool Store::SaveContainerHistory(std::uint32_t a_character, const core::ContainerHistory& a_history)
	{
		const auto path = PlayerFile(std::format("Availability/{:08X}.json", a_character));
		if (!WriteTextAtomic(path, core::SerializeContainerHistory(a_history))) {
			logger::warn("Availability: could not write {}", Utf8(path));
			return false;
		}
		logger::debug("Availability: saved {} container(s) in {}", a_history.size(), Utf8(path));
		return true;
	}

	std::vector<Store::HomeBackup> Store::History(const std::filesystem::path& a_file)
	{
		std::vector<HomeBackup> out;
		const auto              names = FolderNames(a_file.parent_path());
		for (const auto& name : core::HistoryOf(Utf8(a_file.filename()), names)) {
			if (auto backup = DescribeBackup(PathIn(a_file.parent_path(), name), true)) {
				out.push_back(std::move(*backup));
			}
		}
		// Newest first, by the time its content was saved (a copy keeps it).
		std::ranges::sort(out, [](const HomeBackup& a_lhs, const HomeBackup& a_rhs) {
			return a_lhs.time != a_rhs.time ? a_lhs.time > a_rhs.time : a_lhs.path > a_rhs.path;
		});
		return out;
	}

	void Store::MigrateLegacy() const
	{
		if (!PlayerDataOutsideData()) {
			return;
		}
		const auto player = PlayerDir();
		const auto legacy = LegacyDir();
		const auto backups = player / std::string(core::kLegacyBackupsFolder);
		const auto recordPath = player / std::string(core::kMigrationFileName);
		auto       record = core::ParseMigrationRecord(ReadBytes(recordPath).value_or(""s));
		const auto recordBefore = record;
		const auto u8path = [](std::string_view a_relative) { return std::filesystem::path(std::u8string(a_relative.begin(), a_relative.end())); };
		std::map<std::filesystem::path, std::vector<std::string>> listings;  // folder -> its file names (listed once)
		const auto names = [&](const std::filesystem::path& a_dir) -> const std::vector<std::string>& {
			auto it = listings.find(a_dir);
			if (it == listings.end()) {
				it = listings.emplace(a_dir, FolderNames(a_dir)).first;
			}
			return it->second;
		};
		std::vector<std::string> brought;
		std::size_t              failed = 0;

		// One file, by its path relative to both folders ("Layouts/x.json"); `a_copies`: Backups/ may hold a copy of it.
		const auto migrate = [&](const std::string& a_relative, bool a_copies) {
			const auto dataFile = legacy / u8path(a_relative);
			const auto target = player / u8path(a_relative);
			const auto name = Utf8(dataFile.filename());
			const auto copyFile = PathIn(backups, name);
			const auto dataKey = "Data/" + a_relative;
			const auto copyKey = "Backups/" + name;
			core::LegacyFiles files;
			files.data = FileTicks(dataFile);
			files.dataHistory = !core::HistoryOf(name, names(dataFile.parent_path())).empty();
			files.backups = a_copies ? FileTicks(copyFile) : std::nullopt;
			const auto source = core::PickLegacySource(files);
			if (source != core::LegacySource::None) {
				const bool  fromData = source == core::LegacySource::Data;
				const auto& from = fromData ? dataFile : copyFile;
				const auto& key = fromData ? dataKey : copyKey;
				const auto  recorded = record.find(key);
				const auto  newest = NewestHistory(target);
				const auto  step = core::DecideMigration({ .legacy = fromData ? files.data : files.backups,
					 .recorded = recorded != record.end() ? std::optional(recorded->second) : std::nullopt,
					 .primary = FileTicks(target),
					 .newestHistory = newest ? FileTicks(*newest) : std::nullopt });
				if (step != core::MigrationStep::Keep) {
					if (step == core::MigrationStep::CopyOverPrimary && !KeepInHistory(target, false, "Player data")) {
						++failed;
						return;  // tried again at the next start (nothing recorded)
					}
					if (!CopyAtomic(from, target)) {
						logger::error("Player data: could not copy {} to {}; it is tried again at the next start", Utf8(from), Utf8(target));
						++failed;
						return;
					}
					logger::info("Player data: {} brought over from {}{}", a_relative, Utf8(from),
						step == core::MigrationStep::CopyOverPrimary ? " (newer; the file there went to its history)" : "");
					brought.push_back(a_relative);
				} else {
					logger::debug("Player data: {} under Data is not brought over (already here, or this file was reset or is newer)", a_relative);
				}
			}
			if (files.data) {
				record[dataKey] = *files.data;
			}
			if (files.backups) {
				record[copyKey] = *files.backups;
			}
		};

		const auto isJson = [](const std::string& a_name) { return a_name.size() > 5 && core::IEquals(std::string_view(a_name).substr(a_name.size() - 5), ".json"); };
		// Layouts: Data's, and the copies in Backups (a layout whose Data file is gone: MO2's overwrite folder cleared).
		std::set<std::string> layouts;
		for (const auto& name : names(legacy / "Layouts")) {
			if (isJson(name)) {
				layouts.insert(name);
			}
		}
		for (const auto& name : names(backups)) {
			if (isJson(name) && !core::IEquals(name, core::kFiltersFileName) && !core::IEquals(name, core::kOutfitsFileName)) {
				layouts.insert(name);
			}
		}
		for (const auto& name : layouts) {
			migrate("Layouts/" + name, true);
		}
		// Save as template (any folder below Templates/User, as the catalogue reads it).
		{
			const auto      root = legacy / "Templates" / "User";
			std::error_code ec;
			for (auto it = std::filesystem::recursive_directory_iterator(root, std::filesystem::directory_options::skip_permission_denied, ec);
				 !ec && it != std::filesystem::recursive_directory_iterator(); it.increment(ec)) {
				std::error_code fileEc;
				if (it->is_regular_file(fileEc) && isJson(Utf8(it->path().filename()))) {
					migrate("Templates/User/" + Utf8(it->path().lexically_relative(root)), false);
				}
			}
		}
		migrate(std::string(core::kFiltersFileName), true);
		migrate(std::string(core::kOutfitsFileName), true);
		migrate("Settings.json", false);

		// The Backups folder is consumed: its history entries join their file's history (one set per file), and each
		// latest copy joins it too unless the file or its newest entry says the same. The folder goes when empty.
		std::size_t adopted = 0;
		std::set<std::filesystem::path> touched;
		const auto folderFor = [&](std::string_view a_file) {
			return core::IEquals(a_file, core::kFiltersFileName) || core::IEquals(a_file, core::kOutfitsFileName) ? player : player / "Layouts";
		};
		for (const auto& name : FolderNames(backups)) {
			const auto from = PathIn(backups, name);
			if (const auto file = core::HistoryFileOf(name)) {
				const auto to = PathIn(folderFor(*file), name);
				std::error_code ec;
				if (std::filesystem::exists(to, ec)) {
					continue;  // the same entry is there already: leave this one
				}
				std::filesystem::create_directories(to.parent_path(), ec);
				std::filesystem::rename(from, to, ec);
				if (ec) {
					logger::warn("Player data: could not move {} to {}: {}", Utf8(from), Utf8(to), ec.message());
					continue;
				}
				touched.insert(PathIn(folderFor(*file), *file));
				++adopted;
			} else if (isJson(name)) {
				const auto target = PathIn(folderFor(name), name);
				const auto mine = ReadBytes(from);
				const auto theirs = ReadBytes(target);
				if (mine && theirs && *mine == *theirs) {
					std::error_code ec;
					std::filesystem::remove(from, ec);  // it is the file itself now
					continue;
				}
				std::error_code ec;
				std::filesystem::create_directories(target.parent_path(), ec);
				if (AddToHistory(target, from, true, StampOf(from), "Player data")) {
					touched.insert(target);
					++adopted;
				}
			}
		}
		for (const auto& file : touched) {
			PruneHistory(file, kMaxBackups);
		}
		{
			std::error_code ec;
			if (std::filesystem::is_directory(backups, ec) && std::filesystem::is_empty(backups, ec)) {
				std::filesystem::remove(backups, ec);
			}
		}

		if (record != recordBefore && !WriteTextAtomic(recordPath, core::SerializeMigrationRecord(record))) {
			logger::warn("Player data: could not write {}", Utf8(recordPath));
		}
		if (!brought.empty() || adopted > 0 || failed > 0) {
			logger::info("Player data: {} file(s) brought over from {} and Backups, {} backup(s) moved into their history, {} failed (see above)",
				brought.size(), Utf8(legacy), adopted, failed);
		}
	}

	void Store::ExpireRemovedHistory() const
	{
		if (!PlayerDataOutsideData()) {
			return;  // under Data, as before this folder existed: nothing is deleted on its own
		}
		const auto cutoff = core::StampDaysBefore(Timestamp(), core::kRemovedHistoryDays);
		for (const auto& dir : { PlayerFile("Layouts"), PlayerFile("Templates/User") }) {
			for (const auto& name : core::ExpiredHistory(FolderNames(dir), cutoff)) {
				std::error_code ec;
				std::filesystem::remove(PathIn(dir, name), ec);
				if (ec) {
					logger::warn("Could not delete old backup {}: {}", name, ec.message());
				} else {
					logger::info("Deleted {}: its file was reset or removed more than {} days ago", name, core::kRemovedHistoryDays);
				}
			}
		}
	}

	// --- a home's setup history ---------------------------------------------------------------------------

	void Store::KeepHomeBackupHistoryNext(const core::FormRef& a_cell) const
	{
		HistoryKept().erase(core::LayoutFileName(a_cell));
	}

	std::optional<Store::HomeBackup> Store::LatestHomeBackup(const core::FormRef& a_cell) const
	{
		if (HasPlayerLayoutFile(a_cell)) {
			return std::nullopt;
		}
		auto history = History(LayoutPath(a_cell));
		if (history.empty()) {
			return std::nullopt;
		}
		history.front().history = false;
		return std::move(history.front());
	}

	std::vector<Store::HomeBackup> Store::HomeBackups(const core::FormRef& a_cell) const
	{
		auto history = History(LayoutPath(a_cell));
		if (!history.empty() && !HasPlayerLayoutFile(a_cell)) {
			history.front().history = false;  // Restore last setup
		}
		return history;
	}

	bool Store::HomeBackupMatches(const std::filesystem::path& a_path, const core::Layout& a_layout) const
	{
		core::Diagnostics           diags;
		std::optional<core::Layout> copy;
		try {
			copy = core::LoadLayoutFile(a_path, "Layouts/" + Utf8(a_path.filename()), diags);
		} catch (const std::exception& e) {
			logger::debug("Home backup {}: {}", Utf8(a_path), e.what());
		}
		if (!copy) {
			logger::debug("Home backup {} could not be read to compare it with the current setup", Utf8(a_path));
			return false;
		}
		return core::SameSetup(*copy, a_layout);
	}

	std::optional<core::Layout> Store::LoadHomeBackup(const core::FormRef& a_cell, const std::filesystem::path& a_path) const
	{
		core::Diagnostics           diags;
		std::optional<core::Layout> layout;
		try {
			layout = core::LoadLayoutFile(a_path, "Layouts/" + Utf8(a_path.filename()), diags);
		} catch (const std::exception& e) {
			logger::error("Home backup {}: {}", Utf8(a_path), e.what());
		}
		LogDiagnostics(diags, "Home backup");
		if (!layout) {
			logger::error("Home backup {} could not be parsed; it is not used (and left as it is)", Utf8(a_path));
			return std::nullopt;
		}
		if (layout->cell && *layout->cell != a_cell) {
			logger::warn("Home backup {} declares cell {}; it is used for {} (the file name decides)", Utf8(a_path), layout->cell->ToString(), a_cell.ToString());
		}
		layout->cell = a_cell;
		core::Diagnostics catDiags;
		core::ValidateLayoutCategories(*layout, *_categories, Utf8(a_path.filename()), catDiags);
		LogDiagnostics(catDiags, "Home backup");
		return layout;
	}

	namespace
	{
		std::string AckCellKey(const core::FormRef& a_cell)
		{
			return core::ToLower(a_cell.ToString());
		}
	}

	void Store::LoadWarningAcks()
	{
		_warningAcks.clear();
		const auto path = PlayerFile("WarningAcks.json");
		std::error_code ec;
		if (!std::filesystem::exists(path, ec) || ec) {
			return;
		}
		std::string error;
		const auto  text = core::ReadTextFile(path, &error);
		if (!text) {
			logger::warn("Warning acks: cannot read {}: {}", PathText(path), error);
			return;
		}
		const auto doc = nlohmann::json::parse(*text, nullptr, false, true);
		if (doc.is_discarded() || !doc.is_object()) {
			logger::warn("Warning acks: {} is not a JSON object (ignored)", PathText(path));
			return;
		}
		for (const auto& [k, v] : doc.items()) {
			if (v.is_string()) {
				_warningAcks[core::ToLower(k)] = v.get<std::string>();
			}
		}
		logger::debug("Warning acks: {} home(s) loaded", _warningAcks.size());
	}

	void Store::SaveWarningAcks()
	{
		const auto path = PlayerFile("WarningAcks.json");
		nlohmann::json doc = nlohmann::json::object();
		for (const auto& [k, v] : _warningAcks) {
			doc[k] = v;
		}
		std::string error;
		if (!core::WriteTextFileAtomic(path, doc.dump(2) + '\n', &error)) {
			logger::warn("Warning acks: could not write {}: {}", PathText(path), error);
		}
	}

	bool Store::IsWarningAcknowledged(const core::FormRef& a_cell, std::string_view a_signature) const
	{
		if (a_signature.empty()) {
			return true;
		}
		const auto it = _warningAcks.find(AckCellKey(a_cell));
		return it != _warningAcks.end() && it->second == a_signature;
	}

	bool Store::HasWarningAck(const core::FormRef& a_cell) const
	{
		return _warningAcks.contains(AckCellKey(a_cell));
	}

	void Store::AcknowledgeWarning(const core::FormRef& a_cell, std::string_view a_signature)
	{
		if (a_signature.empty()) {
			return;
		}
		auto& slot = _warningAcks[AckCellKey(a_cell)];
		if (slot == a_signature) {
			return;
		}
		slot = std::string(a_signature);
		SaveWarningAcks();
	}

	void Store::ClearWarningAck(const core::FormRef& a_cell)
	{
		if (_warningAcks.erase(AckCellKey(a_cell)) > 0) {
			SaveWarningAcks();
		}
	}
}
