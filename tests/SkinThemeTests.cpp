#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <dova/core/SkinTheme.h>
#include <dova/core/SwfFont.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <string>
#include <vector>

using namespace dova::core;

namespace
{
	// Minimal SWF bit/tag writer for constructing synthetic DefineFont3 & visual SWFs in unit tests.
	class BitWriter
	{
	public:
		void UB(std::uint32_t a_val, unsigned a_bits)
		{
			for (unsigned i = a_bits; i > 0; --i) {
				const std::uint8_t bit = static_cast<std::uint8_t>((a_val >> (i - 1)) & 1u);
				_cur = static_cast<std::uint8_t>((_cur << 1) | bit);
				if (++_bits == 8) {
					_buf.push_back(_cur);
					_cur = 0;
					_bits = 0;
				}
			}
		}

		void SB(std::int32_t a_val, unsigned a_bits) { UB(static_cast<std::uint32_t>(a_val), a_bits); }

		void Align()
		{
			if (_bits > 0) {
				_cur <<= (8 - _bits);
				_buf.push_back(_cur);
				_cur = 0;
				_bits = 0;
			}
		}

		void U8(std::uint8_t v)
		{
			Align();
			_buf.push_back(v);
		}
		void U16(std::uint16_t v)
		{
			U8(static_cast<std::uint8_t>(v & 0xFF));
			U8(static_cast<std::uint8_t>((v >> 8) & 0xFF));
		}
		void S16(std::int16_t v) { U16(static_cast<std::uint16_t>(v)); }
		void U32(std::uint32_t v)
		{
			U16(static_cast<std::uint16_t>(v & 0xFFFF));
			U16(static_cast<std::uint16_t>((v >> 16) & 0xFFFF));
		}
		void Rect(std::int32_t a_xmin, std::int32_t a_xmax, std::int32_t a_ymin, std::int32_t a_ymax)
		{
			Align();
			constexpr unsigned nb = 16;
			UB(nb, 5);
			SB(a_xmin, nb);
			SB(a_xmax, nb);
			SB(a_ymin, nb);
			SB(a_ymax, nb);
			Align();
		}
		void Bytes(std::span<const std::uint8_t> a_b)
		{
			Align();
			_buf.insert(_buf.end(), a_b.begin(), a_b.end());
		}
		void Tag(std::uint16_t a_code, std::span<const std::uint8_t> a_payload)
		{
			Align();
			if (a_payload.size() < 63) {
				U16(static_cast<std::uint16_t>((a_code << 6) | a_payload.size()));
			} else {
				U16(static_cast<std::uint16_t>((a_code << 6) | 0x3F));
				U32(static_cast<std::uint32_t>(a_payload.size()));
			}
			Bytes(a_payload);
		}

		[[nodiscard]] std::vector<std::uint8_t> Take()
		{
			Align();
			return std::move(_buf);
		}

	private:
		std::vector<std::uint8_t> _buf;
		std::uint8_t              _cur{ 0 };
		unsigned                  _bits{ 0 };
	};

	// Builds a minimal rectangular glyph shape in SWF DefineFont3 (20480 UPM, Y-down: y in [-14000, 0]).
	std::vector<std::uint8_t> MakeRectGlyphShape(bool a_curvedTop)
	{
		BitWriter w;
		w.UB(1, 4);  // fillBits = 1
		w.UB(0, 4);  // lineBits = 0
		// StyleChangeRecord: moveTo(1000, -14000) + fillStyle0 = 1
		w.UB(0, 1);
		w.UB(0x03, 5);  // StateMoveTo | StateFillStyle0
		w.UB(16, 5);    // moveBits = 16
		w.SB(1000, 16);
		w.SB(-14000, 16);
		w.UB(1, 1);  // fillStyle0 = 1

		auto straight = [&](std::int32_t dx, std::int32_t dy) {
			w.UB(1, 1);  // edge
			w.UB(1, 1);  // straight
			w.UB(14, 4); // numBits = 16
			w.UB(1, 1);  // general
			w.SB(dx, 16);
			w.SB(dy, 16);
		};

		if (a_curvedTop) {
			w.UB(1, 1);  // edge
			w.UB(0, 1);  // curved
			w.UB(14, 4); // numBits = 16
			w.SB(4000, 16);
			w.SB(-1000, 16);
			w.SB(4000, 16);
			w.SB(1000, 16);
		} else {
			straight(8000, 0);
		}
		straight(0, 14000);
		straight(-8000, 0);
		straight(0, -14000);

		// EndShapeRecord
		w.UB(0, 1);
		w.UB(0, 5);
		return w.Take();
	}

	// Builds a decompressed SWF body containing one DefineFont3 tag with basic Latin glyphs + kerning.
	std::vector<std::uint8_t> MakeSyntheticFontSwfBody(std::string_view a_fontName, bool a_bold, bool a_includeLatin)
	{
		std::vector<std::uint16_t> codes;
		codes.push_back(' ');
		if (a_includeLatin) {
			for (std::uint16_t c = '0'; c <= '9'; ++c) {
				codes.push_back(c);
			}
			for (std::uint16_t c = 'A'; c <= 'Z'; ++c) {
				codes.push_back(c);
			}
			for (std::uint16_t c = 'a'; c <= 'z'; ++c) {
				codes.push_back(c);
			}
		} else {
			codes.push_back('!');
			codes.push_back('?');
		}

		std::vector<std::vector<std::uint8_t>> shapes;
		for (const auto cp : codes) {
			if (cp == ' ') {
				BitWriter empty;
				empty.UB(1, 4);
				empty.UB(0, 4);
				empty.UB(0, 6);
				shapes.push_back(empty.Take());
			} else {
				shapes.push_back(MakeRectGlyphShape(cp == 'O'));
			}
		}

		BitWriter f;
		f.U16(1);                                              // FontID
		f.U8(static_cast<std::uint8_t>(0x8Cu | (a_bold ? 1 : 0)));  // hasLayout | wideOffsets | wideCodes | bold
		f.U8(1);                                               // LanguageCode = Latin
		f.U8(static_cast<std::uint8_t>(a_fontName.size() + 1));
		for (char ch : a_fontName) {
			f.U8(static_cast<std::uint8_t>(ch));
		}
		f.U8(0);  // trailing NUL like real Flash exports
		f.U16(static_cast<std::uint16_t>(codes.size()));

		const std::uint32_t tableBytes = static_cast<std::uint32_t>((codes.size() + 1) * 4);
		std::uint32_t       curOff = tableBytes;
		for (const auto& s : shapes) {
			f.U32(curOff);
			curOff += static_cast<std::uint32_t>(s.size());
		}
		f.U32(curOff);  // CodeTableOffset
		for (const auto& s : shapes) {
			f.Bytes(s);
		}
		for (const auto cp : codes) {
			f.U16(cp);
		}
		// Layout: ascent, descent, leading, advances, bounds, kerning
		f.S16(16000);
		f.S16(4000);
		f.S16(2000);
		for (const auto cp : codes) {
			f.S16(cp == ' ' ? 5000 : 10000);
		}
		for (std::size_t i = 0; i < codes.size(); ++i) {
			f.Rect(0, 10000, -14000, 0);
		}
		// 1 kerning pair (A, V -> -500)
		f.U16(1);
		f.U16('A');
		f.U16('V');
		f.S16(-500);

		BitWriter body;
		body.Rect(0, 2560, 0, 2560);
		body.U16(24 << 8);
		body.U16(1);
		body.Tag(75, f.Take());  // DefineFont3
		body.Tag(0, {});         // End
		return body.Take();
	}

	std::uint32_t ReadBE32(std::span<const std::uint8_t> a_b, std::size_t a_off)
	{
		return (static_cast<std::uint32_t>(a_b[a_off]) << 24) | (static_cast<std::uint32_t>(a_b[a_off + 1]) << 16) |
		       (static_cast<std::uint32_t>(a_b[a_off + 2]) << 8) | a_b[a_off + 3];
	}

	std::uint16_t ReadBE16(std::span<const std::uint8_t> a_b, std::size_t a_off)
	{
		return static_cast<std::uint16_t>((static_cast<std::uint16_t>(a_b[a_off]) << 8) | a_b[a_off + 1]);
	}
}

TEST_CASE("FontConfig parses Nordic/Sovngarde and Vanilla Skyrim configs", "[theme][font]")
{
	SECTION("Sovngarde / Nordic UI fontconfig")
	{
		const std::string text = R"(
			fontlib "Interface\fonts_en.swf"
			fontlib "Interface\fonts_sovngarde.swf"
			map "$EverywhereFont" = "Sovngarde" Normal
			map "$EverywhereMediumFont" = "Sovngarde" Normal
			map "$EverywhereBoldFont" = "Sovngarde" Normal
		)";
		const auto cfg = ParseFontConfig(text);
		REQUIRE(cfg.fontLibs.size() == 2);
		CHECK(cfg.fontLibs[0] == "Interface/fonts_en.swf");
		CHECK(cfg.fontLibs[1] == "Interface/fonts_sovngarde.swf");

		const auto resolved = ResolvePrimaryFonts(cfg);
		REQUIRE(resolved.regular.has_value());
		CHECK(resolved.regular->fontName == "Sovngarde");
		CHECK_FALSE(resolved.regular->bold);
		CHECK_FALSE(resolved.mediumDistinct);
	}

	SECTION("Vanilla Skyrim fontconfig has distinct regular and medium weights")
	{
		const std::string text = R"(
			fontlib "Interface\fonts_en.swf"
			map "$EverywhereFont" = "Futura CondensedLight" Normal
			map "$EverywhereMediumFont" = "Futura Condensed" Normal
			map "$EverywhereBoldFont" = "Futura Condensed" Bold
			// later override wins
			map "$EverywhereFont" = "Futura CondensedLight" Normal
		)";
		const auto cfg = ParseFontConfig(text);
		const auto resolved = ResolvePrimaryFonts(cfg);
		REQUIRE(resolved.regular.has_value());
		REQUIRE(resolved.medium.has_value());
		CHECK(resolved.regular->fontName == "Futura CondensedLight");
		CHECK(resolved.medium->fontName == "Futura Condensed");
		CHECK(resolved.mediumDistinct);
	}
}

TEST_CASE("SWF DefineFont3 compiles into a spec-valid static TrueType font", "[theme][font]")
{
	const auto body = MakeSyntheticFontSwfBody("DragonbornSerif", false, true);
	const auto fonts = ParseSwfFonts(body);
	REQUIRE(fonts.size() == 1);
	CHECK(fonts[0].name == "DragonbornSerif");
	CHECK(fonts[0].CoversBasicLatin());
	CHECK(fonts[0].ascent == 1600);
	CHECK(fonts[0].descent == -400);
	CHECK(fonts[0].kerning.size() == 1);

	const auto compiled = BuildTrueTypeFont(fonts[0], "DovaSkin", 400);
	REQUIRE(compiled.has_value());
	CHECK(compiled->sourceName == "DragonbornSerif");
	CHECK(compiled->glyphCount == 63);  // space + 10 digits + 26 upper + 26 lower
	CHECK(compiled->recommendedScale == Catch::Approx(1.0).margin(0.05));

	const auto& ttf = compiled->ttf;
	REQUIRE(ttf.size() > 256);
	// sfntVersion = 0x00010000
	CHECK(ReadBE32(ttf, 0) == 0x00010000u);
	const auto numTables = ReadBE16(ttf, 4);
	CHECK(numTables == 11);  // OS/2, cmap, glyf, head, hhea, hmtx, kern, loca, maxp, name, post

	// Verify table tags are strictly sorted and head magic + whole-file checksum match TrueType spec.
	std::string prevTag;
	std::size_t headOff = 0;
	for (std::uint16_t i = 0; i < numTables; ++i) {
		const std::size_t rec = 12 + i * 16;
		const std::string tag(reinterpret_cast<const char*>(ttf.data() + rec), 4);
		if (!prevTag.empty()) {
			CHECK(prevTag < tag);
		}
		prevTag = tag;
		const auto off = ReadBE32(ttf, rec + 8);
		const auto len = ReadBE32(ttf, rec + 12);
		CHECK(off + len <= ttf.size());
		if (tag == "head") {
			headOff = off;
		}
	}
	REQUIRE(headOff > 0);
	CHECK(ReadBE32(ttf, headOff + 12) == 0x5F0F3CF5u);  // head.magicNumber

	// Whole-file uint32 big-endian checksum MUST equal 0xB1B0AFBA.
	std::uint32_t sum = 0;
	for (std::size_t i = 0; i + 4 <= ttf.size(); i += 4) {
		sum += ReadBE32(ttf, i);
	}
	CHECK(sum == 0xB1B0AFBAu);

	// Base64 encoding produces clean non-empty ASCII.
	const auto b64 = Base64Encode(ttf);
	CHECK(b64.size() == ((ttf.size() + 2) / 3) * 4);
}

TEST_CASE("Incomplete symbol fonts fall back cleanly instead of producing broken UI text", "[theme][font]")
{
	const auto body = MakeSyntheticFontSwfBody("DragonSymbols", false, false);
	const auto fonts = ParseSwfFonts(body);
	REQUIRE(fonts.size() == 1);
	CHECK_FALSE(fonts[0].CoversBasicLatin());
	CHECK_FALSE(BuildTrueTypeFont(fonts[0], "DovaSkin", 400).has_value());
}

TEST_CASE("SWF header parser validates signatures", "[theme][font]")
{
	const std::array<std::uint8_t, 8> cws{ 'C', 'W', 'S', 10, 0x40, 0x01, 0x00, 0x00 };
	const auto                        h = ReadSwfFileHeader(cws);
	REQUIRE(h.has_value());
	CHECK(h->compression == SwfFileHeader::Compression::Zlib);
	CHECK(h->version == 10);
	CHECK(h->fileLength == 0x140u);

	const std::array<std::uint8_t, 8> bad{ 'P', 'N', 'G', 0, 0, 0, 0, 0 };
	CHECK_FALSE(ReadSwfFileHeader(bad).has_value());
}

TEST_CASE("Bitmap sampler separates interior panel bg, perimeter border, and chromatic accent", "[theme][colors]")
{
	// 32x32 panel bitmap: dark warm umber interior (#1a140e), gold border (#b8934a) on outer 2px ring.
	DecodedBitmap bmp;
	bmp.width = 32;
	bmp.height = 32;
	bmp.rgba.resize(32 * 32 * 4);
	for (std::uint32_t y = 0; y < 32; ++y) {
		for (std::uint32_t x = 0; x < 32; ++x) {
			const bool        edge = x < 3 || x >= 29 || y < 3 || y >= 29;
			const std::size_t off = (y * 32 + x) * 4;
			bmp.rgba[off + 0] = edge ? 184 : 26;
			bmp.rgba[off + 1] = edge ? 147 : 20;
			bmp.rgba[off + 2] = edge ? 74 : 14;
			bmp.rgba[off + 3] = 240;
		}
	}

	SkinSamples samples;
	SampleBitmapColors(bmp, true, 2.0, samples);
	REQUIRE(samples.surfaces.size() == 1);
	CHECK(samples.surfaces[0].color == Rgb{ 26, 20, 14 });
	REQUIRE(samples.borders.size() == 1);
	CHECK(samples.borders[0].color == Rgb{ 184, 147, 74 });
	REQUIRE_FALSE(samples.accents.empty());
}

TEST_CASE("BuildSkinTheme synthesizes WCAG-safe themes across Nordic, Dragonborn, Dear Diary, and Vanilla skins", "[theme][colors]")
{
	auto verifyContrast = [](const SkinTheme& t) {
		REQUIRE(t.adapted);
		CHECK(ContrastRatio(t.textRgb, t.bgRgb) >= 7.0);
		CHECK(ContrastRatio(t.textRgb, t.bg2Rgb) >= 7.0);
		CHECK(ContrastRatio(t.mutedRgb, t.bgRgb) >= 4.5);
		CHECK(ContrastRatio(t.dimRgb, t.bgRgb) >= 2.9);
		CHECK(ContrastRatio(t.accentRgb, t.bgRgb) >= 6.4);
		CHECK(ContrastRatio(t.accentRgb, t.bg2Rgb) >= 6.4);
		CHECK(ContrastRatio(t.onAccentRgb, t.accentRgb) >= 6.9);
		for (const auto surface : { t.bgRgb, t.bg1Rgb, t.bg2Rgb, t.bg3Rgb }) {
			CHECK(ContrastRatio(t.warnRgb, surface) >= 4.5);
			CHECK(ContrastRatio(t.errRgb, surface) >= 4.5);
		}
	};

	SECTION("Nordic UI: true black panel + neutral silver borders + crisp white text (no fake blue tint)")
	{
		SkinSamples s;
		s.surfaces.push_back({ { 0, 0, 0 }, 215, 4.0 });
		s.surfaces.push_back({ { 174, 176, 176 }, 153, 1.0 });  // secondary border fill inside same shape
		s.borders.push_back({ { 153, 153, 153 }, 180, 2.0 });
		s.primaryTexts.push_back({ { 255, 255, 255 }, 255, 3.0 });
		s.mutedTexts.push_back({ { 153, 153, 153 }, 255, 2.0 });

		const auto t = BuildSkinTheme(s);
		CHECK_FALSE(t.isLight);
		verifyContrast(t);
		// True black panel stays neutral black and accent stays pure white.
		CHECK(t.bgRgb == Rgb{ 0, 0, 0 });
		CHECK(t.accentRgb == Rgb{ 255, 255, 255 });
		CHECK(RgbToHsl(t.bg2Rgb).s < 0.05);
	}

	SECTION("Edge UI / tinted dark slate skin: blue-slate panel + cool accent")
	{
		SkinSamples s;
		s.surfaces.push_back({ { 16, 22, 32 }, 230, 4.0 });
		s.borders.push_back({ { 72, 96, 126 }, 255, 2.0 });
		s.primaryTexts.push_back({ { 240, 245, 250 }, 255, 3.0 });
		s.mutedTexts.push_back({ { 150, 165, 182 }, 255, 2.0 });
		s.accents.push_back({ { 88, 132, 178 }, 255, 3.0 });

		const auto t = BuildSkinTheme(s);
		CHECK_FALSE(t.isLight);
		verifyContrast(t);
		const auto accHsl = RgbToHsl(t.accentRgb);
		CHECK(accHsl.h >= 190.0);
		CHECK(accHsl.h <= 235.0);
		CHECK(t.bg2Rgb.b > t.bg2Rgb.r);
	}

	SECTION("Dragonborn UI: warm dark panel + gold/bronze trim")
	{
		SkinSamples s;
		s.surfaces.push_back({ { 24, 18, 12 }, 235, 4.0 });
		s.borders.push_back({ { 166, 132, 72 }, 255, 2.5 });
		s.primaryTexts.push_back({ { 245, 236, 218 }, 255, 3.0 });
		s.mutedTexts.push_back({ { 184, 166, 138 }, 255, 2.0 });
		s.accents.push_back({ { 196, 154, 74 }, 255, 3.5 });

		const auto t = BuildSkinTheme(s);
		CHECK_FALSE(t.isLight);
		verifyContrast(t);
		// Warm amber/gold hue preserved in accent and warm surfaces.
		const auto accHsl = RgbToHsl(t.accentRgb);
		CHECK(accHsl.h >= 25.0);
		CHECK(accHsl.h <= 55.0);
		CHECK(t.bg2Rgb.r > t.bg2Rgb.b);
	}

	SECTION("Dear Diary: light parchment background + dark sepia ink")
	{
		SkinSamples s;
		s.surfaces.push_back({ { 235, 224, 200 }, 248, 4.0 });
		s.borders.push_back({ { 126, 102, 72 }, 255, 2.5 });
		s.primaryTexts.push_back({ { 42, 33, 24 }, 255, 3.0 });
		s.mutedTexts.push_back({ { 98, 80, 58 }, 255, 2.0 });
		s.accents.push_back({ { 120, 46, 32 }, 255, 2.5 });

		const auto t = BuildSkinTheme(s);
		CHECK(t.isLight);
		verifyContrast(t);
		// Light surfaces step darker from bg -> bg3, and accent text on dark accent is light paper.
		CHECK(RelativeLuminance(t.bgRgb) > RelativeLuminance(t.bg2Rgb));
		CHECK(RelativeLuminance(t.bg2Rgb) > RelativeLuminance(t.bg3Rgb));
		CHECK(RelativeLuminance(t.onAccentRgb) > 0.7);
	}

	SECTION("Vanilla SkyUI: achromatic dark panel + white text")
	{
		SkinSamples s;
		s.surfaces.push_back({ { 0, 0, 0 }, 204, 4.0 });
		s.borders.push_back({ { 128, 128, 128 }, 255, 2.0 });
		s.primaryTexts.push_back({ { 255, 255, 255 }, 255, 3.0 });
		s.mutedTexts.push_back({ { 153, 153, 153 }, 255, 2.0 });

		const auto t = BuildSkinTheme(s);
		CHECK_FALSE(t.isLight);
		verifyContrast(t);
		CHECK(RgbToHsl(t.accentRgb).s < 0.05);
	}

	SECTION("Empty samples return unadapted default")
	{
		const auto t = BuildSkinTheme(SkinSamples{});
		CHECK_FALSE(t.adapted);
	}
}

TEST_CASE("AnalyzeSwfVisuals reads StateNewStyles and ignores alpha=0 Flash hit-area placeholders", "[theme][colors]")
{
	// Construct a tiny SWF with:
	// - Shape 1 (400x300): solid fill #181410@230 inside StateNewStyles (real panel background)
	// - Shape 2 (100x100): solid fill #00ff00@255 placed with ColorTransform alpha mul = 0 (Flash hit area)
	// - EditText 3: text color #f2eadc@255
	// - Sprite 10 exported as "MessageBox" placing Shape 1 as "Background_mc", Shape 2 as "HitArea", EditText 3 as "MessageText"
	BitWriter shape1;
	shape1.U16(1);
	shape1.Rect(0, 8000, 0, 6000);
	shape1.U8(0);  // initial fillCount = 0
	shape1.U8(0);  // initial lineCount = 0
	shape1.UB(0, 4);
	shape1.UB(0, 4);
	// StyleChangeRecord with StateNewStyles (0x10)
	shape1.UB(0, 1);
	shape1.UB(0x10, 5);
	shape1.U8(1);  // 1 fill style
	shape1.U8(0);  // solid fill
	shape1.U8(0x18);
	shape1.U8(0x14);
	shape1.U8(0x10);
	shape1.U8(0xE6);
	shape1.U8(0);  // 0 line styles
	shape1.UB(1, 4);
	shape1.UB(0, 4);
	shape1.UB(0, 6);  // EndShapeRecord

	BitWriter shape2;
	shape2.U16(2);
	shape2.Rect(0, 2000, 0, 2000);
	shape2.U8(1);
	shape2.U8(0);
	shape2.U8(0x00);
	shape2.U8(0xFF);
	shape2.U8(0x00);
	shape2.U8(0xFF);
	shape2.U8(0);
	shape2.UB(1, 4);
	shape2.UB(0, 4);
	shape2.UB(0, 6);

	BitWriter text3;
	text3.U16(3);
	text3.Rect(0, 4000, 0, 400);
	text3.U8(0x04);  // HasTextColor
	text3.U8(0x00);
	text3.U8(0xF2);
	text3.U8(0xEA);
	text3.U8(0xDC);
	text3.U8(0xFF);

	auto makePlace = [](std::uint16_t a_depth, std::uint16_t a_cid, std::string_view a_name, bool a_zeroAlpha) {
		BitWriter p;
		p.U8(static_cast<std::uint8_t>(0x22u | (a_zeroAlpha ? 0x08u : 0u)));  // HasCharacter | HasName | optional HasColorTransform
		p.U16(a_depth);
		p.U16(a_cid);
		if (a_zeroAlpha) {
			p.UB(0, 1);  // hasAdd = 0
			p.UB(1, 1);  // hasMul = 1
			p.UB(9, 4);  // nbits = 9
			p.SB(256, 9);
			p.SB(256, 9);
			p.SB(256, 9);
			p.SB(0, 9);  // alpha mul = 0
			p.Align();
		}
		for (char ch : a_name) {
			p.U8(static_cast<std::uint8_t>(ch));
		}
		p.U8(0);
		return p.Take();
	};

	BitWriter spr;
	spr.U16(10);
	spr.U16(1);
	spr.Tag(26, makePlace(1, 1, "Background_mc", false));
	spr.Tag(26, makePlace(2, 2, "HitArea", true));
	spr.Tag(26, makePlace(3, 3, "MessageText", false));
	spr.Tag(1, {});  // ShowFrame
	spr.Tag(0, {});  // End

	BitWriter exp;
	exp.U16(1);
	exp.U16(10);
	for (char ch : std::string_view("MessageBox")) {
		exp.U8(static_cast<std::uint8_t>(ch));
	}
	exp.U8(0);

	BitWriter swf;
	swf.Rect(0, 12800, 0, 7200);
	swf.U16(24 << 8);
	swf.U16(1);
	swf.Tag(32, shape1.Take());  // DefineShape3
	swf.Tag(32, shape2.Take());
	swf.Tag(37, text3.Take());   // DefineEditText
	swf.Tag(39, spr.Take());     // DefineSprite
	swf.Tag(56, exp.Take());     // ExportAssets
	swf.Tag(0, {});

	SkinSamples samples;
	const auto  added = AnalyzeSwfVisuals(swf.Take(), SwfSkinSource::MessageBox, SwfBitmapDecoder{}, samples);
	CHECK(added >= 2);
	REQUIRE(samples.surfaces.size() == 1);
	CHECK(samples.surfaces[0].color == Rgb{ 0x18, 0x14, 0x10 });
	REQUIRE(samples.primaryTexts.size() == 1);
	CHECK(samples.primaryTexts[0].color == Rgb{ 0xF2, 0xEA, 0xDC });
	CHECK(samples.accents.empty());  // #00ff00 HitArea was ignored!
}
