#include <dova/core/PromptIcons.h>

#include <algorithm>
#include <cctype>
#include <format>

#include "JsonUtil.h"

namespace dova::core
{
	namespace
	{
		using json = nlohmann::json;

		bool IsSpace(char a_c) noexcept { return a_c == ' ' || a_c == '\t' || a_c == '\r' || a_c == '\n'; }

		// Bytes in the UTF-8 sequence that `a_lead` starts, or 0 when it cannot start one.
		std::size_t Utf8Length(unsigned char a_lead) noexcept
		{
			if (a_lead < 0x80) {
				return 1;
			}
			if ((a_lead & 0xE0) == 0xC0) {
				return 2;
			}
			if ((a_lead & 0xF0) == 0xE0) {
				return 3;
			}
			if ((a_lead & 0xF8) == 0xF0) {
				return 4;
			}
			return 0;
		}

		// One visible character: a single UTF-8 code point that is not a control or a space.
		bool IsOneGlyph(std::string_view a_text) noexcept
		{
			if (a_text.empty()) {
				return false;
			}
			const auto lead = static_cast<unsigned char>(a_text[0]);
			const auto length = Utf8Length(lead);
			if (length == 0 || length != a_text.size()) {
				return false;
			}
			for (std::size_t i = 1; i < length; ++i) {
				if ((static_cast<unsigned char>(a_text[i]) & 0xC0) != 0x80) {
					return false;
				}
			}
			return length > 1 || (lead > 0x20 && lead != 0x7F);
		}

		std::string_view WithoutDollar(std::string_view a_face) noexcept
		{
			if (!a_face.empty() && a_face.front() == '$') {
				a_face.remove_prefix(1);
			}
			return a_face;
		}

		// `name='value'`, `name="value"` or `name=value` pairs inside an opening tag, in order.
		std::vector<std::pair<std::string_view, std::string_view>> Attributes(std::string_view a_attrs)
		{
			std::vector<std::pair<std::string_view, std::string_view>> out;
			std::size_t                                                i = 0;
			while (i < a_attrs.size()) {
				while (i < a_attrs.size() && IsSpace(a_attrs[i])) {
					++i;
				}
				const auto nameStart = i;
				while (i < a_attrs.size() && !IsSpace(a_attrs[i]) && a_attrs[i] != '=') {
					++i;
				}
				const auto name = a_attrs.substr(nameStart, i - nameStart);
				while (i < a_attrs.size() && IsSpace(a_attrs[i])) {
					++i;
				}
				std::string_view value;
				if (i < a_attrs.size() && a_attrs[i] == '=') {
					++i;
					while (i < a_attrs.size() && IsSpace(a_attrs[i])) {
						++i;
					}
					if (i < a_attrs.size() && (a_attrs[i] == '\'' || a_attrs[i] == '"')) {
						const char quote = a_attrs[i++];
						const auto end = a_attrs.find(quote, i);
						if (end == std::string_view::npos) {
							break;
						}
						value = a_attrs.substr(i, end - i);
						i = end + 1;
					} else {
						const auto start = i;
						while (i < a_attrs.size() && !IsSpace(a_attrs[i])) {
							++i;
						}
						value = a_attrs.substr(start, i - start);
					}
				}
				if (name.empty()) {
					++i;  // a stray '=' or quote: step over it
					continue;
				}
				out.emplace_back(name, value);
			}
			return out;
		}

		void Escape(std::string& a_out, std::string_view a_text)
		{
			for (const char c : a_text) {
				switch (c) {
				case '&':
					a_out += "&amp;";
					break;
				case '<':
					a_out += "&lt;";
					break;
				case '>':
					a_out += "&gt;";
					break;
				case '\'':
					a_out += "&apos;";
					break;
				default:
					a_out += c;
				}
			}
		}

		// The first "categories" id of a match, nested "any" / "all" included ("not" names what it is not).
		std::string FirstCategory(const CategoryMatch& a_match)
		{
			if (a_match.categories && !a_match.categories->empty()) {
				return a_match.categories->front();
			}
			for (const auto* nested : { &a_match.all, &a_match.any }) {
				for (const auto& m : *nested) {
					if (auto id = FirstCategory(m); !id.empty()) {
						return id;
					}
				}
			}
			return {};
		}
	}

	void PromptIconMap::Add(const json& a_doc, std::string_view a_source, Diagnostics& a_diags)
	{
		const std::string source(a_source);
		if (!a_doc.is_object()) {
			a_diags.Error(source, "expected a JSON object");
			return;
		}
		const auto schema = a_doc.find("$schema");
		if (schema == a_doc.end() || !schema->is_string() || schema->get<std::string>() != kPromptIconsSchema) {
			a_diags.Error(source, std::format("\"$schema\" must be \"{}\"", kPromptIconsSchema));
			return;
		}
		const auto font = a_doc.find("font");
		if (font == a_doc.end() || !font->is_string() || font->get<std::string>().empty()) {
			a_diags.Error(source, "\"font\" must name the icon font (\"$Iconographia\")");
			return;
		}
		const auto icons = a_doc.find("icons");
		if (icons == a_doc.end() || !icons->is_object()) {
			a_diags.Error(source, "\"icons\" must be an object of category id -> glyph");
			return;
		}
		for (const auto& [key, value] : a_doc.items()) {
			if (key != "$schema" && key != "font" && key != "icons" && key != "description" && !key.starts_with('_') && !key.starts_with('$')) {
				a_diags.Warn(source, std::format("unknown field \"{}\"{}", key, detail::DidYouMean(key, { "font", "icons", "description" })));
			}
		}
		const auto fontName = font->get<std::string>();
		bool       used = false;
		for (const auto& [id, glyph] : icons->items()) {
			if (id.starts_with('_') || id.starts_with('$')) {
				continue;  // a comment key
			}
			if (!IsValidCategoryId(id)) {
				a_diags.Warn(source, std::format("icons: \"{}\" is not a category id; skipped", id));
				continue;
			}
			if (!glyph.is_string() || !IsOneGlyph(glyph.get<std::string>())) {
				a_diags.Warn(source, std::format("icons.{}: expected one character of the font; skipped", id));
				continue;
			}
			_glyphs[ToLower(id)] = PromptGlyph{ fontName, glyph.get<std::string>() };
			used = true;
		}
		if (used && std::ranges::find(_fonts, fontName) == _fonts.end()) {
			_fonts.push_back(fontName);
		}
	}

	void PromptIconMap::AddText(std::string_view a_text, std::string_view a_source, Diagnostics& a_diags)
	{
		if (const auto doc = detail::ParseJson(a_text, a_source, a_diags)) {
			Add(*doc, a_source, a_diags);
		}
	}

	const PromptGlyph* PromptIconMap::Find(std::string_view a_id) const
	{
		const auto it = _glyphs.find(ToLower(a_id));
		return it != _glyphs.end() ? &it->second : nullptr;
	}

	std::vector<std::string> PromptIconMap::Fonts() const
	{
		// A font whose every entry a later file replaced is no longer named.
		std::vector<std::string> out;
		for (const auto& font : _fonts) {
			if (std::ranges::any_of(_glyphs, [&](const auto& a_entry) { return a_entry.second.font == font; })) {
				out.push_back(font);
			}
		}
		return out;
	}

	PromptIconMap LoadPromptIconDirectory(const std::filesystem::path& a_dir, Diagnostics& a_diags)
	{
		PromptIconMap   map;
		std::error_code ec;
		if (!std::filesystem::is_directory(a_dir, ec)) {
			return map;
		}
		std::vector<std::filesystem::path> files;
		for (const auto& entry : std::filesystem::directory_iterator(a_dir, ec)) {
			if (entry.is_regular_file(ec) && IEquals(detail::PathToUtf8(entry.path().extension()), ".json")) {
				files.push_back(entry.path());
			}
		}
		std::ranges::sort(files, [](const auto& a_lhs, const auto& a_rhs) {
			const auto l = ToLower(detail::PathToUtf8(a_lhs.filename()));
			const auto r = ToLower(detail::PathToUtf8(a_rhs.filename()));
			return l != r ? l < r : detail::PathToUtf8(a_lhs.filename()) < detail::PathToUtf8(a_rhs.filename());
		});
		for (const auto& file : files) {
			const auto source = "PromptIcons/" + detail::PathToUtf8(file.filename());
			const auto text = detail::ReadTextFile(file);
			if (!text) {
				a_diags.Error(source, "cannot read file");
				continue;
			}
			map.AddText(*text, source, a_diags);
		}
		return map;
	}

	std::string PromptSeedOf(const CategorySet::Category& a_filter)
	{
		if (auto id = FirstCategory(a_filter.match); !id.empty()) {
			return id;
		}
		return a_filter.parent;
	}

	std::optional<PromptGlyph> PromptGlyphFor(const PromptIconMap& a_map, std::string_view a_pattern, const CategorySet* a_categories,
		const std::function<bool(std::string_view)>& a_fontAvailable, std::string_view a_takes)
	{
		const auto usable = [&](const PromptGlyph* a_glyph) { return a_glyph && (!a_fontAvailable || a_fontAvailable(a_glyph->font)); };
		std::string id = ToLower(a_pattern);
		if (id.ends_with(".*")) {
			id.resize(id.size() - 2);
		}
		if (id.empty() || id == "*" || IEquals(id, kUserCategoryRoot)) {
			return std::nullopt;
		}
		if (IsUserCategoryId(id)) {
			if (const auto* own = a_map.Find(id); usable(own)) {
				return *own;
			}
			// What it takes, when most of it is one category: its glyph (or its group's) before the seed's.
			if (!a_takes.empty() && !IsUserCategoryId(ToLower(a_takes))) {
				if (auto taken = PromptGlyphFor(a_map, a_takes, nullptr, a_fontAvailable)) {
					return taken;
				}
			}
			const auto* filter = a_categories ? a_categories->Find(id) : nullptr;
			id = filter ? ToLower(PromptSeedOf(*filter)) : std::string{};
			if (id.empty() || IsUserCategoryId(id)) {
				return std::nullopt;
			}
		}
		while (!id.empty()) {
			if (const auto* glyph = a_map.Find(id); usable(glyph)) {
				return *glyph;
			}
			const auto dot = id.rfind('.');
			if (dot == std::string::npos) {
				break;
			}
			id.resize(dot);
		}
		return std::nullopt;
	}

	std::string FontTagColor(std::string_view a_text, std::string_view a_face)
	{
		const auto face = WithoutDollar(a_face);
		std::size_t at = 0;
		while ((at = a_text.find('<', at)) != std::string_view::npos) {
			const auto end = a_text.find('>', at);
			if (end == std::string_view::npos) {
				break;
			}
			auto inner = a_text.substr(at + 1, end - at - 1);
			at = end + 1;
			if (inner.size() < 5 || !IEquals(inner.substr(0, 4), "font") || !IsSpace(inner[4])) {
				continue;
			}
			inner.remove_prefix(5);
			std::string_view tagFace;
			std::string_view color;
			bool             hasFace = false;
			for (const auto& [name, value] : Attributes(inner)) {
				if (IEquals(name, "face")) {
					tagFace = value;
					hasFace = true;
				} else if (IEquals(name, "color")) {
					color = value;
				}
			}
			if (hasFace && IEquals(WithoutDollar(tagFace), face)) {
				return std::string(color);
			}
		}
		return {};
	}

	std::string PromptFontTag(const PromptGlyph& a_glyph, std::string_view a_color)
	{
		std::string out = "<font face='";
		Escape(out, a_glyph.font);
		out += '\'';
		if (!a_color.empty()) {
			out += " color='";
			Escape(out, a_color);
			out += '\'';
		}
		out += '>';
		Escape(out, a_glyph.glyph);
		out += "</font>";
		return out;
	}

	std::string ComposePromptLabel(const PromptLabel& a_label, PromptStyle a_style, std::string_view a_prompt, std::size_t a_maxNames, std::size_t a_maxIcons)
	{
		const bool anyGlyph = std::ranges::any_of(a_label.parts, [](const PromptLabel::Part& a_part) { return a_part.glyph.has_value(); });
		const auto style = anyGlyph ? a_style : PromptStyle::Names;
		const auto tag = [&](const PromptGlyph& a_glyph) { return PromptFontTag(a_glyph, FontTagColor(a_prompt, a_glyph.font)); };
		// "(Sell: Weapons, Armor +2)", "(Books, learned)", "(Master)"; empty when there is nothing in it.
		const auto paren = [&](const std::vector<std::string>& a_names, std::size_t a_extra) {
			std::string inner;
			for (std::size_t i = 0; i < a_names.size(); ++i) {
				inner += (i == 0 ? "" : ", ") + a_names[i];
			}
			if (a_extra > 0) {
				inner += std::format(" +{}", a_extra);
			}
			if (!a_label.lead.empty()) {
				inner = inner.empty() ? a_label.lead : a_label.lead + ": " + inner;
			}
			if (!a_label.trail.empty()) {
				inner = inner.empty() ? a_label.trail : inner + ", " + a_label.trail;
			}
			return inner.empty() ? std::string{} : " (" + inner + ")";
		};

		if (style != PromptStyle::Icons) {
			std::vector<std::string> names;
			const auto               shown = std::min(a_label.parts.size(), a_maxNames);
			for (std::size_t i = 0; i < shown; ++i) {
				const auto& part = a_label.parts[i];
				names.push_back(style == PromptStyle::IconsAndNames && part.glyph ? tag(*part.glyph) + " " + part.name : part.name);
			}
			return paren(names, a_label.parts.size() - shown);
		}

		std::vector<PromptGlyph> glyphs;  // shown, then the ones past the limit (counted once each)
		std::size_t              shownGlyphs = 0;
		std::vector<std::string> names;
		std::size_t              moreNames = 0;
		for (const auto& part : a_label.parts) {
			if (part.glyph) {
				if (std::ranges::find(glyphs, *part.glyph) == glyphs.end()) {
					glyphs.push_back(*part.glyph);
					if (glyphs.size() <= a_maxIcons) {
						++shownGlyphs;
					}
				}
			} else if (names.size() < a_maxNames) {
				names.push_back(part.name);
			} else {
				++moreNames;
			}
		}
		std::string out;
		for (std::size_t i = 0; i < shownGlyphs; ++i) {
			out += " " + tag(glyphs[i]);
		}
		if (glyphs.size() > shownGlyphs) {
			out += std::format(" +{}", glyphs.size() - shownGlyphs);
		}
		return out + paren(names, moreNames);
	}
}
