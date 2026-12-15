#include "TestHelpers.h"

#ifdef _MSC_VER
#	include <cstdio>
#	include <memory>
#	include <share.h>
#	include <vector>
#endif

using namespace dova::core;
using namespace dova::test;

TEST_CASE("Atomic text files preserve bytes across chunks and support empty replacements", "[files]")
{
	TempDir dir;
	const auto path = dir.Path() / u8"Étage" / "report.json";
	std::string text(1024 * 1024 + 1, 'A');
	text.append("\0\r\n", 3);
	std::string error;
	CHECK_FALSE(ReadTextFile(path, &error));
	CHECK(error.starts_with("open for reading ("));
	REQUIRE(WriteTextFileAtomic(path, text, &error));
	CHECK(error.empty());
	CHECK(ReadTextFile(path) == text);
	REQUIRE(WriteTextFileAtomic(path, ""));
	CHECK(ReadTextFile(path) == "");
	for (const auto& entry : std::filesystem::directory_iterator(path.parent_path())) {
		CHECK(entry.path() == path);
	}
}

TEST_CASE("Failed writes report the failing operation and leave the destination intact", "[files]")
{
	TempDir dir;
	dir.Write("Layouts/existing.json", "original");
	const auto layouts = dir.Path() / "Layouts";
	const auto existing = layouts / "existing.json";
	std::string error;
	CHECK_FALSE(SaveLayoutFile(existing / "other.json", Layout{}, false, &error));
	CHECK(error.starts_with("create directory ("));
	CHECK_FALSE(WriteTextFileAtomic(layouts, "replacement", &error));
	CHECK(error.starts_with("replace destination ("));
	CHECK(TryWriteTextFileAtomic(layouts, "replacement", &error) == AtomicWriteResult::Failed);
	CHECK(ReadTextFile(existing) == "original");
	for (const auto& entry : std::filesystem::directory_iterator(dir.Path())) {
		CHECK(entry.path() == layouts);
	}
}

#ifdef _WIN32
TEST_CASE("A busy fixture can be replaced on a later tick without truncating its old bytes", "[files]")
{
	TempDir dir;
	dir.Write("layout.json", "previous");
	const auto path = dir.Path() / "layout.json";
	std::ifstream hold(path, std::ios::binary);
	REQUIRE(hold);
	std::string error;
	const auto result = TryWriteTextFileAtomic(path, "replacement", &error);
	if (result == AtomicWriteResult::Saved) {
		SKIP("this file system lets a rename replace an open file");
	}
	REQUIRE(result == AtomicWriteResult::Busy);
	CHECK(error.starts_with("replace destination ("));
	CHECK(ReadTextFile(path) == "previous");
	hold.close();
	CHECK(TryWriteTextFileAtomic(path, "replacement", &error) == AtomicWriteResult::Saved);
	CHECK(error.empty());
	CHECK(ReadTextFile(path) == "replacement");
	for (const auto& entry : std::filesystem::directory_iterator(dir.Path())) {
		CHECK(entry.path() == path);
	}
}
#endif

TEST_CASE("Template scans distinguish missing and malformed files from access failures", "[files][template]")
{
	TempDir dir;
	const auto root = dir.Path() / "Templates";
	bool ioError = true;
	Diagnostics diags;
	CHECK(LoadTemplateDirectory(root, diags, "Templates/", &ioError).empty());
	CHECK_FALSE(ioError);
	CHECK(diags.Empty());
	dir.Write("Templates/bad.json", "{");
	CHECK(LoadTemplateDirectory(root, diags, "Templates/", &ioError).empty());
	CHECK_FALSE(ioError);
	CHECK(diags.HasErrors());
#ifdef _MSC_VER
	std::unique_ptr<std::FILE, decltype(&std::fclose)> lock(
		_wfsopen((root / "bad.json").c_str(), L"rb", _SH_DENYRW), &std::fclose);
	REQUIRE(lock);
	Diagnostics denied;
	CHECK(LoadTemplateDirectory(root, denied, "Templates/", &ioError).empty());
	CHECK(ioError);
	REQUIRE(denied.HasErrors());
	CHECK(denied.Items().front().ToString().contains("open for reading (32)"));
#endif
}

#ifdef _MSC_VER
TEST_CASE("Templates, layouts and results remain accessible with no CRT streams left", "[files][template]")
{
	TempDir dir;
	const auto root = dir.Path() / "Templates";
	const auto results = dir.Path() / "results.json";
	Layout layout;
	layout.cell = Sk(0x165A7);
	layout.master = Sk(0xAAA);
	layout.requiredPlugins = { "Skyrim.esm" };
	REQUIRE(SaveLayoutFile(root / "home.json", layout));
	dir.Write("results.json", "previous");
	dir.Write("held.txt", "held");
	const auto held = dir.Path() / "held.txt";

	// The game shares a finite CRT stream table with other mods. Release every stream
	// before using the test reporter, including on exceptions.
	std::vector<std::unique_ptr<std::FILE, decltype(&std::fclose)>> streams;
	const int limit = _getmaxstdio();
	streams.reserve(limit);
	bool exhausted = false;
	for (int i = 0; i < limit; ++i) {
		auto file = _wfsopen(held.c_str(), L"rb", _SH_DENYNO);
		if (!file) {
			exhausted = true;
			break;
		}
		streams.emplace_back(file, &std::fclose);
	}
	Diagnostics diags;
	bool ioError = false;
	const auto candidates = LoadTemplateDirectory(root, diags, "Templates/", &ioError);
	const auto saved = SaveLayoutFile(dir.Path() / "layout.json", layout);
	const auto written = WriteTextFileAtomic(results, R"({"finished":true})");
	const auto report = ReadTextFile(results);
	const auto count = streams.size();
	streams.clear();

	REQUIRE(count > 0);
	REQUIRE(exhausted);
	CHECK_FALSE(ioError);
	CHECK_FALSE(diags.HasErrors());
	CHECK(candidates.size() == 1);
	CHECK(saved);
	CHECK(written);
	CHECK(report == R"({"finished":true})");
}
#endif
