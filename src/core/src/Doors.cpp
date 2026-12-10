#include "dova/core/Doors.h"

#include <algorithm>

#include "JsonUtil.h"

namespace dova::core
{
	using detail::json;
	using ojson = nlohmann::ordered_json;

	namespace
	{
		ojson ToOrdered(const json& a_value)
		{
			return ojson::parse(a_value.dump());
		}

		std::optional<DoorMark> ParseEntry(const json& a_value, const std::string& a_source, const std::string& a_where, Diagnostics& a_diags)
		{
			if (!a_value.is_object()) {
				a_diags.Error(a_source, a_where + ": expected an object with a door \"ref\", got " + detail::TypeName(a_value) + " (kept verbatim)");
				return std::nullopt;
			}
			const auto refIt = a_value.find("ref");
			if (refIt == a_value.end() || !refIt->is_string()) {
				a_diags.Error(a_source, a_where + ": missing \"ref\" (kept verbatim)");
				return std::nullopt;
			}
			auto ref = FormRef::Parse(refIt->get<std::string>());
			if (!ref) {
				a_diags.Error(a_source, a_where + ".ref: invalid form reference \"" + refIt->get<std::string>() + "\" (kept verbatim): " +
					FormRefError(refIt->get<std::string>()));
				return std::nullopt;
			}
			DoorMark mark{ std::move(*ref) };
			for (const auto& [key, value] : a_value.items()) {
				if (key == "ref") {
					continue;
				}
				if (key == "restock" && value.is_boolean()) {
					mark.restock = value.get<bool>() ? DoorRestock::Always : DoorRestock::Never;
				} else if (key == "label" && value.is_string()) {
					mark.label = value.get<std::string>();
				} else if (key == "note" && value.is_string()) {
					mark.note = value.get<std::string>();
				} else {
					if (key == "restock" || key == "label" || key == "note") {
						a_diags.Warn(a_source, a_where + "." + key + ": expected " + (key == "restock" ? "true or false" : "a string") + ", got " +
							detail::TypeName(value) + " (kept verbatim, ignored)");
					} else {
						a_diags.Warn(a_source, a_where + "." + key + ": unknown field (preserved)" + detail::DidYouMean(key, { "ref", "label", "restock", "note" }));
					}
					mark.extra[key] = value;
				}
			}
			return mark;
		}

		bool Bare(const DoorMark& a_mark)
		{
			return a_mark.restock == DoorRestock::Auto && a_mark.note.empty() && (!a_mark.extra.is_object() || a_mark.extra.empty());
		}
	}

	std::string_view DoorRestockName(DoorRestock a_mark) noexcept
	{
		switch (a_mark) {
		case DoorRestock::Always:
			return "always";
		case DoorRestock::Never:
			return "never";
		case DoorRestock::Auto:
		default:
			return "auto";
		}
	}

	std::optional<DoorRestock> ParseDoorRestock(std::string_view a_name) noexcept
	{
		for (const auto mark : { DoorRestock::Auto, DoorRestock::Always, DoorRestock::Never }) {
			if (IEquals(a_name, DoorRestockName(mark))) {
				return mark;
			}
		}
		return std::nullopt;
	}

	bool ParseDoorMarks(const json& a_value, std::string_view a_source, std::vector<DoorMark>& a_out, json& a_unparsed, Diagnostics& a_diags)
	{
		const std::string source(a_source);
		if (!a_unparsed.is_array()) {
			a_unparsed = json::array();
		}
		const auto add = [&](const json& a_entry, const std::string& a_where) {
			auto mark = ParseEntry(a_entry, source, a_where, a_diags);
			if (!mark) {
				a_unparsed.push_back(a_entry);
				return;
			}
			if (FindDoorMark(a_out, mark->ref)) {
				a_diags.Warn(source, a_where + ": duplicate ref " + mark->ref.ToString() + "; the first entry is used (this one is kept verbatim, ignored)");
				a_unparsed.push_back(a_entry);
				return;
			}
			a_out.push_back(std::move(*mark));
		};
		if (a_value.is_object()) {
			add(a_value, "doors");  // a single entry where a list was expected
			return true;
		}
		if (!a_value.is_array()) {
			a_diags.Error(source, "doors: expected a list of doors, got " + detail::TypeName(a_value) + " (kept verbatim, ignored)");
			return false;
		}
		for (std::size_t i = 0; i < a_value.size(); ++i) {
			add(a_value[i], "doors[" + std::to_string(i) + "]");
		}
		return true;
	}

	ojson DoorMarksToJson(std::span<const DoorMark> a_doors, const json& a_unparsed)
	{
		ojson out = ojson::array();
		for (const auto& d : a_doors) {
			ojson entry = ojson::object();
			entry["ref"] = d.ref.ToString();
			if (!d.label.empty()) {
				entry["label"] = d.label;
			}
			if (d.restock != DoorRestock::Auto) {
				entry["restock"] = d.restock == DoorRestock::Always;
			}
			if (!d.note.empty()) {
				entry["note"] = d.note;
			}
			if (d.extra.is_object()) {
				for (const auto& [key, value] : d.extra.items()) {
					if (!entry.contains(key)) {
						entry[key] = ToOrdered(value);
					}
				}
			}
			out.push_back(std::move(entry));
		}
		if (a_unparsed.is_array()) {
			for (const auto& u : a_unparsed) {
				out.push_back(ToOrdered(u));
			}
		}
		return out;
	}

	const DoorMark* FindDoorMark(std::span<const DoorMark> a_doors, const FormRef& a_door)
	{
		const auto it = std::ranges::find(a_doors, a_door, &DoorMark::ref);
		return it == a_doors.end() ? nullptr : &*it;
	}

	DoorRestock DoorRestockOf(std::span<const DoorMark> a_doors, const FormRef& a_door)
	{
		const auto* mark = FindDoorMark(a_doors, a_door);
		return mark ? mark->restock : DoorRestock::Auto;
	}

	bool SetDoorMark(std::vector<DoorMark>& a_doors, const FormRef& a_door, DoorRestock a_mark, std::string_view a_label)
	{
		auto it = std::ranges::find(a_doors, a_door, &DoorMark::ref);
		if (it == a_doors.end()) {
			if (a_mark == DoorRestock::Auto) {
				return false;
			}
			a_doors.push_back(DoorMark{ a_door, std::string(a_label), a_mark });
			return true;
		}
		const auto before = *it;
		it->restock = a_mark;
		if (it->extra.is_object()) {
			it->extra.erase("restock");  // a value of the wrong type, kept until now: the choice replaces it
		}
		if (!a_label.empty()) {
			it->label = a_label;
		}
		if (Bare(*it)) {
			a_doors.erase(it);
			return true;
		}
		return it->restock != before.restock || it->label != before.label || it->extra != before.extra;
	}

	std::vector<DoorMark> MergeDoorMarks(std::span<const DoorMark> a_template, std::span<const DoorMark> a_player)
	{
		std::vector<DoorMark> out;
		for (const auto& t : a_template) {
			const auto* mine = FindDoorMark(a_player, t.ref);
			out.push_back(mine ? *mine : t);
		}
		for (const auto& p : a_player) {
			if (!FindDoorMark(out, p.ref)) {
				out.push_back(p);
			}
		}
		return out;
	}

	DoorDecision DecideDoorRestock(const DoorUse& a_use) noexcept
	{
		if (a_use.locked) {
			return { false, "is locked" };
		}
		switch (a_use.mark) {
		case DoorRestock::Always:
			return { true, "is marked Restock when used" };
		case DoorRestock::Never:
			return { false, "is marked Never" };
		default:
			break;
		}
		if (!a_use.loadDoor) {
			return { false, "leads to no other cell" };
		}
		if (!a_use.restockOnLeave) {
			return { false, "follows Restock on leaving, which is off" };
		}
		if (!a_use.visited) {
			return { false, "is taken before the home has loaded" };
		}
		if (a_use.exit != DoorExit::Leaves) {
			return { false, DoorExitName(a_use.exit) };
		}
		return { true, DoorExitName(a_use.exit) };
	}

	bool RestockAfterDoor(DoorRestock a_doorTaken) noexcept
	{
		return a_doorTaken == DoorRestock::Auto;
	}
}
