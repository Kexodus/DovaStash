#include "Icons/IconService.h"

#include "Game/FormUtil.h"
#include "Game/ItemAdapter.h"
#include "Home/Store.h"
#include "Sort/SortEngine.h"

#include <dova/core/SwfSvg.h>

#include <zlib.h>

#include <atomic>
#include <fstream>
#include <limits>
#include <mutex>
#include <sstream>

namespace dova::icons
{
	namespace
	{
		constexpr auto kSkyUIConfig = "Interface/skyui/config.txt"sv;

		struct State
		{
			std::string itemSource{ core::kSkyUIItemIcons };
			std::string categorySource{ core::kSkyUICategoryIcons };
			bool        noColor{ false };

			bool operator==(const State&) const = default;
		};

		// Read on any thread, replaced on the main thread (Refresh): one immutable snapshot at a time.
		std::atomic<std::shared_ptr<const State>>& Current()
		{
			static std::atomic<std::shared_ptr<const State>> current{ std::make_shared<const State>() };
			return current;
		}

		std::shared_ptr<const State> Get()
		{
			return Current().load();
		}

		State g_fromConfig;  // config.txt, read once at Load(); main thread only

		// A loose file wins over archives, even when empty (that is how patches blank out a rule file).
		std::optional<std::string> ReadResource(const std::string& a_relative)
		{
			std::error_code ec;
			const auto      loose = std::filesystem::path("Data") / a_relative;
			if (std::filesystem::is_regular_file(loose, ec)) {
				std::ifstream in(loose, std::ios::binary);
				if (!in) {
					return std::nullopt;
				}
				std::ostringstream ss;
				ss << in.rdbuf();
				return std::move(ss).str();
			}

			RE::BSResourceNiBinaryStream stream{ a_relative };
			if (!stream.good() || !stream.stream) {
				return std::nullopt;
			}
			const std::uint32_t size = stream.stream->totalSize;
			std::string         text(size, '\0');
			if (size > 0 && !stream.read(text.data(), size)) {
				return std::nullopt;
			}
			return text;
		}

		std::string_view Trim(std::string_view a_text)
		{
			while (!a_text.empty() && (a_text.front() == ' ' || a_text.front() == '\t' || a_text.front() == '\r')) {
				a_text.remove_prefix(1);
			}
			while (!a_text.empty() && (a_text.back() == ' ' || a_text.back() == '\t' || a_text.back() == '\r')) {
				a_text.remove_suffix(1);
			}
			return a_text;
		}

		// SkyUI config.txt: "[Section]" headers, "key = value ; comment", strings in single quotes.
		struct SkyUIAppearance
		{
			std::optional<std::string> itemSource;
			std::optional<std::string> categorySource;
			std::optional<bool>        noColor;
		};

		SkyUIAppearance ReadSkyUIAppearance()
		{
			SkyUIAppearance out;
			const auto      text = ReadResource(std::string(kSkyUIConfig));
			if (!text) {
				return out;
			}
			std::string_view section;
			std::size_t      pos = 0;
			while (pos < text->size()) {
				auto end = text->find('\n', pos);
				if (end == std::string::npos) {
					end = text->size();
				}
				auto line = Trim(std::string_view(*text).substr(pos, end - pos));
				pos = end + 1;
				if (line.empty() || line.front() == ';') {
					continue;
				}
				if (line.front() == '[') {
					const auto close = line.find(']');
					section = close == std::string_view::npos ? line.substr(1) : line.substr(1, close - 1);
					continue;
				}
				if (!core::IEquals(section, "Appearance")) {
					continue;
				}
				const auto eq = line.find('=');
				if (eq == std::string_view::npos) {
					continue;
				}
				const auto key = Trim(line.substr(0, eq));
				auto       value = Trim(line.substr(eq + 1));
				if (!value.empty() && (value.front() == '\'' || value.front() == '"')) {
					const auto quote = value.front();
					const auto close = value.find(quote, 1);
					value = close == std::string_view::npos ? value.substr(1) : value.substr(1, close - 1);
				} else if (const auto comment = value.find(';'); comment != std::string_view::npos) {
					value = Trim(value.substr(0, comment));
				}
				if (core::IEquals(key, "icons.item.source")) {
					out.itemSource = std::string(value);
				} else if (core::IEquals(key, "icons.category.source")) {
					out.categorySource = std::string(value);
				} else if (core::IEquals(key, "icons.item.noColor")) {
					out.noColor = core::IEquals(value, "true");
				}
			}
			return out;
		}

		std::string Normalize(std::string a_source)
		{
			std::ranges::replace(a_source, '\\', '/');
			return a_source;
		}

		// Data-file icons name SkyUI's stock SWFs; use the ones the player's SkyUI is configured with.
		core::IconRef WithPlayerSources(core::IconRef a_icon)
		{
			const auto state = Get();
			if (core::IEquals(a_icon.source, core::kSkyUIItemIcons)) {
				a_icon.source = state->itemSource;
			} else if (core::IEquals(a_icon.source, core::kSkyUICategoryIcons)) {
				a_icon.source = state->categorySource;
			}
			return a_icon;
		}

		// ---- SVG for the Prisma page -------------------------------------------------------------------------

		constexpr std::size_t kMaxSwfBody = 64u << 20;  // inflated; icon SWFs are well under 1 MB

		// zlib body of a CWS file. A stream cut short keeps what it inflated (the parser bounds-checks the rest).
		std::optional<std::vector<std::uint8_t>> Inflate(std::span<const std::uint8_t> a_in, std::size_t a_expected)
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
					break;  // an error, or the input ran out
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

		struct SvgCache
		{
			std::mutex                                                          lock;
			std::unordered_map<std::string, std::shared_ptr<const core::SwfMovie>> movies;  // lower-case source -> movie (null: unusable)
			std::unordered_map<std::string, std::optional<std::string>>           svgs;    // source|label|colour
		};

		SvgCache& Svgs()
		{
			static SvgCache cache;
			return cache;
		}

		std::shared_ptr<const core::SwfMovie> LoadMovie(const std::string& a_source)
		{
			const auto path = "Interface/" + a_source;
			const auto file = ReadResource(path);
			if (!file) {
				logger::debug("Icons: {} not found; its icons show as dots on the page", path);
				return nullptr;
			}
			const std::span bytes(reinterpret_cast<const std::uint8_t*>(file->data()), file->size());
			const auto      header = core::ReadSwfHeader(bytes);
			if (!header) {
				logger::debug("Icons: {} is not a SWF", path);
				return nullptr;
			}
			std::vector<std::uint8_t> body;
			const auto                rest = bytes.subspan(core::kSwfHeaderSize);
			switch (header->compression) {
			case core::SwfHeader::Compression::None:
				body.assign(rest.begin(), rest.end());
				break;
			case core::SwfHeader::Compression::Zlib:
				if (auto inflated = Inflate(rest, header->fileLength > core::kSwfHeaderSize ? header->fileLength - core::kSwfHeaderSize : 0)) {
					body = std::move(*inflated);
				} else {
					logger::debug("Icons: {} does not inflate", path);
					return nullptr;
				}
				break;
			case core::SwfHeader::Compression::Lzma:
				logger::debug("Icons: {} is LZMA-compressed, which the page cannot read", path);
				return nullptr;
			}
			std::string error;
			auto        movie = core::SwfMovie::Parse(body, &error);
			if (!movie) {
				logger::debug("Icons: {} does not parse: {}", path, error);
				return nullptr;
			}
			logger::debug("Icons: {} read for the page ({} labels)", path, movie->Labels().size());
			return std::make_shared<const core::SwfMovie>(std::move(*movie));
		}

		// The settings changed in SkyUI's own MCM (or by another mod through SkyUI's API) live in the save, not in
		// config.txt: SKI_SettingsManager on SkyUI's configuration quest keeps them as two parallel string arrays,
		// keys like "Appearance$icons$category$source". Main thread (the VM).
		std::vector<std::pair<std::string, std::string>> ReadSkyUIOverrides()
		{
			std::vector<std::pair<std::string, std::string>> out;
			auto* const data = RE::TESDataHandler::GetSingleton();
			auto* const vm = RE::BSScript::Internal::VirtualMachine::GetSingleton();
			if (!data || !vm) {
				return out;
			}
			RE::TESQuest* quest = nullptr;
			for (const auto plugin : { "SkyUI_SE.esp"sv, "SkyUI_VR.esp"sv, "SkyUI.esp"sv }) {
				if ((quest = data->LookupForm<RE::TESQuest>(0x80A, plugin))) {
					break;
				}
			}
			auto* const policy = quest ? vm->GetObjectHandlePolicy() : nullptr;
			if (!policy) {
				return out;
			}
			const auto handle = policy->GetHandleForObject(RE::TESQuest::FORMTYPE, quest);
			if (handle == policy->EmptyHandle()) {
				return out;
			}
			RE::BSTSmartPointer<RE::BSScript::Object> object;
			if (!vm->FindBoundObject(handle, "SKI_SettingsManager", object) || !object) {
				return out;
			}
			const auto* keys = object->GetVariable("_overrideKeys");
			const auto* values = object->GetVariable("_overrideValues");
			if (!keys || !values || !keys->IsArray() || !values->IsArray()) {
				return out;
			}
			const auto keyArray = keys->GetArray();
			const auto valueArray = values->GetArray();
			if (!keyArray || !valueArray) {
				return out;
			}
			const auto count = std::min(keyArray->size(), valueArray->size());
			for (std::uint32_t i = 0; i < count; ++i) {
				const auto& key = (*keyArray)[i];
				const auto& value = (*valueArray)[i];
				if (!key.IsString() || !value.IsString()) {
					continue;
				}
				const auto keyText = key.GetString();
				if (keyText.empty()) {
					continue;
				}
				out.emplace_back(std::string(keyText), std::string(value.GetString()));
			}
			return out;
		}

		// Binding pattern -> category id whose icon stands for it ("a.b.*" -> "a.b", "*" -> "").
		std::string_view PatternCategory(std::string_view a_pattern)
		{
			if (a_pattern == "*") {
				return {};
			}
			if (a_pattern.ends_with(".*")) {
				a_pattern.remove_suffix(2);
			}
			return a_pattern;
		}
	}

	namespace
	{
		// The player's I4 rules (Data/SKSE/Plugins/InventoryInjector/*.json, in file-name order as I4 reads them), read at
		// Load(); a filter's icon is the one most of its items wear with them (DESIGN §7.3). Any thread reads.
		std::atomic<std::shared_ptr<const core::IconRules>>& ItemRules()
		{
			static std::atomic<std::shared_ptr<const core::IconRules>> rules;
			return rules;
		}

		void LoadItemRules(const State& a_state)
		{
			auto            rules = std::make_shared<core::IconRules>();
			core::Diagnostics diags;
			rules->SetDefaultItemSource(a_state.itemSource);
			rules->SetNoIconColors(a_state.noColor);
			std::error_code          ec;
			std::vector<std::filesystem::path> files;
			// Names as UTF-8 (PathText): path::string() throws for one the system code page cannot hold.
			std::filesystem::directory_iterator it(std::filesystem::path("Data") / "SKSE" / "Plugins" / "InventoryInjector", ec);
			for (; !ec && it != std::filesystem::directory_iterator(); it.increment(ec)) {
				std::error_code fileEc;
				if (it->is_regular_file(fileEc) && core::IEquals(home::Store::PathText(it->path().extension()), ".json")) {
					files.push_back(it->path());
				}
			}
			std::ranges::sort(files, {}, [](const auto& a_file) { return core::ToLower(home::Store::PathText(a_file.filename())); });
			for (const auto& f : files) {
				std::ifstream      in(f, std::ios::binary);
				std::ostringstream ss;
				ss << in.rdbuf();
				rules->AddFileText(ss.str(), home::Store::PathText(f.filename()), diags);
			}
			logger::info("Icons: {} I4 rules from {} file(s) (for filter icons; {} warnings)", rules->Size(), files.size(), diags.WarningCount() + diags.ErrorCount());
			ItemRules().store(rules->Size() ? std::shared_ptr<const core::IconRules>(std::move(rules)) : nullptr);
		}

		std::mutex                                     g_filterIconsLock;
		std::unordered_map<std::string, core::IconRef> g_filterIcons;  // user.<slug> -> what most of its items wear

		struct ItemIconKey
		{
			core::FormRef                     form;
			bool                              enchanted{ false };
			std::optional<core::SoulGemState> soulGem;
			bool                              operator==(const ItemIconKey&) const = default;
		};
		struct ItemIconKeyHash
		{
			std::size_t operator()(const ItemIconKey& k) const noexcept
			{
				std::size_t h = std::hash<core::FormRef>{}(k.form);
				h ^= static_cast<std::size_t>(k.enchanted) + 0x9e3779b9u + (h << 6) + (h >> 2);
				h ^= static_cast<std::size_t>(k.soulGem ? static_cast<int>(*k.soulGem) + 1 : 0) + 0x9e3779b9u + (h << 6) + (h >> 2);
				return h;
			}
		};
		std::mutex                                                         g_itemIconCacheLock;
		std::unordered_map<ItemIconKey, core::IconRef, ItemIconKeyHash>    g_itemIconCache;
	}

	core::IconRef ForInventoryItem(const core::ItemInfo& a_item)
	{
		const auto rules = ItemRules().load();
		if (!rules) {
			return ForItem(a_item);
		}
		if (a_item.form.IsValid() && !a_item.customized) {
			const ItemIconKey key{ a_item.form, a_item.enchanted, a_item.soulGemState };
			{
				std::scoped_lock lock(g_itemIconCacheLock);
				if (const auto it = g_itemIconCache.find(key); it != g_itemIconCache.end()) {
					return WithPlayerSources(it->second);
				}
			}
			auto resolved = rules->Resolve(a_item);
			{
				std::scoped_lock lock(g_itemIconCacheLock);
				g_itemIconCache.emplace(key, resolved);
			}
			return WithPlayerSources(std::move(resolved));
		}
		return WithPlayerSources(rules->Resolve(a_item));
	}

	bool SetFilterIcons(std::unordered_map<std::string, core::IconRef> a_icons)
	{
		std::scoped_lock lock(g_filterIconsLock);
		if (a_icons == g_filterIcons) {
			return false;
		}
		g_filterIcons = std::move(a_icons);
		return true;
	}

	void Load()
	{
		g_fromConfig = State{};
		const auto appearance = ReadSkyUIAppearance();
		if (appearance.itemSource && !appearance.itemSource->empty()) {
			g_fromConfig.itemSource = Normalize(*appearance.itemSource);
		}
		if (appearance.categorySource && !appearance.categorySource->empty()) {
			g_fromConfig.categorySource = Normalize(*appearance.categorySource);
		}
		g_fromConfig.noColor = appearance.noColor.value_or(false);
		Current().store(std::make_shared<const State>(g_fromConfig));
		logger::info("Icons: SkyUI config.txt: item icons '{}', category icons '{}', item icon colours {}", g_fromConfig.itemSource,
			g_fromConfig.categorySource, g_fromConfig.noColor ? "off" : "on");
		LoadItemRules(g_fromConfig);
	}

	bool Refresh(std::string_view a_why)
	{
		auto       state = g_fromConfig;
		const auto overrides = ReadSkyUIOverrides();
		for (const auto& [key, value] : overrides) {
			if (value.empty()) {
				continue;
			}
			if (core::IEquals(key, "Appearance$icons$item$source")) {
				state.itemSource = Normalize(value);
			} else if (core::IEquals(key, "Appearance$icons$category$source")) {
				state.categorySource = Normalize(value);
			} else if (core::IEquals(key, "Appearance$icons$item$noColor")) {
				state.noColor = core::IEquals(value, "true") || value == "1";
			}
		}
		const auto before = Get();
		if (*before == state) {
			return false;
		}
		Current().store(std::make_shared<const State>(state));
		{
			auto&            cache = Svgs();
			std::scoped_lock guard(cache.lock);
			cache.movies.clear();
			cache.svgs.clear();
		}
		{
			std::scoped_lock lock(g_itemIconCacheLock);
			g_itemIconCache.clear();
		}
		logger::info("Icons: SkyUI's in-game settings ({}): item icons '{}', category icons '{}', item icon colours {}", a_why,
			state.itemSource, state.categorySource, state.noColor ? "off" : "on");
		return true;
	}

	core::IconRef ForCategory(std::string_view a_categoryId)
	{
		const auto  categoriesPtr = home::Store::Get().CategoriesSnapshot();
		const auto& categories = *categoriesPtr;
		auto        id = core::ToLower(PatternCategory(a_categoryId));
		if (core::IsUserCategoryId(id)) {
			std::scoped_lock lock(g_filterIconsLock);
			if (const auto it = g_filterIcons.find(id); it != g_filterIcons.end()) {
				return it->second;  // what most of its items wear (SetFilterIcons), else its group's below
			}
			// Under no group (nothing it matches on hand yet): its first Category test's icon ("misc.gems" for "Gems I
			// keep"); else none, and the page draws the sliders (app.js Mark).
			if (const auto* filter = categories.Find(id); filter && filter->parent.empty() && filter->match.categories && !filter->match.categories->empty()) {
				id = core::ToLower(PatternCategory(filter->match.categories->front()));
			}
		}
		while (!id.empty()) {
			const auto* category = categories.Find(id);
			if (category && category->icon && !category->icon->Empty()) {
				return WithPlayerSources(*category->icon);
			}
			if (category && !category->parent.empty() && category->parent != id) {
				id = category->parent;  // a player filter shows its group's icon (DESIGN §7.3)
				continue;
			}
			const auto dot = id.rfind('.');
			if (dot == std::string::npos) {
				break;
			}
			id.resize(dot);
		}
		return {};
	}

	core::IconRef ForPattern(std::string_view a_pattern)
	{
		if (a_pattern == "*") {
			return WithPlayerSources(core::IconRef{ std::string(core::kSkyUICategoryIcons), "inv_all", std::nullopt });
		}
		return ForCategory(a_pattern);
	}

	core::IconRef SellIcon()
	{
		auto       icon = WithPlayerSources(core::IconRef{ std::string(core::kSkyUICategoryIcons), "inv_all", std::nullopt });
		const auto gold = WithPlayerSources(core::IconRef{ std::string(core::kSkyUIItemIcons), "misc_gold",
			Get()->noColor ? std::nullopt : std::optional<std::uint32_t>(0xCCCC33) });  // SkyUI's gold (InventoryIconSetter)
		icon.badgeSource = gold.source;
		icon.badgeLabel = gold.label;
		icon.badgeColor = gold.color;
		return icon;
	}

	core::IconRef ForItem(const core::ItemInfo& a_item)
	{
		auto icon = core::SkyUIDefaultIcon(a_item);
		if (Get()->noColor) {
			icon.color.reset();
		}
		return WithPlayerSources(std::move(icon));
	}

	std::optional<std::string> Svg(const core::IconRef& a_icon)
	{
		if (a_icon.Empty() || a_icon.source.empty()) {
			return std::nullopt;
		}
		if (a_icon.HasBadge()) {
			auto plain = a_icon;
			plain.badgeSource.clear();
			plain.badgeLabel.clear();
			plain.badgeColor.reset();
			auto base = Svg(plain);
			if (const auto badge = base ? Svg(a_icon.Badge()) : std::nullopt) {
				if (auto both = core::ComposeBadgeSvg(*base, *badge)) {
					return both;
				}
			}
			return base;
		}
		auto&            cache = Svgs();
		std::scoped_lock guard(cache.lock);
		const auto       source = core::ToLower(Normalize(a_icon.source));
		const auto       key = std::format("{}|{}|{}", source, a_icon.label, a_icon.color ? core::FormatIconColor(*a_icon.color) : ""s);
		if (const auto it = cache.svgs.find(key); it != cache.svgs.end()) {
			return it->second;
		}
		auto movie = cache.movies.find(source);
		if (movie == cache.movies.end()) {
			movie = cache.movies.emplace(source, LoadMovie(Normalize(a_icon.source))).first;
		}
		std::optional<std::string> svg;
		if (movie->second) {
			std::string why;
			svg = movie->second->FrameSvg(a_icon.label, a_icon.color, &why);
			if (!svg) {
				logger::debug("Icons: '{}' in {} shows as a dot on the page: {}", a_icon.label, a_icon.source, why);
			}
		}
		return cache.svgs.emplace(key, std::move(svg)).first->second;
	}

	std::optional<std::string> KeyArtSvg(std::int32_t a_code)
	{
		// SkyUI's button art: frame n of the "ButtonArt" sprite is the key with SKSE code n (keyboard 1-255, mouse 256-265,
		// gamepad 266-281), the file QuickLoot IE and SkyUI's menus import; a UI skin replaces the file, so its art wins.
		constexpr auto kButtonArt = "skyui/buttonart.swf"sv;
		if (a_code <= 0 || a_code > 0xFFFF) {
			return std::nullopt;
		}
		auto&            cache = Svgs();
		std::scoped_lock guard(cache.lock);
		const auto       source = std::string(kButtonArt);
		const auto       key = std::format("{}|#{}", source, a_code);
		if (const auto it = cache.svgs.find(key); it != cache.svgs.end()) {
			return it->second;
		}
		auto movie = cache.movies.find(source);
		if (movie == cache.movies.end()) {
			movie = cache.movies.emplace(source, LoadMovie(source)).first;
		}
		std::optional<std::string> svg;
		if (movie->second) {
			std::string why;
			svg = movie->second->SymbolFrameSvg("ButtonArt", static_cast<std::uint32_t>(a_code), &why);
			if (!svg) {
				logger::debug("Icons: key {} has no button art in Interface/{}; the page names it: {}", a_code, kButtonArt, why);
			}
		}
		return cache.svgs.emplace(key, std::move(svg)).first->second;
	}

	void ReleaseSwfMovies()
	{
		auto&            cache = Svgs();
		std::scoped_lock guard(cache.lock);
		cache.movies.clear();
	}

	core::IconRef MasterIcon()
	{
		// 64 px with mips (tools/logo_icon_dds.py): tools/logo.dds is 256 px and aliases when shrunk to an icon.
		return { .source = "DovaStash/logo-icon.dds", .label = "logo" };
	}

	core::IconRef ForDisplayMark(std::string_view a_key)
	{
		static std::mutex                   lock;
		static std::map<std::string, bool, std::less<>> present;  // key -> its image is in the game's files
		const auto                          source = std::format("DovaStash/mark-{}.dds", a_key);
		std::scoped_lock                    guard(lock);
		auto                                it = present.find(a_key);
		if (it == present.end()) {
			const bool found = ReadResource("Interface/" + source).has_value();
			if (!found) {
				logger::warn("Icons: Interface/{} is missing; a marked {} shows the icon of what it holds", source, a_key);
			}
			it = present.emplace(std::string(a_key), found).first;
		}
		return it->second ? core::IconRef{ .source = source, .label = std::string(a_key) } : core::IconRef{};
	}

	bool IsImage(const core::IconRef& a_icon) noexcept
	{
		const std::string_view source = a_icon.source;
		return source.size() > 4 && (core::IEquals(source.substr(source.size() - 4), ".dds") || core::IEquals(source.substr(source.size() - 4), ".png"));
	}

	std::optional<core::IconTint> ApplyTint(RE::GFxMovieView* a_movie, RE::GFxValue& a_clip, const std::optional<std::uint32_t>& a_color)
	{
		if (!a_movie || !a_clip.IsDisplayObject()) {
			return std::nullopt;
		}
		// new Color(clip): setRGB for a colour (how SkyUI tints icons), setTransform back to identity for none. loadMovie
		// and gotoAndStop keep a clip's transform, so "none" must be written too.
		RE::GFxValue color;
		a_movie->CreateObject(&color, "Color", &a_clip, 1);
		if (!color.IsObject()) {
			return std::nullopt;
		}
		if (a_color) {
			const RE::GFxValue rgb(static_cast<double>(*a_color & 0xFFFFFF));
			color.Invoke("setRGB", nullptr, &rgb, 1);
		} else {
			const auto   tint = core::TintFor(std::nullopt);
			RE::GFxValue transform;
			a_movie->CreateObject(&transform);
			transform.SetMember("ra", RE::GFxValue(tint.ra));
			transform.SetMember("ga", RE::GFxValue(tint.ga));
			transform.SetMember("ba", RE::GFxValue(tint.ba));
			transform.SetMember("aa", RE::GFxValue(tint.aa));
			transform.SetMember("rb", RE::GFxValue(tint.rb));
			transform.SetMember("gb", RE::GFxValue(tint.gb));
			transform.SetMember("bb", RE::GFxValue(tint.bb));
			transform.SetMember("ab", RE::GFxValue(tint.ab));
			color.Invoke("setTransform", nullptr, &transform, 1);
		}
		RE::GFxValue now;
		if (!color.Invoke("getTransform", &now) || !now.IsObject()) {
			return std::nullopt;
		}
		const auto field = [&now](const char* a_name, double& a_out) {
			RE::GFxValue v;
			if (!now.GetMember(a_name, &v) || !v.IsNumber()) {
				return false;
			}
			a_out = v.GetNumber();
			return true;
		};
		core::IconTint read;
		if (!field("ra", read.ra) || !field("ga", read.ga) || !field("ba", read.ba) || !field("aa", read.aa) || !field("rb", read.rb) ||
			!field("gb", read.gb) || !field("bb", read.bb) || !field("ab", read.ab)) {
			return std::nullopt;
		}
		return read;
	}

	IconRow RowForContainer(const core::Layout& a_layout, RE::TESObjectREFR* a_container, std::size_t a_max)
	{
		IconRow    row;
		const auto ref = a_container ? game::ToFormRef(a_container) : std::nullopt;
		if (!ref) {
			return row;
		}
		if (a_layout.IsAnyMaster(*ref)) {
			row.icons.push_back(MasterIcon());
			return row;
		}
		const auto* binding = a_layout.FindContainer(*ref);
		if (!binding || binding->ignored) {
			return row;
		}
		if (a_layout.IsSellChest(*ref)) {
			row.icons.push_back(SellIcon());  // the sell chest: SkyUI's "All" icon, gold in its corner
			return row;
		}
		for (const auto& pattern : binding->categories) {
			auto icon = ForPattern(pattern);
			if (icon.Empty() || std::ranges::find(row.icons, icon) != row.icons.end()) {
				continue;  // no icon, or another binding already shows it
			}
			if (row.icons.size() >= a_max) {
				++row.extra;
				continue;
			}
			row.icons.push_back(std::move(icon));
		}
		if (row.icons.empty() && row.extra == 0) {  // learned items only
			if (auto icon = ForContainer(a_layout, a_container); !icon.Empty()) {
				row.icons.push_back(std::move(icon));
			}
		}
		return row;
	}

	core::IconRef ForContainer(const core::Layout& a_layout, RE::TESObjectREFR* a_container)
	{
		// Stable by design: the icon says what a container is *for*, so it comes from the layout (its
		// category bindings, or what it has learned), never from whatever happens to be inside it.
		const auto ref = a_container ? game::ToFormRef(a_container) : std::nullopt;
		if (!ref) {
			return {};
		}
		if (a_layout.IsAnyMaster(*ref)) {
			return MasterIcon();  // the inbox for everything: the Dova Stash logo
		}
		const auto* binding = a_layout.FindContainer(*ref);
		if (!binding || binding->ignored) {
			return {};
		}
		if (a_layout.IsSellChest(*ref)) {
			// The sell chest takes anything it is given to sell: SkyUI's "All" category icon, whatever it routes, with gold.
			return SellIcon();
		}
		// 1. The first bound pattern (the binding's main purpose).
		for (const auto& pattern : binding->categories) {
			if (pattern == "*") {
				return WithPlayerSources(core::IconRef{ std::string(core::kSkyUICategoryIcons), "inv_all", std::nullopt });
			}
			if (auto icon = ForCategory(pattern); !icon.Empty()) {
				return icon;
			}
		}
		// 2. Learned-only containers: the category most of their learned items belong to.
		const auto votes = sort::LearnedByCategory(a_layout, *ref);
		const auto best = std::ranges::max_element(votes, {}, [](const auto& a_vote) { return a_vote.second; });
		if (best != votes.end()) {
			return ForCategory(best->first);
		}
		return {};
	}
}
