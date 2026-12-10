// The player's saved outfits (core/Outfit.h, DESIGN §8.4 *Saved outfits*): Outfits.json in the player data folder
// (Documents/My Games/<edition>/SKSE/DovaStash, DESIGN §6.6), with its history next to it ("Outfits.json.<stamp>.bak").
// Kept exactly as Filters.json is (Home/Filters.cpp):
//
// - Missing (deleted by hand) with a history, or broken: the newest copy is offered (the outfit picker, RestoreOutfits).
// - A broken file (it does not parse, or an entry has errors) is never written: its good entries still load, and
//   saving an outfit is refused until it is fixed or the copy restored (the broken file goes to history first).
// - Every write replaces the file atomically; the first write of a session keeps the previous file in its history
//   (Store::KeepInHistory: newest Store::kMaxBackups, never two alike in a row).

#include "Home/Store.h"

#include "Log.h"

#include <fstream>
#include <sstream>
#include <thread>

namespace dova::home
{
	namespace
	{
		std::filesystem::path OutfitsPath()
		{
			return Store::PlayerFile(core::kOutfitsFileName);
		}

		// The newest copy in Outfits.json's history.
		std::optional<std::filesystem::path> OutfitsCopyPath()
		{
			const auto history = Store::History(OutfitsPath());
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
	}

	void Store::LoadOutfits()
	{
		_outfits = {};
		_outfitsState = FiltersState::Ok;
		const auto path = OutfitsPath();
		const auto copy = OutfitsCopyPath();
		if (!Exists(path)) {
			if (copy && Exists(*copy)) {
				_outfitsState = FiltersState::Missing;
				logger::warn("Outfits: {} is missing; its copy {} is offered in the outfit picker", PathText(path), PathText(*copy));
			}
			return;
		}
		const auto        text = ReadText(path);
		core::Diagnostics diags;
		auto              list = text ? core::ParseOutfitsText(*text, core::kOutfitsFileName, diags) : std::nullopt;
		LogDiagnostics(diags, "Outfits");
		if (list) {
			_outfits = std::move(*list);
		}
		if (!list || diags.HasErrors()) {
			// Never written again until fixed or restored; what parsed still works.
			_outfitsState = FiltersState::Broken;
			logger::error("Outfits: {} {}; it is left untouched and outfits cannot be saved until it is fixed or its copy restored",
				PathText(path), text ? "has errors" : "cannot be read");
			return;
		}
		logger::info("Outfits: {} loaded", _outfits.outfits.size());
	}

	std::string Store::OutfitsBackupDate() const
	{
		const auto      copy = OutfitsCopyPath();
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

	std::optional<std::string> Store::SaveOutfits(core::OutfitList a_list)
	{
		if (_outfitsState == FiltersState::Broken) {
			return "Outfits.json has errors; fix it or restore its copy first"s;
		}
		const auto text = core::SerializeOutfits(a_list);
		if (!_outfitsBackedUp) {
			BackupFile(OutfitsPath(), "Outfits backup");  // this session's first write keeps the previous file in its history
			_outfitsBackedUp = true;
		}
		if (!WriteText(OutfitsPath(), text)) {
			logger::error("Outfits: could not write {}", PathText(OutfitsPath()));
			return "Outfits.json could not be written (see DovaStash.log)"s;
		}
		_outfits = std::move(a_list);
		_outfitsState = FiltersState::Ok;
		return std::nullopt;
	}

	core::OutfitImport Store::ImportOutfits(const core::OutfitList& a_carried)
	{
		if (_outfitsState == FiltersState::Broken || a_carried.outfits.empty()) {
			return {};
		}
		auto list = _outfits;
		auto result = core::ImportOutfits(list, a_carried);
		if (result.added > 0) {
			if (const auto why = SaveOutfits(std::move(list))) {
				logger::warn("Outfits: a template's outfits were not added: {}", *why);
				return {};
			}
		}
		return result;
	}

	bool Store::RestoreOutfits()
	{
		const auto copy = OutfitsCopyPath();
		if (!copy || !Exists(*copy)) {
			logger::warn("Outfits: no copy to restore");
			return false;
		}
		const auto        text = ReadText(*copy);
		core::Diagnostics diags;
		const auto        list = text ? core::ParseOutfitsText(*text, core::kOutfitsFileName, diags) : std::nullopt;
		if (!list || diags.HasErrors()) {
			LogDiagnostics(diags, "Outfits copy");
			logger::error("Outfits: the copy {} does not parse either; nothing restored", PathText(*copy));
			return false;
		}
		const auto path = OutfitsPath();
		if (Exists(path) && !BackupFile(path, "Outfits")) {
			return false;  // the file there now is kept before anything replaces it
		}
		if (!WriteText(path, *text)) {
			logger::error("Outfits: could not write {}", PathText(path));
			return false;
		}
		LoadOutfits();
		logger::info("Outfits: restored from {} ({} outfits)", PathText(*copy), _outfits.outfits.size());
		return true;
	}
}
