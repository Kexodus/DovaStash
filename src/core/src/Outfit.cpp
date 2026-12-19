#include "dova/core/Outfit.h"

#include "dova/core/DisplayLearn.h"

#include <algorithm>
#include <format>
#include <set>

#include "JsonUtil.h"
#include "dova/core/Category.h"

namespace dova::core
{
	using detail::json;
	using ojson = nlohmann::ordered_json;

	namespace
	{
		std::string Trim(std::string_view a_text)
		{
			const auto first = a_text.find_first_not_of(" \t\r\n");
			if (first == std::string_view::npos) {
				return {};
			}
			const auto last = a_text.find_last_not_of(" \t\r\n");
			return std::string(a_text.substr(first, last - first + 1));
		}

		std::set<FormRef> PieceSet(std::span<const FormRef> a_pieces)
		{
			return { a_pieces.begin(), a_pieces.end() };
		}

		ojson ToOrdered(const json& a_value)
		{
			return ojson::parse(a_value.dump());
		}
	}

	bool IsValidOutfitId(std::string_view a_id) noexcept
	{
		return !a_id.empty() && a_id.size() <= 64 && a_id.front() != '-' && a_id.back() != '-' &&
		       std::ranges::all_of(a_id, [](char a_ch) { return (a_ch >= 'a' && a_ch <= 'z') || (a_ch >= '0' && a_ch <= '9') || a_ch == '-'; });
	}

	std::string NewOutfitId(std::string_view a_name, const std::function<bool(std::string_view)>& a_taken)
	{
		std::string slug;
		for (const char ch : FoldName(a_name)) {
			if ((ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9')) {
				slug.push_back(ch);
			} else if (!slug.empty() && slug.back() != '-') {
				slug.push_back('-');
			}
			if (slug.size() >= 40) {
				break;
			}
		}
		while (!slug.empty() && slug.back() == '-') {
			slug.pop_back();
		}
		if (slug.empty()) {
			slug = "outfit";
		}
		auto id = slug;
		for (int n = 2; a_taken && a_taken(id); ++n) {
			id = slug + "-" + std::to_string(n);
		}
		return id;
	}

	OutfitList ParseOutfitEntries(const json& a_list, std::string_view a_source, std::string_view a_where, Diagnostics& a_diags)
	{
		OutfitList out;
		const auto source = std::string(a_source);
		if (!a_list.is_array()) {
			return out;
		}
		std::set<std::string> ids;
		for (std::size_t i = 0; i < a_list.size(); ++i) {
			const auto& entry = a_list[i];
			const auto  where = std::format("{}[{}]", a_where, i);
			if (!entry.is_object()) {
				a_diags.Error(source, where + ": expected an object, got " + detail::TypeName(entry) + " (kept verbatim)");
				out.unparsed.push_back(entry);
				continue;
			}
			const auto id = entry.find("id");
			const auto name = entry.find("name");
			const auto pieces = entry.find("pieces");
			if (id == entry.end() || !id->is_string() || !IsValidOutfitId(id->get<std::string>()) || name == entry.end() || !name->is_string() ||
				Trim(name->get<std::string>()).empty() || pieces == entry.end() || !(pieces->is_array() || pieces->is_string())) {
				a_diags.Error(source, where + ": expected \"id\" (lower case letters, digits, '-'), \"name\" and \"pieces\" (kept verbatim)");
				out.unparsed.push_back(entry);
				continue;
			}
			if (!ids.insert(id->get<std::string>()).second) {
				a_diags.Warn(source, where + ": a second outfit \"" + id->get<std::string>() + "\" (kept verbatim, the first is used)");
				out.unparsed.push_back(entry);
				continue;
			}
			Outfit o;
			o.id = id->get<std::string>();
			o.name = name->get<std::string>();
			if (auto list = detail::ReadStringList(*pieces, a_source, where + ".pieces", a_diags)) {
				for (const auto& text : *list) {
					if (auto f = FormRef::Parse(text)) {
						o.pieces.push_back(std::move(*f));
					} else {
						a_diags.Error(source, where + ".pieces: invalid form reference \"" + text + "\" (kept verbatim, ignored): " + FormRefError(text));
						o.unparsedPieces.push_back(text);
					}
				}
			}
			for (const auto& [key, value] : entry.items()) {
				if (key != "id" && key != "name" && key != "pieces") {
					a_diags.Warn(source, where + "." + key + ": unknown field (preserved)");
					o.extra[key] = value;
				}
			}
			out.outfits.push_back(std::move(o));
		}
		return out;
	}

	std::optional<OutfitList> ParseOutfitsText(std::string_view a_text, std::string_view a_source, Diagnostics& a_diags)
	{
		const auto source = std::string(a_source);
		auto       doc = detail::ParseJson(a_text, a_source, a_diags);
		if (!doc) {
			return std::nullopt;
		}
		if (!doc->is_object()) {
			a_diags.Error(source, "expected an object");
			return std::nullopt;
		}
		if (const auto schema = doc->find("$schema"); schema != doc->end() && (!schema->is_string() || schema->get<std::string>() != kOutfitsSchema)) {
			a_diags.Error(source, std::format("$schema: expected \"{}\"", kOutfitsSchema));
			return std::nullopt;
		}
		const auto list = doc->find("outfits");
		if (list == doc->end()) {
			return OutfitList{};
		}
		if (!list->is_array()) {
			a_diags.Error(source, "outfits: expected a list");
			return std::nullopt;
		}
		return ParseOutfitEntries(*list, a_source, "outfits", a_diags);
	}

	ojson OutfitEntriesToJson(const OutfitList& a_list)
	{
		ojson out = ojson::array();
		for (const auto& o : a_list.outfits) {
			ojson e = ojson::object();
			e["id"] = o.id;
			e["name"] = o.name;
			ojson pieces = ojson::array();
			for (const auto& p : o.pieces) {
				pieces.push_back(p.ToString());
			}
			for (const auto& p : o.unparsedPieces) {
				pieces.push_back(p);
			}
			e["pieces"] = std::move(pieces);
			for (const auto& [key, value] : o.extra.items()) {
				e[key] = ToOrdered(value);
			}
			out.push_back(std::move(e));
		}
		for (const auto& u : a_list.unparsed) {
			out.push_back(ToOrdered(u));
		}
		return out;
	}

	std::string SerializeOutfits(const OutfitList& a_list)
	{
		ojson doc = ojson::object();
		doc["$schema"] = std::string(kOutfitsSchema);
		doc["outfits"] = OutfitEntriesToJson(a_list);
		return detail::Dump(doc);
	}

	const Outfit* FindOutfit(const OutfitList& a_list, std::string_view a_id) noexcept
	{
		const auto it = std::ranges::find(a_list.outfits, a_id, &Outfit::id);
		return it == a_list.outfits.end() ? nullptr : &*it;
	}

	Outfit* FindOutfit(OutfitList& a_list, std::string_view a_id) noexcept
	{
		const auto it = std::ranges::find(a_list.outfits, a_id, &Outfit::id);
		return it == a_list.outfits.end() ? nullptr : &*it;
	}

	bool SamePieces(std::span<const FormRef> a_lhs, std::span<const FormRef> a_rhs)
	{
		return PieceSet(a_lhs) == PieceSet(a_rhs);
	}

	const Outfit* OutfitWithPieces(const OutfitList& a_list, std::span<const FormRef> a_pieces) noexcept
	{
		if (a_pieces.empty()) {
			return nullptr;
		}
		const auto want = PieceSet(a_pieces);
		const auto it = std::ranges::find_if(a_list.outfits, [&](const Outfit& o) { return o.unparsedPieces.empty() && PieceSet(o.pieces) == want; });
		return it == a_list.outfits.end() ? nullptr : &*it;
	}

	std::optional<std::string> OutfitNameProblem(const OutfitList& a_list, std::string_view a_name, std::string_view a_self)
	{
		const auto name = Trim(a_name);
		if (name.empty()) {
			return std::string("Name the outfit first");
		}
		const auto folded = FoldName(name);
		for (const auto& o : a_list.outfits) {
			if (o.id != a_self && FoldName(Trim(o.name)) == folded) {
				return std::format("An outfit named {} already exists", o.name);
			}
		}
		return std::nullopt;
	}

	void WearOutfit(DisplayBinding& a_binding, const Outfit& a_outfit)
	{
		ForgetLearnedDisplay(a_binding);
		a_binding.items = a_outfit.pieces;
		a_binding.unparsedItems.clear();
		a_binding.only = true;
		a_binding.outfit = a_outfit.id;
		a_binding.set.reset();
		a_binding.categories.clear();
	}

	bool HasOwnOutfit(const DisplayBinding& a_binding) noexcept
	{
		return a_binding.only && !a_binding.set && !a_binding.items.empty();
	}

	const Outfit* WornOutfit(const DisplayBinding& a_binding, const OutfitList& a_list) noexcept
	{
		if (!HasOwnOutfit(a_binding) || a_binding.outfit.empty()) {
			return nullptr;
		}
		const auto* o = FindOutfit(a_list, a_binding.outfit);
		return o && SamePieces(o->pieces, a_binding.items) ? o : nullptr;
	}

	std::size_t CarryOutfits(Layout& a_layout, const OutfitList& a_list)
	{
		std::set<std::string> worn;
		for (const auto& d : a_layout.displays) {
			if (const auto* o = WornOutfit(d, a_list)) {
				worn.insert(o->id);
			}
		}
		OutfitList carried;
		for (const auto& o : a_list.outfits) {
			if (worn.contains(o.id)) {
				carried.outfits.push_back(o);
			}
		}
		a_layout.outfits = json::parse(OutfitEntriesToJson(carried).dump());
		return carried.outfits.size();
	}

	OutfitList CarriedOutfits(const Layout& a_layout, std::string_view a_source, Diagnostics& a_diags)
	{
		if (!a_layout.outfits.is_array() || a_layout.outfits.empty()) {
			return {};
		}
		auto list = ParseOutfitEntries(a_layout.outfits, a_source, "outfits", a_diags);
		list.unparsed = json::array();  // nothing to import from an entry that cannot be read
		return list;
	}

	OutfitImport ImportOutfits(OutfitList& a_list, const OutfitList& a_carried)
	{
		OutfitImport result;
		for (const auto& carried : a_carried.outfits) {
			if (const auto* same = FindOutfit(a_list, carried.id); same && SamePieces(same->pieces, carried.pieces)) {
				continue;  // the player's own: kept as the player has it
			}
			if (const auto* saved = OutfitWithPieces(a_list, carried.pieces)) {
				result.relinked.emplace(carried.id, saved->id);  // saved before under another id
				continue;
			}
			auto copy = carried;
			const auto taken = [&](std::string_view a_id) { return FindOutfit(a_list, a_id) != nullptr; };
			if (taken(copy.id)) {
				copy.id = NewOutfitId(copy.name, taken);
				result.relinked.emplace(carried.id, copy.id);
			}
			const auto base = Trim(copy.name);
			for (int n = 2; OutfitNameProblem(a_list, copy.name); ++n) {
				copy.name = std::format("{} ({})", base, n);
			}
			a_list.outfits.push_back(std::move(copy));
			++result.added;
		}
		return result;
	}

	void RelinkOutfits(Layout& a_layout, const std::map<std::string, std::string>& a_relinked)
	{
		if (a_relinked.empty()) {
			return;
		}
		for (auto& d : a_layout.displays) {
			if (const auto it = a_relinked.find(d.outfit); !d.outfit.empty() && it != a_relinked.end()) {
				d.outfit = it->second;
			}
		}
	}
}
