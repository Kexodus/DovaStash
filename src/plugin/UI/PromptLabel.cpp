#include "UI/PromptLabel.h"

#include "Home/Store.h"
#include "Icons/IconService.h"
#include "Settings.h"
#include "UI/Prisma/PrismaTheme.h"

#include <dova/core/PromptIcons.h>
#include <dova/core/SwfFont.h>

namespace dova::ui
{
	namespace
	{
		// Written once at kDataLoaded (LoadPromptIcons), before any prompt is drawn; read-only afterwards.
		core::PromptIconMap      g_map;
		std::vector<std::string> g_fonts;  // the map's fonts the game's fontconfig has
		std::atomic_bool         g_available{ false };

		bool FontAvailable(std::string_view a_font)
		{
			return std::ranges::any_of(g_fonts, [&](const std::string& a_have) { return core::IEquals(a_have, a_font); });
		}

		// A "$Name" font is a fontconfig map entry; a plain name, a font some map entry points at.
		bool InFontConfig(const core::FontConfig& a_config, std::string_view a_font)
		{
			if (a_font.starts_with('$')) {
				return a_config.FindMapping(a_font) != nullptr;
			}
			return std::ranges::any_of(a_config.mappings, [&](const core::FontMapping& a_m) { return core::IEquals(a_m.fontName, a_font); });
		}

		// A player filter shows the glyph of what most of its items are (icons::FilterTakes), as the overlay shows the
		// icon most of them wear, before the group it was built on.
		std::optional<core::PromptGlyph> GlyphFor(std::string_view a_pattern)
		{
			return core::PromptGlyphFor(g_map, a_pattern, &home::Store::Get().Categories(), FontAvailable, icons::FilterTakes(a_pattern));
		}
	}

	void LoadPromptIcons()
	{
		core::Diagnostics diags;
		try {
			g_map = core::LoadPromptIconDirectory(std::filesystem::path{ home::Store::kRoot } / "PromptIcons", diags);
		} catch (const std::exception& e) {
			logger::error("Activate prompt: icons failed to load: {}", e.what());
			g_map = {};
		}
		for (const auto& d : diags.Items()) {
			logger::warn("Activate prompt: {}", d.ToString());
		}
		g_fonts.clear();
		const auto fonts = g_map.Fonts();
		if (!fonts.empty()) {
			if (const auto text = prisma::GameFontConfig()) {
				const auto config = core::ParseFontConfig(*text);
				for (const auto& font : fonts) {
					if (InFontConfig(config, font)) {
						g_fonts.push_back(font);
					}
				}
			}
		}
		g_available = !g_fonts.empty();
		logger::info("Activate prompt: {} category icons; icon font {}", g_map.Size(),
			g_fonts.empty() ? (fonts.empty() ? "none named"s : std::format("not in fontconfig ({}): category names", fonts.front())) :
			                  std::format("{} in fontconfig", g_fonts.front()));
	}

	bool PromptIconsAvailable() noexcept
	{
		return g_available.load();
	}

	std::string PromptSuffix(const ContainerRole& a_role, std::string_view a_prompt)
	{
		const auto setting = Settings::GetSingleton().GetIntegrations().promptIcons;
		const auto style = PromptIconsAvailable() ? static_cast<core::PromptStyle>(std::clamp(setting, 0, 2)) : core::PromptStyle::Names;
		const bool icons = style != core::PromptStyle::Names;
		core::PromptLabel label;
		switch (a_role.kind) {
		case ContainerRole::Kind::Master:
			label.trail = "Master";
			break;
		case ContainerRole::Kind::Bound:
			{
				for (const auto& pattern : a_role.binding->categories) {
					label.parts.push_back({ PatternShortLabel(pattern), icons ? GlyphFor(pattern) : std::nullopt });
				}
				if (a_role.binding->sell) {
					label.lead = "Sell";  // the sell chest says so first ("Chest (Sell: Clutter)")
				} else if (label.parts.empty() && a_role.learned > 0) {
					// Learned items only: where they belong ("Books, learned"), else how many there are.
					if (const auto* learned = a_role.learnedCategories; learned && !learned->empty()) {
						for (const auto& [id, count] : *learned) {
							label.parts.push_back({ CategoryName(id), icons ? GlyphFor(id) : std::nullopt });
						}
						label.trail = "learned";
					} else {
						label.trail = std::format("{} learned item{}", a_role.learned, a_role.learned == 1 ? "" : "s");
					}
				}
				break;
			}
		default:
			return {};
		}
		return core::ComposePromptLabel(label, style, a_prompt);
	}
}
