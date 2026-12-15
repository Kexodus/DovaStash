#include "JsonUtil.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <memory>
#include <system_error>
#include <thread>

#ifdef _WIN32
#	ifndef NOMINMAX
#		define NOMINMAX
#	endif
#	ifndef WIN32_LEAN_AND_MEAN
#		define WIN32_LEAN_AND_MEAN
#	endif
#	include <Windows.h>
#else
#	include <cerrno>
#	include <cstdio>
#endif

namespace dova::core
{
	namespace
	{
		std::error_code LastError()
		{
#ifdef _WIN32
			return { static_cast<int>(::GetLastError()), std::system_category() };
#else
			return { errno ? errno : EIO, std::generic_category() };
#endif
		}

		bool Fail(std::string* a_error, const char* a_operation, std::error_code a_ec = LastError())
		{
			if (a_error) {
				*a_error = std::string(a_operation) + " (" + std::to_string(a_ec.value()) + "): " + a_ec.message();
			}
			return false;
		}

#ifdef _WIN32
		using File = std::unique_ptr<void, decltype(&::CloseHandle)>;

		File Open(const std::filesystem::path& a_path, DWORD a_access, DWORD a_disposition)
		{
			// A reader of the old version must not prevent a subsequent atomic replacement.
			const DWORD share = a_access == GENERIC_READ ? FILE_SHARE_READ | FILE_SHARE_DELETE : FILE_SHARE_READ;
			auto h = ::CreateFileW(a_path.c_str(), a_access, share, nullptr, a_disposition, FILE_ATTRIBUTE_NORMAL, nullptr);
			return File(h == INVALID_HANDLE_VALUE ? nullptr : h, &::CloseHandle);
		}
#endif

		bool WriteBytes(const std::filesystem::path& a_path, std::string_view a_text, bool* a_createdTemp, std::string* a_error)
		{
#ifdef _WIN32
			auto file = Open(a_path, GENERIC_WRITE, a_createdTemp ? CREATE_NEW : CREATE_ALWAYS);
#else
			std::unique_ptr<std::FILE, decltype(&std::fclose)> file(std::fopen(a_path.c_str(), a_createdTemp ? "wbx" : "wb"), &std::fclose);
#endif
			if (!file) {
				return Fail(a_error, a_createdTemp ? "open temporary file" : "open backup");
			}
			if (a_createdTemp) {
				*a_createdTemp = true;
			}
#ifdef _WIN32
			while (!a_text.empty()) {
				DWORD written = 0;
				const auto chunk = static_cast<DWORD>(std::min<std::size_t>(a_text.size(), 1 << 20));
				if (!::WriteFile(file.get(), a_text.data(), chunk, &written, nullptr)) {
					return Fail(a_error, "write");
				}
				if (!written) {
					return Fail(a_error, "short write", std::make_error_code(std::errc::io_error));
				}
				a_text.remove_prefix(written);
			}
			if (!::FlushFileBuffers(file.get())) {
				return Fail(a_error, "flush");
			}
			return ::CloseHandle(file.release()) || Fail(a_error, "close");
#else
			if (!a_text.empty() && std::fwrite(a_text.data(), 1, a_text.size(), file.get()) != a_text.size()) {
				return Fail(a_error, "write");
			}
			if (std::fflush(file.get()) != 0) {
				return Fail(a_error, "flush");
			}
			return std::fclose(file.release()) == 0 || Fail(a_error, "close");
#endif
		}
	}

	std::optional<std::string> ReadTextFile(const std::filesystem::path& a_path, std::string* a_error)
	{
		if (a_error) {
			a_error->clear();
		}
#ifdef _WIN32
		auto file = Open(a_path, GENERIC_READ, OPEN_EXISTING);
#else
		std::unique_ptr<std::FILE, decltype(&std::fclose)> file(std::fopen(a_path.c_str(), "rb"), &std::fclose);
#endif
		if (!file) {
			Fail(a_error, "open for reading");
			return std::nullopt;
		}
		std::string text;
		std::array<char, 16384> buffer;
		for (;;) {
#ifdef _WIN32
			DWORD count = 0;
			if (!::ReadFile(file.get(), buffer.data(), static_cast<DWORD>(buffer.size()), &count, nullptr)) {
#else
			const auto count = std::fread(buffer.data(), 1, buffer.size(), file.get());
			if (std::ferror(file.get())) {
#endif
				Fail(a_error, "read");
				return std::nullopt;
			}
			if (!count) {
				return text;
			}
			text.append(buffer.data(), count);
		}
	}

	static bool BusyDestination(const std::filesystem::path& a_path, std::error_code a_ec)
	{
#ifdef _WIN32
		// MoveFileEx can report access denied when a reader did not share deletion. A directory
		// or read-only destination is a real refusal and must never be made writable for a retry.
		if (a_ec.value() == ERROR_ACCESS_DENIED) {
			const auto attrs = ::GetFileAttributesW(a_path.c_str());
			return attrs != INVALID_FILE_ATTRIBUTES && !(attrs & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_READONLY));
		}
		return a_ec.value() == ERROR_SHARING_VIOLATION || a_ec.value() == ERROR_LOCK_VIOLATION;
#else
		(void)a_path;
		return a_ec == std::errc::device_or_resource_busy || a_ec == std::errc::text_file_busy;
#endif
	}

	static AtomicWriteResult WriteAtomic(const std::filesystem::path& a_path, std::string_view a_text,
		bool a_inPlaceFallback, std::string* a_error, int a_retries)
	{
		if (a_error) {
			a_error->clear();
		}
		std::error_code ec;
		if (a_path.has_parent_path()) {
			std::filesystem::create_directories(a_path.parent_path(), ec);
			if (ec) {
				Fail(a_error, "create directory", ec);
				return AtomicWriteResult::Failed;
			}
		}
		// Separate attempts cannot publish a stale .tmp left by a failed open, or one another's bytes.
		static std::atomic<std::int64_t> serial{ std::chrono::steady_clock::now().time_since_epoch().count() };
		auto temp = a_path;
		temp += "." + std::to_string(serial++) + ".tmp";
		bool created = false;
		if (!WriteBytes(temp, a_text, &created, a_error)) {
			if (created) {
				std::filesystem::remove(temp, ec);
			}
			return AtomicWriteResult::Failed;
		}
		for (int attempt = 0; attempt <= a_retries; ++attempt) {
			if (attempt) {
				std::this_thread::sleep_for(std::chrono::milliseconds(50));
			}
			std::filesystem::rename(temp, a_path, ec);
			if (!ec) {
				return AtomicWriteResult::Saved;
			}
		}
		std::error_code cleanup;
		std::filesystem::remove(temp, cleanup);
		if (a_inPlaceFallback) {
			return WriteBytes(a_path, a_text, nullptr, a_error) ? AtomicWriteResult::Saved : AtomicWriteResult::Failed;
		}
		Fail(a_error, "replace destination", ec);
		return BusyDestination(a_path, ec) ? AtomicWriteResult::Busy : AtomicWriteResult::Failed;
	}

	bool detail::WriteLayoutText(const std::filesystem::path& a_path, std::string_view a_text, bool a_inPlaceFallback, std::string* a_error)
	{
		return WriteAtomic(a_path, a_text, a_inPlaceFallback, a_error, 3) == AtomicWriteResult::Saved;
	}

	bool WriteTextFileAtomic(const std::filesystem::path& a_path, std::string_view a_text, std::string* a_error)
	{
		return detail::WriteLayoutText(a_path, a_text, false, a_error);
	}

	AtomicWriteResult TryWriteTextFileAtomic(const std::filesystem::path& a_path, std::string_view a_text, std::string* a_error)
	{
		return WriteAtomic(a_path, a_text, false, a_error, 0);
	}
}
