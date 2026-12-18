#include "UI/Panel/DisplaysModel.h"

#include "UI/Panel/ModelEvents.h"

#include "Events/EventSinks.h"
#include "Game/ArmorIndex.h"
#include "Game/FormUtil.h"
#include "Game/ItemAdapter.h"
#include "Home/Store.h"
#include "Icons/IconService.h"
#include "Settings.h"
#include "UI/DisplayMenu.h"
#include "UI/Labels.h"
#include "UI/Panel/Strings.h"

#include <mutex>

namespace dova::ui::panel
{
	namespace
	{
		constexpr std::int64_t kRefreshMs = 3000;
		constexpr std::size_t  kMaxNames = 4;  // item names in one cell before "+N"
		constexpr float        kAimReach = 250.0f;  // as the hotkey's (Controller kDisplayReach)

		std::int64_t NowMs()
		{
			return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
		}

		std::string Capitalize(std::string a_text)
		{
			if (!a_text.empty() && a_text[0] >= 'a' && a_text[0] <= 'z') {
				a_text[0] = static_cast<char>(a_text[0] - 'a' + 'A');
			}
			return a_text;
		}

		// "Rack", "Mannequin", "Plaque", "Display case", "Bookshelf"; a kind added later goes by its own name.
		std::string KindName(core::DisplayKind a_kind)
		{
			switch (a_kind) {
			case core::DisplayKind::Rack:
				return text::kDispKindRack;
			case core::DisplayKind::Mannequin:
				return text::kDispKindMannequin;
			case core::DisplayKind::Item:
				return text::kDispKindItem;
			case core::DisplayKind::Case:
				return text::kDispKindCase;
			case core::DisplayKind::Bookshelf:
				return text::kDispKindBookshelf;
			default:
				return Capitalize(std::string(core::DisplayKindName(a_kind)));
			}
		}

		// "racks", "display cases", "bookshelves"; a kind added later by English rules.
		std::string KindPlural(core::DisplayKind a_kind)
		{
			switch (a_kind) {
			case core::DisplayKind::Rack:
				return text::kDispKindRacks;
			case core::DisplayKind::Mannequin:
				return text::kDispKindMannequins;
			case core::DisplayKind::Item:
				return text::kDispKindPlaques;
			case core::DisplayKind::Case:
				return text::kDispKindCases;
			case core::DisplayKind::Bookshelf:
				return text::kDispKindBookshelves;
			default:
				break;
			}
			auto name = core::ToLower(KindName(a_kind));
			if (name.ends_with('f')) {
				name.pop_back();
				return name + "ves";
			}
			if (name.ends_with('s') || name.ends_with('x') || name.ends_with("ch") || name.ends_with("sh")) {
				return name + "es";
			}
			return name + "s";
		}

		std::string ObjectName(const RE::TESForm* a_form)
		{
			const char* name = a_form ? a_form->GetName() : nullptr;
			return name && *name ? std::string(name) : std::string{};
		}

		std::string FormName(const core::FormRef& a_form)
		{
			auto name = ObjectName(game::LookupForm(a_form));
			return name.empty() ? a_form.ToString() : name;
		}

		void AddUniqueName(std::vector<std::string>& a_out, std::string a_name)
		{
			if (!a_name.empty() && std::ranges::none_of(a_out, [&](const std::string& o) { return core::IEquals(o, a_name); })) {
				a_out.push_back(std::move(a_name));
			}
		}

		// "Ebony Cuirass, Ebony Boots +2".
		std::string Names(const std::vector<std::string>& a_names)
		{
			std::string out;
			for (std::size_t i = 0; i < a_names.size(); ++i) {
				if (i == kMaxNames) {
					out += std::format(" +{}", a_names.size() - i);
					break;
				}
				out += (i ? ", " : "") + a_names[i];
			}
			return out;
		}

		void Append(std::string& a_out, const std::string& a_part)
		{
			if (!a_part.empty()) {
				a_out += (a_out.empty() ? "" : "; ") + a_part;
			}
		}
	}

	DisplaysModel& DisplaysModel::Get()
	{
		static DisplaysModel model;
		return model;
	}

	std::shared_ptr<const DisplaysSnapshot> DisplaysModel::Snapshot() const
	{
		std::scoped_lock lock(_lock);
		return _snapshot;
	}

	void DisplaysModel::RequestRefresh(bool a_now, bool a_rescan)
	{
		if (a_rescan) {
			_rescan = true;
		}
		if (!a_now && Snapshot() && NowMs() - _lastMs.load() < kRefreshMs) {
			return;
		}
		if (_queued.exchange(true)) {
			return;
		}
		auto* tasks = SKSE::GetTaskInterface();
		if (!tasks) {
			_queued = false;
			return;
		}
		tasks->AddTask([this]() {
			_queued = false;
			Rebuild();
		});
	}

	void DisplaysModel::Post(std::function<void()> a_action)
	{
		auto* tasks = SKSE::GetTaskInterface();
		if (!tasks) {
			return;
		}
		tasks->AddTask([this, action = std::move(a_action)]() {
			if (action) {
				action();
			}
			Rebuild();
		});
	}

	void DisplaysModel::Rebuild()
	{
		_lastMs = NowMs();
		auto snap = std::make_shared<DisplaysSnapshot>();
		snap->serial = ++_serial;
		const auto publish = [&]() {
			{
				std::scoped_lock lock(_lock);
				_snapshot = std::move(snap);
			}
			NotifyRebuilt(Model::Displays);
		};

		auto* home = home::HomeRegistry::Get().Current();
		auto* player = game::Player();
		auto* here = player ? player->GetParentCell() : nullptr;
		if (!home || !here) {
			_scannedCells.clear();
			_found.clear();
			publish();
			return;
		}
		snap->inHome = true;
		snap->enabled = home->Enabled();
		snap->broken = home->layoutBroken;
		snap->multiCell = home->MultiCell();
		snap->cellId = home->cellId;
		snap->homeName = home->name;
		const auto sorting = Settings::GetSingleton().GetSorting();
		snap->globalFill = sorting.FillMode();
		snap->globalManualFill = sorting.ManualFill();
		if (home->layout) {
			snap->homeFill = home->layout->fillDisplays;
			snap->homeManualFill = home->layout->manualFill;
		}
		if (const auto* area = snap->multiCell ? home->HereArea() : nullptr) {
			snap->hereArea = area->name;
		}

		// Where to look: the player's cell, then the home's other cells that are loaded (attached). Scanned
		// again only when that changes or on Refresh.
		std::vector<RE::FormID> cells{ here->GetFormID() };
		for (const auto& area : home->areas) {
			if (area.id == 0 || area.id == here->GetFormID()) {
				continue;
			}
			const auto* cell = RE::TESForm::LookupByID<RE::TESObjectCELL>(area.id);
			if (cell && cell->IsAttached()) {
				cells.push_back(area.id);
			}
		}
		if (_rescan.exchange(false) || cells != _scannedCells) {
			_scannedCells = cells;
			_found.clear();
			_fits.clear();
			for (const auto id : cells) {
				for (auto& d : game::FindDisplays(RE::TESForm::LookupByID<RE::TESObjectCELL>(id))) {
					_found.push_back(std::move(d));
				}
			}
			logger::debug("Displays page: {} display(s) in {} loaded cell(s) of {}", _found.size(), cells.size(), home->name);
		}

		const auto*                             layout = home->layout ? &*home->layout : nullptr;
		std::shared_ptr<const game::ArmorIndex> index;  // only once a mannequin names a set (built lazily)
		std::set<core::FormRef>                 seen;
		// Where each named piece is (cards and search): the player first, then the home's loaded stash
		// containers. Read once per build, only when a piece isn't on its display.
		std::optional<std::map<core::FormRef, std::string>> whereIs;
		const auto                                          findItem = [&](const core::FormRef& a_form) -> const std::string* {
			if (!whereIs) {
				whereIs.emplace();
				const auto note = [&](RE::TESObjectREFR* a_holder, const std::string& a_name) {
					if (!a_holder) {
						return;
					}
					for (const auto& [object, entry] : a_holder->GetInventory()) {
						if (entry.first > 0) {
							if (auto f = game::ToFormRef(object)) {
								whereIs->try_emplace(std::move(*f), a_name);
							}
						}
					}
				};
				note(player, "on you");
				if (layout) {
					std::vector<core::FormRef> holders;
					if (layout->master) {
						holders.push_back(*layout->master);
					}
					for (const auto& c : layout->containers) {
						if (!c.ignored) {
							holders.push_back(c.ref);
						}
					}
					for (const auto& h : holders) {
						auto*       object = game::LookupRef(h);
						const auto* binding = layout->FindContainer(h);
						const auto  name = binding && !binding->label.empty() ? binding->label :
										object && object->GetDisplayFullName() ? std::string(object->GetDisplayFullName()) :
																					std::string("a container");
						note(object, name);
					}
				}
			}
			const auto it = whereIs->find(a_form);
			return it == whereIs->end() ? nullptr : &it->second;
					};

		const auto addRow = [&](const std::optional<game::FoundDisplay>& a_found, const core::FormRef& a_ref, RE::TESObjectREFR* a_object,
								const core::DisplayBinding* a_binding) {
			DisplayRow row;
			row.ref = a_ref;
			row.refText = a_ref.ToString();
			row.kind = a_found ? std::optional(a_found->kind) : a_binding ? a_binding->kind : std::nullopt;
			row.kindName = row.kind ? KindName(*row.kind) : std::string{};
			auto* lid = a_found && a_found->caseRef ? RE::TESForm::LookupByID<RE::TESObjectREFR>(a_found->caseRef) : nullptr;
			if (lid) {
				row.caseRef = game::ToFormRef(lid);
				row.caseName = game::DisplayName(lid, core::DisplayKind::Case);
				row.kindName = KindName(core::DisplayKind::Case);
			}
			if (a_found && a_found->plaqueRef) {
				row.plaqueRef = game::ToFormRef(RE::TESForm::LookupByID(a_found->plaqueRef));
			}
			if (a_found) {
				auto it = _fits.find(a_found->ref);
				if (it == _fits.end()) {
					it = _fits.emplace(a_found->ref, game::FitOf(*a_found)).first;
				}
				row.fit = it->second;
			} else if (row.kind) {
				row.fit = core::DisplayFit{ *row.kind, std::nullopt, true };  // not loaded here: what any display of its kind holds
			}
			row.loaded = a_found.has_value();
			row.here = row.loaded && a_object && a_object->GetParentCell() == here;
			row.available = row.loaded && game::DisplayAvailable(*a_found);
			if (snap->multiCell && a_object) {
				if (const auto* area = home::AreaOf(*home, a_object)) {
					row.area = area->name;
				}
			}
			row.name = a_binding && !a_binding->label.empty() ? a_binding->label :
			           row.caseRef                            ? row.caseName :
			           a_object                               ? game::DisplayName(a_object, row.kind) :
			                                                    std::string{};
			if (row.name.empty()) {
				row.name = row.refText;
			}
			row.listed = a_binding != nullptr;
			row.ignored = a_binding && a_binding->ignored;
			row.learned = a_binding && a_binding->IsLearned();
			row.putBack = row.learned && a_binding->putBack;
			// Bound to its own items (core::IsUniqueDisplay): from its scripts, or for an entry not loaded here (or declared
			// by `kind`) from the entry's items. Uniques only uses it without an entry (core::DisplayInUse).
			row.unique = a_found && a_found->script != "layout" ? a_found->unique :
			             a_binding && row.kind                  ? core::IsUniqueDisplay(*row.kind, a_binding->items.size()) :
			                                                      false;
			const auto fill = layout ? layout->FillDisplays(snap->globalFill) : snap->globalFill;
			const auto fillKind = row.kind ? core::FillKindOf(*row.kind, row.caseRef.has_value()) : core::DisplayKind::Item;
			row.used = core::DisplayInUse(fill, fillKind, row.unique, row.listed, row.ignored);
			row.autoUsed = core::DisplayAutoUsed(fill, fillKind, row.unique, row.listed);
			row.mannequin = row.kind == core::DisplayKind::Mannequin;

			// What it is made for (plaques, cases) or prefers (racks, mannequins): the entry's items win, as
			// when it is filled.
			std::optional<game::FoundDisplay> state = a_found;
			if (a_binding) {
				row.categories = a_binding->categories;
				row.only = a_binding->only && !a_binding->items.empty();
				row.hasSet = a_binding->set.has_value();
				row.set = a_binding->set;
				if (!a_binding->items.empty()) {
					if (state) {
						state->items.clear();
					}
					for (const auto& f : a_binding->items) {
						AddUniqueName(row.madeFor, FormName(f));
						if (auto* form = state ? game::LookupForm(f) : nullptr; form && form->As<RE::TESBoundObject>()) {
							state->items.push_back(form->As<RE::TESBoundObject>());
						}
					}
				}
			}
			if (row.madeFor.empty() && a_found) {
				for (const auto* item : a_found->items) {
					AddUniqueName(row.madeFor, ObjectName(item));
				}
			}
			if (row.mannequin && a_binding) {
				if (const auto* outfit = core::WornOutfit(*a_binding, home::Store::Get().Outfits())) {
					row.outfitId = outfit->id;
					row.outfitName = outfit->name;
				}
			}
			if (row.mannequin) {
				if (row.hasSet) {
					if (!index) {
						index = game::GetArmorIndex();
					}
					row.setName = game::SetName(*index, *a_binding->set);
				} else {
					row.setName = text::kAuto;
				}
			}
			for (const auto& p : row.categories) {
				row.categoriesText += (row.categoriesText.empty() ? "" : ", ") + PatternShortLabel(p);
			}

			// What it takes, in one line.
			const auto madeFor = Names(row.madeFor);
			const auto preferred = row.madeFor.empty() ? std::string{} : std::vformat(row.only ? text::kDispOnly : text::kDispPrefers, std::make_format_args(madeFor));
			switch (row.kind.value_or(core::DisplayKind::Item)) {
			case core::DisplayKind::Rack:
				Append(row.takesText, row.categoriesText.empty() ? std::string(text::kDispAnyWeapon) : row.categoriesText);
				Append(row.takesText, preferred);
				break;
			case core::DisplayKind::Mannequin:
				Append(row.takesText, row.hasSet ? std::format(text::kDispSet, row.setName) : row.categoriesText.empty() ? std::string(text::kDispAnyArmor) : row.categoriesText);
				if (!row.hasSet) {
					Append(row.takesText, preferred);
				}
				break;
			case core::DisplayKind::Item:
			case core::DisplayKind::Case:
				Append(row.takesText, Names(row.madeFor));
				break;
			default:
				Append(row.takesText, row.categoriesText);
				Append(row.takesText, Names(row.madeFor));
				break;
			}

			// What it holds now.
			std::vector<core::FormRef> heldForms;
			if (state) {
				row.full = game::DisplayFullFor(*state, a_binding);
				std::vector<std::string> holds;
				std::vector<std::string> categories;
				std::vector<core::IconRef> itemIcons;
				const auto&              engine = home::Store::Get().Categories();
				auto held = game::DisplayHolds(*state);
				// Item plaques have no inventory. The script reports placement of its own item, even
				// when the layout names a different target.
				if (state->kind == core::DisplayKind::Item && state->placed.value_or(false) && a_found->items.size() == 1) {
					held = a_found->items;
				}
				if (state->kind == core::DisplayKind::Rack && row.full) {
					if (auto* weapon = game::RackHolds(*state)) {
						held.push_back(weapon);
					}
				}
				for (auto* item : held) {
					if (auto f = game::ToFormRef(item)) {
						heldForms.push_back(std::move(*f));
					}
					if (auto name = ObjectName(item); !name.empty()) {
						holds.push_back(std::move(name));
						core::ItemInfo info;
						const bool     known = item && game::FillBaseInfo(info, item);
						auto           category = known ? engine.Classify(info) : std::nullopt;
						categories.push_back(category.value_or(""));
						itemIcons.push_back(known ? icons::ForInventoryItem(info) : core::IconRef{});
					}
				}
				// Custom: a worn piece the mannequin's set or own outfit would not put on (Redress would take it off).
				if (row.mannequin && a_binding && !a_binding->ignored && (a_binding->set || core::HasOwnOutfit(*a_binding))) {
					std::optional<std::size_t> wantSet;
					if (a_binding->set) {
						if (!index) {
							index = game::GetArmorIndex();
						}
						wantSet = game::SetOf(*index, *a_binding->set);
					}
					row.custom = std::ranges::any_of(held, [&](RE::TESBoundObject* a_item) {
						const auto form = game::ToFormRef(a_item);
						if (!form) {
							return false;
						}
						return a_binding->set ? (!wantSet || game::SetOf(*index, *form) != wantSet) :
						                        std::ranges::find(a_binding->items, *form) == a_binding->items.end();
					});
				}
				if (!holds.empty()) {
					row.holdsText = Names(holds);
					row.holdsNames = holds;
					row.holdsCategories = std::move(categories);
					row.holdsIcons = std::move(itemIcons);
				} else if (row.full) {
					// A layout preference alone can't identify what a full plaque or rack actually holds.
					row.holdsText = text::kDispFull;
				} else {
					row.holdsText = text::kDispEmpty;
				}
				row.empty = holds.empty() && !row.full;

				// Piece by piece: what it learned, else a mannequin's own or saved outfit.
				const bool ownOutfit = !row.learned && row.mannequin && a_binding && core::HasOwnOutfit(*a_binding);
				const auto* listed = row.learned ? &*a_binding->learned : ownOutfit ? &a_binding->items : nullptr;
				const auto describePieces = [&](const std::vector<core::FormRef>& forms, std::vector<DisplayRow::Piece>& out) {
					for (const auto& f : forms) {
						DisplayRow::Piece piece;
						auto*             object = game::LookupForm(f);
						piece.name = object && object->GetName() && *object->GetName() ? object->GetName() : FormName(f);
						if (auto* bound = object ? object->As<RE::TESBoundObject>() : nullptr) {
							core::ItemInfo info;
							if (game::FillBaseInfo(info, bound)) {
								piece.icon = icons::ForInventoryItem(info);
							}
						}
						if (const auto it = std::ranges::find(heldForms, f); it != heldForms.end()) {
							piece.state = DisplayRow::Piece::State::On;
							heldForms.erase(it);
						} else if (const auto* where = object ? findItem(f) : nullptr) {
							piece.state = DisplayRow::Piece::State::Have;
							piece.where = *where;
						}
						out.push_back(std::move(piece));
					}
				};
				if (listed) {
					describePieces(*listed, row.pieces);
				}
				// A full rack or plaque with no identifiable contents can't say which item is on it.
				const bool unknown = (row.full && held.empty()) || (row.kind == core::DisplayKind::Item && !state->placed.has_value());
				if (row.available && !unknown && !ownOutfit && !state->items.empty()) {
					std::vector<core::FormRef> targets;
					for (const auto* item : state->items) {
						if (auto f = game::ToFormRef(item); f && (!listed || std::ranges::find(*listed, *f) == listed->end())) {
							targets.push_back(std::move(*f));
						}
					}
					describePieces(targets, row.targets);
				}
			}

			row.haystack = core::ToLower(std::format("{}\n{}\n{}\n{}\n{}\n{}\n{}", row.name, row.kindName, row.area, row.takesText, row.holdsText, row.refText, row.caseName));
			for (const auto& m : row.madeFor) {
				row.haystack += '\n' + core::ToLower(m);
			}
			seen.insert(a_ref);
			snap->rows.push_back(std::move(row));
		};

		for (const auto& cached : _found) {
			auto* object = RE::TESForm::LookupByID<RE::TESObjectREFR>(cached.ref);
			const auto ref = game::ToFormRef(object);
			if (!ref || seen.contains(*ref)) {
				continue;
			}
			auto d = cached;
			switch (d.kind) {
			case core::DisplayKind::Rack:
			case core::DisplayKind::Mannequin:
			case core::DisplayKind::Case:
				break;  // their state is read from the reference itself
			default:
				// A plaque's "placed" flag (and any later kind's state) lives in its script: read it again.
				if (auto fresh = game::InspectDisplay(object)) {
					d = std::move(*fresh);
				}
				break;
			}
			if (d.kind == core::DisplayKind::Case && layout) {
				// A container the layout uses for storage is a container, not a case.
				const auto* container = layout->FindContainer(*ref);
				if (layout->IsMaster(*ref) || (container && !container->ignored)) {
					continue;
				}
			}
			addRow(d, *ref, object, layout ? layout->FindDisplay(*ref) : nullptr);
		}
		// The layout's entries not found above: declared with `kind` (the scripts do not reveal them), or in an
		// area that is not loaded.
		if (layout) {
			for (const auto& b : layout->displays) {
				if (seen.contains(b.ref)) {
					continue;
				}
				auto*                             object = game::LookupRef(b.ref);
				const auto*                       cell = object ? object->GetParentCell() : nullptr;
				std::optional<game::FoundDisplay> d;
				if (b.kind && cell && std::ranges::find(cells, cell->GetFormID()) != cells.end()) {
					d = game::DeclaredDisplay(object, *b.kind);
				}
				addRow(d, b.ref, object, &b);
			}
		}

		// A shield plaque is one display: its slots' rows become one, where its first slot's row was. The slots as they
		// hang (weapon, shield, weapon); used when one slot is (the others follow it, game::PlaqueBinding); full when every
		// built slot is; what each holds, in that order.
		const auto mergePlaque = [&](std::vector<DisplayRow> a_slots) {
			const auto& keyRef = *a_slots.front().plaqueRef;
			auto*       keyObject = game::LookupRef(keyRef);
			const auto  keyId = keyObject ? keyObject->GetFormID() : 0;
			std::vector<game::FoundDisplay> found;
			for (const auto& d : _found) {
				if (keyId && d.plaqueRef == keyId) {
					found.push_back(d);
				}
			}
			std::vector<core::PlaqueSlot> order;
			for (const auto& r : a_slots) {
				auto* object = game::LookupRef(r.ref);
				order.push_back(core::PlaqueSlot{ object ? object->GetFormID() : 0, {}, r.fit && r.fit->rack ? *r.fit->rack : core::RackType::Any });
			}
			DisplayRow out;
			out.plaque = true;
			out.ref = keyRef;
			out.refText = keyRef.ToString();
			out.kind = core::DisplayKind::Rack;
			out.kindName = KindName(core::DisplayKind::Rack);
			out.name = game::PlaqueName(found, layout);
			const auto keyRow = std::ranges::find(a_slots, keyRef, &DisplayRow::ref);
			out.fit = keyRow != a_slots.end() ? keyRow->fit : a_slots.front().fit;
			out.area = a_slots.front().area;
			out.here = std::ranges::all_of(a_slots, &DisplayRow::here);
			out.loaded = std::ranges::all_of(a_slots, &DisplayRow::loaded);
			out.available = std::ranges::any_of(a_slots, &DisplayRow::available);
			out.listed = std::ranges::any_of(a_slots, &DisplayRow::listed);
			const bool anyListedActive = std::ranges::any_of(a_slots, [](const DisplayRow& r) { return r.listed && !r.ignored; });
			const bool plaqueOff = out.listed && !anyListedActive;
			out.used = !plaqueOff && std::ranges::any_of(a_slots, &DisplayRow::used);
			out.autoUsed = !out.listed && std::ranges::any_of(a_slots, &DisplayRow::autoUsed);
			out.ignored = plaqueOff;
			out.full = out.available && std::ranges::all_of(a_slots, [](const DisplayRow& r) { return !r.available || r.full; });
			out.empty = std::ranges::all_of(a_slots, &DisplayRow::empty);
			bool shield = false;
			std::vector<core::DisplayFit> fits;
			std::vector<std::string>      holds;
			for (const auto i : core::PlaqueOrder(order)) {
				auto& r = a_slots[i];
				out.slots.push_back(r.ref);
				shield = shield || order[i].rack == core::RackType::Shield;
				if (r.fit) {
					fits.push_back(*r.fit);
				}
				// Its category set: every slot's, an unlisted slot taking the plaque's (it follows it).
				if (r.used) {
					for (const auto& p : r.categories) {
						if (std::ranges::none_of(out.categories, [&](const std::string& o) { return core::IEquals(o, p); })) {
							out.categories.push_back(p);
						}
					}
				}
				for (auto& m : r.madeFor) {
					AddUniqueName(out.madeFor, std::move(m));
				}
				out.only = out.only || r.only;
				holds.insert(holds.end(), r.holdsNames.begin(), r.holdsNames.end());
				out.holdsCategories.insert(out.holdsCategories.end(), r.holdsCategories.begin(), r.holdsCategories.end());
				out.holdsIcons.insert(out.holdsIcons.end(), r.holdsIcons.begin(), r.holdsIcons.end());
				out.learned = out.learned || r.learned;
				out.putBack = out.putBack || r.putBack;
				out.pieces.insert(out.pieces.end(), r.pieces.begin(), r.pieces.end());
				out.targets.insert(out.targets.end(), r.targets.begin(), r.targets.end());
			}
			for (const auto& p : out.categories) {
				out.categoriesText += (out.categoriesText.empty() ? "" : ", ") + PatternShortLabel(p);
			}
			Append(out.takesText, out.categoriesText.empty() ? std::string(shield ? text::kDispAnyWeaponOrShield : text::kDispAnyWeapon) : out.categoriesText);
			if (!out.madeFor.empty()) {
				const auto madeFor = Names(out.madeFor);
				Append(out.takesText, std::vformat(out.only ? text::kDispOnly : text::kDispPrefers, std::make_format_args(madeFor)));
			}
			out.holdsText = !holds.empty() ? Names(holds) : out.full ? std::string(text::kDispFull) : std::string(text::kDispEmpty);
			out.holdsNames = std::move(holds);
			for (const auto& p : DisplayCategoryChoices(fits)) {
				out.choices.push_back(DisplayChoice{ p, PatternLabel(p) });
			}
			out.haystack = core::ToLower(std::format("{}\n{}\n{}\n{}\n{}\n{}", out.name, out.kindName, out.area, out.takesText, out.holdsText, out.refText));
			for (const auto& r : a_slots) {
				out.haystack += "\n" + core::ToLower(r.name) + "\n" + r.refText;
			}
			logger::trace("Displays page: shield plaque {} of {} slots ({})", out.refText, a_slots.size(), out.used ? "used" : "not used");
			return out;
		};

		{
			std::vector<DisplayRow> rows;
			std::set<core::FormRef> merged;
			for (auto& row : snap->rows) {
				if (!row.plaqueRef) {
					rows.push_back(std::move(row));
				} else if (merged.insert(*row.plaqueRef).second) {
					std::vector<DisplayRow> slotRows;
					for (auto& other : snap->rows) {
						if (other.plaqueRef == row.plaqueRef) {
							slotRows.push_back(other);
						}
					}
					rows.push_back(mergePlaque(std::move(slotRows)));
				}
			}
			snap->rows = std::move(rows);
		}

		// The display the player looks at: resolved like the hotkey's target (DisplayAt reads scripts, so only when the
		// crosshair target changes); with nothing in the crosshair, an unnamed mannequin in view.
		const auto handle = events::CrosshairTarget();
		if (handle != _aimedHandle || !handle) {
			_aimedHandle = handle;
			_aimed.reset();
			auto  hold = game::RefFromHandle(handle);
			auto* target = hold.get();
			if (!target && here) {
				target = game::DisplayInView(here, kAimReach);
			}
			if (target && target->GetParentCell() == here) {
				if (const auto found = game::DisplayAt(target)) {
					// A shield plaque's slot: the plaque's row (its key).
					_aimed = game::ToFormRef(RE::TESForm::LookupByID<RE::TESObjectREFR>(found->plaqueRef ? found->plaqueRef : found->ref));
				}
			}
		}
		if (_aimed) {
			if (const auto it = std::ranges::find(snap->rows, *_aimed, &DisplayRow::ref); it != snap->rows.end()) {
				snap->aimedRow = static_cast<std::size_t>(it - snap->rows.begin());
			}
		}

		// A display case's slots count as one display case: the page lists the case, and its switch fills them.
		std::map<core::DisplayKind, DisplayKindInfo> kinds;
		std::set<core::FormRef>                      cases;
		std::set<core::FormRef>                      unlistedCases;
		for (const auto& row : snap->rows) {
			if (!row.kind) {
				continue;
			}
			const auto kind = core::FillKindOf(*row.kind, row.caseRef.has_value());
			auto&      info = kinds[kind];
			info.kind = kind;
			if (!row.caseRef || cases.insert(*row.caseRef).second) {
				++info.total;
			}
			if (!row.listed && !row.autoUsed && row.loaded) {  // Use all leaves out what Uniques only uses already
				if (!row.caseRef || unlistedCases.insert(*row.caseRef).second) {
					++info.unlisted;
				}
				if (row.slots.empty()) {
					info.unlistedRefs.push_back(row.ref);
				} else {
					info.unlistedRefs.insert(info.unlistedRefs.end(), row.slots.begin(), row.slots.end());  // a plaque: every slot
				}
			}
			if (row.ignored) {
				++info.ignored;
			}
		}
		for (auto& [kind, info] : kinds) {
			info.name = KindName(kind);
			info.plural = KindPlural(kind);
			snap->kinds.push_back(std::move(info));
		}
		for (const auto& row : snap->rows) {
			if (!row.fit || snap->choices.contains(*row.fit)) {
				continue;
			}
			std::vector<DisplayChoice> choices;
			for (const auto& p : DisplayCategoryChoices(*row.fit)) {
				choices.push_back(DisplayChoice{ p, PatternLabel(p) });
			}
			if (!choices.empty()) {
				snap->choices.emplace(*row.fit, std::move(choices));
			}
		}
		// The saved outfits (core/Outfit.h), for the mannequin card's outfit picker.
		{
			const auto& store = home::Store::Get();
			for (const auto& o : store.Outfits().outfits) {
				DisplaysSnapshot::OutfitRow out{ o.id, o.name, {}, o.unparsedPieces.size() };
				for (const auto& p : o.pieces) {
					if (game::LookupForm(p)) {
						out.pieces.push_back(FormName(p));
					} else {
						++out.missing;  // its plugin is not loaded: kept, skipped
					}
				}
				snap->outfits.push_back(std::move(out));
			}
			if (store.OutfitFileState() != home::Store::FiltersState::Ok) {
				snap->outfitsProblem = store.OutfitFileState() == home::Store::FiltersState::Broken ? "broken" : "missing";
				snap->outfitsBackup = store.OutfitsBackupDate();
			}
		}
		publish();
	}
}
