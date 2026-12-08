#include "UI/Prisma/PrismaTheme.h"

#include <dova/core/FontTag.h>
#include <dova/core/FormRef.h>
#include <dova/core/SkinTheme.h>
#include <dova/core/SwfFont.h>

#include <zlib.h>

// Windows Imaging Component (WIC) for DefineBitsJPEG2 / DefineBitsJPEG3 embedded in UI reskin SWFs (e.g. textured
// parchment or wood panels). Included only in this .cpp, after PCH (WIN32_LEAN_AND_MEAN / NOMINMAX come from CMake).
#include <objbase.h>
#include <wincodec.h>
#include <wrl/client.h>

#include <algorithm>
#include <array>
#include <fstream>
#include <limits>
#include <mutex>
#include <sstream>

namespace dova::ui::prisma
{
	namespace
	{
		constexpr std::size_t kMaxSwfBody = 64u << 20;

		// Loose file under Data/ wins over BSAs (same load order Skyrim uses).
		std::optional<std::vector<std::uint8_t>> ReadResourceBytes(const std::string& a_relative)
		{
			std::error_code ec;
			const auto      loose = std::filesystem::path("Data") / a_relative;
			if (std::filesystem::is_regular_file(loose, ec)) {
				std::ifstream in(loose, std::ios::binary | std::ios::ate);
				if (!in) {
					return std::nullopt;
				}
				const auto size = in.tellg();
				if (size <= 0) {
					return std::vector<std::uint8_t>{};
				}
				std::vector<std::uint8_t> out(static_cast<std::size_t>(size));
				in.seekg(0);
				if (!in.read(reinterpret_cast<char*>(out.data()), size)) {
					return std::nullopt;
				}
				return out;
			}

			RE::BSResourceNiBinaryStream stream{ a_relative };
			if (!stream.good() || !stream.stream) {
				return std::nullopt;
			}
			const std::uint32_t       size = stream.stream->totalSize;
			std::vector<std::uint8_t> out(size);
			if (size > 0 && !stream.read(reinterpret_cast<char*>(out.data()), size)) {
				return std::nullopt;
			}
			return out;
		}

		std::optional<std::string> ReadResourceText(const std::string& a_relative)
		{
			const auto bytes = ReadResourceBytes(a_relative);
			if (!bytes) {
				return std::nullopt;
			}
			return std::string(reinterpret_cast<const char*>(bytes->data()), bytes->size());
		}

		std::optional<std::vector<std::uint8_t>> InflateZlib(std::span<const std::uint8_t> a_in, std::size_t a_expected = 0)
		{
			z_stream zs{};
			if (inflateInit(&zs) != Z_OK) {
				return std::nullopt;
			}
			std::vector<std::uint8_t> out(std::clamp<std::size_t>(a_expected, 4096, kMaxSwfBody));
			zs.next_in = const_cast<Bytef*>(a_in.data());
			zs.avail_in = static_cast<uInt>(std::min<std::size_t>(a_in.size(), std::numeric_limits<uInt>::max()));
			int result = Z_OK;
			for (;;) {
				if (zs.total_out == out.size()) {
					if (out.size() >= kMaxSwfBody) {
						result = Z_MEM_ERROR;
						break;
					}
					out.resize(std::min(out.size() * 2, kMaxSwfBody));
				}
				zs.next_out = out.data() + zs.total_out;
				zs.avail_out = static_cast<uInt>(out.size() - zs.total_out);
				result = inflate(&zs, Z_NO_FLUSH);
				if (result == Z_STREAM_END) {
					break;
				}
				if (result != Z_OK || (zs.avail_in == 0 && zs.avail_out > 0)) {
					break;
				}
			}
			const auto produced = static_cast<std::size_t>(zs.total_out);
			inflateEnd(&zs);
			if (result != Z_STREAM_END && result != Z_OK && result != Z_BUF_ERROR) {
				return std::nullopt;
			}
			out.resize(produced);
			return out;
		}

		std::optional<std::vector<std::uint8_t>> LoadSwfBody(const std::string& a_relative)
		{
			const auto raw = ReadResourceBytes(a_relative);
			if (!raw || raw->size() <= core::kSwfFileHeaderSize) {
				return std::nullopt;
			}
			const auto header = core::ReadSwfFileHeader(*raw);
			if (!header) {
				return std::nullopt;
			}
			const auto rest = std::span<const std::uint8_t>(*raw).subspan(core::kSwfFileHeaderSize);
			switch (header->compression) {
			case core::SwfFileHeader::Compression::None:
				return std::vector<std::uint8_t>(rest.begin(), rest.end());
			case core::SwfFileHeader::Compression::Zlib:
				return InflateZlib(rest, header->fileLength > core::kSwfFileHeaderSize ? header->fileLength - core::kSwfFileHeaderSize : 0);
			case core::SwfFileHeader::Compression::Lzma:
				logger::debug("Prisma UI theme: {} is LZMA-compressed, skipped", a_relative);
				return std::nullopt;
			}
			return std::nullopt;
		}

		// Decodes a JPEG (or PNG embedded inside a DefineBitsJPEG2/3 tag) to straight RGBA using Windows WIC.
		std::optional<core::DecodedBitmap> DecodeJpegWic(std::span<const std::uint8_t> a_jpeg, std::span<const std::uint8_t> a_alphaZlib)
		{
			if (a_jpeg.empty()) {
				return std::nullopt;
			}
			// SWF DefineBitsJPEG2/3 sometimes prefixes a legacy 4-byte 0xFF 0xD9 0xFF 0xD8 header before SOI.
			std::span<const std::uint8_t> img = a_jpeg;
			if (img.size() > 4 && img[0] == 0xFF && img[1] == 0xD9 && img[2] == 0xFF && img[3] == 0xD8) {
				img = img.subspan(4);
			}

			const HRESULT comHr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
			const bool    uninitCom = (comHr == S_OK || comHr == S_FALSE);
			struct ComGuard
			{
				bool active{ false };
				~ComGuard()
				{
					if (active) {
						CoUninitialize();
					}
				}
			} guard{ uninitCom };

			Microsoft::WRL::ComPtr<IWICImagingFactory> factory;
			if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory)))) {
				return std::nullopt;
			}
			Microsoft::WRL::ComPtr<IWICStream> stream;
			if (FAILED(factory->CreateStream(&stream))) {
				return std::nullopt;
			}
			if (FAILED(stream->InitializeFromMemory(const_cast<BYTE*>(img.data()), static_cast<DWORD>(img.size())))) {
				return std::nullopt;
			}
			Microsoft::WRL::ComPtr<IWICBitmapDecoder> decoder;
			if (FAILED(factory->CreateDecoderFromStream(stream.Get(), nullptr, WICDecodeMetadataCacheOnDemand, &decoder))) {
				return std::nullopt;
			}
			Microsoft::WRL::ComPtr<IWICBitmapFrameDecode> frame;
			if (FAILED(decoder->GetFrame(0, &frame))) {
				return std::nullopt;
			}
			UINT w = 0, h = 0;
			if (FAILED(frame->GetSize(&w, &h)) || w == 0 || h == 0 || w > 4096 || h > 4096) {
				return std::nullopt;
			}
			Microsoft::WRL::ComPtr<IWICFormatConverter> conv;
			if (FAILED(factory->CreateFormatConverter(&conv))) {
				return std::nullopt;
			}
			if (FAILED(conv->Initialize(frame.Get(), GUID_WICPixelFormat32bppRGBA, WICBitmapDitherTypeNone, nullptr, 0.0, WICBitmapPaletteTypeCustom))) {
				return std::nullopt;
			}

			core::DecodedBitmap bmp;
			bmp.width = w;
			bmp.height = h;
			bmp.rgba.resize(static_cast<std::size_t>(w) * h * 4);
			if (FAILED(conv->CopyPixels(nullptr, w * 4, static_cast<UINT>(bmp.rgba.size()), bmp.rgba.data()))) {
				return std::nullopt;
			}

			// DefineBitsJPEG3 carries a separate zlib-compressed 8-bit alpha channel.
			if (!a_alphaZlib.empty()) {
				if (const auto alpha = InflateZlib(a_alphaZlib, static_cast<std::size_t>(w) * h); alpha && alpha->size() >= static_cast<std::size_t>(w) * h) {
					for (std::size_t i = 0; i < static_cast<std::size_t>(w) * h; ++i) {
						bmp.rgba[i * 4 + 3] = (*alpha)[i];
					}
				}
			}
			return bmp;
		}

		// Returns language-specific fontconfig path (if Skyrim's sLanguage is non-English) followed by Interface/fontconfig.txt.
		std::vector<std::string> FontConfigCandidates()
		{
			std::vector<std::string> out;
			if (const auto* setting = RE::GetINISetting("sLanguage:General"); setting && setting->GetType() == RE::Setting::Type::kString) {
				if (const char* lang = setting->GetString(); lang && *lang) {
					const auto lower = core::ToLower(lang);
					std::string_view suffix;
					if (lower == "russian") {
						suffix = "ru";
					} else if (lower == "polish") {
						suffix = "pl";
					} else if (lower == "japanese") {
						suffix = "ja";
					} else if (lower == "chinese" || lower == "tchinese" || lower == "schinese") {
						suffix = "cn";
					} else if (lower == "french") {
						suffix = "fr";
					} else if (lower == "german") {
						suffix = "de";
					} else if (lower == "spanish") {
						suffix = "es";
					} else if (lower == "italian") {
						suffix = "it";
					}
					if (!suffix.empty()) {
						out.push_back(std::format("Interface/fontconfig_{}.txt", suffix));
					}
				}
			}
			out.push_back("Interface/fontconfig.txt");
			return out;
		}

		// Verbs on the page that the game also has, and the Game Setting holding the game's word for each. An
		// interaction-icon mod (Oblivion Interaction Icons) rewrites these into a font tag around one glyph; the page
		// then shows that glyph before its own word. Verbs with no game counterpart (Deposit, Sort all) stay words.
		struct VerbSetting
		{
			const char* verb;
			const char* setting;
		};
		constexpr std::array<VerbSetting, 4> kVerbSettings{ {
			{ "open", "sOpen" },
			{ "takeAll", "sTakeAll" },
			{ "take", "sTake" },
			{ "activate", "sActivate" },
		} };

		// `{ "icons": { verb: { "d", "w", "h", "color" } } }` (an SVG path in a w x h box), or empty when no verb string
		// is an icon or the icon font cannot be found in the fontlibs.
		nlohmann::json BuildVerbIcons(const core::FontConfig& a_cfg, const std::vector<core::SwfFontData>& a_fonts)
		{
			auto* settings = RE::GameSettingCollection::GetSingleton();
			if (!settings) {
				return {};
			}
			std::vector<std::pair<const char*, core::FontTagIcon>> found;
			for (const auto& [verb, name] : kVerbSettings) {
				const auto* setting = settings->GetSetting(name);
				if (!setting || setting->GetType() != RE::Setting::Type::kString) {
					continue;
				}
				const char* text = setting->GetString();
				if (auto icon = text ? core::ParseFontTagIcon(text) : std::nullopt) {
					found.emplace_back(verb, std::move(*icon));
				}
			}
			if (found.empty()) {
				return {};
			}

			// One icon font: the face of the first icon (an interaction-icon mod uses one font throughout).
			const auto& face = found.front().second.face;
			core::FontMapping mapping;
			if (const auto* mapped = a_cfg.FindMapping(face)) {
				mapping = *mapped;
			} else {
				mapping.fontName = face;
			}
			const auto* source = core::MatchSwfFont(a_fonts, mapping);
			if (!source) {
				logger::info("Prisma UI theme: verb icons use font '{}', not found in the fontlibs; verbs stay words", face);
				return {};
			}

			// Each glyph ships as an SVG path cropped to its outline: the page sizes and centres it exactly, which a
			// glyph drawn as text (a full-em advance, sat on the baseline) does not allow. Its silhouette only: the
			// detail cut into an icon made for a large prompt turns to noise at button size.
			nlohmann::json icons = nlohmann::json::object();
			for (const auto& [verb, icon] : found) {
				if (!core::IEquals(icon.face, face)) {
					continue;
				}
				const auto glyph = std::ranges::find_if(source->glyphs, [&](const core::SwfGlyph& a_glyph) { return a_glyph.codepoint == icon.codepoint; });
				if (glyph == source->glyphs.end()) {
					continue;
				}
				if (auto path = core::GlyphSvgPath(*glyph, true)) {
					icons[verb] = { { "d", std::move(path->d) }, { "w", path->width }, { "h", path->height }, { "color", icon.color } };
				}
			}
			if (icons.empty()) {
				return {};
			}
			logger::info("Prisma UI theme: {} verb icon(s) from font '{}'", icons.size(), source->name);
			return { { "icons", std::move(icons) } };
		}

		struct CachedTheme
		{
			std::mutex     lock;
			bool           built{ false };
			nlohmann::json enabledData;
		};

		CachedTheme& Cache()
		{
			static CachedTheme cache;
			return cache;
		}

		nlohmann::json BuildThemeData()
		{
			nlohmann::json data = nlohmann::json::object();

			// ---- 1. Color theme from installed UI reskin SWFs -------------------------------------------------
			core::SwfBitmapDecoder decoder;
			decoder.inflateZlib = [](std::span<const std::uint8_t> a_in) { return InflateZlib(a_in); };
			decoder.decodeJpeg = [](std::span<const std::uint8_t> a_jpeg, std::span<const std::uint8_t> a_alpha) {
				return DecodeJpegWic(a_jpeg, a_alpha);
			};

			struct Probe
			{
				const char*         path;
				core::SwfSkinSource source;
			};
			static constexpr std::array<Probe, 6> kProbes{ {
				{ "Interface/skyui/inventorylists.swf", core::SwfSkinSource::InventoryLists },
				{ "Interface/skyui/itemcard.swf", core::SwfSkinSource::ItemCard },
				{ "Interface/messagebox.swf", core::SwfSkinSource::MessageBox },
				{ "Interface/skyui/configpanel.swf", core::SwfSkinSource::ConfigPanel },
				{ "Interface/listmenu.swf", core::SwfSkinSource::ListMenu },
				{ "Interface/LootMenuIE.swf", core::SwfSkinSource::LootMenu },
			} };

			core::SkinSamples samples;
			std::size_t       swfsAnalyzed = 0;
			for (const auto& probe : kProbes) {
				if (const auto body = LoadSwfBody(probe.path)) {
					const auto added = core::AnalyzeSwfVisuals(*body, probe.source, decoder, samples);
					if (added > 0) {
						++swfsAnalyzed;
						logger::debug("Prisma UI theme: sampled {} ({} color samples)", probe.path, added);
					}
				}
			}

			const auto theme = core::BuildSkinTheme(samples);
			if (theme.adapted) {
				data["colors"] = {
					{ "isLight", theme.isLight },
					{ "bg", theme.bg },
					{ "bg1", theme.bg1 },
					{ "bg2", theme.bg2 },
					{ "bg3", theme.bg3 },
					{ "line", theme.line },
					{ "text", theme.text },
					{ "muted", theme.muted },
					{ "dim", theme.dim },
					{ "accent", theme.accent },
					{ "onAccent", theme.onAccent },
					{ "onAccentMuted", theme.onAccentMuted },
					{ "onAccentLine", theme.onAccentLine },
					{ "warn", theme.warn },
					{ "err", theme.err },
					{ "scrim", theme.scrim },
				};
				logger::info("Prisma UI theme: adapted colors from {} UI SWF(s) ({})", swfsAnalyzed, theme.summary);
			} else {
				logger::info("Prisma UI theme: no UI SWF color samples found; using default palette");
			}

			// ---- 2. Primary UI font from fontconfig.txt -> fontlib SWF -> static TTF --------------------------
			std::optional<std::string> fontConfigText;
			std::string                fontConfigPath;
			for (const auto& candidate : FontConfigCandidates()) {
				if (auto text = ReadResourceText(candidate); text && !text->empty()) {
					fontConfigText = std::move(text);
					fontConfigPath = candidate;
					break;
				}
			}
			if (!fontConfigText) {
				logger::info("Prisma UI theme: Interface/fontconfig.txt not found; keeping bundled Jost");
				return data;
			}

			const auto                     cfg = core::ParseFontConfig(*fontConfigText);
			std::vector<core::SwfFontData> allFonts;
			for (const auto& lib : cfg.fontLibs) {
				if (const auto body = LoadSwfBody(lib)) {
					auto parsed = core::ParseSwfFonts(*body);
					for (auto& f : parsed) {
						allFonts.push_back(std::move(f));
					}
				}
			}

			const auto resolved = core::ResolvePrimaryFonts(cfg);
			if (resolved.regular) {
				if (const auto* regSrc = core::MatchSwfFont(allFonts, *resolved.regular)) {
					if (const auto compiledReg = core::BuildTrueTypeFont(*regSrc, "DovaSkin", 400)) {
						nlohmann::json fontJson{
							{ "name", compiledReg->sourceName },
							{ "scale", compiledReg->recommendedScale },
							{ "regular", core::Base64Encode(compiledReg->ttf) },
						};

						std::string mediumNote;
						if (resolved.mediumDistinct && resolved.medium) {
							if (const auto* medSrc = core::MatchSwfFont(allFonts, *resolved.medium)) {
								if (const auto compiledMed = core::BuildTrueTypeFont(*medSrc, "DovaSkin", 500)) {
									fontJson["medium"] = core::Base64Encode(compiledMed->ttf);
									mediumNote = std::format(" + '{}' ({} glyphs)", compiledMed->sourceName, compiledMed->glyphCount);
								}
							}
						}

						data["font"] = std::move(fontJson);
						logger::info("Prisma UI theme: extracted font '{}' ({} glyphs, scale {:.2f}){} from {}", compiledReg->sourceName,
							compiledReg->glyphCount, compiledReg->recommendedScale, mediumNote, fontConfigPath);
					} else {
						logger::info("Prisma UI theme: matched font '{}' in {} lacks Latin coverage; keeping bundled Jost",
							regSrc->name, fontConfigPath);
					}
				} else {
					logger::info("Prisma UI theme: font '{}' from {} not found in fontlibs; keeping bundled Jost",
						resolved.regular->fontName, fontConfigPath);
				}
			}

			// ---- 3. Verb icons from the game's own verb strings (PRISMA-UI §3.3) ------------------------------
			if (auto verbs = BuildVerbIcons(cfg, allFonts); !verbs.empty()) {
				data["verbs"] = std::move(verbs);
			}

			return data;
		}
	}

	nlohmann::json ThemePayload(bool a_enabled)
	{
		if (!a_enabled) {
			return { { "enabled", false } };
		}
		auto&            cache = Cache();
		std::scoped_lock guard(cache.lock);
		if (!cache.built) {
			cache.built = true;
			cache.enabledData = BuildThemeData();
		}
		nlohmann::json out = cache.enabledData;
		out["enabled"] = true;
		return out;
	}
}
