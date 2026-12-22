#include "dova/core/SkinTheme.h"

#include "dova/core/FormRef.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <format>
#include <unordered_map>
#include <unordered_set>

namespace dova::core
{
	namespace
	{
		constexpr double kPi = 3.14159265358979323846;

		struct Malformed
		{
			const char* what;
		};

		class Bits
		{
		public:
			explicit Bits(std::span<const std::uint8_t> a_data) noexcept : _d(a_data) {}

			[[nodiscard]] bool        AtEnd() const noexcept { return _p >= _d.size(); }
			[[nodiscard]] std::size_t Pos() const noexcept { return _p; }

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

			std::uint32_t U32()
			{
				const std::uint32_t lo = U16();
				return lo | (static_cast<std::uint32_t>(U16()) << 16);
			}

			std::string CStr()
			{
				Align();
				std::string out;
				while (_p < _d.size() && _d[_p] != 0) {
					out.push_back(static_cast<char>(_d[_p++]));
				}
				if (_p < _d.size()) {
					++_p;
				}
				return out;
			}

			struct Rect
			{
				std::int32_t xmin{ 0 }, xmax{ 0 }, ymin{ 0 }, ymax{ 0 };
			};

			Rect ReadRect()
			{
				Align();
				const auto n = UB(5);
				Rect       r;
				r.xmin = SB(n);
				r.xmax = SB(n);
				r.ymin = SB(n);
				r.ymax = SB(n);
				Align();
				return r;
			}

			void SkipMatrix()
			{
				Align();
				if (UB(1)) {
					const auto n = UB(5);
					(void)SB(n);
					(void)SB(n);
				}
				if (UB(1)) {
					const auto n = UB(5);
					(void)SB(n);
					(void)SB(n);
				}
				const auto n = UB(5);
				(void)SB(n);
				(void)SB(n);
				Align();
			}

		private:
			std::span<const std::uint8_t> _d;
			std::size_t                   _p{ 0 };
			unsigned                      _bit{ 0 };
		};

		struct CxForm
		{
			std::array<double, 4> mul{ 1.0, 1.0, 1.0, 1.0 };
			std::array<double, 4> add{ 0.0, 0.0, 0.0, 0.0 };
		};

		CxForm ReadCxForm(Bits& b, bool a_alpha)
		{
			b.Align();
			const bool        hasAdd = b.UB(1) != 0;
			const bool        hasMul = b.UB(1) != 0;
			const auto        n = b.UB(4);
			const std::size_t count = a_alpha ? 4 : 3;
			CxForm            cx;
			if (hasMul) {
				for (std::size_t i = 0; i < count; ++i) {
					cx.mul[i] = b.SB(n) / 256.0;
				}
			}
			if (hasAdd) {
				for (std::size_t i = 0; i < count; ++i) {
					cx.add[i] = b.SB(n);
				}
			}
			b.Align();
			return cx;
		}

		CxForm ComposeCx(const CxForm& a_parent, const CxForm& a_child) noexcept
		{
			CxForm out;
			for (std::size_t i = 0; i < 4; ++i) {
				out.mul[i] = a_parent.mul[i] * a_child.mul[i];
				out.add[i] = a_parent.mul[i] * a_child.add[i] + a_parent.add[i];
			}
			return out;
		}

		Rgba ApplyCx(Rgba a_c, const CxForm& a_cx) noexcept
		{
			auto ch = [&](std::uint8_t v, std::size_t i) -> std::uint8_t {
				return static_cast<std::uint8_t>(std::clamp(std::lround(v * a_cx.mul[i] + a_cx.add[i]), 0l, 255l));
			};
			return { ch(a_c.r, 0), ch(a_c.g, 1), ch(a_c.b, 2), ch(a_c.a, 3) };
		}

		Rgba ReadRgba(Bits& b, bool a_alpha)
		{
			Rgba c;
			c.r = b.U8();
			c.g = b.U8();
			c.b = b.U8();
			c.a = a_alpha ? b.U8() : 255;
			return c;
		}

		// Flash authoring hit-area / placeholder colors that mods leave in invisible or helper shapes.
		bool IsFlashPlaceholderColor(Rgb a_c) noexcept
		{
			// Pure neon primaries commonly used in Scaleform / SkyUI FLA templates (#00ff00, #00cc66, #ff00ff, #0000ff, #ffff00, #0032aa)
			if (a_c.r == 0 && a_c.g == 255 && a_c.b == 0) {
				return true;
			}
			if (a_c.r == 0 && a_c.g == 204 && a_c.b == 102) {
				return true;
			}
			if (a_c.r == 255 && a_c.g == 0 && a_c.b == 255) {
				return true;
			}
			if (a_c.r == 0 && a_c.g == 0 && a_c.b == 255) {
				return true;
			}
			if (a_c.r == 255 && a_c.g == 255 && a_c.b == 0) {
				return true;
			}
			if (a_c.r == 0 && a_c.g == 50 && a_c.b == 170) {
				return true;
			}
			if (a_c.r == 78 && a_c.g == 254 && a_c.b == 78) {
				return true;
			}
			return false;
		}

		bool ContainsCI(std::string_view a_haystack, std::string_view a_needle) noexcept
		{
			if (a_needle.empty() || a_haystack.size() < a_needle.size()) {
				return false;
			}
			const auto h = ToLower(a_haystack);
			const auto n = ToLower(a_needle);
			return h.find(n) != std::string::npos;
		}

		bool IsIgnoredClipName(std::string_view a_path) noexcept
		{
			return ContainsCI(a_path, "hitarea") || ContainsCI(a_path, "mask") || ContainsCI(a_path, "placeholder") ||
			       ContainsCI(a_path, "dummy") || ContainsCI(a_path, "inputcatcher") || ContainsCI(a_path, "mouserotation") ||
			       ContainsCI(a_path, "icon") || ContainsCI(a_path, "meter") || ContainsCI(a_path, "charge") ||
			       ContainsCI(a_path, "health") || ContainsCI(a_path, "magicka") || ContainsCI(a_path, "stamina") ||
			       ContainsCI(a_path, "arrow");
		}

		struct ShapeColors
		{
			double                     width{ 0.0 };
			double                     height{ 0.0 };
			std::vector<Rgba>          fills;
			std::vector<Rgba>          strokes;
			std::vector<std::uint16_t> bitmaps;
		};

		void ReadFillStyles(Bits& b, std::uint16_t a_tag, ShapeColors& a_out)
		{
			const bool hasAlpha = a_tag == 32 || a_tag == 83;
			std::uint32_t count = b.U8();
			if (count == 0xFF && a_tag != 2) {
				count = b.U16();
			}
			if (count > 4096) {
				throw Malformed{ "too many fill styles" };
			}
			for (std::uint32_t i = 0; i < count; ++i) {
				const auto type = b.U8();
				if (type == 0x00) {
					a_out.fills.push_back(ReadRgba(b, hasAlpha));
				} else if (type == 0x10 || type == 0x12 || type == 0x13) {
					b.SkipMatrix();
					const auto gradCount = b.U8() & 0x0Fu;
					for (unsigned g = 0; g < gradCount; ++g) {
						(void)b.U8();  // ratio
						a_out.fills.push_back(ReadRgba(b, hasAlpha));
					}
					if (type == 0x13) {
						(void)b.U16();  // focalPoint
					}
				} else if (type == 0x40 || type == 0x41 || type == 0x42 || type == 0x43) {
					const auto bmpId = b.U16();
					b.SkipMatrix();
					if (bmpId != 0xFFFF) {
						a_out.bitmaps.push_back(bmpId);
					}
				} else {
					throw Malformed{ "unknown fill style type" };
				}
			}
		}

		void ReadLineStyles(Bits& b, std::uint16_t a_tag, ShapeColors& a_out)
		{
			const bool hasAlpha = a_tag == 32 || a_tag == 83;
			std::uint32_t count = b.U8();
			if (count == 0xFF && a_tag != 2) {
				count = b.U16();
			}
			if (count > 4096) {
				throw Malformed{ "too many line styles" };
			}
			for (std::uint32_t i = 0; i < count; ++i) {
				(void)b.U16();  // width
				if (a_tag == 83) {
					const auto b0 = b.U8();
					(void)b.U8();
					const auto joinStyle = (b0 >> 4) & 0x03u;
					const bool hasFill = (b0 & 0x08u) != 0;
					if (joinStyle == 2) {
						(void)b.U16();  // miterLimitFactor
					}
					if (hasFill) {
						const auto ft = b.U8();
						if (ft == 0x00) {
							a_out.strokes.push_back(ReadRgba(b, true));
						} else if (ft == 0x10 || ft == 0x12 || ft == 0x13) {
							b.SkipMatrix();
							const auto gradCount = b.U8() & 0x0Fu;
							for (unsigned g = 0; g < gradCount; ++g) {
								(void)b.U8();
								a_out.strokes.push_back(ReadRgba(b, true));
							}
							if (ft == 0x13) {
								(void)b.U16();
							}
						} else if (ft == 0x40 || ft == 0x41 || ft == 0x42 || ft == 0x43) {
							const auto bmpId = b.U16();
							b.SkipMatrix();
							if (bmpId != 0xFFFF) {
								a_out.bitmaps.push_back(bmpId);
							}
						} else {
							throw Malformed{ "unknown line fill style" };
						}
					} else {
						a_out.strokes.push_back(ReadRgba(b, true));
					}
				} else {
					a_out.strokes.push_back(ReadRgba(b, hasAlpha));
				}
			}
		}

		std::optional<std::pair<std::uint16_t, ShapeColors>> ParseShapeColors(std::uint16_t a_tag, std::span<const std::uint8_t> a_payload)
		{
			try {
				Bits        b(a_payload);
				const auto  id = b.U16();
				const auto  bounds = b.ReadRect();
				ShapeColors sc;
				sc.width = std::max(0.0, (bounds.xmax - bounds.xmin) / 20.0);
				sc.height = std::max(0.0, (bounds.ymax - bounds.ymin) / 20.0);
				if (a_tag == 83) {
					(void)b.ReadRect();  // edgeBounds
					(void)b.U8();        // flags
				}

				ReadFillStyles(b, a_tag, sc);
				ReadLineStyles(b, a_tag, sc);

				// Walk shape records so StateNewStyles fill/line styles (very common in Flash-exported UI panels!)
				// are captured too.
				unsigned fillBits = b.UB(4);
				unsigned lineBits = b.UB(4);
				if (fillBits > 16 || lineBits > 16) {
					return std::make_pair(id, std::move(sc));
				}

				constexpr std::size_t kMaxRecords = 65536;
				for (std::size_t rec = 0; rec < kMaxRecords && !b.AtEnd(); ++rec) {
					if (b.UB(1) == 0) {
						const auto flags = b.UB(5);
						if (flags == 0) {
							break;
						}
						if (flags & 0x01) {
							const auto mb = b.UB(5);
							(void)b.SB(mb);
							(void)b.SB(mb);
						}
						if (flags & 0x02) {
							if (fillBits) {
								(void)b.UB(fillBits);
							}
						}
						if (flags & 0x04) {
							if (fillBits) {
								(void)b.UB(fillBits);
							}
						}
						if (flags & 0x08) {
							if (lineBits) {
								(void)b.UB(lineBits);
							}
						}
						if (flags & 0x10) {  // StateNewStyles
							ReadFillStyles(b, a_tag, sc);
							ReadLineStyles(b, a_tag, sc);
							fillBits = b.UB(4);
							lineBits = b.UB(4);
							if (fillBits > 16 || lineBits > 16) {
								break;
							}
						}
					} else {
						const auto straight = b.UB(1);
						const auto nb = b.UB(4) + 2;
						if (straight) {
							if (b.UB(1)) {
								(void)b.SB(nb);
								(void)b.SB(nb);
							} else {
								(void)b.UB(1);
								(void)b.SB(nb);
							}
						} else {
							(void)b.SB(nb);
							(void)b.SB(nb);
							(void)b.SB(nb);
							(void)b.SB(nb);
						}
					}
				}
				return std::make_pair(id, std::move(sc));
			} catch (const Malformed&) {
				return std::nullopt;
			}
		}

		std::optional<std::pair<std::uint16_t, Rgba>> ParseEditTextColor(std::span<const std::uint8_t> a_payload)
		{
			try {
				Bits       b(a_payload);
				const auto id = b.U16();
				(void)b.ReadRect();
				const auto b0 = b.U8();
				const auto b1 = b.U8();
				const bool hasColor = (b0 & 0x04u) != 0;
				const bool hasFont = (b0 & 0x01u) != 0;
				const bool hasFontClass = (b1 & 0x80u) != 0;
				if (!hasColor) {
					return std::nullopt;
				}
				if (hasFont) {
					(void)b.U16();  // fontId
				}
				if (hasFontClass) {
					(void)b.CStr();
				}
				if (hasFont) {
					(void)b.U16();  // fontHeight
				}
				return std::make_pair(id, ReadRgba(b, true));
			} catch (const Malformed&) {
				return std::nullopt;
			}
		}

		struct RawBitmap
		{
			std::uint16_t                 tag{ 0 };
			std::span<const std::uint8_t> payload;
		};

		std::optional<DecodedBitmap> DecodeSwfBitmap(const RawBitmap& a_raw, const SwfBitmapDecoder& a_decoder)
		{
			if (a_raw.tag == 20 || a_raw.tag == 36) {  // DefineBitsLossless / DefineBitsLossless2
				if (!a_decoder.inflateZlib || a_raw.payload.size() < 7) {
					return std::nullopt;
				}
				const std::uint8_t  fmt = a_raw.payload[2];
				const std::uint16_t w = static_cast<std::uint16_t>(a_raw.payload[3] | (a_raw.payload[4] << 8));
				const std::uint16_t h = static_cast<std::uint16_t>(a_raw.payload[5] | (a_raw.payload[6] << 8));
				if (w == 0 || h == 0 || w > 4096 || h > 4096) {
					return std::nullopt;
				}
				const bool   hasAlpha = a_raw.tag == 36;
				std::size_t  dataOff = 7;
				std::size_t  paletteSize = 0;
				if (fmt == 3) {
					if (a_raw.payload.size() < 8) {
						return std::nullopt;
					}
					paletteSize = static_cast<std::size_t>(a_raw.payload[7]) + 1;
					dataOff = 8;
				} else if (fmt != 5) {
					return std::nullopt;
				}
				const auto inflated = a_decoder.inflateZlib(a_raw.payload.subspan(dataOff));
				if (!inflated) {
					return std::nullopt;
				}

				DecodedBitmap bmp;
				bmp.width = w;
				bmp.height = h;
				bmp.rgba.resize(static_cast<std::size_t>(w) * h * 4, 0);

				if (fmt == 5) {
					const std::size_t need = static_cast<std::size_t>(w) * h * 4;
					if (inflated->size() < need) {
						return std::nullopt;
					}
					for (std::size_t i = 0; i < static_cast<std::size_t>(w) * h; ++i) {
						const std::uint8_t a = hasAlpha ? (*inflated)[i * 4 + 0] : 255;
						std::uint8_t       r = (*inflated)[i * 4 + 1];
						std::uint8_t       g = (*inflated)[i * 4 + 2];
						std::uint8_t       bl = (*inflated)[i * 4 + 3];
						if (hasAlpha && a > 0 && a < 255) {
							// SWF DefineBitsLossless2 is premultiplied ARGB; unpremultiply to straight RGBA.
							r = static_cast<std::uint8_t>(std::min<int>(255, (r * 255) / a));
							g = static_cast<std::uint8_t>(std::min<int>(255, (g * 255) / a));
							bl = static_cast<std::uint8_t>(std::min<int>(255, (bl * 255) / a));
						}
						bmp.rgba[i * 4 + 0] = r;
						bmp.rgba[i * 4 + 1] = g;
						bmp.rgba[i * 4 + 2] = bl;
						bmp.rgba[i * 4 + 3] = a;
					}
					return bmp;
				}
				if (fmt == 3) {
					const std::size_t palStride = hasAlpha ? 4 : 3;
					const std::size_t palBytes = paletteSize * palStride;
					const std::size_t rowStride = (static_cast<std::size_t>(w) + 3u) & ~3u;
					if (inflated->size() < palBytes + rowStride * h) {
						return std::nullopt;
					}
					for (std::uint32_t y = 0; y < h; ++y) {
						for (std::uint32_t x = 0; x < w; ++x) {
							const std::uint8_t idx = (*inflated)[palBytes + y * rowStride + x];
							if (idx >= paletteSize) {
								continue;
							}
							const std::size_t po = static_cast<std::size_t>(idx) * palStride;
							const std::uint8_t r = (*inflated)[po + 0];
							const std::uint8_t g = (*inflated)[po + 1];
							const std::uint8_t bl = (*inflated)[po + 2];
							const std::uint8_t a = hasAlpha ? (*inflated)[po + 3] : 255;
							const std::size_t  dst = (static_cast<std::size_t>(y) * w + x) * 4;
							bmp.rgba[dst + 0] = r;
							bmp.rgba[dst + 1] = g;
							bmp.rgba[dst + 2] = bl;
							bmp.rgba[dst + 3] = a;
						}
					}
					return bmp;
				}
			} else if (a_raw.tag == 21 && a_decoder.decodeJpeg && a_raw.payload.size() > 4) {  // DefineBitsJPEG2
				return a_decoder.decodeJpeg(a_raw.payload.subspan(2), {});
			} else if (a_raw.tag == 35 && a_decoder.decodeJpeg && a_raw.payload.size() > 8) {  // DefineBitsJPEG3
				const std::uint32_t alphaOff = static_cast<std::uint32_t>(a_raw.payload[2]) | (static_cast<std::uint32_t>(a_raw.payload[3]) << 8) |
				                               (static_cast<std::uint32_t>(a_raw.payload[4]) << 16) | (static_cast<std::uint32_t>(a_raw.payload[5]) << 24);
				if (alphaOff <= a_raw.payload.size() - 6) {  // never 6 + alphaOff: it wraps in 32 bits
					return a_decoder.decodeJpeg(a_raw.payload.subspan(6, alphaOff), a_raw.payload.subspan(6 + alphaOff));
				}
			}
			return std::nullopt;
		}

		// Weighted average color from samples, selecting the dominant luminance band (dark vs mid vs light) so an
		// embedded light border fill inside a black panel shape never washes a dark background out into gray.
		std::optional<std::pair<Rgb, double>> DominantSurfaceAverage(const std::vector<ColorSample>& a_samples) noexcept
		{
			double darkW = 0.0, midW = 0.0, lightW = 0.0;
			for (const auto& s : a_samples) {
				if (s.weight <= 0.0) {
					continue;
				}
				const double l = RelativeLuminance(s.color);
				if (l < 0.12) {
					darkW += s.weight;
				} else if (l > 0.45) {
					lightW += s.weight;
				} else {
					midW += s.weight;
				}
			}
			if (darkW + midW + lightW <= 0.0) {
				return std::nullopt;
			}
			int band = 0;  // 0 = dark, 1 = mid, 2 = light
			if (lightW >= darkW && lightW >= midW) {
				band = 2;
			} else if (midW > darkW && midW > lightW) {
				band = 1;
			}
			double rs = 0.0, gs = 0.0, bs = 0.0, as = 0.0, ws = 0.0;
			for (const auto& s : a_samples) {
				if (s.weight <= 0.0) {
					continue;
				}
				const double l = RelativeLuminance(s.color);
				const int    sb = l < 0.12 ? 0 : (l > 0.45 ? 2 : 1);
				if (sb != band) {
					continue;
				}
				rs += s.color.r * s.weight;
				gs += s.color.g * s.weight;
				bs += s.color.b * s.weight;
				as += (s.alpha / 255.0) * s.weight;
				ws += s.weight;
			}
			if (ws <= 0.0) {
				return std::nullopt;
			}
			const Rgb avg{
				static_cast<std::uint8_t>(std::clamp(std::lround(rs / ws), 0l, 255l)),
				static_cast<std::uint8_t>(std::clamp(std::lround(gs / ws), 0l, 255l)),
				static_cast<std::uint8_t>(std::clamp(std::lround(bs / ws), 0l, 255l)),
			};
			return std::make_pair(avg, std::clamp(as / ws, 0.0, 1.0));
		}

		// Weighted average color from samples (returns nullopt if total weight is 0).
		std::optional<std::pair<Rgb, double>> WeightedAverage(const std::vector<ColorSample>& a_samples) noexcept
		{
			double rs = 0.0, gs = 0.0, bs = 0.0, as = 0.0, ws = 0.0;
			for (const auto& s : a_samples) {
				if (s.weight <= 0.0) {
					continue;
				}
				rs += s.color.r * s.weight;
				gs += s.color.g * s.weight;
				bs += s.color.b * s.weight;
				as += (s.alpha / 255.0) * s.weight;
				ws += s.weight;
			}
			if (ws <= 0.0) {
				return std::nullopt;
			}
			const Rgb avg{
				static_cast<std::uint8_t>(std::clamp(std::lround(rs / ws), 0l, 255l)),
				static_cast<std::uint8_t>(std::clamp(std::lround(gs / ws), 0l, 255l)),
				static_cast<std::uint8_t>(std::clamp(std::lround(bs / ws), 0l, 255l)),
			};
			return std::make_pair(avg, std::clamp(as / ws, 0.0, 1.0));
		}

		// Picks the dominant chromatic accent using a 24-bin hue histogram (15 deg bins) weighted by chroma * weight.
		std::optional<Hsl> DominantAccentHsl(const std::vector<ColorSample>& a_samples) noexcept
		{
			constexpr int          kBins = 24;
			std::array<double, kBins> binWeight{};
			std::array<double, kBins> binSin{};
			std::array<double, kBins> binCos{};
			std::array<double, kBins> binSat{};
			std::array<double, kBins> binLit{};

			for (const auto& s : a_samples) {
				if (s.weight <= 0.0) {
					continue;
				}
				const auto hsl = RgbToHsl(s.color);
				if (hsl.s < 0.14 || hsl.l < 0.08 || hsl.l > 0.92) {
					continue;
				}
				const double w = s.weight * hsl.s * (1.0 - std::abs(hsl.l - 0.5));
				const int    bin = std::clamp(static_cast<int>(hsl.h / (360.0 / kBins)), 0, kBins - 1);
				const double rad = hsl.h * (kPi / 180.0);
				binWeight[bin] += w;
				binSin[bin] += std::sin(rad) * w;
				binCos[bin] += std::cos(rad) * w;
				binSat[bin] += hsl.s * w;
				binLit[bin] += hsl.l * w;
			}

			int    best = -1;
			double bestW = 0.0;
			for (int i = 0; i < kBins; ++i) {
				// Smooth across adjacent bins so hues near a bin boundary combine cleanly.
				const double score = binWeight[i] + 0.5 * binWeight[(i + kBins - 1) % kBins] + 0.5 * binWeight[(i + 1) % kBins];
				if (score > bestW) {
					bestW = score;
					best = i;
				}
			}
			if (best < 0 || binWeight[best] <= 0.0) {
				return std::nullopt;
			}

			double wSum = 0.0, sSum = 0.0, cSum = 0.0, satSum = 0.0, litSum = 0.0;
			for (int d = -1; d <= 1; ++d) {
				const int i = (best + d + kBins) % kBins;
				wSum += binWeight[i];
				sSum += binSin[i];
				cSum += binCos[i];
				satSum += binSat[i];
				litSum += binLit[i];
			}
			double h = std::atan2(sSum, cSum) * (180.0 / kPi);
			if (h < 0.0) {
				h += 360.0;
			}
			return Hsl{ h, std::clamp(satSum / wSum, 0.0, 1.0), std::clamp(litSum / wSum, 0.0, 1.0) };
		}

		Rgb BlendRgb(Rgb a_a, Rgb a_b, double a_t) noexcept
		{
			a_t = std::clamp(a_t, 0.0, 1.0);
			auto mix = [a_t](std::uint8_t x, std::uint8_t y) -> std::uint8_t {
				return static_cast<std::uint8_t>(std::clamp(std::lround(x + (y - x) * a_t), 0l, 255l));
			};
			return { mix(a_a.r, a_b.r), mix(a_a.g, a_b.g), mix(a_a.b, a_b.b) };
		}

		// Nudges `a_fg` lightness toward `a_lighter` until it reaches at least `a_minContrast` against both backgrounds.
		Rgb EnforceContrast(Rgb a_fg, Rgb a_bgA, Rgb a_bgB, double a_minContrast, bool a_lighter) noexcept
		{
			auto meets = [&](Rgb c) { return ContrastRatio(c, a_bgA) >= a_minContrast && ContrastRatio(c, a_bgB) >= a_minContrast; };
			if (meets(a_fg)) {
				return a_fg;
			}
			auto hsl = RgbToHsl(a_fg);
			// Binary search lightness from current L toward 1.0 (lighter) or 0.0 (darker).
			double lo = hsl.l;
			double hi = a_lighter ? 1.0 : 0.0;
			for (int i = 0; i < 16; ++i) {
				const double mid = 0.5 * (lo + hi);
				const Rgb    cand = HslToRgb({ hsl.h, hsl.s, mid });
				if (meets(cand)) {
					hi = mid;
				} else {
					lo = mid;
				}
			}
			Rgb best = HslToRgb({ hsl.h, hsl.s, hi });
			if (!meets(best)) {
				best = a_lighter ? Rgb{ 255, 255, 255 } : Rgb{ 0, 0, 0 };
			}
			return best;
		}
	}

	Hsl RgbToHsl(Rgb a_c) noexcept
	{
		const double r = a_c.r / 255.0;
		const double g = a_c.g / 255.0;
		const double b = a_c.b / 255.0;
		const double hi = std::max({ r, g, b });
		const double lo = std::min({ r, g, b });
		const double d = hi - lo;
		Hsl          out;
		out.l = 0.5 * (hi + lo);
		if (d < 1e-6) {
			return out;
		}
		out.s = out.l > 0.5 ? d / (2.0 - hi - lo) : d / (hi + lo);
		if (hi == r) {
			out.h = (g - b) / d + (g < b ? 6.0 : 0.0);
		} else if (hi == g) {
			out.h = (b - r) / d + 2.0;
		} else {
			out.h = (r - g) / d + 4.0;
		}
		out.h *= 60.0;
		if (out.h >= 360.0) {
			out.h -= 360.0;
		}
		return out;
	}

	Rgb HslToRgb(Hsl a_c) noexcept
	{
		const double h = std::fmod(std::fmod(a_c.h, 360.0) + 360.0, 360.0) / 360.0;
		const double s = std::clamp(a_c.s, 0.0, 1.0);
		const double l = std::clamp(a_c.l, 0.0, 1.0);
		if (s < 1e-6) {
			const auto v = static_cast<std::uint8_t>(std::clamp(std::lround(l * 255.0), 0l, 255l));
			return { v, v, v };
		}
		const double q = l < 0.5 ? l * (1.0 + s) : l + s - l * s;
		const double p = 2.0 * l - q;
		auto         hue2rgb = [p, q](double t) {
            if (t < 0.0) {
                t += 1.0;
            }
            if (t > 1.0) {
                t -= 1.0;
            }
            if (t < 1.0 / 6.0) {
                return p + (q - p) * 6.0 * t;
            }
            if (t < 1.0 / 2.0) {
                return q;
            }
            if (t < 2.0 / 3.0) {
                return p + (q - p) * (2.0 / 3.0 - t) * 6.0;
            }
            return p;
		};
		return {
			static_cast<std::uint8_t>(std::clamp(std::lround(hue2rgb(h + 1.0 / 3.0) * 255.0), 0l, 255l)),
			static_cast<std::uint8_t>(std::clamp(std::lround(hue2rgb(h) * 255.0), 0l, 255l)),
			static_cast<std::uint8_t>(std::clamp(std::lround(hue2rgb(h - 1.0 / 3.0) * 255.0), 0l, 255l)),
		};
	}

	double RelativeLuminance(Rgb a_c) noexcept
	{
		auto lin = [](std::uint8_t v) {
			const double s = v / 255.0;
			return s <= 0.03928 ? s / 12.92 : std::pow((s + 0.055) / 1.055, 2.4);
		};
		return 0.2126 * lin(a_c.r) + 0.7152 * lin(a_c.g) + 0.0722 * lin(a_c.b);
	}

	double ContrastRatio(Rgb a_a, Rgb a_b) noexcept
	{
		const double la = RelativeLuminance(a_a);
		const double lb = RelativeLuminance(a_b);
		return (std::max(la, lb) + 0.05) / (std::min(la, lb) + 0.05);
	}

	std::string FormatHex(Rgb a_c)
	{
		return std::format("#{:02x}{:02x}{:02x}", a_c.r, a_c.g, a_c.b);
	}

	std::string FormatRgba(Rgb a_c, double a_alpha)
	{
		return std::format("rgba({}, {}, {}, {:.2f})", a_c.r, a_c.g, a_c.b, std::clamp(a_alpha, 0.0, 1.0));
	}

	void SampleBitmapColors(const DecodedBitmap& a_bitmap, bool a_isPanelSurface, double a_weight, SkinSamples& a_out)
	{
		if (a_bitmap.width == 0 || a_bitmap.height == 0 || a_bitmap.rgba.size() < static_cast<std::size_t>(a_bitmap.width) * a_bitmap.height * 4) {
			return;
		}
		const auto        w = a_bitmap.width;
		const auto        h = a_bitmap.height;
		const std::size_t totalPixels = static_cast<std::size_t>(w) * h;
		const std::uint32_t step = static_cast<std::uint32_t>(std::max<std::size_t>(1, static_cast<std::size_t>(std::sqrt(totalPixels / 2500.0))));

		const std::uint32_t marginX = std::max<std::uint32_t>(1, w / 8);
		const std::uint32_t marginY = std::max<std::uint32_t>(1, h / 8);

		double inR = 0, inG = 0, inB = 0, inA = 0, inW = 0;
		double inCount = 0;
		double edR = 0, edG = 0, edB = 0, edW = 0;

		// Pass 1: interior pixels + chromatic accents.
		std::vector<ColorSample> chromPixels;
		for (std::uint32_t y = 0; y < h; y += step) {
			for (std::uint32_t x = 0; x < w; x += step) {
				const std::size_t off = (static_cast<std::size_t>(y) * w + x) * 4;
				const Rgb         rgb{ a_bitmap.rgba[off + 0], a_bitmap.rgba[off + 1], a_bitmap.rgba[off + 2] };
				const std::uint8_t a = a_bitmap.rgba[off + 3];
				if (a < 24) {
					continue;
				}
				const bool interior = x >= marginX && x < w - marginX && y >= marginY && y < h - marginY;
				if (interior || !a_isPanelSurface) {
					const double pw = a / 255.0;
					inR += rgb.r * pw;
					inG += rgb.g * pw;
					inB += rgb.b * pw;
					inA += a;
					inW += pw;
					inCount += 1.0;
				}
				if (a >= 64) {
					const auto hsl = RgbToHsl(rgb);
					if (hsl.s >= 0.14 && hsl.l >= 0.10 && hsl.l <= 0.88) {
						chromPixels.push_back({ rgb, a, a_weight * hsl.s });
					}
				}
			}
		}

		Rgb interiorAvg{ 0, 0, 0 };
		if (inW > 0.0) {
			interiorAvg = {
				static_cast<std::uint8_t>(std::clamp(std::lround(inR / inW), 0l, 255l)),
				static_cast<std::uint8_t>(std::clamp(std::lround(inG / inW), 0l, 255l)),
				static_cast<std::uint8_t>(std::clamp(std::lround(inB / inW), 0l, 255l)),
			};
			const auto avgAlpha = static_cast<std::uint8_t>(std::clamp(std::lround(inA / inCount), 0l, 255l));
			if (a_isPanelSurface) {
				a_out.surfaces.push_back({ interiorAvg, avgAlpha, a_weight * 3.0 });
			}
		}

		// Pass 2: perimeter pixels that differ from interior (captures ornate frames & borders on textured skins).
		if (a_isPanelSurface && inW > 0.0 && w >= 16 && h >= 16) {
			for (std::uint32_t y = 0; y < h; y += step) {
				for (std::uint32_t x = 0; x < w; x += step) {
					const bool interior = x >= marginX && x < w - marginX && y >= marginY && y < h - marginY;
					if (interior) {
						continue;
					}
					const std::size_t  off = (static_cast<std::size_t>(y) * w + x) * 4;
					const std::uint8_t a = a_bitmap.rgba[off + 3];
					if (a < 48) {
						continue;
					}
					const Rgb rgb{ a_bitmap.rgba[off + 0], a_bitmap.rgba[off + 1], a_bitmap.rgba[off + 2] };
					const int diff = std::abs(int(rgb.r) - int(interiorAvg.r)) + std::abs(int(rgb.g) - int(interiorAvg.g)) +
					                 std::abs(int(rgb.b) - int(interiorAvg.b));
					if (diff >= 36) {
						const double pw = a / 255.0;
						edR += rgb.r * pw;
						edG += rgb.g * pw;
						edB += rgb.b * pw;
						edW += pw;
					}
				}
			}
			if (edW > 0.0) {
				const Rgb edgeRgb{
					static_cast<std::uint8_t>(std::clamp(std::lround(edR / edW), 0l, 255l)),
					static_cast<std::uint8_t>(std::clamp(std::lround(edG / edW), 0l, 255l)),
					static_cast<std::uint8_t>(std::clamp(std::lround(edB / edW), 0l, 255l)),
				};
				a_out.borders.push_back({ edgeRgb, 255, a_weight * 2.0 });
			}
		}

		if (!chromPixels.empty()) {
			if (const auto dom = DominantAccentHsl(chromPixels)) {
				// Scale accent sample weight by fraction of chromatic pixels in the bitmap.
				const double ratio = std::min(1.0, static_cast<double>(chromPixels.size()) / std::max(1.0, inCount));
				if (ratio >= 0.04) {
					a_out.accents.push_back({ HslToRgb(*dom), 255, a_weight * (0.5 + 2.5 * ratio) });
				}
			}
		}
	}

	std::size_t AnalyzeSwfVisuals(std::span<const std::uint8_t> a_body, SwfSkinSource a_source, const SwfBitmapDecoder& a_decoder, SkinSamples& a_out)
	{
		const std::size_t before = a_out.surfaces.size() + a_out.borders.size() + a_out.selections.size() + a_out.primaryTexts.size() +
		                           a_out.mutedTexts.size() + a_out.accents.size();

		std::unordered_map<std::uint16_t, ShapeColors>                   shapes;
		std::unordered_map<std::uint16_t, Rgba>                          editTexts;
		std::unordered_map<std::uint16_t, std::span<const std::uint8_t>> sprites;
		std::unordered_map<std::uint16_t, RawBitmap>                     rawBitmaps;
		std::unordered_map<std::string, std::uint16_t>                   exports;

		try {
			Bits b(a_body);
			(void)b.ReadRect();
			b.Skip(4);  // frameRate + frameCount

			while (!b.AtEnd()) {
				const auto    tc = b.U16();
				const auto    tag = static_cast<std::uint16_t>(tc >> 6);
				std::uint32_t len = tc & 0x3Fu;
				if (len == 0x3Fu) {
					len = b.U32();
				}
				const std::size_t start = b.Pos();
				if (len > a_body.size() - start) {
					break;
				}
				const auto payload = a_body.subspan(start, len);
				b.Seek(start + len);
				if (tag == 0) {
					break;
				}
				if (tag == 2 || tag == 22 || tag == 32 || tag == 83) {
					if (auto parsed = ParseShapeColors(tag, payload)) {
						shapes.emplace(parsed->first, std::move(parsed->second));
					}
				} else if (tag == 37) {
					if (auto parsed = ParseEditTextColor(payload)) {
						editTexts.emplace(parsed->first, parsed->second);
					}
				} else if (tag == 39 && payload.size() >= 4) {
					const std::uint16_t id = static_cast<std::uint16_t>(payload[0] | (payload[1] << 8));
					sprites.emplace(id, payload.subspan(4));
				} else if ((tag == 20 || tag == 21 || tag == 35 || tag == 36) && payload.size() >= 4) {
					const std::uint16_t id = static_cast<std::uint16_t>(payload[0] | (payload[1] << 8));
					rawBitmaps.emplace(id, RawBitmap{ tag, payload });
				} else if (tag == 56 && payload.size() >= 2) {
					try {
						Bits       eb(payload);
						const auto cnt = eb.U16();
						for (std::uint16_t i = 0; i < cnt; ++i) {
							const auto cid = eb.U16();
							auto       name = eb.CStr();
							exports.emplace(ToLower(name), cid);
						}
					} catch (const Malformed&) {
					}
				}
			}
		} catch (const Malformed&) {
		}

		// Source importance weight (SkyUI core lists/itemcard & MessageBox are the most reliable indicators of the UI skin).
		double sourceWeight = 1.0;
		switch (a_source) {
		case SwfSkinSource::InventoryLists:
			sourceWeight = 3.0;
			break;
		case SwfSkinSource::ItemCard:
			sourceWeight = 2.5;
			break;
		case SwfSkinSource::MessageBox:
			sourceWeight = 2.5;
			break;
		case SwfSkinSource::ConfigPanel:
			sourceWeight = 1.8;
			break;
		case SwfSkinSource::BottomBar:
			sourceWeight = 1.5;
			break;
		case SwfSkinSource::ListMenu:
		case SwfSkinSource::LootMenu:
			sourceWeight = 1.2;
			break;
		case SwfSkinSource::Generic:
			sourceWeight = 1.0;
			break;
		}

		std::unordered_map<std::uint16_t, std::optional<DecodedBitmap>> decodedCache;
		auto                                                            getBitmap = [&](std::uint16_t a_id) -> const DecodedBitmap* {
            if (const auto it = decodedCache.find(a_id); it != decodedCache.end()) {
                return it->second ? &(*it->second) : nullptr;
            }
            const auto rawIt = rawBitmaps.find(a_id);
            if (rawIt == rawBitmaps.end()) {
                return nullptr;
            }
            auto [ins, _] = decodedCache.emplace(a_id, DecodeSwfBitmap(rawIt->second, a_decoder));
            return ins->second ? &(*ins->second) : nullptr;
		};

		std::unordered_set<std::uint16_t> sampledBitmaps;

		auto classifyShape = [&](const ShapeColors& a_sc, const CxForm& a_cx, std::string_view a_path) {
			if (IsIgnoredClipName(a_path)) {
				return;
			}
			const double area = a_sc.width * a_sc.height;
			const bool   isSelection = ContainsCI(a_path, "select") || ContainsCI(a_path, "highlight");
			const bool   isBorder = ContainsCI(a_path, "divider") || ContainsCI(a_path, "seperator") || ContainsCI(a_path, "separator") ||
			                      ContainsCI(a_path, "border") || ContainsCI(a_path, "decor") ||
			                      (a_sc.width > 80.0 && a_sc.height <= 4.0) || (a_sc.height > 80.0 && a_sc.width <= 4.0);
			const bool isPanelBg = !isSelection && !isBorder &&
			                       (ContainsCI(a_path, "background") || ContainsCI(a_path, "info card") ||
			                        (a_path.empty() && area >= 35000.0));

			for (const auto bmpId : a_sc.bitmaps) {
				if (const auto* bmp = getBitmap(bmpId)) {
					sampledBitmaps.insert(bmpId);
					if (isSelection) {
						SampleBitmapColors(*bmp, false, sourceWeight * 1.2, a_out);
					} else {
						SampleBitmapColors(*bmp, isPanelBg || area >= 25000.0, sourceWeight, a_out);
					}
				}
			}

			for (const auto raw : a_sc.fills) {
				const auto c = ApplyCx(raw, a_cx);
				if (c.a < 15) {
					continue;
				}
				const auto rgb = c.ToRgb();
				if (IsFlashPlaceholderColor(rgb)) {
					continue;
				}
				const auto hsl = RgbToHsl(rgb);
				if (isSelection) {
					a_out.selections.push_back({ rgb, c.a, sourceWeight });
					if (hsl.s >= 0.16 && hsl.l >= 0.12 && hsl.l <= 0.88) {
						a_out.accents.push_back({ rgb, c.a, sourceWeight * 1.5 });
					}
				} else if (isBorder) {
					a_out.borders.push_back({ rgb, c.a, sourceWeight });
					if (hsl.s >= 0.16 && hsl.l >= 0.12 && hsl.l <= 0.88) {
						a_out.accents.push_back({ rgb, c.a, sourceWeight });
					}
				} else if (isPanelBg) {
					const double w = sourceWeight * std::clamp(area / 60000.0, 0.5, 4.0);
					a_out.surfaces.push_back({ rgb, c.a, w });
				} else if (hsl.s >= 0.18 && hsl.l >= 0.12 && hsl.l <= 0.88 && area >= 200.0) {
					a_out.accents.push_back({ rgb, c.a, sourceWeight * 0.8 });
				}
			}

			for (const auto raw : a_sc.strokes) {
				const auto c = ApplyCx(raw, a_cx);
				if (c.a < 15) {
					continue;
				}
				const auto rgb = c.ToRgb();
				if (IsFlashPlaceholderColor(rgb)) {
					continue;
				}
				a_out.borders.push_back({ rgb, c.a, sourceWeight * 0.9 });
				const auto hsl = RgbToHsl(rgb);
				if (hsl.s >= 0.16 && hsl.l >= 0.12 && hsl.l <= 0.88) {
					a_out.accents.push_back({ rgb, c.a, sourceWeight * 0.7 });
				}
			}
		};

		auto classifyText = [&](Rgba a_raw, const CxForm& a_cx, std::string_view a_path) {
			if (IsIgnoredClipName(a_path)) {
				return;
			}
			const auto c = ApplyCx(a_raw, a_cx);
			if (c.a < 64) {
				return;
			}
			const bool isMuted = ContainsCI(a_path, "search") || ContainsCI(a_path, "button") || ContainsCI(a_path, "label") || c.a < 220;
			if (isMuted) {
				a_out.mutedTexts.push_back({ c.ToRgb(), c.a, sourceWeight });
			} else {
				a_out.primaryTexts.push_back({ c.ToRgb(), c.a, sourceWeight });
			}
		};

		// Walk a sprite's first frame recursively (depth capped to prevent cycles).
		auto walkSprite = [&](auto&& self, std::uint16_t a_spriteId, int a_depth, const CxForm& a_parentCx, const std::string& a_prefix) -> void {
			if (a_depth > 5) {
				return;
			}
			const auto it = sprites.find(a_spriteId);
			if (it == sprites.end()) {
				return;
			}
			try {
				Bits sb(it->second);
				while (!sb.AtEnd()) {
					const auto    tc = sb.U16();
					const auto    tag = static_cast<std::uint16_t>(tc >> 6);
					std::uint32_t len = tc & 0x3Fu;
					if (len == 0x3Fu) {
						len = sb.U32();
					}
					const std::size_t start = sb.Pos();
					if (len > it->second.size() - start) {
						break;
					}
					const auto payload = it->second.subspan(start, len);
					sb.Seek(start + len);
					if (tag == 0 || tag == 1) {
						break;  // end of first frame
					}
					if (tag == 26 || tag == 70) {
						try {
							Bits       pb(payload);
							const auto f1 = pb.U8();
							const auto f2 = tag == 70 ? pb.U8() : std::uint8_t{ 0 };
							(void)pb.U16();  // depth
							if (tag == 70 && (f2 & 0x08u)) {
								(void)pb.CStr();  // className
							}
							const std::optional<std::uint16_t> cid = (f1 & 0x02u) ? std::optional<std::uint16_t>(pb.U16()) : std::nullopt;
							if (f1 & 0x04u) {
								pb.SkipMatrix();
							}
							const CxForm cx = (f1 & 0x08u) ? ReadCxForm(pb, true) : CxForm{};
							if (f1 & 0x10u) {
								(void)pb.U16();  // ratio
							}
							const std::string name = (f1 & 0x20u) ? pb.CStr() : std::string{};
							const CxForm      effCx = ComposeCx(a_parentCx, cx);
							if (effCx.mul[3] <= 0.05 && effCx.add[3] < 15.0) {
								continue;  // invisible clip (hit areas, hidden placeholders)
							}
							const std::string path = name.empty() ? a_prefix : (a_prefix.empty() ? name : a_prefix + "." + name);
							if (cid) {
								if (const auto sh = shapes.find(*cid); sh != shapes.end()) {
									classifyShape(sh->second, effCx, path);
								} else if (const auto tx = editTexts.find(*cid); tx != editTexts.end()) {
									classifyText(tx->second, effCx, path);
								} else if (sprites.contains(*cid)) {
									self(self, *cid, a_depth + 1, effCx, path);
								}
							}
						} catch (const Malformed&) {
						}
					}
				}
			} catch (const Malformed&) {
			}
		};

		static constexpr std::array<std::string_view, 11> kTargetExports{ {
			"inventorylists",
			"itemslistentry",
			"info card wide",
			"info card slim",
			"itemcard",
			"messagebox",
			"messageboxbutton",
			"configpanel",
			"listmenu",
			"itemlistentry",
			"lootmenu",
		} };

		bool walkedAny = false;
		for (const auto target : kTargetExports) {
			if (const auto it = exports.find(std::string(target)); it != exports.end()) {
				walkedAny = true;
				walkSprite(walkSprite, it->second, 0, CxForm{}, std::string(target));
			}
		}

		// Fallback for minimal / custom SWFs without standard SkyUI exports: inspect shapes and texts directly.
		if (!walkedAny) {
			for (const auto& [id, sc] : shapes) {
				classifyShape(sc, CxForm{}, "");
			}
			for (const auto& [id, tc] : editTexts) {
				classifyText(tc, CxForm{}, "");
			}
		}

		// Never scan unvisited bitmaps in ItemCard or BottomBar — those hold Skyrim's red/blue/green Health,
		// Magicka, Stamina and Enchantment Charge meter bars, which are RPG stat colours rather than UI skin chrome.

		// ItemCard edit text fields also reliably report primary vs muted label text colors even inside nested frames.
		if (a_source == SwfSkinSource::ItemCard && !editTexts.empty()) {
			for (const auto& [id, tc] : editTexts) {
				if (tc.a < 180) {
					continue;
				}
				const double l = RelativeLuminance(tc.ToRgb());
				// Bright or dark crisp text vs mid-tone label text (e.g. #ffffff vs #999999).
				if (l > 0.72 || l < 0.08) {
					a_out.primaryTexts.push_back({ tc.ToRgb(), tc.a, sourceWeight * 0.25 });
				} else {
					a_out.mutedTexts.push_back({ tc.ToRgb(), tc.a, sourceWeight * 0.25 });
				}
			}
		}

		const std::size_t after = a_out.surfaces.size() + a_out.borders.size() + a_out.selections.size() + a_out.primaryTexts.size() +
		                          a_out.mutedTexts.size() + a_out.accents.size();
		return after - before;
	}

	SkinTheme BuildSkinTheme(const SkinSamples& a_samples)
	{
		SkinTheme theme;
		if (a_samples.Empty()) {
			return theme;
		}

		const auto surfAvg = DominantSurfaceAverage(a_samples.surfaces);
		const auto borderAvg = WeightedAverage(a_samples.borders);
		const auto textAvg = WeightedAverage(a_samples.primaryTexts);
		const auto mutedAvg = WeightedAverage(a_samples.mutedTexts);
		const auto domAccent = DominantAccentHsl(a_samples.accents);

		// Determine light vs dark theme from panel background vs primary text luminance.
		const Rgb    rawBg = surfAvg ? surfAvg->first : Rgb{ 6, 6, 6 };
		const double rawBgAlpha = surfAvg ? surfAvg->second : 0.94;
		const Rgb    rawText = textAvg ? textAvg->first : Rgb{ 225, 225, 225 };
		const double bgLum = RelativeLuminance(rawBg);
		const double textLum = RelativeLuminance(rawText);

		// Light theme (e.g. Dear Diary parchment): light surface and clearly darker text.
		const bool isLight = (bgLum > 0.42) && (!textAvg || textLum < bgLum - 0.20);
		theme.adapted = true;
		theme.isLight = isLight;

		// Preserve the skin's actual panel background color faithfully: neutral black panels (like Nordic UI or
		// vanilla SkyUI) stay true neutral black; genuinely tinted panels (like Dragonborn UI's warm dark umber,
		// Dear Diary parchment, or Edge UI slate) keep their sampled hue and saturation.
		auto bgHsl = RgbToHsl(rawBg);
		bgHsl.s = std::min(bgHsl.s, isLight ? 0.34 : 0.28);

		if (isLight) {
			const double baseL = std::clamp(bgHsl.l, 0.85, 0.94);
			theme.bgRgb = HslToRgb({ bgHsl.h, bgHsl.s, baseL });
			theme.bg1Rgb = HslToRgb({ bgHsl.h, std::min(bgHsl.s + 0.03, 0.38), std::max(0.76, baseL - 0.04) });
			theme.bg2Rgb = HslToRgb({ bgHsl.h, std::min(bgHsl.s + 0.05, 0.40), std::max(0.70, baseL - 0.085) });
			theme.bg3Rgb = HslToRgb({ bgHsl.h, std::min(bgHsl.s + 0.06, 0.42), std::max(0.64, baseL - 0.135) });
		} else {
			const double baseL = std::clamp(bgHsl.l, 0.0, 0.12);
			theme.bgRgb = HslToRgb({ bgHsl.h, bgHsl.s, baseL });
			theme.bg1Rgb = HslToRgb({ bgHsl.h, bgHsl.s, baseL + 0.04 });
			theme.bg2Rgb = HslToRgb({ bgHsl.h, bgHsl.s > 0.04 ? std::min(bgHsl.s + 0.02, 0.28) : 0.0, baseL + 0.085 });
			theme.bg3Rgb = HslToRgb({ bgHsl.h, bgHsl.s > 0.04 ? std::min(bgHsl.s + 0.03, 0.30) : 0.0, baseL + 0.14 });
		}

		// Borders / hairlines: adopt border hue if chromatic, else surface hue; keep crisp but quiet.
		auto lineHsl = borderAvg ? RgbToHsl(borderAvg->first) : bgHsl;
		if (lineHsl.s < 0.05) {
			lineHsl.h = bgHsl.h;
			lineHsl.s = bgHsl.s * 0.85;
		} else {
			lineHsl.s = std::min(lineHsl.s, 0.36);
		}
		if (isLight) {
			lineHsl.l = std::clamp(lineHsl.l, 0.46, 0.62);
			theme.lineRgb = EnforceContrast(HslToRgb(lineHsl), theme.bg2Rgb, theme.bgRgb, 1.8, false);
		} else {
			lineHsl.l = std::clamp(lineHsl.l, 0.22, 0.34);
			theme.lineRgb = EnforceContrast(HslToRgb(lineHsl), theme.bg2Rgb, theme.bgRgb, 1.7, true);
		}

		// Text hierarchy: keep the skin's warmth/coolness while enforcing WCAG contrast on bg and bg2.
		auto textHsl = textAvg ? RgbToHsl(textAvg->first) : bgHsl;
		if (textHsl.s < 0.04) {
			textHsl.h = bgHsl.h;
			textHsl.s = bgHsl.s * 0.35;
		} else {
			textHsl.s = std::min(textHsl.s, 0.32);
		}
		if (isLight) {
			const Rgb seedText = HslToRgb({ textHsl.h, textHsl.s, std::min(textHsl.l, 0.20) });
			theme.textRgb = EnforceContrast(seedText, theme.bgRgb, theme.bg2Rgb, 7.5, false);

			auto mHsl = mutedAvg ? RgbToHsl(mutedAvg->first) : textHsl;
			if (mHsl.s < 0.04) {
				mHsl.h = textHsl.h;
				mHsl.s = textHsl.s * 0.8;
			} else {
				mHsl.s = std::min(mHsl.s, 0.32);
			}
			const Rgb seedMuted = HslToRgb({ mHsl.h, mHsl.s, std::clamp(mHsl.l, 0.30, 0.42) });
			theme.mutedRgb = EnforceContrast(seedMuted, theme.bgRgb, theme.bg2Rgb, 4.6, false);

			const Rgb seedDim = HslToRgb({ mHsl.h, mHsl.s * 0.8, 0.50 });
			theme.dimRgb = EnforceContrast(seedDim, theme.bgRgb, theme.bg1Rgb, 3.0, false);
		} else {
			const Rgb seedText = HslToRgb({ textHsl.h, textHsl.s, std::clamp(textHsl.l, 0.82, 0.90) });
			theme.textRgb = EnforceContrast(seedText, theme.bgRgb, theme.bg2Rgb, 7.5, true);

			auto mHsl = mutedAvg ? RgbToHsl(mutedAvg->first) : textHsl;
			if (mHsl.s < 0.04) {
				mHsl.h = bgHsl.h;
				mHsl.s = bgHsl.s * 0.5;
			} else {
				mHsl.s = std::min(mHsl.s, 0.28);
			}
			const Rgb seedMuted = HslToRgb({ mHsl.h, mHsl.s, std::clamp(mHsl.l, 0.58, 0.68) });
			theme.mutedRgb = EnforceContrast(seedMuted, theme.bgRgb, theme.bg2Rgb, 4.6, true);

			const Rgb seedDim = HslToRgb({ mHsl.h, mHsl.s * 0.8, 0.46 });
			theme.dimRgb = EnforceContrast(seedDim, theme.bgRgb, theme.bg1Rgb, 3.0, true);
		}

		// Accent: adopt dominant chromatic accent when present in menu chrome (e.g. gold/bronze borders or colored
		// selection bars), otherwise crisp pure white (dark neutral theme) or deep ink (light theme).
		if (domAccent && domAccent->s >= 0.15) {
			const double accentSat = std::clamp(domAccent->s * 0.9, 0.26, 0.58);
			const double seedL = isLight ? std::clamp(domAccent->l, 0.20, 0.32) : std::clamp(domAccent->l, 0.72, 0.86);
			theme.accentRgb = EnforceContrast(HslToRgb({ domAccent->h, accentSat, seedL }), theme.bgRgb, theme.bg2Rgb, 6.5, !isLight);
		} else {
			theme.accentRgb = isLight ? EnforceContrast(HslToRgb({ bgHsl.h, bgHsl.s * 0.5, 0.12 }), theme.bgRgb, theme.bg2Rgb, 8.0, false)
			                          : (bgHsl.s < 0.04 ? Rgb{ 255, 255, 255 }
			                                            : EnforceContrast(HslToRgb({ bgHsl.h, bgHsl.s * 0.25, 0.96 }), theme.bgRgb, theme.bg2Rgb, 9.0, true));
		}

		// Text & chrome placed ON TOP of --accent (primary button fill & selection).
		const Rgb darkInk = HslToRgb({ bgHsl.h, std::min(bgHsl.s, 0.25), 0.06 });
		const Rgb lightPaper = HslToRgb({ bgHsl.h, std::min(bgHsl.s, 0.20), 0.96 });
		const bool darkOnAccent = ContrastRatio(darkInk, theme.accentRgb) >= ContrastRatio(lightPaper, theme.accentRgb);
		theme.onAccentRgb = EnforceContrast(darkOnAccent ? darkInk : lightPaper, theme.accentRgb, theme.accentRgb, 7.0, !darkOnAccent);
		theme.onAccentMutedRgb = BlendRgb(theme.onAccentRgb, theme.accentRgb, 0.28);
		theme.onAccentLineRgb = BlendRgb(theme.onAccentRgb, theme.accentRgb, 0.55);

		// Status text stays on the row through hover (bg2) and selection (bg3).
		// The panel and selected row bound the full range of surface luminances.
		if (isLight) {
			theme.warnRgb = EnforceContrast({ 148, 92, 10 }, theme.bgRgb, theme.bg3Rgb, 4.5, false);
			theme.errRgb = EnforceContrast({ 172, 42, 30 }, theme.bgRgb, theme.bg3Rgb, 4.5, false);
		} else {
			theme.warnRgb = EnforceContrast({ 224, 176, 74 }, theme.bgRgb, theme.bg3Rgb, 4.5, true);
			theme.errRgb = EnforceContrast({ 217, 99, 76 }, theme.bgRgb, theme.bg3Rgb, 4.5, true);
		}

		// Panel opacity stays within [0.90, 0.96] so text stays crisp over snow, fire, and daylight.
		const double bgAlpha = std::clamp(rawBgAlpha, 0.90, 0.96);
		theme.bg = FormatRgba(theme.bgRgb, bgAlpha);
		theme.bg1 = FormatHex(theme.bg1Rgb);
		theme.bg2 = FormatHex(theme.bg2Rgb);
		theme.bg3 = FormatHex(theme.bg3Rgb);
		theme.line = FormatHex(theme.lineRgb);
		theme.text = FormatHex(theme.textRgb);
		theme.muted = FormatHex(theme.mutedRgb);
		theme.dim = FormatHex(theme.dimRgb);
		theme.accent = FormatHex(theme.accentRgb);
		theme.onAccent = FormatHex(theme.onAccentRgb);
		theme.onAccentMuted = FormatHex(theme.onAccentMutedRgb);
		theme.onAccentLine = FormatHex(theme.onAccentLineRgb);
		theme.warn = FormatHex(theme.warnRgb);
		theme.err = FormatHex(theme.errRgb);
		theme.scrim = isLight ? "rgba(18, 14, 10, 0.42)" : "rgba(0, 0, 0, 0.45)";
		theme.summary = std::format("{}, bg={} ({:.0f}%), line={}, text={}, accent={}", isLight ? "light" : "dark", FormatHex(theme.bgRgb),
			bgAlpha * 100.0, theme.line, theme.text, theme.accent);
		return theme;
	}
}
