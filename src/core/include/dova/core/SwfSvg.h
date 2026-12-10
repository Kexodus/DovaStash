#pragma once

// One frame of an icon SWF as SVG (docs/PRISMA-UI.md §3.2): the Prisma page shows the player's own SkyUI / I4 icons
// (core::IconRef) instead of colour dots, converted at runtime from the SWFs the player already has.
//
// Scope is what icon SWFs use: AS2 movies whose root frame labels each place a few shapes and sprites, and an exported
// sprite's numbered frames (SkyUI's button art, SymbolFrameSvg).
// - Tags: DefineShape 1-4, DefineSprite, PlaceObject 1-3, RemoveObject 1-2, FrameLabel, ShowFrame. A frame that
//   places anything else (bitmaps, text, morph shapes, buttons, an undefined id) or fills with a bitmap has no SVG:
//   the caller falls back (the page's dot). Filters and blend modes are ignored.
// - Solid fills, linear / radial / focal gradients, line styles, colour transforms, clipping layers. A sprite shows
//   its first frame; a timeline that ends without ShowFrame still shows what it placed (as Flash does).
// - Labels are trimmed (some carry a stray newline); exact match first, then case-insensitive (AS2 gotoAndStop).
// - Tint (IconRef::color) replaces every colour's RGB and keeps its alpha, as SkyUI colours an icon.
// - The viewBox is the stage (icon SWFs are 128 x 128), in pixels.
//
// Hostile input is expected (any SWF a mod ships): every read is bounds-checked, sprite nesting and output size are
// capped, and a malformed shape only makes the frames that use it fail.
//
// The input is the decompressed body: the bytes after the 8-byte header (ReadSwfHeader tells how the rest is stored;
// the plugin inflates CWS with zlib).

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace dova::core
{
	struct SwfHeader
	{
		enum class Compression
		{
			None,  // FWS (Scaleform's GFX)
			Zlib,  // CWS (CFX)
			Lzma,  // ZWS: not supported by the plugin
		};

		Compression   compression{ Compression::None };
		std::uint8_t  version{ 0 };
		std::uint32_t fileLength{ 0 };  // the whole file, header included, uncompressed
	};

	inline constexpr std::size_t kSwfHeaderSize = 8;

	// The first 8 bytes of a .swf. nullopt when it is not one.
	[[nodiscard]] std::optional<SwfHeader> ReadSwfHeader(std::span<const std::uint8_t> a_file);

	class SwfMovie
	{
	public:
		// Parses the decompressed body (everything after the 8-byte header). nullopt when even the movie header or the
		// tag stream is unreadable; `a_error` says why. A bad definition only fails the frames that place it.
		[[nodiscard]] static std::optional<SwfMovie> Parse(std::span<const std::uint8_t> a_body, std::string* a_error = nullptr);

		// The root timeline's frame labels, trimmed, in timeline order.
		[[nodiscard]] std::vector<std::string> Labels() const;

		// The SVG of the root frame `a_label`, tinted with 0xRRGGBB when given. nullopt when the label is missing, the
		// frame shows nothing, or it uses something this converter does not draw; `a_why` says which. A sprite on the frame
		// that keeps playing in Flash (more than one differing frame, no stop() on its first) animates: each of its frames
		// is a group shown in turn by SMIL at the movie's frame rate, looping, or once and holding when a later frame stops
		// it. Without SMIL the first frame shows; an animation over the output cap is drawn as that still frame.
		[[nodiscard]] std::optional<std::string> FrameSvg(std::string_view a_label, std::optional<std::uint32_t> a_tint = std::nullopt,
			std::string* a_why = nullptr) const;

		// Frame `a_frame` (1-based, as gotoAndStop counts) of the sprite exported as `a_symbol` (ExportAssets: the exact
		// name, then any case), drawn still, its viewBox fitted to what it draws (strokes included). SkyUI's button art
		// is one: "ButtonArt" in skyui/buttonart.swf, whose frame n is the key with SKSE code n. nullopt when the symbol
		// is missing or not a sprite, the frame is past its end or draws nothing, or it uses what FrameSvg cannot draw.
		[[nodiscard]] std::optional<std::string> SymbolFrameSvg(std::string_view a_symbol, std::uint32_t a_frame, std::string* a_why = nullptr) const;

		struct Impl;

	private:
		explicit SwfMovie(std::shared_ptr<const Impl> a_impl) : _impl(std::move(a_impl)) {}
		std::shared_ptr<const Impl> _impl;
	};

	// A composed icon (DESIGN §10.3): `a_badge` drawn at half size in the bottom-right quarter of `a_base`'s viewBox, both
	// SVGs as FrameSvg makes them. The badge's ids are prefixed, so its gradients and clips never resolve to the base's.
	// nullopt when either is not a whole <svg> document.
	[[nodiscard]] std::optional<std::string> ComposeBadgeSvg(std::string_view a_base, std::string_view a_badge);
}
