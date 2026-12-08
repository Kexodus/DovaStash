#include <catch2/catch_test_macros.hpp>

#include <dova/core/FontTag.h>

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
