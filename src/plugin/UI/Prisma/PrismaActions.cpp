#include "UI/Prisma/PrismaActions.h"

#include "Controller.h"
#include "Game/FormUtil.h"
#include "Home/HomeRegistry.h"
#include "Home/Store.h"
#include "Icons/IconService.h"
#include "Sort/SortEngine.h"
#include "UI/ArmorSetMenu.h"
#include "UI/Overlay.h"
#include "UI/Panel/DisplaysModel.h"
#include "UI/Panel/PanelModel.h"
#include "UI/Prisma/PrismaHost.h"
#include "UI/Prisma/PrismaJson.h"

namespace dova::ui::prisma
{
	using nlohmann::json;

	namespace
	{
		struct Act
		{
			const json&                  msg;
			RE::FormID                   cell{ 0 };
			std::optional<core::FormRef> ref;

			[[nodiscard]] std::string Str(const char* a_key) const
			{
				const auto it = msg.find(a_key);
				return it != msg.end() && it->is_string() ? it->get<std::string>() : ""s;
			}
			[[nodiscard]] bool Bool(const char* a_key) const { return msg.value(a_key, false); }
			// An array of strings (anything else in it is left out).
			[[nodiscard]] std::vector<std::string> Strs(const char* a_key) const
			{
				std::vector<std::string> out;
				if (const auto it = msg.find(a_key); it != msg.end() && it->is_array()) {
					for (const auto& v : *it) {
						if (v.is_string()) {
							out.push_back(v.get<std::string>());
						}
					}
				}
				return out;
			}
			[[nodiscard]] std::optional<core::FormRef> Ref(const char* a_key) const
			{
				const auto text = Str(a_key);
				return text.empty() ? std::nullopt : core::FormRef::Parse(text);
			}
		};

		using Handler = void (*)(const Act&);
		enum class After : std::uint8_t
		{
			Home,      // light rebuild of the home
			Counts,    // full rebuild: items moved, the Retrieve counts change
			Displays,  // the displays page and the home
			None
		};
		struct Entry
		{
			Handler handler;
			bool    needsRef;
			After   after;
		};

		Controller& C() { return Controller::Get(); }

		// "SortAll" or "Sort all": the op's name with or without its space (the page sends the enumerator's name).
		std::optional<sort::Op> ParseOp(std::string_view a_op)
		{
			const auto squash = [](std::string_view a_text) {
				std::string out;
				for (const char c : a_text) {
					if (c != ' ') {
						out.push_back(c);
					}
				}
				return out;
			};
			const auto wanted = squash(a_op);
			for (const auto op : { sort::Op::Deposit, sort::Op::Distribute, sort::Op::SortAll, sort::Op::Retrieve, sort::Op::Restock }) {
				if (core::IEquals(squash(sort::OpName(op)), wanted)) {
					return op;
				}
			}
			logger::warn("Prisma UI: unknown operation \"{}\"", a_op);
			return std::nullopt;
		}

		std::optional<core::KeepConfig> KeepFrom(const json& a_value)
		{
			core::Diagnostics diags;
			auto keep = core::ParseKeepConfig(a_value, "keep rules", diags);
			if (!keep || diags.HasErrors()) {
				C().Notify("Dova Stash: those keep rules don't parse (see DovaStash.log)", true);
				for (const auto& d : diags.Items()) {
					logger::warn("Prisma UI: keep rules: {}", d.message);
				}
				return std::nullopt;
			}
			return keep;
		}

		void ApplySettingsPatch(const Act& a)
		{
			const auto it = a.msg.find("settings");
			if (it == a.msg.end()) {
				return;
			}
			auto values = Settings::GetSingleton().Get();
			if (PatchSettings(values, *it) == 0) {
				logger::warn("Prisma UI: applySettings named no setting: {}", it->dump());
				return;
			}
			C().ApplySettings(values);
			panel::PanelModel::Get().BuildGlobal();
		}

		void TakeDown(const Act& a)
		{
			// An item plaque's script keeps the item it shows in no container: activated for the player, it hands it back
			// (UI/DisplayMenu.cpp, the same entry in the hotkey lists).
			auto* plaque = game::LookupRef(*a.ref);
			auto* player = game::Player();
			if (plaque && player) {
				logger::info("Display: taking down what {} shows (activated for the player)", game::Describe(plaque));
				plaque->ActivateRef(player, 0, nullptr, 0, false);
			}
		}

		// The filter the Advanced builder sends ({id?, name, overLearned, groups}), or nullopt (logged).
		std::optional<core::FilterSpec> FilterFrom(const Act& a)
		{
			const auto it = a.msg.find("filter");
			auto       spec = it != a.msg.end() ? core::FilterSpecFromJson(*it) : std::nullopt;
			if (!spec) {
				logger::warn("Prisma UI: a filter that does not parse: {}", it != a.msg.end() ? it->dump() : "(none)"s);
			}
			return spec;
		}

		// What the filter being built takes in this home: {t: "filterPreview", seq, items, names} back to the page; with the
		// container it is for (`ref`), the backtest too: {comes, stays, more, icons: [svg], lines: [{name, count, from, comes,
		// why, beats, icon}]} (sort::PreviewFilter; nothing moves).
		void PreviewFilter(const Act& a)
		{
			const auto spec = FilterFrom(a);
			auto*      home = home::HomeRegistry::Get().CurrentIf(a.cell);
			json       out{ { "t", "filterPreview" }, { "seq", a.msg.value("seq", 0) }, { "items", 0 }, { "names", json::array() } };
			if (spec && home) {
				auto preview = *spec;
				preview.id = "user.preview";
				const auto result = sort::PreviewFilter(*home, core::FilterToCategory(preview, home::Store::Get().Categories()), a.ref, spec->id);
				out["items"] = result.items;
				out["names"] = result.names;
				if (a.ref) {
					auto&                      icons = out["icons"] = json::array();
					std::map<std::string, int> index;
					auto&                      lines = out["lines"] = json::array();
					for (const auto& l : result.lines) {
						int icon = -1;
						if (!l.icon.Empty()) {
							const auto key = std::format("{}|{}|{}", l.icon.source, l.icon.label, l.icon.color.value_or(0x1000000u));
							if (const auto it = index.find(key); it != index.end()) {
								icon = it->second;
							} else if (auto svg = icons::Svg(l.icon)) {
								icon = index[key] = static_cast<int>(icons.size());
								icons.push_back(std::move(*svg));
							} else {
								index[key] = -1;
							}
						}
						json row{ { "name", l.name }, { "count", l.count }, { "from", l.from }, { "comes", l.comes }, { "icon", icon } };
						if (!l.comes) {
							row["why"] = l.why;
							row["beats"] = l.beatsLearned;
						}
						lines.push_back(std::move(row));
					}
					out["comes"] = result.comes;
					out["stays"] = result.stays;
					out["more"] = result.more;
				}
			}
			Host::Get().Send(out);
		}

		// A filter saved or deleted: its icon is what most of its items wear now (sort::RefreshFilterIcons).
		void FilterIconsAfter(RE::FormID a_cell)
		{
			if (sort::RefreshFilterIcons(home::HomeRegistry::Get().CurrentIf(a_cell))) {
				Host::Get().IconsChanged();
			}
		}

		void RunExport(RE::FormID a_cell, Controller::ExportRequest a_request)
		{
			const auto result = C().ExportTemplate(a_cell, a_request);
			using Status = Controller::ExportResult::Status;
			if (result.status == Status::Exists && !a_request.overwrite) {
				// One question, as the hotkey lists ask it (UI/SaveTemplate.cpp): the file stays until the player says so.
				const auto question = result.existingOtherHome ? std::format("{} is another home's template. Replace it?", result.name)
				                                               : std::format("Replace {} v{} with v{}?", result.name, result.existingVersion, result.version);
				a_request.overwrite = true;
				Host::Get().Ask(question, { "Yes", "No" }, [a_cell, a_request](std::optional<std::size_t> a_button) {
					if (a_button == 0) {
						RunExport(a_cell, a_request);
					}
				});
				return;
			}
			if (result.status == Status::Failed) {
				C().Notify(result.message, true);
			}
			// What the saved template may lack (a container not loaded, a category another load order lacks): shown, as the panel did.
			for (const auto& warning : result.warnings) {
				logger::info("Prisma UI: template {}: {}", result.name, warning);
			}
			if (!result.warnings.empty()) {
				Host::Get().Toast(result.warnings.size() == 1 ? result.warnings.front() : std::format("{} ({} more in DovaStash.log)", result.warnings.front(), result.warnings.size() - 1), Notice::Warn);
			}
		}

		void Export(const Act& a)
		{
			Controller::ExportRequest request;
			request.name = a.Str("name");
			request.author = a.Str("author");
			request.version = a.Str("version");
			request.overwrite = a.Bool("overwrite");
			request.learnedAsForms = a.msg.value("learnedAsForms", true);
			RunExport(a.cell, std::move(request));
		}

		const std::unordered_map<std::string_view, Entry>& Table()
		{
			// clang-format off
			static const std::unordered_map<std::string_view, Entry> table{
				// The home
				{ "op", { [](const Act& a) {
					if (const auto op = ParseOp(a.Str("op"))) {
						C().RunOperation(a.cell, *op, a.Str("pattern"), a.Ref("source"));
					}
				}, false, After::Counts } },
				{ "sellNow",     { [](const Act& a) { C().SellNow(a.cell, a.Ref("ref")); }, false, After::Counts } },
				{ "buyBack",     { [](const Act& a) { C().BuyBack(a.cell); }, false, After::Counts } },
				{ "useTemplate", { [](const Act& a) {
					if (const auto source = a.Str("source"); source.empty()) {
						C().UseTemplate(a.cell);
					} else {
						C().UseTemplate(a.cell, source);
					}
				}, false, After::Counts } },
				{ "usePartOf",         { [](const Act& a) { C().UsePartOfTemplate(a.cell); }, false, After::Counts } },
				{ "setTemplateHidden", { [](const Act& a) { C().SetTemplateHidden(a.cell, a.Str("source"), a.Bool("hidden")); }, false, After::Counts } },
				{ "restoreBackup",     { [](const Act& a) { const auto p = a.Str("path"); C().RestoreBackup(a.cell, std::filesystem::path(std::u8string(p.begin(), p.end()))); }, false, After::Counts } },
				{ "resetHome",         { [](const Act& a) { C().ResetHome(a.cell); }, false, After::Counts } },
				{ "exportTemplate",    { &Export, false, After::Counts } },
				{ "addArea",           { [](const Act& a) { C().AddArea(a.cell, a.Str("label")); }, false, After::Counts } },
				{ "renameArea",        { [](const Act& a) {
					if (const auto area = a.Ref("area")) {
						C().RenameArea(a.cell, *area, a.Str("label"));
					}
				}, false, After::Counts } },
				{ "removeArea",        { [](const Act& a) {
					if (const auto area = a.Ref("area")) {
						C().RemoveArea(a.cell, *area);
					}
				}, false, After::Counts } },
				{ "forgetStale",       { [](const Act& a) { C().ForgetStaleLearned(a.cell); }, false, After::Home } },
				{ "removeLearned",     { [](const Act& a) {
					if (const auto item = a.Ref("item")) {
						C().RemoveLearned(a.cell, *item);
					}
				}, false, After::Home } },
				{ "setKeep",           { [](const Act& a) {
					// `clear`: the player removed the last rule (the only way a save may drop them all, Controller::SetKeep).
					const bool clear = a.msg.value("clear", false);
					const auto it = a.msg.find("keep");
					if (it == a.msg.end() || it->is_null()) {
						C().SetKeep(a.cell, std::nullopt, clear);
						return;
					}
					if (auto keep = KeepFrom(*it)) {
						C().SetKeep(a.cell, std::move(keep), clear);
					}
				}, false, After::Home } },

				// Every home (the manager's Settings tab)
				{ "applySettings", { &ApplySettingsPatch, false, After::None } },
				{ "resetSettings", { [](const Act&) {
					auto defaults = Settings::Values{};
					defaults.input = Settings::GetSingleton().Get().input;  // a reset never takes the player's hotkey
					C().ApplySettings(defaults);
					panel::PanelModel::Get().BuildGlobal();
				}, false, After::None } },
				{ "setGlobalKeep", { [](const Act& a) {
					const auto it = a.msg.find("keep");
					if (it == a.msg.end() || !it->is_object()) {
						return;
					}
					if (auto keep = KeepFrom(*it)) {
						C().SetGlobalKeep(std::move(*keep), a.msg.value("clear", false));
						panel::PanelModel::Get().BuildGlobal();
					}
				}, false, After::Home } },

				// A container
				{ "makeMaster",      { [](const Act& a) { C().MakeMaster(a.cell, *a.ref); }, true, After::Counts } },
				{ "makeAreaMaster",  { [](const Act& a) {
					if (const auto area = a.Ref("area")) {
						C().MakeAreaMaster(a.cell, *a.ref, *area);
					}
				}, true, After::Counts } },
				{ "setIgnored",      { [](const Act& a) { C().SetIgnored(a.cell, *a.ref, a.Bool("on")); }, true, After::Counts } },
				{ "setSell",         { [](const Act& a) { C().SetSellChest(a.cell, *a.ref, a.Bool("on")); }, true, After::Counts } },
				{ "remove",          { [](const Act& a) { C().RemoveContainer(a.cell, *a.ref); }, true, After::Counts } },
				{ "removeToMaster",  { [](const Act& a) { C().RemoveContainerToMaster(a.cell, *a.ref); }, true, After::Counts } },
				{ "recoverContents", { [](const Act& a) {
					const auto count = a.msg.find("count");
					if (count != a.msg.end() && count->is_number_integer() && *count > 0 && *count <= std::numeric_limits<std::int32_t>::max()) {
						C().RecoverContents(a.cell, *a.ref, count->get<std::int32_t>());
					}
				}, true, After::Counts } },
				{ "toggleCategory",  { [](const Act& a) { C().ToggleCategory(a.cell, *a.ref, a.Str("pattern")); }, true, After::Home } },
				// The category picker's Done: the whole draft in one go (docs/PRISMA-UI.md §2).
				{ "changeCategories", { [](const Act& a) { C().ChangeCategories(a.cell, *a.ref, a.Strs("add"), a.Strs("remove")); }, true, After::Home } },
				{ "clearCategories", { [](const Act& a) { C().ClearCategories(a.cell, *a.ref); }, true, After::Home } },

				// The player's filters (DESIGN §7.3): the category picker's Advanced builder
				{ "saveFilter",     { [](const Act& a) {
					if (auto spec = FilterFrom(a)) {
						C().SaveFilter(a.cell, a.ref, std::move(*spec), a.Bool("enableStorage"));
						FilterIconsAfter(a.cell);
						panel::DisplaysModel::Get().RequestRefresh(true);  // the displays' choices offer the filters that fit
					}
				}, false, After::Counts } },
				{ "deleteFilter",   { [](const Act& a) { C().DeleteFilter(a.cell, a.Str("id")); FilterIconsAfter(a.cell); panel::DisplaysModel::Get().RequestRefresh(true); }, false, After::Counts } },
				// The builder's Remove from here: the filter off this container or display only (it stays defined).
				{ "removeFilterUse", { [](const Act& a) { C().RemoveFilterUse(a.cell, *a.ref, a.Str("id")); panel::DisplaysModel::Get().RequestRefresh(true); }, true, After::Home } },
				{ "restoreFilters", { [](const Act&) { C().RestoreFilters(); }, false, After::Counts } },
				{ "previewFilter",  { &PreviewFilter, false, After::None } },
				{ "setLabel",        { [](const Act& a) { C().SetLabel(a.cell, *a.ref, a.Str("label")); }, true, After::Home } },
				{ "browse",          { [](const Act& a) { C().Browse(a.cell, *a.ref); }, true, After::None } },
				{ "forgetLearned",   { [](const Act& a) { C().ForgetLearned(a.cell, *a.ref); }, true, After::Home } },
				{ "acceptSuggestion",  { [](const Act& a) { C().AcceptSuggestion(a.cell, *a.ref, a.Str("category")); }, true, After::Home } },
				{ "declineSuggestion", { [](const Act& a) { C().DeclineSuggestion(a.cell, *a.ref, a.Str("category")); }, true, After::Home } },
				{ "clearDeclined",     { [](const Act& a) { C().ClearDeclined(a.cell, *a.ref, a.Str("category")); }, true, After::Home } },

				// Displays
				{ "setDisplayUsed",        { [](const Act& a) { C().SetDisplayUsed(a.cell, *a.ref, a.Bool("on")); }, true, After::Displays } },
				{ "toggleDisplayCategory", { [](const Act& a) { C().ToggleDisplayCategory(a.cell, *a.ref, a.Str("pattern")); }, true, After::Displays } },
				{ "changeDisplayCategories", { [](const Act& a) { C().ChangeDisplayCategories(a.cell, *a.ref, a.Strs("add"), a.Strs("remove")); }, true, After::Displays } },
				{ "fillDisplay",           { [](const Act& a) { C().FillDisplay(a.cell, *a.ref); }, true, After::Displays } },
				{ "markDisplay",           { [](const Act& a) { overlay::SetMarked(*a.ref, a.Bool("on")); }, true, After::Displays } },
				{ "takeDown",              { &TakeDown, true, After::Displays } },
				{ "useDisplays",           { [](const Act& a) {
					std::vector<core::FormRef> refs;
					if (const auto it = a.msg.find("refs"); it != a.msg.end() && it->is_array()) {
						for (const auto& text : *it) {
							if (const auto ref = text.is_string() ? core::FormRef::Parse(text.get<std::string>()) : std::nullopt) {
								refs.push_back(*ref);
							}
						}
					}
					C().UseDisplays(a.cell, refs);
				}, false, After::Displays } },
				{ "setDoorRestock", { [](const Act& a) {
					if (const auto mark = core::ParseDoorRestock(a.Str("mark"))) {
						C().SetDoorRestock(a.cell, *a.ref, *mark);
					}
				}, true, After::Home } },
				{ "setFillDisplays", { [](const Act& a) {
					const auto it = a.msg.find("fill");
					if (it == a.msg.end()) {
						return;
					}
					if (it->is_null()) {
						C().SetFillDisplays(a.cell, std::nullopt);
					} else if (const auto manual = a.msg.find("manualFill");
						it->is_number_integer() && manual != a.msg.end() && manual->is_number_integer()) {
						C().SetFillDisplays(a.cell, core::DisplayFillBits(it->get<int>()), core::DisplayFillBits(manual->get<int>()));
					}
				}, false, After::Displays } },

				// Mannequins
				{ "redress",        { [](const Act& a) { C().RedressMannequin(a.cell, *a.ref, true); }, true, After::Displays } },
				{ "stashArmor",     { [](const Act& a) { C().StashMannequinArmor(a.cell, *a.ref); }, true, After::Displays } },
				{ "rememberOutfit", { [](const Act& a) { C().RememberMannequinOutfit(a.cell, *a.ref); }, true, After::Displays } },
				{ "clearMode",      { [](const Act& a) { C().ClearMannequinMode(a.cell, *a.ref); }, true, After::Displays } },
				{ "dressByHand",    { [](const Act& a) { C().OpenMannequinInventory(a.cell, *a.ref); }, true, After::None } },
				{ "chooseSet",      { [](const Act& a) { ChooseArmorSet(a.cell, *a.ref, a.Ref("set")); }, true, After::Displays } },
				{ "saveOutfit",     { [](const Act& a) { C().SaveMannequinOutfit(a.cell, *a.ref, a.Str("name")); }, true, After::Displays } },
				{ "useOutfit",      { [](const Act& a) { C().UseOutfit(a.cell, *a.ref, a.Str("id")); }, true, After::Displays } },
				{ "renameOutfit",   { [](const Act& a) { C().RenameOutfit(a.Str("id"), a.Str("name")); }, false, After::Displays } },
				{ "deleteOutfit",   { [](const Act& a) { C().DeleteOutfit(a.cell, a.Str("id")); }, false, After::Displays } },
				{ "restoreOutfits", { [](const Act&) { C().RestoreOutfits(); }, false, After::Displays } },
			};
			// clang-format on
			return table;
		}
	}

	void Dispatch(const json& a_message)
	{
		const auto name = a_message.value("a", ""s);
		const auto& table = Table();
		const auto it = table.find(name);
		if (it == table.end()) {
			logger::warn("Prisma UI: unknown action \"{}\"", name);
			return;
		}
		Act act{ a_message };
		act.cell = a_message.value("cell", RE::FormID{ 0 });
		act.ref = act.Ref("ref");
		if (it->second.needsRef && !act.ref) {
			logger::warn("Prisma UI: action \"{}\" without a valid ref ({})", name, act.Str("ref"));
			return;
		}
		logger::debug("Prisma UI: {}{} {}{}", name, act.Str("op").empty() ? ""s : " " + act.Str("op"), act.ref ? act.ref->ToString() : ""s,
			act.Str("pattern").empty() ? ""s : " " + act.Str("pattern"));
		it->second.handler(act);

		switch (it->second.after) {
		case After::Counts:
			panel::PanelModel::Get().RequestRefresh(panel::Refresh::Full);
			break;
		case After::Displays:
			panel::DisplaysModel::Get().RequestRefresh(true);
			panel::PanelModel::Get().RequestRefresh(panel::Refresh::Light);
			break;
		case After::Home:
			panel::PanelModel::Get().RequestRefresh(panel::Refresh::Light);
			break;
		case After::None:
			break;
		}
	}
}
