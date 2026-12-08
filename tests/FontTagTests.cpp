#include <catch2/catch_test_macros.hpp>

#include <dova/core/FontTag.h>
#include <dova/core/SwfFont.h>

using namespace dova::core;

TEST_CASE("A font tag around one glyph is an icon", "[fonttag]")
{
	SECTION("Oblivion Interaction Icons' sOpen")
	{
		const auto icon = ParseFontTagIcon("<font face='$Iconographia' color='#E5C7AA'>X</font>");
		REQUIRE(icon);
		CHECK(icon->face == "$Iconographia");
		CHECK(icon->color == "#E5C7AA");
		CHECK(icon->glyph == "X");
		CHECK(icon->codepoint == 'X');
	}
	SECTION("spaces around the glyph and the tag, double quotes, lower-case colour, attribute order")
	{
		const auto icon = ParseFontTagIcon("  <FONT color=\"#c1a58b\" face=\"Iconographia\"> t </FONT> ");
		REQUIRE(icon);
		CHECK(icon->face == "Iconographia");
		CHECK(icon->color == "#C1A58B");
		CHECK(icon->glyph == "t");
	}
	SECTION("no colour")
	{
		const auto icon = ParseFontTagIcon("<font face='$Iconographia'> w </font>");
		REQUIRE(icon);
		CHECK(icon->color.empty());
	}
	SECTION("a colour that is not #RRGGBB is dropped")
	{
		const auto icon = ParseFontTagIcon("<font face='$Iconographia' color='red'>X</font>");
		REQUIRE(icon);
		CHECK(icon->color.empty());
	}
	SECTION("an entity and a multi-byte glyph")
	{
		CHECK(ParseFontTagIcon("<font face='Icons'>&amp;</font>")->glyph == "&");
		const auto icon = ParseFontTagIcon("<font face='Icons'>\xE2\x9C\x8B</font>");
		REQUIRE(icon);
		CHECK(icon->codepoint == 0x270B);
	}
}

TEST_CASE("Anything else is not an icon", "[fonttag]")
{
	CHECK_FALSE(ParseFontTagIcon("Open"));
	CHECK_FALSE(ParseFontTagIcon(""));
	CHECK_FALSE(ParseFontTagIcon("<font face='$Iconographia'>Open</font>"));
	CHECK_FALSE(ParseFontTagIcon("<font face='$Iconographia'> </font>"));
	CHECK_FALSE(ParseFontTagIcon("<font color='#E5C7AA'>X</font>"));
	CHECK_FALSE(ParseFontTagIcon("<font face=''>X</font>"));
	CHECK_FALSE(ParseFontTagIcon("<font face='$Iconographia'>X</font> Open"));
	CHECK_FALSE(ParseFontTagIcon(" <font face='$Iconographia' color='#E5C7AA'>B</font> <br> Locked Dwelling "));
	CHECK_FALSE(ParseFontTagIcon("<font face='$Iconographia'><b>X</b></font>"));
	CHECK_FALSE(ParseFontTagIcon("<fontx face='a'>X</fontx>"));
	CHECK_FALSE(ParseFontTagIcon("<font face='a'>X"));
}

TEST_CASE("An icon glyph becomes an SVG path cropped to its outline", "[fonttag]")
{
	SwfGlyph square;
	square.contours.push_back({ { { 100, -40, true }, { 500, -40, true }, { 500, 760, true }, { 100, 760, true } } });
	const auto path = GlyphSvgPath(square);
	REQUIRE(path);
	CHECK(path->width == 100);
	CHECK(path->height == 200);
	CHECK(path->d == "M0 200L100 200L100 0L0 0Z");

	SwfGlyph arch;
	arch.contours.push_back({ { { 0, 0, true }, { 200, 400, false }, { 400, 0, true } } });
	CHECK(GlyphSvgPath(arch)->d == "M0 100Q50 0 100 100Z");

	SwfGlyph round;  // only control points: starts between the first two
	round.contours.push_back({ { { 0, 0, false }, { 400, 0, false }, { 400, 400, false }, { 0, 400, false } } });
	CHECK(GlyphSvgPath(round)->d == "M50 100Q100 100 100 50Q100 0 50 0Q0 0 0 50Q0 100 50 100Z");

	CHECK_FALSE(GlyphSvgPath(SwfGlyph{}));
}

TEST_CASE("A solid icon path keeps the shapes and drops the holes cut in them", "[fonttag]")
{
	SwfGlyph framed;  // a square with a square hole (wound the other way)
	framed.contours.push_back({ { { 0, 0, true }, { 800, 0, true }, { 800, 800, true }, { 0, 800, true } } });
	framed.contours.push_back({ { { 200, 200, true }, { 200, 600, true }, { 600, 600, true }, { 600, 200, true } } });
	CHECK(GlyphSvgPath(framed)->d == "M0 200L200 200L200 0L0 0ZM50 150L50 50L150 50L150 150Z");
	const auto solid = GlyphSvgPath(framed, true);
	REQUIRE(solid);
	CHECK(solid->d == "M0 200L200 200L200 0L0 0Z");
	CHECK(solid->width == 200);
	CHECK(solid->height == 200);
}

TEST_CASE("A crosshair prompt's icon is the font tag in its verb", "[fonttag]")
{
	const auto icon = ParsePromptIcon("<font face='$Iconographia' color='#E5C7AA'>V</font>\nChest");
	REQUIRE(icon);
	CHECK(icon->glyph == "V");
	CHECK(icon->color == "#E5C7AA");
	CHECK(ParsePromptIcon(" <font face='$Iconographia' color='#E5C7AA'>B</font> <br> Locked Dwelling ")->glyph == "B");
	CHECK(ParsePromptIcon("<font color='#FF0000'>Steal</font> <font face='Icons'>S</font>\nSword")->glyph == "S");
	CHECK_FALSE(ParsePromptIcon("Search\nChest"));
	CHECK_FALSE(ParsePromptIcon("Search\n<font face='Icons'>V</font>"));  // only the verb's line
	CHECK_FALSE(ParsePromptIcon(""));
}
