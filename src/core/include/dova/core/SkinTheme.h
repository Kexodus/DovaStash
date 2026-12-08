#pragma once

// Automatic UI reskin color analyzer and WCAG-safe palette synthesizer for Dova Stash's Prisma UI.
//
// Inspects the player's installed Skyrim UI SWFs (SkyUI inventorylists/itemcard/configpanel/bottombar, vanilla
// messagebox, UIExtensions listmenu, QuickLoot IE) to sample surface backgrounds, borders/dividers, selection bars,
// text colors, and chromatic accents — supporting both vector shapes (DefineShape 1-4 including StateNewStyles and
// PlaceObject2/3 ColorTransforms) and embedded bitmaps (DefineBitsLossless/2, DefineBitsJPEG2/3 via callbacks).
//
// From the raw samples, BuildSkinTheme synthesizes a cohesive, contrast-enforced set of CSS custom properties for
// both dark skins (Nordic UI, Dragonborn UI, Dear Diary Dark Mode, Untarnished UI, Edge UI, SkyUI) and light skins
// (Dear Diary parchment).
//
// Pure C++23 (no CommonLib, no zlib, no Win32): callers supply optional decompression/JPEG callbacks.

#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace dova::core
{
	struct Rgb
	{
		std::uint8_t r{ 0 };
		std::uint8_t g{ 0 };
		std::uint8_t b{ 0 };

		bool operator==(const Rgb&) const = default;
	};

	struct Rgba
	{
		std::uint8_t r{ 0 };
		std::uint8_t g{ 0 };
		std::uint8_t b{ 0 };
		std::uint8_t a{ 255 };

		[[nodiscard]] Rgb ToRgb() const noexcept { return { r, g, b }; }
		bool              operator==(const Rgba&) const = default;
	};

	struct Hsl
	{
		double h{ 0.0 };  // [0, 360)
		double s{ 0.0 };  // [0, 1]
		double l{ 0.0 };  // [0, 1]
	};

	[[nodiscard]] Hsl         RgbToHsl(Rgb a_c) noexcept;
	[[nodiscard]] Rgb         HslToRgb(Hsl a_c) noexcept;
	[[nodiscard]] double      RelativeLuminance(Rgb a_c) noexcept;
	[[nodiscard]] double      ContrastRatio(Rgb a_a, Rgb a_b) noexcept;
	[[nodiscard]] std::string FormatHex(Rgb a_c);
	[[nodiscard]] std::string FormatRgba(Rgb a_c, double a_alpha);

	struct ColorSample
	{
		Rgb          color;
		std::uint8_t alpha{ 255 };
		double       weight{ 1.0 };
	};

	struct SkinSamples
	{
		std::vector<ColorSample> surfaces;      // panel / card / dialog backgrounds
		std::vector<ColorSample> borders;       // panel frames, dividers, hairlines
		std::vector<ColorSample> selections;    // active row highlight / selection markers
		std::vector<ColorSample> primaryTexts;  // primary text fields
		std::vector<ColorSample> mutedTexts;    // secondary / label / button text fields
		std::vector<ColorSample> accents;       // chromatic accents (ornaments, meters, trims)

		[[nodiscard]] bool Empty() const noexcept
		{
			return surfaces.empty() && borders.empty() && selections.empty() && primaryTexts.empty() && mutedTexts.empty() && accents.empty();
		}
	};

	// Which Skyrim UI SWF is being analyzed: guides sprite names and relative sample weights.
	enum class SwfSkinSource
	{
		InventoryLists,  // Interface/skyui/inventorylists.swf
		ItemCard,        // Interface/skyui/itemcard.swf
		MessageBox,      // Interface/messagebox.swf
		ConfigPanel,     // Interface/skyui/configpanel.swf
		BottomBar,       // Interface/skyui/bottombar.swf
		ListMenu,        // Interface/listmenu.swf
		LootMenu,        // Interface/LootMenuIE.swf
		Generic,
	};

	struct DecodedBitmap
	{
		std::uint32_t             width{ 0 };
		std::uint32_t             height{ 0 };
		std::vector<std::uint8_t> rgba;  // straight (non-premultiplied) RGBA, 4 * width * height bytes
	};

	// Optional callbacks supplied by the plugin layer (zlib inflate + WIC JPEG decode).
	struct SwfBitmapDecoder
	{
		std::function<std::optional<std::vector<std::uint8_t>>(std::span<const std::uint8_t>)> inflateZlib;
		std::function<std::optional<DecodedBitmap>(std::span<const std::uint8_t> a_jpeg, std::span<const std::uint8_t> a_alphaZlib)> decodeJpeg;
	};

	// Extracts color samples from one decompressed SWF body (bytes after the 8-byte header) into `a_out`.
	// Returns the number of samples added. Safe on malformed SWFs.
	std::size_t AnalyzeSwfVisuals(std::span<const std::uint8_t> a_body, SwfSkinSource a_source, const SwfBitmapDecoder& a_decoder, SkinSamples& a_out);

	// Extracts surface, border, and chromatic accent samples directly from a straight-RGBA bitmap (also used by
	// AnalyzeSwfVisuals and unit tests).
	void SampleBitmapColors(const DecodedBitmap& a_bitmap, bool a_isPanelSurface, double a_weight, SkinSamples& a_out);

	struct SkinTheme
	{
		bool adapted{ false };
		bool isLight{ false };

		// Raw RGBs (kept for tests / contrast verification)
		Rgb bgRgb{ 6, 6, 6 };
		Rgb bg1Rgb{ 14, 14, 14 };
		Rgb bg2Rgb{ 30, 30, 30 };
		Rgb bg3Rgb{ 42, 42, 42 };
		Rgb lineRgb{ 60, 60, 60 };
		Rgb textRgb{ 212, 212, 212 };
		Rgb mutedRgb{ 156, 156, 156 };
		Rgb dimRgb{ 106, 106, 106 };
		Rgb accentRgb{ 255, 255, 255 };
		Rgb onAccentRgb{ 0, 0, 0 };
		Rgb onAccentMutedRgb{ 68, 68, 68 };
		Rgb onAccentLineRgb{ 153, 153, 153 };
		Rgb warnRgb{ 224, 176, 74 };
		Rgb errRgb{ 217, 99, 76 };

		// Formatted CSS values matching dist/Data/PrismaUI/views/DovaStash/style.css custom properties.
		std::string bg;
		std::string bg1;
		std::string bg2;
		std::string bg3;
		std::string line;
		std::string text;
		std::string muted;
		std::string dim;
		std::string accent;
		std::string onAccent;
		std::string onAccentMuted;
		std::string onAccentLine;
		std::string warn;
		std::string err;
		std::string scrim;
		std::string summary;
	};

	// Synthesizes a complete, WCAG-contrast-enforced theme from accumulated skin samples.
	[[nodiscard]] SkinTheme BuildSkinTheme(const SkinSamples& a_samples);
}
