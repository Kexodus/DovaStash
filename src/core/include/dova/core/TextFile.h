#pragma once

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>

namespace dova::core
{
	// Text is kept byte-for-byte, including any BOM. On Windows these use OS file handles,
	// independent of the CRT stream limit shared with the game and other plugins.
	// On failure a_error names the failing operation and includes the OS error code.
	[[nodiscard]] std::optional<std::string> ReadTextFile(const std::filesystem::path& a_path, std::string* a_error = nullptr);
	[[nodiscard]] bool WriteTextFileAtomic(const std::filesystem::path& a_path, std::string_view a_text, std::string* a_error = nullptr);

	// One attempt without sleeping, for callers that can retry a busy destination on a later tick.
	enum class AtomicWriteResult { Saved, Busy, Failed };
	[[nodiscard]] AtomicWriteResult TryWriteTextFileAtomic(const std::filesystem::path& a_path, std::string_view a_text, std::string* a_error = nullptr);
}
