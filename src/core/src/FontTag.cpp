#include <dova/core/FontTag.h>

#include <array>
#include <cctype>
#include <utility>

namespace dova::core
{
	namespace
	{
		bool IsSpace(char a_c) noexcept { return a_c == ' ' || a_c == '\t' || a_c == '\r' || a_c == '\n'; }

		std::string_view Trim(std::string_view a_text) noexcept
		{
			while (!a_text.empty() && IsSpace(a_text.front())) {
				a_text.remove_prefix(1);
			}
			while (!a_text.empty() && IsSpace(a_text.back())) {
				a_text.remove_suffix(1);
			}
			return a_text;
		}

		bool StartsWithI(std::string_view a_text, std::string_view a_prefix) noexcept
		{
			if (a_text.size() < a_prefix.size()) {
				return false;
			}
			for (std::size_t i = 0; i < a_prefix.size(); ++i) {
				if (std::tolower(static_cast<unsigned char>(a_text[i])) != std::tolower(static_cast<unsigned char>(a_prefix[i]))) {
					return false;
				}
			}
			return true;
		}

		// Reads `name = 'value'` / `name="value"` / `name=value` attributes from the inside of an opening tag.
		std::optional<std::string> Attribute(std::string_view a_attrs, std::string_view a_name)
		{
			std::size_t i = 0;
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
							return std::nullopt;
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
				if (!name.empty() && name.size() == a_name.size() && StartsWithI(name, a_name)) {
					return std::string(value);
				}
			}
			return std::nullopt;
		}

		std::string DecodeEntities(std::string_view a_text)
		{
			static constexpr std::array<std::pair<std::string_view, char>, 5> kEntities{ {
				{ "&amp;", '&' },
				{ "&lt;", '<' },
				{ "&gt;", '>' },
				{ "&quot;", '"' },
				{ "&apos;", '\'' },
			} };
			std::string out;
			for (std::size_t i = 0; i < a_text.size();) {
				bool replaced = false;
				if (a_text[i] == '&') {
					for (const auto& [entity, ch] : kEntities) {
						if (StartsWithI(a_text.substr(i), entity)) {
							out.push_back(ch);
							i += entity.size();
							replaced = true;
							break;
						}
					}
				}
				if (!replaced) {
					out.push_back(a_text[i++]);
				}
			}
			return out;
		}

		// Decodes exactly one UTF-8 code point; nullopt when the text is not one well-formed character.
		std::optional<std::uint32_t> SingleCodepoint(std::string_view a_text) noexcept
		{
			if (a_text.empty()) {
				return std::nullopt;
			}
			const auto b0 = static_cast<unsigned char>(a_text[0]);
			std::size_t   length = 0;
			std::uint32_t cp = 0;
			if (b0 < 0x80) {
				length = 1;
				cp = b0;
			} else if ((b0 & 0xE0) == 0xC0) {
				length = 2;
				cp = b0 & 0x1F;
			} else if ((b0 & 0xF0) == 0xE0) {
				length = 3;
				cp = b0 & 0x0F;
			} else if ((b0 & 0xF8) == 0xF0) {
				length = 4;
				cp = b0 & 0x07;
			} else {
				return std::nullopt;
			}
			if (a_text.size() != length) {
				return std::nullopt;
			}
			for (std::size_t i = 1; i < length; ++i) {
				const auto b = static_cast<unsigned char>(a_text[i]);
				if ((b & 0xC0) != 0x80) {
					return std::nullopt;
				}
				cp = (cp << 6) | (b & 0x3F);
			}
			if (cp < 0x21) {
				return std::nullopt;
			}
			return cp;
		}

		std::string NormalizeColor(std::string_view a_color)
		{
			auto c = Trim(a_color);
			if (c.size() != 7 || c[0] != '#') {
				return {};
			}
			std::string out = "#";
			for (const char ch : c.substr(1)) {
				if (!std::isxdigit(static_cast<unsigned char>(ch))) {
					return {};
				}
				out.push_back(static_cast<char>(std::toupper(static_cast<unsigned char>(ch))));
			}
			return out;
		}
	}

	std::optional<FontTagIcon> ParsePromptIcon(std::string_view a_prompt)
	{
		auto line = a_prompt.substr(0, a_prompt.find('\n'));
		for (std::size_t at = 0; at < line.size();) {
			std::size_t open = std::string_view::npos;
			for (std::size_t i = at; i + 5 <= line.size(); ++i) {
				if (StartsWithI(line.substr(i), "<font") && (i + 5 == line.size() || IsSpace(line[i + 5]) || line[i + 5] == '>')) {
					open = i;
					break;
				}
			}
			if (open == std::string_view::npos) {
				return std::nullopt;
			}
			std::size_t close = std::string_view::npos;
			for (std::size_t i = open; i + 7 <= line.size(); ++i) {
				if (StartsWithI(line.substr(i), "</font>")) {
					close = i + 7;
					break;
				}
			}
			if (close == std::string_view::npos) {
				return std::nullopt;
			}
			if (auto icon = ParseFontTagIcon(line.substr(open, close - open))) {
				return icon;
			}
			at = close;
		}
		return std::nullopt;
	}

	std::optional<FontTagIcon> ParseFontTagIcon(std::string_view a_text)
	{
		const auto text = Trim(a_text);
		if (!StartsWithI(text, "<font") || text.size() < 6 || !(IsSpace(text[5]) || text[5] == '>')) {
			return std::nullopt;
		}
		const auto open = text.find('>');
		if (open == std::string_view::npos) {
			return std::nullopt;
		}
		static constexpr std::string_view kClose = "</font>";
		if (text.size() < kClose.size() || !StartsWithI(text.substr(text.size() - kClose.size()), kClose)) {
			return std::nullopt;
		}
		const auto closeAt = text.size() - kClose.size();
		if (closeAt < open + 1) {
			return std::nullopt;
		}
		const auto inner = text.substr(open + 1, closeAt - open - 1);
		if (inner.find('<') != std::string_view::npos) {
			return std::nullopt;  // nested tags or more markup: not a lone glyph
		}

		const auto attrs = text.substr(5, open - 5);
		auto       face = Attribute(attrs, "face");
		if (!face || Trim(*face).empty()) {
			return std::nullopt;
		}

		const auto glyph = DecodeEntities(Trim(inner));
		const auto cp = SingleCodepoint(glyph);
		if (!cp) {
			return std::nullopt;
		}

		FontTagIcon icon;
		icon.face = std::string(Trim(*face));
		if (const auto color = Attribute(attrs, "color")) {
			icon.color = NormalizeColor(*color);
		}
		icon.glyph = glyph;
		icon.codepoint = *cp;
		return icon;
	}
}
