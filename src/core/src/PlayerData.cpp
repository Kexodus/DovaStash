#include "dova/core/PlayerData.h"

#include "dova/core/FormRef.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <set>

#include <nlohmann/json.hpp>

namespace dova::core
{
	namespace
	{
		constexpr std::string_view kBak = ".bak";
		constexpr std::size_t      kStampSize = 15;  // YYYYMMDD-HHMMSS
		constexpr std::string_view kMigrationSchema = "dovastash-migration-1";

		bool IsDigits(std::string_view a_text)
		{
			return !a_text.empty() && std::ranges::all_of(a_text, [](char c) { return c >= '0' && c <= '9'; });
		}

		bool IsStamp(std::string_view a_text)
		{
			return a_text.size() == kStampSize && a_text[8] == '-' && IsDigits(a_text.substr(0, 8)) && IsDigits(a_text.substr(9));
		}

		int ToInt(std::string_view a_digits)
		{
			int value = 0;
			for (const char c : a_digits) {
				if (value > 100'000'000) {
					break;  // a silly suffix: large is all that matters
				}
				value = value * 10 + (c - '0');
			}
			return value;
		}

		// "<stamp>[-n]" -> key
		std::optional<HistoryKey> ParseSuffix(std::string_view a_suffix)
		{
			if (a_suffix.size() < kStampSize || !IsStamp(a_suffix.substr(0, kStampSize))) {
				return std::nullopt;
			}
			HistoryKey key{ std::string(a_suffix.substr(0, kStampSize)), 0 };
			if (a_suffix.size() == kStampSize) {
				return key;
			}
			if (a_suffix[kStampSize] != '-' || !IsDigits(a_suffix.substr(kStampSize + 1))) {
				return std::nullopt;
			}
			key.n = ToInt(a_suffix.substr(kStampSize + 1));
			return key;
		}

		std::vector<std::pair<HistoryKey, std::string>> Entries(std::string_view a_file, std::span<const std::string> a_names)
		{
			std::vector<std::pair<HistoryKey, std::string>> out;
			for (const auto& name : a_names) {
				if (auto key = ParseHistoryName(a_file, name)) {
					out.emplace_back(std::move(*key), name);
				}
			}
			std::ranges::sort(out);
			return out;
		}
	}

	std::filesystem::path PlayerDataDir(const std::optional<std::filesystem::path>& a_logDir, const std::filesystem::path& a_legacyDir)
	{
		if (!a_logDir || a_logDir->empty()) {
			return a_legacyDir;
		}
		return *a_logDir / std::string(kPlayerDataFolder);
	}

	std::optional<HistoryKey> ParseHistoryName(std::string_view a_file, std::string_view a_name)
	{
		if (a_file.empty() || a_name.size() <= a_file.size() + 1 + kBak.size() || !IEquals(a_name.substr(0, a_file.size()), a_file) ||
			a_name[a_file.size()] != '.' || !IEquals(a_name.substr(a_name.size() - kBak.size()), kBak)) {
			return std::nullopt;
		}
		return ParseSuffix(a_name.substr(a_file.size() + 1, a_name.size() - a_file.size() - 1 - kBak.size()));
	}

	std::optional<std::string> HistoryFileOf(std::string_view a_name)
	{
		if (a_name.size() <= kBak.size() || !IEquals(a_name.substr(a_name.size() - kBak.size()), kBak)) {
			return std::nullopt;
		}
		const auto stem = a_name.substr(0, a_name.size() - kBak.size());
		// "<file>.<stamp>"
		if (stem.size() > kStampSize + 1 && stem[stem.size() - kStampSize - 1] == '.' && IsStamp(stem.substr(stem.size() - kStampSize))) {
			return std::string(stem.substr(0, stem.size() - kStampSize - 1));
		}
		// "<file>.<stamp>-<n>"
		const auto dash = stem.rfind('-');
		if (dash == std::string_view::npos || !IsDigits(stem.substr(dash + 1)) || dash < kStampSize + 2) {
			return std::nullopt;
		}
		const auto stampAt = dash - kStampSize;
		if (stem[stampAt - 1] != '.' || !IsStamp(stem.substr(stampAt, kStampSize))) {
			return std::nullopt;
		}
		return std::string(stem.substr(0, stampAt - 1));
	}

	std::vector<std::string> HistoryOf(std::string_view a_file, std::span<const std::string> a_names)
	{
		std::vector<std::string> out;
		for (auto& [key, name] : Entries(a_file, a_names)) {
			out.push_back(std::move(name));
		}
		return out;
	}

	std::vector<std::string> HistoryToPrune(std::string_view a_file, std::span<const std::string> a_names, std::size_t a_keep)
	{
		auto history = HistoryOf(a_file, a_names);
		if (history.size() <= a_keep) {
			return {};
		}
		history.resize(history.size() - a_keep);
		return history;
	}

	std::vector<std::string> ExpiredHistory(std::span<const std::string> a_names, std::string_view a_cutoff)
	{
		std::set<std::string> present;
		for (const auto& name : a_names) {
			present.insert(ToLower(name));
		}
		std::map<std::string, std::vector<std::string>> groups;
		for (const auto& name : a_names) {
			if (auto file = HistoryFileOf(name); file && !present.contains(ToLower(*file))) {
				groups[ToLower(*file)].push_back(name);
			}
		}
		std::vector<std::string> out;
		for (const auto& [file, names] : groups) {
			const auto entries = Entries(file, names);
			if (!entries.empty() && entries.back().first.stamp < a_cutoff) {
				for (const auto& [key, name] : entries) {
					out.push_back(name);
				}
			}
		}
		return out;
	}

	std::string StampDaysBefore(std::string_view a_stamp, int a_days)
	{
		if (!IsStamp(a_stamp)) {
			return std::string(a_stamp);
		}
		using namespace std::chrono;
		const year_month_day date{ year{ ToInt(a_stamp.substr(0, 4)) }, month{ static_cast<unsigned>(ToInt(a_stamp.substr(4, 2))) },
			day{ static_cast<unsigned>(ToInt(a_stamp.substr(6, 2))) } };
		if (!date.ok()) {
			return std::string(a_stamp);
		}
		const year_month_day before{ sys_days{ date } - days{ a_days } };
		char                 buffer[16]{};
		std::snprintf(buffer, sizeof(buffer), "%04d%02u%02u", static_cast<int>(before.year()), static_cast<unsigned>(before.month()),
			static_cast<unsigned>(before.day()));
		return std::string(buffer) + std::string(a_stamp.substr(8));
	}

	LegacySource PickLegacySource(const LegacyFiles& a_files)
	{
		if (a_files.data && a_files.backups) {
			return *a_files.backups > *a_files.data ? LegacySource::Backups : LegacySource::Data;
		}
		if (a_files.data) {
			return LegacySource::Data;
		}
		if (a_files.backups && !a_files.dataHistory) {
			return LegacySource::Backups;
		}
		return LegacySource::None;
	}

	MigrationStep DecideMigration(const MigrationState& a_state)
	{
		if (!a_state.legacy) {
			return MigrationStep::Keep;
		}
		if (a_state.recorded && *a_state.recorded == *a_state.legacy) {
			return MigrationStep::Keep;  // looked at before and unchanged since: what happened to the file since is the player's doing
		}
		std::optional<std::int64_t> newest = a_state.primary;
		if (a_state.newestHistory && (!newest || *a_state.newestHistory > *newest)) {
			newest = a_state.newestHistory;
		}
		if (newest && *a_state.legacy <= *newest) {
			return MigrationStep::Keep;  // the player data folder already has it, or something newer
		}
		return a_state.primary ? MigrationStep::CopyOverPrimary : MigrationStep::Copy;
	}

	std::optional<ContainerHistory> ParseContainerHistory(std::string_view a_text)
	{
		const auto doc = nlohmann::json::parse(a_text, nullptr, false);
		if (!doc.is_object() || !doc.contains("containers") || !doc["containers"].is_object()) {
			return std::nullopt;
		}
		ContainerHistory result;
		for (const auto& [key, value] : doc["containers"].items()) {
			const auto ref = FormRef::Parse(key);
			const auto cell = value.is_string() ? FormRef::Parse(value.get_ref<const std::string&>()) : std::nullopt;
			if (!ref || !cell || !result.emplace(*ref, *cell).second) {
				return std::nullopt;  // never overwrite unreadable data
			}
		}
		return result;
	}

	std::string SerializeContainerHistory(const ContainerHistory& a_history)
	{
		nlohmann::json doc;
		auto& containers = doc["containers"] = nlohmann::json::object();
		for (const auto& [ref, cell] : a_history) {
			containers[ref.ToString()] = cell.ToString();
		}
		return doc.dump(1, '\t') + "\n";
	}

	MigrationRecord ParseMigrationRecord(std::string_view a_text)
	{
		MigrationRecord record;
		const auto      doc = nlohmann::json::parse(a_text, nullptr, false, true);
		if (!doc.is_object()) {
			return record;
		}
		const auto files = doc.find("files");
		if (files == doc.end() || !files->is_object()) {
			return record;
		}
		for (const auto& [name, time] : files->items()) {
			if (time.is_number_integer()) {
				record[name] = time.get<std::int64_t>();
			}
		}
		return record;
	}

	std::string SerializeMigrationRecord(const MigrationRecord& a_record)
	{
		nlohmann::ordered_json doc;
		doc["$schema"] = std::string(kMigrationSchema);
		doc["note"] = "Files Dova Stash brought over from Data/SKSE/Plugins/DovaStash and Backups/, with their write times then. "
		              "A file listed here is not brought over again unless it changed since.";
		auto& files = doc["files"] = nlohmann::ordered_json::object();
		for (const auto& [name, time] : a_record) {
			files[name] = time;
		}
		return doc.dump(1, '\t') + "\n";
	}
}
