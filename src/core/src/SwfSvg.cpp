#include "dova/core/SwfSvg.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <format>
#include <map>
#include <unordered_map>
#include <utility>
#include <variant>

#include "dova/core/FormRef.h"

namespace dova::core
{
	namespace
	{
		// Read past the end of a tag, or a value no icon SWF can have: the definition or tag being read is dropped.
		struct Malformed
		{
			const char* what;
		};

		constexpr std::size_t kMaxNesting = 16;        // sprite in sprite in ...
		constexpr std::size_t kMaxPlacements = 20000;  // characters drawn for one frame (a sprite placing itself 100 x 16 deep)
		constexpr std::size_t kMaxOutput = 1 << 20;    // SVG bytes for one frame
		constexpr std::size_t kMaxEdges = 1 << 19;     // edges in one shape
		constexpr std::size_t kMaxSpriteFrames = 240;  // frames of one animated sprite kept (10 s at 24 fps)

		// SWF's bit stream: little-endian bytes, bit fields MSB first.
		class Bits
		{
		public:
			explicit Bits(std::span<const std::uint8_t> a_data) noexcept : _d(a_data) {}

			[[nodiscard]] bool AtEnd() const noexcept { return _p >= _d.size(); }
			[[nodiscard]] std::size_t Left() const noexcept { return _p < _d.size() ? _d.size() - _p : 0; }

			void Align() noexcept
			{
				if (_bit) {
					_bit = 0;
					++_p;
				}
			}

			std::uint32_t UB(unsigned a_n)
			{
				std::uint64_t v = 0;
				while (a_n > 0) {
					if (_p >= _d.size()) {
						throw Malformed{ "read past the end" };
					}
					const unsigned avail = 8 - _bit;
					const unsigned take = std::min(avail, a_n);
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

			double FB(unsigned a_n) { return SB(a_n) / 65536.0; }

			std::uint8_t U8()
			{
				Align();
				if (_p >= _d.size()) {
					throw Malformed{ "read past the end" };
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

			std::int16_t S16() { return static_cast<std::int16_t>(U16()); }

			// Null-terminated; a missing terminator ends at the end of the tag.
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

			[[nodiscard]] std::size_t Pos() const noexcept { return _p; }

		private:
			std::span<const std::uint8_t> _d;
			std::size_t                   _p{ 0 };
			unsigned                      _bit{ 0 };
		};

		using Rgba = std::array<std::uint8_t, 4>;

		// x' = a x + c y + tx, y' = b x + d y + ty (twips).
		struct Matrix
		{
			double a{ 1 }, b{ 0 }, c{ 0 }, d{ 1 }, tx{ 0 }, ty{ 0 };
		};

		Matrix Mul(const Matrix& p, const Matrix& k)  // p after k
		{
			return { p.a * k.a + p.c * k.b, p.b * k.a + p.d * k.b, p.a * k.c + p.c * k.d, p.b * k.c + p.d * k.d,
				p.a * k.tx + p.c * k.ty + p.tx, p.b * k.tx + p.d * k.ty + p.ty };
		}

		struct CxForm
		{
			std::array<double, 4> mul{ 1, 1, 1, 1 };
			std::array<double, 4> add{ 0, 0, 0, 0 };
		};

		CxForm Cat(const CxForm& p, const CxForm& k)  // p after k
		{
			CxForm out;
			for (std::size_t i = 0; i < 4; ++i) {
				out.mul[i] = p.mul[i] * k.mul[i];
				out.add[i] = p.mul[i] * k.add[i] + p.add[i];
			}
			return out;
		}

		Rgba Apply(Rgba a_color, const CxForm& a_cx, std::optional<std::uint32_t> a_tint)
		{
			Rgba out;
			for (std::size_t i = 0; i < 4; ++i) {
				out[i] = static_cast<std::uint8_t>(std::clamp(a_color[i] * a_cx.mul[i] + a_cx.add[i], 0.0, 255.0));
			}
			if (a_tint) {  // SkyUI: RGB replaced, alpha kept
				out[0] = static_cast<std::uint8_t>((*a_tint >> 16) & 0xFF);
				out[1] = static_cast<std::uint8_t>((*a_tint >> 8) & 0xFF);
				out[2] = static_cast<std::uint8_t>(*a_tint & 0xFF);
			}
			return out;
		}

		struct Rect
		{
			std::int32_t xmin{ 0 }, xmax{ 0 }, ymin{ 0 }, ymax{ 0 };
		};

		Rect ReadRect(Bits& b)
		{
			b.Align();
			const auto n = b.UB(5);
			Rect r;
			r.xmin = b.SB(n);
			r.xmax = b.SB(n);
			r.ymin = b.SB(n);
			r.ymax = b.SB(n);
			b.Align();
			return r;
		}

		Matrix ReadMatrix(Bits& b)
		{
			b.Align();
			Matrix m;
			if (b.UB(1)) {
				const auto n = b.UB(5);
				m.a = b.FB(n);
				m.d = b.FB(n);
			}
			if (b.UB(1)) {
				const auto n = b.UB(5);
				m.b = b.FB(n);
				m.c = b.FB(n);
			}
			const auto n = b.UB(5);
			m.tx = b.SB(n);
			m.ty = b.SB(n);
			b.Align();
			return m;
		}

		CxForm ReadCxForm(Bits& b, bool a_alpha)
		{
			b.Align();
			const bool hasAdd = b.UB(1) != 0;
			const bool hasMul = b.UB(1) != 0;
			const auto n = b.UB(4);
			const std::size_t count = a_alpha ? 4 : 3;
			CxForm cx;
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

		Rgba ReadColor(Bits& b, bool a_alpha)
		{
			Rgba c{ 0, 0, 0, 255 };
			c[0] = b.U8();
			c[1] = b.U8();
			c[2] = b.U8();
			if (a_alpha) {
				c[3] = b.U8();
			}
			return c;
		}

		// ---- Shapes ---------------------------------------------------------------------------------------------

		struct Fill
		{
			enum class Kind
			{
				Solid,
				Linear,
				Radial,
				Bitmap,
			};
			Kind                                           kind{ Kind::Solid };
			Rgba                                           color{ 0, 0, 0, 255 };
			Matrix                                         matrix;
			std::vector<std::pair<std::uint8_t, Rgba>>     stops;
			std::uint8_t                                   spread{ 0 };
			double                                         focal{ 0 };
			bool                                           noBitmap{ false };  // bitmap id 0xFFFF: draws nothing
		};

		struct Line
		{
			std::uint16_t       width{ 0 };
			Rgba                color{ 0, 0, 0, 255 };
			std::optional<Fill> fill;
			std::uint8_t        cap{ 0 };   // 0 round, 1 none, 2 square
			std::uint8_t        join{ 0 };  // 0 round, 1 bevel, 2 miter
		};

		struct Point
		{
			std::int32_t x{ 0 }, y{ 0 };
			bool         operator==(const Point&) const = default;
		};

		struct Edge
		{
			Point from;
			Point control;
			Point to;
			bool  curved{ false };
		};

		using Contour = std::vector<Edge>;

		struct StyledPath
		{
			std::size_t          style{ 0 };  // index into the layer's fills or lines
			std::vector<Contour> contours;
		};

		struct Layer
		{
			std::vector<Fill>       fills;
			std::vector<Line>       lines;
			std::vector<StyledPath> filled;
			std::vector<StyledPath> stroked;
		};

		struct Shape
		{
			std::vector<Layer> layers;
			std::string        error;  // malformed: frames that place it fail
		};

		Fill ReadFill(Bits& b, int a_ver)
		{
			Fill f;
			const auto type = b.U8();
			if (type == 0x00) {
				f.color = ReadColor(b, a_ver >= 3);
				return f;
			}
			if (type == 0x10 || type == 0x12 || type == 0x13) {
				f.kind = type == 0x10 ? Fill::Kind::Linear : Fill::Kind::Radial;
				f.matrix = ReadMatrix(b);
				b.Align();
				f.spread = static_cast<std::uint8_t>(b.UB(2));
				b.UB(2);  // interpolation (linear RGB): drawn as sRGB
				const auto n = b.UB(4);
				for (std::uint32_t i = 0; i < n; ++i) {
					const auto ratio = b.U8();
					f.stops.emplace_back(ratio, ReadColor(b, a_ver >= 3));
				}
				if (type == 0x13) {
					f.focal = std::clamp(b.S16() / 256.0, -1.0, 1.0);
				}
				return f;
			}
			if (type >= 0x40 && type <= 0x43) {
				f.kind = Fill::Kind::Bitmap;
				f.noBitmap = b.U16() == 0xFFFF;
				f.matrix = ReadMatrix(b);
				return f;
			}
			throw Malformed{ "unknown fill type" };
		}

		std::vector<Fill> ReadFills(Bits& b, int a_ver)
		{
			std::size_t n = b.U8();
			if (n == 0xFF && a_ver >= 2) {
				n = b.U16();
			}
			std::vector<Fill> out;
			for (std::size_t i = 0; i < n; ++i) {
				out.push_back(ReadFill(b, a_ver));
			}
			return out;
		}

		std::vector<Line> ReadLines(Bits& b, int a_ver)
		{
			std::size_t n = b.U8();
			if (n == 0xFF) {
				n = b.U16();
			}
			std::vector<Line> out;
			for (std::size_t i = 0; i < n; ++i) {
				Line l;
				l.width = b.U16();
				if (a_ver == 4) {
					b.Align();
					l.cap = static_cast<std::uint8_t>(b.UB(2));
					l.join = static_cast<std::uint8_t>(b.UB(2));
					const bool hasFill = b.UB(1) != 0;
					b.UB(3);  // no h / v scale, pixel hinting
					b.UB(5);  // reserved
					b.UB(1);  // no close
					b.UB(2);  // end cap: the start cap stands for both
					if (l.join == 2) {
						b.U16();  // miter limit
					}
					if (hasFill) {
						l.fill = ReadFill(b, a_ver);
						l.color = l.fill->color;
					} else {
						l.color = ReadColor(b, true);
					}
				} else {
					l.color = ReadColor(b, a_ver >= 3);
				}
				out.push_back(std::move(l));
			}
			return out;
		}

		std::uint64_t Key(Point p) noexcept
		{
			return (static_cast<std::uint64_t>(static_cast<std::uint32_t>(p.x)) << 32) | static_cast<std::uint32_t>(p.y);
		}

		// Joins one style's edges into contours, end to start. Linear in the edge count, whatever the input.
		std::vector<Contour> Stitch(const std::vector<Edge>& a_edges)
		{
			struct Starts
			{
				std::vector<std::uint32_t> ids;
				std::size_t                next{ 0 };
			};
			std::unordered_map<std::uint64_t, Starts> byStart;
			byStart.reserve(a_edges.size());
			for (std::uint32_t i = 0; i < a_edges.size(); ++i) {
				byStart[Key(a_edges[i].from)].ids.push_back(i);
			}
			std::vector<bool>    used(a_edges.size(), false);
			std::vector<Contour> out;
			for (std::uint32_t i = 0; i < a_edges.size(); ++i) {
				if (used[i]) {
					continue;
				}
				used[i] = true;
				Contour c{ a_edges[i] };
				const auto start = a_edges[i].from;
				auto       end = a_edges[i].to;
				while (!(end == start)) {
					const auto it = byStart.find(Key(end));
					if (it == byStart.end()) {
						break;
					}
					auto& s = it->second;
					while (s.next < s.ids.size() && used[s.ids[s.next]]) {
						++s.next;
					}
					if (s.next == s.ids.size()) {
						break;
					}
					const auto j = s.ids[s.next++];
					used[j] = true;
					c.push_back(a_edges[j]);
					end = a_edges[j].to;
				}
				out.push_back(std::move(c));
			}
			return out;
		}

		struct LayerEdges
		{
			std::map<std::uint32_t, std::vector<Edge>> fills;
			std::map<std::uint32_t, std::vector<Edge>> lines;
		};

		void Finish(Layer& a_layer, LayerEdges& a_edges)
		{
			for (auto& [style, edges] : a_edges.fills) {
				a_layer.filled.push_back({ style - 1, Stitch(edges) });
			}
			for (auto& [style, edges] : a_edges.lines) {
				a_layer.stroked.push_back({ style - 1, Stitch(edges) });
			}
			a_edges = {};
		}

		Shape ParseShape(std::span<const std::uint8_t> a_data, int a_ver)
		{
			Shape shape;
			Bits  b(a_data);
			b.U16();  // id
			ReadRect(b);
			if (a_ver == 4) {
				ReadRect(b);  // edge bounds
				b.U8();       // flags
			}
			Layer layer;
			layer.fills = ReadFills(b, a_ver);
			layer.lines = ReadLines(b, a_ver);
			b.Align();
			auto       fillBits = b.UB(4);
			auto       lineBits = b.UB(4);
			LayerEdges edges;
			Point       at;
			std::uint32_t f0 = 0, f1 = 0, ln = 0;
			std::size_t   count = 0;
			for (;;) {
				if (b.UB(1) == 0) {
					const auto flags = b.UB(5);
					if (flags == 0) {
						break;  // end of shape
					}
					if (flags & 1) {
						const auto n = b.UB(5);
						at.x = b.SB(n);
						at.y = b.SB(n);
					}
					std::optional<std::uint32_t> newF0, newF1, newLn;
					if (flags & 2) {
						newF0 = b.UB(fillBits);
					}
					if (flags & 4) {
						newF1 = b.UB(fillBits);
					}
					if (flags & 8) {
						newLn = b.UB(lineBits);
					}
					if (flags & 16) {
						// New style arrays start a layer drawn over the last; the indices in this record are into the new
						// arrays, and the ones it leaves out reset.
						Finish(layer, edges);
						shape.layers.push_back(std::move(layer));
						layer = {};
						layer.fills = ReadFills(b, a_ver);
						layer.lines = ReadLines(b, a_ver);
						b.Align();
						fillBits = b.UB(4);
						lineBits = b.UB(4);
						f0 = f1 = ln = 0;
					}
					f0 = newF0.value_or(f0);
					f1 = newF1.value_or(f1);
					ln = newLn.value_or(ln);
					continue;
				}
				Edge e;
				e.from = at;
				const bool straight = b.UB(1) != 0;
				const auto n = b.UB(4) + 2;
				const auto add = [](std::int32_t a_v, std::int32_t a_d) {
					return static_cast<std::int32_t>(static_cast<std::uint32_t>(a_v) + static_cast<std::uint32_t>(a_d));
				};
				if (straight) {
					std::int32_t dx = 0, dy = 0;
					if (b.UB(1)) {
						dx = b.SB(n);
						dy = b.SB(n);
					} else if (b.UB(1)) {
						dy = b.SB(n);
					} else {
						dx = b.SB(n);
					}
					e.to = { add(at.x, dx), add(at.y, dy) };
				} else {
					e.curved = true;
					e.control = { add(at.x, b.SB(n)), add(at.y, b.SB(n)) };
					e.to = { add(e.control.x, b.SB(n)), add(e.control.y, b.SB(n)) };
				}
				at = e.to;
				if (++count > kMaxEdges) {
					throw Malformed{ "too many edges" };
				}
				if (f1) {
					edges.fills[f1].push_back(e);
				}
				if (f0) {  // fill style 0 is on the left: its edges run the other way
					edges.fills[f0].push_back({ e.to, e.control, e.from, e.curved });
				}
				if (ln) {
					edges.lines[ln].push_back(e);
				}
			}
			Finish(layer, edges);
			shape.layers.push_back(std::move(layer));
			return shape;
		}

		// ---- Timelines ------------------------------------------------------------------------------------------

		struct Place
		{
			std::uint16_t                id{ 0 };
			Matrix                       matrix;
			std::optional<CxForm>        cx;
			std::optional<std::uint16_t> clipDepth;
		};

		using DisplayList = std::map<std::uint16_t, Place>;

		bool SamePlace(const Place& a_a, const Place& a_b)
		{
			const auto& m = a_a.matrix;
			const auto& n = a_b.matrix;
			const bool  sameCx = a_a.cx.has_value() == a_b.cx.has_value() &&
			                    (!a_a.cx || (a_a.cx->mul == a_b.cx->mul && a_a.cx->add == a_b.cx->add));
			return a_a.id == a_b.id && a_a.clipDepth == a_b.clipDepth && sameCx && m.a == n.a && m.b == n.b && m.c == n.c && m.d == n.d &&
			       m.tx == n.tx && m.ty == n.ty;
		}

		bool SameList(const DisplayList& a_a, const DisplayList& a_b)
		{
			return a_a.size() == a_b.size() && std::ranges::equal(a_a, a_b, [](const auto& x, const auto& y) { return x.first == y.first && SamePlace(x.second, y.second); });
		}

		struct Tag
		{
			std::uint16_t                 code{ 0 };
			std::span<const std::uint8_t> data;
		};

		std::vector<Tag> ReadTags(std::span<const std::uint8_t> a_data, std::size_t a_pos)
		{
			std::vector<Tag> tags;
			while (a_pos + 2 <= a_data.size()) {
				const std::uint16_t head = static_cast<std::uint16_t>(a_data[a_pos] | (a_data[a_pos + 1] << 8));
				a_pos += 2;
				const auto code = static_cast<std::uint16_t>(head >> 6);
				std::size_t length = head & 0x3F;
				if (length == 0x3F) {
					if (a_pos + 4 > a_data.size()) {
						break;
					}
					length = static_cast<std::size_t>(a_data[a_pos]) | (static_cast<std::size_t>(a_data[a_pos + 1]) << 8) |
					         (static_cast<std::size_t>(a_data[a_pos + 2]) << 16) | (static_cast<std::size_t>(a_data[a_pos + 3]) << 24);
					a_pos += 4;
				}
				length = std::min(length, a_data.size() - a_pos);  // a truncated last tag keeps what is there
				tags.push_back({ code, a_data.subspan(a_pos, length) });
				a_pos += length;
				if (code == 0) {
					break;
				}
			}
			return tags;
		}

		enum TagCode : std::uint16_t
		{
			kEnd = 0,
			kShowFrame = 1,
			kDefineShape = 2,
			kPlaceObject = 4,
			kRemoveObject = 5,
			kDefineBits = 6,
			kDefineButton = 7,
			kDefineText = 11,
			kDoAction = 12,
			kDefineBitsLossless = 20,
			kDefineBitsJPEG2 = 21,
			kDefineShape2 = 22,
			kPlaceObject2 = 26,
			kRemoveObject2 = 28,
			kDefineShape3 = 32,
			kDefineText2 = 33,
			kDefineButton2 = 34,
			kDefineBitsJPEG3 = 35,
			kDefineBitsLossless2 = 36,
			kDefineEditText = 37,
			kDefineSprite = 39,
			kExportAssets = 56,
			kFrameLabel = 43,
			kDefineMorphShape = 46,
			kPlaceObject3 = 70,
			kDefineShape4 = 83,
			kDefineMorphShape2 = 84,
			kDefineBitsJPEG4 = 90,
		};

		void ApplyPlace(DisplayList& a_list, const Tag& a_tag)
		{
			Bits b(a_tag.data);
			if (a_tag.code == kPlaceObject) {
				Place p;
				p.id = b.U16();
				const auto depth = b.U16();
				p.matrix = ReadMatrix(b);
				if (!b.AtEnd()) {
					p.cx = ReadCxForm(b, false);
				}
				a_list[depth] = p;
				return;
			}
			const auto flags = b.U8();
			const auto flags2 = a_tag.code == kPlaceObject3 ? b.U8() : std::uint8_t{ 0 };
			const auto depth = b.U16();
			if (a_tag.code == kPlaceObject3 && ((flags2 & 8) || ((flags2 & 16) && (flags & 2)))) {
				b.CStr();  // class name
			}
			std::optional<std::uint16_t> id;
			std::optional<Matrix>        matrix;
			std::optional<CxForm>        cx;
			std::optional<std::uint16_t> clip;
			if (flags & 2) {
				id = b.U16();
			}
			if (flags & 4) {
				matrix = ReadMatrix(b);
			}
			if (flags & 8) {
				cx = ReadCxForm(b, true);
			}
			if (flags & 16) {
				b.U16();  // ratio (morphs)
			}
			if (flags & 32) {
				b.CStr();  // instance name
			}
			if (flags & 64) {
				clip = b.U16();
			}
			const bool move = (flags & 1) != 0;
			auto       it = a_list.find(depth);
			if (!move || it == a_list.end()) {
				if (!id) {
					return;  // nothing to place
				}
				it = a_list.insert_or_assign(depth, Place{}).first;
			}
			// A move keeps what it does not set; a move with a character swaps the character in place.
			auto& p = it->second;
			if (id) {
				p.id = *id;
			}
			if (matrix) {
				p.matrix = *matrix;
			}
			if (cx) {
				p.cx = *cx;
			}
			if (clip) {
				p.clipDepth = *clip;
			}
		}

		// Runs a timeline's control tags. `a_frame(labels, list)` sees each frame as it shows; a timeline that ends without
		// ShowFrame still shows what it placed. Returns false to stop early.
		template <class F>
		void RunTimeline(const std::vector<Tag>& a_tags, F&& a_frame)
		{
			DisplayList              list;
			std::vector<std::string> labels;
			bool                     pending = false;
			for (const auto& tag : a_tags) {
				try {
					switch (tag.code) {
					case kPlaceObject:
					case kPlaceObject2:
					case kPlaceObject3:
						ApplyPlace(list, tag);
						pending = true;
						break;
					case kRemoveObject:
						{
							Bits b(tag.data);
							b.U16();
							list.erase(b.U16());
							pending = true;
						}
						break;
					case kRemoveObject2:
						{
							Bits b(tag.data);
							list.erase(b.U16());
							pending = true;
						}
						break;
					case kFrameLabel:
						{
							Bits b(tag.data);
							labels.push_back(b.CStr());
							pending = true;
						}
						break;
					case kShowFrame:
						if (!a_frame(labels, list)) {
							return;
						}
						labels.clear();
						pending = false;
						break;
					default:
						break;
					}
				} catch (const Malformed&) {
					// A broken control tag changes nothing.
				}
			}
			if (pending) {
				a_frame(labels, list);
			}
		}

		std::string Trim(std::string_view a_text)
		{
			const auto space = [](char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == '\0'; };
			while (!a_text.empty() && space(a_text.front())) {
				a_text.remove_prefix(1);
			}
			while (!a_text.empty() && space(a_text.back())) {
				a_text.remove_suffix(1);
			}
			return std::string(a_text);
		}

		// A sprite's timeline. Flash keeps playing a sprite placed on a stopped root frame unless the sprite stops itself, so
		// a sprite with more than one frame and no stop() on its first animates (SkyUI shows it that way too).
		struct SpriteDef
		{
			DisplayList              first;   // what a still picture of it shows
			std::vector<DisplayList> frames;  // every frame, at most kMaxSpriteFrames, up to the frame that stops it
			bool                     loops{ false };  // plays frames over and over; false: once, then holds the last
			[[nodiscard]] bool       Animated() const noexcept { return frames.size() > 1; }
		};

		// An action list (DoAction) with ActionStop (0x07) in it. Records: a code byte, then a U16 length and that many
		// bytes when the code is 0x80 or more; 0x00 ends the list.
		bool HasStop(std::span<const std::uint8_t> a_actions)
		{
			std::size_t pos = 0;
			while (pos < a_actions.size()) {
				const auto code = a_actions[pos++];
				if (code == 0x00) {
					return false;
				}
				if (code == 0x07) {
					return true;
				}
				if (code >= 0x80) {
					if (pos + 2 > a_actions.size()) {
						return false;
					}
					pos += 2 + (static_cast<std::size_t>(a_actions[pos]) | (static_cast<std::size_t>(a_actions[pos + 1]) << 8));
				}
			}
			return false;
		}

		struct Unsupported
		{
			std::string what;
		};

		using Character = std::variant<Shape, SpriteDef, Unsupported>;
	}

	struct SwfMovie::Impl
	{
		Rect                                               stage;
		std::unordered_map<std::uint16_t, Character>       characters;
		std::vector<std::pair<std::string, DisplayList>>   frames;  // labelled root frames, timeline order
		double                                             fps{ 24.0 };  // the movie's frame rate: animated sprites' clock
		std::vector<std::pair<std::string, std::uint16_t>> exports;  // ExportAssets: name -> character id, file order
		std::unordered_map<std::uint16_t, std::vector<std::uint8_t>> timelines;  // exported sprites' tag streams (SymbolFrameSvg)
	};

	namespace
	{
		void Define(SwfMovie::Impl& a_movie, const Tag& a_tag)
		{
			if (a_tag.data.size() < 2) {
				return;
			}
			const auto id = static_cast<std::uint16_t>(a_tag.data[0] | (a_tag.data[1] << 8));
			const auto unsupported = [&](const char* a_what) { a_movie.characters.insert_or_assign(id, Unsupported{ a_what }); };
			switch (a_tag.code) {
			case kDefineShape:
			case kDefineShape2:
			case kDefineShape3:
			case kDefineShape4:
				{
					const int ver = a_tag.code == kDefineShape ? 1 : a_tag.code == kDefineShape2 ? 2 : a_tag.code == kDefineShape3 ? 3 : 4;
					Shape     shape;
					try {
						shape = ParseShape(a_tag.data, ver);
					} catch (const Malformed& e) {
						shape = {};
						shape.error = std::format("shape {}: {}", id, e.what);
					}
					a_movie.characters.insert_or_assign(id, std::move(shape));
				}
				break;
			case kDefineSprite:
				{
					if (a_tag.data.size() < 4) {
						unsupported("a truncated sprite");
						break;
					}
					SpriteDef  sprite;
					const auto tags = ReadTags(a_tag.data, 4);
					// The frame whose actions stop it (0-based; none: it loops). Frame 0 stopping: a still picture.
					std::optional<std::size_t> stopAt;
					std::size_t                frame = 0;
					for (const auto& t : tags) {
						if (t.code == kShowFrame) {
							++frame;
						} else if (t.code == kDoAction && HasStop(t.data)) {
							stopAt = frame;
							break;
						}
					}
					RunTimeline(tags, [&](const std::vector<std::string>&, const DisplayList& a_list) {
						sprite.frames.push_back(a_list);
						return sprite.frames.size() < kMaxSpriteFrames && !(stopAt && sprite.frames.size() > *stopAt);
					});
					if (!sprite.frames.empty()) {
						sprite.first = sprite.frames.front();
					}
					sprite.loops = !stopAt;
					if (sprite.frames.size() > 1 && std::ranges::all_of(sprite.frames, [&](const DisplayList& l) { return SameList(l, sprite.first); })) {
						sprite.frames.resize(1);  // frames that never change: a still picture
					}
					a_movie.characters.insert_or_assign(id, std::move(sprite));
				}
				break;
			case kDefineBits:
			case kDefineBitsLossless:
			case kDefineBitsJPEG2:
			case kDefineBitsJPEG3:
			case kDefineBitsLossless2:
			case kDefineBitsJPEG4:
				unsupported("a bitmap");
				break;
			case kDefineMorphShape:
			case kDefineMorphShape2:
				unsupported("a morph shape");
				break;
			case kDefineText:
			case kDefineText2:
			case kDefineEditText:
				unsupported("text");
				break;
			case kDefineButton:
			case kDefineButton2:
				unsupported("a button");
				break;
			default:
				break;
			}
		}

		// Numbers: coordinates to 1/100 px, trailing zeros dropped.
		void AppendFixed(std::string& a_out, double a_value, int a_decimals = 2)
		{
			if (!std::isfinite(a_value)) {
				a_value = 0;
			}
			const double scale = a_decimals == 3 ? 1000.0 : 100.0;
			auto         n = std::llround(std::clamp(a_value, -1e9, 1e9) * scale);
			if (n < 0) {
				a_out.push_back('-');
				n = -n;
			}
			const auto whole = n / static_cast<long long>(scale);
			auto       frac = n % static_cast<long long>(scale);
			a_out += std::to_string(whole);
			if (frac) {
				std::string digits = std::to_string(frac);
				digits.insert(0, static_cast<std::size_t>(a_decimals) - digits.size(), '0');
				while (digits.back() == '0') {
					digits.pop_back();
				}
				a_out.push_back('.');
				a_out += digits;
			}
		}

		void AppendColor(std::string& a_out, const Rgba& a_c)
		{
			a_out += std::format("#{:02x}{:02x}{:02x}", a_c[0], a_c[1], a_c[2]);
		}

		class Renderer
		{
		public:
			Renderer(const SwfMovie::Impl& a_movie, std::optional<std::uint32_t> a_tint, bool a_animate) :
				_movie(a_movie), _tint(a_tint), _animate(a_animate) {}

			// False when the frame uses something not drawn here; Why() says what.
			bool Draw(const DisplayList& a_list)
			{
				List(a_list, Matrix{}, CxForm{}, 0, false, _body);
				return _why.empty();
			}

			[[nodiscard]] const std::string& Why() const noexcept { return _why; }
			[[nodiscard]] bool               Visible() const noexcept { return _visible; }
			[[nodiscard]] const std::string& Defs() const noexcept { return _defs; }
			[[nodiscard]] const std::string& Body() const noexcept { return _body; }
			// What the drawn paths cover, in px (clip masks left out; strokes padded by half their width): xmin, ymin, xmax, ymax.
			[[nodiscard]] std::optional<std::array<double, 4>> Bounds() const noexcept { return _bounds; }

		private:
			void Fail(std::string a_why)
			{
				if (_why.empty()) {
					_why = std::move(a_why);
				}
			}

			bool Over()
			{
				if (_body.size() + _defs.size() > kMaxOutput) {
					Fail("too large");
				}
				return !_why.empty();
			}

			void List(const DisplayList& a_list, const Matrix& a_m, const CxForm& a_cx, std::size_t a_level, bool a_clip, std::string& a_out)
			{
				std::vector<std::uint16_t> clips;  // clip layers open, by the last depth they mask
				for (const auto& [depth, place] : a_list) {
					if (Over()) {
						return;
					}
					while (!clips.empty() && depth > clips.back()) {
						a_out += "</g>";
						clips.pop_back();
					}
					const auto m = Mul(a_m, place.matrix);
					if (place.clipDepth) {
						if (a_clip) {
							continue;  // a mask inside a mask: not drawn
						}
						std::string mask;
						DrawCharacter(place.id, m, CxForm{}, a_level + 1, true, mask);
						const auto id = std::format("c{}", ++_uid);
						_defs += std::format("<clipPath id=\"{}\">", id);
						_defs += mask;
						_defs += "</clipPath>";
						a_out += std::format("<g clip-path=\"url(#{})\">", id);
						clips.push_back(*place.clipDepth);
						continue;
					}
					const auto cx = place.cx ? Cat(a_cx, *place.cx) : a_cx;
					if (!a_clip && cx.mul[3] * 255 + cx.add[3] <= 0 && cx.add[3] <= 0) {
						continue;  // fully transparent (SkyUI's 128 x 128 hit box)
					}
					DrawCharacter(place.id, m, cx, a_level + 1, a_clip, a_out);
				}
				for (std::size_t i = 0; i < clips.size(); ++i) {
					a_out += "</g>";
				}
			}

			void DrawCharacter(std::uint16_t a_id, const Matrix& a_m, const CxForm& a_cx, std::size_t a_level, bool a_clip, std::string& a_out)
			{
				if (a_level > kMaxNesting) {
					Fail("sprites nested too deep");
					return;
				}
				if (++_placements > kMaxPlacements) {
					Fail("too many placements");
					return;
				}
				const auto it = _movie.characters.find(a_id);
				if (it == _movie.characters.end()) {
					Fail(std::format("character {} is not defined", a_id));
					return;
				}
				if (const auto* shape = std::get_if<Shape>(&it->second)) {
					DrawShape(*shape, a_m, a_cx, a_clip, a_out);
				} else if (const auto* sprite = std::get_if<SpriteDef>(&it->second)) {
					if (_animate && !a_clip && sprite->Animated()) {
						DrawAnimated(*sprite, a_m, a_cx, a_level, a_out);
					} else {
						List(sprite->first, a_m, a_cx, a_level, a_clip, a_out);
					}
				} else {
					Fail(std::format("character {} is {}", a_id, std::get<Unsupported>(it->second).what));
				}
			}

			// One group per frame, shown in turn by a discrete SMIL animation of `display` (display, not visibility: a hidden
			// frame hides the animated sprites inside it too). Without SMIL the first frame stays: the still picture.
			void DrawAnimated(const SpriteDef& a_sprite, const Matrix& a_m, const CxForm& a_cx, std::size_t a_level, std::string& a_out)
			{
				const auto  n = a_sprite.frames.size();
				const auto  fps = std::isfinite(_movie.fps) && _movie.fps >= 1.0 ? _movie.fps : 24.0;
				std::string dur;
				AppendFixed(dur, static_cast<double>(n) / fps, 3);
				const auto at = [&](std::size_t a_frame) {
					std::string t;
					AppendFixed(t, static_cast<double>(a_frame) / static_cast<double>(n), 3);
					return t;
				};
				// Looping, or once and then holding the last frame (a later frame stops it).
				const std::string_view timing = a_sprite.loops ? R"( repeatCount="indefinite")" : R"( fill="freeze")";
				for (std::size_t i = 0; i < n && !Over(); ++i) {
					std::string values, times;
					if (i == 0) {
						values = "inline;none";
						times = "0;" + at(1);
					} else if (i + 1 == n) {
						values = "none;inline";
						times = "0;" + at(i);
					} else {
						values = "none;inline;none";
						times = "0;" + at(i) + ";" + at(i + 1);
					}
					a_out += std::format(R"(<g display="{}"><animate attributeName="display" calcMode="discrete" dur="{}s"{} values="{}" keyTimes="{}"/>)",
						i == 0 ? "inline" : "none", dur, timing, values, times);
					List(a_sprite.frames[i], a_m, a_cx, a_level, false, a_out);
					a_out += "</g>";
				}
			}

			void PathData(const std::vector<Contour>& a_contours, const Matrix& a_m, bool a_close, std::string& a_out, double a_measure = -1)
			{
				const auto put = [&](Point p) {
					const double x = (a_m.a * p.x + a_m.c * p.y + a_m.tx) / 20.0;
					const double y = (a_m.b * p.x + a_m.d * p.y + a_m.ty) / 20.0;
					if (a_measure >= 0 && std::isfinite(x) && std::isfinite(y)) {  // a curve's control point bounds it too
						auto& b = _bounds;
						if (!b) {
							b = std::array<double, 4>{ x - a_measure, y - a_measure, x + a_measure, y + a_measure };
						} else {
							(*b)[0] = std::min((*b)[0], x - a_measure);
							(*b)[1] = std::min((*b)[1], y - a_measure);
							(*b)[2] = std::max((*b)[2], x + a_measure);
							(*b)[3] = std::max((*b)[3], y + a_measure);
						}
					}
					AppendFixed(a_out, x);
					a_out.push_back(' ');
					AppendFixed(a_out, y);
				};
				for (const auto& c : a_contours) {
					const auto start = c.front().from;
					const bool closed = a_close && c.back().to == start;
					a_out.push_back('M');
					put(start);
					Point last = start;
					for (std::size_t i = 0; i < c.size(); ++i) {
						const auto& e = c[i];
						if (!(e.from == last)) {
							a_out.push_back('M');
							put(e.from);
						}
						if (closed && i + 1 == c.size() && !e.curved) {
							break;  // Z draws the last line
						}
						if (e.curved) {
							a_out.push_back('Q');
							put(e.control);
							a_out.push_back(' ');
						} else {
							a_out.push_back('L');
						}
						put(e.to);
						last = e.to;
					}
					if (closed) {
						a_out.push_back('Z');
					}
				}
			}

			// The paint attributes for `a_attr` ("fill" / "stroke"); empty when it draws nothing.
			std::string Paint(const Fill& a_fill, const Matrix& a_m, const CxForm& a_cx, std::string_view a_attr)
			{
				const auto solid = [&](const Rgba& c) {
					if (c[3] == 0) {
						return std::string();
					}
					std::string out = std::format("{}=\"", a_attr);
					AppendColor(out, c);
					out.push_back('"');
					if (c[3] < 255) {
						out += std::format(" {}-opacity=\"", a_attr);
						AppendFixed(out, c[3] / 255.0, 3);
						out.push_back('"');
					}
					return out;
				};
				switch (a_fill.kind) {
				case Fill::Kind::Solid:
					return solid(Apply(a_fill.color, a_cx, _tint));
				case Fill::Kind::Bitmap:
					if (!a_fill.noBitmap) {
						Fail("a bitmap fill");
					}
					return {};
				default:
					break;
				}
				if (a_fill.stops.empty()) {
					return {};
				}
				std::vector<std::pair<std::uint8_t, Rgba>> stops;
				bool                                       same = true;
				for (const auto& [ratio, color] : a_fill.stops) {
					stops.emplace_back(ratio, Apply(color, a_cx, _tint));
					same = same && stops.back().second == stops.front().second;
				}
				if (same) {
					return solid(stops.front().second);
				}
				const auto g = Mul(a_m, a_fill.matrix);
				const auto id = std::format("g{}", ++_uid);
				const auto transform = std::format("matrix({:.6g} {:.6g} {:.6g} {:.6g} {:.6g} {:.6g})", g.a / 20, g.b / 20, g.c / 20, g.d / 20, g.tx / 20,
					g.ty / 20);
				constexpr std::array<const char*, 4> kSpread{ "pad", "reflect", "repeat", "pad" };
				const auto                           spread = a_fill.spread ? std::format(" spreadMethod=\"{}\"", kSpread[a_fill.spread & 3]) : std::string();
				if (a_fill.kind == Fill::Kind::Linear) {
					_defs += std::format("<linearGradient id=\"{}\" gradientUnits=\"userSpaceOnUse\" x1=\"-16384\" y1=\"0\" x2=\"16384\" y2=\"0\" gradientTransform=\"{}\"{}>",
						id, transform, spread);
				} else {
					_defs += std::format("<radialGradient id=\"{}\" gradientUnits=\"userSpaceOnUse\" cx=\"0\" cy=\"0\" r=\"16384\" fx=\"{:.6g}\" fy=\"0\" gradientTransform=\"{}\"{}>",
						id, a_fill.focal * 16384, transform, spread);
				}
				for (const auto& [ratio, color] : stops) {
					_defs += "<stop offset=\"";
					AppendFixed(_defs, ratio / 255.0, 3);
					_defs += "\" stop-color=\"";
					AppendColor(_defs, color);
					_defs.push_back('"');
					if (color[3] < 255) {
						_defs += " stop-opacity=\"";
						AppendFixed(_defs, color[3] / 255.0, 3);
						_defs.push_back('"');
					}
					_defs += "/>";
				}
				_defs += a_fill.kind == Fill::Kind::Linear ? "</linearGradient>" : "</radialGradient>";
				return std::format("{}=\"url(#{})\"", a_attr, id);
			}

			void DrawShape(const Shape& a_shape, const Matrix& a_m, const CxForm& a_cx, bool a_clip, std::string& a_out)
			{
				if (!a_shape.error.empty()) {
					Fail(a_shape.error);
					return;
				}
				for (const auto& layer : a_shape.layers) {
					for (const auto& path : layer.filled) {
						if (path.style >= layer.fills.size() || path.contours.empty()) {
							continue;  // an index past the style array draws nothing
						}
						if (a_clip) {
							a_out += "<path d=\"";
							PathData(path.contours, a_m, true, a_out);
							a_out += "\"/>";
							continue;
						}
						const auto paint = Paint(layer.fills[path.style], a_m, a_cx, "fill");
						if (paint.empty()) {
							continue;
						}
						a_out += "<path d=\"";
						PathData(path.contours, a_m, true, a_out, 0);
						a_out += "\" ";
						a_out += paint;
						a_out += "/>";
						_visible = true;
					}
					if (a_clip) {
						continue;
					}
					for (const auto& path : layer.stroked) {
						if (path.style >= layer.lines.size() || path.contours.empty()) {
							continue;
						}
						const auto& line = layer.lines[path.style];
						Fill        solid;
						solid.color = line.color;
						const auto paint = Paint(line.fill ? *line.fill : solid, a_m, a_cx, "stroke");
						if (paint.empty()) {
							continue;
						}
						// Strokes scale with the shape; width 0 is a hairline (one pixel of the stage).
						const double scale = std::sqrt(std::abs(a_m.a * a_m.d - a_m.b * a_m.c));
						const double width = line.width ? line.width / 20.0 * scale : 1.0;
						constexpr std::array<const char*, 4> kCap{ "round", "butt", "square", "round" };
						constexpr std::array<const char*, 4> kJoin{ "round", "bevel", "miter", "round" };
						a_out += "<path fill=\"none\" d=\"";
						PathData(path.contours, a_m, false, a_out, std::max(width, 0.01) / 2);
						a_out += "\" ";
						a_out += paint;
						a_out += " stroke-width=\"";
						AppendFixed(a_out, std::max(width, 0.01));
						a_out += std::format("\" stroke-linecap=\"{}\" stroke-linejoin=\"{}\"/>", kCap[line.cap & 3], kJoin[line.join & 3]);
						_visible = true;
					}
				}
			}

			const SwfMovie::Impl&        _movie;
			std::optional<std::uint32_t> _tint;
			std::string                  _defs;
			std::string                  _body;
			std::string                  _why;
			bool                         _animate{ false };
			std::size_t                  _uid{ 0 };
			std::size_t                  _placements{ 0 };
			bool                         _visible{ false };
			std::optional<std::array<double, 4>> _bounds;
		};
	}

	std::optional<SwfHeader> ReadSwfHeader(std::span<const std::uint8_t> a_file)
	{
		if (a_file.size() < kSwfHeaderSize) {
			return std::nullopt;
		}
		SwfHeader header;
		const auto sig = std::string_view(reinterpret_cast<const char*>(a_file.data()), 3);
		if (sig == "FWS" || sig == "GFX") {
			header.compression = SwfHeader::Compression::None;
		} else if (sig == "CWS" || sig == "CFX") {
			header.compression = SwfHeader::Compression::Zlib;
		} else if (sig == "ZWS") {
			header.compression = SwfHeader::Compression::Lzma;
		} else {
			return std::nullopt;
		}
		header.version = a_file[3];
		header.fileLength = static_cast<std::uint32_t>(a_file[4]) | (static_cast<std::uint32_t>(a_file[5]) << 8) |
		                    (static_cast<std::uint32_t>(a_file[6]) << 16) | (static_cast<std::uint32_t>(a_file[7]) << 24);
		return header;
	}

	std::optional<SwfMovie> SwfMovie::Parse(std::span<const std::uint8_t> a_body, std::string* a_error)
	{
		auto       movie = std::make_shared<Impl>();
		std::size_t start = 0;
		try {
			Bits b(a_body);
			movie->stage = ReadRect(b);
			movie->fps = b.U16() / 256.0;  // 8.8 fixed point
			b.U16();  // frame count
			start = b.Pos();
		} catch (const Malformed& e) {
			if (a_error) {
				*a_error = std::format("movie header: {}", e.what);
			}
			return std::nullopt;
		}
		const auto tags = ReadTags(a_body, start);
		if (tags.empty()) {
			if (a_error) {
				*a_error = "no tags";
			}
			return std::nullopt;
		}
		for (const auto& tag : tags) {
			Define(*movie, tag);
			if (tag.code == kExportAssets) {
				try {
					Bits       b(tag.data);
					const auto count = b.U16();
					for (std::uint16_t i = 0; i < count && !b.AtEnd(); ++i) {
						const auto id = b.U16();
						movie->exports.emplace_back(b.CStr(), id);
					}
				} catch (const Malformed&) {
					// What was read stays.
				}
			}
		}
		// An exported sprite keeps its tag stream, so any of its frames can be drawn later (SymbolFrameSvg).
		for (const auto& tag : tags) {
			if (tag.code != kDefineSprite || tag.data.size() < 4) {
				continue;
			}
			const auto id = static_cast<std::uint16_t>(tag.data[0] | (tag.data[1] << 8));
			if (std::ranges::any_of(movie->exports, [&](const auto& e) { return e.second == id; })) {
				const auto stream = tag.data.subspan(4);
				movie->timelines.insert_or_assign(id, std::vector<std::uint8_t>(stream.begin(), stream.end()));
			}
		}
		RunTimeline(tags, [&](const std::vector<std::string>& a_labels, const DisplayList& a_list) {
			for (const auto& label : a_labels) {
				auto trimmed = Trim(label);
				if (trimmed.empty() || std::ranges::any_of(movie->frames, [&](const auto& f) { return f.first == trimmed; })) {
					continue;
				}
				movie->frames.emplace_back(std::move(trimmed), a_list);
			}
			return true;
		});
		return SwfMovie(std::move(movie));
	}

	std::vector<std::string> SwfMovie::Labels() const
	{
		std::vector<std::string> out;
		out.reserve(_impl->frames.size());
		for (const auto& [label, list] : _impl->frames) {
			out.push_back(label);
		}
		return out;
	}

	namespace
	{
		// The <svg> document around what a Renderer drew, its viewBox (and size) x y w h in px.
		template <class R>
		std::string WrapSvg(const R& a_drawn, double x, double y, double w, double h)
		{
			std::string svg = "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"";
			AppendFixed(svg, x);
			svg.push_back(' ');
			AppendFixed(svg, y);
			svg.push_back(' ');
			AppendFixed(svg, w);
			svg.push_back(' ');
			AppendFixed(svg, h);
			svg += "\" width=\"";
			AppendFixed(svg, w);
			svg += "\" height=\"";
			AppendFixed(svg, h);
			svg += "\" fill-rule=\"evenodd\" clip-rule=\"evenodd\">";
			if (!a_drawn.Defs().empty()) {
				svg += "<defs>";
				svg += a_drawn.Defs();
				svg += "</defs>";
			}
			svg += a_drawn.Body();
			svg += "</svg>";
			return svg;
		}
	}

	std::optional<std::string> SwfMovie::FrameSvg(std::string_view a_label, std::optional<std::uint32_t> a_tint, std::string* a_why) const
	{
		const auto fail = [&](std::string a_text) -> std::optional<std::string> {
			if (a_why) {
				*a_why = std::move(a_text);
			}
			return std::nullopt;
		};
		const auto label = Trim(a_label);
		auto       frame = std::ranges::find_if(_impl->frames, [&](const auto& f) { return f.first == label; });
		if (frame == _impl->frames.end()) {
			frame = std::ranges::find_if(_impl->frames, [&](const auto& f) { return IEquals(f.first, label); });
		}
		if (frame == _impl->frames.end()) {
			return fail(std::format("no frame label '{}'", label));
		}

		// Animated sprites play (SMIL); when that fails (too large, say), the still first frame is drawn instead.
		std::optional<Renderer> drawn;
		std::string             why;
		for (const bool animate : { true, false }) {
			drawn.emplace(*_impl, a_tint, animate);
			try {
				if (drawn->Draw(frame->second)) {
					break;
				}
				why = drawn->Why();
			} catch (const std::exception& e) {
				why = e.what();
			}
			drawn.reset();
		}
		if (!drawn) {
			return fail(why);
		}
		auto& renderer = *drawn;
		if (!renderer.Visible()) {
			return fail("the frame draws nothing");
		}

		const auto& s = _impl->stage;
		double      x = s.xmin / 20.0, y = s.ymin / 20.0, w = (static_cast<double>(s.xmax) - s.xmin) / 20.0, h = (static_cast<double>(s.ymax) - s.ymin) / 20.0;
		if (!(w > 0 && h > 0 && w < 100000 && h < 100000)) {
			x = y = 0;
			w = h = 128;
		}
		return WrapSvg(renderer, x, y, w, h);
	}

	std::optional<std::string> SwfMovie::SymbolFrameSvg(std::string_view a_symbol, std::uint32_t a_frame, std::string* a_why) const
	{
		const auto fail = [&](std::string a_text) -> std::optional<std::string> {
			if (a_why) {
				*a_why = std::move(a_text);
			}
			return std::nullopt;
		};
		const auto& exports = _impl->exports;
		auto        found = std::ranges::find_if(exports, [&](const auto& e) { return e.first == a_symbol; });
		if (found == exports.end()) {
			found = std::ranges::find_if(exports, [&](const auto& e) { return IEquals(e.first, a_symbol); });
		}
		if (found == exports.end()) {
			return fail(std::format("no symbol '{}'", a_symbol));
		}
		const auto timeline = _impl->timelines.find(found->second);
		if (timeline == _impl->timelines.end()) {
			return fail(std::format("symbol '{}' is not a sprite", a_symbol));
		}
		if (a_frame == 0) {
			return fail("frames count from 1");
		}
		const auto                 tags = ReadTags(timeline->second, 0);
		std::optional<DisplayList> list;
		std::uint32_t              shown = 0;
		RunTimeline(tags, [&](const std::vector<std::string>&, const DisplayList& a_list) {
			if (++shown == a_frame) {
				list = a_list;
				return false;
			}
			return true;
		});
		if (!list) {
			return fail(std::format("symbol '{}' has {} frames", a_symbol, shown));
		}
		Renderer renderer(*_impl, std::nullopt, false);
		try {
			if (!renderer.Draw(*list)) {
				return fail(renderer.Why());
			}
		} catch (const std::exception& e) {
			return fail(e.what());
		}
		const auto bounds = renderer.Bounds();
		if (!renderer.Visible() || !bounds) {
			return fail("the frame draws nothing");
		}
		const auto [x0, y0, x1, y1] = *bounds;
		if (!(x1 > x0 && y1 > y0 && x1 - x0 < 100000 && y1 - y0 < 100000)) {
			return fail("the frame draws nothing");
		}
		return WrapSvg(renderer, x0, y0, x1 - x0, y1 - y0);
	}
	namespace
	{
		// The value of the root tag's attribute `a_name` (`a_tag` is "<svg ..." up to its '>'), or "".
		std::string_view RootAttr(std::string_view a_tag, std::string_view a_name)
		{
			const auto key = std::format(" {}=\"", a_name);
			auto       at = a_tag.find(key);
			if (at == std::string_view::npos) {
				return {};
			}
			at += key.size();
			const auto end = a_tag.find('"', at);
			return end == std::string_view::npos ? std::string_view{} : a_tag.substr(at, end - at);
		}

		void EraseAttr(std::string& a_tag, std::string_view a_name)
		{
			const auto key = std::format(" {}=\"", a_name);
			const auto at = a_tag.find(key);
			if (at == std::string::npos) {
				return;
			}
			const auto end = a_tag.find('"', at + key.size());
			a_tag.erase(at, end == std::string::npos ? std::string::npos : end + 1 - at);
		}

		void ReplaceAll(std::string& a_text, std::string_view a_from, std::string_view a_to)
		{
			for (auto at = a_text.find(a_from); at != std::string::npos; at = a_text.find(a_from, at + a_to.size())) {
				a_text.replace(at, a_from.size(), a_to);
			}
		}
	}

	std::optional<std::string> ComposeBadgeSvg(std::string_view a_base, std::string_view a_badge)
	{
		if (!a_base.starts_with("<svg") || !a_badge.starts_with("<svg")) {
			return std::nullopt;
		}
		const auto baseOpen = a_base.find('>');
		const auto baseClose = a_base.rfind("</svg>");
		const auto badgeOpen = a_badge.find('>');
		const auto badgeClose = a_badge.rfind("</svg>");
		if (baseOpen == std::string_view::npos || baseClose == std::string_view::npos || baseClose < baseOpen ||
			badgeOpen == std::string_view::npos || badgeClose == std::string_view::npos || badgeClose < badgeOpen) {
			return std::nullopt;
		}
		// The base's viewBox (FrameSvg always writes one; a stage of 128 x 128 otherwise).
		std::array<double, 4> box{ 0.0, 0.0, 128.0, 128.0 };
		{
			const auto  text = std::string(RootAttr(a_base.substr(0, baseOpen), "viewBox"));
			std::size_t at = 0;
			std::array<double, 4> read{};
			std::size_t           count = 0;
			while (count < 4 && at < text.size()) {
				while (at < text.size() && (text[at] == ' ' || text[at] == ',')) {
					++at;
				}
				const char* first = text.data() + at;
				double      value = 0.0;
				const auto [next, error] = std::from_chars(first, text.data() + text.size(), value);
				if (error != std::errc{}) {
					break;
				}
				read[count++] = value;
				at = static_cast<std::size_t>(next - text.data());
			}
			if (count == 4 && read[2] > 0.0 && read[3] > 0.0) {
				box = read;
			}
		}
		std::string tag(a_badge.substr(0, badgeOpen));
		for (const auto name : { "xmlns", "width", "height", "x", "y" }) {
			EraseAttr(tag, name);
		}
		tag += std::format(" x=\"{:g}\" y=\"{:g}\" width=\"{:g}\" height=\"{:g}\">", box[0] + box[2] / 2.0, box[1] + box[3] / 2.0, box[2] / 2.0, box[3] / 2.0);
		std::string body(a_badge.substr(badgeOpen + 1, badgeClose - badgeOpen - 1));
		ReplaceAll(body, "id=\"", "id=\"badge-");
		ReplaceAll(body, "url(#", "url(#badge-");
		std::string out(a_base.substr(0, baseClose));
		out += tag;
		out += body;
		out += "</svg>";
		out += a_base.substr(baseClose);
		return out;
	}
}
