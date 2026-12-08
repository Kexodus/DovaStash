#include "dova/core/SwfFont.h"

#include "dova/core/FormRef.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <format>
#include <limits>
#include <map>
#include <optional>
#include <string>
#include <unordered_map>
#include <utility>

namespace dova::core
{
	namespace
	{
		struct Malformed
		{
			const char* what;
		};

		constexpr std::size_t kMaxGlyphs = 16384;
		constexpr std::size_t kMaxEdgesPerGlyph = 16384;
		constexpr std::size_t kMaxKerningPairs = 10920;  // format 0 kern subtable uint16 length limit (~65535 bytes)

		class Bits
		{
		public:
			explicit Bits(std::span<const std::uint8_t> a_data) noexcept : _d(a_data) {}

			[[nodiscard]] bool        AtEnd() const noexcept { return _p >= _d.size(); }
			[[nodiscard]] std::size_t Pos() const noexcept { return _p; }
			[[nodiscard]] std::size_t Size() const noexcept { return _d.size(); }

			void Align() noexcept
			{
				if (_bit) {
					_bit = 0;
					++_p;
				}
			}

			void Seek(std::size_t a_pos)
			{
				_bit = 0;
				if (a_pos > _d.size()) {
					throw Malformed{ "seek past end" };
				}
				_p = a_pos;
			}

			void Skip(std::size_t a_bytes)
			{
				Align();
				if (a_bytes > _d.size() - _p) {
					throw Malformed{ "skip past end" };
				}
				_p += a_bytes;
			}

			std::uint32_t UB(unsigned a_n)
			{
				std::uint64_t v = 0;
				while (a_n > 0) {
					if (_p >= _d.size()) {
						throw Malformed{ "read past end" };
					}
					const unsigned      avail = 8 - _bit;
					const unsigned      take = std::min(avail, a_n);
					const std::uint32_t chunk = (static_cast<std::uint32_t>(_d[_p]) >> (avail - take)) & ((1u << take) - 1);
					v = (v << take) | chunk;
					a_n -= take;
					_bit += take;
					if (_bit == 8) {
						_bit = 0;
						++_p;
					}
				}
				return static_cast<std::uint32_t>(v);
			}

			std::int32_t SB(unsigned a_n)
			{
				if (a_n == 0) {
					return 0;
				}
				auto v = UB(a_n);
				if (a_n < 32 && (v & (1u << (a_n - 1)))) {
					v |= ~((1u << a_n) - 1);
				}
				return static_cast<std::int32_t>(v);
			}

			std::uint8_t U8()
			{
				Align();
				if (_p >= _d.size()) {
					throw Malformed{ "read past end" };
				}
				return _d[_p++];
			}

			std::uint16_t U16()
			{
				const std::uint16_t lo = U8();
				return static_cast<std::uint16_t>(lo | (U8() << 8));
			}

			std::int16_t S16() { return static_cast<std::int16_t>(U16()); }

			std::uint32_t U32()
			{
				const std::uint32_t lo = U16();
				return lo | (static_cast<std::uint32_t>(U16()) << 16);
			}

			void SkipRect()
			{
				Align();
				const auto n = UB(5);
				(void)SB(n);
				(void)SB(n);
				(void)SB(n);
				(void)SB(n);
				Align();
			}

		private:
			std::span<const std::uint8_t> _d;
			std::size_t                   _p{ 0 };
			unsigned                      _bit{ 0 };
		};

		std::string_view Trim(std::string_view a_s) noexcept
		{
			while (!a_s.empty() && (a_s.front() == ' ' || a_s.front() == '\t' || a_s.front() == '\r' || a_s.front() == '\n')) {
				a_s.remove_prefix(1);
			}
			while (!a_s.empty() && (a_s.back() == ' ' || a_s.back() == '\t' || a_s.back() == '\r' || a_s.back() == '\n' || a_s.back() == '\0')) {
				a_s.remove_suffix(1);
			}
			return a_s;
		}

		std::string_view Unquote(std::string_view a_s) noexcept
		{
			a_s = Trim(a_s);
			if (a_s.size() >= 2 && ((a_s.front() == '"' && a_s.back() == '"') || (a_s.front() == '\'' && a_s.back() == '\''))) {
				a_s.remove_prefix(1);
				a_s.remove_suffix(1);
			}
			return Trim(a_s);
		}

		std::string NormalizeFontLibPath(std::string_view a_raw)
		{
			std::string path(Unquote(a_raw));
			std::ranges::replace(path, '\\', '/');
			while (path.starts_with("./")) {
				path.erase(0, 2);
			}
			if (path.size() >= 5 && IEquals(std::string_view(path).substr(0, 5), "data/")) {
				path.erase(0, 5);
			}
			// fontlib entries without a folder prefix live under Interface/.
			if (path.find('/') == std::string::npos && !path.empty()) {
				path = "Interface/" + path;
			}
			return path;
		}

		void ParseStyleTokens(std::string_view a_style, bool& a_bold, bool& a_italic) noexcept
		{
			const auto lower = ToLower(Trim(a_style));
			a_bold = lower.find("bold") != std::string::npos || lower.find("demi") != std::string::npos || lower.find("black") != std::string::npos;
			a_italic = lower.find("italic") != std::string::npos || lower.find("oblique") != std::string::npos;
		}

		// Scale SWF font coordinates to 2048 UPM: DefineFont3 uses 20480 UPM (/ 10), DefineFont2 uses 1024 UPM (* 2).
		std::int16_t ScaleCoord(std::int32_t a_v, bool a_isFont3) noexcept
		{
			const double scaled = a_isFont3 ? (static_cast<double>(a_v) / 10.0) : (static_cast<double>(a_v) * 2.0);
			const auto   rounded = static_cast<std::int64_t>(std::llround(scaled));
			return static_cast<std::int16_t>(std::clamp<std::int64_t>(rounded, -32000, 32000));
		}

		struct Segment
		{
			std::int16_t x0{ 0 }, y0{ 0 };
			std::int16_t cx{ 0 }, cy{ 0 };
			std::int16_t x1{ 0 }, y1{ 0 };
			bool         curved{ false };
		};

		std::uint32_t PointKey(std::int16_t a_x, std::int16_t a_y) noexcept
		{
			return (static_cast<std::uint32_t>(static_cast<std::uint16_t>(a_x)) << 16) |
			       static_cast<std::uint32_t>(static_cast<std::uint16_t>(a_y));
		}

		std::int64_t SignedContourArea2(const SwfGlyphContour& a_contour) noexcept
		{
			if (a_contour.points.size() < 2) {
				return 0;
			}
			std::int64_t area = 0;
			const auto   n = a_contour.points.size();
			for (std::size_t i = 0; i < n; ++i) {
				const auto& p = a_contour.points[i];
				const auto& q = a_contour.points[(i + 1) % n];
				area += static_cast<std::int64_t>(p.x) * q.y - static_cast<std::int64_t>(q.x) * p.y;
			}
			return area;
		}

		std::vector<SwfGlyphContour> ParseGlyphContours(std::span<const std::uint8_t> a_shapeBytes, bool a_isFont3)
		{
			if (a_shapeBytes.empty()) {
				return {};
			}
			Bits b(a_shapeBytes);
			const unsigned fillBits = b.UB(4);
			const unsigned lineBits = b.UB(4);
			if (fillBits > 16 || lineBits > 16) {
				throw Malformed{ "bad glyph shape bit counts" };
			}

			std::vector<Segment> segments;
			std::int32_t         cx = 0;
			std::int32_t         cy = 0;
			std::uint32_t        fill0 = 0;
			std::uint32_t        fill1 = 0;

			auto pushEdge = [&](std::int32_t a_x0, std::int32_t a_y0, std::int32_t a_mx, std::int32_t a_my, std::int32_t a_x1, std::int32_t a_y1,
								bool a_curved) {
				const bool has0 = fill0 != 0;
				const bool has1 = fill1 != 0;
				if (has0 == has1) {
					return;  // neither filled, or interior seam between two identical fills
				}
				// Convert SWF Y-down to TrueType Y-up. Verified against real Skyrim DefineFont3 SWFs:
				// fill0 edges run clockwise in Y-down, which becomes clockwise (solid outer) in Y-up directly;
				// fill1 edges run opposite and are reversed.
				const auto sx0 = ScaleCoord(a_x0, a_isFont3);
				const auto sy0 = static_cast<std::int16_t>(-ScaleCoord(a_y0, a_isFont3));
				const auto smx = ScaleCoord(a_mx, a_isFont3);
				const auto smy = static_cast<std::int16_t>(-ScaleCoord(a_my, a_isFont3));
				const auto sx1 = ScaleCoord(a_x1, a_isFont3);
				const auto sy1 = static_cast<std::int16_t>(-ScaleCoord(a_y1, a_isFont3));

				if (sx0 == sx1 && sy0 == sy1 && (!a_curved || (sx0 == smx && sy0 == smy))) {
					return;
				}
				if (has0) {
					segments.push_back({ sx0, sy0, smx, smy, sx1, sy1, a_curved });
				} else {
					segments.push_back({ sx1, sy1, smx, smy, sx0, sy0, a_curved });
				}
			};

			std::size_t edgeCount = 0;
			while (!b.AtEnd() && edgeCount < kMaxEdgesPerGlyph) {
				const auto typeFlag = b.UB(1);
				if (typeFlag == 0) {
					const auto flags = b.UB(5);
					if (flags == 0) {
						break;  // EndShapeRecord
					}
					if (flags & 0x01) {  // StateMoveTo
						const auto moveBits = b.UB(5);
						cx = b.SB(moveBits);
						cy = b.SB(moveBits);
					}
					if (flags & 0x02) {  // StateFillStyle0
						fill0 = fillBits ? b.UB(fillBits) : 0;
					}
					if (flags & 0x04) {  // StateFillStyle1
						fill1 = fillBits ? b.UB(fillBits) : 0;
					}
					if (flags & 0x08) {  // StateLineStyle
						if (lineBits) {
							(void)b.UB(lineBits);
						}
					}
					if (flags & 0x10) {
						// DefineFont glyphs never carry StateNewStyles; stop safely if encountered.
						break;
					}
				} else {
					++edgeCount;
					const auto straight = b.UB(1);
					const auto numBits = b.UB(4) + 2;
					if (straight) {
						const auto   general = b.UB(1);
						std::int32_t dx = 0;
						std::int32_t dy = 0;
						if (general) {
							dx = b.SB(numBits);
							dy = b.SB(numBits);
						} else if (b.UB(1)) {
							dy = b.SB(numBits);
						} else {
							dx = b.SB(numBits);
						}
						pushEdge(cx, cy, cx, cy, cx + dx, cy + dy, false);
						cx += dx;
						cy += dy;
					} else {
						const auto cdx = b.SB(numBits);
						const auto cdy = b.SB(numBits);
						const auto adx = b.SB(numBits);
						const auto ady = b.SB(numBits);
						const auto mx = cx + cdx;
						const auto my = cy + cdy;
						const auto nx = mx + adx;
						const auto ny = my + ady;
						pushEdge(cx, cy, mx, my, nx, ny, true);
						cx = nx;
						cy = ny;
					}
				}
			}

			if (segments.empty()) {
				return {};
			}

			// Reassemble directed segments into closed contours.
			std::unordered_map<std::uint32_t, std::vector<std::size_t>> outgoing;
			outgoing.reserve(segments.size());
			for (std::size_t i = 0; i < segments.size(); ++i) {
				outgoing[PointKey(segments[i].x0, segments[i].y0)].push_back(i);
			}

			std::vector<bool>            used(segments.size(), false);
			std::vector<SwfGlyphContour> contours;
			for (std::size_t startIdx = 0; startIdx < segments.size(); ++startIdx) {
				if (used[startIdx]) {
					continue;
				}
				SwfGlyphContour contour;
				std::size_t     cur = startIdx;
				const auto      startKey = PointKey(segments[startIdx].x0, segments[startIdx].y0);
				for (std::size_t steps = 0; steps < segments.size(); ++steps) {
					used[cur] = true;
					const auto& seg = segments[cur];
					contour.points.push_back({ seg.x0, seg.y0, true });
					if (seg.curved) {
						contour.points.push_back({ seg.cx, seg.cy, false });
					}
					const auto nextKey = PointKey(seg.x1, seg.y1);
					if (nextKey == startKey) {
						break;
					}
					const auto it = outgoing.find(nextKey);
					if (it == outgoing.end()) {
						break;
					}
					std::optional<std::size_t> next;
					for (const auto cand : it->second) {
						if (!used[cand]) {
							next = cand;
							break;
						}
					}
					if (!next) {
						break;
					}
					cur = *next;
				}
				if (contour.points.size() >= 2) {
					contours.push_back(std::move(contour));
				}
			}

			// Safety check: in TrueType Y-up, filled glyphs must have negative total signed area (CW outer > CCW holes).
			std::int64_t totalArea = 0;
			for (const auto& c : contours) {
				totalArea += SignedContourArea2(c);
			}
			if (totalArea > 0) {
				for (auto& c : contours) {
					std::ranges::reverse(c.points);
				}
			}
			return contours;
		}

		std::optional<SwfFontData> ParseDefineFont(std::span<const std::uint8_t> a_payload, bool a_isFont3)
		{
			try {
				Bits b(a_payload);
				(void)b.U16();  // FontID
				const auto flags = b.U8();
				const bool hasLayout = (flags & 0x80) != 0;
				const bool wideOffsets = (flags & 0x08) != 0;
				const bool wideCodes = (flags & 0x04) != 0 || a_isFont3;
				const bool italic = (flags & 0x02) != 0;
				const bool bold = (flags & 0x01) != 0;
				(void)b.U8();  // LanguageCode
				const auto nameLen = b.U8();
				if (nameLen > a_payload.size() - b.Pos()) {
					return std::nullopt;
				}
				std::string rawName;
				rawName.reserve(nameLen);
				for (unsigned i = 0; i < nameLen; ++i) {
					rawName.push_back(static_cast<char>(b.U8()));
				}

				SwfFontData font;
				font.name = std::string(Trim(rawName));
				font.bold = bold;
				font.italic = italic;
				font.hasLayout = hasLayout;

				if (b.AtEnd()) {
					return std::nullopt;
				}
				const auto numGlyphs = b.U16();
				if (numGlyphs == 0 || numGlyphs > kMaxGlyphs) {
					return std::nullopt;
				}

				const std::size_t offsetTableBase = b.Pos();
				std::vector<std::uint32_t> offsets(numGlyphs);
				for (std::uint16_t i = 0; i < numGlyphs; ++i) {
					offsets[i] = wideOffsets ? b.U32() : b.U16();
				}
				const std::uint32_t codeTableOffset = wideOffsets ? b.U32() : b.U16();

				// Validate and read glyph shapes.
				font.glyphs.resize(numGlyphs);
				for (std::uint16_t i = 0; i < numGlyphs; ++i) {
					const std::size_t start = offsetTableBase + offsets[i];
					const std::size_t end = (i + 1 < numGlyphs) ? (offsetTableBase + offsets[i + 1]) : (offsetTableBase + codeTableOffset);
					if (start <= end && end <= a_payload.size()) {
						try {
							font.glyphs[i].contours = ParseGlyphContours(a_payload.subspan(start, end - start), a_isFont3);
						} catch (const Malformed&) {
							font.glyphs[i].contours.clear();
						}
					}
				}

				// Read CodeTable.
				b.Seek(offsetTableBase + codeTableOffset);
				for (std::uint16_t i = 0; i < numGlyphs; ++i) {
					font.glyphs[i].codepoint = wideCodes ? b.U16() : b.U8();
				}

				// Read layout metrics if present.
				if (hasLayout && !b.AtEnd()) {
					const auto rawAscent = b.S16();
					const auto rawDescent = b.S16();
					const auto rawLeading = b.S16();
					font.ascent = ScaleCoord(rawAscent, a_isFont3);
					// SWF FontDescent is positive below baseline; TrueType descent is negative.
					const auto scaledDesc = ScaleCoord(rawDescent, a_isFont3);
					font.descent = scaledDesc > 0 ? static_cast<std::int16_t>(-scaledDesc) : scaledDesc;
					font.leading = ScaleCoord(rawLeading, a_isFont3);

					for (std::uint16_t i = 0; i < numGlyphs; ++i) {
						font.glyphs[i].advance = ScaleCoord(b.S16(), a_isFont3);
					}
					for (std::uint16_t i = 0; i < numGlyphs; ++i) {
						b.SkipRect();  // FontBoundsTable
					}
					if (!b.AtEnd() && a_payload.size() - b.Pos() >= 2) {
						const auto kernCount = b.U16();
						font.kerning.reserve(std::min<std::size_t>(kernCount, kMaxKerningPairs));
						for (std::uint16_t i = 0; i < kernCount && !b.AtEnd(); ++i) {
							const std::uint16_t c1 = wideCodes ? b.U16() : b.U8();
							const std::uint16_t c2 = wideCodes ? b.U16() : b.U8();
							const auto          adj = ScaleCoord(b.S16(), a_isFont3);
							if (adj != 0 && font.kerning.size() < kMaxKerningPairs) {
								font.kerning.push_back({ c1, c2, adj });
							}
						}
					}
				}
				return font;
			} catch (const Malformed&) {
				return std::nullopt;
			}
		}

		// ---- TrueType big-endian writer -------------------------------------------------------------------------

		class Writer
		{
		public:
			void U8(std::uint8_t v) { _buf.push_back(v); }
			void U16(std::uint16_t v)
			{
				_buf.push_back(static_cast<std::uint8_t>((v >> 8) & 0xFF));
				_buf.push_back(static_cast<std::uint8_t>(v & 0xFF));
			}
			void S16(std::int16_t v) { U16(static_cast<std::uint16_t>(v)); }
			void U32(std::uint32_t v)
			{
				_buf.push_back(static_cast<std::uint8_t>((v >> 24) & 0xFF));
				_buf.push_back(static_cast<std::uint8_t>((v >> 16) & 0xFF));
				_buf.push_back(static_cast<std::uint8_t>((v >> 8) & 0xFF));
				_buf.push_back(static_cast<std::uint8_t>(v & 0xFF));
			}
			void Tag(const char a_tag[4])
			{
				for (int i = 0; i < 4; ++i) {
					_buf.push_back(static_cast<std::uint8_t>(a_tag[i]));
				}
			}
			void Bytes(std::span<const std::uint8_t> a_b) { _buf.insert(_buf.end(), a_b.begin(), a_b.end()); }
			void Zeros(std::size_t a_n) { _buf.insert(_buf.end(), a_n, 0); }
			void Pad4()
			{
				while (_buf.size() & 3u) {
					_buf.push_back(0);
				}
			}
			void PatchU32(std::size_t a_offset, std::uint32_t v)
			{
				_buf[a_offset + 0] = static_cast<std::uint8_t>((v >> 24) & 0xFF);
				_buf[a_offset + 1] = static_cast<std::uint8_t>((v >> 16) & 0xFF);
				_buf[a_offset + 2] = static_cast<std::uint8_t>((v >> 8) & 0xFF);
				_buf[a_offset + 3] = static_cast<std::uint8_t>(v & 0xFF);
			}

			[[nodiscard]] std::size_t               Size() const noexcept { return _buf.size(); }
			[[nodiscard]] std::vector<std::uint8_t> Take() { return std::move(_buf); }

		private:
			std::vector<std::uint8_t> _buf;
		};

		std::uint32_t TableChecksum(std::span<const std::uint8_t> a_data) noexcept
		{
			std::uint32_t sum = 0;
			const auto    n = a_data.size();
			for (std::size_t i = 0; i < n; i += 4) {
				std::uint32_t word = 0;
				for (std::size_t j = 0; j < 4; ++j) {
					word <<= 8;
					if (i + j < n) {
						word |= a_data[i + j];
					}
				}
				sum += word;
			}
			return sum;
		}

		struct TtfGlyphInfo
		{
			std::uint16_t codepoint{ 0 };
			std::uint16_t advance{ 1024 };
			std::int16_t  xMin{ 0 }, yMin{ 0 }, xMax{ 0 }, yMax{ 0 };
			bool          hasOutline{ false };
			std::vector<std::uint8_t> glyfBytes;
		};

		TtfGlyphInfo EncodeGlyph(const SwfGlyph& a_glyph, bool a_hasLayout)
		{
			TtfGlyphInfo info;
			info.codepoint = a_glyph.codepoint;

			std::vector<const SwfGlyphContour*> valid;
			for (const auto& c : a_glyph.contours) {
				if (c.points.size() >= 2) {
					valid.push_back(&c);
				}
			}

			if (valid.empty()) {
				const std::int32_t adv = a_hasLayout && a_glyph.advance > 0 ? a_glyph.advance : (a_glyph.codepoint == ' ' ? 560 : 1024);
				info.advance = static_cast<std::uint16_t>(std::clamp<std::int32_t>(adv, 0, 16384));
				return info;
			}

			info.hasOutline = true;
			info.xMin = std::numeric_limits<std::int16_t>::max();
			info.yMin = std::numeric_limits<std::int16_t>::max();
			info.xMax = std::numeric_limits<std::int16_t>::min();
			info.yMax = std::numeric_limits<std::int16_t>::min();

			std::vector<SwfGlyphPoint> flat;
			std::vector<std::uint16_t> endPts;
			endPts.reserve(valid.size());
			for (const auto* c : valid) {
				for (const auto& pt : c->points) {
					info.xMin = std::min(info.xMin, pt.x);
					info.yMin = std::min(info.yMin, pt.y);
					info.xMax = std::max(info.xMax, pt.x);
					info.yMax = std::max(info.yMax, pt.y);
					flat.push_back(pt);
				}
				endPts.push_back(static_cast<std::uint16_t>(flat.size() - 1));
			}

			if (a_hasLayout && a_glyph.advance > 0) {
				info.advance = static_cast<std::uint16_t>(std::clamp<std::int32_t>(a_glyph.advance, 0, 16384));
			} else {
				const std::int32_t fallbackAdv = std::max<std::int32_t>(info.xMax + 120, 400);
				info.advance = static_cast<std::uint16_t>(std::clamp<std::int32_t>(fallbackAdv, 0, 16384));
			}

			Writer w;
			w.S16(static_cast<std::int16_t>(endPts.size()));
			w.S16(info.xMin);
			w.S16(info.yMin);
			w.S16(info.xMax);
			w.S16(info.yMax);
			for (const auto e : endPts) {
				w.U16(e);
			}
			w.U16(0);  // instructionLength = 0

			std::vector<std::uint8_t> flags;
			std::vector<std::uint8_t> xBytes;
			std::vector<std::uint8_t> yBytes;
			flags.reserve(flat.size());
			xBytes.reserve(flat.size() * 2);
			yBytes.reserve(flat.size() * 2);

			std::int32_t prevX = 0;
			std::int32_t prevY = 0;
			for (const auto& pt : flat) {
				std::uint8_t f = pt.onCurve ? 0x01u : 0x00u;
				const std::int32_t dx = static_cast<std::int32_t>(pt.x) - prevX;
				const std::int32_t dy = static_cast<std::int32_t>(pt.y) - prevY;
				prevX = pt.x;
				prevY = pt.y;

				if (dx == 0) {
					f |= 0x10u;  // X_IS_SAME
				} else if (dx >= -255 && dx <= 255) {
					f |= 0x02u;  // X_SHORT_VECTOR
					if (dx > 0) {
						f |= 0x10u;
					}
					xBytes.push_back(static_cast<std::uint8_t>(std::abs(dx)));
				} else {
					const auto s = static_cast<std::int16_t>(dx);
					xBytes.push_back(static_cast<std::uint8_t>((s >> 8) & 0xFF));
					xBytes.push_back(static_cast<std::uint8_t>(s & 0xFF));
				}

				if (dy == 0) {
					f |= 0x20u;  // Y_IS_SAME
				} else if (dy >= -255 && dy <= 255) {
					f |= 0x04u;  // Y_SHORT_VECTOR
					if (dy > 0) {
						f |= 0x20u;
					}
					yBytes.push_back(static_cast<std::uint8_t>(std::abs(dy)));
				} else {
					const auto s = static_cast<std::int16_t>(dy);
					yBytes.push_back(static_cast<std::uint8_t>((s >> 8) & 0xFF));
					yBytes.push_back(static_cast<std::uint8_t>(s & 0xFF));
				}

				flags.push_back(f);
			}

			w.Bytes(flags);
			w.Bytes(xBytes);
			w.Bytes(yBytes);
			w.Pad4();
			info.glyfBytes = w.Take();
			return info;
		}

		std::vector<std::uint8_t> BuildCmapTable(const std::vector<TtfGlyphInfo>& a_glyphs)
		{
			// Build sorted (codepoint -> glyphId) map (glyph 0 is .notdef; mapped glyphs start at 1).
			struct Seg
			{
				std::uint16_t start{ 0 };
				std::uint16_t end{ 0 };
				std::int16_t  delta{ 0 };
			};
			std::vector<Seg> segs;
			for (std::size_t i = 1; i < a_glyphs.size(); ++i) {
				const auto cp = a_glyphs[i].codepoint;
				const auto gid = static_cast<std::uint16_t>(i);
				const auto delta = static_cast<std::int16_t>(static_cast<std::int32_t>(gid) - static_cast<std::int32_t>(cp));
				if (!segs.empty() && segs.back().end + 1 == cp && segs.back().delta == delta) {
					segs.back().end = cp;
				} else {
					segs.push_back({ cp, cp, delta });
				}
			}
			segs.push_back({ 0xFFFF, 0xFFFF, 1 });  // required terminating segment

			const auto segCount = static_cast<std::uint16_t>(segs.size());
			const auto segCountX2 = static_cast<std::uint16_t>(segCount * 2);
			std::uint16_t searchRange = 2;
			std::uint16_t entrySelector = 0;
			while (searchRange * 2 <= segCountX2) {
				searchRange *= 2;
				++entrySelector;
			}
			const auto rangeShift = static_cast<std::uint16_t>(segCountX2 - searchRange);

			Writer sub;
			sub.U16(4);  // format 4
			sub.U16(static_cast<std::uint16_t>(16 + segCount * 8));
			sub.U16(0);  // language
			sub.U16(segCountX2);
			sub.U16(searchRange);
			sub.U16(entrySelector);
			sub.U16(rangeShift);
			for (const auto& s : segs) {
				sub.U16(s.end);
			}
			sub.U16(0);  // reservedPad
			for (const auto& s : segs) {
				sub.U16(s.start);
			}
			for (const auto& s : segs) {
				sub.S16(s.delta);
			}
			for (std::size_t i = 0; i < segs.size(); ++i) {
				sub.U16(0);  // idRangeOffset = 0 (direct delta mapping)
			}
			const auto subBytes = sub.Take();

			// Header + 2 encoding records (Unicode BMP platform 0 enc 3, Windows Unicode BMP platform 3 enc 1)
			// sharing the same format 4 subtable at offset 4 + 2*8 = 20.
			Writer w;
			w.U16(0);  // version
			w.U16(2);  // numTables
			w.U16(0);
			w.U16(3);
			w.U32(20);
			w.U16(3);
			w.U16(1);
			w.U32(20);
			w.Bytes(subBytes);
			return w.Take();
		}

		std::vector<std::uint8_t> BuildNameTable(std::string_view a_family, std::string_view a_subfamily)
		{
			const std::string full = a_subfamily == "Regular" ? std::string(a_family) : std::string(a_family) + " " + std::string(a_subfamily);
			std::string       ps;
			for (char ch : full) {
				if ((ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9') || ch == '-') {
					ps.push_back(ch);
				}
			}
			if (ps.empty()) {
				ps = "DovaSkin";
			}

			struct Entry
			{
				std::uint16_t nameId;
				std::string   value;
			};
			const std::array<Entry, 5> entries{ {
				{ 1, std::string(a_family) },
				{ 2, std::string(a_subfamily) },
				{ 3, "DovaStash-" + ps },
				{ 4, full },
				{ 6, ps },
			} };

			struct Record
			{
				std::uint16_t             platform;
				std::uint16_t             encoding;
				std::uint16_t             language;
				std::uint16_t             nameId;
				std::vector<std::uint8_t> data;
			};
			std::vector<Record> records;
			records.reserve(entries.size() * 2);

			// Platform 1 (Macintosh Roman)
			for (const auto& e : entries) {
				std::vector<std::uint8_t> bytes(e.value.begin(), e.value.end());
				records.push_back({ 1, 0, 0, e.nameId, std::move(bytes) });
			}
			// Platform 3 (Windows Unicode BMP UTF-16BE)
			for (const auto& e : entries) {
				std::vector<std::uint8_t> bytes;
				bytes.reserve(e.value.size() * 2);
				for (const unsigned char ch : e.value) {
					bytes.push_back(0);
					bytes.push_back(ch);
				}
				records.push_back({ 3, 1, 0x0409, e.nameId, std::move(bytes) });
			}

			Writer w;
			const auto stringOffset = static_cast<std::uint16_t>(6 + records.size() * 12);
			w.U16(0);
			w.U16(static_cast<std::uint16_t>(records.size()));
			w.U16(stringOffset);

			std::uint16_t off = 0;
			for (const auto& r : records) {
				w.U16(r.platform);
				w.U16(r.encoding);
				w.U16(r.language);
				w.U16(r.nameId);
				w.U16(static_cast<std::uint16_t>(r.data.size()));
				w.U16(off);
				off = static_cast<std::uint16_t>(off + r.data.size());
			}
			for (const auto& r : records) {
				w.Bytes(r.data);
			}
			return w.Take();
		}

		std::vector<std::uint8_t> BuildKernTable(const std::vector<SwfKerningPair>& a_pairs,
			const std::unordered_map<std::uint16_t, std::uint16_t>& a_codeToGid)
		{
			struct Pair
			{
				std::uint32_t key{ 0 };
				std::int16_t  value{ 0 };
			};
			std::vector<Pair> resolved;
			resolved.reserve(a_pairs.size());
			for (const auto& p : a_pairs) {
				const auto l = a_codeToGid.find(p.leftCode);
				const auto r = a_codeToGid.find(p.rightCode);
				if (l != a_codeToGid.end() && r != a_codeToGid.end() && p.adjustment != 0) {
					resolved.push_back({ (static_cast<std::uint32_t>(l->second) << 16) | r->second, p.adjustment });
				}
			}
			if (resolved.empty()) {
				return {};
			}
			std::ranges::sort(resolved, [](const Pair& a, const Pair& b) { return a.key < b.key; });
			// Deduplicate same glyph pair.
			resolved.erase(std::unique(resolved.begin(), resolved.end(), [](const Pair& a, const Pair& b) { return a.key == b.key; }), resolved.end());
			if (resolved.size() > 10910) {
				resolved.resize(10910);  // keep format 0 subtable length under 65535 bytes
			}

			const auto nPairs = static_cast<std::uint16_t>(resolved.size());
			std::uint16_t searchRange = 6;
			std::uint16_t entrySelector = 0;
			while (static_cast<std::uint32_t>(searchRange) * 2 <= static_cast<std::uint32_t>(nPairs) * 6) {
				searchRange *= 2;
				++entrySelector;
			}
			const auto rangeShift = static_cast<std::uint16_t>(nPairs * 6 - searchRange);

			Writer w;
			w.U16(0);  // version
			w.U16(1);  // nTables
			// Format 0 subtable
			w.U16(0);                                                  // subtable version
			w.U16(static_cast<std::uint16_t>(14 + nPairs * 6));        // length
			w.U16(0x0001);                                             // coverage: horizontal, format 0
			w.U16(nPairs);
			w.U16(searchRange);
			w.U16(entrySelector);
			w.U16(rangeShift);
			for (const auto& p : resolved) {
				w.U32(p.key);
				w.S16(p.value);
			}
			return w.Take();
		}
	}

	std::optional<SwfFileHeader> ReadSwfFileHeader(std::span<const std::uint8_t> a_file)
	{
		if (a_file.size() < kSwfFileHeaderSize) {
			return std::nullopt;
		}
		SwfFileHeader h;
		const char    c0 = static_cast<char>(a_file[0]);
		const char    c1 = static_cast<char>(a_file[1]);
		const char    c2 = static_cast<char>(a_file[2]);
		if ((c0 == 'F' && c1 == 'W' && c2 == 'S') || (c0 == 'G' && c1 == 'F' && c2 == 'X')) {
			h.compression = SwfFileHeader::Compression::None;
		} else if ((c0 == 'C' && c1 == 'W' && c2 == 'S') || (c0 == 'C' && c1 == 'F' && c2 == 'X')) {
			h.compression = SwfFileHeader::Compression::Zlib;
		} else if (c0 == 'Z' && c1 == 'W' && c2 == 'S') {
			h.compression = SwfFileHeader::Compression::Lzma;
		} else {
			return std::nullopt;
		}
		h.version = a_file[3];
		h.fileLength = static_cast<std::uint32_t>(a_file[4]) | (static_cast<std::uint32_t>(a_file[5]) << 8) |
		               (static_cast<std::uint32_t>(a_file[6]) << 16) | (static_cast<std::uint32_t>(a_file[7]) << 24);
		return h;
	}

	const FontMapping* FontConfig::FindMapping(std::string_view a_logicalName) const noexcept
	{
		// Later map directives override earlier ones in Scaleform fontconfig.txt.
		for (auto it = mappings.rbegin(); it != mappings.rend(); ++it) {
			if (IEquals(it->logicalName, a_logicalName)) {
				return &(*it);
			}
		}
		return nullptr;
	}

	FontConfig ParseFontConfig(std::string_view a_text)
	{
		FontConfig  out;
		std::size_t pos = 0;
		while (pos < a_text.size()) {
			auto end = a_text.find('\n', pos);
			if (end == std::string_view::npos) {
				end = a_text.size();
			}
			auto line = Trim(a_text.substr(pos, end - pos));
			pos = end + 1;
			if (line.empty() || line.starts_with("//") || line.starts_with(';')) {
				continue;
			}
			// Strip inline // comments outside quotes.
			bool inQuote = false;
			for (std::size_t i = 0; i + 1 < line.size(); ++i) {
				if (line[i] == '"') {
					inQuote = !inQuote;
				} else if (!inQuote && line[i] == '/' && line[i + 1] == '/') {
					line = Trim(line.substr(0, i));
					break;
				}
			}

			// First token: directive ("fontlib" or "map")
			std::size_t sp = 0;
			while (sp < line.size() && line[sp] != ' ' && line[sp] != '\t') {
				++sp;
			}
			const auto directive = line.substr(0, sp);
			const auto rest = Trim(line.substr(sp));

			if (IEquals(directive, "fontlib")) {
				auto path = NormalizeFontLibPath(rest);
				if (!path.empty()) {
					out.fontLibs.push_back(std::move(path));
				}
			} else if (IEquals(directive, "map")) {
				const auto eq = rest.find('=');
				if (eq == std::string_view::npos) {
					continue;
				}
				const auto logical = Unquote(rest.substr(0, eq));
				auto       rhs = Trim(rest.substr(eq + 1));
				if (logical.empty() || rhs.empty()) {
					continue;
				}
				std::string_view fontName;
				std::string_view style;
				if (rhs.front() == '"' || rhs.front() == '\'') {
					const char quote = rhs.front();
					const auto close = rhs.find(quote, 1);
					if (close == std::string_view::npos) {
						continue;
					}
					fontName = Trim(rhs.substr(1, close - 1));
					style = Trim(rhs.substr(close + 1));
				} else {
					std::size_t s = 0;
					while (s < rhs.size() && rhs[s] != ' ' && rhs[s] != '\t') {
						++s;
					}
					fontName = Trim(rhs.substr(0, s));
					style = Trim(rhs.substr(s));
				}
				if (fontName.empty()) {
					continue;
				}
				FontMapping m;
				m.logicalName = std::string(logical);
				m.fontName = std::string(fontName);
				ParseStyleTokens(style, m.bold, m.italic);
				out.mappings.push_back(std::move(m));
			}
		}
		return out;
	}

	ResolvedFontPair ResolvePrimaryFonts(const FontConfig& a_config)
	{
		ResolvedFontPair out;
		if (const auto* m = a_config.FindMapping("$EverywhereFont")) {
			out.regular = *m;
		} else if (const auto* d = a_config.FindMapping("$DialogueFont")) {
			out.regular = *d;
		} else if (const auto* s = a_config.FindMapping("$StartMenuFont")) {
			out.regular = *s;
		}

		if (const auto* m = a_config.FindMapping("$EverywhereMediumFont")) {
			out.medium = *m;
		} else if (const auto* b = a_config.FindMapping("$EverywhereBoldFont")) {
			out.medium = *b;
		} else if (const auto* s = a_config.FindMapping("$StartMenuFont")) {
			out.medium = *s;
		} else if (out.regular) {
			out.medium = *out.regular;
		}

		if (out.regular && out.medium) {
			out.mediumDistinct = !IEquals(out.regular->fontName, out.medium->fontName) || out.regular->bold != out.medium->bold ||
			                     out.regular->italic != out.medium->italic;
		}
		return out;
	}

	bool SwfFontData::CoversBasicLatin() const noexcept
	{
		int upper = 0;
		int lower = 0;
		int digits = 0;
		for (const auto& g : glyphs) {
			if (g.codepoint >= 'A' && g.codepoint <= 'Z' && !g.contours.empty()) {
				++upper;
			} else if (g.codepoint >= 'a' && g.codepoint <= 'z' && !g.contours.empty()) {
				++lower;
			} else if (g.codepoint >= '0' && g.codepoint <= '9' && !g.contours.empty()) {
				++digits;
			}
		}
		// Require most uppercase letters and digits; allow all-caps stylized fonts if upper >= 24 && digits >= 8.
		return upper >= 24 && digits >= 8 && (lower >= 20 || lower == 0);
	}

	std::vector<SwfFontData> ParseSwfFonts(std::span<const std::uint8_t> a_body)
	{
		std::vector<SwfFontData> fonts;
		try {
			Bits b(a_body);
			b.SkipRect();  // stage bounds
			b.Skip(4);     // frameRate (2) + frameCount (2)

			while (!b.AtEnd() && a_body.size() - b.Pos() >= 2) {
				const auto    tagCodeAndLen = b.U16();
				const auto    tag = static_cast<std::uint16_t>(tagCodeAndLen >> 6);
				std::uint32_t len = tagCodeAndLen & 0x3Fu;
				if (len == 0x3Fu) {
					len = b.U32();
				}
				const std::size_t payloadPos = b.Pos();
				if (len > a_body.size() - payloadPos) {
					break;
				}
				const auto payload = a_body.subspan(payloadPos, len);
				b.Seek(payloadPos + len);

				if (tag == 0) {
					break;
				}
				if (tag == 48 || tag == 75) {
					if (auto font = ParseDefineFont(payload, tag == 75)) {
						fonts.push_back(std::move(*font));
					}
				}
			}
		} catch (const Malformed&) {
		}
		return fonts;
	}

	const SwfFontData* MatchSwfFont(const std::vector<SwfFontData>& a_fonts, const FontMapping& a_mapping) noexcept
	{
		// Exact name + exact bold/italic match first (preferring later entries).
		for (auto it = a_fonts.rbegin(); it != a_fonts.rend(); ++it) {
			if (IEquals(it->name, a_mapping.fontName) && it->bold == a_mapping.bold && it->italic == a_mapping.italic) {
				return &(*it);
			}
		}
		// Exact name ignoring style flags (e.g. a font named "Sovngarde" mapped as Normal or Bold).
		for (auto it = a_fonts.rbegin(); it != a_fonts.rend(); ++it) {
			if (IEquals(it->name, a_mapping.fontName)) {
				return &(*it);
			}
		}
		return nullptr;
	}

	std::optional<CompiledFont> BuildTrueTypeFont(const SwfFontData& a_font, std::string_view a_familyName, std::uint16_t a_weightClass,
		bool a_requireLatin)
	{
		if (a_requireLatin && !a_font.CoversBasicLatin()) {
			return std::nullopt;
		}

		// Collect unique BMP glyphs >= U+0020 (sorted by codepoint so cmap format 4 is strictly ascending).
		std::map<std::uint16_t, const SwfGlyph*> byCode;
		for (const auto& g : a_font.glyphs) {
			if (g.codepoint >= 0x0020 && g.codepoint < 0xFFFF) {
				byCode.emplace(g.codepoint, &g);
			}
		}
		if (byCode.empty()) {
			return std::nullopt;
		}

		// Glyph 0 is the required .notdef glyph (empty advance).
		std::vector<TtfGlyphInfo> glyphs;
		glyphs.reserve(byCode.size() + 1);
		glyphs.push_back(TtfGlyphInfo{ 0, 1024, 0, 0, 0, 0, false, {} });

		std::unordered_map<std::uint16_t, std::uint16_t> codeToGid;
		codeToGid.reserve(byCode.size());
		for (const auto& [cp, g] : byCode) {
			codeToGid.emplace(cp, static_cast<std::uint16_t>(glyphs.size()));
			glyphs.push_back(EncodeGlyph(*g, a_font.hasLayout));
		}

		// Compute global bounds, cap height, x-height, and max advance.
		std::int16_t  xMin = 0, yMin = 0, xMax = 0, yMax = 0;
		bool          anyBox = false;
		std::uint16_t maxAdvance = 0;
		std::int32_t  capSum = 0, capCount = 0;
		std::int32_t  xHeightSum = 0, xHeightCount = 0;
		std::int64_t  advSum = 0;
		std::size_t   advCount = 0;

		for (const auto& g : glyphs) {
			maxAdvance = std::max(maxAdvance, g.advance);
			if (g.advance > 0) {
				advSum += g.advance;
				++advCount;
			}
			if (g.hasOutline) {
				if (!anyBox) {
					xMin = g.xMin;
					yMin = g.yMin;
					xMax = g.xMax;
					yMax = g.yMax;
					anyBox = true;
				} else {
					xMin = std::min(xMin, g.xMin);
					yMin = std::min(yMin, g.yMin);
					xMax = std::max(xMax, g.xMax);
					yMax = std::max(yMax, g.yMax);
				}
				if (g.codepoint == 'H' || g.codepoint == 'E' || g.codepoint == 'M' || g.codepoint == 'T') {
					capSum += g.yMax;
					++capCount;
				} else if (g.codepoint == 'x' || g.codepoint == 'o' || g.codepoint == 'n') {
					xHeightSum += g.yMax;
					++xHeightCount;
				}
			}
		}

		const std::int16_t capHeight = capCount > 0 ? static_cast<std::int16_t>(capSum / capCount) : static_cast<std::int16_t>(1434);
		const std::int16_t xHeight = xHeightCount > 0 ? static_cast<std::int16_t>(xHeightSum / xHeightCount) : static_cast<std::int16_t>(1024);

		// Compute gentle scale factor so the skin's font matches Jost's visual cap height (~0.70 em) in 36 px controls.
		double recScale = 1.0;
		if (capHeight > 300) {
			const double capRatio = static_cast<double>(capHeight) / static_cast<double>(SwfFontData::kUnitsPerEm);
			recScale = std::clamp(0.70 / capRatio, 0.85, 1.18);
		}

		// Vertical metrics (ensure safe positive ascent and negative descent).
		std::int16_t ascent = a_font.hasLayout && a_font.ascent > 0 ? a_font.ascent : std::max<std::int16_t>(yMax, 1638);
		std::int16_t descent = a_font.hasLayout && a_font.descent < 0 ? a_font.descent : std::min<std::int16_t>(yMin, -410);
		if (ascent < capHeight) {
			ascent = static_cast<std::int16_t>(std::min<std::int32_t>(32000, capHeight + 200));
		}
		const std::int16_t  lineGap = std::max<std::int16_t>(0, a_font.leading);
		const std::uint16_t winAscent = static_cast<std::uint16_t>(std::clamp<std::int32_t>(std::max<std::int32_t>(ascent, yMax), 1, 32000));
		const std::uint16_t winDescent = static_cast<std::uint16_t>(std::clamp<std::int32_t>(std::max<std::int32_t>(-descent, -yMin), 0, 32000));

		// Build glyf + loca (32-bit offsets) + hmtx + maxp stats.
		Writer        glyfW;
		Writer        locaW;
		Writer        hmtxW;
		std::uint16_t maxPoints = 0;
		std::uint16_t maxContours = 0;
		std::int16_t  minLsb = std::numeric_limits<std::int16_t>::max();
		std::int16_t  minRsb = std::numeric_limits<std::int16_t>::max();
		std::int16_t  xMaxExtent = 0;

		for (const auto& g : glyphs) {
			locaW.U32(static_cast<std::uint32_t>(glyfW.Size()));
			if (g.hasOutline) {
				glyfW.Bytes(g.glyfBytes);
				const auto contours = static_cast<std::uint16_t>((static_cast<std::uint16_t>(g.glyfBytes[0]) << 8) | g.glyfBytes[1]);
				maxContours = std::max(maxContours, contours);
				const std::size_t lastEndOff = 10 + (contours - 1) * 2;
				const auto        pts = static_cast<std::uint16_t>(((static_cast<std::uint16_t>(g.glyfBytes[lastEndOff]) << 8) | g.glyfBytes[lastEndOff + 1]) + 1);
				maxPoints = std::max(maxPoints, pts);
				minLsb = std::min(minLsb, g.xMin);
				const auto rsb = static_cast<std::int16_t>(std::clamp<std::int32_t>(static_cast<std::int32_t>(g.advance) - g.xMax, -32000, 32000));
				minRsb = std::min(minRsb, rsb);
				xMaxExtent = std::max(xMaxExtent, g.xMax);
			}
			hmtxW.U16(g.advance);
			hmtxW.S16(g.hasOutline ? g.xMin : 0);
		}
		locaW.U32(static_cast<std::uint32_t>(glyfW.Size()));
		if (minLsb == std::numeric_limits<std::int16_t>::max()) {
			minLsb = 0;
			minRsb = 0;
		}

		// head (54 bytes; checkSumAdjustment at offset 8 patched after assembling full file)
		Writer headW;
		headW.U32(0x00010000);  // version 1.0
		headW.U32(0x00010000);  // fontRevision
		headW.U32(0);           // checkSumAdjustment (placeholder)
		headW.U32(0x5F0F3CF5);  // magicNumber
		headW.U16(0x000B);      // flags
		headW.U16(SwfFontData::kUnitsPerEm);
		headW.U32(0);
		headW.U32(0);  // created
		headW.U32(0);
		headW.U32(0);  // modified
		headW.S16(xMin);
		headW.S16(yMin);
		headW.S16(xMax);
		headW.S16(yMax);
		std::uint16_t macStyle = 0;
		if (a_font.bold || a_weightClass >= 600) {
			macStyle |= 1u;
		}
		if (a_font.italic) {
			macStyle |= 2u;
		}
		headW.U16(macStyle);
		headW.U16(8);  // lowestRecPPEM
		headW.S16(2);  // fontDirectionHint
		headW.S16(1);  // indexToLocFormat = 1 (32-bit)
		headW.S16(0);  // glyphDataFormat

		// hhea (36 bytes)
		Writer hheaW;
		hheaW.U32(0x00010000);
		hheaW.S16(ascent);
		hheaW.S16(descent);
		hheaW.S16(lineGap);
		hheaW.U16(maxAdvance);
		hheaW.S16(minLsb);
		hheaW.S16(minRsb);
		hheaW.S16(xMaxExtent);
		hheaW.S16(1);  // caretSlopeRise
		hheaW.S16(0);  // caretSlopeRun
		hheaW.S16(0);  // caretOffset
		hheaW.Zeros(8);
		hheaW.S16(0);  // metricDataFormat
		hheaW.U16(static_cast<std::uint16_t>(glyphs.size()));

		// maxp (32 bytes, version 1.0)
		Writer maxpW;
		maxpW.U32(0x00010000);
		maxpW.U16(static_cast<std::uint16_t>(glyphs.size()));
		maxpW.U16(maxPoints);
		maxpW.U16(maxContours);
		maxpW.U16(0);  // maxCompositePoints
		maxpW.U16(0);  // maxCompositeContours
		maxpW.U16(2);  // maxZones
		maxpW.U16(0);  // maxTwilightPoints
		maxpW.U16(0);  // maxStorage
		maxpW.U16(0);  // maxFunctionDefs
		maxpW.U16(0);  // maxInstructionDefs
		maxpW.U16(0);  // maxStackElements
		maxpW.U16(0);  // maxSizeOfInstructions
		maxpW.U16(0);  // maxComponentElements
		maxpW.U16(0);  // maxComponentDepth

		// OS/2 (version 4, 96 bytes)
		const auto firstChar = byCode.begin()->first;
		const auto lastChar = byCode.rbegin()->first;
		std::uint16_t fsSelection = 0x0080;  // USE_TYPO_METRICS
		if (a_font.italic) {
			fsSelection |= 0x0001;
		}
		if (a_font.bold || a_weightClass >= 600) {
			fsSelection |= 0x0020;
		}
		if ((fsSelection & 0x0021) == 0) {
			fsSelection |= 0x0040;  // REGULAR
		}
		Writer os2W;
		os2W.U16(4);  // version 4
		os2W.S16(advCount > 0 ? static_cast<std::int16_t>(advSum / static_cast<std::int64_t>(advCount)) : 1024);
		os2W.U16(a_weightClass);
		os2W.U16(5);  // usWidthClass = Medium
		os2W.U16(0);  // fsType
		os2W.S16(1331);
		os2W.S16(1433);
		os2W.S16(0);
		os2W.S16(286);  // ySubscript
		os2W.S16(1331);
		os2W.S16(1433);
		os2W.S16(0);
		os2W.S16(983);  // ySuperscript
		os2W.S16(102);  // yStrikeoutSize
		os2W.S16(530);  // yStrikeoutPosition
		os2W.S16(0);    // sFamilyClass
		os2W.Zeros(10); // panose
		os2W.U32(0x00000003);  // ulUnicodeRange1: Basic Latin + Latin-1
		os2W.U32(0);
		os2W.U32(0);
		os2W.U32(0);
		os2W.Tag("DOVA");  // achVendID
		os2W.U16(fsSelection);
		os2W.U16(firstChar);
		os2W.U16(lastChar);
		os2W.S16(ascent);
		os2W.S16(descent);
		os2W.S16(lineGap);
		os2W.U16(winAscent);
		os2W.U16(winDescent);
		os2W.U32(0x00000001);  // ulCodePageRange1: Latin 1
		os2W.U32(0);
		os2W.S16(xHeight);
		os2W.S16(capHeight);
		os2W.U16(0);      // usDefaultChar
		os2W.U16(0x0020); // usBreakChar
		os2W.U16(2);      // usMaxContext

		// post (version 3.0, 32 bytes)
		Writer postW;
		postW.U32(0x00030000);
		postW.U32(0);      // italicAngle
		postW.S16(-200);   // underlinePosition
		postW.S16(100);    // underlineThickness
		postW.U32(0);      // isFixedPitch
		postW.Zeros(16);

		const std::string_view subfamily = a_weightClass >= 600 ? "Bold" : (a_weightClass >= 500 ? "Medium" : "Regular");

		struct Table
		{
			std::array<char, 4>       tag;
			std::vector<std::uint8_t> data;
			std::uint32_t             checksum{ 0 };
			std::uint32_t             offset{ 0 };
			std::uint32_t             length{ 0 };
		};

		std::vector<Table> tables;
		auto               addTable = [&](const char a_tag[4], std::vector<std::uint8_t> a_data) {
            if (a_data.empty()) {
                return;
            }
            Table t;
            t.tag = { a_tag[0], a_tag[1], a_tag[2], a_tag[3] };
            t.length = static_cast<std::uint32_t>(a_data.size());
            t.checksum = TableChecksum(a_data);
            t.data = std::move(a_data);
            tables.push_back(std::move(t));
		};

		addTable("OS/2", os2W.Take());
		addTable("cmap", BuildCmapTable(glyphs));
		addTable("glyf", glyfW.Take());
		addTable("head", headW.Take());
		addTable("hhea", hheaW.Take());
		addTable("hmtx", hmtxW.Take());
		addTable("kern", BuildKernTable(a_font.kerning, codeToGid));
		addTable("loca", locaW.Take());
		addTable("maxp", maxpW.Take());
		addTable("name", BuildNameTable(a_familyName, subfamily));
		addTable("post", postW.Take());

		// TrueType requires tables in strictly ascending ASCII tag order.
		std::ranges::sort(tables, [](const Table& a, const Table& b) {
			return std::lexicographical_compare(a.tag.begin(), a.tag.end(), b.tag.begin(), b.tag.end());
		});

		const auto numTables = static_cast<std::uint16_t>(tables.size());
		std::uint16_t searchRange = 16;
		std::uint16_t entrySelector = 0;
		while (static_cast<std::uint32_t>(searchRange) * 2 <= static_cast<std::uint32_t>(numTables) * 16) {
			searchRange *= 2;
			++entrySelector;
		}
		const auto rangeShift = static_cast<std::uint16_t>(numTables * 16 - searchRange);

		std::uint32_t offset = static_cast<std::uint32_t>(12 + numTables * 16);
		std::size_t   headOffset = 0;
		for (auto& t : tables) {
			t.offset = offset;
			if (t.tag == std::array<char, 4>{ 'h', 'e', 'a', 'd' }) {
				headOffset = offset;
			}
			offset += (t.length + 3u) & ~3u;
		}

		Writer out;
		out.U32(0x00010000);  // sfntVersion (TrueType)
		out.U16(numTables);
		out.U16(searchRange);
		out.U16(entrySelector);
		out.U16(rangeShift);

		for (const auto& t : tables) {
			out.Tag(t.tag.data());
			out.U32(t.checksum);
			out.U32(t.offset);
			out.U32(t.length);
		}
		for (const auto& t : tables) {
			out.Bytes(t.data);
			out.Pad4();
		}

		auto bytes = out.Take();
		const std::uint32_t wholeChecksum = TableChecksum(bytes);
		const std::uint32_t adjustment = 0xB1B0AFBAu - wholeChecksum;
		bytes[headOffset + 8] = static_cast<std::uint8_t>((adjustment >> 24) & 0xFF);
		bytes[headOffset + 9] = static_cast<std::uint8_t>((adjustment >> 16) & 0xFF);
		bytes[headOffset + 10] = static_cast<std::uint8_t>((adjustment >> 8) & 0xFF);
		bytes[headOffset + 11] = static_cast<std::uint8_t>(adjustment & 0xFF);

		CompiledFont result;
		result.ttf = std::move(bytes);
		result.sourceName = a_font.name;
		result.recommendedScale = recScale;
		result.glyphCount = byCode.size();
		return result;
	}

	std::optional<GlyphPath> GlyphSvgPath(const SwfGlyph& a_glyph, bool a_solid)
	{
		constexpr int kScale = 4;  // 2048 UPM -> 512 units: finer than any pixel at icon size, a quarter of the text

		// Signed area over the contour's points (control points included: close enough to tell the winding).
		const auto signedArea = [](const SwfGlyphContour& a_contour) {
			double     area = 0;
			const auto n = a_contour.points.size();
			for (std::size_t i = 0; i < n; ++i) {
				const auto& p = a_contour.points[i];
				const auto& q = a_contour.points[(i + 1) % n];
				area += static_cast<double>(p.x) * q.y - static_cast<double>(q.x) * p.y;
			}
			return area / 2.0;
		};
		std::vector<const SwfGlyphContour*> contours;
		for (const auto& contour : a_glyph.contours) {
			contours.push_back(&contour);
		}
		if (a_solid && !contours.empty()) {
			const auto* largest = *std::ranges::max_element(contours, {}, [&](const SwfGlyphContour* a_c) { return std::abs(signedArea(*a_c)); });
			const bool  positive = signedArea(*largest) > 0;
			std::erase_if(contours, [&](const SwfGlyphContour* a_c) { return (signedArea(*a_c) > 0) != positive; });
		}

		int minX = std::numeric_limits<int>::max();
		int minY = std::numeric_limits<int>::max();
		int maxX = std::numeric_limits<int>::min();
		int maxY = std::numeric_limits<int>::min();
		for (const auto* contour : contours) {
			for (const auto& p : contour->points) {
				minX = std::min<int>(minX, p.x);
				maxX = std::max<int>(maxX, p.x);
				minY = std::min<int>(minY, p.y);
				maxY = std::max<int>(maxY, p.y);
			}
		}
		if (minX > maxX || maxX == minX || maxY == minY) {
			return std::nullopt;
		}

		// Font space is y-up; the path is y-down from the outline's top-left corner.
		const auto fx = [&](double a_x) { return (a_x - minX) / kScale; };
		const auto fy = [&](double a_y) { return (maxY - a_y) / kScale; };
		std::string d;
		const auto  num = [&](double a_v) {
            const double r = std::round(a_v * 10.0) / 10.0;
            d += (r == std::floor(r)) ? std::format("{}", static_cast<long long>(r)) : std::format("{:.1f}", r);
		};
		const auto point = [&](char a_cmd, double a_x, double a_y) {
			d += a_cmd;
			num(fx(a_x));
			d += ' ';
			num(fy(a_y));
		};
		const auto quad = [&](double a_cx, double a_cy, double a_x, double a_y) {
			d += 'Q';
			num(fx(a_cx));
			d += ' ';
			num(fy(a_cy));
			d += ' ';
			num(fx(a_x));
			d += ' ';
			num(fy(a_y));
		};

		for (const auto* contour : contours) {
			const auto& pts = contour->points;
			if (pts.size() < 2) {
				continue;
			}
			// Start on an on-curve point; a contour of only off-curve points starts between its first two.
			const auto  n = pts.size();
			std::size_t start = n;
			for (std::size_t i = 0; i < n; ++i) {
				if (pts[i].onCurve) {
					start = i;
					break;
				}
			}
			double sx = 0;
			double sy = 0;
			if (start == n) {
				sx = (pts[0].x + pts[1].x) / 2.0;
				sy = (pts[0].y + pts[1].y) / 2.0;
				start = 1;  // from the midpoint, p1 is the first control point and p0 the last
			} else {
				sx = pts[start].x;
				sy = pts[start].y;
			}
			point('M', sx, sy);
			std::optional<std::pair<double, double>> off;
			const bool                                startOn = pts[start].onCurve;
			for (std::size_t k = startOn ? 1 : 0; k <= n; ++k) {
				const bool closing = k == n;
				const auto& p = pts[(start + k) % n];
				const double px = closing && !startOn ? sx : p.x;
				const double py = closing && !startOn ? sy : p.y;
				const bool   on = closing || p.onCurve;
				if (on) {
					if (off) {
						quad(off->first, off->second, px, py);
						off.reset();
					} else if (!closing) {
						point('L', px, py);
					}
				} else {
					if (off) {
						const double mx = (off->first + px) / 2.0;
						const double my = (off->second + py) / 2.0;
						quad(off->first, off->second, mx, my);
					}
					off = { px, py };
				}
			}
			d += 'Z';
		}
		if (d.empty()) {
			return std::nullopt;
		}
		return GlyphPath{ std::move(d), (maxX - minX + kScale - 1) / kScale, (maxY - minY + kScale - 1) / kScale };
	}

	std::string Base64Encode(std::span<const std::uint8_t> a_bytes)
	{
		static constexpr char kAlphabet[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
		std::string           out;
		out.reserve(((a_bytes.size() + 2) / 3) * 4);
		std::size_t i = 0;
		while (i + 3 <= a_bytes.size()) {
			const std::uint32_t n = (static_cast<std::uint32_t>(a_bytes[i]) << 16) | (static_cast<std::uint32_t>(a_bytes[i + 1]) << 8) | a_bytes[i + 2];
			out.push_back(kAlphabet[(n >> 18) & 0x3F]);
			out.push_back(kAlphabet[(n >> 12) & 0x3F]);
			out.push_back(kAlphabet[(n >> 6) & 0x3F]);
			out.push_back(kAlphabet[n & 0x3F]);
			i += 3;
		}
		const std::size_t rem = a_bytes.size() - i;
		if (rem == 1) {
			const std::uint32_t n = static_cast<std::uint32_t>(a_bytes[i]) << 16;
			out.push_back(kAlphabet[(n >> 18) & 0x3F]);
			out.push_back(kAlphabet[(n >> 12) & 0x3F]);
			out.push_back('=');
			out.push_back('=');
		} else if (rem == 2) {
			const std::uint32_t n = (static_cast<std::uint32_t>(a_bytes[i]) << 16) | (static_cast<std::uint32_t>(a_bytes[i + 1]) << 8);
			out.push_back(kAlphabet[(n >> 18) & 0x3F]);
			out.push_back(kAlphabet[(n >> 12) & 0x3F]);
			out.push_back(kAlphabet[(n >> 6) & 0x3F]);
			out.push_back('=');
		}
		return out;
	}
}
