#pragma once

// Skyrim Scaleform font configuration parser and SWF DefineFont2/DefineFont3 -> static TrueType (.ttf) compiler.
//
// Skyrim UI reskins and font replacers declare their UI fonts in Data/Interface/fontconfig.txt (or
// fontconfig_<lang>.txt), mapping logical names ("$EverywhereFont", "$EverywhereMediumFont", "$EverywhereBoldFont",
// "$StartMenuFont") to fonts embedded as DefineFont2 (tag 48) or DefineFont3 (tag 75) inside fontlib SWFs.
//
// Because SWF glyph outlines use quadratic Bezier curves — the exact curve primitive of TrueType's glyf table — we can
// compile any installed Skyrim UI font directly into a static TrueType (.ttf) binary in pure C++ with no external
// dependencies. Static weights avoid Ultralight's variable-font advance bug (docs/PRISMA-UI.md §2).
//
// Engine-independent (no CommonLib, no zlib): callers decompress CWS/CFX bodies before calling ParseSwfFonts.

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace dova::core
{
	struct SwfFileHeader
	{
		enum class Compression
		{
			None,  // FWS / GFX
			Zlib,  // CWS / CFX
			Lzma,  // ZWS
		};

		Compression   compression{ Compression::None };
		std::uint8_t  version{ 0 };
		std::uint32_t fileLength{ 0 };
	};

	inline constexpr std::size_t kSwfFileHeaderSize = 8;

	// Parses the 8-byte SWF/GFX header. Returns nullopt if the bytes are not a SWF/GFX stream.
	[[nodiscard]] std::optional<SwfFileHeader> ReadSwfFileHeader(std::span<const std::uint8_t> a_file);

	// ---- Interface/fontconfig.txt -------------------------------------------------------------------------------

	struct FontMapping
	{
		std::string logicalName;  // e.g. "$EverywhereFont"
		std::string fontName;     // e.g. "Sovngarde" or "Futura CondensedLight"
		bool        bold{ false };
		bool        italic{ false };
	};

	struct FontConfig
	{
		std::vector<std::string> fontLibs;  // normalized relative paths under Data/, e.g. "Interface/fonts_sovngarde.swf"
		std::vector<FontMapping> mappings;

		[[nodiscard]] const FontMapping* FindMapping(std::string_view a_logicalName) const noexcept;
	};

	// Parses Skyrim's Interface/fontconfig.txt (handles fontlib and map directives, comments, quotes and slashes).
	[[nodiscard]] FontConfig ParseFontConfig(std::string_view a_text);

	struct ResolvedFontPair
	{
		std::optional<FontMapping> regular;  // body (400): $EverywhereFont -> $DialogueFont -> $StartMenuFont
		std::optional<FontMapping> medium;   // headings (500): $EverywhereMediumFont -> $EverywhereBoldFont -> $StartMenuFont
		bool                       mediumDistinct{ false };
	};

	[[nodiscard]] ResolvedFontPair ResolvePrimaryFonts(const FontConfig& a_config);

	// ---- SWF DefineFont2 / DefineFont3 --------------------------------------------------------------------------

	struct SwfGlyphPoint
	{
		std::int16_t x{ 0 };
		std::int16_t y{ 0 };
		bool         onCurve{ true };
	};

	struct SwfGlyphContour
	{
		std::vector<SwfGlyphPoint> points;
	};

	struct SwfGlyph
	{
		std::uint16_t                codepoint{ 0 };
		std::int16_t                 advance{ 0 };  // in 2048 UPM
		std::vector<SwfGlyphContour> contours;      // TrueType Y-up coordinates, 2048 UPM
	};

	struct SwfKerningPair
	{
		std::uint16_t leftCode{ 0 };
		std::uint16_t rightCode{ 0 };
		std::int16_t  adjustment{ 0 };  // in 2048 UPM
	};

	struct SwfFontData
	{
		static constexpr std::uint16_t kUnitsPerEm = 2048;

		std::string                 name;
		bool                        bold{ false };
		bool                        italic{ false };
		bool                        hasLayout{ false };
		std::int16_t                ascent{ 1638 };   // positive (above baseline), 2048 UPM
		std::int16_t                descent{ -410 };  // negative (below baseline), 2048 UPM
		std::int16_t                leading{ 0 };
		std::vector<SwfGlyph>       glyphs;
		std::vector<SwfKerningPair> kerning;

		// True if the font covers basic Latin ASCII letters and digits so it can render UI text safely.
		[[nodiscard]] bool CoversBasicLatin() const noexcept;
	};

	// Extracts every DefineFont2 (tag 48) and DefineFont3 (tag 75) from a decompressed SWF body (bytes after the
	// 8-byte SWF header). Malformed individual glyphs or tags are skipped without aborting the rest of the stream.
	[[nodiscard]] std::vector<SwfFontData> ParseSwfFonts(std::span<const std::uint8_t> a_body);

	// Picks the best font matching `a_mapping` from a list of candidate fonts (exact name + style first, then exact
	// name ignoring style, preferring later entries so overriding fontlibs win).
	[[nodiscard]] const SwfFontData* MatchSwfFont(const std::vector<SwfFontData>& a_fonts, const FontMapping& a_mapping) noexcept;

	struct CompiledFont
	{
		std::vector<std::uint8_t> ttf;
		std::string               sourceName;
		double                    recommendedScale{ 1.0 };  // gentle cap-height scale factor relative to Jost (0.85..1.18)
		std::size_t               glyphCount{ 0 };
	};

	// Compiles a parsed SWF font into a spec-valid static TrueType (.ttf) binary.
	// `a_familyName` is written into the TTF `name` table (e.g. "DovaSkin"). Returns nullopt if the font has no
	// usable glyphs or, with `a_requireLatin` (text fonts), fails basic Latin coverage; icon fonts pass false.
	[[nodiscard]] std::optional<CompiledFont> BuildTrueTypeFont(const SwfFontData& a_font, std::string_view a_familyName,
		std::uint16_t a_weightClass = 400, bool a_requireLatin = true);

	// One glyph as an SVG path, cropped to its outline: `d` in a y-down space of `width` x `height` units (1/4 of the
	// font's 2048 UPM), for an icon glyph drawn on its own (verb icons) where a font's advance and baseline get in the way.
	// `a_solid`: only the contours wound like the largest one (its shapes, not the holes cut in them), so a detailed
	// illustration reads as its silhouette at text size.
	struct GlyphPath
	{
		std::string d;
		int         width{ 0 };
		int         height{ 0 };
	};

	[[nodiscard]] std::optional<GlyphPath> GlyphSvgPath(const SwfGlyph& a_glyph, bool a_solid = false);

	// Standard RFC 4648 base64 encoder (used to ship compiled TTF binaries in JSON/data URIs).
	[[nodiscard]] std::string Base64Encode(std::span<const std::uint8_t> a_bytes);
}
