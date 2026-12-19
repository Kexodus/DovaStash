#include "UI/Prisma/PrismaJson.h"

#include "Home/Store.h"
#include "Icons/IconService.h"
#include "UI/Overlay.h"
#include "UI/Panel/EditorInfo.h"
#include "UI/Panel/KeyCapture.h"

namespace dova::ui::prisma
{
	using nlohmann::json;

	namespace
	{
		template <class T>
		void PutIf(json& a_out, const char* a_key, const std::optional<T>& a_value)
		{
			if (a_value) {
				a_out[a_key] = *a_value;
			}
		}

		void PutIf(json& a_out, const char* a_key, const std::string& a_value)
		{
			if (!a_value.empty()) {
				a_out[a_key] = a_value;
			}
		}

		json Container(const panel::ContainerRow& a_row)
		{
			json c{
				{ "ref", a_row.refText },
				{ "label", a_row.label },
				{ "patterns", a_row.patterns },
				{ "master", a_row.master },
				{ "managed", a_row.managed },
				{ "ignored", a_row.ignored },
				{ "sell", a_row.sell },
				{ "available", a_row.available },
				{ "learned", a_row.learnedCount },
				{ "forms", a_row.explicitForms },
			};
			if (a_row.wasAvailable) {
				c["wasAvailable"] = true;
			}
			if (a_row.recoverable > 0) {
				c["recoverable"] = a_row.recoverable;
			}
			if (a_row.items) {
				c["items"] = *a_row.items;  // Remove from setup's Empty to master
			}
			// The name before a rename (the game's base name; the rename is the layout's `names`, DESIGN §6.4):
			// the card offers Restore name when the two differ.
			if (a_row.originalName != a_row.label) {
				PutIf(c, "gameName", a_row.originalName);
			}
			PutIf(c, "note", a_row.note);
			PutIf(c, "learnedText", a_row.learnedText);
			if (!a_row.learnedByCategory.empty()) {
				c["learnedBy"] = a_row.learnedByCategory;
			}
			if (!a_row.suggestionCategory.empty()) {
				c["suggestion"] = { { "category", a_row.suggestionCategory }, { "name", a_row.suggestionName }, { "count", a_row.suggestionCount } };
			}
			if (!a_row.declined.empty()) {
				auto& declined = c["declined"] = json::array();
				for (const auto& [id, name] : a_row.declined) {
					declined.push_back({ { "category", id }, { "name", name } });
				}
			}
			PutIf(c, "reason", a_row.reason);
			PutIf(c, "warning", a_row.warning);
			PutIf(c, "area", a_row.area);
			if (a_row.remote) {
				c["remote"] = true;
			}
			if (a_row.extraArea) {
				c["extraArea"] = a_row.extraArea->ToString();
				c["extraAreaName"] = a_row.extraAreaName;
			}
			return c;
		}

		json Categories(const panel::CategoryTree& a_tree, const panel::HomeSnapshot& a_home)
		{
			// Flat, in definition order: the page builds the tree from `children` (indices into this array).
			auto nodes = json::array();
			for (std::size_t i = 0; i < a_tree.nodes.size(); ++i) {
				const auto& node = a_tree.nodes[i];
				json n{ { "id", node.id }, { "name", node.name } };
				if (!node.children.empty()) {
					n["children"] = node.children;
				}
				if (a_home.countsValid && i < a_home.nodeCounts.size()) {
					n["count"] = a_home.nodeCounts[i];
				}
				nodes.push_back(std::move(n));
			}
			return { { "nodes", std::move(nodes) }, { "roots", a_tree.roots } };
		}

		json Keep(const core::KeepConfig& a_keep)
		{
			return core::KeepConfigToJson(a_keep);
		}

		json Diagnostics(const std::vector<core::Diagnostic>& a_list)
		{
			auto out = json::array();
			for (const auto& d : a_list) {
				out.push_back({ { "error", d.severity == core::Diagnostic::Severity::Error }, { "source", d.source }, { "message", d.message } });
			}
			return out;
		}

		// Items' own icons as one `itemIcons` list (each SVG once); Index gives an icon's place, -1 for none or no SVG.
		// What a display holds and what a keep rule names (PRISMA-UI §3.2).
		class ItemIconTable
		{
		public:
			explicit ItemIconTable(json& a_list) :
				_list(a_list = json::array())
			{}

			int Index(const core::IconRef& a_icon)
			{
				if (a_icon.Empty()) {
					return -1;
				}
				const auto id = std::format("{}|{}|{}", core::ToLower(a_icon.source), a_icon.label, a_icon.color ? *a_icon.color : 0x1000000u);
				auto       it = _index.find(id);
				if (it == _index.end()) {
					std::optional<int> index;
					if (auto svg = icons::Svg(a_icon)) {
						index = static_cast<int>(_list.size());
						_list.push_back(std::move(*svg));
					}
					it = _index.emplace(id, index).first;
				}
				return it->second.value_or(-1);
			}

		private:
			json&                                     _list;
			std::map<std::string, std::optional<int>> _index;
		};
	}

	std::string FitKey(const core::DisplayFit& a_fit)
	{
		return std::format("{}:{}:{}", core::DisplayKindName(a_fit.kind), a_fit.rack ? static_cast<int>(*a_fit.rack) : 0, a_fit.crossbows ? 1 : 0);
	}

	json HomeJson(const panel::HomeSnapshot& a_home)
	{
		json h{
			{ "serial", a_home.serial },
			{ "inHome", a_home.inHome },
			{ "cell", a_home.cellId },
			{ "name", a_home.homeName },
			{ "enabled", a_home.enabled },
			{ "broken", a_home.layoutBroken },
			{ "ownChanges", a_home.ownChanges },
		};
		PutIf(h, "notHomeReason", a_home.notHomeReason);
		PutIf(h, "hereArea", a_home.hereArea);
		PutIf(h, "basedOn", a_home.basedOnText);
		PutIf(h, "layoutName", a_home.layoutName);
		PutIf(h, "layoutAuthor", a_home.layoutAuthor);
		PutIf(h, "layoutVersion", a_home.layoutVersion);
		PutIf(h, "basedOnFile", a_home.basedOn);
		PutIf(h, "cellText", a_home.cellText);
		if (!a_home.areasExcluded.empty()) {
			h["areasExcluded"] = a_home.areasExcluded;
		}
		if (a_home.addAreaTo) {
			h["addArea"] = { { "home", *a_home.addAreaTo }, { "cell", a_home.addAreaCell }, { "name", a_home.addAreaName } };
		}

		auto& areas = h["areas"] = json::array();
		for (const auto& area : a_home.areas) {
			areas.push_back({ { "cell", area.cellText }, { "name", area.name }, { "main", area.main }, { "here", area.here } });
		}
		if (!a_home.doors.empty()) {
			auto& doors = h["doors"] = json::array();  // marked doors (DESIGN §8.7): the Home tab's Doors
			for (const auto& door : a_home.doors) {
				doors.push_back({ { "ref", door.refText }, { "name", door.name }, { "mark", door.mark } });
			}
		}

		auto& containers = h["containers"] = json::array();
		for (const auto& row : a_home.containers) {
			containers.push_back(Container(row));
		}
		PutIf(h, "masterRow", a_home.masterRow);
		PutIf(h, "aimedRow", a_home.aimedRow);
		PutIf(h, "focusRow", a_home.focusRow);

		auto& learned = h["learned"] = json::array();
		for (const auto& row : a_home.learned) {
			json l{ { "item", row.itemText }, { "name", row.itemName }, { "container", row.containerText }, { "containerLabel", row.containerLabel } };
			PutIf(l, "stale", row.stale);
			if (!row.containerManaged) {
				l["notManaged"] = true;
			}
			if (row.unused) {
				l["unused"] = true;
			}
			learned.push_back(std::move(l));
		}

		auto& templates = h["templates"] = json::array();
		for (const auto& t : a_home.templates) {
			json entry{ { "source", t.source }, { "name", t.name }, { "author", t.author }, { "version", t.version }, { "best", t.best },
				{ "applied", t.applied }, { "autoDraft", t.autoDraft }, { "hidden", t.hidden }, { "priority", t.priority } };
			if (!t.warnings.empty()) {
				entry["warnings"] = t.warnings;
			}
			PutIf(entry, "warningDetail", t.warningDetail);
			templates.push_back(std::move(entry));
		}

		auto& backups = h["backups"] = json::array();
		for (const auto& b : a_home.backups) {
			if (!b.same) {
				backups.push_back({ { "path", home::Store::PathText(b.path) }, { "date", b.date }, { "history", b.history } });
			}
		}
		if (!a_home.layoutWarnings.empty()) {
			h["warnings"] = a_home.layoutWarnings;
		}
		if (!a_home.categoryIssues.empty()) {
			auto& issues = h["categoryIssues"] = json::array();
			for (const auto& issue : a_home.categoryIssues) {
				const char* kind = issue.kind == core::CategoryIssue::Kind::MissingMod    ? "mod" :
				                   issue.kind == core::CategoryIssue::Kind::MissingFilter ? "filter" : "unknown";
				json entry{ { "kind", kind }, { "message", issue.message }, { "shortNote", issue.shortNote } };
				PutIf(entry, "modName", issue.modName);
				issues.push_back(std::move(entry));
			}
		}
		if (!a_home.unresolvedPatterns.empty()) {
			auto& unresolved = h["unresolved"] = json::object();
			for (const auto& [pat, info] : a_home.unresolvedPatterns) {
				const char* kind = info.kind == core::CategoryIssue::Kind::MissingMod    ? "mod" :
				                   info.kind == core::CategoryIssue::Kind::MissingFilter ? "filter" : "unknown";
				json entry{ { "kind", kind }, { "reason", info.reason } };
				PutIf(entry, "name", info.name);
				PutIf(entry, "modName", info.modName);
				unresolved[pat] = std::move(entry);
			}
		}

		const auto& sell = a_home.sell;
		if (sell.chest || sell.buyBack) {
			json s{ { "reachable", sell.reachable }, { "items", sell.items }, { "gold", sell.gold } };
			PutIf(s, "what", sell.what);
			PutIf(s, "stays", sell.stays);
			if (!sell.byChest.empty()) {
				auto& byChest = s["byChest"] = json::object();
				for (const auto& [ref, items] : sell.byChest) {
					byChest[ref] = items;
				}
			}
			if (sell.buyBack) {
				s["buyBack"] = { { "items", sell.buyBack->first }, { "gold", sell.buyBack->second } };
				PutIf(s["buyBack"], "what", sell.buyBackWhat);
			}
			h["sell"] = std::move(s);
		}
		if (!sell.log.empty()) {
			auto& log = h["sales"] = json::array();
			for (const auto& sale : sell.log) {
				json row{ { "time", sale.time }, { "chests", sale.chests }, { "items", sale.items }, { "gold", sale.gold }, { "timed", sale.timed },
					{ "boughtBack", sale.boughtBack } };
				PutIf(row, "home", sale.home);
				auto& lines = row["lines"] = json::array();
				for (const auto& [name, count, gold] : sale.lines) {
					lines.push_back({ { "name", name }, { "count", count }, { "gold", gold } });
				}
				log.push_back(std::move(row));
			}
		}

		if (a_home.keep) {
			h["keep"] = Keep(*a_home.keep);
		}
		h["globalKeep"] = Keep(a_home.globalKeep);
		if (!a_home.keepNames.empty()) {
			h["keepNames"] = a_home.keepNames;
		}
		if (!a_home.keepCategories.empty()) {
			h["keepCategories"] = a_home.keepCategories;
		}
		// A rule naming one item shows that item's own icon: `keepIcons` {form ref: index into the home's `itemIcons`}.
		if (!a_home.keepIcons.empty()) {
			ItemIconTable table(h["itemIcons"]);
			auto&         keepIcons = h["keepIcons"] = json::object();
			for (const auto& [ref, icon] : a_home.keepIcons) {
				if (const auto index = table.Index(icon); index >= 0) {
					keepIcons[ref] = index;
				}
			}
		}
		auto& inventory = h["inventory"] = json::array();
		for (const auto& entry : a_home.inventory) {
			inventory.push_back({ { "name", entry.name }, { "ref", entry.refText } });
		}

		if (a_home.countsValid) {
			h["total"] = a_home.totalCount;
		}
		if (a_home.categories) {
			h["categories"] = Categories(*a_home.categories, a_home);
		}
		// The player's filters (DESIGN §7.3): the builder edits `spec`; one without it is not the builder's to edit.
		auto& filters = h["filters"] = json::array();
		for (const auto& row : a_home.filters) {
			json f{ { "id", row.id }, { "name", row.name } };
			PutIf(f, "parent", row.parent);
			if (row.spec) {
				f["spec"] = core::FilterSpecToJson(*row.spec);
			}
			// Where it is used (DESIGN §7.3): [{kind, name?, home?, here?, ref?}], `here` for this home's.
			auto& uses = f["uses"] = json::array();
			for (const auto& u : row.uses) {
				json use{ { "kind", u.kind } };
				PutIf(use, "name", u.name);
				PutIf(use, "home", u.home);
				PutIf(use, "ref", u.ref);
				if (!u.homeCell.empty() && u.homeCell == a_home.cellText) {
					use["here"] = true;
				}
				uses.push_back(std::move(use));
			}
			filters.push_back(std::move(f));
		}
		PutIf(h, "filtersProblem", a_home.filtersProblem);
		PutIf(h, "filtersBackup", a_home.filtersBackup);
		return h;
	}

	json DisplaysJson(const panel::DisplaysSnapshot& a_displays)
	{
		json d{
			{ "serial", a_displays.serial },
			{ "inHome", a_displays.inHome },
			{ "enabled", a_displays.enabled },
			{ "cell", a_displays.cellId },
			{ "broken", a_displays.broken },
			{ "globalFill", static_cast<int>(a_displays.globalFill) },
			{ "globalManualFill", static_cast<int>(a_displays.globalManualFill) },
		};
		if (a_displays.homeFill || a_displays.homeManualFill) {
			d["homeFill"] = static_cast<int>(a_displays.homeFill.value_or(a_displays.globalFill));
			d["homeManualFill"] = static_cast<int>(a_displays.homeManualFill.value_or(a_displays.globalManualFill));
		}
		PutIf(d, "aimedRow", a_displays.aimedRow);

		// What the displays hold, as the player's inventory icons: each SVG once in `itemIcons`, a row's `holdsIcons` its
		// indexes beside `holdsNames` (-1: none).
		ItemIconTable itemIcons(d["itemIcons"]);
		const auto    itemIconOf = [&](const core::IconRef& a_icon) { return itemIcons.Index(a_icon); };
		auto& rows = d["rows"] = json::array();
		for (const auto& row : a_displays.rows) {
			json r{
				{ "ref", row.refText },
				{ "name", row.name },
				{ "kind", row.kind ? std::string(core::DisplayKindName(*row.kind)) : ""s },
				{ "kindName", row.kindName },
				{ "here", row.here },
				{ "loaded", row.loaded },
				{ "available", row.available },
				{ "listed", row.listed },
				{ "used", row.used },
				{ "full", row.full },
				{ "empty", row.empty },
				{ "categories", row.categories },
				{ "holds", row.holdsText },
				{ "ignored", row.ignored },
			};
			if (overlay::IsMarked(row.ref)) {
				r["marked"] = true;
			}
			if (row.kind) {
				// The kind icon its mark floats (KIND_ICONS' key), shown beside the Mark in the world switch.
				r["markIcon"] = std::string(overlay::MarkIconKey(*row.kind, row.caseRef.has_value()));
			}
			if (row.unique) {
				r["unique"] = true;  // the Kind filter's Uniques, and what Uniques only fills
			}
			if (row.autoUsed) {
				r["auto"] = true;  // used by Uniques, not in the setup
			}
			if (row.learned) {
				r["learned"] = true;  // placed by hand: Auto-fill leaves it (core/DisplayLearn.h)
				if (row.putBack) {
					r["putBack"] = true;  // a template's: the next fill puts it back
				}
			}
			const auto putPieces = [&](const char* key, const auto& list) {
				if (list.empty()) {
					return;
				}
				// Piece by piece, with where each is: "on" (on it), "have" (`where`: on you, a container), "missing".
				auto& pieces = r[key] = json::array();
				for (const auto& p : list) {
					using State = panel::DisplayRow::Piece::State;
					json piece{ { "name", p.name }, { "state", p.state == State::On ? "on" : p.state == State::Have ? "have" : "missing" } };
					PutIf(piece, "where", p.where);
					if (const auto icon = itemIconOf(p.icon); icon >= 0) {
						piece["icon"] = icon;
					}
					pieces.push_back(std::move(piece));
				}
			};
			putPieces("pieces", row.pieces);
			putPieces("targets", row.targets);
			PutIf(r, "takes", row.takesText);
			if (!row.holdsNames.empty()) {
				r["holdsNames"] = row.holdsNames;
				if (std::ranges::any_of(row.holdsCategories, [](const std::string& c) { return !c.empty(); })) {
					r["holdsCategories"] = row.holdsCategories;
				}
				auto held = json::array();
				for (const auto& icon : row.holdsIcons) {
					held.push_back(itemIconOf(icon));
				}
				if (std::ranges::any_of(held, [](const json& a_index) { return a_index.get<int>() >= 0; })) {
					r["holdsIcons"] = std::move(held);
				}
			}
			PutIf(r, "categoriesText", row.categoriesText);
			if (row.fit) {
				r["fit"] = FitKey(*row.fit);
			}
			PutIf(r, "area", row.area);
			if (row.caseRef) {
				// A slot of a display case: the page lists the case (its lid), with this slot inside it.
				r["caseRef"] = row.caseRef->ToString();
				r["caseName"] = row.caseName;
			}
			if (row.plaque) {
				// A shield plaque: one display (its key slot's ref), its slots as they hang, its own picker.
				r["plaque"] = true;
				auto& slots = r["slots"] = json::array();
				for (const auto& slot : row.slots) {
					slots.push_back(slot.ToString());
				}
				auto& choices = r["choices"] = json::array();
				for (const auto& choice : row.choices) {
					choices.push_back({ { "pattern", choice.pattern }, { "label", choice.label } });
				}
			}
			if (row.mannequin) {
				r["mannequin"] = true;
				if (row.set) {
					r["set"] = row.set->ToString();
				}
				PutIf(r, "setName", row.setName);
				if (row.only) {
					r["only"] = true;
				}
				PutIf(r, "outfit", row.outfitId);
				PutIf(r, "outfitName", row.outfitName);
				if (row.custom) {
					r["custom"] = true;
				}
			}
			if (!row.madeFor.empty()) {
				r["madeFor"] = row.madeFor;
			}
			rows.push_back(std::move(r));
		}

		auto& kinds = d["kinds"] = json::array();
		for (const auto& kind : a_displays.kinds) {
			std::vector<std::string> unlisted;
			for (const auto& ref : kind.unlistedRefs) {
				unlisted.push_back(ref.ToString());
			}
			kinds.push_back({ { "kind", std::string(core::DisplayKindName(kind.kind)) }, { "name", kind.name }, { "plural", kind.plural },
				{ "total", kind.total }, { "unlisted", std::move(unlisted) }, { "unlistedCount", kind.unlisted }, { "ignored", kind.ignored } });
		}

		auto& choices = d["choices"] = json::object();
		for (const auto& [fit, list] : a_displays.choices) {
			auto& out = choices[FitKey(fit)] = json::array();
			for (const auto& choice : list) {
				out.push_back({ { "pattern", choice.pattern }, { "label", choice.label } });
			}
		}

		// The saved outfits (core/Outfit.h): {id, name, pieces[] (names), missing?}.
		auto& outfits = d["outfits"] = json::array();
		for (const auto& o : a_displays.outfits) {
			json e{ { "id", o.id }, { "name", o.name }, { "pieces", o.pieces } };
			if (o.missing > 0) {
				e["missing"] = o.missing;
			}
			outfits.push_back(std::move(e));
		}
		PutIf(d, "outfitsProblem", a_displays.outfitsProblem);
		PutIf(d, "outfitsBackup", a_displays.outfitsBackup);
		return d;
	}

	json SetsJson(const panel::ArmorSetsSnapshot& a_sets, bool a_all)
	{
		json s{ { "serial", a_sets.serial }, { "all", a_all } };
		auto& sets = s["sets"] = json::array();
		if (!a_sets.index) {
			return s;
		}
		const auto& index = *a_sets.index;
		for (std::size_t i = 0; i < index.sets.size() && i < a_sets.coverage.size(); ++i) {
			const auto& coverage = a_sets.coverage[i];
			if (!a_all && coverage.have == 0) {
				continue;
			}
			const auto& set = index.sets[i];
			json entry{ { "id", set.id.ToString() }, { "name", set.name }, { "have", coverage.have }, { "total", coverage.total } };
			PutIf(entry, "plugin", set.plugin);
			// The piece names: the picker's search looks in them, as core::ArmorSetMatches does, and lists them.
			auto& pieces = entry["pieces"] = json::array();
			for (const auto p : set.pieces) {
				if (p < index.pieces.size()) {
					pieces.push_back(index.pieces[p].name);
				}
			}
			sets.push_back(std::move(entry));
		}
		return s;
	}

	json GlobalJson(const panel::GlobalSnapshot& a_global)
	{
		json g{
			{ "version", a_global.version },
			{ "runtime", a_global.runtime },
			{ "hotkey", a_global.hotkeyName },
			{ "vr", a_global.isVR },
			{ "quickLoot", a_global.quickLootReady },
			{ "categoryCount", a_global.categoryCount },
			{ "craftingMode", a_global.craftingMode },
			{ "craftingWhy", a_global.craftingWhy },
			{ "settings", SettingsJson(a_global.settings) },
			{ "globalKeep", Keep(a_global.globalKeep) },
			{ "craftingFromStorage", a_global.craftingFromStorage },
			{ "diagnostics", {
				{ "categories", Diagnostics(a_global.categoryDiagnostics) },
				{ "templates", Diagnostics(a_global.templateDiagnostics) },
				{ "settings", Diagnostics(a_global.settingsDiagnostics) },
				{ "selfSorting", Diagnostics(a_global.selfSortingDiagnostics) },
			} },
		};
		PutIf(g, "editor", panel::EditorInstallPath());
		// What else each hotkey does (the game's control): bound anyway, the page says so.
		const auto& input = a_global.settings.input;
		if (input.hotkey != Settings::kNoKey) {
			PutIf(g, "hotkeyClash", panel::key_capture::Clash(panel::key_capture::Target::Keyboard, input.hotkey));
		}
		if (input.gamepadHotkey != Settings::kNoKey) {
			PutIf(g, "gamepadClash", panel::key_capture::Clash(panel::key_capture::Target::Gamepad, input.gamepadHotkey));
		}
		// The player's button art for the keys the page shows (the spotlight's hotkey + Enter): SKSE code -> SVG; a key
		// without art is left out and the page names it instead.
		auto& keyArt = g["keyArt"] = json::object();
		for (const auto code : { input.hotkey, input.gamepadHotkey, 28, 276 }) {  // 28 Enter, 276 the gamepad's A
			if (code > 0 && !keyArt.contains(std::to_string(code))) {
				if (auto svg = icons::KeyArtSvg(code)) {
					keyArt[std::to_string(code)] = std::move(*svg);
				}
			}
		}
		auto& templates = g["templates"] = json::array();
		for (const auto& t : a_global.templates) {
			json entry{ { "source", t.source }, { "name", t.name }, { "author", t.author }, { "version", t.version }, { "cell", t.cellName },
				{ "installed", t.Installed() } };
			if (!t.missing.empty()) {
				entry["missing"] = t.missing;
			}
			if (!t.homeLoaded) {
				entry["homeMissing"] = true;
			}
			PutIf(entry, "cellText", t.cellText);
			if (t.priority) {
				entry["priority"] = t.priority;
			}
			if (t.autoDraft) {
				entry["autoDraft"] = true;
			}
			if (!t.required.empty()) {
				entry["requires"] = t.required;
			}
			if (!t.conflicting.empty()) {
				entry["conflicts"] = t.conflicting;
			}
			if (!t.diagnostics.empty()) {
				entry["issues"] = t.diagnostics;
			}
			templates.push_back(std::move(entry));
		}
		return g;
	}

	json IconsJson()
	{
		// The icon each category shows on the overlay and in QuickLoot (IconService: its own, else its parent's, in the
		// player's configured SWFs); "*" is SkyUI's All.
		auto                                       svgs = json::array();
		auto                                       of = json::object();
		std::map<std::string, std::optional<std::size_t>> seen;  // source|label|colour -> index (nullopt: no SVG)
		const auto add = [&](const std::string& a_key, const core::IconRef& a_icon) {
			if (a_icon.Empty()) {
				return;
			}
			const auto id = std::format("{}|{}|{}|{}|{}|{}", core::ToLower(a_icon.source), a_icon.label, a_icon.color ? *a_icon.color : 0x1000000u,
				core::ToLower(a_icon.badgeSource), a_icon.badgeLabel, a_icon.badgeColor ? *a_icon.badgeColor : 0x1000000u);
			auto       it = seen.find(id);
			if (it == seen.end()) {
				std::optional<std::size_t> index;
				if (auto svg = icons::Svg(a_icon)) {
					index = svgs.size();
					svgs.push_back(std::move(*svg));
				}
				it = seen.emplace(id, index).first;
			}
			if (it->second) {
				of[a_key] = *it->second;
			}
		};
		add("*", icons::ForPattern("*"));
		add("@sell", icons::SellIcon());  // the sell chest's mark (not a category id: those never start with '@')
		for (const auto& category : home::Store::Get().Categories().Categories()) {
			add(category.id, icons::ForCategory(category.id));
		}
		logger::debug("Prisma UI: {} category icons as SVG ({} of {} categories)", svgs.size(), of.size(), home::Store::Get().Categories().Size() + 1);
		return { { "svgs", std::move(svgs) }, { "of", std::move(of) } };
	}

	namespace
	{
		// One table for both directions, so a setting the page shows is one it can change.
		template <class F>
		void EachSetting(Settings::Values& v, F&& f)
		{
			f("general", "logLevel", v.general.logLevel);
			f("input", "hotkey", v.input.hotkey);
			f("input", "gamepadHotkey", v.input.gamepadHotkey);
			f("input", "quickModifier", v.input.quickModifier);
			f("input", "quickDeposit", v.input.quickDeposit);
			f("input", "quickSortAll", v.input.quickSortAll);
			f("input", "quickOpenMaster", v.input.quickOpenMaster);
			f("input", "quickRestock", v.input.quickRestock);
			f("input", "quickSell", v.input.quickSell);
			f("input", "quickSearch", v.input.quickSearch);
			f("templates", "autoEnable", v.templates.autoEnable);
			f("sorting", "distributeOnMasterClose", v.sorting.distributeOnMasterClose);
			f("sorting", "sortOnArrival", v.sorting.sortOnArrival);
			f("sorting", "learn", v.sorting.learn);
			f("sorting", "suggestCategoryAfter", v.sorting.suggestCategoryAfter);
			f("sorting", "learnUndoSeconds", v.sorting.learnUndoSeconds);
			f("sorting", "fillDisplays", v.sorting.fillDisplays);
			f("sorting", "manualFill", v.sorting.manualFill);
			f("sorting", "restockAfterDeposit", v.sorting.restockAfterDeposit);
			f("sorting", "restockOnLeave", v.sorting.restockOnLeave);
			f("sorting", "craftingSupply", v.sorting.craftingSupply);
			f("sorting", "craftingSupplyGear", v.sorting.craftingSupplyGear);
			f("selling", "pricePercent", v.selling.pricePercent);
			f("selling", "autoSellHours", v.selling.autoSellHours);
			f("selling", "confirm", v.selling.confirm);
			f("ui", "scale", v.ui.scale);
			f("ui", "matchGameUI", v.ui.matchGameUI);
			f("ui", "pauseGame", v.ui.pauseGame);
			f("integrations", "quickLoot", v.integrations.quickLoot);
			f("integrations", "quickLootItemTags", v.integrations.quickLootItemTags);
			f("integrations", "quickLootIcons", v.integrations.quickLootIcons);
			f("integrations", "activatePrompt", v.integrations.activatePrompt);
			f("overlay", "enabled", v.overlay.enabled);
			f("overlay", "radius", v.overlay.radius);
			f("overlay", "maxIcons", v.overlay.maxIcons);
			f("overlay", "iconSize", v.overlay.iconSize);
			f("overlay", "requireLineOfSight", v.overlay.requireLineOfSight);
		}
	}

	json SettingsJson(const Settings::Values& a_values)
	{
		auto values = a_values;
		json out = json::object();
		EachSetting(values, [&](const char* a_section, const char* a_key, auto& a_value) { out[a_section][a_key] = a_value; });
		return out;
	}

	std::size_t PatchSettings(Settings::Values& a_values, const json& a_patch)
	{
		std::size_t changed = 0;
		if (!a_patch.is_object()) {
			return 0;
		}
		EachSetting(a_values, [&](const char* a_section, const char* a_key, auto& a_value) {
			const auto section = a_patch.find(a_section);
			if (section == a_patch.end() || !section->is_object()) {
				return;
			}
			const auto it = section->find(a_key);
			if (it == section->end()) {
				return;
			}
			using T = std::remove_cvref_t<decltype(a_value)>;
			if constexpr (std::is_same_v<T, bool>) {
				if (it->is_boolean()) {
					a_value = it->get<bool>();
					++changed;
				}
			} else if constexpr (std::is_floating_point_v<T>) {
				if (it->is_number()) {
					a_value = it->get<T>();
					++changed;
				}
			} else {
				if (it->is_number_integer()) {
					a_value = it->get<T>();
					++changed;
				}
			}
		});
		return changed;
	}
}
