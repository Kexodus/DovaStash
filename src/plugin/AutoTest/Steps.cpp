#include "AutoTest/Steps.h"

#include "AutoTest/LogCapture.h"
#include "Controller.h"
#include "Events/EventSinks.h"
#include "Game/Displays.h"
#include "Game/Eligibility.h"
#include "Game/FormUtil.h"
#include "Game/ItemMover.h"
#include "Home/HomeRegistry.h"
#include "Home/Store.h"
#include "Hooks/CraftingHooks.h"
#include "Hooks/RefNames.h"
#include "Input/InputHandler.h"
#include "Settings.h"
#include "Sort/CraftingStorage.h"
#include "Sort/DisplayFiller.h"
#include "UI/ArmorSetMenu.h"
#include "UI/MessageBox.h"
#include "UI/Panel/DisplaysModel.h"
#include "UI/Panel/PanelModel.h"
#include "UI/Prisma/PrismaHost.h"
#include "UI/Prisma/PrismaJson.h"

#include <Windows.h>

#include <dova/core/TextFile.h>

#include <regex>
#include <sstream>

namespace dova::autotest
{
	void Context::Record(bool a_ok, std::string a_what, std::string a_detail)
	{
		if (a_ok) {
			logger::info("AutoTest:   ok   {}{}", a_what, a_detail.empty() ? "" : std::format(" ({})", a_detail));
		} else {
			logger::warn("AutoTest:   FAIL {}{}", a_what, a_detail.empty() ? "" : std::format(": {}", a_detail));
		}
		if (test) {
			test->checks.push_back(CheckRecord{ a_ok, std::move(a_what), std::move(a_detail) });
		}
	}

	namespace
	{
		// --- small helpers ---------------------------------------------------------------------------------

		std::string Text(const Json& a_value)
		{
			return a_value.is_string() ? a_value.get<std::string>() : a_value.dump();
		}

		std::optional<core::FormRef> Ref(const Json& a_value)
		{
			return a_value.is_string() ? core::FormRef::Parse(a_value.get<std::string>()) : std::nullopt;
		}

		RE::TESBoundObject* Item(const Json& a_step, std::string_view a_key = "item")
		{
			const auto it = a_step.find(a_key);
			if (it == a_step.end()) {
				return nullptr;
			}
			const auto ref = Ref(*it);
			auto*      form = ref ? game::LookupForm(*ref) : nullptr;
			return form ? form->As<RE::TESBoundObject>() : nullptr;
		}

		std::string Name(const RE::TESForm* a_form)
		{
			return a_form ? game::Describe(a_form) : "(none)"s;
		}

		home::Home* CurrentHome()
		{
			return home::HomeRegistry::Get().Current();
		}

		RE::TESObjectCELL* PlayerCell()
		{
			auto* player = game::Player();
			return player ? player->GetParentCell() : nullptr;
		}

		// "player", "master" (the current home's master), or a FormRef.
		RE::TESObjectREFR* Holder(const Json& a_value)
		{
			const auto text = a_value.is_string() ? a_value.get<std::string>() : "player"s;
			if (core::IEquals(text, "player")) {
				return game::Player();
			}
			if (core::IEquals(text, "master")) {
				auto* home = CurrentHome();
				return home && home->layout && home->layout->master ? game::LookupRef(*home->layout->master) : nullptr;
			}
			const auto ref = core::FormRef::Parse(text);
			return ref ? game::LookupRef(*ref) : nullptr;
		}

		std::string HolderName(const Json& a_value)
		{
			return a_value.is_string() ? a_value.get<std::string>() : "player"s;
		}

		// Failure text when `a_value` does not meet the step's eq / ne / ge / gt / le / lt; nullopt when it does.
		std::optional<std::string> Compare(std::int64_t a_value, const Json& a_step)
		{
			static constexpr std::array<std::pair<std::string_view, std::string_view>, 6> kOps{ { { "eq", "==" }, { "ne", "!=" }, { "ge", ">=" },
				{ "gt", ">" }, { "le", "<=" }, { "lt", "<" } } };
			for (const auto& [key, symbol] : kOps) {
				const auto it = a_step.find(key);
				if (it == a_step.end() || !it->is_number()) {
					continue;
				}
				const auto want = it->get<std::int64_t>();
				const bool ok = key == "eq" ? a_value == want : key == "ne" ? a_value != want : key == "ge" ? a_value >= want :
				                key == "gt" ? a_value > want : key == "le" ? a_value <= want : a_value < want;
				if (!ok) {
					return std::format("is {}, expected {} {}", a_value, symbol, want);
				}
			}
			return std::nullopt;
		}

		std::string Expectation(const Json& a_step)
		{
			std::string out;
			for (const auto* key : { "eq", "ne", "ge", "gt", "le", "lt" }) {
				if (const auto it = a_step.find(key); it != a_step.end()) {
					out += std::format(" {} {}", key, it->dump());
				}
			}
			return out;
		}

		std::string ThreadId()
		{
			std::ostringstream out;
			out << std::this_thread::get_id();
			return out.str();
		}

		// The menus that are open, for failure details ("HUD Menu, Cursor Menu").
		std::string OpenMenus()
		{
			std::string out;
			auto*       ui = RE::UI::GetSingleton();
			if (!ui) {
				return out;
			}
			for (const auto& [name, entry] : ui->menuMap) {
				if (ui->IsMenuOpen(name.c_str())) {
					out += (out.empty() ? "" : ", ") + std::string(name.c_str());
				}
			}
			return out;
		}

		// --- inventories -----------------------------------------------------------------------------------

		bool IsTempered(const RE::ExtraDataList* a_x)
		{
			const auto* health = a_x->GetByType<RE::ExtraHealth>();
			return health && health->health > 1.0001f;
		}

		bool IsRenamed(const RE::ExtraDataList* a_x, std::string_view a_name = {})
		{
			const auto* text = a_x->GetByType<RE::ExtraTextDisplayData>();
			if (!text || text->ownerInstance.get() != RE::ExtraTextDisplayData::DisplayDataType::kCustomName) {
				return false;
			}
			return a_name.empty() || std::string_view(text->displayName.c_str()).find(a_name) != std::string_view::npos;
		}

		bool IsStolen(const RE::ExtraDataList* a_x)
		{
			const auto* owner = a_x->GetByType<RE::ExtraOwnership>();
			return owner && owner->owner && owner->owner->GetFormID() != game::kPlayerBaseID;
		}

		bool IsWorn(const RE::ExtraDataList* a_x)
		{
			return a_x->HasType<RE::ExtraWorn>() || a_x->HasType<RE::ExtraWornLeft>();
		}

		bool IsSpecial(const RE::ExtraDataList* a_x)
		{
			return IsTempered(a_x) || IsRenamed(a_x) || IsStolen(a_x) || IsWorn(a_x) || a_x->HasType<RE::ExtraHotkey>() ||
			       a_x->HasType<RE::ExtraEnchantment>() || a_x->HasType<RE::ExtraSoul>();
		}

		// Copies of `a_object` in `a_ref`, all of them or only those matching `a_filter` ("plain", "tempered",
		// "renamed" or "renamed:<text>", "stolen", "worn", "favorite").
		std::int32_t CountIn(RE::TESObjectREFR* a_ref, RE::TESBoundObject* a_object, std::string_view a_filter = {})
		{
			if (!a_ref || !a_object) {
				return 0;
			}
			const auto inventory = a_ref->GetInventory([&](RE::TESBoundObject& a_o) { return &a_o == a_object; });
			const auto it = inventory.find(a_object);
			if (it == inventory.end()) {
				return 0;
			}
			const auto total = it->second.first;
			if (a_filter.empty()) {
				return total;
			}
			const auto* entry = it->second.second.get();
			std::int32_t matching = 0;
			std::int32_t special = 0;
			if (entry && entry->extraLists) {
				for (const auto* x : *entry->extraLists) {
					if (!x) {
						continue;
					}
					const auto n = x->GetCount();
					if (IsSpecial(x)) {
						special += n;
					}
					bool match = false;
					if (a_filter == "tempered") {
						match = IsTempered(x);
					} else if (a_filter.starts_with("renamed")) {
						match = IsRenamed(x, a_filter.size() > 8 ? a_filter.substr(8) : std::string_view{});
					} else if (a_filter == "stolen") {
						match = IsStolen(x);
					} else if (a_filter == "worn") {
						match = IsWorn(x);
					} else if (a_filter == "favorite") {
						match = x->HasType<RE::ExtraHotkey>();
					}
					if (match) {
						matching += n;
					}
				}
			}
			return a_filter == "plain" ? total - special : matching;
		}

		// Harness ignore list (every snapshot, every plan): forms that are no items. A container's base inventory can
		// list a leveled list (LVLI, e.g. Skyrim.esm|0x0010FCFB LItemBarrelFoodSame70 in a Hearthfire barrel) until the
		// engine resolves it into items when the container is first opened or resets; it then "disappears". Not a move
		// of Dova Stash's: left out.
		bool IsEngineToken(const RE::TESBoundObject* a_object)
		{
			return a_object->Is(RE::FormType::LeveledItem);
		}

		void Collect(Snapshot& a_snap, const std::string& a_holder, RE::TESObjectREFR* a_ref)
		{
			if (!a_ref) {
				return;
			}
			auto& counts = a_snap.holders[a_holder];
			for (const auto& [object, count] : a_ref->GetInventoryCounts()) {
				if (object && count > 0 && !IsEngineToken(object)) {
					const auto ref = game::ToFormRef(object);
					counts[ref ? ref->ToString() : game::Describe(object)] += count;
				}
			}
		}

		// A weapon or shield lying in the world: what a weapon rack holds (the item itself, moved onto it). Not books
		// or plaque items: a bookshelf shows copies of the books it holds, which would count twice.
		bool IsLooseItem(RE::TESObjectREFR* a_ref)
		{
			const auto* base = a_ref ? a_ref->GetBaseObject() : nullptr;
			if (!base || a_ref->IsDisabled() || a_ref->IsDeleted()) {
				return false;
			}
			const auto* armor = base->As<RE::TESObjectARMO>();
			return base->Is(RE::FormType::Weapon) || (armor && armor->IsShield());
		}

		// Where the racks of `a_displays` hold their weapon: each trigger's bounds (the test Displays' RackHoldsItem
		// uses). A loose weapon anywhere else (a pickaxe by a Hearthfire woodpile) is the game's: NPCs take it.
		std::vector<std::pair<RE::NiPoint3, float>> RackZones(const std::vector<game::FoundDisplay>& a_displays)
		{
			std::vector<std::pair<RE::NiPoint3, float>> zones;
			for (const auto& d : a_displays) {
				auto* trigger = d.kind == core::DisplayKind::Rack ? RE::TESForm::LookupByID<RE::TESObjectREFR>(d.trigger) : nullptr;
				auto* root = trigger ? trigger->Get3D() : nullptr;
				if (!root) {
					continue;
				}
				const bool bounded = root->worldBound.radius > 1.0f;
				zones.emplace_back(bounded ? root->worldBound.center : root->world.translate, bounded ? std::clamp(root->worldBound.radius, 48.0f, 160.0f) : 96.0f);
			}
			return zones;
		}

		// The copy a player can activate on a particular rack. Missing trigger 3D leaves the check undecided.
		RE::TESObjectREFR* FindRackItem(const game::FoundDisplay& a_rack, RE::TESObjectCELL* a_cell, RE::TESBoundObject* a_item, bool& a_judged)
		{
			const auto zones = RackZones({ a_rack });
			a_judged = a_cell && a_item && !zones.empty();
			if (!a_judged) {
				return nullptr;
			}
			const auto& [center, radius] = zones.front();
			RE::TESObjectREFR* held = nullptr;
			a_cell->ForEachReference([&](RE::TESObjectREFR* a_ref) {
				if (IsLooseItem(a_ref) && a_ref->GetBaseObject() == a_item && a_ref->GetPosition().GetDistance(center) <= radius) {
					held = a_ref;
					return RE::BSContainer::ForEachResult::kStop;
				}
				return RE::BSContainer::ForEachResult::kContinue;
			});
			return held;
		}

		// The books a bookshelf let go. A shelf holds a book twice: in its container and as the copy its script put on a
		// marker. When that copy leaves the shelf's trigger, the script takes the book out of the container and off its
		// slot, and the copy is the book from then on. That also happens to books nobody touched: leaving the cell sends
		// the trigger's leave events (the fixed book markers' too), and a script engine that lags runs them once the
		// player is back. Only copies made in play (dynamic references); the cell's own loose books are not the player's.
		void CollectLooseBooks(Snapshot& a_snap, const std::vector<game::FoundDisplay>& a_displays, RE::TESObjectCELL* a_cell)
		{
			std::set<RE::TESBoundObject*> books;
			a_cell->ForEachReference([&](RE::TESObjectREFR* a_ref) {
				if (auto* base = a_ref && a_ref->GetFormID() >= 0xFF000000 ? a_ref->GetBaseObject() : nullptr; base && base->Is(RE::FormType::Book)) {
					books.insert(base);
				}
				return RE::BSContainer::ForEachResult::kContinue;
			});
			for (auto* book : books) {
				std::optional<std::set<RE::FormID>> loose;  // on no shelf's slot
				for (const auto& d : a_displays) {
					if (d.kind != core::DisplayKind::Bookshelf) {
						continue;
					}
					auto here = game::LooseBooks(d, book);
					if (loose) {
						std::erase_if(*loose, [&](RE::FormID a_id) { return !here.contains(a_id); });
					} else {
						loose = std::move(here);
					}
				}
				const auto n = loose ? std::ranges::count_if(*loose, [](RE::FormID a_id) { return a_id >= 0xFF000000; }) : 0;
				if (n > 0) {
					const auto ref = game::ToFormRef(book);
					a_snap.looseBooks[ref ? ref->ToString() : game::Describe(book)] = static_cast<std::int32_t>(n);
				}
			}
		}

		// The player, every container of the player's cell, what its displays hold (a mannequin's worn armor;
		// a rack's weapon lies in the world: every weapon and shield within a rack's trigger bounds, as "world";
		// an item plaque made for one item that shows it (its script's placed flag): that item, which the script
		// keeps in no inventory, so a copy put up is held, not lost)
		// and, in a home over several cells (DESIGN §6.7), the layout's containers in its other cells that are in
		// memory (persistent ones): a Deposit from the grounds into the hall, or onto a mannequin, is a move, not a
		// loss. Other loose items are left out: NPCs pick them up or eat them, which is not Dova Stash's doing.
		Snapshot TakeSnapshot()
		{
			Snapshot snap;
			Collect(snap, "player", game::Player());
			std::set<RE::TESObjectREFR*> seen;
			if (auto* cell = PlayerCell()) {
				auto&      world = snap.holders["world"];
				const auto displays = game::FindDisplays(cell);
				const auto zones = RackZones(displays);
				const auto onRack = [&](RE::TESObjectREFR* a_ref) {
					return std::ranges::any_of(zones, [&](const auto& a_zone) { return a_ref->GetPosition().GetDistance(a_zone.first) <= a_zone.second; });
				};
				cell->ForEachReference([&](RE::TESObjectREFR* a_ref) {
					if (a_ref && game::IsContainerRef(a_ref) && !a_ref->IsDisabled()) {
						const auto ref = game::ToFormRef(a_ref);
						Collect(snap, ref ? ref->ToString() : game::Describe(a_ref), a_ref);
						seen.insert(a_ref);
					} else if (IsLooseItem(a_ref) && onRack(a_ref)) {
						auto*      base = a_ref->GetBaseObject();
						const auto ref = game::ToFormRef(base);
						world[ref ? ref->ToString() : game::Describe(base)] += std::max<std::int32_t>(1, a_ref->extraList.GetCount());
					}
					return RE::BSContainer::ForEachResult::kContinue;
				});
				for (const auto& d : displays) {
					auto* object = RE::TESForm::LookupByID<RE::TESObjectREFR>(d.ref);
					if (d.kind == core::DisplayKind::Mannequin && object && !seen.contains(object)) {
						Collect(snap, "mannequin " + game::Describe(object), object);
						seen.insert(object);
					} else if (d.kind == core::DisplayKind::Item && object && d.placed.value_or(false) && d.items.size() == 1) {
						const auto item = game::ToFormRef(d.items.front());
						snap.holders["plaque " + game::Describe(object)][item ? item->ToString() : game::Describe(d.items.front())] += 1;
					}
				}
				CollectLooseBooks(snap, displays, cell);
			}
			if (auto* home = CurrentHome(); home && home->layout) {
				auto add = [&](const core::FormRef& a_ref) {
					auto* object = game::LookupRef(a_ref);
					// An unbuilt or temporarily disabled layout container can still hold stock. Read its
					// actual baseline, including when the test enables it between snapshot and count.
					if (object && !seen.contains(object) && game::IsContainerRef(object) && !object->IsDeleted() &&
						!(object->IsDisabled() && game::IsUndeletedRef(object))) {
						Collect(snap, a_ref.ToString(), object);
						seen.insert(object);
					}
				};
				if (home->layout->master) {
					add(*home->layout->master);
				}
				for (const auto& area : home->layout->cells) {
					if (area.master) {
						add(*area.master);
					}
				}
				for (const auto& c : home->layout->containers) {
					add(c.ref);
				}
			}
			return snap;
		}

		Snapshot::Counts Totals(const Snapshot& a_snap)
		{
			Snapshot::Counts out;
			for (const auto& [holder, counts] : a_snap.holders) {
				for (const auto& [item, n] : counts) {
					out[item] += n;
				}
			}
			return out;
		}

		// --- files -------------------------------------------------------------------------------------------

		std::filesystem::path LayoutFile(const core::FormRef& a_cell)
		{
			return home::Store::Get().LayoutPath(a_cell);
		}

		// Where `save <name>` writes: My Games/<edition>/<sLocalSavePath> (Saves\ by default). Under the test profile MO2
		// keeps saves per profile (LocalSaves), so a test save never lands among the player's.
		std::filesystem::path SaveFile(const std::string& a_name)
		{
			auto        dir = SKSE::log::log_directory().value_or(std::filesystem::path{}).parent_path();
			std::string local = "Saves\\";
			if (auto* ini = RE::INISettingCollection::GetSingleton()) {
				if (auto* setting = ini->GetSetting("sLocalSavePath:General"); setting && setting->GetType() == RE::Setting::Type::kString &&
																				   setting->data.s && *setting->data.s) {
					local = setting->data.s;
				}
			}
			return dir / local / (a_name + ".ess");
		}

		std::optional<std::filesystem::path> BackupFile(const core::FormRef& a_cell)
		{
			// The newest entry of the layout's history (DESIGN §6.6), what Restore last setup brings back.
			const auto history = home::Store::History(home::Store::Get().LayoutPath(a_cell));
			if (history.empty()) {
				return std::nullopt;
			}
			return history.front().path;
		}

		// `a_relative` ("Outfits.json", "Layouts/x.json.20200101-000000.bak"; UTF-8, forward slashes) under `a_root`, or
		// nullopt when it is empty, absolute or climbs out ("..").
		std::optional<std::filesystem::path> UnderRoot(const std::filesystem::path& a_root, std::string_view a_relative)
		{
			const auto relative = std::filesystem::path(std::u8string(a_relative.begin(), a_relative.end())).lexically_normal();
			if (relative.empty() || relative.is_absolute() || relative.has_root_name() || *relative.begin() == "..") {
				return std::nullopt;
			}
			return a_root / relative;
		}

		std::optional<Json> ReadJson(const std::filesystem::path& a_path, std::string& a_error)
		{
			const auto text = core::ReadTextFile(a_path, &a_error);
			if (!text) {
				// JsonCheck accepts this sentinel for "absent" only. A locked or unreadable
				// file is a failed check, not evidence of successful removal.
				std::error_code ec;
				if (!std::filesystem::exists(a_path, ec) && !ec) {
					a_error = "file not found";
				}
				return std::nullopt;
			}
			try {
				return Json::parse(*text);
			} catch (const std::exception& e) {
				a_error = std::format("not JSON: {}", e.what());
				return std::nullopt;
			}
		}

		// "Layouts" (and "Backups": the history lives next to the layouts) and "TemplatesUser" in the run's player data
		// folder; "PlayerData" that folder itself (Filters.json, Outfits.json, Settings.json, Migration.json and their
		// history); "Legacy" its legacy Data folder (what MigrateLegacy reads); "DataLayouts" the real Data folder's
		// Layouts, where nothing may be written any more (DESIGN §6.6).
		std::filesystem::path DirOf(std::string_view a_name)
		{
			if (core::IEquals(a_name, "PlayerData")) {
				return home::Store::PlayerDir();
			}
			if (core::IEquals(a_name, "TemplatesUser")) {
				return home::Store::PlayerFile("Templates/User");
			}
			if (core::IEquals(a_name, "Legacy")) {
				return home::Store::LegacyDir() / "Layouts";
			}
			if (core::IEquals(a_name, "DataLayouts")) {
				return std::filesystem::path{ home::Store::kRoot } / "Layouts";
			}
			return home::Store::PlayerFile("Layouts");
		}

		// `a_want` is in `a_have`: equal scalars, a substring of a string, an object whose keys all match, or (for
		// arrays) an element that does.
		bool Contains(const Json& a_have, const Json& a_want)
		{
			if (a_want.is_array()) {
				return a_have.is_array() && std::ranges::all_of(a_want, [&](const Json& w) { return Contains(a_have, w); });
			}
			if (a_have.is_array()) {
				return std::ranges::any_of(a_have, [&](const Json& e) { return Contains(e, a_want); });
			}
			if (a_want.is_object() && a_have.is_object()) {
				for (const auto& [key, value] : a_want.items()) {
					const auto it = a_have.find(key);
					if (it == a_have.end() || !(value.is_object() || value.is_array() ? Contains(*it, value) : *it == value)) {
						return false;
					}
				}
				return true;
			}
			if (a_want.is_string() && a_have.is_string()) {
				return core::IEquals(a_have.get<std::string>(), a_want.get<std::string>()) ||
				       a_have.get<std::string>().find(a_want.get<std::string>()) != std::string::npos;
			}
			return a_have == a_want;
		}

		CheckRecord JsonCheck(const std::string& a_what, const std::optional<Json>& a_doc, const std::string& a_error, const Json& a_step)
		{
			CheckRecord r{ false, a_what, {} };
			if (!a_doc) {
				r.ok = a_step.value("absent", false) && a_error == "file not found";
				r.detail = a_error;
				return r;
			}
			const auto pointerText = a_step.value("pointer", ""s);
			Json::json_pointer pointer;
			try {
				pointer = Json::json_pointer(pointerText);
			} catch (const std::exception& e) {
				r.detail = std::format("bad pointer: {}", e.what());
				return r;
			}
			const bool exists = a_doc->contains(pointer);
			if (a_step.value("absent", false)) {
				r.ok = !exists;
				r.detail = exists ? std::format("is {}", (*a_doc)[pointer].dump()) : "";
				return r;
			}
			if (!exists) {
				r.detail = "missing";
				return r;
			}
			const auto& value = (*a_doc)[pointer];
			r.ok = true;
			if (const auto it = a_step.find("eq"); it != a_step.end()) {
				// Strings match ignoring case, unless "exact": true (a name's case is what is checked).
				r.ok = value == *it || (!a_step.value("exact", false) && value.is_string() && it->is_string() &&
										   core::IEquals(value.get<std::string>(), it->get<std::string>()));
			}
			if (const auto it = a_step.find("contains"); r.ok && it != a_step.end()) {
				r.ok = Contains(value, *it);
			}
			if (const auto it = a_step.find("lacks"); r.ok && it != a_step.end()) {
				r.ok = !Contains(value, *it);
			}
			if (const auto it = a_step.find("size"); r.ok && it != a_step.end()) {
				r.ok = (value.is_array() || value.is_object()) && value.size() == it->get<std::size_t>();
			}
			if (!r.ok) {
				auto text = value.dump();
				if (text.size() > 600) {
					text = text.substr(0, 600) + "...";
				}
				r.detail = std::format("is {}", text);
			}
			return r;
		}

		// --- checks ----------------------------------------------------------------------------------------

		// Records `a_eval` now, or (with "within": seconds) keeps evaluating it until it passes or time is up.
		std::optional<Wait> Check(const Json& a_step, Context& a_ctx, std::function<CheckRecord()> a_eval)
		{
			const double within = a_step.value("within", 0.0);
			auto         first = a_eval();
			if (first.ok || within <= 0.0) {
				a_ctx.Record(first.ok, std::move(first.what), std::move(first.detail));
				return std::nullopt;
			}
			auto last = std::make_shared<CheckRecord>(std::move(first));
			Wait wait;
			wait.what = last->what;
			wait.deadline = Clock::now() + std::chrono::milliseconds(static_cast<std::int64_t>(within * 1000.0));
			wait.done = [a_eval, last]() {
				*last = a_eval();
				return last->ok;
			};
			wait.finish = [&a_ctx, last](bool) { a_ctx.Record(last->ok, last->what, last->detail); };
			return wait;
		}

		std::optional<Wait> CheckLayout(const Json& a_step, Context& a_ctx, const core::FormRef& a_cell, std::function<CheckRecord()> a_read)
		{
			// An explicit fixture lock is testing the old primary. Otherwise let the game's
			// scheduled retries finish before inspecting the file, even for absence checks.
			const auto within = a_step.value("within", 7.0);
			if (!a_ctx.layoutLocks.empty() || !home::Store::Get().LayoutBusy(a_cell) || within <= 0.0) {
				return Check(a_step, a_ctx, std::move(a_read));
			}
			return Check(Json{ { "within", within } }, a_ctx, [cell = a_cell, read = std::move(a_read)]() {
				if (home::Store::Get().LayoutPending(cell)) {
					return CheckRecord{ false, "read saved layout " + cell.ToString(), "primary write still pending" };
				}
				return read();
			});
		}

		std::uint64_t SinceMark(const Json& a_step, const Context& a_ctx, std::string_view a_default = "test")
		{
			const auto since = a_step.value("since", std::string(a_default));
			return since == "run"    ? a_ctx.runMark :
			       since == "plan"   ? a_ctx.planMark :
			       since == "step"   ? a_ctx.stepMark :
			       since == "action" ? a_ctx.actionMark :
			                           a_ctx.testMark;
		}

		CheckRecord LogCheck(const Json& a_step, std::uint64_t a_since, std::string a_prefix)
		{
			const auto        contains = a_step.value("contains", ""s);
			const auto        regexText = a_step.value("regex", ""s);
			const bool        absent = a_step.value("absent", false);
			std::optional<std::regex> pattern;
			if (!regexText.empty()) {
				pattern.emplace(regexText, std::regex::ECMAScript | std::regex::icase);
			}
			std::int64_t matches = 0;
			std::string  firstMatch;
			std::optional<double> number;
			for (const auto& line : logcap::Since(a_since)) {
				if (!a_prefix.empty() && !line.text.starts_with(a_prefix)) {
					continue;
				}
				bool hit = false;
				if (pattern) {
					std::smatch m;
					hit = std::regex_search(line.text, m, *pattern);
					if (hit && m.size() > 1 && !number) {
						try {
							number = std::stod(m[1].str());
						} catch (...) {
						}
					}
				} else {
					hit = line.text.find(contains) != std::string::npos;
				}
				if (hit) {
					++matches;
					if (firstMatch.empty()) {
						firstMatch = line.text;
					}
				}
			}
			const auto what = std::format("{}{} \"{}\"", a_prefix.empty() ? "log" : "notify", absent ? " lacks" : " has",
				pattern ? regexText : contains);
			CheckRecord r{ false, what, {} };
			if (absent) {
				r.ok = matches == 0;
				r.detail = r.ok ? "" : std::format("found: {}", firstMatch);
				return r;
			}
			if (const auto it = a_step.find("count"); it != a_step.end()) {
				r.ok = matches == it->get<std::int64_t>();
				r.detail = std::format("{} line(s){}", matches, firstMatch.empty() ? "" : ": " + firstMatch);
				return r;
			}
			r.ok = matches > 0;
			if (r.ok && a_step.contains("max")) {
				r.ok = number && *number <= a_step["max"].get<double>();
				r.detail = number ? std::format("{} (max {})", *number, a_step["max"].get<double>()) : "no number captured";
				return r;
			}
			r.detail = r.ok ? firstMatch : "not found";
			return r;
		}

		std::optional<Wait> RunCheck(const std::string& a_kind, const Json& s, Context& c)
		{
			if (a_kind == "count") {
				return Check(s, c, [s, &c]() {
					auto*       holder = Holder(s.value("in", Json("player")));
					auto*       item = Item(s);
					const auto  filter = s.value("filter", ""s);
					CheckRecord r{ false, std::format("count {}{} in {}{}", Name(item), filter.empty() ? "" : " (" + filter + ")", HolderName(s.value("in", Json("player"))),
											  Expectation(s)),
						{} };
					if (!holder || !item) {
						r.detail = !holder ? "holder not found" : "item not found";
						return r;
					}
					auto n = static_cast<std::int64_t>(CountIn(holder, item, filter));
					if (const auto from = s.find("from"); from != s.end()) {
						// A change since a snapshot: what was there before (a home's own clutter) does not count.
						const auto name = from->get<std::string>();
						r.what += std::format(" (change since {})", name);
						const auto snap = c.snapshots.find(name);
						if (snap == c.snapshots.end()) {
							r.detail = "no such snapshot";
							return r;
						}
						const auto holderRef = game::ToFormRef(holder);
						const auto holderKey = holder == game::Player() ? "player"s : holderRef ? holderRef->ToString() : game::Describe(holder);
						const auto& holders = snap->second.holders;
						const auto  h = holders.find(holderKey);
						if (h == holders.end()) {
							r.detail = std::format("holder {} was not captured in the snapshot", holderKey);
							return r;
						}
						const auto itemRef = game::ToFormRef(item);
						if (const auto i = h->second.find(itemRef ? itemRef->ToString() : game::Describe(item)); i != h->second.end()) {
							n -= i->second;
						}
					}
					const auto failure = Compare(n, s);
					r.ok = !failure;
					r.detail = failure.value_or(std::format("{}", n));
					return r;
				});
			}
			if (a_kind == "gold") {
				return Check(s, c, [s, &c]() {
					auto*      gold = RE::TESForm::LookupByID<RE::TESBoundObject>(0xF);
					const auto now = CountIn(game::Player(), gold);
					CheckRecord r{ false, "gold", {} };
					std::int64_t want = 0;
					if (const auto snap = s.find("snapshot"); snap != s.end()) {
						const auto it = c.snapshots.find(snap->get<std::string>());
						if (it == c.snapshots.end()) {
							r.detail = "no such snapshot";
							return r;
						}
						const auto& player = it->second.holders["player"];
						const auto  g = player.find("Skyrim.esm|0x0000000F");
						want = g != player.end() ? g->second : 0;
						const auto quoted = c.quote ? c.quote->gold : 0;
						want += s.value("plusQuote", false) ? quoted : 0;
						want -= s.value("minusQuote", false) ? quoted : 0;
						want += s.value("plus", 0);
						r.what = std::format("gold == snapshot {}{}", snap->get<std::string>(), s.value("plusQuote", false) ? " + quote" : s.value("minusQuote", false) ? " - quote" : "");
						r.ok = now == want;
						r.detail = std::format("is {}, expected {}", now, want);
						return r;
					}
					const auto failure = Compare(now, s);
					r.what += Expectation(s);
					r.ok = !failure;
					r.detail = failure.value_or(std::format("{}", now));
					return r;
				});
			}
			if (a_kind == "log" || a_kind == "notify") {
				const auto since = SinceMark(s, c);
				const auto prefix = a_kind == "notify" ? "Notify: "s : ""s;
				auto       step = s;
				if (!s.contains("within") && !s.value("absent", false)) {
					step["within"] = 3.0;  // most lines come from a task or a short delay
				}
				return Check(step, c, [step, since, prefix]() { return LogCheck(step, since, prefix); });
			}
			if (a_kind == "noErrors") {
				const auto since = SinceMark(s, c);
				return Check(s, c, [s, since]() {
					std::vector<std::string> except;
					for (const auto& e : s.value("except", Json::array())) {
						except.push_back(Text(e));
					}
					std::vector<std::string> errors;
					for (const auto& line : logcap::Since(since)) {
						if (line.level >= spdlog::level::err &&
							std::ranges::none_of(except, [&](const std::string& e) { return line.text.find(e) != std::string::npos; })) {
							errors.push_back(line.text);
						}
					}
					return CheckRecord{ errors.empty(), "no [error] lines", errors.empty() ? "" : std::format("{} error(s), first: {}", errors.size(), errors.front()) };
				});
			}
			if (a_kind == "layout") {
				// "display": a display's ref; "pointer" is then inside its entry ("/learned"), wherever it is in "displays".
				const auto cell = s.contains("cell") ? Ref(s["cell"]).value_or(c.home) : c.home;
				return CheckLayout(s, c, cell, [s, cell]() {
					std::string error;
					const auto  doc = ReadJson(LayoutFile(cell), error);
					Json        step = s;  // its pointer made relative to "display"'s entry
					if (const auto display = s.contains("display") ? Ref(s["display"]) : std::nullopt; display && doc) {
						std::string at = "/displays/999999";  // no entry: "missing" (or "absent" passes)
						if (const auto it = doc->find("displays"); it != doc->end() && it->is_array()) {
							for (std::size_t i = 0; i < it->size(); ++i) {
								const auto& entry = (*it)[i];
								if (entry.is_object() && entry.contains("ref") && Ref(entry["ref"]) == display) {
									at = std::format("/displays/{}", i);
									break;
								}
							}
						}
						step["pointer"] = at + s.value("pointer", ""s);
					}
					return JsonCheck(std::format("layout {}{}", s.value("pointer", ""s), s.contains("eq") ? " == " + s["eq"].dump() :
																								s.contains("contains") ? " has " + s["contains"].dump() :
																								s.contains("lacks") ? " lacks " + s["lacks"].dump() :
																								s.value("absent", false) ? " absent" : ""),
						doc, error, step);
				});
			}
			if (a_kind == "templateFile") {
				return Check(s, c, [s]() {
					const auto  name = s.value("name", ""s);
					const auto  path = home::Store::PlayerFile("Templates/User") / std::filesystem::path(std::u8string(name.begin(), name.end()));
					std::string error;
					const auto  doc = ReadJson(path, error);
					return JsonCheck(std::format("template {} {}{}", name, s.value("pointer", ""s), s.contains("eq") ? " == " + s["eq"].dump() : ""), doc, error, s);
				});
			}
			if (a_kind == "settingsFile") {
				// Inspect MO2's winning file, not the already-applied in-memory values.
				return Check(s, c, [s]() {
					std::string error;
					const auto bytes = core::ReadTextFile(std::filesystem::path{ Settings::kPath }, &error);
					if (!bytes) {
						return CheckRecord{ false, "read settings INI", error };
					}
					for (const auto& expected : s.at("contains")) {
						if (!bytes->contains(Text(expected))) {
							return CheckRecord{ false, "settings INI", "missing " + Text(expected) };
						}
					}
					return CheckRecord{ true, "settings INI has the saved values, comment and unknown key", {} };
				});
			}
			if (a_kind == "playerFile") {
				// A file of the run's player data folder (DESIGN §6.6; the test run's, never the player's): "name" relative to
				// it ("Outfits.json", "Filters.json", "Settings.json", "Migration.json"), with the layout check's pointer and
				// comparisons; "absent": true with no pointer passes when the file is not there.
				return Check(s, c, [s]() {
					const auto  name = s.value("name", ""s);
					const auto  path = UnderRoot(home::Store::PlayerDir(), name);
					std::string error = "not a path in the player data folder";
					const auto  doc = path ? ReadJson(*path, error) : std::nullopt;
					return JsonCheck(std::format("player file {} {}{}", name, s.value("pointer", ""s), s.contains("eq") ? " == " + s["eq"].dump() : ""), doc, error, s);
				});
			}
			if (a_kind == "backupFile") {
				return Check(s, c, [s, home = c.home]() {
					const auto  path = BackupFile(home);
					std::string error = "no backup folder";
					const auto  doc = path ? ReadJson(*path, error) : std::nullopt;
					return JsonCheck(std::format("backup copy {}", s.value("pointer", ""s)), doc, error, s);
				});
			}
			if (a_kind == "layoutFile") {
				const auto cell = s.contains("cell") ? Ref(s["cell"]).value_or(c.home) : c.home;
				return CheckLayout(s, c, cell, [s, cell]() {
					std::error_code ec;
					const bool      exists = std::filesystem::exists(LayoutFile(cell), ec);
					if (ec) {
						return CheckRecord{ false, "inspect layout file", ec.message() };
					}
					const bool      want = s.value("exists", true);
					std::string     content;
					if (exists && s.contains("text")) {
						std::string error;
						const auto text = core::ReadTextFile(LayoutFile(cell), &error);
						if (!text) {
							return CheckRecord{ false, "read layout file", error };
						}
						content = *text;
					}
					const bool textOk = !s.contains("text") || content == s["text"].get<std::string>();
					return CheckRecord{ exists == want && textOk, std::format("layout file {}{}", want ? "exists" : "absent", s.contains("text") ? " with its text unchanged" : ""),
						std::format("exists: {}{}", exists, textOk ? "" : ", text changed") };
				});
			}
			if (a_kind == "refName") {
				// The name the game shows for a reference (GetDisplayFullName: the prompt, the container menu, QuickLoot),
				// exactly ("eq"; case counts). "saved": false also asserts the save carries no name of ours on it (no
				// player-set ExtraTextDisplayData), which holds where names come from the layout through the detour.
				const auto parsed = Ref(s.value("ref", Json()));
				if (!parsed) {
					return Check(s, c, [s]() { return CheckRecord{ false, "a reference's name", std::format("\"ref\" is not a form ref: {}", Text(s.value("ref", Json()))) }; });
				}
				return Check(s, c, [s, ref = *parsed]() {
					auto*       object = game::LookupRef(ref);
					const auto  shown = object ? game::RefName(object) : "(not loaded)"s;
					const auto  saved = object ? game::SavedRefName(object) : std::string{};
					// "eq": shows exactly this; "ne": shows anything but this (a name taken off: the game's own, whatever it is).
					const bool  negate = s.contains("ne");
					const auto  want = s.value(negate ? "ne" : "eq", ""s);
					const bool  savedOk = !s.contains("saved") || s["saved"].get<bool>() == !saved.empty() || !hooks::refnames::Hooked();
					return CheckRecord{ (shown == want) != negate && savedOk, std::format("{} shows {}\"{}\"{}", ref.ToString(), negate ? "anything but " : "", want, s.contains("saved") ? std::format(", saved name {}", s["saved"].get<bool>() ? "present" : "absent") : ""),
						std::format("shows \"{}\", saved name \"{}\"", shown, saved) };
				});
			}
			if (a_kind == "files") {
				return Check(s, c, [s]() {
					const auto  dir = DirOf(s.value("dir", "Layouts"s));
					const auto  regexText = s.value("regex", ".*"s);
					std::regex  pattern(regexText, std::regex::ECMAScript | std::regex::icase);
					std::int64_t n = 0;
					std::error_code ec;
					for (auto it = std::filesystem::directory_iterator(dir, ec); !ec && it != std::filesystem::directory_iterator(); it.increment(ec)) {
						const auto name = it->path().filename().string();
						if (std::regex_match(name, pattern)) {
							++n;
						}
					}
					const auto failure = Compare(n, s);
					return CheckRecord{ !failure, std::format("files {}/{}{}", s.value("dir", "Layouts"s), regexText, Expectation(s)), failure.value_or(std::format("{}", n)) };
				});
			}
			if (a_kind == "prismaCard") {
				// The card the Prisma UI page was last told to open (Host::Open's context): "kind" (home, container, setup,
				// partOf, area, settings, display, mannequin), "ref" (a form ref, or null: the card names no reference),
				// "name" (its name contains it), "fields" (each key of the context equals this value: {"mayNotFit": false})
				// and "open" (true by default: the page has the input now; false: it is closed). An open card of a home must
				// also have been sent that home's containers and displays: a card without its data draws an empty window.
				return Check(s, c, [s]() {
					auto&       host = ui::prisma::Host::Get();
					const auto& ctx = host.LastOpened();
					CheckRecord r{ false, std::format("Prisma card {}", s.value("kind", "(any)"s)), {} };
					if (!host.Ready()) {
						r.detail = "the Prisma UI view is not there (Prisma UI installed?)";
						return r;
					}
					std::string problems;
					auto        problem = [&problems](std::string a_text) { problems += std::format("{}{}", problems.empty() ? "" : "; ", a_text); };
					if (!ctx.is_object()) {
						problem("no card opened yet");
					} else {
						if (s.contains("kind") && ctx.value("kind", ""s) != s["kind"].get<std::string>()) {
							problem(std::format("kind is \"{}\"", ctx.value("kind", ""s)));
						}
						if (s.contains("ref")) {
							const auto want = Ref(s["ref"]);
							const auto got = ctx.contains("ref") ? Ref(ctx["ref"]) : std::nullopt;
							r.what += std::format(" ref {}", want ? want->ToString() : "none"s);
							if (want != got) {
								problem(std::format("ref is {}", got ? got->ToString() : "none"s));
							}
						}
						if (s.contains("name")) {
							const auto want = s["name"].get<std::string>();
							r.what += std::format(" name \"{}\"", want);
							if (ctx.value("name", ""s).find(want) == std::string::npos) {
								problem(std::format("name is \"{}\"", ctx.value("name", ""s)));
							}
						}
						for (const auto& [key, value] : s.value("fields", Json::object()).items()) {
							r.what += std::format(" {}={}", key, value.dump());
							if (!ctx.contains(key) || ctx[key] != value) {
								problem(std::format("{} is {}", key, ctx.contains(key) ? ctx[key].dump() : "absent"s));
							}
						}
					}
					const bool wantOpen = s.value("open", true);
					if (wantOpen && ctx.is_object()) {
						const auto kind = ctx.value("kind", ""s);
						const auto cell = ctx.value("cell", RE::FormID{ 0 });
						if (cell && (kind == "home" || kind == "container" || kind == "setup" || kind == "display" || kind == "mannequin")) {
							if (host.HomeSent() != cell) {
								problem(std::format("the page has the containers of {:08X}, not of {:08X}", host.HomeSent(), cell));
							}
							if (host.DisplaysSent() != cell) {
								problem(std::format("the page has the displays of {:08X}, not of {:08X}", host.DisplaysSent(), cell));
							}
						}
					}
					if (host.IsOpen() != wantOpen) {
						problem(wantOpen ? "the page is closed" : "the page is open");
					}
					r.ok = problems.empty();
					auto shown = ctx.is_object() ? ctx.dump(-1, ' ', false, Json::error_handler_t::replace) : "nothing"s;
					if (shown.size() > 400) {
						shown = shown.substr(0, 400) + "...";
					}
					r.detail = r.ok ? shown : std::format("{} (opened: {})", problems, shown);
					return r;
				});
			}
			if (a_kind == "prismaQuestion") {
				// The question the Prisma UI page was last asked (Host::Ask: sell, buy back, suggestions, Replace ...?):
				// "contains" (its text contains it), "buttons" (exactly these buttons), "pending" (true by default: not
				// answered yet; false: answered or dismissed).
				return Check(s, c, [s]() {
					const auto  q = ui::prisma::Host::Get().LastQuestion();
					CheckRecord r{ false, std::format("Prisma question{}", s.contains("contains") ? " \"" + s["contains"].get<std::string>() + "\"" : ""s), {} };
					std::string problems;
					auto        problem = [&problems](std::string a_text) { problems += std::format("{}{}", problems.empty() ? "" : "; ", a_text); };
					if (q.id == 0) {
						problem("no question asked yet");
					}
					if (s.contains("contains") && q.text.find(s["contains"].get<std::string>()) == std::string::npos) {
						problem("text differs");
					}
					if (s.contains("buttons") && s["buttons"].get<std::vector<std::string>>() != q.buttons) {
						problem(std::format("buttons are not {}", s["buttons"].dump()));
					}
					if (q.pending != s.value("pending", true)) {
						problem(q.pending ? "still pending" : "already answered");
					}
					r.ok = problems.empty();
					r.detail = std::format("{}{}\"{}\" {}", problems, problems.empty() ? "" : ": ", q.text, Json(q.buttons).dump());
					return r;
				});
			}
			if (a_kind == "panel") {
				// What the Prisma UI page shows for this home (PanelModel's snapshot, built now on the main thread): a template's
				// row ("template": source, with "hidden" / "applied" / "best" true or false), an item in the keep
				// rules' Add item picker ("inventoryHas": form ref), the container marked aimed ("aimed": form ref, or
				// null for none), whether Use template asks first ("ownChanges": bool), a row of All templates
				// ("catalogue": {"source", "installed"}: Only installed homes shows it), the name a keep rule's item shows
				// ("keepEntry": form ref, "name": text; "" = not loaded) and the display marked aimed on the Displays tab
				// ("displayAimed": form ref, or null; the page's snapshot is rebuilt in a task: use "within").
				return Check(s, c, [s]() {
					auto& model = ui::panel::PanelModel::Get();
					model.Rebuild(ui::panel::Refresh::Light);
					const auto  snap = model.Home();
					CheckRecord r{ false, "panel", {} };
					if (!snap) {
						r.detail = "no snapshot";
						return r;
					}
					if (s.contains("buyBackItems")) {
						// The Home card must receive the offer even after the last sell chest is unmarked.
						const auto doc = ui::prisma::HomeJson(*snap);
						const auto items = doc.value(Json::json_pointer("/sell/buyBack/items"), 0);
						r.what = std::format("panel buy back {} items", s.at("buyBackItems").dump());
						r.ok = items == s.at("buyBackItems");
						r.detail = std::format("{} items offered", items);
						return r;
					}
					if (s.contains("container")) {
						// Assert the payload the manager actually receives, including omitted false flags.
						const auto ref = Ref(s["container"]);
						const auto doc = ui::prisma::HomeJson(*snap);
						r.what = std::format("panel container {}", ref ? ref->ToString() : "?");
						for (const auto& row : doc.at("containers")) {
							if (!ref || Ref(row.at("ref")) != ref) {
								continue;
							}
							r.ok = row.at("available") == s.at("available") &&
							       row.value("wasAvailable", false) == s.value("wasAvailable", false) &&
							       (!s.contains("recoverable") || row.value("recoverable", 0) == s.at("recoverable")) &&
							       (!s.contains("reason") || row.value("reason", ""s) == s["reason"].get<std::string>());
							r.detail = row.dump();
							return r;
						}
						r.detail = "container missing from manager";
						return r;
					}
					if (s.contains("template")) {
						const auto source = s["template"].get<std::string>();
						r.what = std::format("panel template {}", source);
						const auto it = std::ranges::find(snap->templates, source, &ui::panel::TemplateOption::source);
						if (it == snap->templates.end()) {
							r.detail = "not listed for this home";
							return r;
						}
						r.ok = true;
						for (const auto& [key, value] : std::initializer_list<std::pair<const char*, bool>>{ { "hidden", it->hidden }, { "applied", it->applied }, { "best", it->best } }) {
							if (s.contains(key)) {
								r.what += std::format(" {} {}", key, s[key].get<bool>());
								if (s[key].get<bool>() != value) {
									r.ok = false;
									r.detail += std::format("{}{} is {}", r.detail.empty() ? "" : "; ", key, value);
								}
							}
						}
						return r;
					}
					if (s.contains("inventoryHas")) {
						const auto ref = Ref(s["inventoryHas"]);
						r.what = std::format("panel keep picker lists {}", ref ? ref->ToString() : "?");
						r.ok = ref && std::ranges::any_of(snap->inventory, [&](const ui::panel::InventoryEntry& e) { return e.refText == ref->ToString(); });
						r.detail = std::format("{} items listed", snap->inventory.size());
						return r;
					}
					if (s.contains("aimed")) {
						const auto want = s["aimed"].is_null() ? std::optional<core::FormRef>{} : Ref(s["aimed"]);
						const auto* row = snap->aimedRow && *snap->aimedRow < snap->containers.size() ? &snap->containers[*snap->aimedRow] : nullptr;
						r.what = std::format("panel aimed {}", want ? want->ToString() : "none"s);
						r.ok = want ? row && row->ref == *want : row == nullptr;
						r.detail = row ? std::format("aimed is {} ({})", row->refText, row->managed ? "managed" : "not managed") : "nothing aimed";
						if (s.contains("managed") && row) {
							// An unmanaged container the player looks at gets a row of its own.
							r.what += std::format(" managed {}", s["managed"].get<bool>());
							r.ok = r.ok && row->managed == s["managed"].get<bool>();
						}
						return r;
					}
					if (s.contains("keepEntry")) {
						const auto ref = Ref(s["keepEntry"]);
						const auto want = s.value("name", ""s);
						const auto it = ref ? snap->keepNames.find(ref->ToString()) : snap->keepNames.end();
						r.what = std::format("panel keep rule {} shows \"{}\"", ref ? ref->ToString() : "?"s, want);
						r.ok = it != snap->keepNames.end() && it->second == want;
						r.detail = it == snap->keepNames.end() ? std::format("not in the keep rules ({} named)", snap->keepNames.size()) : std::format("shows \"{}\"", it->second);
						return r;
					}
					if (s.contains("displayAimed")) {
						const auto want = s["displayAimed"].is_null() ? std::optional<core::FormRef>{} : Ref(s["displayAimed"]);
						auto&      displays = ui::panel::DisplaysModel::Get();
						displays.RequestRefresh(true);
						const auto dsnap = displays.Snapshot();
						const auto* row = dsnap && dsnap->aimedRow && *dsnap->aimedRow < dsnap->rows.size() ? &dsnap->rows[*dsnap->aimedRow] : nullptr;
						r.what = std::format("panel displays aimed {}", want ? want->ToString() : "none"s);
						r.ok = want ? row && row->ref == *want : dsnap && row == nullptr;
						r.detail = row ? std::format("aimed is {}", row->refText) : dsnap ? "nothing aimed"s : "no snapshot"s;
						return r;
					}
					if (s.contains("ownChanges")) {
						const bool want = s["ownChanges"].get<bool>();
						r.what = std::format("panel ownChanges {}", want);
						r.ok = snap->ownChanges == want;
						r.detail = std::format("is {}", snap->ownChanges);
						return r;
					}
					if (s.contains("catalogue")) {
						const auto& cat = s["catalogue"];
						const auto  source = cat.value("source", ""s);
						model.BuildGlobal();
						const auto global = model.Global();
						r.what = std::format("panel All templates lists {}", source);
						const ui::panel::TemplateInfo* info = nullptr;
						if (global) {
							for (const auto& t : global->templates) {
								if (core::IEquals(t.source, source)) {
									info = &t;
									break;
								}
							}
						}
						if (!info) {
							r.detail = "not listed";
							return r;
						}
						r.ok = true;
						if (cat.contains("installed")) {
							r.what += std::format(" installed {}", cat["installed"].get<bool>());
							r.ok = info->Installed() == cat["installed"].get<bool>();
							r.detail = std::format("installed is {} (home loaded {}, {} missing)", info->Installed(), info->homeLoaded, info->missing.size());
						}
						return r;
					}
					r.detail = "nothing to check (template, inventoryHas, aimed, keepEntry, displayAimed, ownChanges or catalogue)";
					return r;
				});
			}
			if (a_kind == "displayHolds") {
				// What a display holds now: "ref" (the display: rack activator, mannequin, case or bookshelf container) and
				// "item" (a base form; "holds": false for "does not hold it"). A mannequin, case or bookshelf: its inventory
				// (game::DisplayHolds); an item plaque: its script's placed flag (the item itself is gone into the script); a rack: a loose reference of the item inside its trigger's bounds. "refs" (an array in
				// place of "ref"): one of those displays holds it (none of them, with "holds": false), for a home with many
				// racks or shelves where the filler picks which one.
				return Check(s, c, [s]() {
					const Json refs = s.contains("refs") ? s["refs"] : Json::array({ s.value("ref", Json()) });
					auto*      item = Item(s);
					const bool want = s.value("holds", true);
					CheckRecord r{ false, std::format("display {} {} {}", s.contains("refs") ? "one of " + refs.dump() : Text(s.value("ref", Json())),
											 want ? "holds" : "does not hold", Name(item)), {} };
					if (!item) {
						r.detail = "item not found";
						return r;
					}
					bool        holds = false;
					bool        judged = false;  // at least one of them could be looked at
					std::string details;
					for (const auto& one : refs) {
						const auto ref = Ref(one);
						auto*      object = ref ? game::LookupRef(*ref) : nullptr;
						const auto found = object ? game::InspectDisplay(object) : std::nullopt;
						std::string detail;
						if (!found) {
							detail = !object ? "display not found" : "not a display Dova Stash knows";
						} else if (found->kind == core::DisplayKind::Rack) {
							bool       known = false;
							const bool here = FindRackItem(*found, object->GetParentCell(), item, known) != nullptr;
							if (!known) {
								detail = "the rack's trigger has no 3D";
							} else {
								holds = holds || here;
								judged = true;
								detail = std::format("rack {}", here ? "holds it" : "does not hold it");
							}
						} else if (found->kind == core::DisplayKind::Item) {
							// An item plaque's script keeps no inventory: it shows a model once given the item (its placed flag).
							const bool here = found->placed.value_or(false) && std::ranges::find(found->items, item) != found->items.end();
							holds = holds || here;
							judged = found->placed.has_value();
							detail = !found->placed ? "the plaque's script has no placed flag" : here ? "item plaque shows it" : "item plaque does not show it";
						} else {
							const auto held = game::DisplayHolds(*found);
							const bool here = std::ranges::find(held, item) != held.end();
							holds = holds || here;
							judged = true;
							detail = std::format("{} {}", core::DisplayKindName(found->kind), here ? "holds it" : "does not hold it");
						}
						details += (details.empty() ? "" : "; ") + (refs.size() > 1 ? Text(one) + ": " : ""s) + detail;
					}
					r.ok = judged && holds == want;
					r.detail = std::move(details);
					return r;
				});
			}
			if (a_kind == "conserved") {
				return Check(s, c, [s, &c]() {
					const auto  name = s.value("snapshot", ""s);
					CheckRecord r{ false, std::format("no item lost or gained since snapshot {}", name), {} };
					const auto  it = c.snapshots.find(name);
					if (it == c.snapshots.end()) {
						r.detail = "no such snapshot";
						return r;
					}
					std::set<std::string, Snapshot::Less> ignore;
					for (const auto& e : s.value("ignore", Json::array())) {
						if (const auto ref = Ref(e)) {
							ignore.insert(ref->ToString());
						}
					}
					const auto before = Totals(it->second);
					const auto now = TakeSnapshot();
					const auto after = Totals(now);
					std::set<std::string, Snapshot::Less> items;
					for (const auto& [k, v] : before) {
						items.insert(k);
					}
					for (const auto& [k, v] : after) {
						items.insert(k);
					}
					std::string diffs;
					std::string offShelf;
					const auto  loose = [](const Snapshot& a_snap, const std::string& a_item) {
						const auto found = a_snap.looseBooks.find(a_item);
						return found == a_snap.looseBooks.end() ? 0 : found->second;
					};
					for (const auto& item : items) {
						if (ignore.contains(item)) {
							continue;
						}
						const auto b = before.contains(item) ? before.at(item) : 0;
						const auto a = after.contains(item) ? after.at(item) : 0;
						if (a != b) {
							auto*      form = core::FormRef::Parse(item) ? game::LookupForm(*core::FormRef::Parse(item)) : nullptr;
							const auto freed = loose(now, item) - loose(it->second, item);
							auto&      list = b > a && freed == b - a ? offShelf : diffs;  // every missing one lies loose in the cell
							list += std::format("{}{} {} -> {}", list.empty() ? "" : "; ", form ? Name(form) : item, b, a);
							if (freed != 0) {
								list += std::format(" ({:+} loose in the cell)", freed);
							}
						}
					}
					r.ok = diffs.empty();
					r.detail = offShelf.empty() ? diffs : std::format("{}{}off their bookshelf, not lost: {}", diffs, diffs.empty() ? "" : "; ", offShelf);
					return r;
				});
			}
			if (a_kind == "crafting") {
				return Check(s, c, [s]() {
					namespace storage = sort::crafting::storage;
					CheckRecord r{ true, "crafting from storage", {} };
					if (s.contains("active")) {
						const bool want = s["active"].get<bool>();
						r.what += want ? " session active" : " session not active";
						r.ok = storage::Active() == want;
						r.detail = std::format("active: {}", storage::Active());
					}
					if (r.ok && s.contains("item")) {
						auto*      item = Item(s);
						const auto n = storage::Stored(item);
						r.what += std::format(", {} stored{}", Name(item), Expectation(s));
						const auto failure = Compare(n, s);
						r.ok = !failure;
						r.detail = failure.value_or(std::format("{}", n));
					}
					return r;
				});
			}
			if (a_kind == "hooks") {
				return Check(s, c, [s]() {
					const bool want = s.value("installed", true);
					return CheckRecord{ hooks::crafting::Installed() == want, std::format("crafting hooks {}", want ? "installed" : "not installed"),
						std::format("installed: {}", hooks::crafting::Installed()) };
				});
			}
			if (a_kind == "hookedCount") {
				// The count a crafting menu gets (the hooked count of one object, SE 15869 / AE 16109): with a session
				// active, the player's own copies plus what the hook adds for storage. Asked on the UI thread, as the
				// menu does. (CommonLib's InventoryChanges::GetItemCount is another function, which the menus do not
				// use for materials and the hook does not change.)
				auto* item = Item(s);
				auto  value = std::make_shared<std::atomic<std::int64_t>>(std::numeric_limits<std::int64_t>::min());
				SKSE::GetTaskInterface()->AddUITask([item, value]() {
					auto*      player = game::Player();
					const auto n = player && item ? static_cast<std::int64_t>(CountIn(player, item) + hooks::crafting::Added(item)) : -1;
					logger::info("AutoTest: count of {} asked on the UI thread ({}): {}", Name(item), ThreadId(), n);
					*value = n;
				});
				Wait wait;
				wait.what = "count on the UI thread";
				wait.deadline = Clock::now() + 10s;
				wait.done = [value]() { return value->load() != std::numeric_limits<std::int64_t>::min(); };
				wait.finish = [s, item, value, &c](bool a_timedOut) {
					const auto  n = value->load();
					const auto  failure = a_timedOut ? std::optional<std::string>("the UI task did not run") : Compare(n, s);
					c.Record(!failure, std::format("player count of {} seen by the crafting menu (UI thread){}", Name(item), Expectation(s)),
						failure.value_or(std::format("{}", n)) + std::format(" (carried {})", CountIn(game::Player(), item)));
				};
				return wait;
			}
			if (a_kind == "hookedCountTask") {
				return Check(s, c, [s]() {
					auto*       item = Item(s);
					auto*       player = game::Player();
					CheckRecord r{ false, std::format("player count of {} seen by the crafting menu (task thread){}", Name(item), Expectation(s)), {} };
					if (!item || !player) {
						r.detail = "no item or player";
						return r;
					}
					const auto n = static_cast<std::int64_t>(CountIn(player, item) + hooks::crafting::Added(item));
					const auto failure = Compare(n, s);
					r.ok = !failure;
					r.detail = failure.value_or(std::format("{}", n)) + std::format(" (carried {})", CountIn(player, item));
					return r;
				});
			}
			if (a_kind == "menu") {
				return Check(s, c, [s]() {
					const auto name = s.value("name", ""s);
					const bool want = s.value("open", true);
					auto*      ui = RE::UI::GetSingleton();
					const bool open = ui && ui->IsMenuOpen(name);
					return CheckRecord{ open == want, std::format("{} {}", name, want ? "open" : "closed"), std::format("open: {}", open) };
				});
			}
			if (a_kind == "clock") {
				// The game clock (GameDaysPassed) over "seconds" (2 by default): "runs" true (the default) passes once it
				// moved; false waits the whole time and passes when it stayed put (a menu that pauses the game, bPauseGame).
				const bool   want = s.value("runs", true);
				const double seconds = s.value("seconds", 2.0);
				const auto   gameTime = []() {
					const auto* calendar = RE::Calendar::GetSingleton();
					return calendar ? calendar->GetCurrentGameTime() : 0.0f;
				};
				const float start = gameTime();
				Wait        wait;
				wait.what = std::format("game clock {} for {:.0f} s", want ? "runs" : "stays put", seconds);
				wait.deadline = Clock::now() + std::chrono::milliseconds(static_cast<std::int64_t>(seconds * 1000.0));
				wait.done = [want, start, gameTime]() { return want && gameTime() != start; };
				wait.finish = [&c, want, start, gameTime, what = wait.what](bool) {
					const float now = gameTime();
					c.Record((now != start) == want, what, std::format("game days passed {:.5f} -> {:.5f}", start, now));
				};
				return wait;
			}
			if (a_kind == "quote") {
				return Check(s, c, [s, &c]() {
					CheckRecord r{ false, "sale quote" + Expectation(s), {} };
					if (!c.quote) {
						r.detail = "no quote yet";
						return r;
					}
					const auto& q = *c.quote;
					auto        failure = Compare(q.items, s);
					if (!failure && s.contains("minGold") && q.gold < s["minGold"].get<std::int64_t>()) {
						failure = std::format("gold {} < {}", q.gold, s["minGold"].get<std::int64_t>());
					}
					if (!failure && s.contains("gold") && q.gold != s["gold"].get<std::int64_t>()) {
						failure = std::format("gold {} != {}", q.gold, s["gold"].get<std::int64_t>());
					}
					if (!failure && s.contains("stays") && q.stays.find(s["stays"].get<std::string>()) == std::string::npos) {
						failure = std::format("stays \"{}\" lacks \"{}\"", q.stays, s["stays"].get<std::string>());
					}
					r.ok = !failure;
					r.detail = failure.value_or(std::format("{} items for {} gold: {} / {}", q.items, q.gold, q.what, q.stays));
					return r;
				});
			}
			if (a_kind == "bestTemplate") {
				return Check(s, c, [s]() {
					auto*       home = CurrentHome();
					const auto* best = home ? home->BestTemplate() : nullptr;
					// "source": null = no template is offered for this cell.
					if (s.contains("source") && s["source"].is_null()) {
						return CheckRecord{ best == nullptr, "no template offered", best ? best->source : "none" };
					}
					const auto want = s.value("source", ""s);
					return CheckRecord{ best && core::IEquals(best->source, want), std::format("best template is {}", want), best ? best->source : "none" };
				});
			}
			if (a_kind == "home") {
				return Check(s, c, [s]() {
					std::string reason;
					auto*       home = home::HomeRegistry::Get().Current(&reason);
					const bool  want = s.value("is", true);
					CheckRecord r{ (home != nullptr) == want, std::format("the player's cell is {}a home", want ? "" : "not "), home ? home->name : reason };
					if (r.ok && home && s.contains("name")) {
						r.ok = home->name == s["name"].get<std::string>();
					}
					if (r.ok && home && s.contains("layout")) {
						r.ok = home->layout.has_value() == s["layout"].get<bool>();
						r.detail += std::format(", layout: {}", home->layout.has_value());
					}
					return r;
				});
			}
			c.Record(false, std::format("unknown check \"{}\"", a_kind));
			return std::nullopt;
		}

		// --- actions ---------------------------------------------------------------------------------------

		void AbortTest(Context& a_ctx, std::string a_what, std::string a_detail)
		{
			a_ctx.Record(false, std::move(a_what), std::move(a_detail));
			a_ctx.abortTest = true;
		}

		// A sync client can hold a freshly saved setup longer than the normal layout save retries.
		// A fixture must land before the next step runs. Retry across ticks without blocking the game
		// or changing the player's save policy. Only already validated AutoTest paths reach this helper.
		std::optional<Wait> WriteFixture(Context& a_ctx, const std::string& a_kind, const std::filesystem::path& a_path, std::string a_text)
		{
			auto error = std::make_shared<std::string>();
			const auto pathText = home::Store::PathText(a_path);
			Wait wait;
			wait.what = a_kind + " " + pathText;
			wait.deadline = Clock::now() + 5s;
			wait.done = [a_path, text = std::move(a_text), error, next = Clock::now()]() mutable {
				if (Clock::now() < next) {
					return false;
				}
				const auto result = core::TryWriteTextFileAtomic(a_path, text, error.get());
				next = Clock::now() + 200ms;
				return result != core::AtomicWriteResult::Busy;
			};
			wait.finish = [&a_ctx, a_kind, pathText, error](bool a_timedOut) {
				if (a_timedOut || !error->empty()) {
					AbortTest(a_ctx, a_kind, std::format("could not write {}: {}", pathText, *error));
				} else {
					logger::info("AutoTest: {} {}", a_kind, pathText);
				}
			};
			if (wait.done()) {
				wait.finish(false);
				return std::nullopt;
			}
			logger::debug("AutoTest: retrying {} for up to 5 s: {}", wait.what, *error);
			return wait;
		}

		Wait WaitFor(std::string a_what, double a_seconds, std::function<bool()> a_done, Context& a_ctx, bool a_abortOnTimeout = true,
			std::function<void()> a_then = {})
		{
			// Bisecting a hang (a cell change): every wait logs its start and its end (debug); a start with no end
			// is the wait the game stopped in.
			Wait wait;
			wait.what = a_what;
			const auto started = Clock::now();
			wait.deadline = started + std::chrono::milliseconds(static_cast<std::int64_t>(a_seconds * 1000.0));
			wait.done = std::move(a_done);
			logger::debug("AutoTest: wait: {} (up to {} s)", a_what, a_seconds);
			wait.finish = [&a_ctx, a_what, a_seconds, a_abortOnTimeout, started, then = std::move(a_then)](bool a_timedOut) {
				logger::debug("AutoTest: wait: {} {} after {} ms", a_what, a_timedOut ? "timed out" : "done",
					std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - started).count());
				if (a_timedOut) {
					a_ctx.Record(false, a_what, std::format("timed out after {} s", a_seconds));
					if (a_abortOnTimeout) {
						a_ctx.abortTest = true;
					}
					return;
				}
				if (then) {
					then();
				}
			};
			return wait;
		}

		void ApplySetting(Settings::Values& a_v, const std::string& a_key, const Json& a_value)
		{
			const auto i = [&]() { return a_value.is_boolean() ? (a_value.get<bool>() ? 1 : 0) : a_value.get<std::int32_t>(); };
			const auto b = [&]() { return a_value.is_boolean() ? a_value.get<bool>() : a_value.get<std::int32_t>() != 0; };
			if (a_key == "iLogLevel") {
				a_v.general.logLevel = i();
			} else if (a_key == "bAutoEnableTemplates") {
				a_v.templates.autoEnable = b();
			} else if (a_key == "bDistributeOnMasterClose") {
				a_v.sorting.distributeOnMasterClose = b();
			} else if (a_key == "bSortOnArrival") {
				a_v.sorting.sortOnArrival = b();
			} else if (a_key == "bLearn") {
				a_v.sorting.learn = b();
			} else if (a_key == "iSuggestCategoryAfter") {
				a_v.sorting.suggestCategoryAfter = i();
			} else if (a_key == "iLearnUndoSeconds") {
				a_v.sorting.learnUndoSeconds = i();
			} else if (a_key == "iAutoFillDisplays") {
				a_v.sorting.fillDisplays = i();
			} else if (a_key == "iManualFillDisplays") {
				a_v.sorting.manualFill = i();
			} else if (a_key == "iFillDisplayKinds") {  // older plans: kind bits, 32 = uniques only (migrated as the INI is)
				a_v.sorting.fillDisplays = static_cast<std::int32_t>(core::DisplayFillFromKinds(i()));
			} else if (a_key == "iFillDisplays") {  // older plans: 0 off, 1 uniques only, 2 all
				a_v.sorting.fillDisplays = static_cast<std::int32_t>(core::DisplayFillFromLegacy(i()));
			} else if (a_key == "bFillDisplays") {  // older plans: true = all, false = off
				a_v.sorting.fillDisplays = static_cast<std::int32_t>(b() ? core::DisplayFill::All : core::DisplayFill::Off);
			} else if (a_key == "bRestockAfterDeposit") {
				a_v.sorting.restockAfterDeposit = b();
			} else if (a_key == "bRestockOnLeave") {
				a_v.sorting.restockOnLeave = b();
			} else if (a_key == "iCraftingSupply") {
				a_v.sorting.craftingSupply = i();
			} else if (a_key == "bCraftingSupplyGear") {
				a_v.sorting.craftingSupplyGear = b();
			} else if (a_key == "iSellPricePercent") {
				a_v.selling.pricePercent = i();
			} else if (a_key == "iAutoSellHours") {
				a_v.selling.autoSellHours = i();
			} else if (a_key == "bConfirmSell") {
				a_v.selling.confirm = b();
			} else if (a_key == "bPauseGame") {
				a_v.ui.pauseGame = b();
			} else if (a_key == "iQuickModifier") {
				a_v.input.quickModifier = i();
			} else if (a_key == "iQuickDeposit") {
				a_v.input.quickDeposit = i();
			} else if (a_key == "iQuickSortAll") {
				a_v.input.quickSortAll = i();
			} else if (a_key == "iQuickOpenMaster") {
				a_v.input.quickOpenMaster = i();
			} else if (a_key == "iQuickSell") {
				a_v.input.quickSell = i();
			} else if (a_key == "iQuickRestock") {
				a_v.input.quickRestock = i();
			} else if (a_key == "iQuickSearch") {
				a_v.input.quickSearch = i();
			} else {
				logger::warn("AutoTest: unknown setting {}", a_key);
			}
		}

		class CraftingCallbacks final : public RE::FxDelegateHandler::CallbackProcessor
		{
		public:
			void Process(const RE::GString& a_name, RE::FxDelegateHandler::CallbackFn* a_fn) override { fns.emplace(a_name.c_str(), a_fn); }
			std::map<std::string, RE::FxDelegateHandler::CallbackFn*> fns;
		};

		// kHide removes the menu without asking the player to leave the furniture. That can leave a
		// cooking pot occupied until the next cell change reopens it. Use the same exit as the UI.
		void LeaveStation()
		{
			SKSE::GetTaskInterface()->AddUITask([]() {
				auto* ui = RE::UI::GetSingleton();
				if (!ui || !ui->IsMenuOpen(RE::CraftingMenu::MENU_NAME) || ui->IsMenuOpen(RE::MessageBoxMenu::MENU_NAME)) {
					return;
				}
				const auto menu = ui->GetMenu<RE::CraftingMenu>();
				auto* sub = menu ? menu->GetCraftingSubMenu() : nullptr;
				if (!sub) {
					return;
				}
				CraftingCallbacks callbacks;
				sub->Accept(&callbacks);
				if (const auto close = callbacks.fns.find("CloseMenu"); close != callbacks.fns.end() && close->second) {
					logger::info("AutoTest: leaving station through CloseMenu");
					const RE::FxDelegateArgs args(RE::GFxValue{}, sub, sub->view.get(), nullptr, 0);
					close->second(args);
				} else {
					logger::info("AutoTest: leaving station through QuitMenu");
					RE::CraftingMenu::QuitMenu();
				}
			});
		}

		// A furniture reference of the player's cell: `ref`, or the first with keyword `keyword`.
		RE::TESObjectREFR* FindFurniture(const Json& a_step)
		{
			if (const auto ref = Ref(a_step.value("ref", Json())); ref) {
				return game::LookupRef(*ref);
			}
			const auto         keyword = a_step.value("keyword", ""s);
			RE::TESObjectREFR* found = nullptr;
			if (auto* cell = PlayerCell()) {
				cell->ForEachReference([&](RE::TESObjectREFR* a_ref) {
					auto* base = a_ref ? a_ref->GetBaseObject() : nullptr;
					auto* furniture = base ? base->As<RE::TESFurniture>() : nullptr;
					if (furniture && !a_ref->IsDisabled() && furniture->HasKeywordString(keyword)) {
						found = a_ref;
						return RE::BSContainer::ForEachResult::kStop;
					}
					return RE::BSContainer::ForEachResult::kContinue;
				});
			}
			return found;
		}

		// A load door of the player's cell that leads to another cell (`ref`, or the first one).
		RE::TESObjectREFR* FindExitDoor(const Json& a_step)
		{
			if (const auto ref = Ref(a_step.value("ref", Json())); ref) {
				return game::LookupRef(*ref);
			}
			RE::TESObjectREFR* found = nullptr;
			if (auto* cell = PlayerCell()) {
				cell->ForEachReference([&](RE::TESObjectREFR* a_ref) {
					const auto* teleport = a_ref ? a_ref->extraList.GetByType<RE::ExtraTeleport>() : nullptr;
					if (teleport && teleport->teleportData && !a_ref->IsDisabled()) {
						const auto target = teleport->teleportData->linkedDoor.get();
						if (target && target->GetParentCell() != cell) {
							found = a_ref;
							return RE::BSContainer::ForEachResult::kStop;
						}
					}
					return RE::BSContainer::ForEachResult::kContinue;
				});
			}
			return found;
		}

		RE::TESObjectREFR* FindRespawningContainer()
		{
			RE::TESObjectREFR* found = nullptr;
			if (auto* cell = PlayerCell()) {
				cell->ForEachReference([&](RE::TESObjectREFR* a_ref) {
					auto* base = a_ref ? a_ref->GetBaseObject() : nullptr;
					auto* cont = base ? base->As<RE::TESObjectCONT>() : nullptr;
					if (cont && !a_ref->IsDisabled() && cont->data.flags.any(RE::CONT_DATA::Flag::kRespawn)) {
						found = a_ref;
						return RE::BSContainer::ForEachResult::kStop;
					}
					return RE::BSContainer::ForEachResult::kContinue;
				});
			}
			return found;
		}

		std::optional<Wait> RunAction(const std::string& a_kind, const Json& s, Context& c)
		{
			auto* player = game::Player();
			// Controller actions take the cell the menu was opened in: the player's cell, which must be a home.
			auto cellId = [&]() -> std::optional<RE::FormID> {
				auto* home = CurrentHome();
				if (!home) {
					AbortTest(c, a_kind, "the player is not in a home");
					return std::nullopt;
				}
				// Only the plan's home (or a cell its own `enter` steps went to): a step before `enter` would otherwise
				// act on the home the previous plan left the player in.
				const bool planHome = !c.home.IsValid() || home->cell == c.home || c.planCells.contains(home->cellId) ||
				                      std::ranges::any_of(home->areas, [&](const home::Area& a_area) { return a_area.cell == c.home; });
				if (!planHome) {
					AbortTest(c, a_kind, std::format("the player is in {}, not the plan's home (enter it first)", home->name));
					return std::nullopt;
				}
				return home->cellId;
			};
			auto refArg = [&](std::string_view a_key = "ref") -> std::optional<core::FormRef> {
				const auto ref = Ref(s.value(std::string(a_key), Json()));
				if (!ref) {
					AbortTest(c, a_kind, std::format("\"{}\" is not a form ref", a_key));
				}
				return ref;
			};

			if (a_kind == "enter" && s.value("any", false)) {
				// An exterior (coc to a marker): any other cell will do.
				const auto target = s.value("coc", ""s);
				auto*      from = PlayerCell();
				const auto fromId = from ? from->GetFormID() : 0;
				Console("coc " + target);
				auto settled = std::make_shared<std::optional<Clock::time_point>>();
				return WaitFor(std::format("enter {}", target), s.value("timeout", 90.0), [fromId, settled]() {
					auto* cell = PlayerCell();
					if (!cell || cell->GetFormID() == fromId || !InCell(std::nullopt)) {
						return false;
					}
					if (!*settled) {
						*settled = Clock::now();
					}
					return Clock::now() - **settled > 3s;
				},
					c, true, [&c]() {
						if (auto* cell = PlayerCell()) {
							c.planCells.insert(cell->GetFormID());
						}
					});
			}
			if (a_kind == "require") {
				// The home as this game has it: furniture a player buys or builds first (Breezehome's racks, Hearthfire)
				// may be off. Then the test is skipped, not failed. "plugin": a plugin the test needs (a home's mod
				// in a plan that can run without it), skipped the same way when it is not loaded.
				if (s.contains("plugin")) {
					const auto  name = s["plugin"].get<std::string>();
					auto*       data = RE::TESDataHandler::GetSingleton();
					const bool  loaded = data && (data->LookupLoadedModByName(name) || data->LookupLoadedLightModByName(name));
					if (!loaded) {
						c.skipReason = std::format("{} is not loaded ({})", name, s.value("why", "the test needs it"s));
						c.abortTest = true;
					}
					return std::nullopt;
				}
				const auto ref = Ref(s.value("enabled", Json()));
				auto*      object = ref ? game::LookupRef(*ref) : nullptr;
				if (!object || object->IsDisabled()) {
					c.skipReason = std::format("{} is {} in this game ({})", Text(s.value("enabled", Json())), object ? "disabled" : "not loaded",
						s.value("why", "not built or bought yet"s));
					c.abortTest = true;
				}
				return std::nullopt;
			}
			if (a_kind == "buyHome") {
				// What buying every decoration of a vanilla home does: each disabled container and furniture of the
				// cell whose enable parent is a (disabled) decoration marker is enabled through that marker. References
				// that are enabled as the opposite of their parent (the clutter a decoration replaces) are left alone.
				std::set<RE::TESObjectREFR*> markers;
				if (auto* cell = PlayerCell()) {
					cell->ForEachReference([&](RE::TESObjectREFR* a_ref) {
						auto* base = a_ref ? a_ref->GetBaseObject() : nullptr;
						if (!base || !a_ref->IsDisabled() || !(base->Is(RE::FormType::Container) || base->Is(RE::FormType::Furniture) || base->Is(RE::FormType::Activator))) {
							return RE::BSContainer::ForEachResult::kContinue;
						}
						RE::TESObjectREFR* current = a_ref;
						for (int depth = 0; depth < 8; ++depth) {
							const auto* parent = current->extraList.GetByType<RE::ExtraEnableStateParent>();
							if (!parent || (parent->flags & 1) != 0) {
								break;
							}
							auto next = parent->parent.get();
							if (!next || !next->IsDisabled()) {
								break;
							}
							current = next.get();
						}
						if (current != a_ref) {
							markers.insert(current);
						}
						return RE::BSContainer::ForEachResult::kContinue;
					});
				}
				for (auto* marker : markers) {
					marker->Enable(false);
				}
				logger::info("AutoTest: {} decoration marker(s) enabled", markers.size());
				const auto until = Clock::now() + 2s;
				return WaitFor("decorations enabled", 10.0, [until]() { return Clock::now() >= until; }, c, false);
			}
			if (a_kind == "clearContainer") {
				// A container of the test home emptied (its own clutter, so counts start from nothing). Test game only.
				const auto ref = refArg();
				auto*      object = ref ? game::LookupRef(*ref) : nullptr;
				if (!object) {
					if (ref) {
						AbortTest(c, "clearContainer", ref->ToString() + " not found");
					}
					return std::nullopt;
				}
				Console("removeallitems", object);
				const auto until = Clock::now() + 1s;
				return WaitFor("container cleared", 10.0, [until]() { return Clock::now() >= until; }, c, false);
			}
			if (a_kind == "clearInventory") {
				// The character a coc game starts with carries a few things (armor, potions, a sword): gone, so the counts
				// of a test start from nothing. Nothing is saved.
				Console("player.removeallitems");
				const auto until = Clock::now() + 1s;
				return WaitFor("inventory cleared", 10.0, [until]() { return Clock::now() >= until; }, c, false);
			}
			if (a_kind == "enable") {
				// What buying a decoration does: its enable parent (or the reference itself) is enabled.
				const auto ref = refArg();
				auto*      object = ref ? game::LookupRef(*ref) : nullptr;
				if (!object) {
					if (ref) {
						AbortTest(c, "enable", ref->ToString() + " not found");
					}
					return std::nullopt;
				}
				// The whole enable-parent chain (a Hearthfire wing: built-wing marker -> furniture marker -> station), top
				// first: a disabled marker in the middle keeps the station unusable although it is enabled itself.
				std::vector<RE::TESObjectREFR*> chain{ object };
				for (int depth = 0; depth < 8; ++depth) {
					const auto* parent = chain.back()->extraList.GetByType<RE::ExtraEnableStateParent>();
					auto        next = parent ? parent->parent.get() : RE::NiPointer<RE::TESObjectREFR>{};
					if (!next) {
						break;
					}
					chain.push_back(next.get());
				}
				if (game::IsEffectivelyDisabled(object)) {
					c.planEnabled.insert(object->GetFormID());  // off in this save until now (sit's skipIfClosed)
				}
				for (auto it = chain.rbegin(); it != chain.rend(); ++it) {
					if ((*it)->IsDisabled()) {
						logger::info("AutoTest: enabling {}", Name(*it));
						Console("enable", *it);
					}
				}
				// Enabled through its parents and, for something in the player's cell, with its 3D attached to the cell: a
				// station enabled a moment ago has none yet, and sitting at it opens no menu (Heljarchen's and Lakeview's
				// anvils in earlier runs).
				const bool here = object->GetParentCell() == PlayerCell();
				return WaitFor(std::format("{} enabled", ref->ToString()), 10.0, [object, here]() {
					if (object->IsDisabled() || game::IsEffectivelyDisabled(object)) {
						return false;
					}
					auto* cell = object->GetParentCell();
					return !here || (object->Is3DLoaded() && object->Get3D() && cell && cell->IsAttached());
				},
					c, false);
			}
			if (a_kind == "enter") {
				std::string target = s.value("coc", ""s);
				const auto  cellRef = s.contains("cell") ? Ref(s["cell"]) : (target.empty() && c.homeCoc.empty() ? std::optional(c.home) : std::nullopt);
				if (target.empty()) {
					target = cellRef ? CocTarget(*cellRef) : c.homeCoc;
				}
				if (target.empty()) {
					AbortTest(c, "enter", "no coc target");
					c.abortPlan = true;
					return std::nullopt;
				}
				logger::info("AutoTest: coc {}", target);
				Console("coc " + target);
				auto settled = std::make_shared<std::optional<Clock::time_point>>();
				const double settle = s.value("settle", 3.0);
				auto wait = WaitFor(std::format("enter {}", target), s.value("timeout", 90.0),
					[target, settled, settle]() {
						auto* cell = PlayerCell();
						const char* edid = cell ? cell->GetFormEditorID() : nullptr;
						if (!InCell(std::nullopt) || !edid || !core::IEquals(edid, target)) {
							settled->reset();
							return false;
						}
						if (!*settled) {
							*settled = Clock::now();
						}
						return Clock::now() - **settled >= std::chrono::milliseconds(static_cast<std::int64_t>(settle * 1000.0));
					},
					c, true, [&c, target]() {
						events::RegisterPlayerSinks();  // as kNewGame / kPostLoadGame do; a game started by coc sends neither
						c.Record(true, std::format("entered {}", target));
						if (auto* cell = PlayerCell()) {
							c.planCells.insert(cell->GetFormID());
						}
					});
				auto finish = wait.finish;
				wait.finish = [finish, &c](bool a_timedOut) {
					finish(a_timedOut);
					if (a_timedOut) {
						c.abortPlan = true;
					}
				};
				return wait;
			}
			if (a_kind == "console") {
				RE::TESObjectREFR* target = nullptr;
				if (s.contains("ref")) {
					const auto ref = refArg();
					if (!ref) {
						return std::nullopt;
					}
					target = game::LookupRef(*ref);
					if (!target) {
						AbortTest(c, a_kind, ref->ToString() + " not found");
						return std::nullopt;
					}
				}
				Console(s.value("cmd", ""s), target);
				return std::nullopt;
			}
			const auto saveName = [&]() {
				const auto name = s.value("name", "DovaStashAutoTest"s);
				if (s.value("character", false)) {
					// The game's save picker gets its character ID from the filename. A plain console save
					// would load into character 0 even after the test gave the player an ID.
					if (auto* manager = RE::BGSSaveLoadManager::GetSingleton()) {
						return std::format("Save1_{:08X}_0_507269736F6E6572_{}_000001_20261213000000_1_1", manager->currentCharacterID, name);
					}
				}
				return name;
			};
			if (a_kind == "saveGame") {
				// A save of the test profile's own (SaveFile), for "loadGame": waits until the file is there and stops
				// growing. The last run's file of that name goes first.
				const auto label = s.value("name", "DovaStashAutoTest"s);
				if (!label.starts_with("DovaStashAutoTest") || label.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_") != std::string::npos) {
					AbortTest(c, a_kind, "expected a DovaStashAutoTest save name");
					return std::nullopt;
				}
				// A game started with coc skips character creation. Reuse one test ID so subsequent runs
				// overwrite the same named save in the test profile instead of accumulating a file per run.
				if (auto* manager = RE::BGSSaveLoadManager::GetSingleton(); manager && s.value("character", false)) {
					if (!manager->currentCharacterID || manager->currentCharacterID == 0xFFFFFFFF) {
						manager->currentCharacterID = 0xD07A0001;
					}
				}
				const auto name = saveName();
				const auto file = SaveFile(name);
				c.planSaves.erase(name);
				std::error_code ec;
				std::filesystem::remove(file, ec);
				if (ec) {
					AbortTest(c, a_kind, std::format("could not remove the previous test save {}: {}", name, ec.message()));
					return std::nullopt;
				}
				Console("save " + name);
				auto last = std::make_shared<std::pair<std::uintmax_t, std::optional<Clock::time_point>>>();
				return WaitFor(std::format("save {} written", name), s.value("timeout", 60.0), [file, last]() {
					std::error_code e;
					const auto      size = std::filesystem::exists(file, e) ? std::filesystem::file_size(file, e) : 0;
					if (e || size == 0 || size != last->first) {
						*last = { e ? 0 : size, std::nullopt };
						return false;
					}
					if (!last->second) {
						last->second = Clock::now();
					}
					return Clock::now() - *last->second > 2s;
				},
					c, true, [&c, name]() { c.planSaves.insert(name); });
			}
			if (a_kind == "loadGame") {
				// A quick load can run entirely between two harness ticks. Wait for the successful SKSE load
				// message, then for the player to stand in a loaded cell for 3 s with the loading screen closed.
				const auto name = saveName();
				std::error_code ec;
				if (!c.planSaves.contains(name) || !std::filesystem::is_regular_file(SaveFile(name), ec)) {
					AbortTest(c, a_kind, std::format("no completed save {} from this plan", name));
					return std::nullopt;
				}
				const auto since = logcap::Mark();
				Console("load " + name);
				auto settled = std::make_shared<std::optional<Clock::time_point>>();
				auto wait = WaitFor(std::format("load {}", name), s.value("timeout", 120.0), [since, settled, name, retryAt = Clock::now() + 15s, retried = false]() mutable {
					if (!InCell(std::nullopt)) {
						settled->reset();
						return false;
					}
					if (!*settled) {
						const auto events = logcap::Since(since);
						if (std::ranges::none_of(events, [](const auto& line) { return line.text == "kPostLoadGame (success: true)"; })) {
							// A console load can return without the game ever starting a load. Only retry an
							// idle, unanswered request for this plan's save. Never interrupt a slow load.
							if (!retried && Clock::now() >= retryAt && MessageBoxText().empty() &&
								std::ranges::none_of(events, [](const auto& line) { return line.text == "kPreLoadGame" || line.text.starts_with("kPostLoadGame"); })) {
								retried = true;
								std::error_code error;
								if (std::filesystem::is_regular_file(SaveFile(name), error)) {
									logger::info("AutoTest: no load started for {}, retrying once", name);
									Console("load " + name);
								}
							}
							return false;
						}
						*settled = Clock::now();
					}
					return Clock::now() - **settled > 3s;
				},
					c);
				wait.finish = [&c, finish = std::move(wait.finish)](bool timedOut) {
					finish(timedOut);
					// A stalled reload can leave later cells attached without their references.
					c.loadFailed = timedOut;
				};
				return wait;
			}
			if (a_kind == "additem") {
				auto*      item = Item(s);
				auto*      target = Holder(s.value("to", Json("player")));
				const auto count = s.value("count", 1);
				if (!item || !target) {
					AbortTest(c, "additem", !item ? "item not found: " + Text(s.value("item", Json())) : "target not found");
					return std::nullopt;
				}
				const auto extra = s.value("extra", Json::object());
				if (extra.empty()) {
					target->AddObjectToContainer(item, nullptr, count, nullptr);
				} else {
					// A special copy (tempered, renamed, someone else's): placed in the world with that extra data on
					// its reference, then picked up by the player, so the game itself builds the inventory stack (as
					// with an item dropped and taken again; someone else's becomes stolen).
					if (target != player || !player) {
						AbortTest(c, "additem", "special copies can only be given to the player");
						return std::nullopt;
					}
					for (int k = 0; k < count; ++k) {
						auto placed = player->PlaceObjectAtMe(item, false);
						if (!placed) {
							AbortTest(c, "additem", "could not place " + Name(item));
							return std::nullopt;
						}
						if (extra.contains("health")) {
							placed->extraList.Add(new RE::ExtraHealth(extra["health"].get<float>()));
						}
						if (extra.contains("name")) {
							placed->SetDisplayName(RE::BSFixedString(extra["name"].get<std::string>()), true);
						}
						if (extra.contains("owner")) {
							const auto owner = Ref(extra["owner"]);
							if (auto* form = owner ? game::LookupForm(*owner) : nullptr) {
								placed->extraList.SetOwner(form);
							}
						}
						player->PickUpObject(placed.get(), 1, false, false);
					}
				}
				logger::info("AutoTest: added {} x{} to {}", Name(item), count, HolderName(s.value("to", Json("player"))));
				return std::nullopt;
			}
			if (a_kind == "additemMany") {
				// One copy of each of the first `count` ordinary misc items of Skyrim.esm (a big inventory).
				auto*      dh = RE::TESDataHandler::GetSingleton();
				const auto count = s.value("count", 100);
				int        added = 0;
				for (auto* misc : dh ? dh->GetFormArray<RE::TESObjectMISC>() : RE::BSTArray<RE::TESObjectMISC*>{}) {
					if (added >= count) {
						break;
					}
					const char* name = misc ? misc->GetName() : nullptr;
					if (!misc || !name || !*name || misc->GetGoldValue() <= 0 || (misc->GetFormID() >> 24) != 0 || misc->GetFormID() == 0xF ||
						misc->GetFormID() == 0xA) {
						continue;
					}
					player->AddObjectToContainer(misc, nullptr, 1, nullptr);
					++added;
				}
				logger::info("AutoTest: added {} different misc items", added);
				return std::nullopt;
			}
			if (a_kind == "learnMany") {
				// A long learned list at once: the first `count` ordinary misc items of Skyrim.esm (as additemMany picks
				// them) learned for "to" (a container of the setup), written to the setup file. For list paging checks.
				auto*      home = CurrentHome();
				const auto to = Ref(s.value("to", Json()));
				auto*      dh = RE::TESDataHandler::GetSingleton();
				if (!home || !home->layout || !to || !dh) {
					AbortTest(c, a_kind, "no setup here, or no \"to\"");
					return std::nullopt;
				}
				const auto count = s.value("count", 130);
				int        learned = 0;
				for (auto* misc : dh->GetFormArray<RE::TESObjectMISC>()) {
					if (learned >= count) {
						break;
					}
					const char* name = misc ? misc->GetName() : nullptr;
					if (!misc || !name || !*name || misc->GetGoldValue() <= 0 || (misc->GetFormID() >> 24) != 0 || misc->GetFormID() == 0xF ||
						misc->GetFormID() == 0xA) {
						continue;
					}
					if (const auto ref = game::ToFormRef(misc)) {
						home->layout->learned[*ref] = *to;
						++learned;
					}
				}
				home::HomeRegistry::Get().Save(*home);
				logger::info("AutoTest: {} misc items learned for {}", learned, to->ToString());
				return std::nullopt;
			}
			if (a_kind == "removeitem") {
				auto* item = Item(s);
				auto* from = Holder(s.value("from", Json("player")));
				if (!item || !from) {
					AbortTest(c, "removeitem", "item or holder not found");
					return std::nullopt;
				}
				from->RemoveItem(item, s.value("count", 1), RE::ITEM_REMOVE_REASON::kRemove, nullptr, nullptr);
				return std::nullopt;
			}
			if (a_kind == "equip") {
				auto* item = Item(s);
				if (!item || !player) {
					AbortTest(c, "equip", "item not found");
					return std::nullopt;
				}
				RE::ActorEquipManager::GetSingleton()->EquipObject(player, item, nullptr, s.value("count", 1), nullptr, false, true, false, true);
				return WaitFor(std::format("{} equipped", Name(item)), 5.0, [item]() { return CountIn(game::Player(), item, "worn") > 0; }, c, false);
			}
			if (a_kind == "settings") {
				auto values = Settings::GetSingleton().Get();
				for (const auto& [key, value] : s.value("set", Json::object()).items()) {
					ApplySetting(values, key, value);
				}
				Controller::Get().ApplySettings(values);
				return std::nullopt;
			}
			if (a_kind == "snapshot") {
				c.snapshots[s.value("name", "default"s)] = TakeSnapshot();
				return std::nullopt;
			}
			if (a_kind == "wait") {
				const auto until = Clock::now() + std::chrono::milliseconds(static_cast<std::int64_t>(s.value("seconds", 1.0) * 1000.0));
				return WaitFor("wait", s.value("seconds", 1.0) + 5.0, [until]() { return Clock::now() >= until; }, c, false);
			}
			if (a_kind == "waitIdle") {
				return WaitFor("Dova Stash idle (displays filled, no container menu)", s.value("timeout", 60.0), []() {
					auto* ui = RE::UI::GetSingleton();
					return !display::Busy() && !(ui && ui->IsMenuOpen(RE::ContainerMenu::MENU_NAME));
				},
					c, false);
			}
			if (a_kind == "makeMaster") {
				const auto cell = cellId();
				const auto ref = cell ? refArg() : std::nullopt;
				if (ref) {
					Controller::Get().MakeMaster(*cell, *ref);
				}
				return std::nullopt;
			}
			if (a_kind == "useTemplate") {
				if (const auto cell = cellId()) {
					if (s.contains("source")) {
						Controller::Get().UseTemplate(*cell, s["source"].get<std::string>());
					} else {
						Controller::Get().UseTemplate(*cell);
					}
				}
				return std::nullopt;
			}
			if (a_kind == "hideTemplate") {
				// The panel's Remove... (`hidden`: true, the default) and Add back under Templates.
				if (const auto cell = cellId()) {
					Controller::Get().SetTemplateHidden(*cell, s.at("source").get<std::string>(), s.value("hidden", true));
				}
				return std::nullopt;
			}
			if (a_kind == "reset") {
				if (const auto cell = cellId()) {
					Controller::Get().ResetHome(*cell);
				}
				return std::nullopt;
			}
			if (a_kind == "restore") {
				if (const auto cell = cellId()) {
					Controller::Get().RestoreBackup(*cell);
				}
				return std::nullopt;
			}
			if (a_kind == "bind" || a_kind == "unbind" || a_kind == "displayCategory") {
				const auto cell = cellId();
				const auto ref = cell ? refArg() : std::nullopt;
				auto*      home = CurrentHome();
				if (!ref || !home) {
					return std::nullopt;
				}
				const auto category = s.value("category", ""s);
				if (a_kind == "displayCategory") {
					Controller::Get().ToggleDisplayCategory(*cell, *ref, category);
					return std::nullopt;
				}
				const auto* binding = home->layout ? home->layout->FindContainer(*ref) : nullptr;
				const bool  bound = binding && std::ranges::any_of(binding->categories, [&](const std::string& p) { return core::IEquals(p, category); });
				if (bound != (a_kind == "bind")) {
					Controller::Get().ToggleCategory(*cell, *ref, category);
				}
				return std::nullopt;
			}
			if (a_kind == "ignore") {
				const auto cell = cellId();
				if (const auto ref = cell ? refArg() : std::nullopt) {
					Controller::Get().SetIgnored(*cell, *ref, s.value("on", true));
				}
				return std::nullopt;
			}
			if (a_kind == "removeContainer") {
				const auto cell = cellId();
				if (const auto ref = cell ? refArg() : std::nullopt) {
					Controller::Get().RemoveContainer(*cell, *ref);
				}
				return std::nullopt;
			}
			if (a_kind == "label") {
				const auto cell = cellId();
				if (const auto ref = cell ? refArg() : std::nullopt) {
					Controller::Get().SetLabel(*cell, *ref, s.value("label", ""s));
					// "expect": the name the reference shows afterwards, exactly (case counts: "master" -> "Master").
					if (s.contains("expect")) {
						return Check(s, c, [s, ref = *ref]() {
							const auto want = s.value("expect", ""s);
							auto*      object = game::LookupRef(ref);
							const auto shown = object ? game::RefName(object) : "(not loaded)"s;
							return CheckRecord{ shown == want, std::format("{} is named \"{}\"", ref.ToString(), want),
								shown == want ? std::string{} : std::format("shows \"{}\"", shown) };
						});
					}
				}
				return std::nullopt;
			}
			if (a_kind == "savedName") {
				// A name on the reference itself (a player-set ExtraTextDisplayData), as a save from before names lived in
				// the layout carries one: what the import on arrival takes into `names` (DESIGN §6.4).
				if (const auto ref = refArg()) {
					auto* object = game::LookupRef(*ref);
					if (!object) {
						AbortTest(c, a_kind, std::format("{} is not loaded", ref->ToString()));
						return std::nullopt;
					}
					game::SetRefName(object, s.value("name", ""s));
				}
				return std::nullopt;
			}
			if (a_kind == "aim") {
				// What the crosshair reports, as if the player looked at "ref" ("ref": null, at nothing); "clear": true
				// gives it back to the game. The panel and the hotkey's target read it (events::CrosshairTarget).
				if (s.value("clear", false)) {
					events::OverrideCrosshair(std::nullopt);
					return std::nullopt;
				}
				if (s.contains("ref") && s["ref"].is_null()) {
					events::OverrideCrosshair(RE::RefHandle{ 0 });
					return std::nullopt;
				}
				const auto ref = refArg();
				auto*      object = ref ? game::LookupRef(*ref) : nullptr;
				if (ref && !object) {
					AbortTest(c, a_kind, std::format("{} is not loaded", ref->ToString()));
					return std::nullopt;
				}
				if (object) {
					events::OverrideCrosshair(object->GetHandle().native_handle());
				}
				return std::nullopt;
			}
			if (a_kind == "sellChest") {
				const auto cell = cellId();
				if (const auto ref = cell ? refArg() : std::nullopt) {
					Controller::Get().SetSellChest(*cell, *ref, s.value("on", true));
				}
				return std::nullopt;
			}
			if (a_kind == "quote") {
				auto* home = CurrentHome();
				if (!home) {
					AbortTest(c, "quote", "not in a home");
					return std::nullopt;
				}
				c.quoteChest = s.contains("chest") ? Ref(s["chest"]) : std::nullopt;
				c.quote = sort::selling::QuoteSale(*home, c.quoteChest);
				logger::info("AutoTest: quote: {} items for {} gold ({}; {})", c.quote->items, c.quote->gold, c.quote->what, c.quote->stays);
				return std::nullopt;
			}
			if (a_kind == "sellConfirmed") {
				// The last quote is the one the player approved, including the contents behind the summary.
				const auto cell = cellId();
				if (!cell || !c.quote) {
					if (!c.quote) {
						AbortTest(c, "sellConfirmed", "no quote");
					}
					return std::nullopt;
				}
				Controller::Get().SellConfirmed(*cell, c.quoteChest, *c.quote);
				return std::nullopt;
			}
			if (a_kind == "buyBack") {
				if (const auto cell = cellId()) {
					Controller::Get().BuyBackConfirmed(*cell);
				}
				return std::nullopt;
			}
			if (a_kind == "op") {
				const auto cell = cellId();
				if (!cell) {
					return std::nullopt;
				}
				const auto name = s.value("op", ""s);
				static const std::map<std::string, sort::Op, std::less<>> kOps{ { "Deposit", sort::Op::Deposit }, { "Distribute", sort::Op::Distribute },
					{ "SortAll", sort::Op::SortAll }, { "Retrieve", sort::Op::Retrieve }, { "Restock", sort::Op::Restock } };
				const auto it = kOps.find(name);
				if (it == kOps.end()) {
					AbortTest(c, "op", "unknown op " + name);
					return std::nullopt;
				}
				Controller::Get().RunOperation(*cell, it->second, s.value("pattern", ""s));
				return std::nullopt;
			}
			if (a_kind == "quickKey") {
				// A quick key as the input hook sends it (modifier held, the key down, gameplay): {"do": "quickKey", "verb": "Deposit"}.
				// "Search" is the search chord (iQuickSearch): the spotlight, not a verb.
				const auto name = s.value("verb", ""s);
				if (name == "Search") {
					Controller::Get().OpenSearch();
					return std::nullopt;
				}
				static const std::map<std::string, Settings::QuickVerb, std::less<>> kVerbs{ { "Deposit", Settings::QuickVerb::Deposit },
					{ "SortAll", Settings::QuickVerb::SortAll }, { "Sell", Settings::QuickVerb::Sell }, { "Restock", Settings::QuickVerb::Restock },
					{ "OpenMaster", Settings::QuickVerb::OpenMaster } };
				const auto it = kVerbs.find(name);
				if (it == kVerbs.end()) {
					AbortTest(c, "quickKey", "unknown verb " + name);
					return std::nullopt;
				}
				Controller::Get().OnQuickKey(it->second);
				return std::nullopt;
			}
			if (a_kind == "keep") {
				const auto cell = cellId();
				if (!cell) {
					return std::nullopt;
				}
				// A plan sets rules outright ("clear" defaults to true); "clear": false saves as the menu does, where dropping
				// every rule of the home is refused (Controller::SetKeep).
				const bool clear = s.value("clear", true);
				if (s["keep"].is_null()) {
					Controller::Get().SetKeep(*cell, std::nullopt, clear);
					return std::nullopt;
				}
				core::Diagnostics diags;
				auto              keep = core::ParseKeepConfig(s["keep"], "AutoTest", diags);
				if (!keep) {
					AbortTest(c, "keep", "the keep block does not parse");
					return std::nullopt;
				}
				Controller::Get().SetKeep(*cell, std::move(keep), clear);
				return std::nullopt;
			}
			if (a_kind == "fillDisplays") {
				// This home's auto-fill, as the Displays page's Fill dropdown sets it: "mode" is "All", "Off", a switch ("rack",
				// "unique"), an array of switches, or null / absent for "Use the default". "UniquesOnly" (older plans) is the
				// Uniques switch alone.
				const auto cell = cellId();
				if (!cell) {
					return std::nullopt;
				}
				std::optional<core::DisplayFill> fill;
				if (s.contains("mode") && !s["mode"].is_null()) {
					if (s["mode"].is_string()) {
						const auto mode = s["mode"].get<std::string>();
						fill = core::IEquals(mode, "UniquesOnly") ? std::optional{ core::DisplayFill::Uniques } : core::ParseDisplayFill(mode);
					} else if (s["mode"].is_array()) {
						fill = core::DisplayFill::Off;
						for (const auto& k : s["mode"]) {
							const auto one = k.is_string() ? core::ParseDisplayFill(k.get<std::string>()) : std::nullopt;
							if (!one) {
								fill.reset();
								break;
							}
							fill = *fill | *one;
						}
					}
					if (!fill) {
						AbortTest(c, "fillDisplays", "mode is not All, Off, a switch name, an array of them or null");
						return std::nullopt;
					}
				}
				Controller::Get().SetFillDisplays(*cell, fill);
				return std::nullopt;
			}
			if (a_kind == "chooseArmorSet") {
				// The set picker's choice for a mannequin (the mannequin card and the Displays tab): "set" names a piece of the set,
				// null or absent = Auto.
				const auto cell = cellId();
				if (const auto ref = cell ? refArg() : std::nullopt) {
					std::optional<core::FormRef> set;
					if (s.contains("set") && !s["set"].is_null()) {
						set = Ref(s["set"]);
						if (!set) {
							AbortTest(c, a_kind, "\"set\" is not a form ref");
							return std::nullopt;
						}
					}
					ui::ChooseArmorSet(*cell, *ref, set);
				}
				return std::nullopt;
			}
			if (a_kind == "displayUse") {
				const auto cell = cellId();
				if (const auto ref = cell ? refArg() : std::nullopt) {
					Controller::Get().SetDisplayUsed(*cell, *ref, s.value("on", true));
				}
				return std::nullopt;
			}
			if (a_kind == "displayUseAll") {
				// The Displays page's "Use all N <kind>s...": every display of "kind" ("rack", "mannequin", "item", "case",
				// "bookshelf") in the player's cell that the setup does not list, through Controller::UseDisplays (ignored
				// ones are listed, so they stay off).
				const auto cell = cellId();
				const auto kind = core::ParseDisplayKind(s.value("kind", ""s));
				auto*      home = CurrentHome();
				if (!cell || !kind || !home || !home->layout || !PlayerCell()) {
					AbortTest(c, a_kind, !kind ? "unknown kind" : "no setup here");
					return std::nullopt;
				}
				std::vector<core::FormRef> refs;
				for (const auto& d : game::FindDisplays(PlayerCell())) {
					const auto ref = d.kind == *kind ? game::ToFormRef(RE::TESForm::LookupByID(d.ref)) : std::nullopt;
					if (ref && !home->layout->FindDisplay(*ref)) {
						refs.push_back(*ref);
					}
				}
				logger::info("AutoTest: use all {} {} display(s) not in the setup", refs.size(), core::DisplayKindName(*kind));
				Controller::Get().UseDisplays(*cell, refs);
				return std::nullopt;
			}
			if (a_kind == "activate") {
				// The player activates "ref" (a plaque hands back what it shows; a door, a lever).
				const auto ref = refArg();
				auto*      object = ref ? game::LookupRef(*ref) : nullptr;
				if (!object || !player) {
					AbortTest(c, a_kind, "ref not found");
					return std::nullopt;
				}
				// On a full weapon plaque the player activates the placed copy. Its runtime ID changes on every fill.
				if (s.contains("rackItem")) {
					const auto rack = game::InspectDisplay(object);
					bool       known = false;
					object = rack ? FindRackItem(*rack, object->GetParentCell(), Item(s, "rackItem"), known) : nullptr;
					if (!object) {
						AbortTest(c, a_kind, "item not found on rack");
						return std::nullopt;
					}
				}
				logger::info("AutoTest: activating {}", Name(object));
				object->ActivateRef(player, 0, nullptr, 1, false);  // pick up one copy when activating a placed item
				return std::nullopt;
			}
			if (a_kind == "displayCategories") {
				// A used display's categories, as its picker ticks them: "ref" and "categories" (patterns, also ones
				// the picker would not offer; [] clears). The display must be in use (displayUse first).
				const auto cell = cellId();
				const auto ref = cell ? refArg() : std::nullopt;
				if (!ref) {
					return std::nullopt;
				}
				auto*       home = CurrentHome();
				const auto* binding = home && home->layout ? home->layout->FindDisplay(*ref) : nullptr;
				if (!binding) {
					AbortTest(c, a_kind, std::format("{} is not a display of the setup (displayUse first)", ref->ToString()));
					return std::nullopt;
				}
				std::vector<std::string> want;
				for (const auto& p : s.value("categories", Json::array())) {
					want.push_back(p.get<std::string>());
				}
				const auto current = binding->categories;  // toggling changes the binding
				for (const auto& p : current) {
					if (std::ranges::none_of(want, [&](const std::string& w) { return core::IEquals(w, p); })) {
						Controller::Get().ToggleDisplayCategory(*cell, *ref, p);
					}
				}
				for (const auto& w : want) {
					if (std::ranges::none_of(current, [&](const std::string& p) { return core::IEquals(w, p); })) {
						Controller::Get().ToggleDisplayCategory(*cell, *ref, w);
					}
				}
				return std::nullopt;
			}
			if (a_kind == "setCategories") {
				// One container's categories, as the category picker sets them (Clear categories, then a tick per
				// pattern): "ref" and "categories" (patterns; [] clears). The rest of the setup stays.
				const auto cell = cellId();
				const auto ref = cell ? refArg() : std::nullopt;
				if (!ref) {
					return std::nullopt;
				}
				auto*       home = CurrentHome();
				const auto* binding = home && home->layout ? home->layout->FindContainer(*ref) : nullptr;
				if (binding && !binding->categories.empty()) {
					Controller::Get().ClearCategories(*cell, *ref);
				}
				for (const auto& pattern : s.value("categories", Json::array())) {
					Controller::Get().ToggleCategory(*cell, *ref, pattern.get<std::string>());
				}
				logger::info("AutoTest: categories of {} set to {}", ref->ToString(), s.value("categories", Json::array()).dump());
				return std::nullopt;
			}
			if (a_kind == "fill") {
				const auto cell = cellId();
				if (const auto ref = cell ? refArg() : std::nullopt) {
					Controller::Get().FillDisplay(*cell, *ref);
				}
				return std::nullopt;
			}
			if (a_kind == "export") {
				const auto cell = cellId();
				if (!cell) {
					return std::nullopt;
				}
				Controller::ExportRequest request;
				request.name = s.value("name", ""s);
				request.overwrite = s.value("overwrite", false);
				request.learnedAsForms = s.value("learnedAsForms", true);
				const auto result = Controller::Get().ExportTemplate(*cell, request);
				static constexpr std::array kStatus{ "ok", "exists", "failed" };
				const auto status = kStatus[static_cast<std::size_t>(result.status)];
				const auto want = s.value("expect", "ok"s);
				c.Record(status == want, std::format("Save as template \"{}\" -> {}", request.name, want),
					std::format("{} (version {}, {})", status, result.version, result.message));
				return std::nullopt;
			}
			if (a_kind == "addArea") {
				const auto offer = home::HomeRegistry::Get().OfferArea();
				if (!offer) {
					AbortTest(c, "addArea", "no area offered here");
					return std::nullopt;
				}
				Controller::Get().AddArea(offer->cellId, s.value("label", ""s));
				return std::nullopt;
			}
			if (a_kind == "renameArea" || a_kind == "removeArea") {
				auto* home = CurrentHome();
				auto* cell = PlayerCell();
				if (!home || !cell) {
					AbortTest(c, a_kind, "not in a home");
					return std::nullopt;
				}
				const auto area = s.contains("cell") ? Ref(s["cell"]) : game::ToFormRef(cell);
				if (!area) {
					AbortTest(c, a_kind, "no area");
					return std::nullopt;
				}
				if (a_kind == "renameArea") {
					Controller::Get().RenameArea(home->cellId, *area, s.value("label", ""s));
				} else {
					Controller::Get().RemoveArea(home->cellId, *area);
				}
				return std::nullopt;
			}
			if (a_kind == "hotkey") {
				RE::RefHandle handle = 0;
				const auto    target = s.value("target", ""s);
				RE::TESObjectREFR* ref = nullptr;
				if (target == "respawning") {
					ref = FindRespawningContainer();
				} else if (!target.empty()) {
					const auto formRef = core::FormRef::Parse(target);
					ref = formRef ? game::LookupRef(*formRef) : nullptr;
				}
				if (!target.empty() && !ref) {
					AbortTest(c, "hotkey", "target not found: " + target);
					return std::nullopt;
				}
				if (ref) {
					handle = ref->GetHandle().native_handle();
					logger::info("AutoTest: hotkey at {}", Name(ref));
				}
				Controller::Get().OnHotkey(handle);
				return std::nullopt;
			}
			if (a_kind == "openContainer") {
				const auto cell = cellId();
				const auto ref = cell ? refArg() : std::nullopt;
				if (!ref) {
					return std::nullopt;
				}
				// "Browse containers..." (the master menu) opens a container's menu from anywhere in the home. If it does
				// not, that is recorded, and the container is activated with the console instead so the test goes on.
				Controller::Get().Browse(*cell, *ref);
				// The Controller learns which container is open through its menu sink (a task): wait for the menu.
				auto opened = std::make_shared<std::optional<Clock::time_point>>();
				auto menuUp = [opened]() {
					auto* ui = RE::UI::GetSingleton();
					if (!ui || !ui->IsMenuOpen(RE::ContainerMenu::MENU_NAME)) {
						return false;
					}
					if (!*opened) {
						*opened = Clock::now();
					}
					return Clock::now() - **opened > 500ms;
				};
				auto wait = WaitFor(std::format("container menu of {} open", ref->ToString()), 16.0, menuUp, c);
				// Past Browse's whole sequence (settle up to 3 s, activate, 3 s, the console's activation, 8 s): the
				// harness never races Browse's own retry.
				wait.deadline = Clock::now() + 16s;
				wait.finish = [&c, menuUp, target = *ref](bool a_timedOut) {
					if (!a_timedOut) {
						return;
					}
					c.Record(false, std::format("Browse: the container menu of {} did not open (Controller::Browse)", target.ToString()), "open menus: " + OpenMenus());
					Console("activate player", game::LookupRef(target));
					auto again = WaitFor(std::format("container menu of {} open (console activate)", target.ToString()), 6.0, menuUp, c, false);
					again.finish = [&c, target](bool a_timedOut2) {
						if (!a_timedOut2) {
							return;
						}
						// No container menu opens in this session (see the failure above): what the menu sink would tell
						// the Controller is told directly, so the steps that need an open container (Learn) still run.
						auto* object = game::LookupRef(target);
						logger::info("AutoTest: no container menu opens; telling the Controller that {} is open (as its menu sink would)", target.ToString());
						if (object) {
							c.simulatedContainer = object->GetFormID();
							Controller::Get().OnContainerMenuOpened(object->GetFormID());
						}
					};
					c.next = std::move(again);
				};
				return wait;
			}
			if (a_kind == "prismaSend") {
				// "message": handled as if the Prisma UI page sent it (Host::Handle), e.g. {"t": "act", "a": "sellNow"}.
				// An "act" without "cell" gets the player's home.
				auto message = s.value("message", Json::object());
				if (!message.is_object() || !message.contains("t")) {
					AbortTest(c, "prismaSend", "\"message\" is not a page message ({\"t\": ...})");
					return std::nullopt;
				}
				if (message["t"] == "act" && !message.contains("cell")) {
					const auto cell = cellId();
					if (!cell) {
						return std::nullopt;
					}
					message["cell"] = *cell;
				}
				logger::info("AutoTest: Prisma UI page sends {}", message.dump());
				ui::prisma::Host::Get().Inject(message);
				return std::nullopt;
			}
			if (a_kind == "prismaAnswer") {
				// The pending Prisma question answered with "button" (its index), as a click on the page does.
				const auto q = ui::prisma::Host::Get().LastQuestion();
				if (!q.pending) {
					AbortTest(c, "prismaAnswer", "no Prisma question is pending");
					return std::nullopt;
				}
				const auto button = s.value("button", 0);
				logger::info("AutoTest: answering the Prisma question \"{}\" with button {}", q.text, button);
				ui::prisma::Host::Get().Inject({ { "t", "answer" }, { "id", q.id }, { "button", static_cast<std::uint64_t>(std::max(button, 0)) }, { "close", q.alone } });
				return std::nullopt;
			}
			if (a_kind == "prismaClose") {
				// Esc on the Prisma UI page: it closes; a pending question is dismissed (its last button).
				ui::prisma::Host::Get().Dismiss();
				return std::nullopt;
			}
			if (a_kind == "answerMessageBox") {
				const auto text = MessageBoxText();
				const auto button = s.value("button", 0);
				if (text.empty()) {
					AbortTest(c, "answerMessageBox", "no message box is open");
					return std::nullopt;
				}
				logger::info("AutoTest: answering message box \"{}\" with button {}", text, button);
				PressMessageBoxButton(button);
				return WaitFor("message box answered", 10.0, []() { return MessageBoxText().empty(); }, c, false);
			}
			if (a_kind == "closeMenu") {
				const auto name = s.value("menu", std::string(RE::ContainerMenu::MENU_NAME));
				if (name == RE::ContainerMenu::MENU_NAME && c.simulatedContainer) {
					c.simulatedContainer = 0;
					Controller::Get().OnContainerMenuClosed();
					return std::nullopt;
				}
				if (name == RE::CraftingMenu::MENU_NAME) {
					LeaveStation();
					return WaitFor("crafting menu closed and player standing", 15.0,
						[name, retry = Clock::now() + 3s, standing = std::optional<Clock::time_point>{}, answered = false]() mutable {
							const auto now = Clock::now();
							auto* ui = RE::UI::GetSingleton();
							auto* p = game::Player();
							if (!ui || !p) {
								standing.reset();
								return false;
							}
							// Alchemy asks before leaving. Only answer a station's exact exit question while
							// closing the crafting menu, never a craft, item or other pending decision.
							if (ui->IsMenuOpen(RE::MessageBoxMenu::MENU_NAME)) {
								standing.reset();
								retry = now + 3s;
								if (!answered && ui->IsMenuOpen(name)) {
									const auto question = MessageBoxText();
									if (question == "Quit alchemy?" || question == "Quit enchanting?" || question == "Quit smithing?") {
										answered = PressMessageBoxButton(0);
										if (answered) {
											logger::info("AutoTest: confirmed station exit: {}", question);
										}
									}
								}
								return false;
							}
							answered = false;
							if (ui->IsMenuOpen(name)) {
								standing.reset();
								if (now >= retry) {
									LeaveStation();
									retry = now + 3s;
								}
								return false;
							}
							const auto state = p->AsActorState()->GetSitSleepState();
							const auto seat = p->GetOccupiedFurniture().get();
							if (state != RE::SIT_SLEEP_STATE::kNormal || seat) {
								standing.reset();
								if (now >= retry) {
									logger::info("AutoTest: waiting to leave station (sit state {}, occupied {})", static_cast<unsigned>(state), !!seat);
									if (state == RE::SIT_SLEEP_STATE::kIsSitting) {
										p->InitiateGetUpPackage();
									}
									retry = now + 3s;
								}
								return false;
							}
							if (!standing) {
								standing = now;
							}
							return now - *standing >= 750ms;
						}, c);
				}
				if (auto* queue = RE::UIMessageQueue::GetSingleton()) {
					queue->AddMessage(name, RE::UI_MESSAGE_TYPE::kHide, nullptr);
				}
				return WaitFor(std::format("{} closed", name), 10.0, [name]() {
					auto* ui = RE::UI::GetSingleton();
					return ui && !ui->IsMenuOpen(name);
				},
					c, false);
			}
			if (a_kind == "store" || a_kind == "take") {
				// By hand: what the container menu does when the player puts an item in or takes it out.
				auto*      item = Item(s);
				const bool store = a_kind == "store";
				auto*      other = Holder(s.value(store ? "to" : "from", Json("master")));
				if (!item || !other || !player) {
					AbortTest(c, a_kind, "item or container not found");
					return std::nullopt;
				}
				// For a short grace after its own moves Dova Stash ignores container events (ItemMover::IsSuppressing,
				// so scripts answering a move are not mistaken for the player). A player cannot store anything that
				// fast; the harness can, right after a Distribute: wait it out, or the arrival goes unnoticed.
				auto act = [item, other, player, store, count = s.value("count", 1)]() {
					if (store) {
						player->RemoveItem(item, count, RE::ITEM_REMOVE_REASON::kStoreInContainer, nullptr, other);
					} else {
						other->RemoveItem(item, count, RE::ITEM_REMOVE_REASON::kRemove, nullptr, player);
					}
				};
				if (game::ItemMover::IsSuppressing()) {
					return WaitFor("Dova Stash's own moves settled", 5.0, []() { return !game::ItemMover::IsSuppressing(); }, c, false, act);
				}
				act();
				return std::nullopt;
			}
			if (a_kind == "acceptSuggestion" || a_kind == "declineSuggestion") {
				const auto cell = cellId();
				if (const auto ref = cell ? refArg() : std::nullopt) {
					if (a_kind == "acceptSuggestion") {
						Controller::Get().AcceptSuggestion(*cell, *ref, s.value("category", ""s));
					} else {
						Controller::Get().DeclineSuggestion(*cell, *ref, s.value("category", ""s));
					}
				}
				return std::nullopt;
			}
			if (a_kind == "exitDoor") {
				auto* door = FindExitDoor(s);
				auto* from = PlayerCell();
				if (!door || !player || !from) {
					AbortTest(c, "exitDoor", "no load door here");
					return std::nullopt;
				}
				// Where the door leads: the player is moved to the linked door (player.moveto), which loads that cell as
				// walking through would. "activate": true takes the door itself instead (the player activates it, as a
				// key press would: TESActivateEvent first, then the game's own move).
				const auto* teleport = door->extraList.GetByType<RE::ExtraTeleport>();
				const auto  linked = teleport && teleport->teleportData ? teleport->teleportData->linkedDoor.get() : RE::NiPointer<RE::TESObjectREFR>{};
				if (!linked) {
					AbortTest(c, "exitDoor", "the door leads nowhere");
					return std::nullopt;
				}
				logger::info("AutoTest: through {} to {}", Name(door), Name(linked.get()));
				if (s.value("activate", false)) {
					door->ActivateRef(player, 0, nullptr, 0, false);
				} else {
					Console(std::format("player.moveto {:08X}", linked->GetFormID()));
				}
				const auto fromId = from->GetFormID();
				auto       settled = std::make_shared<std::optional<Clock::time_point>>();
				return WaitFor("through the door", 60.0, [fromId, settled]() {
					auto* cell = PlayerCell();
					if (!cell || cell->GetFormID() == fromId || !InCell(std::nullopt)) {
						return false;
					}
					if (!*settled) {
						*settled = Clock::now();
					}
					return Clock::now() - **settled > 3s;
				},
					c);
			}
			if (a_kind == "markDoor") {
				// A door's mark (DESIGN §8.7): "mark" auto|always|never on `ref`, or the load door exitDoor takes; as the
				// door card's Restock dropdown sets it.
				const auto cell = cellId();
				if (!cell) {
					return std::nullopt;
				}
				auto*      door = FindExitDoor(s);
				const auto ref = door ? game::ToFormRef(door) : std::nullopt;
				const auto mark = core::ParseDoorRestock(s.value("mark", "always"s));
				if (!ref || !mark) {
					AbortTest(c, "markDoor", !ref ? "no load door here" : "mark is auto, always or never");
					return std::nullopt;
				}
				Controller::Get().SetDoorRestock(*cell, *ref, *mark);
				return std::nullopt;
			}
			if (a_kind == "sit") {
				auto* station = FindFurniture(s);
				if (!station || !player) {
					AbortTest(c, "sit", "no such station in this cell");
					return std::nullopt;
				}
				logger::info("AutoTest: sitting down at {}", Name(station));
				const auto menu = s.value("menu", std::string(RE::CraftingMenu::MENU_NAME));
				const auto stationId = station->GetFormID();
				const bool skipIfClosed = s.value("skipIfClosed", false) && c.planEnabled.contains(stationId);
				const auto attempts = std::make_shared<unsigned>(0);
				// MoveTo(furniture) seats the player on its own, sometimes without a furniture event. Moving
				// them there again can cancel an opening menu. Approach beside the loaded station instead,
				// then only activate from a settled stand. Never interrupt an animation to force a retry.
				auto sit = [stationId, menu, attempts, approached = false, nextTry = Clock::now(),
				               opened = std::optional<Clock::time_point>{}, seated = std::optional<Clock::time_point>{}]() mutable {
					const auto now = Clock::now();
					auto* ui = RE::UI::GetSingleton();
					auto* p = game::Player();
					auto* st = RE::TESForm::LookupByID<RE::TESObjectREFR>(stationId);
					if (!ui || !p || !st || !p->Is3DLoaded() || !st->Is3DLoaded() || st->IsDisabled()) {
						opened.reset();
						return false;
					}
					if (p->IsDead() || p->IsInCombat() || ui->IsMenuOpen(RE::MessageBoxMenu::MENU_NAME)) {
						return false;
					}
					const auto state = p->AsActorState()->GetSitSleepState();
					const auto seat = p->GetOccupiedFurniture().get();
					if (ui->IsMenuOpen(menu)) {
						seated.reset();
						nextTry = now + 6s;
						if (!seat || seat.get() != st || state == RE::SIT_SLEEP_STATE::kWantToStand) {
							opened.reset();
							return false;
						}
						if (!opened) {
							opened = now;
						}
						// A transient opening while the actor gets up lasted 1.4 s at the grounds smelter.
						return now - *opened >= 2s;
					}
					opened.reset();
					if (state != RE::SIT_SLEEP_STATE::kNormal || seat) {
						nextTry = now + 1500ms;
						if (state != RE::SIT_SLEEP_STATE::kIsSitting || !seat || seat.get() != st) {
							seated.reset();
						} else if (!seated) {
							seated = now;
						} else if (now - *seated >= 12s) {
							logger::info("AutoTest: seated at {} for 12 s without {}, requesting a stand", Name(st), menu);
							p->InitiateGetUpPackage();
							seated.reset();
						}
						return false;
					}
					seated.reset();
					if (now < nextTry) {
						return false;
					}
					if (!approached || p->GetPosition().z < st->GetPosition().z - 192.0F) {
						// SetPosition is a local move only. The plan enters the station's cell first.
						if (p->GetParentCell() != st->GetParentCell() &&
							(!st->GetWorldspace() || p->GetWorldspace() != st->GetWorldspace())) {
							return false;
						}
						auto towardPlayer = p->GetPosition() - st->GetPosition();
						towardPlayer.z = 0.0F;
						if (towardPlayer.Unitize() < 1.0F) {
							towardPlayer = RE::NiPoint3{ 0.0F, -1.0F, 0.0F };
						}
						auto approach = st->GetPosition() + towardPlayer * 72.0F;
						// A smelter's origin can be below the sloping ground beside it. Start
						// above that ground and allow the player to settle before activation.
						if (auto* cell = p->GetParentCell(); cell && cell->IsExteriorCell()) {
							float ground = 0.0F;
							auto* world = RE::TES::GetSingleton();
							if (world && world->GetLandHeight(approach, ground)) {
								approach.z = std::max(approach.z, ground) + 16.0F;
							}
						}
						p->SetPosition(approach, true);
						approached = true;
						nextTry = now + 1500ms;
						return false;
					}
					nextTry = now + 6s;
					++*attempts;
					logger::info("AutoTest: activating {} from standing (attempt {}, distance {:.0f}, dead {}, combat {})",
						Name(st), *attempts, p->GetPosition().GetDistance(st->GetPosition()), p->IsDead(), p->IsInCombat());
					if (*attempts == 1) {
						st->ActivateRef(p, 0, nullptr, 0, false);
					} else {
						Console("activate player", st);
					}
					return false;
				};
				auto wait = WaitFor(std::format("{} open", menu), s.value("timeout", 20.0) + 32.0, std::move(sit), c);
				if (skipIfClosed) {
					wait.finish = [&c, menu, stationId, attempts, finish = std::move(wait.finish)](bool a_timedOut) {
						if (!a_timedOut || !*attempts) {
							finish(a_timedOut);
							return;
						}
						auto* st = RE::TESForm::LookupByID<RE::TESObjectREFR>(stationId);
						c.skipReason = std::format("the station opened no menu: {} opened no {} after {} activation(s) (open menus: {})",
							st ? Name(st) : "?"s, menu, *attempts, OpenMenus());
						c.abortTest = true;
					};
				}
				return wait;
			}
			if (a_kind == "consume") {
				// What a crafting menu does with a material (kRemove, no target): through PlayerCharacter::RemoveItem,
				// where the craft-from-storage hook sits.
				auto* item = Item(s);
				if (!item || !player) {
					AbortTest(c, "consume", "item not found");
					return std::nullopt;
				}
				// On the UI thread, where the crafting menu itself consumes materials (SKSE tasks run on worker threads).
				const auto count = s.value("count", 1);
				auto       done = std::make_shared<std::atomic<bool>>(false);
				SKSE::GetTaskInterface()->AddUITask([item, count, done]() {
					logger::info("AutoTest: consuming {} x{} on the UI thread ({})", Name(item), count, ThreadId());
					if (auto* p = game::Player()) {
						p->RemoveItem(item, count, RE::ITEM_REMOVE_REASON::kRemove, nullptr, nullptr);
					}
					*done = true;
				});
				return WaitFor("consumed on the UI thread", 10.0, [done]() { return done->load(); }, c);
			}
			if (a_kind == "craft") {
				// A craft through the open crafting menu's own code, as the player's click makes it: in a UI task (where
				// the menu runs), the recipe menu's recipe list is searched for a recipe that uses `uses` and whose
				// components should be there (carried + stored), the recipe is chosen ("ChooseItem"), and the menu's own
				// "CraftButtonPress" callback (what its Scaleform calls when the player crafts) crafts it: the menu
				// checks its hooked counts, consumes the materials through PlayerCharacter::RemoveItem and adds the
				// result.
				auto* uses = Item(s, "uses");
				auto* product = s.contains("product") ? Item(s, "product") : nullptr;  // optional: that recipe only
				if (!uses || !player || (s.contains("product") && !product)) {
					AbortTest(c, "craft", "item not found");
					return std::nullopt;
				}
				struct Outcome
				{
					std::atomic<bool>   done{ false };
					bool                listed{ false };
					bool                pressed{ false };
					RE::TESBoundObject* made{ nullptr };
					std::int32_t        madeCount{ 1 };
					std::int32_t        before{ 0 };
					std::string         detail;
				};
				auto outcome = std::make_shared<Outcome>();
				SKSE::GetTaskInterface()->AddUITask([uses, product, outcome]() {
					auto finish = [&](std::string a_detail) {
						outcome->detail = std::move(a_detail);
						outcome->done = true;
					};
					auto*      p = game::Player();
					auto*      ui = RE::UI::GetSingleton();
					const auto menu = ui ? ui->GetMenu<RE::CraftingMenu>() : RE::GPtr<RE::CraftingMenu>{};
					auto*      sub = menu ? menu->GetCraftingSubMenu() : nullptr;
					auto*      recipes = sub ? skyrim_cast<RE::CraftingSubMenus::ConstructibleObjectMenu*>(sub) : nullptr;
					if (!p || !recipes) {
						return finish("no recipe menu open");
					}
					logger::info("AutoTest: crafting on the UI thread ({}): {} recipes listed", ThreadId(), recipes->recipes.size());
					std::optional<std::uint32_t> pick;
					RE::TESBoundObject*          made = nullptr;
					std::uint16_t                madeCount = 1;
					for (std::uint32_t i = 0; i < recipes->recipes.size() && !pick; ++i) {
						auto* recipe = recipes->recipes[i].constructibleObject;
						if (!recipe) {
							continue;
						}
						bool usesIt = false;
						bool enough = true;
						std::string parts;
						recipe->requiredItems.ForEachContainerObject([&](RE::ContainerObject& a_part) {
							auto*      object = a_part.obj;
							const auto carried = object ? CountIn(game::Player(), object) : 0;
							// Picked by what should be there (carried + the session's stored count), so the craft below is the
							// menu's own verdict on what its hooked count says.
							const auto have = carried + sort::crafting::storage::Stored(object);
							usesIt = usesIt || object == uses;
							enough = enough && have >= a_part.count;
							parts += std::format("{}{} {}/{} (carried {}, hooked count {})", parts.empty() ? "" : ", ", Name(object), have, a_part.count, carried,
								carried + hooks::crafting::Added(object));
							return RE::BSContainer::ForEachResult::kContinue;
						});
						auto* result = recipe->createdItem ? recipe->createdItem->As<RE::TESBoundObject>() : nullptr;
						if (!usesIt || (product && result != product)) {
							continue;
						}
						outcome->listed = true;
						logger::info("AutoTest:   recipe {} for {}: {}{}", i, Name(result), parts, enough ? "" : " (not enough)");
						if (enough && result) {
							pick = i;
							made = result;
							madeCount = std::max<std::uint16_t>(1, recipe->data.numConstructed);
						}
					}
					if (!pick) {
						return finish(outcome->listed ? "no listed recipe with enough materials" : std::format("no listed recipe uses {}", Name(uses)));
					}
					CraftingCallbacks callbacks;
					recipes->Accept(&callbacks);
					std::string names;
					for (const auto& [name, fn] : callbacks.fns) {
						names += (names.empty() ? "" : ", ") + name;
					}
					logger::info("AutoTest:   the recipe menu's callbacks: {}", names);
					// The recipe menu registers "CraftButtonPress" (what its Scaleform calls when the player crafts), after
					// "ChooseItem" (the selection).
					const auto craft = callbacks.fns.find("CraftButtonPress");
					if (craft == callbacks.fns.end() || !craft->second) {
						return finish("the recipe menu has no CraftButtonPress callback");
					}
					if (const auto choose = callbacks.fns.find("ChooseItem"); choose != callbacks.fns.end() && choose->second) {
						const RE::GFxValue         index(static_cast<double>(*pick));
						const RE::FxDelegateArgs args(RE::GFxValue{}, recipes, recipes->view.get(), &index, 1);
						choose->second(args);
					}
					recipes->currentIndex = *pick;
					outcome->made = made;
					outcome->madeCount = madeCount;
					outcome->before = CountIn(game::Player(), made);
					logger::info("AutoTest:   crafting {} (recipe {}) through the menu's CraftButtonPress", Name(made), *pick);
					const RE::FxDelegateArgs args(RE::GFxValue{}, recipes, recipes->view.get(), nullptr, 0);
					craft->second(args);
					outcome->pressed = true;
					finish(std::format("{} (recipe {})", Name(made), *pick));
				});
				// Then the menu asks "Do you want to create this item?" (a message box, shown a frame later): Yes is pressed
				// in a UI task, as the player's click would, and the craft runs from the box's callback.
				auto crafted = [outcome]() {
					return outcome->made && CountIn(game::Player(), outcome->made) - outcome->before >= outcome->madeCount;
				};
				auto record = [outcome, &c]() {
					const auto now = outcome->made ? CountIn(game::Player(), outcome->made) : 0;
					c.Record(outcome->made && now - outcome->before >= outcome->madeCount, "crafted through the crafting menu",
						std::format("{}: {} -> {}", outcome->detail, outcome->before, now));
				};
				return WaitFor("crafting menu answered", 10.0, [outcome]() { return outcome->done.load(); }, c, true, [outcome, uses, crafted, record, &c]() {
					c.Record(outcome->listed, std::format("the crafting menu lists a recipe that uses {}", Name(uses)), outcome->detail);
					if (!outcome->pressed) {
						c.Record(false, "crafted through the crafting menu", outcome->detail);
						return;
					}
					Wait confirm;
					confirm.what = "the crafting menu's confirmation";
					confirm.deadline = Clock::now() + 5s;
					confirm.done = [crafted]() { return crafted() || !MessageBoxText().empty(); };
					confirm.finish = [crafted, record, &c](bool) {
						const auto text = MessageBoxText();
						if (crafted() || text.empty()) {
							record();
							return;
						}
						auto pressed = std::make_shared<std::atomic<bool>>(false);
						SKSE::GetTaskInterface()->AddUITask([text, pressed]() {
							// The original dialog can have closed or been replaced before the UI task runs.
							if (text != "Do you want to create this item?" || MessageBoxText() != text) {
								return;
							}
							logger::info("AutoTest:   answering \"{}\" with Yes on the UI thread ({})", text, ThreadId());
							PressMessageBoxButton(0);
							*pressed = true;
						});
						Wait done;
						done.what = "crafted after the confirmation";
						done.deadline = Clock::now() + 5s;
						done.done = [crafted, pressed]() { return pressed->load() && crafted(); };
						done.finish = [record](bool) { record(); };
						c.next = std::move(done);
					};
					c.next = std::move(confirm);
				});
			}
			if (a_kind == "lockLayout" || a_kind == "lockFilters") {
				// Reproduce a sync client that allows reads but prevents atomic replacement. Only the
				// redirected test setup, its fallback or the test filters can be locked.
				auto path = a_kind == "lockFilters" ? home::Store::PlayerFile(core::kFiltersFileName) : LayoutFile(c.home);
				if (a_kind == "lockLayout" && s.value("legacy", false)) {
					path = home::Store::LegacyDir() / "Layouts" / path.filename();
				}
				const auto handle = ::CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
					nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
				if (handle == INVALID_HANDLE_VALUE) {
					const auto error = ::GetLastError();
					AbortTest(c, a_kind, std::format("could not lock {} ({})", home::Store::PathText(path), error));
				} else {
					c.layoutLocks.emplace_back(handle, [](void* h) { ::CloseHandle(h); });
				}
				return std::nullopt;
			}
			if (a_kind == "unlockLayouts" || a_kind == "unlockFilters") {
				c.layoutLocks.clear();
				return std::nullopt;
			}
			if (a_kind == "writeLayout" || a_kind == "deleteLayout" || a_kind == "writeBackup" || a_kind == "deleteBackup") {
				// The plan's own home (refused at startup when a layout of the player's existed), or with "cell" another
				// cell this plan has entered (an `enter` step), for a second home's setup. Another cell's existing file
				// is only replaced when this run wrote it (the runner sets the player's own aside before the game starts).
				const bool backup = a_kind.ends_with("Backup");
				auto       home = c.home;
				if (s.contains("cell")) {
					const auto cellRef = Ref(s["cell"]);
					auto*      cellForm = cellRef ? game::LookupForm(*cellRef) : nullptr;
					if (!cellRef || !cellForm || !(*cellRef == c.home || c.planCells.contains(cellForm->GetFormID()))) {
						AbortTest(c, a_kind, std::format("{} is not a cell this plan entered", Text(s["cell"])));
						return std::nullopt;
					}
					if (!(*cellRef == c.home) && !backup && std::filesystem::exists(LayoutFile(*cellRef)) && !c.writtenLayouts.contains(cellRef->ToString())) {
						AbortTest(c, a_kind, std::format("{} has a setup file this run did not write", cellRef->ToString()));
						return std::nullopt;
					}
					home = *cellRef;
					if (!backup) {
						c.writtenLayouts.insert(cellRef->ToString());
					}
				}
				const auto path = backup ? BackupFile(home) : std::optional(LayoutFile(home));
				if (!path) {
					AbortTest(c, a_kind, "no path");
					return std::nullopt;
				}
				if (!a_kind.starts_with("delete")) {
					return WriteFixture(c, a_kind, *path, s.value("text", ""s));
				}
				std::error_code ec;
				std::filesystem::remove(*path, ec);
				logger::info("AutoTest: {} {}", a_kind, home::Store::PathText(*path));
				return std::nullopt;
			}
			if (a_kind == "writeLegacy") {
				// A layout of the plan's home in the run's legacy folder (where the player's setups lived under Data before,
				// DESIGN §6.6), written now: "text", or the newest entry of the layout's history ("from": "history").
				std::string text = s.value("text", ""s);
				if (s.value("from", ""s) == "history") {
					const auto newest = BackupFile(c.home);
					std::string error;
					const auto history = newest ? core::ReadTextFile(*newest, &error) : std::nullopt;
					if (!history) {
						AbortTest(c, a_kind, newest ? error : "the layout has no history to copy");
						return std::nullopt;
					}
					text = *history;
				}
				const auto name = core::LayoutFileName(c.home);
				const auto path = home::Store::LegacyDir() / "Layouts" / std::filesystem::path(std::u8string(name.begin(), name.end()));
				return WriteFixture(c, a_kind, path, std::move(text));
			}
			if (a_kind == "migrate") {
				// What a game start does first: bring the legacy files over (Store::MigrateLegacy). Re-enter to see it.
				home::Store::Get().MigrateLegacy();
				return std::nullopt;
			}
			if (a_kind == "expireHistory") {
				// What a game start does next: delete the history of files gone for more than 30 days (Store::ExpireRemovedHistory).
				home::Store::Get().ExpireRemovedHistory();
				return std::nullopt;
			}
			if (a_kind == "writePlayerFile") {
				// A file of the run's player data folder ("in": "player", the default) or of its legacy Data folder ("in":
				// "legacy"), by "path" relative to it: "text" written as is, or "delete": true removes it. Never outside the
				// run's folders (AutoTest.cpp redirects both).
				const bool legacy = s.value("in", "player"s) == "legacy";
				const auto path = UnderRoot(legacy ? home::Store::LegacyDir() : home::Store::PlayerDir(), s.value("path", ""s));
				if (!path) {
					AbortTest(c, a_kind, std::format("\"path\" is not a relative path: {}", Text(s.value("path", Json()))));
					return std::nullopt;
				}
				if (!s.value("delete", false)) {
					return WriteFixture(c, a_kind, *path, s.value("text", ""s));
				}
				std::error_code ec;
				std::filesystem::remove(*path, ec);
				logger::info("AutoTest: writePlayerFile deleted {}", home::Store::PathText(*path));
				return std::nullopt;
			}
			if (a_kind == "key") {
				// A key, mouse button or gamepad button (SKSE code "code") pressed ("down": true, the default) or let go,
				// through Dova Stash's own input sink as the game sends it (input::SendTestKey: a key binding's capture, the
				// page's held keys). The game and the quick-key hook never see it.
				const auto code = s.value("code", 0);
				if (!input::SendTestKey(code, s.value("down", true))) {
					AbortTest(c, a_kind, std::format("no device has key code {}", code));
				}
				return std::nullopt;
			}
			if (a_kind == "ownCell") {
				// Buying the home: the player joins the faction that owns the cell.
				auto* cell = PlayerCell();
				auto* owner = cell ? cell->GetOwner() : nullptr;
				if (auto* faction = owner ? owner->As<RE::TESFaction>() : nullptr; faction && player && !player->IsInFaction(faction)) {
					player->AddToFaction(faction, 0);
					logger::info("AutoTest: the player joined {} (owner of the cell)", Name(faction));
				} else if (owner && !owner->As<RE::TESFaction>()) {
					cell->SetOwner(RE::TESForm::LookupByID(game::kPlayerFactionID));
					logger::info("AutoTest: the cell's owner {} replaced by the player faction", Name(owner));
				}
				return std::nullopt;
			}
			c.Record(false, std::format("unknown action \"{}\"", a_kind));
			c.abortTest = true;
			return std::nullopt;
		}
	}

	std::string MessageBoxText()
	{
		auto* ui = RE::UI::GetSingleton();
		if (!ui || !ui->IsMenuOpen(RE::MessageBoxMenu::MENU_NAME)) {
			return {};
		}
		const auto menu = ui->GetMenu(RE::MessageBoxMenu::MENU_NAME);
		if (!menu || !menu->uiMovie) {
			return "(no movie)";
		}
		for (const auto* path : { "_root.MessageMenu.MessageText.text", "_root.MessageMenu.MessageText.htmlText", "_root.MessageText.text" }) {
			RE::GFxValue value;
			if (menu->uiMovie->GetVariable(&value, path) && value.IsString()) {
				return value.GetString();
			}
		}
		return "(text not found)";
	}

	bool IsLoadConfirmation(std::string_view a_text)
	{
		return a_text.find("Do you wish to continue loading this save?") != std::string_view::npos;
	}

	bool PressMessageBoxButton(std::int32_t a_index)
	{
		if (IsLoadConfirmation(MessageBoxText())) {
			return false;
		}
		auto*      ui = RE::UI::GetSingleton();
		const auto menu = ui && ui->IsMenuOpen(RE::MessageBoxMenu::MENU_NAME) ? ui->GetMenu(RE::MessageBoxMenu::MENU_NAME) : nullptr;
		if (!menu || !menu->fxDelegate || !menu->uiMovie) {
			return false;
		}
		// What the box's own button does: GameDelegate.call("buttonPress", [index]) (the first value is the response id).
		RE::GFxValue args[2];
		args[1].SetNumber(static_cast<double>(a_index));
		menu->fxDelegate->Callback(menu->uiMovie.get(), "buttonPress", args, 2);
		return true;
	}

	void Console(std::string_view a_command, RE::TESObjectREFR* a_target)
	{
		const auto factory = RE::IFormFactory::GetConcreteFormFactoryByType<RE::Script>();
		const auto script = factory ? factory->Create() : nullptr;
		if (!script) {
			logger::error("AutoTest: no script factory; cannot run \"{}\"", a_command);
			return;
		}
		logger::info("AutoTest: console: {}", a_command);
		script->SetCommand(a_command);
		script->CompileAndRun(a_target);
		delete script;
		logger::debug("AutoTest: console: {} returned", a_command);  // a hang inside the command leaves no such line
	}

	bool InCell(std::optional<RE::FormID> a_cell)
	{
		auto* ui = RE::UI::GetSingleton();
		auto* player = game::Player();
		auto* cell = player ? player->GetParentCell() : nullptr;
		if (!ui || !cell || ui->IsMenuOpen(RE::LoadingMenu::MENU_NAME) || ui->IsMenuOpen(RE::MainMenu::MENU_NAME) || !player->Get3D()) {
			return false;
		}
		if (a_cell && cell->GetFormID() != *a_cell) {
			return false;
		}
		return cell->IsAttached();
	}

	std::string CocTarget(const core::FormRef& a_cell)
	{
		auto*       form = game::LookupForm(a_cell);
		auto*       cell = form ? form->As<RE::TESObjectCELL>() : nullptr;
		const char* edid = cell ? cell->GetFormEditorID() : nullptr;
		return edid ? std::string(edid) : std::string{};
	}

	std::optional<Wait> RunStep(const Json& a_step, Context& a_ctx)
	{
		try {
			if (const auto it = a_step.find("do"); it != a_step.end()) {
				const auto kind = it->get<std::string>();
				a_ctx.actionMark = a_ctx.stepMark;
				auto wait = RunAction(kind, a_step, a_ctx);
				// Moves raise container-changed events that Dova Stash handles in later tasks (learning, items that come
				// back): let them run before the next step, as they would between two things a player does.
				static const std::set<std::string, std::less<>> kMoves{ "op", "additem", "additemMany", "removeitem", "store", "take", "consume",
					"sellConfirmed", "buyBack", "quickKey", "fill", "makeMaster", "useTemplate", "reset", "restore" };
				if (!wait && !a_ctx.abortTest && kMoves.contains(kind)) {
					const auto until = Clock::now() + std::chrono::milliseconds(static_cast<std::int64_t>(a_step.value("settle", 0.5) * 1000.0));
					return WaitFor("settle", 10.0, [until]() { return Clock::now() >= until; }, a_ctx, false);
				}
				return wait;
			}
			if (const auto it = a_step.find("check"); it != a_step.end()) {
				return RunCheck(it->get<std::string>(), a_step, a_ctx);
			}
			a_ctx.Record(false, "step without \"do\" or \"check\"", a_step.dump());
		} catch (const std::exception& e) {
			a_ctx.Record(false, std::format("step {} threw", a_step.dump()), e.what());
			a_ctx.abortTest = true;
		}
		return std::nullopt;
	}
}
