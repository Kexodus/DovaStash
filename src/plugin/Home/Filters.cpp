// The player's filters (DESIGN §7.3): Data/SKSE/Plugins/DovaStash/Filters.json, a categories file of "user.*"
// categories written by the category picker's Advanced builder, and its copy outside Data
// (Documents/My Games/<edition>/SKSE/DovaStash/Backups/Filters.json, history as "Filters.json.<stamp>.bak").
//
// - Missing with a copy outside Data, or broken: the copy is offered (the picker's Advanced head, RestoreFilters).
// - A broken file (it does not parse, or an entry has errors) is never written: its good entries still load, and
//   saving a filter is refused until it is fixed or the copy restored (the broken file is kept as a .bak first).
// - Every write replaces the file atomically and writes the copy; the first write of a session moves the previous
//   copy to history (newest Store::kMaxBackups kept).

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
			return std::filesystem::path{ Store::kRoot } / std::string(core::kFiltersFileName);
		}

		std::optional<std::filesystem::path> FiltersCopyPath()
		{
			const auto& dir = Store::BackupDir();
			return dir ? std::optional(*dir / std::string(core::kFiltersFileName)) : std::nullopt;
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
				logger::warn("Filters: {} is missing; its copy in {} is offered in the category picker", path.generic_string(), PathText(*copy));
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
				path.generic_string(), text ? "has errors" : "cannot be read");
			return;
		}
		logger::info("Filters: {} loaded", _filters.size());
		// A file from before this copy existed (or after the copy was lost): copy it once.
		if (copy && !Exists(*copy) && !WriteText(*copy, *text)) {
			logger::warn("Filters: could not write the copy {}", PathText(*copy));
		}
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
		if (!WriteText(FiltersPath(), text)) {
			logger::error("Filters: could not write {}", FiltersPath().generic_string());
			return false;
		}
		if (const auto copy = FiltersCopyPath()) {
			if (!_filtersBackedUp && Exists(*copy)) {
				BackupFile(*copy, "Filters backup");  // this session's first write keeps the previous copy in history
			}
			_filtersBackedUp = true;
			if (!WriteText(*copy, text)) {
				logger::warn("Filters: could not write the copy {}", PathText(*copy));
			}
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

	std::size_t Store::ImportFilters(std::span<const core::CategoryDef> a_filters)
	{
		if (_filtersState == FiltersState::Broken || a_filters.empty()) {
			return 0;
		}
		auto        filters = _filters;
		std::size_t added = 0;
		for (const auto& f : a_filters) {
			if (!core::IsUserCategoryId(f.id) || std::ranges::any_of(filters, [&](const core::CategoryDef& d) { return core::IEquals(d.id, f.id); })) {
				continue;
			}
			auto copy = f;
			copy.source = std::string(core::kFiltersFileName);
			filters.push_back(std::move(copy));
			++added;
			logger::info("Filters: {} added from a template", f.id);
		}
		if (added && !WriteFilters(std::move(filters))) {
			return 0;
		}
		return added;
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
			logger::error("Filters: could not write {}", path.generic_string());
			return false;
		}
		LoadFilters();
		CompileCategories();
		logger::info("Filters: restored from {} ({} filters)", PathText(*copy), _filters.size());
		return true;
	}
}
