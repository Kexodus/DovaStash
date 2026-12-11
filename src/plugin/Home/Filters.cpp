// The player's filters (DESIGN §7.3): Filters.json in the player data folder (Documents/My Games/<edition>/SKSE/
// DovaStash, DESIGN §6.6), a categories file of "user.*" categories written by the category picker's Advanced builder,
// with its history next to it ("Filters.json.<stamp>.bak").
//
// - Missing (deleted by hand) with a history, or broken: the newest copy is offered (the picker's Advanced head,
//   RestoreFilters).
// - A broken file (it does not parse, or an entry has errors) is never written: its good entries still load, and
//   saving a filter is refused until it is fixed or the copy restored (the broken file goes to history first).
// - Every write replaces the file atomically; the first write of a session keeps the previous file in its history
//   (Store::KeepInHistory: newest Store::kMaxBackups, never two alike in a row).

#include "Home/Store.h"

#include "Log.h"

#include <fstream>
#include <thread>
#include <sstream>

namespace dova::home
{
	namespace
	{
		std::filesystem::path FiltersPath()
		{
			return Store::PlayerFile(core::kFiltersFileName);
		}

		// The newest copy in Filters.json's history.
		std::optional<std::filesystem::path> FiltersCopyPath()
		{
			const auto history = Store::History(FiltersPath());
			return history.empty() ? std::nullopt : std::optional(history.front().path);
		}

		std::optional<std::string> ReadText(const std::filesystem::path& a_path)
		{
			std::ifstream in(a_path, std::ios::binary);
			if (!in) {
				return std::nullopt;
			}
			std::stringstream buffer;
			buffer << in.rdbuf();
			return buffer.str();
		}

		// Temp file + rename: a crash mid-write never leaves half a file.
		bool WriteText(const std::filesystem::path& a_path, const std::string& a_text)
		{
			std::error_code ec;
			std::filesystem::create_directories(a_path.parent_path(), ec);
			auto temp = a_path;
			temp += ".tmp";
			{
				std::ofstream out(temp, std::ios::binary | std::ios::trunc);
				out << a_text;
				if (!out) {
					return false;
				}
			}
			for (int attempt = 0; attempt < 3; ++attempt) {
				std::filesystem::rename(temp, a_path, ec);
				if (!ec) {
					return true;
				}
				std::this_thread::sleep_for(std::chrono::milliseconds(50));
			}
			std::filesystem::remove(temp, ec);
			return false;
		}

		bool Exists(const std::filesystem::path& a_path)
		{
			std::error_code ec;
			return std::filesystem::is_regular_file(a_path, ec) && !ec;
		}

		// Only "user.*" entries: Filters.json never redefines a shipped category.
		std::vector<core::CategoryDef> OnlyFilters(std::vector<core::CategoryDef> a_defs, std::string_view a_source)
		{
			std::erase_if(a_defs, [&](const core::CategoryDef& d) {
				if (core::IsUserCategoryId(d.id)) {
					return false;
				}
				logger::warn("Filters: {}: \"{}\" is not a filter id (user.*); skipped", a_source, d.id);
				return true;
			});
			return a_defs;
		}
	}

	void Store::LoadFilters()
	{
		_filters.clear();
		_filtersState = FiltersState::Ok;
		const auto path = FiltersPath();
		const auto copy = FiltersCopyPath();
		if (!Exists(path)) {
			if (copy && Exists(*copy)) {
				_filtersState = FiltersState::Missing;
				logger::warn("Filters: {} is missing; its copy {} is offered in the category picker", PathText(path), PathText(*copy));
			}
			return;
		}
		const auto text = ReadText(path);
		core::Diagnostics diags;
		if (text) {
			_filters = OnlyFilters(core::ParseCategoryText(*text, core::kFiltersFileName, diags), core::kFiltersFileName);
		}
		LogDiagnostics(diags, "Filters");
		if (!text || diags.HasErrors()) {
			// Never written again until fixed or restored; what parsed still works.
			_filtersState = FiltersState::Broken;
			logger::error("Filters: {} {}; it is left untouched and filters cannot be saved until it is fixed or its copy restored",
				PathText(path), text ? "has errors" : "cannot be read");
			return;
		}
		logger::info("Filters: {} loaded", _filters.size());
	}

	std::string Store::FiltersBackupDate() const
	{
		const auto copy = FiltersCopyPath();
		std::error_code ec;
		if (!copy || !Exists(*copy)) {
			return {};
		}
		const auto time = std::filesystem::last_write_time(*copy, ec);
		if (ec) {
			return {};
		}
		constexpr std::int64_t kFrom1601To1970 = 11644473600;
		const auto             seconds = static_cast<std::time_t>(std::chrono::duration_cast<std::chrono::seconds>(time.time_since_epoch()).count() - kFrom1601To1970);
		std::tm                local{};
		if (localtime_s(&local, &seconds) != 0) {
			return {};
		}
		char buffer[32]{};
		std::strftime(buffer, sizeof(buffer), "%Y-%m-%d %H:%M", &local);
		return buffer;
	}

	bool Store::WriteFilters(std::vector<core::CategoryDef> a_filters)
	{
		const auto text = core::SerializeFilters(a_filters);
		if (!_filtersBackedUp) {
			BackupFile(FiltersPath(), "Filters backup");  // this session's first write keeps the previous file in its history
			_filtersBackedUp = true;
		}
		if (!WriteText(FiltersPath(), text)) {
			logger::error("Filters: could not write {}", PathText(FiltersPath()));
			return false;
		}
		_filters = std::move(a_filters);
		_filtersState = FiltersState::Ok;
		CompileCategories();
		return true;
	}

	std::optional<std::string> Store::SaveFilter(core::CategoryDef a_filter)
	{
		if (_filtersState == FiltersState::Broken) {
			return "Filters.json has errors; fix it or restore its copy first"s;
		}
		if (!core::IsUserCategoryId(a_filter.id) || !core::IsValidCategoryId(a_filter.id)) {
			return std::format("\"{}\" is not a filter id", a_filter.id);
		}
		a_filter.source = std::string(core::kFiltersFileName);
		auto       filters = _filters;
		const auto it = std::ranges::find_if(filters, [&](const core::CategoryDef& d) { return core::IEquals(d.id, a_filter.id); });
		const bool replaced = it != filters.end();
		if (replaced) {
			*it = std::move(a_filter);
		} else {
			filters.push_back(std::move(a_filter));
		}
		const auto id = replaced ? it->id : filters.back().id;
		if (!WriteFilters(std::move(filters))) {
			return "Filters.json could not be written (see DovaStash.log)"s;
		}
		logger::info("Filters: {} {}", replaced ? "changed" : "added", id);
		return std::nullopt;
	}

	std::optional<std::string> Store::DeleteFilter(std::string_view a_id)
	{
		if (_filtersState == FiltersState::Broken) {
			return "Filters.json has errors; fix it or restore its copy first"s;
		}
		// The files' uses; the caller (Controller::DeleteFilter) has checked the homes in memory and the global keep rules.
		for (const auto& [cell, home] : _filterUses) {
			if (!core::CanDeleteFilter(home.uses, a_id)) {
				return std::format("{} uses it", core::LayoutFileName(cell));
			}
		}
		auto filters = _filters;
		if (std::erase_if(filters, [&](const core::CategoryDef& d) { return core::IEquals(d.id, a_id); }) == 0) {
			return std::format("no filter \"{}\"", a_id);
		}
		if (!WriteFilters(std::move(filters))) {
			return "Filters.json could not be written (see DovaStash.log)"s;
		}
		logger::info("Filters: deleted {}", a_id);
		return std::nullopt;
	}

	core::FilterImport Store::ImportFilters(std::span<const core::CategoryDef> a_filters)
	{
		if (_filtersState == FiltersState::Broken || a_filters.empty()) {
			return {};
		}
		// The player's filters are never replaced (DESIGN §7.3): same id and meaning is theirs, a clash comes in under a new
		// id and name and the template follows it.
		auto import = core::ImportFilters(_filters, a_filters);
		for (const auto& [from, to] : import.relinked) {
			logger::info("Filters: the template's {} is {} here", from, to);
		}
		if (import.added.empty()) {
			return import;
		}
		auto filters = _filters;
		for (auto f : import.added) {
			f.source = std::string(core::kFiltersFileName);
			logger::info("Filters: {} ({}) added from a template", f.id, f.name);
			filters.push_back(std::move(f));
		}
		if (!WriteFilters(std::move(filters))) {
			// Nothing added. The relinks stay: a template reference to a clashing id then names the new id, which matches
			// nothing until the filter is there (nothing moves), instead of the player's different filter (items would move
			// by a rule the template never meant).
			logger::warn("Filters: the template's {} filter(s) could not be added; its references to them match nothing", import.added.size());
			import.added.clear();
		}
		return import;
	}

	void Store::IndexFilterUses(const core::FormRef& a_cell, const core::Layout* a_layout) const
	{
		if (!a_layout) {
			_filterUses.erase(a_cell);
			return;
		}
		_filterUses[a_cell] = HomeFilterUses{ a_layout->name, core::FilterUsesOf(*a_layout, a_cell) };
	}

	void Store::IndexFilterUsesOfFile(const core::FormRef& a_cell, const std::filesystem::path& a_path) const
	{
		const auto text = ReadText(a_path);
		auto       uses = text ? core::FilterUsesInText(*text, a_cell) : std::vector<core::FilterUse>{};
		if (!uses.empty()) {
			logger::debug("Filters: {} does not parse; the {} filter(s) its text names stay in use", PathText(a_path.filename()), uses.size());
		}
		_filterUses[a_cell] = HomeFilterUses{ {}, std::move(uses) };
	}

	void Store::LogMissingFilters() const
	{
		std::vector<core::FilterUse> uses;
		for (const auto& [cell, home] : _filterUses) {
			uses.insert(uses.end(), home.uses.begin(), home.uses.end());
		}
		const auto global = core::FilterUsesOf(_globalKeep, std::nullopt);
		uses.insert(uses.end(), global.begin(), global.end());
		for (const auto& id : core::MissingFilters(uses, _categories)) {
			std::string where;
			for (const auto& u : core::UsesOf(uses, id)) {
				where += std::format("{}{} {}", where.empty() ? "" : ", ", core::ToString(u.kind), u.home ? core::LayoutFileName(*u.home) : "Settings.json"s);
			}
			logger::warn("Filters: {} is named ({}) but no filter has that id; kept as written, it matches nothing", id, where);
		}
	}

	bool Store::RestoreFilters()
	{
		const auto copy = FiltersCopyPath();
		if (!copy || !Exists(*copy)) {
			logger::warn("Filters: no copy to restore");
			return false;
		}
		const auto text = ReadText(*copy);
		core::Diagnostics diags;
		if (text) {
			(void)core::ParseCategoryText(*text, core::kFiltersFileName, diags);
		}
		if (!text || diags.HasErrors()) {
			LogDiagnostics(diags, "Filters copy");
			logger::error("Filters: the copy {} does not parse either; nothing restored", PathText(*copy));
			return false;
		}
		const auto path = FiltersPath();
		if (Exists(path) && !BackupFile(path, "Filters")) {
			return false;  // the file there now is kept before anything replaces it
		}
		if (!WriteText(path, *text)) {
			logger::error("Filters: could not write {}", PathText(path));
			return false;
		}
		LoadFilters();
		CompileCategories();
		logger::info("Filters: restored from {} ({} filters)", PathText(*copy), _filters.size());
		return true;
	}
}
