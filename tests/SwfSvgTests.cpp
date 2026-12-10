// SWF icon frames as SVG (dova/core/SwfSvg.h). The fixtures are built here, byte by byte, so nothing of a player's mods
// is committed: a SWF writer just big enough for shapes, sprites, placements and labels.

#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <format>
#include <fstream>
#include <iterator>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "dova/core/SwfSvg.h"

using namespace dova::core;

namespace
{
	class Writer
	{
	public:
		void UB(std::uint32_t a_value, unsigned a_bits)
		{
			for (unsigned i = a_bits; i-- > 0;) {
				if (_bit == 0) {
					bytes.push_back(0);
				}
				if ((a_value >> i) & 1) {
					bytes.back() |= static_cast<std::uint8_t>(0x80 >> _bit);
				}
				_bit = (_bit + 1) % 8;
			}
		}
		void SB(std::int32_t a_value, unsigned a_bits) { UB(static_cast<std::uint32_t>(a_value) & ((1u << a_bits) - 1), a_bits); }
		void Align() { _bit = 0; }
		void U8(std::uint8_t a_value)
		{
			Align();
			bytes.push_back(a_value);
		}
		void U16(std::uint16_t a_value)
		{
			U8(static_cast<std::uint8_t>(a_value & 0xFF));
			U8(static_cast<std::uint8_t>(a_value >> 8));
		}
		void U32(std::uint32_t a_value)
		{
			U16(static_cast<std::uint16_t>(a_value & 0xFFFF));
			U16(static_cast<std::uint16_t>(a_value >> 16));
		}
		void Str(std::string_view a_text)
		{
			for (const char c : a_text) {
				U8(static_cast<std::uint8_t>(c));
			}
			U8(0);
		}
		void Rect(std::int32_t a_xmin, std::int32_t a_xmax, std::int32_t a_ymin, std::int32_t a_ymax)
		{
			Align();
			UB(16, 5);
			SB(a_xmin, 16);
			SB(a_xmax, 16);
			SB(a_ymin, 16);
			SB(a_ymax, 16);
			Align();
		}
		void Matrix(std::int32_t a_tx = 0, std::int32_t a_ty = 0, double a_scale = 1.0)
		{
			Align();
			if (a_scale != 1.0) {
				UB(1, 1);
				UB(20, 5);
				SB(static_cast<std::int32_t>(a_scale * 65536), 20);
				SB(static_cast<std::int32_t>(a_scale * 65536), 20);
			} else {
				UB(0, 1);
			}
			UB(0, 1);
			UB(16, 5);
			SB(a_tx, 16);
			SB(a_ty, 16);
			Align();
		}
		void Bytes(const std::vector<std::uint8_t>& a_bytes)
		{
			Align();
			bytes.insert(bytes.end(), a_bytes.begin(), a_bytes.end());
		}

		std::vector<std::uint8_t> bytes;

	private:
		unsigned _bit{ 0 };
	};

	std::vector<std::uint8_t> Tag(std::uint16_t a_code, const std::vector<std::uint8_t>& a_body)
	{
		Writer w;
		w.U16(static_cast<std::uint16_t>((a_code << 6) | 0x3F));
		w.U32(static_cast<std::uint32_t>(a_body.size()));
		w.Bytes(a_body);
		return w.bytes;
	}

	// A shape record stream in progress: styles first, then edges in twips.
	class ShapeWriter
	{
	public:
		explicit ShapeWriter(int a_version = 3) : _ver(a_version) {}

		// One style array: solid fills given as 0xAARRGGBB (alpha ignored below DefineShape3).
		ShapeWriter& Fills(std::vector<std::uint32_t> a_colors)
		{
			_w.U8(static_cast<std::uint8_t>(a_colors.size()));
			for (const auto c : a_colors) {
				_w.U8(0x00);
				Color(c);
			}
			return *this;
		}
		ShapeWriter& LinearFill(std::uint32_t a_from, std::uint32_t a_to)
		{
			_w.U8(1);
			_w.U8(0x10);
			_w.Matrix();
			_w.UB(0, 2);
			_w.UB(0, 2);
			_w.UB(2, 4);
			_w.U8(0);
			Color(a_from);
			_w.U8(255);
			Color(a_to);
			return *this;
		}
		ShapeWriter& BitmapFill(std::uint16_t a_bitmap)
		{
			_w.U8(1);
			_w.U8(0x41);
			_w.U16(a_bitmap);
			_w.Matrix();
			return *this;
		}
		ShapeWriter& Lines(std::vector<std::pair<std::uint16_t, std::uint32_t>> a_lines)
		{
			_w.U8(static_cast<std::uint8_t>(a_lines.size()));
			for (const auto& [width, color] : a_lines) {
				_w.U16(width);
				Color(color);
			}
			return *this;
		}
		ShapeWriter& Bits()
		{
			_w.Align();
			_w.UB(4, 4);
			_w.UB(4, 4);
			return *this;
		}
		// Style change: fill0 / fill1 / line < 0 leave them as they are.
		ShapeWriter& Move(std::int32_t a_x, std::int32_t a_y, int a_fill0 = -1, int a_fill1 = -1, int a_line = -1)
		{
			_w.UB(0, 1);
			_w.UB(0, 1);                    // new styles
			_w.UB(a_line >= 0 ? 1 : 0, 1);  // line
			_w.UB(a_fill1 >= 0 ? 1 : 0, 1);
			_w.UB(a_fill0 >= 0 ? 1 : 0, 1);
			_w.UB(1, 1);                    // move to
			_w.UB(17, 5);
			_w.SB(a_x, 17);
			_w.SB(a_y, 17);
			if (a_fill0 >= 0) {
				_w.UB(static_cast<std::uint32_t>(a_fill0), 4);
			}
			if (a_fill1 >= 0) {
				_w.UB(static_cast<std::uint32_t>(a_fill1), 4);
			}
			if (a_line >= 0) {
				_w.UB(static_cast<std::uint32_t>(a_line), 4);
			}
			return *this;
		}
		// Style change with new style arrays: one solid fill, picked as fill 1 in the same record.
		ShapeWriter& NewFill(std::uint32_t a_color)
		{
			_w.UB(0, 1);
			_w.UB(1, 1);  // new styles
			_w.UB(0, 1);
			_w.UB(1, 1);  // fill1
			_w.UB(0, 1);
			_w.UB(0, 1);
			_w.UB(1, 4);  // fill1 = 1, in the new array
			Fills({ a_color });
			Lines({});
			Bits();
			return *this;
		}
		ShapeWriter& Line(std::int32_t a_dx, std::int32_t a_dy)
		{
			_w.UB(1, 1);
			_w.UB(1, 1);
			_w.UB(15, 4);  // 17 bits
			_w.UB(1, 1);   // general line
			_w.SB(a_dx, 17);
			_w.SB(a_dy, 17);
			return *this;
		}
		ShapeWriter& Curve(std::int32_t a_cx, std::int32_t a_cy, std::int32_t a_ax, std::int32_t a_ay)
		{
			_w.UB(1, 1);
			_w.UB(0, 1);
			_w.UB(15, 4);
			_w.SB(a_cx, 17);
			_w.SB(a_cy, 17);
			_w.SB(a_ax, 17);
			_w.SB(a_ay, 17);
			return *this;
		}
		// A square path from (x, y), `a_size` twips a side, clockwise.
		ShapeWriter& Square(std::int32_t a_x, std::int32_t a_y, std::int32_t a_size, int a_fill0, int a_fill1)
		{
			Move(a_x, a_y, a_fill0, a_fill1);
			return Line(a_size, 0).Line(0, a_size).Line(-a_size, 0).Line(0, -a_size);
		}

		std::vector<std::uint8_t> Define(std::uint16_t a_id)
		{
			_w.UB(0, 6);  // end of shape
			Writer t;
			t.U16(a_id);
			t.Rect(0, 2560, 0, 2560);
			t.Bytes(_w.bytes);
			const std::uint16_t code = _ver == 1 ? 2 : _ver == 2 ? 22 : 32;
			return Tag(code, t.bytes);
		}

	private:
		void Color(std::uint32_t a_argb)
		{
			_w.U8(static_cast<std::uint8_t>(a_argb >> 16));
			_w.U8(static_cast<std::uint8_t>(a_argb >> 8));
			_w.U8(static_cast<std::uint8_t>(a_argb));
			if (_ver >= 3) {
				_w.U8(static_cast<std::uint8_t>(a_argb >> 24));
			}
		}

		Writer _w;
		int    _ver;
	};

	struct PlaceArgs
	{
		std::uint16_t depth{ 1 };
		int           id{ -1 };  // -1: none (a move)
		bool          move{ false };
		bool          matrix{ false };
		std::int32_t  tx{ 0 }, ty{ 0 };
		double        scale{ 1.0 };
		int           alphaMul{ -1 };  // colour transform alpha multiplier (256 = 1), -1: none
		int           clipDepth{ -1 };
	};

	std::vector<std::uint8_t> Place(const PlaceArgs& a)
	{
		Writer w;
		std::uint8_t flags = 0;
		flags |= a.move ? 1 : 0;
		flags |= a.id >= 0 ? 2 : 0;
		flags |= a.matrix ? 4 : 0;
		flags |= a.alphaMul >= 0 ? 8 : 0;
		flags |= a.clipDepth >= 0 ? 64 : 0;
		w.U8(flags);
		w.U16(a.depth);
		if (a.id >= 0) {
			w.U16(static_cast<std::uint16_t>(a.id));
		}
		if (a.matrix) {
			w.Matrix(a.tx, a.ty, a.scale);
		}
		if (a.alphaMul >= 0) {
			w.UB(0, 1);  // add
			w.UB(1, 1);  // mul
			w.UB(10, 4);
			w.SB(256, 10);
			w.SB(256, 10);
			w.SB(256, 10);
			w.SB(a.alphaMul, 10);
			w.Align();
		}
		if (a.clipDepth >= 0) {
			w.U16(static_cast<std::uint16_t>(a.clipDepth));
		}
		return Tag(26, w.bytes);
	}

	std::vector<std::uint8_t> Label(std::string_view a_label)
	{
		Writer w;
		w.Str(a_label);
		return Tag(43, w.bytes);
	}

	std::vector<std::uint8_t> ShowFrame() { return Tag(1, {}); }

	std::vector<std::uint8_t> Export(std::uint16_t a_id, std::string_view a_name)
	{
		Writer w;
		w.U16(1);
		w.U16(a_id);
		w.Str(a_name);
		return Tag(56, w.bytes);
	}
	std::vector<std::uint8_t> Remove(std::uint16_t a_depth)
	{
		Writer w;
		w.U16(a_depth);
		return Tag(28, w.bytes);
	}

	std::vector<std::uint8_t> Sprite(std::uint16_t a_id, const std::vector<std::vector<std::uint8_t>>& a_tags)
	{
		Writer w;
		w.U16(a_id);
		w.U16(1);
		for (const auto& t : a_tags) {
			w.Bytes(t);
		}
		return Tag(39, w.bytes);
	}

	// The body after the 8-byte header: a 128 x 128 stage, then the tags and End.
	std::vector<std::uint8_t> Body(const std::vector<std::vector<std::uint8_t>>& a_tags)
	{
		Writer w;
		w.Rect(0, 2560, 0, 2560);
		w.U16(24 << 8);
		w.U16(1);
		for (const auto& t : a_tags) {
			w.Bytes(t);
		}
		w.U16(0);
		return w.bytes;
	}

	SwfMovie Movie(const std::vector<std::vector<std::uint8_t>>& a_tags)
	{
		const auto body = Body(a_tags);
		auto       movie = SwfMovie::Parse(body);
		REQUIRE(movie);
		return *movie;
	}

	bool Has(const std::string& a_text, std::string_view a_part) { return a_text.find(a_part) != std::string::npos; }

	constexpr std::uint32_t kRed = 0xFFFF0000;
	constexpr std::uint32_t kBlue = 0xFF0000FF;
}

TEST_CASE("ReadSwfHeader tells the compression", "[swf]")
{
	const std::vector<std::uint8_t> cws{ 'C', 'W', 'S', 10, 0x10, 0x20, 0, 0 };
	const auto                      header = ReadSwfHeader(cws);
	REQUIRE(header);
	CHECK(header->compression == SwfHeader::Compression::Zlib);
	CHECK(header->version == 10);
	CHECK(header->fileLength == 0x2010);

	CHECK(ReadSwfHeader(std::vector<std::uint8_t>{ 'F', 'W', 'S', 8, 0, 0, 0, 0 })->compression == SwfHeader::Compression::None);
	CHECK(ReadSwfHeader(std::vector<std::uint8_t>{ 'Z', 'W', 'S', 13, 0, 0, 0, 0 })->compression == SwfHeader::Compression::Lzma);
	CHECK(ReadSwfHeader(std::vector<std::uint8_t>{ 'C', 'F', 'X', 8, 0, 0, 0, 0 })->compression == SwfHeader::Compression::Zlib);
	CHECK_FALSE(ReadSwfHeader(std::vector<std::uint8_t>{ 'P', 'N', 'G', 8, 0, 0, 0, 0 }));
	CHECK_FALSE(ReadSwfHeader(std::vector<std::uint8_t>{ 'F', 'W', 'S' }));
}

TEST_CASE("A labelled frame becomes an SVG of its shapes in stage pixels", "[swf]")
{
	const auto movie = Movie({ ShapeWriter().Fills({ kRed }).Lines({}).Bits().Square(0, 0, 200, -1, 1).Define(1),
		Label("weapon_sword"), Place({ .depth = 1, .id = 1, .matrix = true, .tx = 400, .ty = 200 }), ShowFrame() });

	CHECK(movie.Labels() == std::vector<std::string>{ "weapon_sword" });
	std::string why;
	const auto  svg = movie.FrameSvg("weapon_sword", std::nullopt, &why);
	INFO(why);
	REQUIRE(svg);
	CHECK(svg->starts_with("<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 128 128\" width=\"128\" height=\"128\""));
	CHECK(Has(*svg, "<path d=\"M20 10L30 10L30 20L20 20Z\" fill=\"#ff0000\"/>"));
	CHECK(svg->ends_with("</svg>"));
}

TEST_CASE("Tint replaces the colour and keeps its alpha", "[swf]")
{
	const auto movie = Movie({ ShapeWriter().Fills({ 0x80FF0000 }).Lines({}).Bits().Square(0, 0, 200, -1, 1).Define(1),
		Label("a"), Place({ .depth = 1, .id = 1 }), ShowFrame() });
	const auto plain = movie.FrameSvg("a");
	REQUIRE(plain);
	CHECK(Has(*plain, "fill=\"#ff0000\" fill-opacity=\"0.502\""));
	const auto tinted = movie.FrameSvg("a", 0x2E9FDB);
	REQUIRE(tinted);
	CHECK(Has(*tinted, "fill=\"#2e9fdb\" fill-opacity=\"0.502\""));
	CHECK_FALSE(Has(*tinted, "#ff0000"));
}

TEST_CASE("Labels are trimmed and found case-insensitively", "[swf]")
{
	const auto movie = Movie({ ShapeWriter().Fills({ kRed }).Lines({}).Bits().Square(0, 0, 200, -1, 1).Define(1),
		Label("potion_health\n"), Place({ .depth = 1, .id = 1 }), ShowFrame(), Label("  "), ShowFrame() });
	CHECK(movie.Labels() == std::vector<std::string>{ "potion_health" });
	CHECK(movie.FrameSvg("potion_health"));
	CHECK(movie.FrameSvg("Potion_Health"));
	std::string why;
	CHECK_FALSE(movie.FrameSvg("potion_magic", std::nullopt, &why));
	CHECK(Has(why, "no frame label"));
}

TEST_CASE("Fill style 0 edges run the other way and still close", "[swf]")
{
	// The same square on the left of its edges (fill0): counter-clockwise once reversed.
	const auto movie = Movie({ ShapeWriter().Fills({ kRed }).Lines({}).Bits().Square(0, 0, 200, 1, -1).Define(1),
		Label("a"), Place({ .depth = 1, .id = 1 }), ShowFrame() });
	const auto svg = movie.FrameSvg("a");
	REQUIRE(svg);
	CHECK(Has(*svg, "<path d=\"M10 0L0 0L0 10L10 10Z\" fill=\"#ff0000\"/>"));
}

TEST_CASE("Shared edges of two fills give each fill its closed outline", "[swf]")
{
	// Two squares side by side drawn as one outline plus a shared middle edge: fill 1 left, fill 2 right.
	auto shape = ShapeWriter().Fills({ kRed, kBlue }).Lines({}).Bits();
	shape.Move(0, 0, 0, 1).Line(200, 0);                   // top of left (fill1 = red)
	shape.Move(200, 0, 2, 1).Line(0, 200);                 // middle: red on the right side of the edge, blue on its left
	shape.Move(200, 200, 0, 1).Line(-200, 0).Line(0, -200);
	shape.Move(200, 0, 0, 2).Line(200, 0).Line(0, 200).Line(-200, 0);
	const auto movie = Movie({ shape.Define(1), Label("a"), Place({ .depth = 1, .id = 1 }), ShowFrame() });
	const auto svg = movie.FrameSvg("a");
	REQUIRE(svg);
	CHECK(Has(*svg, "<path d=\"M0 0L10 0L10 10L0 10Z\" fill=\"#ff0000\"/>"));
	CHECK(Has(*svg, "<path d=\"M10 10L10 0L20 0L20 10Z\" fill=\"#0000ff\"/>"));
}

TEST_CASE("New style arrays start a layer, and the record's indices are into them", "[swf]")
{
	auto shape = ShapeWriter(2).Fills({ kRed }).Lines({}).Bits().Square(0, 0, 200, -1, 1);
	shape.NewFill(kBlue).Move(400, 0).Line(200, 0).Line(0, 200).Line(-200, 0).Line(0, -200);
	const auto movie = Movie({ shape.Define(1), Label("a"), Place({ .depth = 1, .id = 1 }), ShowFrame() });
	const auto svg = movie.FrameSvg("a");
	REQUIRE(svg);
	const auto red = svg->find("#ff0000");
	const auto blue = svg->find("#0000ff");
	REQUIRE(red != std::string::npos);
	REQUIRE(blue != std::string::npos);
	CHECK(red < blue);  // drawn in layer order
	CHECK(Has(*svg, "M20 0L30 0L30 10L20 10Z"));
}

TEST_CASE("Curves are quadratic, lines are strokes scaled with the shape", "[swf]")
{
	auto shape = ShapeWriter().Fills({}).Lines({ { 40, kBlue } }).Bits();
	shape.Move(0, 0, -1, -1, 1).Curve(200, 0, 0, 200);
	const auto movie = Movie({ shape.Define(1), Label("a"), Place({ .depth = 1, .id = 1, .matrix = true, .scale = 2.0 }), ShowFrame() });
	const auto svg = movie.FrameSvg("a");
	REQUIRE(svg);
	CHECK(Has(*svg, "<path fill=\"none\" d=\"M0 0Q20 0 20 20\" stroke=\"#0000ff\" stroke-width=\"4\" stroke-linecap=\"round\" stroke-linejoin=\"round\"/>"));
}

TEST_CASE("A sprite shows what it placed, even without ShowFrame", "[swf]")
{
	const auto movie = Movie({ ShapeWriter().Fills({ kRed }).Lines({}).Bits().Square(0, 0, 200, -1, 1).Define(1),
		Sprite(2, { Place({ .depth = 1, .id = 1, .matrix = true, .tx = 20, .ty = 0 }) }),  // no ShowFrame, no End
		Label("a"), Place({ .depth = 2, .id = 2, .matrix = true, .tx = 200, .ty = 200 }), ShowFrame() });
	const auto svg = movie.FrameSvg("a");
	REQUIRE(svg);
	CHECK(Has(*svg, "M11 10L21 10L21 20L11 20Z"));
}

TEST_CASE("A sprite that keeps playing animates its frames with SMIL", "[swf]")
{
	const auto square = ShapeWriter().Fills({ kRed }).Lines({}).Bits().Square(0, 0, 200, -1, 1).Define(1);
	// Two frames: the square moves. 24 fps -> 2 frames last 0.083 s.
	const auto movie = Movie({ square,
		Sprite(2, { Place({ .depth = 1, .id = 1 }), ShowFrame(), Place({ .depth = 1, .move = true, .matrix = true, .tx = 200 }), ShowFrame() }),
		Label("a"), Place({ .depth = 1, .id = 2 }), ShowFrame() });
	const auto svg = movie.FrameSvg("a");
	REQUIRE(svg);
	CHECK(Has(*svg, R"(<g display="inline"><animate attributeName="display" calcMode="discrete" dur="0.083s" repeatCount="indefinite" values="inline;none" keyTimes="0;0.5"/>)"));
	CHECK(Has(*svg, R"(<g display="none"><animate attributeName="display" calcMode="discrete" dur="0.083s" repeatCount="indefinite" values="none;inline" keyTimes="0;0.5"/>)"));
	CHECK(Has(*svg, "M0 0L10 0L10 10L0 10Z"));   // frame 1
	CHECK(Has(*svg, "M10 0L20 0L20 10L10 10Z"));  // frame 2
}

TEST_CASE("A sprite that stops itself is a still picture, or plays once when it stops later", "[swf]")
{
	const auto square = ShapeWriter().Fills({ kRed }).Lines({}).Bits().Square(0, 0, 200, -1, 1).Define(1);
	const auto stop = Tag(12, { 0x07, 0x00 });  // DoAction: stop(); End
	const auto moving = [&](std::vector<std::vector<std::uint8_t>> a_first, std::vector<std::vector<std::uint8_t>> a_second) {
		std::vector<std::vector<std::uint8_t>> tags{ Place({ .depth = 1, .id = 1 }) };
		tags.insert(tags.end(), a_first.begin(), a_first.end());
		tags.push_back(ShowFrame());
		tags.push_back(Place({ .depth = 1, .move = true, .matrix = true, .tx = 200 }));
		tags.insert(tags.end(), a_second.begin(), a_second.end());
		tags.push_back(ShowFrame());
		tags.push_back(Place({ .depth = 1, .move = true, .matrix = true, .tx = 400 }));
		tags.push_back(ShowFrame());
		return tags;
	};

	const auto still = Movie({ square, Sprite(2, moving({ stop }, {})), Label("a"), Place({ .depth = 1, .id = 2 }), ShowFrame() }).FrameSvg("a");
	REQUIRE(still);
	CHECK_FALSE(Has(*still, "<animate"));
	CHECK(Has(*still, "M0 0L10 0L10 10L0 10Z"));

	// stop() on frame 2: frames 1 and 2 play once and the second stays.
	const auto once = Movie({ square, Sprite(2, moving({}, { stop })), Label("a"), Place({ .depth = 1, .id = 2 }), ShowFrame() }).FrameSvg("a");
	REQUIRE(once);
	CHECK(Has(*once, R"(fill="freeze")"));
	CHECK_FALSE(Has(*once, "indefinite"));
	CHECK_FALSE(Has(*once, "M20 0L30 0"));  // frame 3 never shows
}

TEST_CASE("Sprite frames that never change are drawn once", "[swf]")
{
	const auto movie = Movie({ ShapeWriter().Fills({ kRed }).Lines({}).Bits().Square(0, 0, 200, -1, 1).Define(1),
		Sprite(2, { Place({ .depth = 1, .id = 1 }), ShowFrame(), ShowFrame(), ShowFrame() }), Label("a"), Place({ .depth = 1, .id = 2 }), ShowFrame() });
	const auto svg = movie.FrameSvg("a");
	REQUIRE(svg);
	CHECK_FALSE(Has(*svg, "<animate"));
}

TEST_CASE("The invisible hit box is left out; a frame of nothing has no SVG", "[swf]")
{
	const auto box = ShapeWriter().Fills({ kRed }).Lines({}).Bits().Square(0, 0, 2560, -1, 1).Define(1);
	const auto icon = ShapeWriter().Fills({ kBlue }).Lines({}).Bits().Square(0, 0, 200, -1, 1).Define(2);
	const auto movie = Movie({ box, icon,
		Label("icon"), Place({ .depth = 1, .id = 1, .alphaMul = 0 }), Place({ .depth = 2, .id = 2 }), ShowFrame(),
		Remove(2), Label("empty"), ShowFrame() });
	const auto svg = movie.FrameSvg("icon");
	REQUIRE(svg);
	CHECK_FALSE(Has(*svg, "#ff0000"));
	CHECK(Has(*svg, "#0000ff"));
	std::string why;
	CHECK_FALSE(movie.FrameSvg("empty", std::nullopt, &why));
	CHECK(Has(why, "draws nothing"));
}

TEST_CASE("Each label shows its own frame's display list", "[swf]")
{
	const auto movie = Movie({ ShapeWriter().Fills({ kRed }).Lines({}).Bits().Square(0, 0, 200, -1, 1).Define(1),
		ShapeWriter().Fills({ kBlue }).Lines({}).Bits().Square(0, 0, 200, -1, 1).Define(2),
		Label("one"), Place({ .depth = 1, .id = 1 }), ShowFrame(),
		Label("two"), Remove(1), Place({ .depth = 1, .id = 2 }), ShowFrame(),
		Label("moved"), Place({ .depth = 1, .move = true, .matrix = true, .tx = 200, .ty = 0 }), ShowFrame() });
	CHECK(movie.Labels() == std::vector<std::string>{ "one", "two", "moved" });
	const auto one = movie.FrameSvg("one");
	const auto two = movie.FrameSvg("two");
	const auto moved = movie.FrameSvg("moved");
	REQUIRE((one && two && moved));
	CHECK((Has(*one, "#ff0000") && !Has(*one, "#0000ff")));
	CHECK((Has(*two, "#0000ff") && !Has(*two, "#ff0000")));
	CHECK(Has(*moved, "<path d=\"M10 0L20 0L20 10L10 10Z\" fill=\"#0000ff\"/>"));  // a move keeps the character
}

TEST_CASE("Gradients become SVG gradients, and a tint flattens them", "[swf]")
{
	auto shape = ShapeWriter().LinearFill(kRed, kBlue).Lines({}).Bits().Square(0, 0, 200, -1, 1);
	const auto movie = Movie({ shape.Define(1), Label("a"), Place({ .depth = 1, .id = 1 }), ShowFrame() });
	const auto svg = movie.FrameSvg("a");
	REQUIRE(svg);
	CHECK(Has(*svg, "<defs><linearGradient id=\"g1\" gradientUnits=\"userSpaceOnUse\" x1=\"-16384\" y1=\"0\" x2=\"16384\" y2=\"0\" gradientTransform=\"matrix(0.05 0 0 0.05 0 0)\">"));
	CHECK(Has(*svg, "<stop offset=\"0\" stop-color=\"#ff0000\"/><stop offset=\"1\" stop-color=\"#0000ff\"/>"));
	CHECK(Has(*svg, "fill=\"url(#g1)\""));
	const auto tinted = movie.FrameSvg("a", 0x00FF00);
	REQUIRE(tinted);
	CHECK_FALSE(Has(*tinted, "Gradient"));
	CHECK(Has(*tinted, "fill=\"#00ff00\""));
}

TEST_CASE("Clip layers mask the depths under them", "[swf]")
{
	const auto movie = Movie({ ShapeWriter().Fills({ kRed }).Lines({}).Bits().Square(0, 0, 200, -1, 1).Define(1),
		ShapeWriter().Fills({ kBlue }).Lines({}).Bits().Square(0, 0, 400, -1, 1).Define(2),
		Label("a"), Place({ .depth = 1, .id = 1, .clipDepth = 2 }), Place({ .depth = 2, .id = 2 }), ShowFrame() });
	const auto svg = movie.FrameSvg("a");
	REQUIRE(svg);
	CHECK(Has(*svg, "<defs><clipPath id=\"c1\"><path d=\"M0 0L10 0L10 10L0 10Z\"/></clipPath></defs>"));
	CHECK(Has(*svg, "<g clip-path=\"url(#c1)\"><path d=\"M0 0L20 0L20 20L0 20Z\" fill=\"#0000ff\"/></g>"));
}

TEST_CASE("Frames with bitmaps or undefined characters have no SVG", "[swf]")
{
	const auto movie = Movie({ ShapeWriter().BitmapFill(5).Lines({}).Bits().Square(0, 0, 200, -1, 1).Define(1),
		Tag(36, { 7, 0, 5, 1, 0, 1, 0 }),  // DefineBitsLossless2, id 7
		Label("fill"), Place({ .depth = 1, .id = 1 }), ShowFrame(),
		Label("bitmap"), Remove(1), Place({ .depth = 1, .id = 7 }), ShowFrame(),
		Label("missing"), Remove(1), Place({ .depth = 1, .id = 99 }), ShowFrame() });
	std::string why;
	CHECK_FALSE(movie.FrameSvg("fill", std::nullopt, &why));
	CHECK(Has(why, "bitmap fill"));
	CHECK_FALSE(movie.FrameSvg("bitmap", std::nullopt, &why));
	CHECK(Has(why, "bitmap"));
	CHECK_FALSE(movie.FrameSvg("missing", std::nullopt, &why));
	CHECK(Has(why, "not defined"));
}

TEST_CASE("A sprite that places itself stops at the nesting cap", "[swf]")
{
	const auto movie = Movie({ ShapeWriter().Fills({ kRed }).Lines({}).Bits().Square(0, 0, 200, -1, 1).Define(1),
		Sprite(2, { Place({ .depth = 1, .id = 1 }), Place({ .depth = 2, .id = 2 }), ShowFrame() }),
		Label("a"), Place({ .depth = 1, .id = 2 }), ShowFrame() });
	std::string why;
	CHECK_FALSE(movie.FrameSvg("a", std::nullopt, &why));
	CHECK(Has(why, "nested"));
}

TEST_CASE("Truncated and corrupted input never crashes", "[swf]")
{
	auto shape = ShapeWriter().Fills({ kRed }).Lines({ { 20, kBlue } }).Bits().Square(0, 0, 200, -1, 1);
	shape.Move(0, 0, -1, -1, 1).Curve(100, 0, 0, 100);
	const auto body = Body({ shape.Define(1), Sprite(2, { Place({ .depth = 1, .id = 1, .matrix = true, .tx = 5 }) }), Label("a"),
		Place({ .depth = 1, .id = 2, .alphaMul = 200 }), ShowFrame() });
	REQUIRE(SwfMovie::Parse(body)->FrameSvg("a"));

	std::size_t parsed = 0;
	for (std::size_t length = 0; length <= body.size(); ++length) {
		const std::vector<std::uint8_t> cut(body.begin(), body.begin() + static_cast<std::ptrdiff_t>(length));
		if (const auto movie = SwfMovie::Parse(cut)) {
			++parsed;
			for (const auto& label : movie->Labels()) {
				(void)movie->FrameSvg(label);
			}
			(void)movie->FrameSvg("a");
		}
	}
	CHECK(parsed > 0);

	std::uint32_t seed = 12345;
	for (int round = 0; round < 2000; ++round) {
		auto bytes = body;
		for (int flips = 0; flips < 4; ++flips) {
			seed = seed * 1664525u + 1013904223u;
			bytes[seed % bytes.size()] ^= static_cast<std::uint8_t>(seed >> 24);
		}
		if (const auto movie = SwfMovie::Parse(bytes)) {
			for (const auto& label : movie->Labels()) {
				(void)movie->FrameSvg(label, 0xFFFFFF);
			}
		}
	}
	SUCCEED();
}

// Not run by default: converts every label of the uncompressed SWF bodies in DOVA_SWF_SAMPLES (a folder of *.body files,
// the bytes after the 8-byte header of real icon SWFs) into DOVA_SWF_SAMPLES/svg, to compare against the game's icons.
TEST_CASE("An exported sprite's numbered frame is drawn on a viewBox fitted to it", "[swf]")
{
	// SkyUI's button art: one sprite, "ButtonArt", whose frame n is the key with SKSE code n.
	auto stroked = ShapeWriter().Fills({}).Lines({ { 40, kBlue } }).Bits();
	stroked.Move(0, 0, -1, -1, 1).Line(400, 0);
	const auto movie = Movie({ ShapeWriter().Fills({ kRed }).Lines({}).Bits().Square(0, 0, 200, -1, 1).Define(1), stroked.Define(3),
		Sprite(2, { Place({ .depth = 1, .id = 1, .matrix = true, .tx = 100, .ty = 60 }), ShowFrame(),         // frame 1
					   Remove(1), Place({ .depth = 1, .id = 1, .matrix = true, .tx = 0, .ty = 0, .scale = 2.0 }), ShowFrame(),  // 2
					   Remove(1), Place({ .depth = 1, .id = 3, .matrix = true, .tx = 20, .ty = 20 }), ShowFrame() }),  // 3
		Export(2, "ButtonArt"), ShowFrame() });

	std::string why;
	const auto  first = movie.SymbolFrameSvg("ButtonArt", 1, &why);
	INFO(why);
	REQUIRE(first);
	CHECK(first->starts_with("<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"5 3 10 10\" width=\"10\" height=\"10\""));
	CHECK(Has(*first, "M5 3L15 3L15 13L5 13Z"));
	const auto second = movie.SymbolFrameSvg("buttonart", 2);  // any case
	REQUIRE(second);
	CHECK(Has(*second, "viewBox=\"0 0 20 20\""));
	const auto third = movie.SymbolFrameSvg("ButtonArt", 3);  // a stroke counts half its width beyond its path
	REQUIRE(third);
	CHECK(Has(*third, "viewBox=\"0 0 22 2\""));

	CHECK_FALSE(movie.SymbolFrameSvg("ButtonArt", 4, &why));
	CHECK(Has(why, "has 3 frames"));
	CHECK_FALSE(movie.SymbolFrameSvg("ButtonArt", 0));
	CHECK_FALSE(movie.SymbolFrameSvg("KeyArt", 1, &why));
	CHECK(Has(why, "no symbol"));
}

TEST_CASE("A symbol that is no sprite, or a frame of nothing, has no SVG", "[swf]")
{
	const auto movie = Movie({ ShapeWriter().Fills({ kRed }).Lines({}).Bits().Square(0, 0, 200, -1, 1).Define(1),
		Sprite(2, { ShowFrame(), Place({ .depth = 1, .id = 1, .alphaMul = 0 }), ShowFrame() }), Export(1, "Shape"), Export(2, "Empty"), ShowFrame() });
	std::string why;
	CHECK_FALSE(movie.SymbolFrameSvg("Shape", 1, &why));
	CHECK(Has(why, "not a sprite"));
	CHECK_FALSE(movie.SymbolFrameSvg("Empty", 1, &why));
	CHECK(Has(why, "draws nothing"));
	CHECK_FALSE(movie.SymbolFrameSvg("Empty", 2, &why));  // the invisible hit box only
	CHECK(Has(why, "draws nothing"));
}

TEST_CASE("Local icon SWFs convert", "[.swf-local]")
{
	std::string dir;
#ifdef _MSC_VER
	char*       value = nullptr;
	std::size_t size = 0;
	if (_dupenv_s(&value, &size, "DOVA_SWF_SAMPLES") == 0 && value) {
		dir = value;
		std::free(value);
	}
#else
	if (const char* value = std::getenv("DOVA_SWF_SAMPLES")) {
		dir = value;
	}
#endif
	if (dir.empty()) {
		SKIP("DOVA_SWF_SAMPLES is not set");
	}
	const std::filesystem::path root(dir);
	std::filesystem::create_directories(root / "svg");
	for (const auto& entry : std::filesystem::directory_iterator(root)) {
		if (entry.path().extension() != ".body") {
			continue;
		}
		std::ifstream             in(entry.path(), std::ios::binary);
		std::vector<std::uint8_t> bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
		std::string               error;
		const auto                movie = SwfMovie::Parse(bytes, &error);
		INFO(entry.path().string() << ": " << error);
		REQUIRE(movie);
		std::size_t ok = 0, failed = 0;
		std::ofstream log(root / "svg" / (entry.path().stem().string() + ".log"));
		for (const auto& label : movie->Labels()) {
			std::string why;
			if (const auto svg = movie->FrameSvg(label, std::nullopt, &why)) {
				++ok;
				std::ofstream(root / "svg" / (entry.path().stem().string() + "__" + label + ".svg"), std::ios::binary) << *svg;
			} else {
				++failed;
				log << label << ": " << why << "\n";
			}
		}
		// SkyUI's button art: the keys Dova Stash shows (Enter, K, F, the gamepad's A and LB), by SKSE code.
		for (const std::uint32_t code : { 1u, 28u, 37u, 33u, 42u, 29u, 57u, 156u, 258u, 276u, 274u, 280u }) {
			std::string why;
			if (const auto svg = movie->SymbolFrameSvg("ButtonArt", code, &why)) {
				std::ofstream(root / "svg" / std::format("{}__key{}.svg", entry.path().stem().string(), code), std::ios::binary) << *svg;
			} else if (why.find("no symbol") == std::string::npos) {
				log << "key " << code << ": " << why << "\n";
			}
		}
		log << ok << " converted, " << failed << " failed\n";
	}
}

TEST_CASE("ComposeBadgeSvg nests the badge in the bottom-right quarter, its ids kept apart", "[swfsvg]")
{
	const std::string base = R"x(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 128 128" width="128" height="128" fill-rule="evenodd"><defs><linearGradient id="g0"/></defs><path d="M0 0" fill="url(#g0)"/></svg>)x";
	const std::string badge = R"x(<svg xmlns="http://www.w3.org/2000/svg" viewBox="-4 0 64 64" width="64" height="64" fill-rule="evenodd"><defs><linearGradient id="g0"/></defs><path d="M1 1" fill="url(#g0)"/></svg>)x";
	const auto out = dova::core::ComposeBadgeSvg(base, badge);
	REQUIRE(out);
	CHECK(out->starts_with(R"x(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 128 128")x"));
	CHECK(out->ends_with("</svg></svg>"));
	CHECK(out->find(R"x(<svg viewBox="-4 0 64 64" fill-rule="evenodd" x="64" y="64" width="64" height="64">)x") != std::string::npos);
	CHECK(out->find(R"x(id="badge-g0")x") != std::string::npos);
	CHECK(out->find(R"x(fill="url(#badge-g0)")x") != std::string::npos);
	CHECK(out->find(R"x(<path d="M0 0" fill="url(#g0)"/>)x") != std::string::npos);  // the base keeps its own

	CHECK_FALSE(dova::core::ComposeBadgeSvg("<g/>", badge));
	CHECK_FALSE(dova::core::ComposeBadgeSvg(base, "<svg"));
}
