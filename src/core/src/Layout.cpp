#include "dova/core/Layout.h"

#include <algorithm>
#include <set>
#include <utility>

#include "JsonUtil.h"
#include "dova/core/Category.h"
#include "dova/core/HomeStock.h"
#include "dova/core/Version.h"

namespace dova::core
{
	using detail::json;
	using ojson = nlohmann::ordered_json;

	namespace
	{
		// The "kind" error, from the DisplayKind table: 'expected one of rack, ..., bookshelf', with a near miss.
		std::string DisplayKindError(const json& a_value)
		{
			std::string                   message = "expected one of ";
			std::vector<std::string_view> kinds;
			for (auto k = std::to_underlying(DisplayKind::Rack); k <= std::to_underlying(DisplayKind::Bookshelf); ++k) {
				kinds.push_back(DisplayKindName(static_cast<DisplayKind>(k)));
				message += (kinds.size() > 1 ? ", " : "") + std::string(kinds.back());
			}
			message += " (kept verbatim, ignored)";
			if (a_value.is_string()) {
				const auto text = a_value.get<std::string>();
				auto       hint = detail::DidYouMean(text, kinds);
				if (hint.empty() && (ToLower(text).find("book") != std::string::npos || ToLower(text).find("shel") != std::string::npos)) {
					hint = "; did you mean \"" + std::string(DisplayKindName(DisplayKind::Bookshelf)) + "\"?";  // "bookcase", "shelf"
				}
				message += hint;
			}
			return message;
		}

		ojson ToOrdered(const json& a_value)
		{
			switch (a_value.type()) {
			case json::value_t::null:
				return ojson(nullptr);
			case json::value_t::boolean:
				return ojson(a_value.get<bool>());
			case json::value_t::number_integer:
				return ojson(a_value.get<std::int64_t>());
			case json::value_t::number_unsigned:
				return ojson(a_value.get<std::uint64_t>());
			case json::value_t::number_float:
				return ojson(a_value.get<double>());
			case json::value_t::string:
				return ojson(a_value.get_ref<const std::string&>());
			case json::value_t::array: {
				ojson out = ojson::array();
				for (const auto& elem : a_value) {
					out.push_back(ToOrdered(elem));
				}
				return out;
			}
			case json::value_t::object: {
				ojson out = ojson::object();
				for (const auto& [k, v] : a_value.items()) {
					out[k] = ToOrdered(v);
				}
				return out;
			}
			default:
				return ojson::parse(a_value.dump());
			}
		}

		// Appends `a_extra`'s keys that `a_out` does not already have.
		void AppendExtra(ojson& a_out, const json& a_extra)
		{
			if (!a_extra.is_object()) {
				return;
			}
			for (const auto& [key, value] : a_extra.items()) {
				if (!a_out.contains(key)) {
					a_out[key] = ToOrdered(value);
				}
			}
		}

		std::optional<std::int32_t> ReadInt32(const json& a_value)
		{
			if (!a_value.is_number_integer()) {
				return std::nullopt;
			}
			const auto v = a_value.get<std::int64_t>();
			if (v < INT32_MIN || v > INT32_MAX) {
			return std::nullopt;
			}
			return static_cast<std::int32_t>(v);
		}

		// `a_where` names the entry ("keep.always[1]").
		void ValidateKeepEntry(const std::string& a_entry, const std::string& a_source, const std::string& a_where, Diagnostics& a_diags)
		{
			if (KeepSelector::Parse(a_entry).kind == KeepSelector::Kind::Invalid) {
				// A '|' means a form reference was meant: say what is wrong with it.
				const auto err = a_entry.find('|') != std::string::npos ? FormRefError(a_entry) : std::string();
				const auto why = err.empty() ? err : ": " + err;
				a_diags.Warn(a_source, a_where + ": \"" + a_entry + "\" is not a token, form reference or category pattern (kept, but ignored)" + why);
			}
		}

		void ValidateKeepList(const std::vector<std::string>& a_list, const std::string& a_source, const std::string& a_where, Diagnostics& a_diags)
		{
			for (std::size_t i = 0; i < a_list.size(); ++i) {
				ValidateKeepEntry(a_list[i], a_source, a_where + "[" + std::to_string(i) + "]", a_diags);
			}
		}

		// A counted entry (an `always` object, a restock target, or with `a_legacy` an older file's quota rule).
		std::optional<QuotaRule> ParseQuotaRule(const json& a_value, const std::string& a_source, const std::string& a_where, Diagnostics& a_diags,
			bool a_legacy = false)
		{
			if (!a_value.is_object()) {
				a_diags.Error(a_source, a_where + ": expected an object, got " + detail::TypeName(a_value));
				return std::nullopt;
			}
			QuotaRule rule;
			bool      ok = true;
			bool      haveQuota = false;
			for (const auto& [key, value] : a_value.items()) {
				const auto where = a_where + "." + key;
				if (key == "category") {
					if (!value.is_string() || !IsValidCategoryPattern(value.get<std::string>())) {
						a_diags.Error(a_source, where + ": expected a category pattern string");
						ok = false;
					} else {
						rule.category = value.get<std::string>();
					}
				} else if (key == "keywordsAny") {
					if (auto list = detail::ReadStringList(value, a_source, where, a_diags)) {
						rule.keywordsAny = std::move(*list);
					} else {
						ok = false;
					}
				} else if (key == "forms") {
					if (auto list = detail::ReadStringList(value, a_source, where, a_diags)) {
						std::vector<FormRef> forms;
						for (const auto& s : *list) {
							if (auto ref = FormRef::Parse(s)) {
								forms.push_back(std::move(*ref));
							} else {
								a_diags.Error(a_source, where + ": invalid form reference \"" + s + "\": " + FormRefError(s));
								ok = false;
							}
						}
						rule.forms = std::move(forms);
					} else {
						ok = false;
					}
				} else if (key == "count" || key == "quota") {  // "quota": the older name, read forever
					if (auto q = ReadInt32(value); q && *q >= 0) {
						rule.quota = *q;
						haveQuota = true;
					} else {
						a_diags.Error(a_source, where + ": expected a non-negative integer");
						ok = false;
					}
				} else if (key == "restock" && a_legacy) {
					// An older file's quota: `"restock": true` made it a restock target (DESIGN §8.3).
					if (value.is_boolean()) {
						rule.restock = value.get<bool>();
					} else {
						a_diags.Warn(a_source, where + ": expected true or false (kept, not a restock target)");
						rule.extra[key] = value;
					}
				} else {
					if (key != "note") {  // a comment, as on containers and displays
						a_diags.Warn(a_source, where + ": unknown field (preserved)" +
							(a_legacy ? detail::DidYouMean(key, { "category", "keywordsAny", "forms", "quota", "restock" }) : detail::DidYouMean(key, { "category", "keywordsAny", "forms", "count" })));
					}
					rule.extra[key] = value;
				}
			}
			if (!haveQuota && ok) {
				a_diags.Error(a_source, a_where + ": missing \"count\"");
				ok = false;
			}
			if (!rule.category && !rule.keywordsAny && !rule.forms && ok) {
				a_diags.Error(a_source, a_where + ": needs at least one of \"category\", \"keywordsAny\", \"forms\"");
				ok = false;
			}
			if (!ok) {
				return std::nullopt;
			}
			return rule;
		}

		ojson QuotaRuleToJson(const QuotaRule& a_rule)
		{
			ojson out = ojson::object();
			if (a_rule.category) {
				out["category"] = *a_rule.category;
			}
			if (a_rule.keywordsAny) {
				out["keywordsAny"] = *a_rule.keywordsAny;
			}
			if (a_rule.forms) {
				ojson forms = ojson::array();
				for (const auto& f : *a_rule.forms) {
					forms.push_back(f.ToString());
				}
				out["forms"] = std::move(forms);
			}
			out["count"] = a_rule.quota;  // a restock target is told by the list it is in, never by a flag
			AppendExtra(out, a_rule.extra);
			return out;
		}

		std::optional<ContainerBinding> ParseContainer(const json& a_value, const std::string& a_source, const std::string& a_where, Diagnostics& a_diags)
		{
			if (!a_value.is_object()) {
				a_diags.Error(a_source, a_where + ": expected an object, got " + detail::TypeName(a_value) + " (kept verbatim)");
				return std::nullopt;
			}
			const auto refIt = a_value.find("ref");
			if (refIt == a_value.end() || !refIt->is_string()) {
				a_diags.Error(a_source, a_where + ": missing \"ref\" (kept verbatim)");
				return std::nullopt;
			}
			auto ref = FormRef::Parse(refIt->get<std::string>());
			if (!ref) {
				a_diags.Error(a_source, a_where + ".ref: invalid form reference \"" + refIt->get<std::string>() + "\" (kept verbatim): " + FormRefError(refIt->get<std::string>()));
				return std::nullopt;
			}

			ContainerBinding c;
			c.ref = std::move(*ref);
			for (const auto& [key, value] : a_value.items()) {
				const auto where = a_where + "." + key;
				if (key == "ref") {
					continue;
				}
				if (key == "label" && value.is_string()) {
					c.label = value.get<std::string>();
				} else if (key == "note" && value.is_string()) {
					c.note = value.get<std::string>();
				} else if (key == "ignored" && value.is_boolean()) {
					c.ignored = value.get<bool>();
				} else if (key == "sell" && value.is_boolean()) {
					c.sell = value.get<bool>();
				} else if (key == "categories" && (value.is_array() || value.is_string())) {
					if (auto list = detail::ReadStringList(value, a_source, where, a_diags)) {
						c.categories = std::move(*list);
						for (const auto& p : c.categories) {
							if (!IsValidCategoryPattern(p)) {
								a_diags.Warn(a_source, where + ": invalid category pattern \"" + p + "\" (kept, never matches)");
							}
						}
					}
				} else if (key == "forms" && (value.is_array() || value.is_string())) {
					if (auto list = detail::ReadStringList(value, a_source, where, a_diags)) {
						for (const auto& s : *list) {
							if (auto f = FormRef::Parse(s)) {
								c.forms.push_back(std::move(*f));
							} else {
								a_diags.Error(a_source, where + ": invalid form reference \"" + s + "\" (kept verbatim, ignored): " + FormRefError(s));
								c.unparsedForms.push_back(s);
							}
						}
					}
				} else {
					if (key == "label" || key == "note" || key == "ignored" || key == "sell" || key == "categories" || key == "forms") {
						a_diags.Error(a_source, where + ": unexpected type " + detail::TypeName(value) + " (kept verbatim, ignored)");
					} else {
						a_diags.Warn(a_source, where + ": unknown field (preserved)" + detail::DidYouMean(key, { "ref", "label", "note", "ignored", "sell", "categories", "forms" }));
					}
					c.extra[key] = value;
				}
			}
			return c;
		}

		ojson ContainerToJson(const ContainerBinding& a_c)
		{
			ojson out = ojson::object();
			out["ref"] = a_c.ref.ToString();
			if (!a_c.label.empty()) {
				out["label"] = a_c.label;
			}
			if (!a_c.categories.empty()) {
				out["categories"] = a_c.categories;
			}
			if (!a_c.forms.empty() || !a_c.unparsedForms.empty()) {
				ojson forms = ojson::array();
				for (const auto& f : a_c.forms) {
					forms.push_back(f.ToString());
				}
				for (const auto& s : a_c.unparsedForms) {
					forms.push_back(s);
				}
				out["forms"] = std::move(forms);
			}
			if (a_c.ignored) {
				out["ignored"] = true;
			}
			if (a_c.sell) {
				out["sell"] = true;
			}
			if (!a_c.note.empty()) {
				out["note"] = a_c.note;
			}
			AppendExtra(out, a_c.extra);
			return out;
		}

		std::optional<DisplayBinding> ParseDisplay(const json& a_value, const std::string& a_source, const std::string& a_where, Diagnostics& a_diags)
		{
			if (!a_value.is_object()) {
				a_diags.Error(a_source, a_where + ": expected an object, got " + detail::TypeName(a_value) + " (kept verbatim)");
				return std::nullopt;
			}
			const auto refIt = a_value.find("ref");
			if (refIt == a_value.end() || !refIt->is_string()) {
				a_diags.Error(a_source, a_where + ": missing \"ref\" (kept verbatim)");
				return std::nullopt;
			}
			auto ref = FormRef::Parse(refIt->get<std::string>());
			if (!ref) {
				a_diags.Error(a_source, a_where + ".ref: invalid form reference \"" + refIt->get<std::string>() + "\" (kept verbatim): " + FormRefError(refIt->get<std::string>()));
				return std::nullopt;
			}

			DisplayBinding d;
			d.ref = std::move(*ref);
			for (const auto& [key, value] : a_value.items()) {
				const auto where = a_where + "." + key;
				if (key == "ref") {
					continue;
				}
				if (key == "kind" && value.is_string() && ParseDisplayKind(value.get<std::string>())) {
					d.kind = ParseDisplayKind(value.get<std::string>());
				} else if (key == "label" && value.is_string()) {
					d.label = value.get<std::string>();
				} else if (key == "note" && value.is_string()) {
					d.note = value.get<std::string>();
				} else if (key == "categories" && (value.is_array() || value.is_string())) {
					if (auto list = detail::ReadStringList(value, a_source, where, a_diags)) {
						d.categories = std::move(*list);
						for (const auto& p : d.categories) {
							if (!IsValidCategoryPattern(p)) {
								a_diags.Warn(a_source, where + ": invalid category pattern \"" + p + "\" (kept, never matches)");
							}
						}
					}
				} else if (key == "ignored" && value.is_boolean()) {
					d.ignored = value.get<bool>();
				} else if (key == "items" && (value.is_array() || value.is_string())) {
					if (auto list = detail::ReadStringList(value, a_source, where, a_diags)) {
						for (const auto& s : *list) {
							if (auto f = FormRef::Parse(s)) {
								d.items.push_back(std::move(*f));
							} else {
								a_diags.Error(a_source, where + ": invalid form reference \"" + s + "\" (kept verbatim, ignored): " + FormRefError(s));
								d.unparsedItems.push_back(s);
							}
						}
					}
				} else if (key == "only" && value.is_boolean()) {
					d.only = value.get<bool>();
				} else if (key == "set" && value.is_string() && FormRef::Parse(value.get<std::string>())) {
					d.set = FormRef::Parse(value.get<std::string>());
				} else if (key == "outfit" && value.is_string() && !value.get<std::string>().empty()) {
					d.outfit = value.get<std::string>();  // the saved outfit its items came from (Outfit.h)
				} else if (key == "learned" && value.is_array()) {
					// What the player placed on it by hand (DESIGN §8.4, Learned displays); [] is learned empty.
					d.learned.emplace();
					for (const auto& v : value) {
						if (auto f = v.is_string() ? FormRef::Parse(v.get<std::string>()) : std::nullopt) {
							d.learned->push_back(std::move(*f));
						} else {
							a_diags.Error(a_source, where + ": invalid form reference " + v.dump() + " (kept verbatim, ignored)");
							d.unparsedLearned.push_back(v.is_string() ? v.get<std::string>() : v.dump());
						}
					}
				} else if (key == "putBack" && value.is_boolean()) {
					d.putBack = value.get<bool>();
				} else {
					if (key == "kind") {
						a_diags.Error(a_source, where + ": " + DisplayKindError(value));
					} else if (key == "set") {
						a_diags.Error(a_source, where + ": expected a form reference to a piece of the set (kept verbatim, ignored)");
					} else if (key == "label" || key == "note" || key == "ignored" || key == "items" || key == "categories" || key == "only" || key == "outfit" ||
							   key == "learned" || key == "putBack") {
						a_diags.Error(a_source, where + ": unexpected type " + detail::TypeName(value) + " (kept verbatim, ignored)");
					} else {
						a_diags.Warn(a_source, where + ": unknown field (preserved)" + detail::DidYouMean(key, { "ref", "kind", "label", "note", "categories", "ignored", "items", "only", "outfit", "set", "learned", "putBack" }));
					}
					d.extra[key] = value;
				}
			}
			return d;
		}

		ojson DisplayToJson(const DisplayBinding& a_d)
		{
			ojson out = ojson::object();
			out["ref"] = a_d.ref.ToString();
			if (a_d.kind) {
				out["kind"] = DisplayKindName(*a_d.kind);
			}
			if (!a_d.label.empty()) {
				out["label"] = a_d.label;
			}
			if (!a_d.categories.empty()) {
				out["categories"] = a_d.categories;
			}
			if (!a_d.items.empty() || !a_d.unparsedItems.empty()) {
				ojson items = ojson::array();
				for (const auto& f : a_d.items) {
					items.push_back(f.ToString());
				}
				for (const auto& s : a_d.unparsedItems) {
					items.push_back(s);
				}
				out["items"] = std::move(items);
			}
			if (a_d.only) {
				out["only"] = true;
			}
			if (!a_d.outfit.empty()) {
				out["outfit"] = a_d.outfit;
			}
			if (a_d.set) {
				out["set"] = a_d.set->ToString();
			}
			if (a_d.ignored) {
				out["ignored"] = true;
			}
			if (a_d.learned || !a_d.unparsedLearned.empty()) {
				ojson learned = ojson::array();
				for (const auto& f : a_d.learned.value_or(std::vector<FormRef>{})) {
					learned.push_back(f.ToString());
				}
				for (const auto& s : a_d.unparsedLearned) {
					learned.push_back(s);
				}
				out["learned"] = std::move(learned);
			}
			if (a_d.putBack) {
				out["putBack"] = true;
			}
			if (!a_d.note.empty()) {
				out["note"] = a_d.note;
			}
			AppendExtra(out, a_d.extra);
			return out;
		}

		std::optional<FormRef> ReadFormRefField(const json& a_value, const std::string& a_source, const std::string& a_where, Diagnostics& a_diags)
		{
			if (!a_value.is_string()) {
				a_diags.Error(a_source, a_where + ": expected a form reference string (kept verbatim)");
				return std::nullopt;
			}
			auto ref = FormRef::Parse(a_value.get<std::string>());
			if (!ref) {
				a_diags.Error(a_source, a_where + ": invalid form reference \"" + a_value.get<std::string>() + "\" (kept verbatim): " + FormRefError(a_value.get<std::string>()));
			}
			return ref;
		}
	}

	KeepSelector KeepSelector::Parse(std::string_view a_text)
	{
		KeepSelector s;
		if (IEquals(a_text, "equipped")) {
			s.kind = Kind::Equipped;
		} else if (IEquals(a_text, "favorited")) {
			s.kind = Kind::Favorited;
		} else if (IEquals(a_text, "quest")) {
			s.kind = Kind::Quest;
		} else if (a_text.find('|') != std::string_view::npos) {
			if (auto ref = FormRef::Parse(a_text)) {
				s.kind = Kind::Form;
				s.form = std::move(*ref);
			}
		} else if (IsValidCategoryPattern(a_text)) {
			s.kind = Kind::Category;
			s.pattern = std::string(a_text);
		}
		return s;
	}

	const ContainerBinding* Layout::FindContainer(const FormRef& a_ref) const
	{
		const auto it = std::ranges::find_if(containers, [&](const ContainerBinding& c) { return c.ref == a_ref; });
		return it == containers.end() ? nullptr : &*it;
	}

	ContainerBinding* Layout::FindContainer(const FormRef& a_ref)
	{
		const auto it = std::ranges::find_if(containers, [&](const ContainerBinding& c) { return c.ref == a_ref; });
		return it == containers.end() ? nullptr : &*it;
	}

	const DisplayBinding* Layout::FindDisplay(const FormRef& a_ref) const
	{
		const auto it = std::ranges::find_if(displays, [&](const DisplayBinding& d) { return d.ref == a_ref; });
		return it == displays.end() ? nullptr : &*it;
	}

	DisplayBinding* Layout::FindDisplay(const FormRef& a_ref)
	{
		const auto it = std::ranges::find_if(displays, [&](const DisplayBinding& d) { return d.ref == a_ref; });
		return it == displays.end() ? nullptr : &*it;
	}

	bool Layout::IsSellChest(const FormRef& a_ref) const
	{
		const auto* c = FindContainer(a_ref);
		return c && c->sell && !c->ignored && !IsAnyMaster(a_ref);
	}

	bool Layout::HasSellChest() const
	{
		return std::ranges::any_of(containers, [&](const ContainerBinding& c) { return c.sell && !c.ignored && !IsAnyMaster(c.ref); });
	}

	// --- Keep config -------------------------------------------------------------------------------

	std::optional<KeepConfig> ParseKeepConfig(const json& a_value, std::string_view a_source, Diagnostics& a_diags)
	{
		const std::string source(a_source);
		if (!a_value.is_object()) {
			a_diags.Error(source, "keep: expected an object, got " + detail::TypeName(a_value));
			return std::nullopt;
		}
		KeepConfig keep;
		const auto unparsed = [&](const std::string& a_key, const json& a_entry) {
			if (!keep.unparsed.contains(a_key)) {
				keep.unparsed[a_key] = json::array();
			}
			keep.unparsed[a_key].push_back(a_entry);
		};
		for (const auto& [key, value] : a_value.items()) {
			const auto where = "keep." + key;
			if (key == "inherit") {
				if (value.is_boolean()) {
					keep.inherit = value.get<bool>();
				} else {
					a_diags.Error(source, where + ": expected true or false (kept verbatim; inherit defaults to true)");
					keep.extra[key] = value;
				}
			} else if (key == "never") {
				auto list = detail::ReadStringList(value, source, where, a_diags);
				if (!list) {
					keep.extra[key] = value;
					continue;
				}
				ValidateKeepList(*list, source, where, a_diags);
				keep.never = std::move(*list);
			} else if (key == "always") {
				// A thing (all of it) or a counted entry ({"category": "ammo.arrows", "count": 10}); one entry may stand alone.
				if (!value.is_array() && !value.is_string() && !value.is_object()) {
					a_diags.Error(source, where + ": expected a list (kept verbatim)");
					keep.extra[key] = value;
					continue;
				}
				const json list = value.is_array() ? value : json::array({ value });
				for (std::size_t i = 0; i < list.size(); ++i) {
					const auto at = value.is_array() ? where + "[" + std::to_string(i) + "]" : where;
					if (list[i].is_string()) {
						keep.always.push_back(list[i].get<std::string>());
						ValidateKeepEntry(keep.always.back(), source, at, a_diags);
					} else if (auto rule = ParseQuotaRule(list[i], source, at, a_diags)) {
						keep.quotas.push_back(std::move(*rule));
					} else {
						unparsed(key, list[i]);
					}
				}
			} else if (key == "restock" || key == "quotas" || key == "rules") {
				// Restock targets; or an older file's quotas, whose "restock": true ones are targets and the others counted keeps.
				const bool legacy = key != "restock";
				if (!value.is_array()) {
					a_diags.Error(source, where + ": expected an array (kept verbatim)");
					keep.extra[key] = value;
					continue;
				}
				for (std::size_t i = 0; i < value.size(); ++i) {
					if (auto rule = ParseQuotaRule(value[i], source, where + "[" + std::to_string(i) + "]", a_diags, legacy)) {
						rule->restock = legacy ? rule->restock : true;
						keep.quotas.push_back(std::move(*rule));
					} else {
						unparsed(key, value[i]);
					}
				}
			} else {
				a_diags.Warn(source, where + ": unknown field (preserved)" + detail::DidYouMean(key, { "inherit", "always", "never", "restock" }));
				keep.extra[key] = value;
			}
		}
		return keep;
	}

	bool KeepDropsAllRules(const KeepConfig* a_before, const KeepConfig* a_next) noexcept
	{
		return a_before && a_before->HasRules() && !(a_next && a_next->HasRules());
	}

	ojson KeepConfigToJson(const KeepConfig& a_keep)
	{
		ojson out = ojson::object();
		if (a_keep.inherit) {
			out["inherit"] = *a_keep.inherit;
		}
		// One list per kind, each in file order: things, then counted entries, then what didn't parse.
		const auto list = [&](std::string_view a_key, ojson a_list) {
			if (const auto bad = a_keep.unparsed.find(std::string(a_key)); bad != a_keep.unparsed.end()) {
				for (const auto& e : *bad) {
					a_list.push_back(ToOrdered(e));
				}
			}
			if (!a_list.empty()) {
				out[std::string(a_key)] = std::move(a_list);
			}
		};
		ojson always = ojson::array();
		for (const auto& a : a_keep.always) {
			always.push_back(a);
		}
		ojson restock = ojson::array();
		for (const auto& q : a_keep.quotas) {
			(q.restock ? restock : always).push_back(QuotaRuleToJson(q));
		}
		list("always", std::move(always));
		if (!a_keep.never.empty()) {
			out["never"] = a_keep.never;
		}
		list("restock", std::move(restock));
		list("quotas", ojson::array());  // an older file's rules that don't parse, kept where they were
		list("rules", ojson::array());
		AppendExtra(out, a_keep.extra);
		return out;
	}

	// --- Layout ------------------------------------------------------------------------------------

	std::optional<Layout> ParseLayout(const json& a_doc, std::string_view a_source, Diagnostics& a_diags)
	{
		const std::string source(a_source);
		if (!a_doc.is_object()) {
			a_diags.Error(source, "expected a JSON object at the top level");
			return std::nullopt;
		}
		if (const auto it = a_doc.find("$schema"); it == a_doc.end()) {
			a_diags.Warn(source, "missing \"$schema\"; assuming \"dovastash-layout-1\"");
		} else if (!it->is_string() || it->get<std::string>() != kLayoutSchema) {
			a_diags.Error(source, "unsupported \"$schema\" (expected \"dovastash-layout-1\")");
			return std::nullopt;
		}

		Layout layout;
		for (const auto& [key, value] : a_doc.items()) {
			if (key == "$schema") {
				continue;
			}
			if (key == "name" || key == "note" || key == "author" || key == "version" || key == "basedOn") {
				if (!value.is_string()) {
					a_diags.Error(source, key + ": expected a string (kept verbatim)");
					layout.extra[key] = value;
					continue;
				}
				auto s = value.get<std::string>();
				if (key == "name") {
					layout.name = std::move(s);
				} else if (key == "note") {
					layout.note = std::move(s);
				} else if (key == "author") {
					layout.author = std::move(s);
				} else if (key == "version") {
					if (!s.empty() && !SemVer::Parse(s)) {
						a_diags.Warn(source, "version \"" + s + "\" is not a semantic version; it sorts below every valid version");
					}
					layout.version = std::move(s);
				} else {
					layout.basedOn = std::move(s);
				}
			} else if (key == "autoFill" || key == "manualFill" || key == "fillDisplays") {
				// "autoFill": "All", "Off" or an array of switch names (["unique", "rack", "bookshelf"]; DisplayFill). The older
				// "fillDisplays" (a name, "All", "UniquesOnly", "Off", or an array of kinds, from before Uniques was a switch)
				// is read as that number and migrated (DisplayFillFromKinds); "autoFill" wins when a file has both.
				const bool older = key == "fillDisplays";
				std::optional<int> bits;
				const auto switchBits = [&](std::string_view a_name) -> std::optional<int> {
					if (older && IEquals(a_name, "UniquesOnly")) {
						return 32;  // Uniques only, the older mode
					}
					if (older && IEquals(a_name, kUniqueSwitchName)) {
						return std::nullopt;  // not a name the older key knew
					}
					const auto fill = ParseDisplayFill(a_name);
					if (!fill) {
						return std::nullopt;
					}
					return older && *fill == DisplayFill::All ? int{ kDisplayFillKinds } : static_cast<int>(*fill);
				};
				if (value.is_string()) {
					bits = switchBits(value.get<std::string>());
				} else if (value.is_array()) {
					bits = 0;
					for (const auto& k : value) {
						const auto one = k.is_string() ? switchBits(k.get<std::string>()) : std::nullopt;
						const bool aName = k.is_string() && (IEquals(k.get<std::string>(), "All") || IEquals(k.get<std::string>(), "Off"));
						if (!one || aName) {
							bits.reset();
							break;
						}
						*bits |= *one;
					}
				}
				if (older && a_doc.contains("autoFill")) {
					layout.extra[key] = value;  // superseded by "autoFill": kept as it was
				} else if (bits && key == "manualFill") {
					layout.manualFill = DisplayFillBits(*bits);
				} else if (bits) {
					layout.fillDisplays = older ? DisplayFillFromKinds(*bits) : DisplayFillBits(*bits);
				} else {
					a_diags.Error(source, older ? "fillDisplays: expected \"All\", \"UniquesOnly\", \"Off\" or a list of display kinds (kept verbatim)" :
					                              key + ": expected \"All\", \"Off\" or a list of display kinds and \"unique\" (kept verbatim)");
					layout.extra[key] = value;
				}
			} else if (key == kSetupSortedKey) {
				// Player-only bookkeeping lives in extra so it round-trips across versions.
				if (!value.is_boolean()) {
					a_diags.Warn(source, "setupSorted: expected true or false (kept verbatim, ignored)");
				}
				layout.extra[key] = value;
			} else if (key == "autoDraft") {
				if (value.is_boolean()) {
					layout.autoDraft = value.get<bool>();
				} else {
					a_diags.Error(source, "autoDraft: expected true or false (kept verbatim)");
					layout.extra[key] = value;
				}
			} else if (key == "priority") {
				if (auto p = ReadInt32(value)) {
					layout.priority = *p;
				} else {
					a_diags.Error(source, "priority: expected an integer (kept verbatim)");
					layout.extra[key] = value;
				}
			} else if (key == "requires" || key == "conflicts" || key == "replaces") {
				if (auto list = detail::ReadStringList(value, source, key, a_diags)) {
					(key == "requires" ? layout.requiredPlugins : key == "conflicts" ? layout.conflictPlugins : layout.replaces) = std::move(*list);
				} else {
					layout.extra[key] = value;
				}
			} else if (key == "cell" || key == "master") {
				if (auto ref = ReadFormRefField(value, source, key, a_diags)) {
					(key == "cell" ? layout.cell : layout.master) = std::move(*ref);
				} else {
					layout.extra[key] = value;
				}
			} else if (key == "cells") {
				// More cells of a multi-cell home (HomeCells.h). A value of the wrong type is kept verbatim.
				if (!ParseHomeCells(value, source, layout.cells, layout.unparsedCells, a_diags)) {
					layout.extra[key] = value;
				}
			} else if (key == "containers") {
				if (!value.is_array()) {
					// Unusable document: saving would replace the player's hand-edited data.
					a_diags.Error(source, "containers: expected an array, got " + detail::TypeName(value) + "; the file is left untouched");
					return std::nullopt;
				}
				for (std::size_t i = 0; i < value.size(); ++i) {
					auto c = ParseContainer(value[i], source, "containers[" + std::to_string(i) + "]", a_diags);
					if (!c) {
						layout.unparsedContainers.push_back(value[i]);
						continue;
					}
					if (layout.FindContainer(c->ref)) {
						// The first entry is the binding (FindContainer, the planner's availability check); a second one
						// is kept verbatim and never used, so the two cannot disagree on ignored / categories.
						a_diags.Warn(source, "containers[" + std::to_string(i) + "]: duplicate ref " + c->ref.ToString() + "; the first entry is used (this one is kept verbatim, ignored)");
						layout.unparsedContainers.push_back(value[i]);
						continue;
					}
					layout.containers.push_back(std::move(*c));
				}
			} else if (key == "displays") {
				if (!value.is_array()) {
					a_diags.Error(source, "displays: expected an array, got " + detail::TypeName(value) + "; the file is left untouched");
					return std::nullopt;
				}
				for (std::size_t i = 0; i < value.size(); ++i) {
					auto d = ParseDisplay(value[i], source, "displays[" + std::to_string(i) + "]", a_diags);
					if (!d) {
						layout.unparsedDisplays.push_back(value[i]);
						continue;
					}
					if (layout.FindDisplay(d->ref)) {
						a_diags.Warn(source, "displays[" + std::to_string(i) + "]: duplicate ref " + d->ref.ToString() + "; the first entry is used (this one is kept verbatim, ignored)");
						layout.unparsedDisplays.push_back(value[i]);
						continue;
					}
					layout.displays.push_back(std::move(*d));
				}
			} else if (key == "doors") {
				// Doors marked to restock when used, or never (Doors.h, DESIGN §8.7). Not a list: kept verbatim.
				if (!ParseDoorMarks(value, source, layout.doors, layout.unparsedDoors, a_diags)) {
					layout.extra[key] = value;
				}
			} else if (key == "keep") {
				if (auto keep = ParseKeepConfig(value, source, a_diags)) {
					layout.keep = std::move(*keep);
				} else {
					layout.extra[key] = value;
				}
			} else if (key == "learned") {
				if (!value.is_object()) {
					a_diags.Error(source, "learned: expected an object, got " + detail::TypeName(value) + "; the file is left untouched");
					return std::nullopt;
				}
				for (const auto& [formText, containerValue] : value.items()) {
					auto form = FormRef::Parse(formText);
					auto target = containerValue.is_string() ? FormRef::Parse(containerValue.get<std::string>()) : std::nullopt;
					if (!form || !target) {
						const auto reason = !form ? FormRefError(formText) : containerValue.is_string() ? FormRefError(containerValue.get<std::string>()) : std::string("expected a container reference");
						a_diags.Error(source, "learned[\"" + formText + "\"]: invalid form reference (kept verbatim): " + reason);
						layout.unparsedLearned[formText] = containerValue;
						continue;
					}
					if (!layout.learned.emplace(std::move(*form), std::move(*target)).second) {
						a_diags.Warn(source, "learned[\"" + formText + "\"]: duplicate entry (same form spelled differently); the first is used");
					}
				}
			} else if (key == "declined") {
				// Turned-down category suggestions (Learning.h): container ref -> category ids. A value of the
				// wrong shape is kept verbatim, never dropped.
				if (!value.is_object()) {
					a_diags.Error(source, "declined: expected an object, got " + detail::TypeName(value) + " (kept verbatim)");
					layout.extra[key] = value;
					continue;
				}
				for (const auto& [refText, idsValue] : value.items()) {
					auto ref = FormRef::Parse(refText);
					bool ok = ref.has_value() && idsValue.is_array();
					std::vector<std::string> ids;
					if (ok) {
						for (const auto& id : idsValue) {
							if (!id.is_string() || id.get<std::string>().empty()) {
								ok = false;
								break;
							}
							const auto text = id.get<std::string>();
							if (std::ranges::none_of(ids, [&](const std::string& e) { return IEquals(e, text); })) {
								ids.push_back(text);
							}
						}
					}
					if (!ok) {
						a_diags.Error(source, "declined[\"" + refText + "\"]: expected a container reference and a list of category ids (kept verbatim)" +
							(ref ? std::string() : ": " + FormRefError(refText)));
						layout.unparsedDeclined[refText] = idsValue;
						continue;
					}
					auto& list = layout.declined[*ref];
					for (auto& id : ids) {
						if (std::ranges::none_of(list, [&](const std::string& e) { return IEquals(e, id); })) {
							list.push_back(std::move(id));
						}
					}
				}
			} else if (key == "names") {
				// Names the player gave containers: reference -> name, exact text. A value of the wrong shape is kept
				// verbatim, never dropped.
				if (!value.is_object()) {
					a_diags.Error(source, "names: expected an object, got " + detail::TypeName(value) + " (kept verbatim)");
					layout.extra[key] = value;
					continue;
				}
				for (const auto& [refText, nameValue] : value.items()) {
					auto ref = FormRef::Parse(refText);
					if (!ref || !nameValue.is_string() || nameValue.get<std::string>().empty()) {
						a_diags.Error(source, "names[\"" + refText + "\"]: expected a container reference and a name (kept verbatim)" +
							(ref ? std::string() : ": " + FormRefError(refText)));
						layout.unparsedNames[refText] = nameValue;
						continue;
					}
					if (!layout.names.emplace(std::move(*ref), nameValue.get<std::string>()).second) {
						a_diags.Warn(source, "names[\"" + refText + "\"]: duplicate entry (same reference spelled differently); the first is used");
					}
				}
			} else if (key == "categories") {
				// The player filters a template carries (DESIGN §7.3): category entries, parsed where they are used.
				if (!value.is_array() || !std::ranges::all_of(value, [](const nlohmann::json& a_entry) { return a_entry.is_object(); })) {
					a_diags.Error(source, "categories: expected a list of category entries (kept verbatim)");
					layout.extra[key] = value;
					continue;
				}
				layout.categories = value;
			} else if (key == "outfits") {
				// The saved outfits a template carries (Outfit.h): Outfits.json entries, parsed where they are used.
				if (!value.is_array() || !std::ranges::all_of(value, [](const nlohmann::json& a_entry) { return a_entry.is_object(); })) {
					a_diags.Error(source, "outfits: expected a list of outfit entries (kept verbatim)");
					layout.extra[key] = value;
					continue;
				}
				layout.outfits = value;
			} else if (key == "hiddenTemplates") {
				// Templates the player removed from this home: a list of template sources. Anything else is kept
				// verbatim, never dropped (and then nothing is hidden, nor can be until it is fixed by hand).
				const bool ok = value.is_array() && std::ranges::all_of(value, [](const nlohmann::json& a_entry) {
					return a_entry.is_string() && !a_entry.get<std::string>().empty();
				});
				if (!ok) {
					a_diags.Error(source, "hiddenTemplates: expected a list of template files (kept verbatim)");
					layout.extra[key] = value;
					continue;
				}
				for (const auto& entry : value) {
					auto text = entry.get<std::string>();
					if (std::ranges::none_of(layout.hiddenTemplates, [&](const std::string& e) { return IEquals(e, text); })) {
						layout.hiddenTemplates.push_back(std::move(text));
					}
				}
			} else {
				a_diags.Warn(source, "unknown field \"" + key + "\" (preserved)" +
					detail::DidYouMean(key, { "$schema", "name", "note", "author", "version", "basedOn", "autoDraft", "priority", "requires", "conflicts", "replaces", "cell",
						"master", "cells", "containers", "displays", "autoFill", "manualFill", "doors", "keep", "categories", "learned", "declined", "names", "hiddenTemplates" }));
				layout.extra[key] = value;
			}
		}

		if (!layout.cell && !layout.extra.contains("cell")) {
			a_diags.Error(source, "missing \"cell\"");
		}
		ValidateHomeCells(layout.cell, layout.cells, source, a_diags, layout.master);
		if (layout.master) {
			if (const auto* c = layout.FindContainer(*layout.master); c && c->ignored) {
				a_diags.Warn(source, "the master container is also listed as ignored");
			}
			if (const auto* c = layout.FindContainer(*layout.master); c && c->sell) {
				a_diags.Warn(source, "the master container can't be the sell chest (\"sell\" ignored)");
			}
			if (const auto* c = layout.FindContainer(*layout.master); c && !c->ignored && !c->sell) {
				a_diags.Warn(source, "the master container is also listed in \"containers\" (its categories are used, it stays the catch-all)");
			}
		}
		for (std::size_t i = 0; i < layout.cells.size(); ++i) {
			const auto& area = layout.cells[i].master;
			if (!area || layout.IsMaster(*area)) {
				continue;
			}
			const auto where = "cells[" + std::to_string(i) + "].master";
			if (const auto* c = layout.FindContainer(*area); c && c->ignored) {
				a_diags.Warn(source, where + " is also listed as ignored");
			}
			if (const auto* c = layout.FindContainer(*area); c && c->sell) {
				a_diags.Warn(source, where + ": an area master can't be the sell chest (\"sell\" ignored)");
			}
			if (const auto* c = layout.FindContainer(*area); c && !c->ignored && !c->sell) {
				a_diags.Warn(source, where + ": an area master is also listed in \"containers\" (its categories are used, it stays the area's catch-all)");
			}
		}
		return layout;
	}

	std::optional<Layout> ParseLayoutText(std::string_view a_text, std::string_view a_source, Diagnostics& a_diags)
	{
		auto doc = detail::ParseJson(a_text, a_source, a_diags);
		if (!doc) {
			return std::nullopt;
		}
		return ParseLayout(*doc, a_source, a_diags);
	}

	ojson LayoutToJson(const Layout& a_layout)
	{
		ojson out = ojson::object();
		out["$schema"] = kLayoutSchema;
		// A scalar of the wrong type was kept verbatim in `extra` (ParseLayout): while the field is still at its
		// default it is written back as it was (AppendExtra, at the end), not replaced by the empty default.
		const auto verbatim = [&](const char* a_key) { return a_layout.extra.is_object() && a_layout.extra.contains(a_key); };
		if (a_layout.autoDraft) {
			out["autoDraft"] = true;  // first, so a person opening the file sees it (DESIGN §6.8)
		}
		if (!a_layout.name.empty() || !verbatim("name")) {
			out["name"] = a_layout.name;
		}
		if (!a_layout.note.empty()) {
			out["note"] = a_layout.note;
		}
		if (!a_layout.author.empty() || !verbatim("author")) {
			out["author"] = a_layout.author;
		}
		if (!a_layout.version.empty() || !verbatim("version")) {
			out["version"] = a_layout.version;
		}
		if (a_layout.priority != 0 || !verbatim("priority")) {
			out["priority"] = a_layout.priority;
		}
		if (!a_layout.requiredPlugins.empty()) {
			out["requires"] = a_layout.requiredPlugins;
		}
		if (!a_layout.conflictPlugins.empty()) {
			out["conflicts"] = a_layout.conflictPlugins;
		}
		if (!a_layout.replaces.empty()) {
			out["replaces"] = a_layout.replaces;
		}
		if (a_layout.cell) {
			out["cell"] = a_layout.cell->ToString();
		}
		if (!a_layout.cells.empty() || (a_layout.unparsedCells.is_array() && !a_layout.unparsedCells.empty())) {
			out["cells"] = HomeCellsToJson(a_layout.cells, a_layout.unparsedCells);
		}
		if (a_layout.master) {
			out["master"] = a_layout.master->ToString();
		}
		ojson containers = ojson::array();
		for (const auto& c : a_layout.containers) {
			containers.push_back(ContainerToJson(c));
		}
		for (const auto& c : a_layout.unparsedContainers) {
			containers.push_back(ToOrdered(c));
		}
		out["containers"] = std::move(containers);
		if (!a_layout.displays.empty() || !a_layout.unparsedDisplays.empty()) {
			ojson displays = ojson::array();
			for (const auto& d : a_layout.displays) {
				displays.push_back(DisplayToJson(d));
			}
			for (const auto& d : a_layout.unparsedDisplays) {
				displays.push_back(ToOrdered(d));
			}
			out["displays"] = std::move(displays);
		}
		const auto writeFill = [&](const char* key, const std::optional<DisplayFill>& fill) {
			if (!fill) {
				return;
			}
			if (const auto name = DisplayFillName(*fill); !name.empty()) {
				out[key] = name;
			} else {
				ojson switches = ojson::array();
				for (const auto one : DisplayFillSwitchNames(*fill)) {
					switches.push_back(one);
				}
				out[key] = std::move(switches);
			}
		};
		writeFill("autoFill", a_layout.fillDisplays);
		writeFill("manualFill", a_layout.manualFill);
		if (!a_layout.doors.empty() || (a_layout.unparsedDoors.is_array() && !a_layout.unparsedDoors.empty())) {
			out["doors"] = DoorMarksToJson(a_layout.doors, a_layout.unparsedDoors);
		}
		if (a_layout.keep) {
			out["keep"] = KeepConfigToJson(*a_layout.keep);
		}
		if (a_layout.categories.is_array() && !a_layout.categories.empty()) {
			out["categories"] = ToOrdered(a_layout.categories);
		}
		if (a_layout.outfits.is_array() && !a_layout.outfits.empty()) {
			out["outfits"] = ToOrdered(a_layout.outfits);
		}
		if (!a_layout.learned.empty() || !a_layout.unparsedLearned.empty()) {
			ojson learned = ojson::object();
			for (const auto& [form, container] : a_layout.learned) {
				learned[form.ToString()] = container.ToString();
			}
			AppendExtra(learned, a_layout.unparsedLearned);
			out["learned"] = std::move(learned);
		}
		if (!a_layout.declined.empty() || !a_layout.unparsedDeclined.empty()) {
			ojson declined = ojson::object();
			for (const auto& [container, ids] : a_layout.declined) {
				if (!ids.empty()) {
					declined[container.ToString()] = ids;
				}
			}
			AppendExtra(declined, a_layout.unparsedDeclined);
			if (!declined.empty()) {
				out["declined"] = std::move(declined);
			}
		}
		if (!a_layout.names.empty() || !a_layout.unparsedNames.empty()) {
			ojson names = ojson::object();
			for (const auto& [ref, name] : a_layout.names) {
				names[ref.ToString()] = name;
			}
			AppendExtra(names, a_layout.unparsedNames);
			out["names"] = std::move(names);
		}
		if (!a_layout.hiddenTemplates.empty()) {
			out["hiddenTemplates"] = a_layout.hiddenTemplates;
		}
		if (a_layout.basedOn) {
			out["basedOn"] = *a_layout.basedOn;
		}
		AppendExtra(out, a_layout.extra);
		return out;
	}

	std::string SerializeLayout(const Layout& a_layout)
	{
		return detail::Dump(LayoutToJson(a_layout));
	}

	bool SameSetup(const Layout& a_lhs, const Layout& a_rhs)
	{
		auto lhs = LayoutToJson(a_lhs);
		auto rhs = LayoutToJson(a_rhs);
		lhs.erase("cell");
		rhs.erase("cell");
		return lhs == rhs;
	}

	std::optional<Layout> LoadLayoutFile(const std::filesystem::path& a_path, std::string_view a_source, Diagnostics& a_diags)
	{
		std::string error;
		const auto text = ReadTextFile(a_path, &error);
		if (!text) {
			a_diags.Error(std::string(a_source), "cannot read file: " + error);
			return std::nullopt;
		}
		return ParseLayoutText(*text, a_source, a_diags);
	}

	bool SaveLayoutFile(const std::filesystem::path& a_path, const Layout& a_layout, bool a_inPlaceFallback, std::string* a_error)
	{
		return detail::WriteLayoutText(a_path, SerializeLayout(a_layout), a_inPlaceFallback, a_error);
	}

	std::string LayoutFileName(const FormRef& a_cell)
	{
		// "Skyrim.esm|0x000165A7" -> "Skyrim.esm_000165A7.json"
		auto text = a_cell.ToString();
		const auto bar = text.find("|0x");
		return text.substr(0, bar) + "_" + text.substr(bar + 3) + ".json";
	}
}
