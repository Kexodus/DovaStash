#include "dova/core/CategoryIssues.h"
#include "Controller.h"

#include "Events/EventSinks.h"
#include "Game/ArmorIndex.h"
#include "Game/Displays.h"
#include "Game/Eligibility.h"
#include "Game/FormUtil.h"
#include "Game/ItemAdapter.h"
#include "Game/ItemMover.h"
#include "Home/Store.h"
#include "Home/TemplateDisplays.h"
#include "Hooks/RefNames.h"
#include "Input/InputHandler.h"
#include "Integrations/QuickLoot.h"
#include "Log.h"
#include "Settings.h"
#include "Timer.h"
#include "Sort/DisplayFiller.h"
#include "Sort/DisplayWatch.h"
#include "Sort/HomeStock.h"
#include "Sort/SellChest.h"
#include "Sort/CraftingStorage.h"
#include "UI/Labels.h"
#include "UI/Prisma/PrismaHost.h"
#include "UI/Prisma/PrismaStashUI.h"
#include "UI/MessageBox.h"

#include <thread>

namespace dova
{
	namespace
	{
		// How far in front of the player a display or auto-load door looked at counts when the crosshair names nothing
		// (~3.5 m for displays; ~5 m for auto-load exterior portals whose marker sits back in the passage).
		constexpr float kDisplayReach = 250.0f;
		constexpr float kDoorReach = 384.0f;

		std::string DisplayName(RE::TESObjectREFR* a_ref, core::DisplayKind a_kind)
		{
			return game::DisplayName(a_ref, a_kind);
		}

		// A shield plaque's category set (DESIGN §8.4): every pattern of its slots' entries in use (an unlisted slot: the
		// entry it follows, game::PlaqueBinding), in order, once.
		std::vector<std::string> PlaqueCategories(std::span<const game::FoundDisplay> a_slots, const core::Layout& a_layout)
		{
			std::vector<std::string> out;
			const auto*              follow = game::PlaqueBinding(a_slots, a_layout);
			for (const auto& d : a_slots) {
				const auto  ref = game::ToFormRef(RE::TESForm::LookupByID(d.ref));
				const auto* binding = ref ? a_layout.FindDisplay(*ref) : nullptr;
				if (!binding) {
					binding = follow;
				}
				if (!binding || binding->ignored) {
					continue;
				}
				for (const auto& p : binding->categories) {
					if (std::ranges::none_of(out, [&](const std::string& o) { return core::IEquals(o, p); })) {
						out.push_back(p);
					}
				}
			}
			return out;
		}

		// The category picker's applied draft (ChangeCategories, ChangeDisplayCategories): `a_remove` out of `a_patterns`,
		// then `a_add` in (each once), matched case-insensitively. True when the list changed.
		bool EditPatterns(std::vector<std::string>& a_patterns, std::span<const std::string> a_add, std::span<const std::string> a_remove)
		{
			bool changed = false;
			for (const auto& p : a_remove) {
				changed = std::erase_if(a_patterns, [&](const std::string& o) { return core::IEquals(o, p); }) > 0 || changed;
			}
			for (const auto& p : a_add) {
				if (!p.empty() && std::ranges::none_of(a_patterns, [&](const std::string& o) { return core::IEquals(o, p); })) {
					a_patterns.push_back(p);
					changed = true;
				}
			}
			return changed;
		}

		std::string JoinPatterns(std::span<const std::string> a_patterns)
		{
			std::string out;
			for (const auto& p : a_patterns) {
				out += (out.empty() ? "" : ", ") + p;
			}
			return out.empty() ? "nothing"s : out;
		}

		home::HomeRegistry& Registry()
		{
			return home::HomeRegistry::Get();
		}

		RE::TESObjectCELL* PlayerCell()
		{
			auto* player = game::Player();
			return player ? player->GetParentCell() : nullptr;
		}

		std::string_view LearnResultName(core::LearnResult a_result)
		{
			switch (a_result) {
			case core::LearnResult::Recorded:
				return "recorded";
			case core::LearnResult::Updated:
				return "updated";
			case core::LearnResult::Unchanged:
				return "unchanged";
			case core::LearnResult::Removed:
				return "removed (container is the natural destination)";
			case core::LearnResult::RejectedMaster:
				return "ignored (master)";
			case core::LearnResult::RejectedIgnored:
				return "ignored (container is ignored)";
			case core::LearnResult::RejectedItem:
				return "ignored (quest/non-playable item)";
			default:
				return "?";
			}
		}

		// Runs `a_fn` on the main thread after `a_delay` (the SKSE task queue drains in one frame, so a
		// delay needs a helper thread).
		void Later(std::chrono::milliseconds a_delay, std::function<void()> a_fn)
		{
			timer::After(a_delay, std::move(a_fn));
		}

		// A chest can still be playing Close when the menu has gone, or Open before the menu is
		// visible. A clamped sequence at its last key is a resting pose, not a pending animation.
		bool LidMoving(RE::TESObjectREFR* a_ref, const char* a_sequence)
		{
			const auto* base = a_ref->GetBaseObject();
			if (!base || !base->Is(RE::FormType::Container)) {
				return false;
			}
			const auto* seq = a_ref->GetSequence(a_sequence);
			return seq && !seq->Inactive() && seq->lastScaledTime < seq->endKeyTime;
		}

		// "activate player" on `a_target`, as typed in the console (RE::Script, as ConsoleUtil does): the path that
		// opens a container even when the game would drop an ActivateRef from a task.
		void ConsoleActivate(RE::TESObjectREFR* a_target)
		{
			const auto factory = RE::IFormFactory::GetConcreteFormFactoryByType<RE::Script>();
			auto*      script = factory ? factory->Create() : nullptr;
			if (!script || !a_target) {
				return;
			}
			script->SetCommand("activate player");
			script->CompileAndRun(a_target);
			delete script;
		}

		// Writes what each used item plaque and display case is made for (its script's items) into its layout
		// entry, so the layout shows and keeps exactly what goes on it, and reports the template's display items
		// that don't exist in this load order (DESIGN §8.4; home::RecordDisplayItems). True if any changed.
		bool RecordDisplayItems(core::Layout& a_layout)
		{
			return home::RecordDisplayItems(a_layout);
		}

		// Without the GetDisplayFullName detour (VR), the layout's names (DESIGN §6.4) are put on their references
		// whenever the home loads, as a cache: nothing marks them for the save, and the layout stays the source. Only
		// where the name differs exactly (case counts); a reference not in memory (another area's) is named when its cell
		// loads. With the detour this does nothing: hooks::refnames shows them.
		void ApplyNames(const core::Layout& a_layout)
		{
			if (hooks::refnames::Hooked()) {
				return;
			}
			for (const auto& [container, name] : a_layout.names) {
				auto* ref = game::LookupRef(container);
				if (!ref || game::SavedRefName(ref) == name) {
					continue;
				}
				const auto shown = game::SetRefName(ref, name);
				logger::debug("{}: name \"{}\" put on it from the layout{}", game::Describe(ref), name,
					shown == name ? "" : std::format(" (the game shows \"{}\")", shown));
			}
		}

		// Names given before names lived in the layout (DESIGN §6.4): a container, master, area master or display of
		// the home that the layout does not name yet but that carries a player-set name in the save (not a quest
		// alias's, not its base object's) is named so in the layout. The save's copy is left alone (only a rename or
		// Restore name takes it off). True if any was taken in.
		bool ImportSavedNames(core::Layout& a_layout)
		{
			std::vector<core::FormRef> refs;
			if (a_layout.master) {
				refs.push_back(*a_layout.master);
			}
			for (const auto& c : a_layout.cells) {
				if (c.master) {
					refs.push_back(*c.master);
				}
			}
			for (const auto& c : a_layout.containers) {
				refs.push_back(c.ref);
			}
			for (const auto& d : a_layout.displays) {
				refs.push_back(d.ref);
			}
			bool changed = false;
			for (const auto& r : refs) {
				if (a_layout.names.contains(r)) {
					continue;
				}
				auto*      ref = game::LookupRef(r);
				const auto saved = ref ? game::SavedRefName(ref) : std::string{};
				if (saved.empty() || saved == game::BaseName(ref)) {
					continue;
				}
				a_layout.names.emplace(r, saved);
				logger::debug("{}: name \"{}\" from the save taken into the layout", game::Describe(ref), saved);
				changed = true;
			}
			return changed;
		}

		std::string Trim(std::string_view a_text)
		{
			const auto first = a_text.find_first_not_of(" \t\r\n");
			if (first == std::string_view::npos) {
				return {};
			}
			const auto last = a_text.find_last_not_of(" \t\r\n");
			return std::string(a_text.substr(first, last - first + 1));
		}

		// Trims and de-duplicates entries, clamps quotas, drops selector-less quotas, then round-trips the
		// result through the JSON schema so what we keep in memory is exactly what loads next time.
		std::optional<core::KeepConfig> NormalizeKeep(core::KeepConfig a_keep, core::Diagnostics& a_diags)
		{
			auto keep = std::move(a_keep);
			auto clean = [](std::vector<std::string>& a_list) {
				std::vector<std::string> out;
				for (auto& entry : a_list) {
					auto text = Trim(entry);
					if (!text.empty() && std::ranges::none_of(out, [&](const std::string& e) { return core::IEquals(e, text); })) {
						out.push_back(std::move(text));
					}
				}
				a_list = std::move(out);
			};
			clean(keep.always);
			clean(keep.never);
			for (auto& q : keep.quotas) {
				if (q.category) {
					*q.category = Trim(*q.category);
					if (q.category->empty()) {
						q.category.reset();
					}
				}
				q.quota = std::max(q.quota, 0);
			}
			std::erase_if(keep.quotas, [](const core::QuotaRule& q) {
				return !q.category && (!q.keywordsAny || q.keywordsAny->empty()) && (!q.forms || q.forms->empty());
			});
			try {
				return core::ParseKeepConfig(nlohmann::json::parse(core::KeepConfigToJson(keep).dump()), "keep", a_diags);
			} catch (const std::exception& e) {
				logger::error("Keep rules: {}", e.what());
				return std::nullopt;
			}
		}

		// Text that can go into a JSON file: nlohmann::json refuses to write invalid UTF-8 (a name typed in
		// a legacy code page), which would fail the whole export.
		bool IsValidUtf8(std::string_view a_text)
		{
			for (std::size_t i = 0; i < a_text.size();) {
				const auto  c = static_cast<unsigned char>(a_text[i]);
				std::size_t n = c < 0x80 ? 1 : (c >> 5) == 0x6 ? 2 : (c >> 4) == 0xE ? 3 : (c >> 3) == 0x1E ? 4 : 0;
				if (n == 0 || (n == 2 && c < 0xC2) || i + n > a_text.size()) {
					return false;
				}
				for (std::size_t k = 1; k < n; ++k) {
					if ((static_cast<unsigned char>(a_text[i + k]) & 0xC0) != 0x80) {
						return false;
					}
				}
				i += n;
			}
			return true;
		}

		// The player character's name, the default author of an exported template.
		std::string PlayerName()
		{
			auto*       player = game::Player();
			const char* name = player ? player->GetName() : nullptr;
			std::string text = name ? Trim(name) : std::string{};
			return !text.empty() && IsValidUtf8(text) ? text : "Player"s;
		}

		// On entry remember the usable containers in this area. When applying a setup, also check the
		// other areas and report unavailable bindings, excluding containers just waiting for their area.
		int CheckSetupContainers(const home::Home& a_home, bool a_report = true)
		{
			const auto& layout = *a_home.layout;
			int         unavailable = 0;
			auto        check = [&](const core::FormRef& a_ref) {
				auto* ref = game::LookupRef(a_ref);
				if (!a_report && (!ref || !ref->GetParentCell() || ref->GetParentCell()->GetFormID() != a_home.cellId)) {
					return;  // on entry, record only the area the player can see
				}
				if (!ref && a_home.MultiCell() && game::FormIdOf(a_ref)) {
					// Its plugin is loaded, but the reference is not in memory: not persistent, in an area of the home
					// that is not loaded (a cellar seen from upstairs). It is there when the player is.
					logger::debug("Template container {} waits for its area: not in memory here", a_ref.ToString());
					return;
				}
				auto       reach = core::Reach::Here;
				const auto verdict = home::CheckHomeContainer(ref, a_home, &reach);
				if (verdict.ok) {
					Registry().RememberContainer(a_home, a_ref, ref);
					return;
				}
				if (!a_report) {
					return;
				}
				if (reach == core::Reach::Unreachable) {
					logger::debug("Template container {} waits for its area: {}", a_ref.ToString(), verdict.LogReason());
					return;
				}
				++unavailable;
				logger::warn("Template container {} unavailable: {}", a_ref.ToString(), verdict.LogReason());
			};
			if (layout.master) {
				check(*layout.master);
			}
			for (const auto& c : layout.containers) {
				if (!c.ignored) {  // ignored bindings (e.g. respawning barrels a template marks off-limits) never hold items
					check(c.ref);
				}
			}
			return unavailable;
		}

		// A toast's icon and outcome for a sort, fill or sale (docs/PRISMA-UI.md §4.3): failed, nothing moved (the icon
		// dimmed) or done.
		ui::Outcome OutcomeOf(const sort::Result& a_result)
		{
			return a_result.failed ? ui::Outcome::Failed : a_result.items > 0 ? ui::Outcome::Done : ui::Outcome::Nothing;
		}

		ui::Outcome OutcomeOf(const sort::selling::Result& a_result)
		{
			return a_result.failed ? ui::Outcome::Failed : a_result.done ? ui::Outcome::Done : ui::Outcome::Nothing;
		}

		ui::Notice NoticeOf(sort::Op a_op)
		{
			switch (a_op) {
			case sort::Op::Deposit:
				return ui::Notice::Deposit;
			case sort::Op::Retrieve:
				return ui::Notice::Retrieve;
			case sort::Op::Restock:
				return ui::Notice::Restock;
			default:
				return ui::Notice::Sort;  // Distribute, Sort all
			}
		}

		// A cell another home's template lists (DESIGN §6.7): where to set it up. The main cell by name when it has one
		// of its own ("Tundra Homestead Hall"), else "its main room" (Tundra's cellar and hall share the home's name).
		std::string PartOfText(const core::TemplateCandidate& a_whole)
		{
			auto*             form = a_whole.layout.cell ? game::LookupForm(*a_whole.layout.cell) : nullptr;
			auto*             cell = form ? form->As<RE::TESObjectCELL>() : nullptr;
			const std::string name = cell && cell->GetName() ? cell->GetName() : "";  // never the editor id
			const bool        named = !name.empty() && !core::IEquals(name, a_whole.layout.name);
			return std::format("Dova Stash: part of {}; set it up in {}", a_whole.layout.name, named ? name : "its main room"s);
		}

		// One wording whichever way the setup came (Use template, Re-apply, the first visit): "Dova Stash: X is set up",
		// then in one parenthetical the hotkey (`a_hotkey`, the first visit only) and the containers unavailable for now.
		std::string SetupEnabledText(const std::string& a_name, int a_unavailable, std::string_view a_hotkey = {})
		{
			std::string note;
			if (!a_hotkey.empty()) {
				note = std::format("press {}", a_hotkey);
			}
			if (a_unavailable > 0) {
				note += std::format("{}{} container{} unavailable for now", note.empty() ? "" : "; ", a_unavailable, a_unavailable == 1 ? "" : "s");
			}
			return note.empty() ? std::format("Dova Stash: {} is set up", a_name) : std::format("Dova Stash: {} is set up ({})", a_name, note);
		}
	}

	Controller& Controller::Get()
	{
		static Controller controller;
		return controller;
	}

	void Controller::Init()
	{
		home::Store::Get().Load();
		ui::PrismaStashUI::Get().Init();  // logs an error when Prisma UI is not installed
	}

	void Controller::ApplySettings(Settings::Values a_values)
	{
		const auto before = Settings::GetSingleton().Get();
		bool       saved = true;
		const auto changed = Settings::GetSingleton().Update(std::move(a_values), &saved);
		if (changed.empty()) {
			return;
		}
		if (!saved) {
			// Applied for this session, but a read-only or locked DovaStash.ini would lose it at the next start.
			Notify("Dova Stash: settings not saved (see DovaStash.log)", true);
		}
		const auto& now = Settings::GetSingleton();
		if (now.GetGeneral().logLevel != before.general.logLevel) {
			log::SetLevel(now.GetGeneral().logLevel);
		}
		if (now.GetSorting().craftingSupply != before.sorting.craftingSupply) {
			sort::crafting::ResolveMode("setting changed");  // the next station visit uses it
		}
		integrations::quickloot::Refresh();
		UI().OnHomeChanged();
		if (_activeWarning) {
			SyncHomeWarningBanner();
		}
	}

	ui::PrismaStashUI& Controller::UI()
	{
		return ui::PrismaStashUI::Get();
	}

	void Controller::Notify(ui::Notice a_icon, std::string_view a_message, ui::Outcome a_outcome)
	{
		logger::info("Notify: {}", a_message);  // AutoTest's notify check reads this line
		UI().Notify(a_message, a_icon, a_outcome);
	}

	void Controller::Notify(std::string_view a_message, bool a_failed)
	{
		Notify(a_failed ? ui::Notice::Warn : ui::Notice::Info, a_message, a_failed ? ui::Outcome::Failed : ui::Outcome::Done);
	}

	bool Controller::NeedsPrismaUI()
	{
		if (UI().Available()) {
			return false;
		}
		logger::debug("Hotkey: no Prisma UI");
		ui::ShowNotification(ui::kNeedsPrismaUI);
		return true;
	}

	void Controller::SaveEdit(home::Home& a_home, const core::FormRef& a_target, EditNotice a_notice, EditKind a_kind)
	{
		_editNotices[a_home.cell].insert_or_assign(std::pair{ a_target, a_kind }, std::move(a_notice));
		SaveLayout(a_home);
	}

	bool Controller::ConfirmSavedEdits(const core::FormRef& a_cell, const core::Layout& a_layout, bool a_retry)
	{
		const auto edits = _editNotices.extract(a_cell);
		if (edits.empty()) {
			return false;
		}
		bool confirmed = false;
		for (const auto& [target, notice] : edits.mapped()) {
			auto message = notice.message(a_layout);
			if (!message.empty()) {
				if (a_retry) {
					message += " (setup saved on retry)";
				}
				Notify(notice.icon, message);
				confirmed = true;
			}
		}
		return confirmed;
	}

	bool Controller::SaveLayout(home::Home& a_home)
	{
		const bool ok = Registry().Save(a_home);
		integrations::quickloot::Refresh();
		SyncHomeWarningBanner();
		return ok;
	}

	void Controller::SyncHomeWarningBanner()
	{
		if (!UI().Available()) {
			_activeWarning.reset();
			return;
		}
		auto* home = Registry().Current();
		if (!home || !home->layout || home->layoutBroken) {
			_activeWarning.reset();
			ui::prisma::Host::Get().SetBanner(std::nullopt);
			return;
		}
		auto&      store = home::Store::Get();
		const auto analysis = core::AnalyzeLayoutCategories(*home->layout, store.Categories(), store.DroppedCategories(), home->layout->basedOn.has_value());
		if (analysis.issues.empty()) {
			_activeWarning.reset();
			ui::prisma::Host::Get().SetBanner(std::nullopt);
			if (store.HasWarningAck(home->cell)) {
				store.ClearWarningAck(home->cell);
			}
			return;
		}
		if (store.IsWarningAcknowledged(home->cell, analysis.signature)) {
			_activeWarning.reset();
			ui::prisma::Host::Get().SetBanner(std::nullopt);
			return;
		}
		const auto     input = Settings::GetSingleton().GetInput();
		nlohmann::json lines = nlohmann::json::array();
		for (const auto& issue : analysis.issues) {
			lines.push_back(issue.message);
		}
		nlohmann::json banner{
			{ "signature", analysis.signature },
			{ "home", home->name },
			{ "lines", std::move(lines) },
			{ "hotkey", { { "code", input.hotkey }, { "name", input::KeyName(input.hotkey) } } },
			{ "gamepadHotkey", input.gamepadHotkey }
		};
		_activeWarning = ActiveWarning{ home->cell, analysis.signature };
		ui::prisma::Host::Get().SetBanner(std::move(banner));
	}

	bool Controller::TryAcknowledgeWarning()
	{
		if (!_activeWarning || !UI().Available()) {
			return false;
		}
		auto* home = Registry().Current();
		if (!home || home->cell != _activeWarning->cell) {
			_activeWarning.reset();
			ui::prisma::Host::Get().SetBanner(std::nullopt);
			return false;
		}
		home::Store::Get().AcknowledgeWarning(home->cell, _activeWarning->signature);
		logger::info("Warning acknowledged for {} ({})", home->name, _activeWarning->signature);
		_activeWarning.reset();
		ui::prisma::Host::Get().SetBanner(std::nullopt);
		return true;
	}

	std::string Controller::HotkeyName()
	{
		return input::KeyName(Settings::GetSingleton().GetInput().hotkey);
	}

	// --- triggers ------------------------------------------------------------------------------------

	void Controller::OnHotkey(RE::RefHandle a_crosshairTarget)
	{
		if (TryUndoLearn()) {
			return;  // within the undo window after a learn: the press means "undo" (DESIGN §8.6)
		}
		if (NeedsPrismaUI()) {
			return;  // every menu is on Prisma UI's page
		}
		if (TryAcknowledgeWarning()) {
			return;  // active HUD warning banner: the hotkey acknowledges and dismisses it
		}
		std::string reason;
		auto*       home = Registry().Current(&reason);
		if (!home) {
			// Just outside a home (its door, the next exterior cell): this area can become part of it (DESIGN §6.7).
			if (const auto offer = Registry().OfferArea()) {
				OpenAreaPrompt(*offer);
				return;
			}
			// Anywhere else the hotkey opens the global settings.
			logger::debug("Hotkey outside a home ({}): settings", reason);
			UI().OpenSettings();
			return;
		}
		auto* cell = PlayerCell();
		if (!home->layout && !home->layoutBroken && !home->backup) {
			// The cellar or gallery of a home that ships as one template (DESIGN §6.7): set up from its main cell, so
			// it joins that setup, rather than becoming a home of its own here.
			if (const auto* whole = home->PartOfTemplate()) {
				logger::debug("Hotkey in {}: part of the template {} ({})", home->name, whole->layout.name, whole->source);
				if (Registry().CanSetUpMainCell(*whole)) {
					UI().OpenPartOfPrompt(*home, whole->layout.name);  // the whole home set up from here
				} else {
					Notify(ui::Notice::Template, PartOfText(*whole));  // its main cell has a setup of its own: never replaced from here
				}
				return;
			}
		}

		auto  targetHold = game::RefFromHandle(a_crosshairTarget);  // keeps the ref alive for this call
		auto* target = targetHold.get();
		const bool targetHere = target && target->GetParentCell() == cell;
		if (targetHere) {
			if (OpenDisplayMenu(*home, target)) {
				return;
			}
			// A shelf or rack that opens a hidden chest stands for that chest.
			if (auto* behind = game::ContainerBehind(target); behind && behind != target) {
				logger::debug("Hotkey: {} opens {}", game::Describe(target), game::Describe(behind));
				target = behind;
			} else if (auto* shelf = game::BookshelfAt(target); shelf && shelf != target) {
				logger::debug("Hotkey: {} stands for the bookshelf {} (used for storage)", game::Describe(target), game::Describe(shelf));
				target = shelf;
			}
		}
		// A door of a set-up home: its card, to mark it to restock when used (DESIGN §8.7).
		if (targetHere && home->layout && !home->layoutBroken && game::IsDoor(target)) {
			logger::debug("Hotkey -> door card ({})", game::Describe(target));
			UI().OpenDoorMenu(*home, target);
			return;
		}
		// A container across the border of the next exterior cell counts when that cell is a loaded area of this
		// home (DESIGN §6.7); displays and fronts only in the player's own cell. A single-cell home: as before.
		const bool targetInHome = target && game::IsContainerRef(target) &&
		                          (targetHere || (home->MultiCell() && home::AreaOf(*home, target) && target->GetParentCell() && target->GetParentCell()->IsAttached()));
		if (target && !targetInHome) {
			target = nullptr;  // NPCs, items, containers elsewhere (doors without a setup): behave as if nothing was targeted
		}

		logger::debug("Hotkey in {} (layout: {}), target {}", home->name, home->layout ? "yes" : "no", target ? game::Describe(target) : "none"s);
		if (!target && cell && !events::CrosshairOverridden()) {
			// Nothing in the crosshair: an unnamed mannequin shows no prompt, so the crosshair never names it. The
			// display the player looks at, within reach, gets its menu instead of the master's. (Not while AutoTest
			// sets the crosshair: its "at nothing" means nothing, whatever the camera faces.)
			if (auto* seen = game::DisplayInView(cell, kDisplayReach)) {
				logger::debug("Hotkey: looking at {}", game::Describe(seen));
				if (OpenDisplayMenu(*home, seen)) {
					return;
				}
			}
			// Auto-load doors (cave/waterfall exits with kAutomatic) never raise a crosshair ref event: find a load door
			// right in front of the camera so it can still be marked for restocking (DESIGN §8.7).
			if (home->layout && !home->layoutBroken) {
				if (auto* seenDoor = game::DoorInView(cell, kDoorReach)) {
					logger::debug("Hotkey -> door card (in view: {})", game::Describe(seenDoor));
					UI().OpenDoorMenu(*home, seenDoor);
					return;
				}
			}
		}
		if (target) {
			const auto ref = game::ToFormRef(target);
			// The home's master, or an area's (cells[].master, DESIGN §6.7): both are inboxes, never a sorted container.
			if (home->layout && ref && home->layout->IsAnyMaster(*ref)) {
				logger::debug("Hotkey -> master menu{}", home->layout->IsMaster(*ref) ? "" : " (area master)");
				UI().OpenMasterMenu(*home, target);
				return;
			}
			const auto verdict = targetHere ? game::CheckContainer(target, cell) : home::CheckHomeContainer(target, *home);
			if (!verdict.ok) {
				logger::debug("Hotkey: {} refused: {}", game::Describe(target), verdict.LogReason());
				Notify(std::format("Dova Stash: can't use {} ({})", game::RefName(target), verdict.reason), true);
				return;
			}
			if (!verdict.warning.empty()) {
				if (log::FirstTime(std::format("warn:{:08X}", target->GetFormID()))) {
					logger::warn("{}: {}", game::Describe(target), verdict.warning);
				} else {
					logger::debug("{}: {}", game::Describe(target), verdict.warning);
				}
			}
			if (home->layoutBroken) {
				UI().OpenSetupRecovery(*home);
				return;
			}
			if (!home->layout) {
				logger::debug("Hotkey -> setup prompt");
				UI().OpenSetupPrompt(*home, target);
			} else {
				logger::debug("Hotkey -> container menu");
				UI().OpenContainerMenu(*home, target);
			}
			return;
		}

		if (home->layout) {
			// The chest that takes the leftovers from here: the home's master when reachable, else this area's master.
			UI().OpenMasterMenu(*home, home::CatchAllHere(*home));
			return;
		}
		if (home->layoutBroken) {
			UI().OpenSetupRecovery(*home);
			return;
		}
		if (home->BestTemplate() || home->backup || Registry().OfferArea()) {
			UI().OpenSetupPrompt(*home, nullptr);
			return;
		}
		Notify(ui::Notice::Home, std::format("Dova Stash: press {} at a container to set up {}", HotkeyName(), home->name));
	}

	void Controller::OnQuickKey(Settings::QuickVerb a_verb)
	{
		std::string reason;
		auto*       home = Registry().Current(&reason);
		if (!home || !home->layout || home->layoutBroken) {
			logger::debug("Quick key ignored: {}", !home ? reason : home->layoutBroken ? "setup file broken"s : "no setup here"s);
			return;
		}
		using Verb = Settings::QuickVerb;
		switch (a_verb) {
		case Verb::Deposit:
			logger::debug("Quick key -> Deposit in {}", home->name);
			RunOperation(home->cellId, sort::Op::Deposit);
			break;
		case Verb::SortAll:
			logger::debug("Quick key -> Sort all in {}", home->name);
			RunOperation(home->cellId, sort::Op::SortAll);
			break;
		case Verb::Restock:
			if (!sort::Restocks(*home)) {
				// As the home card's dimmed Restock (the user's ask, 2026-12-10): the chord lands on the keep rules' Restock
				// section, where a target is set up, and the line says why; without Prisma UI the line alone says where to go.
				logger::debug("Quick key -> Restock in {}: no restock targets, to the keep rules", home->name);
				if (UI().Available()) {
					UI().OpenManager(*home, "home", "keep");
				}
				Notify("Dova Stash: no restock targets here; set one up in Keep on player & restock", true);
				return;
			}
			logger::debug("Quick key -> Restock in {}", home->name);
			RunOperation(home->cellId, sort::Op::Restock);
			break;
		case Verb::Sell:
			logger::debug("Quick key -> Sell in {}", home->name);
			SellNow(home->cellId, std::nullopt);
			break;
		case Verb::OpenMaster:
			{
				// The area's own master where the player stands in an area that has one, else the home's.
				auto master = home->layout->master;
				auto* player = game::Player();
				if (const auto here = player && player->GetParentCell() ? game::ToFormRef(player->GetParentCell()) : std::nullopt) {
					for (const auto& area : home->layout->cells) {
						if (area.master && area.cell == *here) {
							master = area.master;
						}
					}
				}
				if (!master) {
					Notify("Dova Stash: no master container here", true);
					return;
				}
				logger::debug("Quick key -> Open master {} in {}", master->ToString(), home->name);
				Browse(home->cellId, *master);
			}
			break;
		}
	}

	void Controller::OpenManager(std::string_view a_tab, RE::RefHandle a_crosshairTarget)
	{
		auto* home = Registry().Current();
		if (!home || !home->layout || home->layoutBroken) {
			OnHotkey(a_crosshairTarget);  // nothing to manage here: what a tap does (settings, setup, recovery)
			return;
		}
		if (NeedsPrismaUI()) {
			return;
		}
		logger::debug("Manager -> {} in {}", a_tab.empty() ? "last tab"sv : a_tab, home->name);
		UI().OpenManager(*home, a_tab);
	}

	void Controller::OpenSearch()
	{
		if (NeedsPrismaUI()) {
			return;
		}
		auto* home = Registry().Current();
		const bool setUp = home && home->layout && !home->layoutBroken;
		logger::debug("Search -> {}", setUp ? home->name : "settings only"s);
		UI().OpenSearch(setUp ? home : nullptr);
	}

	void Controller::OpenAreaPrompt(const home::HomeRegistry::AreaOffer& a_offer)
	{
		logger::debug("Hotkey -> add {} to {}?", a_offer.cell.ToString(), a_offer.homeName);
		UI().OpenAreaPrompt(a_offer);
	}

	void Controller::AddArea(RE::FormID a_cellId, std::string a_label)
	{
		const auto offer = Registry().OfferArea();
		if (!offer || offer->cellId != a_cellId) {
			Notify("Dova Stash: this area can't be added now", true);
			return;
		}
		if (!Registry().AddArea(*offer, a_label)) {
			if (!home::Store::Get().LayoutPending(offer->home)) {
				Notify("Dova Stash: could not add this area (see DovaStash.log)", true);
				return;
			}
		} else {
			(void)Registry().CurrentIf(a_cellId);  // load the new area after the write
		}
		integrations::quickloot::Refresh();
		UI().OnHomeChanged();
		if (_activeWarning) {
			SyncHomeWarningBanner();
		}
	}

	void Controller::RenameArea(RE::FormID a_cellId, const core::FormRef& a_area, std::string a_label)
	{
		auto* home = Registry().CurrentIf(a_cellId);
		if (!home) {
			return;
		}
		if (home->layoutBroken) {
			Notify("Dova Stash: this home's setup file is broken (see DovaStash.log)", true);
			return;
		}
		if (!Registry().RenameArea(*home, a_area, a_label)) {
			if (!home::Store::Get().LayoutPending(home->cell)) {
				Notify("Dova Stash: could not rename that area (see DovaStash.log)", true);
				return;
			}
		}
		integrations::quickloot::Refresh();
		UI().OnHomeChanged();
		if (_activeWarning) {
			SyncHomeWarningBanner();
		}
	}

	void Controller::RemoveArea(RE::FormID a_cellId, const core::FormRef& a_area)
	{
		auto* home = Registry().CurrentIf(a_cellId);
		if (!home) {
			return;
		}
		if (home->layoutBroken) {
			Notify("Dova Stash: this home's setup file is broken (see DovaStash.log)", true);
			return;
		}
		if (!Registry().RemoveArea(*home, a_area)) {
			if (!home::Store::Get().LayoutPending(home->cell)) {
				Notify("Dova Stash: could not remove that area (see DovaStash.log)", true);
				return;
			}
		}
		// `home` may be loaded again from here on (the player's cell may have left the home): not used below.
		integrations::quickloot::Refresh();
		UI().OnHomeChanged();
		if (_activeWarning) {
			SyncHomeWarningBanner();
		}
	}

	bool Controller::OpenDisplayMenu(home::Home& a_home, RE::TESObjectREFR* a_target)
	{
		const auto found = game::DisplayAt(a_target);
		auto*      ref = found ? RE::TESForm::LookupByID<RE::TESObjectREFR>(found->ref) : nullptr;
		const auto display = game::ToFormRef(ref);
		if (!display) {
			return false;
		}
		if ((found->kind == core::DisplayKind::Case || found->kind == core::DisplayKind::Bookshelf) && a_home.layout) {
			// A container the layout uses for storage is a container, not a case or a bookshelf.
			const auto* binding = a_home.layout->FindContainer(*display);
			if (a_home.layout->IsAnyMaster(*display) || (binding && !binding->ignored)) {
				return false;
			}
		}
		if (a_home.layoutBroken) {
			Notify("Dova Stash: this home's setup file is broken (see DovaStash.log)", true);
			return true;
		}
		if (!a_home.layout) {
			// A template, a saved setup or an area to join is on offer: the same prompt as the hotkey at nothing.
			if (a_home.BestTemplate() || a_home.backup || Registry().OfferArea()) {
				UI().OpenSetupPrompt(a_home, nullptr);
				return true;
			}
			Notify(std::format("Dova Stash: set up {} first (press {} at a container)", a_home.name, HotkeyName()), true);
			return true;
		}
		// A shield plaque's slot: the card is the plaque's, one display (its key slot's ref stands for it).
		if (found->plaqueRef) {
			const auto slots = game::PlaqueSlots(*found);
			const auto key = game::ToFormRef(RE::TESForm::LookupByID(found->plaqueRef));
			if (slots.size() >= 2 && key) {
				ui::DisplayMenu menu;
				menu.cellId = a_home.cellId;
				menu.ref = *key;
				menu.name = game::PlaqueName(slots, &*a_home.layout);
				menu.kind = core::DisplayKind::Rack;
				menu.plaque = true;
				for (const auto& d : slots) {
					menu.fits.push_back(game::FitOf(d));
				}
				menu.fit = menu.fits.front();
				const auto fill = a_home.layout->FillDisplays(Settings::GetSingleton().GetSorting().FillMode());
				const bool anyListed = std::ranges::any_of(slots, [&](const game::FoundDisplay& d) {
					const auto sref = game::ToFormRef(RE::TESForm::LookupByID(d.ref));
					return sref && a_home.layout->FindDisplay(*sref) != nullptr;
				});
				menu.used = game::PlaqueBinding(slots, *a_home.layout) != nullptr ||
				            (!anyListed && core::DisplayInUse(fill, core::DisplayKind::Rack, false, false, false));
				menu.learned = std::ranges::any_of(slots, [&](const game::FoundDisplay& d) {
					const auto  slot = game::ToFormRef(RE::TESForm::LookupByID(d.ref));
					const auto* own = slot ? a_home.layout->FindDisplay(*slot) : nullptr;
					return own && own->IsLearned();
				});
				// Full when every built slot holds something (Fill now then has nothing to do).
				bool built = false;
				menu.full = true;
				for (const auto& d : slots) {
					if (game::DisplayAvailable(d)) {
						built = true;
						menu.full = menu.full && game::DisplayFull(d);
					}
				}
				menu.full = built && menu.full;
				menu.categories = PlaqueCategories(slots, *a_home.layout);
				logger::debug("Hotkey -> display menu: shield plaque {} ({} slots, {}, {})", game::Describe(ref), slots.size(), menu.used ? "used" : "not used",
					menu.full ? "full" : "not full");
				UI().OpenDisplayMenu(menu);
				return true;
			}
		}
		const auto*     binding = a_home.layout->FindDisplay(*display);
		ui::DisplayMenu menu;
		menu.cellId = a_home.cellId;
		menu.ref = *display;
		// A slot of a display case goes by the case: the player aimed at its glass lid (DisplayAt).
		auto* lid = found->caseRef ? RE::TESForm::LookupByID<RE::TESObjectREFR>(found->caseRef) : nullptr;
		menu.name = lid ? DisplayName(lid, core::DisplayKind::Case) : DisplayName(ref, found->kind);
		menu.kind = found->kind;
		menu.inCase = lid != nullptr;
		menu.fit = game::FitOf(*found);
		menu.unique = found->unique;
		menu.learned = binding && binding->IsLearned();
		// In use: its entry, or automatically when its switch is on (core::DisplayInUse).
		menu.used = core::DisplayInUse(a_home.layout->FillDisplays(Settings::GetSingleton().GetSorting().FillMode()), game::FillKindOf(*found),
			found->unique, binding != nullptr, binding && binding->ignored);
		menu.full = game::DisplayFullFor(*found, binding);  // a mannequin with a chosen set: while it can take more
		if (binding) {
			menu.categories = binding->categories;
		}
		logger::debug("Hotkey -> display menu: {} ({}, {}, {})", game::Describe(ref), core::DisplayKindName(found->kind), menu.used ? "used" : "not used",
			menu.full ? "full" : "empty");
		UI().OpenDisplayMenu(menu);
		return true;
	}

	void Controller::OnCellMaybeChanged(std::string_view a_source)
	{
		// Bisecting the hang at some cell changes (coc, doors): what Dova Stash does on a cell change, and how long it
		// took (debug). A line "Cell change (...): start" with no "done" after it names the culprit. One change queues
		// up to three calls (actor cell, cell loaded, load game): the player entering a cell (actor cell, also a coc
		// into the same cell) always runs; the others skip a cell already handled attached a moment ago (trace), and
		// an interior not attached yet is handled again once it has loaded.
		auto*      startCell = PlayerCell();
		const auto started = std::chrono::steady_clock::now();
		const auto cellId = startCell ? startCell->GetFormID() : 0;
		const auto where = startCell ? game::Describe(startCell) : "no cell"s;
		if (a_source != "actor cell"sv && cellId != 0 && cellId == _cellHandled && started - _cellHandledAt < std::chrono::seconds(5)) {
			logger::trace("Cell change ({}): {} already handled", a_source, where);
			return;
		}
		const bool attached = startCell && (!startCell->IsInteriorCell() || startCell->IsAttached());
		_cellHandled = attached ? cellId : 0;
		_cellHandledAt = started;
		logger::debug("Cell change ({}): start in {}", a_source, where);
		struct Done
		{
			std::chrono::steady_clock::time_point started;
			std::string_view                      source;
			std::string                           where;
			~Done()
			{
				logger::debug("Cell change ({}): done in {} after {:.1f} ms", source, where,
					std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started).count());
			}
		} done{ started, a_source, where };
		UI().OnHomeChanged();
		display::watch::OnCell(a_source);  // what the displays hold, read again for this cell (hand-placed displays)
		auto* home = Registry().Current();
		CheckDeparture(startCell, attached);
		if (home && home->layout && !home->layoutBroken && RecordDisplayItems(*home->layout)) {
			SaveLayout(*home);
		}
		if (home && home->layout && !home->layoutBroken) {
			if (ImportSavedNames(*home->layout)) {
				SaveLayout(*home);
			}
			ApplyNames(*home->layout);
			if (attached) {
				CheckSetupContainers(*home, false);
			}
			sort::selling::CheckTimed("came home");  // timed selling, when it is on (DESIGN §8.8)
			// A filter's icon (overlay, QuickLoot, the page) is what most of its items wear: worked out on arrival too,
			// not only when a menu opens, so the world shows them from the first look (DESIGN §7.3).
			if (attached && sort::RefreshFilterIcons(home)) {
				ui::prisma::Host::Get().IconsChanged();
			}
		}
		SyncHomeWarningBanner();
		if (!home || home->layout || home->layoutBroken) {
			return;
		}
		if (home->backup) {
			// The player reset this home (DESIGN §6.6: a setup file is never lost any other way): it stays reset. No notice
			// and no template enabled on its own; the hotkey's setup card offers Restore last setup.
			if (Registry().MarkNotified(home->cellId)) {
				logger::debug("{}: reset; its last setup ({}) can be restored from the setup card", home->name, home->backup->date);
			}
			return;
		}
		const auto* best = home->BestTemplate();
		if (!best) {
			if (const auto* whole = home->PartOfTemplate(); whole && Registry().MarkNotified(home->cellId)) {
				logger::debug("{}: part of the template {} ({}); set up from its main cell", home->name, whole->layout.name, whole->source);
				Notify(ui::Notice::Template, PartOfText(*whole));
			}
			return;
		}
		// The auto-enable guard (DESIGN §9.1) looks at the template's references, so it waits for them: an interior
		// cell that is not attached yet comes back here with TESCellFullyLoadedEvent.
		const auto* fit = Registry().BestTemplateFit(*home);
		if (!fit && !home->extra) {
			auto* cell = game::Player() ? game::Player()->GetParentCell() : nullptr;
			if (cell && cell->IsInteriorCell() && !cell->IsAttached()) {
				return;
			}
		}
		if (!Registry().MarkNotified(home->cellId)) {
			return;
		}
		const auto name = best->layout.name;
		if (fit && !fit->fits) {
			// Another mod seems to have rebuilt the home: offer the template, never enable it on its own.
			Notify(ui::Notice::Template, std::format("Dova Stash: {} setup may not fit (press {})", name, HotkeyName()));
			return;
		}
		if (Settings::GetSingleton().GetTemplates().autoEnable) {
			if (Registry().ApplyBestTemplate(*home)) {
				if (RecordDisplayItems(*home->layout)) {
					SaveLayout(*home);
				}
				// First visit: the player did nothing yet, so say what to do (the hotkey anywhere opens the master menu).
				if (!home->dirty) {
					Notify(ui::Notice::Template, SetupEnabledText(name, CheckSetupContainers(*home), HotkeyName()));
				}
				SyncHomeWarningBanner();
				SortHomeStock(home->cellId);  // what the home came with goes where it belongs (DESIGN §8.1a)
			}
			return;
		}
		Notify(ui::Notice::Template, std::format("Dova Stash: {} setup available (press {})", name, HotkeyName()));
	}

	void Controller::CheckDeparture(RE::TESObjectCELL* a_cell, bool a_loaded)
	{
		// Every cell is a home to the watch: its own, or the one whose setup lists it (moving between the cells of a
		// multi-cell home is not leaving it). Only a home with a setup and a restocking quota does anything.
		core::CellVisit now;
		if (const auto ref = a_cell ? game::ToFormRef(a_cell) : std::nullopt) {
			now.home = home::Store::Get().MembershipOf(*ref).home;
			now.loaded = a_loaded;
		}
		const auto left = _departures.Moved(now);
		// The load door just taken, if this is the move it made (the cell changed since; within a minute).
		std::optional<DoorTaken> door;
		if (_doorTaken && (!a_cell || a_cell->GetFormID() != _doorTaken->cell)) {
			door = std::exchange(_doorTaken, std::nullopt);
			if (std::chrono::steady_clock::now() - door->at > std::chrono::minutes(1)) {
				door.reset();
			}
		}
		auto* home = left ? Registry().Departed(*left) : nullptr;
		if (!home || !home->layout || home->layoutBroken) {
			return;
		}
		if (door && door->home == home->cell && !core::RestockAfterDoor(door->mark)) {
			// Marked: Always restocked at the door with everything in reach, Never wants none (DESIGN §8.7).
			logger::debug("Left {} through a door marked {}: no restock after the move", home->DisplayName(), core::DoorRestockName(door->mark));
			return;
		}
		// Auto-load doors (kAutomatic) move the player on collision without raising TESActivateEvent: match the arrival
		// door's linked door back into the home so Always / Never marks on auto-load exits still take effect.
		core::DoorRestock autoDoorMark = core::DoorRestock::Auto;
		if (!door && a_cell && !home->layout->doors.empty()) {
			if (auto* player = game::Player()) {
				const auto at = player->GetPosition();
				float      bestDist = 512.0f;
				a_cell->ForEachReference([&](RE::TESObjectREFR* a_ref) {
					if (!a_ref || a_ref->IsDeleted() || !game::IsDoor(a_ref)) {
						return RE::BSContainer::ForEachResult::kContinue;
					}
					const float dist = a_ref->GetPosition().GetDistance(at);
					if (dist >= bestDist) {
						return RE::BSContainer::ForEachResult::kContinue;
					}
					if (const auto linked = game::LinkedDoor(a_ref)) {
						if (const auto srcRef = game::ToFormRef(linked.get())) {
							if (const auto mark = home->layout->DoorRestockOf(*srcRef); mark != core::DoorRestock::Auto) {
								bestDist = dist;
								autoDoorMark = mark;
							}
						}
					}
					return RE::BSContainer::ForEachResult::kContinue;
				});
			}
		}
		if (autoDoorMark == core::DoorRestock::Never) {
			logger::debug("Left {} through an auto-load door marked never: no restock", home->DisplayName());
			return;
		}
		if (autoDoorMark != core::DoorRestock::Always && !Settings::GetSingleton().GetSorting().restockOnLeave) {
			logger::debug("Left {}: Restock on leaving is off", home->DisplayName());
			return;
		}
		if (!sort::Restocks(*home)) {
			logger::debug("Left {}: no restock targets there", home->DisplayName());
			return;
		}
		// After the move: a load door out restocked already (OnDoorActivated) with everything in reach, so this
		// usually finds nothing to do. It covers the other ways out (walking off an exterior area, coc, a script) with
		// what can still be reached: a loaded cell of the home, persistent references (home::CheckHomeContainer).
		logger::debug("Left {}: Restock on leaving, from what is still in reach", home->DisplayName());
		const auto result = sort::RestockLeft(*home);
		if (result.items > 0) {
			Notify(ui::Notice::Restock, result.message);
		}
	}

	void Controller::OnDoorActivated(RE::FormID a_door, RE::FormID a_linked)
	{
		auto* home = Registry().Current();
		if (!home || !home->layout || home->layoutBroken) {
			return;  // not in a set-up home: nothing to do, silently
		}
		auto* door = RE::TESForm::LookupByID<RE::TESObjectREFR>(a_door);
		auto* cell = PlayerCell();
		if (!door || !cell || door->GetParentCell() != cell) {
			return;  // not a door of the player's cell, or the player is already through it (the cell change covers that)
		}
		const auto     doorRef = game::ToFormRef(door);
		core::DoorUse  use{
			 .mark = doorRef ? home->layout->DoorRestockOf(*doorRef) : core::DoorRestock::Auto,
			 .loadDoor = a_linked != 0,
			 .locked = door->IsLocked(),
			 .restockOnLeave = Settings::GetSingleton().GetSorting().restockOnLeave,
			 .visited = _departures.Visited() && _departures.Home() == home->cell,
		};
		if (use.loadDoor) {
			auto* linked = RE::TESForm::LookupByID<RE::TESObjectREFR>(a_linked);
			auto* to = linked ? linked->GetParentCell() : nullptr;
			use.exit = core::JudgeDoorExit({
				.placed = to != nullptr,
				.inHome = to != nullptr && home::AreaOf(*home, linked) != nullptr,
				.interior = to != nullptr && to->IsInteriorCell(),
				.unplacedExterior = std::ranges::any_of(home->areas, [](const home::Area& a_area) { return a_area.interior != true && !a_area.grid; }),
			});
			// The cell change this door makes leaves the restock to the door when it is marked (CheckDeparture).
			_doorTaken = DoorTaken{ home->cell, cell->GetFormID(), use.mark, std::chrono::steady_clock::now() };
		}
		const auto decision = core::DecideDoorRestock(use);
		if (!decision.restock) {
			if (use.mark != core::DoorRestock::Auto || use.loadDoor) {
				logger::debug("Door {} in {} {}: no restock at the door", game::Describe(door), home->DisplayName(), decision.why);
			}
			return;
		}
		if (!sort::Restocks(*home)) {
			logger::debug("Door {} in {} {}: no restock targets there", game::Describe(door), home->DisplayName(), decision.why);
			return;
		}
		// The door is taken, the cell has not changed yet: every container of the home is in reach, as for the quick key.
		if (use.mark == core::DoorRestock::Always) {
			logger::debug("Door {} in {} {}: Restock", game::Describe(door), home->DisplayName(), decision.why);
		} else {
			logger::debug("Leaving {} through {}: Restock on leaving", home->DisplayName(), game::Describe(door));
		}
		const auto result = sort::Run(*home, sort::Op::Restock);
		if (result.items > 0) {
			Notify(ui::Notice::Restock, result.message);
		} else if (!result.message.empty()) {
			logger::debug("Restock at the door: {}", result.message);
		}
	}

	void Controller::SetDoorRestock(RE::FormID a_cellId, const core::FormRef& a_door, core::DoorRestock a_mark)
	{
		auto* home = Registry().CurrentIf(a_cellId);
		if (!home || !home->layout) {
			return;
		}
		if (home->layoutBroken) {
			Notify("Dova Stash: this home's setup file is broken (see DovaStash.log)", true);
			return;
		}
		auto*       door = game::LookupRef(a_door);
		const auto  label = door ? home::DoorName(*home, door) : ""s;
		if (!core::SetDoorMark(home->layout->doors, a_door, a_mark, label)) {
			return;
		}
		if (!SaveLayout(*home)) {
			return;
		}
		logger::debug("Door {} ({}) in {}: marked {}", a_door.ToString(), label.empty() ? "not loaded"s : label, home->name, core::DoorRestockName(a_mark));
	}

	void Controller::OnContainerMenuOpened(RE::FormID a_target)
	{
		_openContainer = a_target;
		++_containerOpens;
		if (_sellReview && _sellReview->opened != a_target) {
			_sellReview.reset();  // another container opened: the sale is not asked again
		}
		_openDisplay.reset();
		// A display opened as a container (a mannequin's inventory, a case, a bookshelf): what it holds now, so that a change
		// by hand is learned when the menu closes (DESIGN §8.4, Learned displays).
		if (auto* home = Registry().Current(); home && home->layout && !home->layoutBroken) {
			if (auto* ref = RE::TESForm::LookupByID<RE::TESObjectREFR>(a_target)) {
				if (const auto found = game::DisplayAt(ref); found && found->ref == a_target && found->kind != core::DisplayKind::Rack &&
															  found->kind != core::DisplayKind::Item) {
					_openDisplay = OpenDisplay{ home->cellId, *found, game::DisplayContents(*found) };
				}
			}
		}
		logger::debug("ContainerMenu opened on {:08X}", a_target);
	}

	void Controller::OnContainerMenuClosed()
	{
		const auto closed = _openContainer;
		_openContainer = 0;
		const auto openedDisplay = std::exchange(_openDisplay, std::nullopt);
		_containerClosedAt = std::chrono::steady_clock::now().time_since_epoch().count();
		const auto* calendar = RE::Calendar::GetSingleton();
		_lastClosedContainer = closed;
		_closedGameHour = calendar ? calendar->GetHour() : 0.0f;
		logger::debug("ContainerMenu closed ({:08X})", closed);

		Registry().Flush();  // debounced learned destinations
		// A display changed by hand while its menu was open is learned (a mannequin dressed by hand, books put on a shelf).
		// Taking books out of an auto-filled (non-learned) bookshelf does not lock it into learned/empty.
		if (openedDisplay && Settings::GetSingleton().GetSorting().learn && !display::Busy()) {
			const auto after = game::DisplayContents(openedDisplay->display);
			bool       skipShelfRemoval = false;
			if (openedDisplay->display.kind == core::DisplayKind::Bookshelf && !core::AddedByHand(openedDisplay->before, after)) {
				auto*      home = Registry().CurrentIf(openedDisplay->cellId);
				const auto ref = game::ToFormRef(RE::TESForm::LookupByID(openedDisplay->display.ref));
				const auto* binding = home && home->layout && ref ? home->layout->FindDisplay(*ref) : nullptr;
				skipShelfRemoval = !binding || !binding->IsLearned();
			}
			if (!skipShelfRemoval && core::ChangedByHand(openedDisplay->before, after)) {
				LearnDisplayByHand(openedDisplay->cellId, openedDisplay->display);
			}
		}
		UI().OnHomeChanged();
		// The hotkey is blocked while the menu is open: the undo window (re)starts now that it can be pressed,
		// and the category question waits for that window to pass (never during a sort, never over the menu).
		if (_undo && !_undo->learns.empty()) {
			OpenUndoWindow();
		}
		if (_suggestion) {
			ScheduleSuggestion();
		}

		// Sell's Look inside: the sell chest closed, so the question comes back with what is in it now.
		if (_sellReview && closed == _sellReview->opened) {
			auto review = *std::exchange(_sellReview, std::nullopt);
			SellNow(review.cellId, std::move(review.chest), std::move(review.onNo), review.next);
		}
		if (Settings::GetSingleton().GetSelling().autoSellHours > 0) {
			RunWhenContainerMenuClosed([]() { sort::selling::CheckTimed("a container closed"); });
		}
		auto*                   home = Registry().Current();
		std::set<core::FormRef> mastersToSort;
		RE::FormID              mastersCellId = 0;
		if (_arrivalDeferredCell != 0 && !_arrivalDeferredSources.empty()) {
			mastersCellId = std::exchange(_arrivalDeferredCell, 0);
			mastersToSort = std::exchange(_arrivalDeferredSources, {});
		}
		if (closed && home && home->layout && Settings::GetSingleton().GetSorting().distributeOnMasterClose) {
			const auto it = home->fronts.find(closed);
			const auto resolvedClosed = it != home->fronts.end() ? it->second : closed;
			const auto source = game::ToFormRef(RE::TESForm::LookupByID(resolvedClosed));
			if (source && home->layout->IsAnyMaster(*source)) {
				if (mastersCellId == 0 || mastersCellId == home->cellId) {
					mastersCellId = home->cellId;
					mastersToSort.insert(*source);
				}
			}
		}
		if (mastersCellId != 0 && !mastersToSort.empty()) {
			for (const auto& source : mastersToSort) {
				// Supersede any pending 400 ms arrival timer for this master so closing only sorts once.
				++_arrivalSerials[source];
				RunWhenContainerMenuClosed([this, mastersCellId, source]() {
					auto* h = Registry().CurrentIf(mastersCellId);
					if (!h || !h->layout || !h->layout->IsAnyMaster(source)) {
						return;
					}
					// If QuickLoot IE is installed and the player is still aiming at the master chest right as
					// ContainerMenu closes, give QuickLoot a brief settle (~150 ms) to re-open on the chest.
					// If it does, SortArrivals sees QuickLoot active and waits until the player looks away.
					if (integrations::quickloot::IsReady() && CrosshairOnMaster(*h, source)) {
						ScheduleArrivalCheck(mastersCellId, source, std::chrono::milliseconds(150));
					} else {
						SortArrivals(mastersCellId, source);
					}
				});
			}
		}
	}

	bool Controller::IsMasterUIOpen(const home::Home& a_home, const core::FormRef& a_source, const char** a_reason) const
	{
		auto* ui = RE::UI::GetSingleton();
		if (!ui) {
			return false;
		}
		const auto resolveFront = [&](RE::FormID a_id) -> RE::FormID {
			if (a_id == 0) {
				return 0;
			}
			const auto it = a_home.fronts.find(a_id);
			return it != a_home.fronts.end() ? it->second : a_id;
		};
		const auto masterId = game::FormIdOf(a_source).value_or(0);
		if (ui->IsMenuOpen(RE::ContainerMenu::MENU_NAME)) {
			auto openId = _openContainer;
			if (openId == 0) {
				if (const auto ref = game::RefFromHandle(RE::ContainerMenu::GetTargetRefHandle())) {
					openId = ref->GetFormID();
				}
			}
			openId = resolveFront(openId);
			// Never auto-sort while SkyUI/vanilla ContainerMenu is active on this master (even if unpaused
			// via Skyrim Souls), or while any paused ContainerMenu is open (DESIGN §8.2).
			if (openId == 0 || openId == masterId || ui->GameIsPaused()) {
				if (a_reason) {
					*a_reason = (openId == masterId || openId == 0) ? "container menu open on master" : "container menu open and game paused";
				}
				return true;
			}
		}
		if (ui->IsMenuOpen("LootMenu")) {
			auto qlId = integrations::quickloot::ActiveContainer();
			if (qlId == 0) {
				if (const auto ref = game::RefFromHandle(events::CrosshairTarget())) {
					qlId = ref->GetFormID();
				}
			}
			qlId = resolveFront(qlId);
			// Never auto-sort while QuickLoot IE is active on this master chest.
			if (qlId == masterId || (!integrations::quickloot::IsReady() && qlId == 0)) {
				if (a_reason) {
					*a_reason = "QuickLoot IE active on master";
				}
				return true;
			}
		}
		return false;
	}

	bool Controller::CrosshairOnMaster(const home::Home& a_home, const core::FormRef& a_source) const
	{
		const auto masterId = game::FormIdOf(a_source).value_or(0);
		if (masterId == 0) {
			return false;
		}
		const auto ref = game::RefFromHandle(events::CrosshairTarget());
		if (!ref) {
			return false;
		}
		const auto id = ref->GetFormID();
		const auto it = a_home.fronts.find(id);
		return (it != a_home.fronts.end() ? it->second : id) == masterId;
	}

	void Controller::ScheduleArrivalCheck(RE::FormID a_cellId, const core::FormRef& a_source, std::chrono::milliseconds a_delay)
	{
		const auto epoch = _arrivalEpoch;
		const auto serial = ++_arrivalSerials[a_source];
		Later(a_delay, [this, epoch, serial, a_cellId, a_source]() {
			if (epoch != _arrivalEpoch) {
				return;
			}
			if (const auto it = _arrivalSerials.find(a_source); it == _arrivalSerials.end() || it->second != serial) {
				return;
			}
			SortArrivals(a_cellId, a_source);
		});
	}

	void Controller::OnQuickLootClosed(RE::FormID a_container)
	{
		if (_arrivalDeferredCell == 0 || _arrivalDeferredSources.empty()) {
			return;
		}
		auto* home = Registry().CurrentIf(_arrivalDeferredCell);
		if (!home || !home->layout) {
			_arrivalDeferredCell = 0;
			_arrivalDeferredSources.clear();
			return;
		}
		RE::FormID resolved = a_container;
		if (resolved != 0) {
			if (const auto it = home->fronts.find(resolved); it != home->fronts.end()) {
				resolved = it->second;
			}
		}
		const auto cellId = _arrivalDeferredCell;
		// Short settle (150 ms): if the player pressed Transfer in QuickLoot to open SkyUI ContainerMenu on
		// the master, ContainerMenu opens within a frame or two and SortArrivals keeps the sort deferred.
		for (const auto& source : _arrivalDeferredSources) {
			if (resolved == 0 || game::FormIdOf(source).value_or(0) == resolved) {
				ScheduleArrivalCheck(cellId, source, std::chrono::milliseconds(150));
			}
		}
	}

	void Controller::OnDisplayFillFinished(RE::FormID a_cellId)
	{
		if (_arrivalDisplayWaitCell != a_cellId || _arrivalDisplayWaitSources.empty()) {
			return;
		}
		const auto sources = std::exchange(_arrivalDisplayWaitSources, {});
		_arrivalDisplayWaitCell = 0;
		for (const auto& source : sources) {
			ScheduleArrivalCheck(a_cellId, source, std::chrono::milliseconds(150));
		}
	}

	bool Controller::OnMasterArrival(RE::FormID a_container)
	{
		auto* home = Registry().Current();
		if (!home || !home->layout || home->layoutBroken) {
			return false;
		}
		// The home's master or an area master (DESIGN §6.7): both are inboxes.
		const auto source = game::ToFormRef(RE::TESForm::LookupByID(a_container));
		if (!source || !home->layout->IsAnyMaster(*source)) {
			return false;
		}
		if (!Settings::GetSingleton().GetSorting().sortOnArrival) {
			return true;
		}
		// Debounced: dragging ten items in sorts once, ~0.4 s after the last one (once no UI is active on the master).
		ScheduleArrivalCheck(home->cellId, *source, std::chrono::milliseconds(400));
		return true;
	}

	void Controller::SortArrivals(RE::FormID a_cellId, const core::FormRef& a_source)
	{
		auto* home = Registry().CurrentIf(a_cellId);
		if (!home || !home->layout || !home->layout->IsAnyMaster(a_source)) {
			return;
		}
		// Never sort out of the master while SkyUI/vanilla ContainerMenu or QuickLoot IE is active on it
		// (or while any paused ContainerMenu is open): defer until both menus are no longer active on it.
		const char* reason = nullptr;
		if (IsMasterUIOpen(*home, a_source, &reason)) {
			if (_arrivalDeferredCell != a_cellId) {
				_arrivalDeferredSources.clear();
			}
			if (_arrivalDeferredCell != a_cellId || !_arrivalDeferredSources.contains(a_source)) {
				logger::debug("Sort on arrival: {} ({}), sorting once closed", reason ? reason : "menu open", a_source.ToString());
			}
			_arrivalDeferredCell = a_cellId;
			_arrivalDeferredSources.insert(a_source);
			return;
		}
		if (_arrivalDeferredCell == a_cellId) {
			_arrivalDeferredSources.erase(a_source);
			if (_arrivalDeferredSources.empty()) {
				_arrivalDeferredCell = 0;
			}
		}
		const bool displaysBusy = display::Busy();
		logger::info("Sort on arrival in {}", home->name);
		const auto result = sort::Run(*home, sort::Op::Distribute, {}, a_source);
		Registry().Flush();
		if (displaysBusy) {
			// A previous display fill was still running, so display::Prepare skipped displays this pass.
			// Re-check once it finishes so display-worthy arrivals get placed too.
			if (_arrivalDisplayWaitCell != a_cellId) {
				_arrivalDisplayWaitSources.clear();
			}
			_arrivalDisplayWaitCell = a_cellId;
			_arrivalDisplayWaitSources.insert(a_source);
		}
		if (result.items <= 0 && !result.displaysStarted) {
			return;
		}
		if (auto* master = game::LookupRef(a_source)) {
			RE::SendUIMessage::SendInventoryUpdateMessage(master, nullptr);
		}
		if (auto* player = game::Player()) {
			RE::SendUIMessage::SendInventoryUpdateMessage(player, nullptr);
		}
		integrations::quickloot::Refresh();
		UI().OnHomeChanged();
		if (result.items > 0) {
			Notify(ui::Notice::Sort, result.message, OutcomeOf(result));
		}
	}

	void Controller::ReportLearned(const std::string& a_container, const std::string& a_item)
	{
		_learnBatch[a_container].push_back(a_item);
		const auto serial = ++_learnSerial;
		Later(std::chrono::milliseconds(700), [this, serial]() {
			if (serial != _learnSerial) {
				return;
			}
			const bool  undo = _undo && !_undo->learns.empty() && Settings::GetSingleton().GetSorting().learnUndoSeconds > 0;
			// One parenthetical at most: a container's label may carry its own ("Cupboard (second)").
			const auto  suffix = undo ? std::format(". {}: undo", HotkeyName()) : std::string{};
			for (const auto& [container, items] : _learnBatch) {
				Notify(ui::Notice::Remember, items.size() == 1 ? std::format("Dova Stash: {} now goes to {}{}", items.front(), container, suffix) :
				                                                 std::format("Dova Stash: {} items now go to {}{}", items.size(), container, suffix));
			}
			_learnBatch.clear();
			if (undo) {
				OpenUndoWindow();
			}
		});
	}

	void Controller::OpenUndoWindow()
	{
		const auto seconds = Settings::GetSingleton().GetSorting().learnUndoSeconds;
		if (!_undo || seconds <= 0) {
			_undo.reset();
			return;
		}
		_undo->until = std::chrono::steady_clock::now() + std::chrono::seconds(seconds);
		logger::debug("Learn: undo offered for {} s ({} learn(s))", seconds, _undo->learns.size());
	}

	bool Controller::TryUndoLearn()
	{
		if (_displayUndo) {
			if (std::chrono::steady_clock::now() <= _displayUndo->until) {
				auto undo = std::move(*_displayUndo);
				_displayUndo.reset();
				if (auto* home = Registry().CurrentIf(undo.cellId); home && home->layout) {
					auto& displays = home->layout->displays;
					for (auto& [ref, previous] : undo.previous) {
						const auto it = std::ranges::find(displays, ref, &core::DisplayBinding::ref);
						if (previous) {
							if (it != displays.end()) {
								*it = std::move(*previous);
							} else {
								displays.push_back(std::move(*previous));
							}
						} else if (it != displays.end()) {
							displays.erase(it);
						}
					}
					SaveLayout(*home);
					UI().OnHomeChanged();
					logger::info("Learn: {} undone in {}", undo.name, home->name);
					Notify(ui::Notice::Undo, std::format("Dova Stash: undone, {} not learned", undo.name));
					return true;
				}
			} else {
				_displayUndo.reset();
			}
		}
		if (!_undo || !_undo->until) {
			return false;
		}
		if (std::chrono::steady_clock::now() > *_undo->until) {
			_undo.reset();  // the window has passed: the hotkey means what it always means
			return false;
		}
		auto undo = std::move(*_undo);
		_undo.reset();
		_suggestion.reset();  // a question built on these learns is moot
		auto* home = Registry().CurrentIf(undo.cellId);
		if (!home || !home->layout) {
			return false;
		}
		for (auto it = undo.learns.rbegin(); it != undo.learns.rend(); ++it) {
			core::UndoLearn(*home->layout, *it);
		}
		SaveLayout(*home);
		UI().OnHomeChanged();
		logger::info("Learn: {} learn(s) undone in {}", undo.learns.size(), home->name);
		Notify(ui::Notice::Undo, undo.itemNames.empty()     ? "Dova Stash: undone"s :
		                         undo.itemNames.size() == 1 ? std::format("Dova Stash: undone, {} is not learned", undo.itemNames.front()) :
		                                                      std::format("Dova Stash: undone, {} items are not learned", undo.itemNames.size()));
		return true;
	}

	void Controller::ScheduleSuggestion()
	{
		// After the undo window (the hotkey must stay free for undo while it is open), else right after the
		// menu's close animation.
		const auto undoSeconds = _undo && !_undo->learns.empty() ? Settings::GetSingleton().GetSorting().learnUndoSeconds : 0;
		const auto serial = ++_suggestionSerial;
		Later(std::chrono::milliseconds(400 + 1000 * std::max(0, undoSeconds)), [this, serial]() { AskSuggestion(serial); });
	}

	void Controller::AskSuggestion(std::uint64_t a_serial)
	{
		if (a_serial != _suggestionSerial || !_suggestion) {
			return;
		}
		auto* ui = RE::UI::GetSingleton();
		if (!ui || ui->IsMenuOpen(RE::ContainerMenu::MENU_NAME) || ui->IsMenuOpen(RE::MessageBoxMenu::MENU_NAME) || ui->GameIsPaused() ||
			UI().IsActive()) {
			// A menu is up (Dova Stash's own too, which need not pause the game): try again in a second, for up to a
			// minute, then let the next learn bring it back.
			if (++_suggestionRetries > 60) {
				_suggestionRetries = 0;
				logger::debug("Learn: suggestion put off (menus stayed open); asked again after the next learn");
				return;
			}
			Later(std::chrono::seconds(1), [this, a_serial]() { AskSuggestion(a_serial); });
			return;
		}
		_suggestionRetries = 0;
		const auto pending = std::exchange(_suggestion, std::nullopt);
		auto*      home = Registry().CurrentIf(pending->cellId);
		if (!home || !home->layout) {
			return;
		}
		// Still worth asking? Learns may have been undone or the container bound meanwhile.
		const auto suggestion = SuggestionFor(*home, pending->container);
		if (!suggestion || !core::IEquals(suggestion->category, pending->category)) {
			logger::debug("Learn: suggestion for {} no longer applies", pending->container.ToString());
			return;
		}
		const auto* binding = home->layout->FindContainer(pending->container);
		const auto  label = binding && !binding->label.empty() ? binding->label : game::RefName(game::LookupRef(pending->container));
		const auto  cellId = pending->cellId;
		const auto  container = pending->container;
		const auto  category = suggestion->category;
		logger::debug("Learn: asking whether all {} go to {} ({} learned)", category, label, suggestion->count);
		ui::ShowMessageBox(std::format(ui::kSuggestCategory, ui::CategoryName(category), label), { "Yes", "No" },
			[this, cellId, container, category](std::size_t a_button) {
				if (a_button == 0) {
					AcceptSuggestion(cellId, container, category);
				} else {
					DeclineSuggestion(cellId, container, category);
				}
			});
	}

	std::optional<core::CategorySuggestion> Controller::SuggestionFor(home::Home& a_home, const core::FormRef& a_container)
	{
		if (!a_home.layout) {
			return std::nullopt;
		}
		const auto threshold = Settings::GetSingleton().GetSorting().suggestCategoryAfter;
		if (threshold <= 0) {
			return std::nullopt;
		}
		return core::SuggestCategory(*a_home.layout, a_container, core::SortLearnedCategories(sort::LearnedByCategory(*a_home.layout, a_container)), threshold);
	}

	void Controller::OnItemReturned(RE::FormID a_container, RE::FormID a_baseObject, bool a_byHand)
	{
		if (_openContainer == a_container || a_byHand) {
			return;  // the player took it out by hand (the container menu, or QuickLoot's loot menu)
		}
		if (game::ItemMover::NoteReturned(a_baseObject, a_container)) {
			logger::info("{} came back from {} right after it was stored (a script returns it); it stays where it is from now on",
				game::Describe(RE::TESForm::LookupByID(a_baseObject)), game::Describe(RE::TESForm::LookupByID(a_container)));
		}
	}

	void Controller::OnItemStored(RE::FormID a_container, RE::FormID a_baseObject)
	{
		if (OnMasterArrival(a_container)) {
			return;  // the master is an inbox: never learned, sorted on arrival
		}
		if (!Settings::GetSingleton().GetSorting().learn) {
			return;
		}
		// Only learn hand placements: the ContainerMenu must be open on exactly this container.
		if (_openContainer == 0 || _openContainer != a_container) {
			return;
		}
		if (_openDisplay && _openDisplay->display.ref == a_container) {
			return;  // a display (a bookshelf, a case, a mannequin): learned as a display when its menu closes
		}
		auto* home = Registry().Current();
		if (!home || !home->layout) {
			return;
		}
		auto* containerForm = RE::TESForm::LookupByID(a_container);
		auto* ref = containerForm ? containerForm->AsReference() : nullptr;
		const auto verdict = home::CheckHomeContainer(ref, *home);  // also a reachable one in another area (opened from Browse)
		if (!verdict.ok) {
			logger::debug("Learn: {:08X} not usable ({})", a_container, verdict.LogReason());
			return;
		}
		const auto containerRef = game::ToFormRef(ref);
		if (!containerRef || home->layout->IsAnyMaster(*containerRef)) {
			return;
		}
		// Scripted containers (bookshelves, display cases...) may reject or hand back items: never add
		// one to the layout automatically. Learning into one the player bound on purpose is fine.
		if (verdict.scripted && !home->layout->FindContainer(*containerRef)) {
			if (log::FirstTime(std::format("learn-scripted:{:08X}", ref->GetFormID()))) {
				logger::info("Learn: {} not added automatically ({}). Bind it from the menu to use it anyway.", game::Describe(ref), verdict.warning);
			} else {
				logger::debug("Learn: {} not added ({})", game::Describe(ref), verdict.warning);
			}
			return;
		}

		auto* baseForm = RE::TESForm::LookupByID(a_baseObject);
		auto* object = baseForm ? baseForm->As<RE::TESBoundObject>() : nullptr;
		core::ItemInfo info;
		if (!object || !game::FillBaseInfo(info, object) || !info.form.IsValid()) {
			return;  // not a storable type, or a dynamic form (cannot be persisted)
		}
		info.count = 1;

		const bool      wasManaged = home->layout->FindContainer(*containerRef) != nullptr;
		core::LearnUndo undo;
		const auto      result = core::Learn(*home->layout, info, *containerRef, home::Store::Get().Categories(), &undo);
		logger::info("Learn: {} -> {}: {}{}", game::Describe(object), game::Describe(ref), LearnResultName(result),
			info.family && result != core::LearnResult::RejectedItem ? std::format(" (as {})", game::Describe(game::LookupForm(*info.family))) : "");

		switch (result) {
		case core::LearnResult::Recorded:
		case core::LearnResult::Updated:
		case core::LearnResult::Removed:
			if (!wasManaged) {
				if (auto* binding = home->layout->FindContainer(*containerRef); binding && binding->label.empty()) {
					binding->label = game::RefName(ref);
				}
				logger::info("Learn: {} is now a managed container", game::Describe(ref));
				if (!verdict.warning.empty()) {
					logger::warn("{}: {}", game::Describe(ref), verdict.warning);
				}
			}
			Registry().MarkDirty(*home);  // written when the container menu closes
			// Undo: one batch per home; a learn in another home, or after the batch's undo window has passed, starts over
			// (the hotkey must never take back learns the player can no longer undo).
			if (!_undo || _undo->cellId != home->cellId || (_undo->until && std::chrono::steady_clock::now() > *_undo->until)) {
				_undo = PendingUndo{ .cellId = home->cellId };
			}
			_undo->learns.push_back(std::move(undo));
			_undo->until.reset();  // the window opens with the HUD line, and again when the menu closes
			if (result != core::LearnResult::Removed) {
				const auto* binding = home->layout->FindContainer(*containerRef);
				const auto  itemName = info.name.empty() ? game::Describe(object) : info.name;
				_undo->itemNames.push_back(itemName);
				ReportLearned(binding && !binding->label.empty() ? binding->label : game::RefName(ref), itemName);
				// A few learned items of one category here: suggest binding the category once the menu closes.
				if (const auto suggestion = SuggestionFor(*home, *containerRef)) {
					_suggestion = PendingSuggestion{ home->cellId, *containerRef, suggestion->category };
					logger::debug("Learn: {} has {} learned {}; will ask about the category", game::Describe(ref), suggestion->count, suggestion->category);
				}
			}
			break;
		default:
			break;
		}
	}

	void Controller::SchedulePlayerFileRetry(std::function<bool(bool)> a_retry, std::size_t a_attempt)
	{
		using namespace std::chrono_literals;
		static constexpr std::array delays{ 250ms, 500ms, 1000ms, 2000ms };
		if (a_attempt < delays.size()) {
			Later(delays[a_attempt], [retry = std::move(a_retry), a_attempt]() mutable {
				if (!retry(a_attempt + 1 == delays.size())) {
					SchedulePlayerFileRetry(std::move(retry), a_attempt + 1);
				}
			});
		}
	}

	void Controller::ScheduleLayoutRetry(const core::FormRef& a_cell, std::size_t a_attempt)
	{
		using namespace std::chrono_literals;
		static constexpr std::array delays{ 250ms, 1000ms, 3000ms };
		if (a_attempt >= delays.size() || (a_attempt == 0 && !_layoutRetries.insert(a_cell).second)) {
			return;  // another edit or flush while the same home's retry is pending
		}
		Later(delays[a_attempt], [this, cell = a_cell, serial = _loadSerial, a_attempt]() {
			if (serial != _loadSerial) {
				return;
			}
			auto& store = home::Store::Get();
			if (store.LayoutBusy(cell)) {
				Registry().RetryPendingLayout(cell);
			}
			if (store.LayoutBusy(cell) && a_attempt + 1 < delays.size()) {
				ScheduleLayoutRetry(cell, a_attempt + 1);
			} else {
				_layoutRetries.erase(cell);
			}
		});
	}

	void Controller::OnSaveGame()
	{
		Registry().Flush(true);
		Registry().SaveContainerHistory();
	}

	void Controller::OnPreLoadGame()
	{
		// Learned destinations waiting for the container to close (MarkDirty) belong to the layout file, not
		// to the save: write them before the state below is dropped.
		Registry().Flush(true);
		// Bumping the serials makes every Later callback already in flight a no-op in the new save.
		++_loadSerial;
		_layoutRetries.clear();
		++_arrivalEpoch;
		_arrivalSerials.clear();
		++_learnSerial;
		++_suggestionSerial;
		_cellHandled = 0;  // the next save's first cell is handled even when it is the same one
		_departures.Reset();  // the next save starts where it was saved: nothing was left
		_doorTaken.reset();
		_arrivalDeferredCell = 0;
		_arrivalDeferredSources.clear();
		_arrivalDisplayWaitCell = 0;
		_arrivalDisplayWaitSources.clear();
		_learnBatch.clear();
		_openContainer = 0;
		_lastClosedContainer = 0;
		_openDisplay.reset();
		_undo.reset();
		_displayUndo.reset();
		_suggestion.reset();
		_suggestionRetries = 0;
		_sellReview.reset();
		_activeWarning.reset();
		ui::prisma::Host::Get().SetBanner(std::nullopt);
	}

	// --- actions -------------------------------------------------------------------------------------

	void Controller::RunWhenContainerMenuClosed(std::function<void()> a_fn, int a_retries)
	{
		auto* ui = RE::UI::GetSingleton();
		if (!ui || !ui->IsMenuOpen(RE::ContainerMenu::MENU_NAME)) {
			a_fn();
			return;
		}
		if (a_retries <= 0) {
			logger::warn("Operation dropped: a ContainerMenu stayed open");
			Notify("Dova Stash: close the container first", true);
			return;
		}
		// The SKSE task queue drains until empty, so re-queueing directly would spin within one frame.
		// A game load meanwhile (OnPreLoadGame) ends the chain: the operation belonged to the old save.
		const auto load = _loadSerial;
		std::thread([this, fn = std::move(a_fn), a_retries, load]() mutable {
			std::this_thread::sleep_for(std::chrono::milliseconds(100));
			SKSE::GetTaskInterface()->AddTask([this, fn = std::move(fn), a_retries, load]() mutable {
				if (load != _loadSerial) {
					logger::debug("Operation dropped: a game was loaded while a ContainerMenu was open");
					return;
				}
				RunWhenContainerMenuClosed(std::move(fn), a_retries - 1);
			});
		}).detach();
	}

	void Controller::RunOperation(RE::FormID a_cellId, sort::Op a_op, std::string a_pattern, std::optional<core::FormRef> a_source)
	{
		if (a_op == sort::Op::Distribute) {
			if (auto* home = Registry().CurrentIf(a_cellId); home && home->layout) {
				if (const auto target = a_source ? a_source : home->layout->master) {
					++_arrivalSerials[*target];
					_arrivalDeferredSources.erase(*target);
					if (_arrivalDeferredSources.empty()) {
						_arrivalDeferredCell = 0;
					}
				}
			}
		}
		RunWhenContainerMenuClosed([this, a_cellId, a_op, pattern = std::move(a_pattern), source = std::move(a_source)]() {
			auto* home = Registry().CurrentIf(a_cellId);
			if (!home) {
				Notify("Dova Stash: you are no longer in that home", true);
				return;
			}
			const auto result = sort::Run(*home, a_op, pattern, source);
			Registry().Flush();
			integrations::quickloot::Refresh();
			if (!result.message.empty()) {
				Notify(NoticeOf(a_op), result.message, OutcomeOf(result));
			}
		});
	}

	void Controller::SortHomeStock(RE::FormID a_cellId, std::optional<core::FormRef> a_only)
	{
		// Queued: the setup's own notice comes first, and nothing moves while a container shows its items (DESIGN §8.2).
		SKSE::GetTaskInterface()->AddTask([this, a_cellId, only = std::move(a_only)]() {
			RunWhenContainerMenuClosed([this, a_cellId, only]() {
				auto* home = Registry().CurrentIf(a_cellId);
				if (!home || !home->layout || home->layoutBroken) {
					return;
				}
				if (!only && core::HomeStockSorted(*home->layout)) {
					logger::debug("{}: what it came with was sorted when it was set up (setupSorted)", home->name);
					return;
				}
				// A sell chest's own role: the home's share and gold leave it, the player's junk stays (SortAll's rules).
				const bool sellChest = only && home->layout->IsSellChest(*only);
				const auto result = sort::stock::Run(*home, sellChest ? core::StockScope::SortAll : core::StockScope::Setup, only);
				if (!only && result.ran) {
					SaveLayout(*home);  // the setupSorted mark
				}
				if (result.items > 0) {
					Registry().Flush();
					integrations::quickloot::Refresh();
					Notify(ui::Notice::Sort, result.message);
				}
			});
		});
	}

	RE::TESObjectREFR* Controller::UsableContainer(home::Home& a_home, const core::FormRef& a_container)
	{
		auto*      ref = game::LookupRef(a_container);
		const auto verdict = ref ? home::CheckHomeContainer(ref, a_home) : home::MissingContainer(a_container, a_home);
		if (!verdict.ok) {
			logger::debug("{} refused in {}: {}", a_container.ToString(), a_home.name, verdict.LogReason());
			if (!ref && a_home.layout && a_home.layout->IsMaster(a_container)) {
				Notify(std::format("Dova Stash: master container — {}", verdict.reason), true);
			} else {
				Notify(std::format("Dova Stash: can't use this container ({})", verdict.reason), true);
			}
			return nullptr;
		}
		Registry().RememberContainer(a_home, a_container, ref);
		if (!verdict.warning.empty()) {
			if (log::FirstTime(std::format("warn:{:08X}", ref->GetFormID()))) {
				logger::warn("{}: {} (bound manually in {})", game::Describe(ref), verdict.warning, a_home.name);
			} else {
				logger::debug("{}: {} (bound manually in {})", game::Describe(ref), verdict.warning, a_home.name);
			}
		}
		return ref;
	}

	core::ContainerBinding* Controller::EnsureBinding(home::Home& a_home, const core::FormRef& a_container)
	{
		if (!a_home.layout || a_home.layout->IsAnyMaster(a_container)) {
			return nullptr;  // a master (the home's or an area's) takes everything: no binding, never ignored or a sell chest
		}
		if (auto* binding = a_home.layout->FindContainer(a_container)) {
			return binding;
		}
		core::ContainerBinding binding;
		binding.ref = a_container;
		binding.label = game::RefName(game::LookupRef(a_container));
		a_home.layout->containers.push_back(std::move(binding));
		return &a_home.layout->containers.back();
	}

	void Controller::MakeMaster(RE::FormID a_cellId, const core::FormRef& a_container)
	{
		auto* home = Registry().CurrentIf(a_cellId);
		if (!home) {
			return;
		}
		if (home->layoutBroken) {
			Notify("Dova Stash: this home's setup file is broken (see DovaStash.log)", true);
			return;
		}
		auto* ref = UsableContainer(*home, a_container);
		if (!ref) {
			return;
		}
		auto& layout = Registry().EnsureLayout(*home);
		std::erase_if(layout.containers, [&](const core::ContainerBinding& c) { return c.ref == a_container; });
		std::erase_if(layout.learned, [&](const auto& a_pair) { return a_pair.second == a_container; });
		layout.declined.erase(a_container);
		layout.master = a_container;
		SaveEdit(*home, home->cell, { ui::Notice::Master, [a_container, name = home->name](const core::Layout& a_saved) {
			if (!a_saved.IsMaster(a_container)) {
				return ""s;
			}
			auto* master = game::LookupRef(a_container);
			logger::info("Master of {} is now {}", name, game::Describe(master));
			return std::format("Dova Stash: {} is now the master container", master ? game::RefName(master) : a_container.ToString());
		} });
	}

	void Controller::MakeAreaMaster(RE::FormID a_cellId, const core::FormRef& a_container, const core::FormRef& a_area)
	{
		auto* home = Registry().CurrentIf(a_cellId);
		if (!home) {
			return;
		}
		if (!home->layout || a_area == home->cell) {
			MakeMaster(a_cellId, a_container);  // the main cell: the home's master
			return;
		}
		if (home->layoutBroken) {
			Notify("Dova Stash: this home's setup file is broken (see DovaStash.log)", true);
			return;
		}
		auto&      layout = *home->layout;
		const auto entry = std::ranges::find(layout.cells, a_area, &core::HomeCell::cell);
		if (entry == layout.cells.end() || layout.IsMaster(a_container)) {
			return;  // not an area of this home (a stale menu), or already the home's master
		}
		auto* ref = UsableContainer(*home, a_container);
		if (!ref) {
			return;
		}
		std::erase_if(layout.containers, [&](const core::ContainerBinding& c) { return c.ref == a_container; });
		std::erase_if(layout.learned, [&](const auto& a_pair) { return a_pair.second == a_container; });
		layout.declined.erase(a_container);
		entry->master = a_container;
		SaveEdit(*home, a_area, { ui::Notice::Master, [a_container, a_area, name = home->name](const core::Layout& a_saved) {
			const auto area = std::ranges::find(a_saved.cells, a_area, &core::HomeCell::cell);
			if (area == a_saved.cells.end() || area->master != a_container) {
				return ""s;
			}
			auto* cell = game::LookupForm(a_area);
			const auto areaName = area->label.empty() ? home::AreaName(cell ? cell->As<RE::TESObjectCELL>() : nullptr, a_area) : area->label;
			auto* master = game::LookupRef(a_container);
			logger::info("Master of {} in {} is now {}", areaName, name, game::Describe(master));
			return std::format("Dova Stash: {} is now the master of {}", master ? game::RefName(master) : a_container.ToString(), areaName);
		} });
	}

	void Controller::UseTemplate(RE::FormID a_cellId)
	{
		auto* home = Registry().CurrentIf(a_cellId);
		if (!home) {
			Notify("Dova Stash: you are no longer in that home", true);
			return;
		}
		if (!home->BestTemplate()) {
			Notify("Dova Stash: no template for this home", true);  // a stale entry (the templates were scanned again)
			return;
		}
		if (home->layoutBroken) {
			Notify("Dova Stash: this home's setup file is broken (see DovaStash.log)", true);
			return;
		}
		const auto name = home->BestTemplate()->layout.name;
		if (!Registry().ApplyBestTemplate(*home)) {
			if (!home::Store::Get().LayoutPending(home->cell)) {
				Notify("Dova Stash: could not apply the template (see DovaStash.log)", true);
			}
			return;
		}
		if (RecordDisplayItems(*home->layout)) {
			SaveLayout(*home);
		}

		// Report bindings that fail the safety checks right now (disabled Hearthfire furniture, etc.).
		if (!home->dirty) {
			Notify(ui::Notice::Template, SetupEnabledText(name, CheckSetupContainers(*home)));
		}
		SyncHomeWarningBanner();
		SortHomeStock(a_cellId);
	}

	void Controller::UsePartOfTemplate(RE::FormID a_cellId)
	{
		auto* home = Registry().CurrentIf(a_cellId);
		if (!home) {
			Notify("Dova Stash: you are no longer in that home", true);
			return;
		}
		const auto* whole = home->PartOfTemplate();
		if (!whole) {
			Notify("Dova Stash: no template for this home", true);  // a stale entry (set up meanwhile, templates rescanned)
			return;
		}
		const auto name = whole->layout.name;
		const auto mainCell = whole->layout.cell;
		if (!Registry().ApplyTemplateToMainCell(*whole)) {
			if (!mainCell || !home::Store::Get().LayoutPending(*mainCell)) {
				Notify("Dova Stash: could not apply the template (see DovaStash.log)", true);
			}
			return;
		}
		auto* now = Registry().Current();  // this cell, loaded again as an area of that home
		if (now && now->layout && RecordDisplayItems(*now->layout)) {
			SaveLayout(*now);
		}
		UI().OnHomeChanged();
		SyncHomeWarningBanner();
		if (!now || !now->dirty) {
			Notify(ui::Notice::Template, SetupEnabledText(name, now && now->layout ? CheckSetupContainers(*now) : 0));
		}
		if (now) {
			SortHomeStock(now->cellId);
		}
	}

	void Controller::ResetHome(RE::FormID a_cellId)
	{
		auto* home = Registry().CurrentIf(a_cellId);
		if (!home) {
			return;
		}
		const auto name = home->DisplayName();  // the setup's name, as Setup said it: the setup is gone after Reset
		if (Registry().Reset(*home)) {
			SyncHomeWarningBanner();
			Notify(ui::Notice::Reset, std::format("Dova Stash: {} reset (setup backed up)", name));
		} else {
			Notify("Dova Stash: reset failed (see DovaStash.log)", true);
		}
	}

	void Controller::RestoreBackup(RE::FormID a_cellId, std::filesystem::path a_backup)
	{
		auto* home = Registry().CurrentIf(a_cellId);
		if (!home) {
			return;
		}
		// Only a copy Dova Stash keeps for this home (the panel passes a path back from its snapshot).
		const auto backups = home::Store::Get().HomeBackups(home->cell);
		const auto it = a_backup.empty() ? std::ranges::find_if(backups, [](const home::Store::HomeBackup& b) { return !b.history; }) :
		                                   std::ranges::find(backups, a_backup, &home::Store::HomeBackup::path);
		if (it == backups.end()) {
			logger::warn("Restore: no backup {} for {}", a_backup.empty() ? "(latest)"s : home::Store::PathText(a_backup), home->name);
			Notify(std::format("Dova Stash: no saved setup for {}", home->name), true);
			return;
		}
		switch (Registry().RestoreBackup(*home, it->path)) {
		case home::HomeRegistry::RestoreResult::Restored:
			integrations::quickloot::Refresh();
			UI().OnHomeChanged();
			SyncHomeWarningBanner();
			Notify(ui::Notice::Restore, std::format("Dova Stash: {} restored", home->name));
			SortHomeStock(a_cellId);  // a setup sorted before (setupSorted) is not sorted again
			break;
		case home::HomeRegistry::RestoreResult::Broken:
			Notify("Dova Stash: that saved setup is broken (see DovaStash.log)", true);
			break;
		default:
			if (!home::Store::Get().LayoutPending(home->cell)) {
				Notify("Dova Stash: could not restore the setup (see DovaStash.log)", true);
			}
			break;
		}
	}

	void Controller::ToggleCategory(RE::FormID a_cellId, const core::FormRef& a_container, const std::string& a_pattern)
	{
		auto* home = Registry().CurrentIf(a_cellId);
		if (!home || !UsableContainer(*home, a_container)) {
			return;
		}
		const bool first = home->layout && !home->layout->FindContainer(a_container);  // its first role: its own stock is sorted
		auto*      binding = EnsureBinding(*home, a_container);
		if (!binding) {
			return;
		}
		auto& patterns = binding->categories;
		const auto it = std::ranges::find_if(patterns, [&](const std::string& p) { return core::IEquals(p, a_pattern); });
		if (it != patterns.end()) {
			patterns.erase(it);
			logger::info("{}: unbound {}", binding->label, a_pattern);
		} else {
			patterns.push_back(a_pattern);
			logger::info("{}: bound {}", binding->label, a_pattern);
		}
		SaveLayout(*home);
		if (first) {
			SortHomeStock(a_cellId, a_container);
		}
	}

	void Controller::ChangeCategories(RE::FormID a_cellId, const core::FormRef& a_container, std::span<const std::string> a_add, std::span<const std::string> a_remove)
	{
		if (a_add.empty() && a_remove.empty()) {
			return;
		}
		auto* home = Registry().CurrentIf(a_cellId);
		if (!home || !UsableContainer(*home, a_container)) {
			return;
		}
		const bool first = home->layout && !home->layout->FindContainer(a_container);  // its first role: its own stock is sorted
		auto*      binding = EnsureBinding(*home, a_container);
		if (!binding || !EditPatterns(binding->categories, a_add, a_remove)) {
			return;
		}
		logger::info("{}: bound {}; unbound {}", binding->label, JoinPatterns(a_add), JoinPatterns(a_remove));
		SaveLayout(*home);
		if (first) {
			SortHomeStock(a_cellId, a_container);
		}
	}

	void Controller::SaveFilter(RE::FormID a_cellId, const std::optional<core::FormRef>& a_container, core::FilterSpec a_spec, bool a_enableStorage)
	{
		auto& store = home::Store::Get();
		if (const auto problem = core::FilterProblem(a_spec)) {
			Notify(std::format("Filter not saved: {}", *problem), true);
			return;
		}
		const bool isNew = a_spec.id.empty();
		if (isNew) {
			a_spec.id = core::NewFilterId(a_spec.name, [&](std::string_view a_id) { return store.Categories().Find(a_id) != nullptr; });
		} else if (!core::IsUserCategoryId(a_spec.id)) {
			Notify(std::format("Filter not saved: {} is not a filter", a_spec.id), true);
			return;
		}
		const auto def = core::FilterToCategory(a_spec, store.Categories());
		if (const auto error = store.SaveFilter(def)) {
			Notify(std::format("Filter not saved: {}", *error), true);
			return;
		}
		logger::info("Filter {} ({}) {}: {}", def.name, def.id, isNew ? "made" : "changed", core::CategoryToJson(def).dump());
		if (isNew && a_container) {
			auto* home = Registry().CurrentIf(a_cellId);
			const bool first = home && home->layout && !home->layout->FindContainer(*a_container);
			auto* binding = home && UsableContainer(*home, *a_container) ? EnsureBinding(*home, *a_container) : nullptr;
			if (binding && std::ranges::none_of(binding->categories, [&](const std::string& p) { return core::IEquals(p, def.id); })) {
				binding->categories.push_back(def.id);
				// Off can hide an old sell flag. Only a pending Storage switch changes the role.
				if (a_enableStorage) {
					binding->sell = false;
					binding->ignored = false;
				}
				logger::info("{}: bound {}", binding->label, def.id);
				if (SaveLayout(*home) && first) {
					SortHomeStock(a_cellId, *a_container);
				}
			}
		}
		SyncHomeWarningBanner();
	}

	void Controller::DeleteFilter(RE::FormID, const std::string& a_id)
	{
		if (!core::IsUserCategoryId(a_id)) {
			return;
		}
		// A filter is an object (DESIGN §7.3): it goes only once nothing uses it, in any home or the global keep rules. The
		// page offers Delete only then; nothing is unbound here.
		if (const auto uses = core::UsesOf(Registry().FilterUses(), a_id); !uses.empty()) {
			logger::info("Filter {} not deleted: {} place(s) still use it", a_id, uses.size());
			Notify(std::format("Filter not deleted: used in {} {}", uses.size(), uses.size() == 1 ? "place" : "places"), true);
			return;
		}
		if (const auto error = home::Store::Get().DeleteFilter(a_id)) {
			Notify(std::format("Filter not deleted: {}", *error), true);
		} else {
			SyncHomeWarningBanner();
		}
	}

	void Controller::RemoveFilterUse(RE::FormID a_cellId, const core::FormRef& a_ref, const std::string& a_id)
	{
		auto* home = Registry().CurrentIf(a_cellId);
		const auto id = core::FilterNamedBy(a_id);
		if (!home || !home->layout || id.empty()) {
			return;
		}
		// Only this place: the filter's own patterns on it ("user.x" and "user.x.*"), through the picker's own path.
		const auto named = [&](const std::vector<std::string>& a_patterns) {
			std::vector<std::string> out;
			std::ranges::copy_if(a_patterns, std::back_inserter(out), [&](const std::string& p) { return core::FilterNamedBy(p) == id; });
			return out;
		};
		if (const auto* c = home->layout->FindContainer(a_ref)) {
			if (const auto remove = named(c->categories); !remove.empty()) {
				logger::info("{}: {} taken off {} (the filter stays)", home->name, id, c->label);
				ChangeCategories(a_cellId, a_ref, {}, remove);
			}
		} else if (const auto* d = home->layout->FindDisplay(a_ref)) {
			if (const auto remove = named(d->categories); !remove.empty()) {
				logger::info("{}: {} taken off display {} (the filter stays)", home->name, id, d->label);
				ChangeDisplayCategories(a_cellId, a_ref, {}, remove);
			}
		}
	}

	void Controller::RestoreFilters()
	{
		if (!home::Store::Get().RestoreFilters()) {
			Notify("Filters not restored (see DovaStash.log)", true);
		} else {
			SyncHomeWarningBanner();
		}
	}

	void Controller::ClearCategories(RE::FormID a_cellId, const core::FormRef& a_container)
	{
		auto* home = Registry().CurrentIf(a_cellId);
		if (!home || !home->layout) {
			return;
		}
		if (auto* binding = home->layout->FindContainer(a_container)) {
			binding->categories.clear();
			SaveEdit(*home, a_container, { ui::Notice::Remove, [a_container](const core::Layout& a_saved) {
				const auto* saved = a_saved.FindContainer(a_container);
				return saved && saved->categories.empty() ? std::format("Dova Stash: categories cleared for {}", saved->label) : ""s;
			} }, EditKind::Categories);
		}
	}

	void Controller::SetIgnored(RE::FormID a_cellId, const core::FormRef& a_container, bool a_ignored)
	{
		auto* home = Registry().CurrentIf(a_cellId);
		if (!home) {
			return;
		}
		// Ignoring needs no safety check (it only removes the container from sorting).
		auto* binding = a_ignored ? EnsureBinding(*home, a_container) : home->layout ? home->layout->FindContainer(a_container) : nullptr;
		if (!binding) {
			return;
		}
		binding->ignored = a_ignored;
		SaveEdit(*home, a_container, { a_ignored ? ui::Notice::Off : ui::Notice::Add, [a_container, a_ignored](const core::Layout& a_saved) {
			const auto* saved = a_saved.FindContainer(a_container);
			if (!saved || saved->ignored != a_ignored || a_saved.IsAnyMaster(a_container)) {
				return ""s;
			}
			return std::format("Dova Stash: {} {}", saved->label, a_ignored ? "is now ignored" : "is managed again");
		} });
	}

	void Controller::RemoveContainer(RE::FormID a_cellId, const core::FormRef& a_container, bool a_notify)
	{
		auto* home = Registry().CurrentIf(a_cellId);
		if (!home || !home->layout) {
			return;
		}
		if (home->layoutBroken) {
			Notify("Dova Stash: this home's setup file is broken (see DovaStash.log)", true);
			return;
		}
		auto& layout = *home->layout;
		if (layout.IsAnyMaster(a_container)) {
			Notify("Dova Stash: the master can't be removed; make another container the master first", true);
			return;
		}
		const auto* binding = layout.FindContainer(a_container);
		auto        label = binding && !binding->label.empty() ? binding->label : game::RefName(game::LookupRef(a_container));
		if (label.empty()) {
			label = a_container.ToString();  // not loaded (plugin missing): still removable
		}
		const auto  bindings = std::erase_if(layout.containers, [&](const core::ContainerBinding& b) { return b.ref == a_container; });
		const auto  learned = std::erase_if(layout.learned, [&](const auto& a_pair) { return a_pair.second == a_container; });
		layout.declined.erase(a_container);
		if (bindings == 0 && learned == 0) {
			return;
		}
		logger::debug("{} removed from the layout of {} ({} learned destination(s) forgotten)", a_container.ToString(), home->name, learned);
		if (a_notify) {
			SaveEdit(*home, a_container, { ui::Notice::Remove, [a_container, label](const core::Layout& a_saved) {
				return a_saved.FindContainer(a_container) || a_saved.IsAnyMaster(a_container) ? ""s :
					std::format("Dova Stash: {} removed (what's inside stays)", label);
			} });
		} else {
			SaveLayout(*home);
		}
	}

	void Controller::RecoverContents(RE::FormID a_cellId, const core::FormRef& a_container, std::int32_t a_confirmed)
	{
		RunWhenContainerMenuClosed([this, a_cellId, a_container, a_confirmed]() {
			auto* home = Registry().CurrentIf(a_cellId);
			if (!home) {
				Notify("Dova Stash: you are no longer in that home", true);
				return;
			}
			const auto result = sort::RecoverContents(*home, a_container, a_confirmed);
			if (result.ran) {
				integrations::quickloot::Refresh();
			}
			Notify(ui::Notice::Retrieve, result.message, OutcomeOf(result));
			UI().OnHomeChanged();
		});
	}

	void Controller::RemoveContainerToMaster(RE::FormID a_cellId, const core::FormRef& a_container)
	{
		RunWhenContainerMenuClosed([this, a_cellId, a_container]() {
			auto* home = Registry().CurrentIf(a_cellId);
			if (!home || !home->layout) {
				Notify("Dova Stash: you are no longer in that home", true);
				return;
			}
			if (home->layoutBroken) {
				Notify("Dova Stash: this home's setup file is broken (see DovaStash.log)", true);
				return;
			}
			if (home->layout->IsAnyMaster(a_container)) {
				Notify("Dova Stash: the master can't be removed; make another container the master first", true);
				return;
			}
			// The items first; the container leaves the setup only once the move has run (never when it could not).
			const auto result = sort::EmptyToMaster(*home, a_container);
			if (result.failed) {
				Notify(ui::Notice::Deposit, result.message, ui::Outcome::Failed);
				return;
			}
			Registry().Flush();
			integrations::quickloot::Refresh();
			RemoveContainer(a_cellId, a_container, false);
			Notify(ui::Notice::Deposit, result.message, OutcomeOf(result));
			UI().OnHomeChanged();
		});
	}

	void Controller::SetSellChest(RE::FormID a_cellId, const core::FormRef& a_container, bool a_sell)
	{
		auto* home = Registry().CurrentIf(a_cellId);
		if (!home) {
			return;
		}
		if (home->layoutBroken) {
			Notify("Dova Stash: this home's setup file is broken (see DovaStash.log)", true);
			return;
		}
		if (!a_sell) {
			if (auto* binding = home->layout ? home->layout->FindContainer(a_container) : nullptr; binding && binding->sell) {
				binding->sell = false;
				SaveEdit(*home, a_container, { ui::Notice::Off, [a_container, name = home->name](const core::Layout& a_saved) {
					const auto* saved = a_saved.FindContainer(a_container);
					if (!saved || saved->sell) {
						return ""s;
					}
					logger::info("{}: {} is no longer the sell chest", name, game::Describe(game::LookupRef(a_container)));
					return std::format("Dova Stash: {} is no longer the sell chest", saved->label);
				} }, EditKind::Sell);
			}
			return;
		}
		if (home->layout && home->layout->IsAnyMaster(a_container)) {
			Notify("Dova Stash: the master can't be the sell chest", true);
			return;
		}
		auto* ref = UsableContainer(*home, a_container);
		if (!ref) {
			return;
		}
		auto* binding = EnsureBinding(*home, a_container);
		if (!binding) {
			return;
		}
		binding->sell = true;
		binding->ignored = false;
		SaveEdit(*home, a_container, { ui::Notice::Sell, [a_container, name = home->name](const core::Layout& a_saved) {
			const auto* saved = a_saved.FindContainer(a_container);
			if (!saved || !saved->sell || saved->ignored) {
				return ""s;
			}
			logger::info("{}: {} is now the sell chest", name, game::Describe(game::LookupRef(a_container)));
			return std::format("Dova Stash: {} is now the sell chest", saved->label);
		} }, EditKind::Sell);
		SortHomeStock(a_cellId, a_container);  // what it came with and gold leave it: never sold by accident (DESIGN §8.8)
	}

	void Controller::SellNow(RE::FormID a_cellId, std::optional<core::FormRef> a_chest, std::function<void()> a_onNo, std::size_t a_look)
	{
		RunWhenContainerMenuClosed([this, a_cellId, chest = std::move(a_chest), onNo = std::move(a_onNo), a_look]() {
			auto* home = Registry().CurrentIf(a_cellId);
			if (!home || !home->layout) {
				Notify("Dova Stash: you are no longer in that home", true);
				return;
			}
			auto quote = sort::selling::QuoteSale(*home, chest);
			if (quote.chests.empty()) {
				Notify("Dova Stash: no sell chest can be reached from here", true);
				return;
			}
			if (quote.Empty()) {
				Notify(ui::Notice::Sell, quote.stays.empty() ? "Dova Stash: nothing to sell"s : std::format("Dova Stash: nothing to sell ({})", quote.stays), ui::Outcome::Nothing);
				return;
			}
			const auto items = std::format("{} item{}", quote.items, quote.items == 1 ? "" : "s");
			if (!Settings::GetSingleton().GetSelling().confirm) {
				logger::debug("Sell chest: selling {} for {} gold without asking (bConfirmSell off)", items, quote.gold);
				SellConfirmed(a_cellId, chest, std::move(quote));
				return;
			}
			// Look inside: the sell chests that have something to sell, one per question (the next one each time).
			std::vector<core::FormRef> full;
			for (std::size_t i = 0; i < quote.chests.size() && i < quote.chestItems.size(); ++i) {
				if (quote.chestItems[i] > 0) {
					full.push_back(quote.chests[i]);
				}
			}
			std::optional<core::FormRef> look;
			std::vector<std::string>     buttons{ std::string(ui::kSellButton) };
			if (!full.empty()) {
				look = full[a_look % full.size()];
				const auto* binding = home->layout->FindContainer(*look);
				const auto  name = binding && !binding->label.empty() ? binding->label : game::RefName(game::LookupRef(*look));
				buttons.push_back(full.size() > 1 ? std::format(ui::kLookInsideNamed, name) : std::string(ui::kLookInside));
			}
			buttons.emplace_back("Cancel");
			const auto details = quote.stays.empty() ? quote.what : std::format("{}\n({})", quote.what, quote.stays);
			logger::debug("Sell chest: asking to sell {} for {} gold", items, quote.gold);
			const auto question = std::format(ui::kConfirmSell, items, quote.gold, details);
			ui::ShowMessageBox(question, buttons,
				[this, a_cellId, chest, approved = std::move(quote), onNo, look, next = a_look + 1](std::size_t a_button) mutable {
					if (a_button == 0) {
						SellConfirmed(a_cellId, chest, std::move(approved));
					} else if (a_button == 1 && look) {
						LookInsideSellChest(a_cellId, chest, onNo, next, *look);
					} else if (onNo) {
						onNo();  // Cancel goes back to the menu it came from
					}
				});
		});
	}

	void Controller::LookInsideSellChest(RE::FormID a_cellId, std::optional<core::FormRef> a_chest, std::function<void()> a_onNo, std::size_t a_next, const core::FormRef& a_open)
	{
		auto* ref = game::LookupRef(a_open);
		if (!ref) {
			return;
		}
		_sellReview = SellReview{ a_cellId, std::move(a_chest), std::move(a_onNo), a_next, ref->GetFormID() };
		logger::debug("Sell chest: looking inside {} before selling", game::Describe(ref));
		UI().Close();  // a page still up after the answer (Prisma UI) would keep the container from opening
		Browse(a_cellId, a_open);
	}

	void Controller::SellConfirmed(RE::FormID a_cellId, std::optional<core::FormRef> a_chest, sort::selling::Quote a_quote)
	{
		RunWhenContainerMenuClosed([this, a_cellId, chest = std::move(a_chest), approved = std::move(a_quote)]() {
			auto* home = Registry().CurrentIf(a_cellId);
			if (!home || !home->layout) {
				Notify("Dova Stash: you are no longer in that home", true);
				return;
			}
			const auto result = sort::selling::Sell(*home, chest, approved);
			integrations::quickloot::Refresh();
			UI().OnHomeChanged();
			Notify(ui::Notice::Sell, result.message, OutcomeOf(result));
		});
	}

	void Controller::BuyBack(RE::FormID a_cellId, std::function<void()> a_onNo)
	{
		auto* home = Registry().CurrentIf(a_cellId);
		if (!home) {
			return;
		}
		const auto offer = sort::selling::BuyBackOffer(*home);
		if (!offer) {
			Notify("Dova Stash: nothing to buy back here", true);
			return;
		}
		const auto items = std::format("{} item{}", offer->items, offer->items == 1 ? "" : "s");
		ui::ShowMessageBox(std::format(ui::kConfirmBuyBack, items, offer->gold, offer->what), { "Yes", "No" },
			[this, a_cellId, onNo = std::move(a_onNo)](std::size_t a_button) {
				if (a_button == 0) {
					BuyBackConfirmed(a_cellId);
				} else if (onNo) {
					onNo();  // No goes back to the menu it came from
				}
			});
	}

	void Controller::BuyBackConfirmed(RE::FormID a_cellId)
	{
		RunWhenContainerMenuClosed([this, a_cellId]() {
			auto* home = Registry().CurrentIf(a_cellId);
			if (!home) {
				Notify("Dova Stash: you are no longer in that home", true);
				return;
			}
			const auto result = sort::selling::BuyBack(*home);
			integrations::quickloot::Refresh();
			Notify(ui::Notice::Undo, result.message, OutcomeOf(result));
		});
	}

	void Controller::SetDisplayUsed(RE::FormID a_cellId, const core::FormRef& a_display, bool a_used)
	{
		auto* home = Registry().CurrentIf(a_cellId);
		if (!home || !home->layout) {
			return;
		}
		if (home->layoutBroken) {
			Notify("Dova Stash: this home's setup file is broken (see DovaStash.log)", true);
			return;
		}
		auto* ref = game::LookupRef(a_display);
		if (const auto slots = game::PlaqueSlotsAt(ref); !slots.empty()) {
			SetPlaqueUsed(*home, slots, a_used);
			return;
		}
		const auto found = ref ? game::InspectDisplay(ref) : std::nullopt;
		const auto name = found ? DisplayName(ref, found->kind) : game::RefName(ref);
		auto&      displays = home->layout->displays;
		const auto it = std::ranges::find(displays, a_display, &core::DisplayBinding::ref);
		// Nothing can be put on it (no script that shows what it gets, no kind the layout declares that fits): say so
		// rather than mark it used and have every Deposit skip it without a word. Only judged with its 3D loaded
		// (scripts of a display in another area may not be bound).
		if (a_used && ref && ref->Is3DLoaded() && !found && !(it != displays.end() && it->kind && game::DeclaredDisplay(ref, *it->kind))) {
			logger::info("Display {} in {}: not used (no display script Dova Stash knows)", game::Describe(ref), home->name);
			Notify(ref->Is(RE::FormType::ActorCharacter) ? "Dova Stash: can't use this mannequin (no mannequin script)"s :
			                                                "Dova Stash: can't use this (no display script)"s, true);
			return;
		}
		// A mannequin no Deposit can dress as it stands (game::DisplayAvailable): never one that is dead or no actor,
		// so say so rather than mark it used and have every Deposit skip it without a word. A disabled one with an
		// enable parent (game::MayBeBuilt: a build marker, like a rack or case of an unbuilt Hearthfire wing, or a marker
		// the home's mod switches on) may be used ahead of time: it is filled once enabled, and the notice says it is not
		// built yet. Any other disabled one (no enable parent, or a reference xEdit undeleted) is refused: nothing
		// enables it.
		bool notBuilt = false;
		if (a_used && ref && found && found->kind == core::DisplayKind::Mannequin && !game::DisplayAvailable(*found)) {
			const auto* actor = ref->As<RE::Actor>();
			if (!actor || actor->IsDead()) {
				logger::info("Display {} in {}: not used (mannequin {})", game::Describe(ref), home->name, !actor ? "not an actor" : "dead");
				Notify("Dova Stash: can't use this mannequin (not active)", true);
				return;
			}
			if (!game::MayBeBuilt(ref)) {
				logger::info("Display {} in {}: not used (mannequin disabled, nothing builds it)", game::Describe(ref), home->name);
				Notify("Dova Stash: can't use this mannequin (disabled)", true);
				return;
			}
			notBuilt = true;
			const auto* parent = ref->extraList.GetByType<RE::ExtraEnableStateParent>();
			const auto  parentRef = parent ? parent->parent.get() : RE::NiPointer<RE::TESObjectREFR>{};
			logger::debug("Display {}: disabled, enable parent {} (built with it)", game::Describe(ref), parentRef ? game::Describe(parentRef.get()) : "?"s);
		}
		bool wasLearned = false;
		if (a_used) {
			if (it == displays.end()) {
				core::DisplayBinding binding;
				binding.ref = a_display;
				binding.label = name;
				displays.push_back(std::move(binding));
			} else {
				it->ignored = false;
				// Back to Auto-fill on purpose (DESIGN §8.4, Learned displays): what the player placed is forgotten, nothing
				// is taken down, and Dova Stash fills it again by its switch, categories, set or outfit.
				wasLearned = core::ForgetLearnedDisplay(*it);
			}
		} else if (it == displays.end() && found &&
				   core::DisplayAutoUsed(home->layout->FillDisplays(Settings::GetSingleton().GetSorting().FillMode()), game::FillKindOf(*found),
					   found->unique, false)) {
			// Used automatically without an entry: listed as ignored now, so it stays off (core::DisplayInUse).
			core::DisplayBinding binding;
			binding.ref = a_display;
			binding.label = name;
			binding.ignored = true;
			displays.push_back(std::move(binding));
		} else {
			if (it == displays.end() || it->ignored) {
				logger::debug("Display {} in {}: not in use, nothing to turn off ({})", game::Describe(ref), home->name, it == displays.end() ? "no entry" : "ignored");
				return;
			}
			// Kept as ignored, so re-applying a template that lists it does not turn it back on.
			it->ignored = true;
		}
		RecordDisplayItems(*home->layout);
		SaveEdit(*home, a_display, { a_used ? ui::Notice::Fill : ui::Notice::Off,
			[a_display, a_used, name, wasLearned, notBuilt, homeName = home->name](const core::Layout& a_saved) {
				const auto* binding = a_saved.FindDisplay(a_display);
				if (!binding || binding->ignored == a_used || (a_used && binding->IsLearned())) {
					return ""s;
				}
				// Fullness can change while a write is pending. Never hold the live display across a retry.
				auto* current = game::LookupRef(a_display);
				const auto display = a_used && current ? game::InspectDisplay(current) : std::nullopt;
				const bool disabled = notBuilt && (!display || !game::DisplayAvailable(*display));
				logger::info("Display {} in {}: {}", game::Describe(current), homeName,
					!a_used ? "no longer used" : disabled ? "used (disabled)" : wasLearned ? "used (learned contents forgotten)" : "used");
				const auto sorting = Settings::GetSingleton().GetSorting();
				const bool automatic = wasLearned && display &&
					core::DisplayFillTakes(a_saved.FillDisplays(sorting.FillMode()), game::FillKindOf(*display), display->unique) &&
					!core::DisplayFillTakes(a_saved.manualFill.value_or(sorting.ManualFill()), game::FillKindOf(*display), display->unique);
				return !a_used   ? std::format("Dova Stash: {} won't be filled anymore", name) :
				       automatic ? std::format("Dova Stash: {} is auto-filled again", name) :
				       disabled  ? std::format("Dova Stash: {} is used now (not built yet)", name) :
				       display && game::DisplayFullFor(*display, binding) ? std::format("Dova Stash: {} is used now (full)", name) :
				                                                           std::format("Dova Stash: {} is used now", name);
			} }, EditKind::Display);
	}

	void Controller::SetPlaqueUsed(home::Home& a_home, std::span<const game::FoundDisplay> a_slots, bool a_used)
	{
		auto&      layout = *a_home.layout;
		const auto name = game::PlaqueName(a_slots, &layout);
		auto*      key = RE::TESForm::LookupByID<RE::TESObjectREFR>(a_slots.front().plaqueRef);
		// One Auto-fill for the plaque: every slot gets an entry, with the plaque's categories (from a setup that used only
		// some of them, or listed only its shield rack).
		const auto categories = PlaqueCategories(a_slots, layout);
		const auto fill = layout.FillDisplays(Settings::GetSingleton().GetSorting().FillMode());
		const bool anyListed = std::ranges::any_of(a_slots, [&](const game::FoundDisplay& d) {
			const auto sref = game::ToFormRef(RE::TESForm::LookupByID(d.ref));
			return sref && layout.FindDisplay(*sref) != nullptr;
		});
		const bool wasUsed = game::PlaqueBinding(a_slots, layout) != nullptr ||
		                     (!anyListed && core::DisplayAutoUsed(fill, core::DisplayKind::Rack, false, false));
		if (!a_used && !wasUsed) {
			logger::debug("Display {} in {}: shield plaque not in use, nothing to turn off", game::Describe(key), a_home.name);
			return;
		}
		std::vector<core::FormRef> refs;
		for (const auto& d : a_slots) {
			auto*      slot = RE::TESForm::LookupByID<RE::TESObjectREFR>(d.ref);
			const auto ref = game::ToFormRef(slot);
			if (!ref) {
				continue;
			}
			refs.push_back(*ref);
			auto* binding = layout.FindDisplay(*ref);
			if (a_used) {
				if (!binding) {
					core::DisplayBinding b;
					b.ref = *ref;
					b.label = DisplayName(slot, core::DisplayKind::Rack);
					layout.displays.push_back(std::move(b));
					binding = &layout.displays.back();
				}
				binding->ignored = false;
				binding->categories = categories;
				core::ForgetLearnedDisplay(*binding);  // back to Auto-fill on purpose: what was placed by hand is forgotten
			} else if (binding) {
				binding->ignored = true;  // kept, so re-applying a template that lists it does not turn it back on
			} else {
				// An unlisted slot followed the plaque's entry: listed as ignored now, so it stays off with the others.
				core::DisplayBinding b;
				b.ref = *ref;
				b.label = DisplayName(slot, core::DisplayKind::Rack);
				b.ignored = true;
				layout.displays.push_back(std::move(b));
			}
		}
		if (refs.empty()) {
			return;
		}
		RecordDisplayItems(layout);
		const auto plaque = game::ToFormRef(key).value_or(refs.front());
		SaveEdit(a_home, plaque, { a_used ? ui::Notice::Fill : ui::Notice::Off,
			[plaque, refs = std::move(refs), a_used, name, homeName = a_home.name](const core::Layout& a_saved) {
				for (const auto& ref : refs) {
					const auto* binding = a_saved.FindDisplay(ref);
					if (!binding || binding->ignored == a_used || (a_used && binding->IsLearned())) {
						return ""s;
					}
				}
				auto* current = game::LookupRef(plaque);
				logger::info("Display {} in {}: shield plaque of {} slots {}", game::Describe(current), homeName, refs.size(), a_used ? "used" : "no longer used");
				if (!a_used) {
					return std::format("Dova Stash: {} won't be filled anymore", name);
				}
				const auto slots = game::PlaqueSlotsAt(current);
				const bool full = !slots.empty() && std::ranges::all_of(slots, [](const game::FoundDisplay& d) { return !game::DisplayAvailable(d) || game::DisplayFull(d); });
				return std::format("Dova Stash: {} is used now{}", name, full ? " (full)" : "");
			} }, EditKind::Display);
	}

	void Controller::ToggleDisplayCategory(RE::FormID a_cellId, const core::FormRef& a_display, const std::string& a_pattern)
	{
		auto* home = Registry().CurrentIf(a_cellId);
		if (!home || !home->layout) {
			return;
		}
		const auto  slots = game::PlaqueSlotsAt(game::LookupRef(a_display));
		const auto* binding = slots.empty() ? home->layout->FindDisplay(a_display) : nullptr;
		if (slots.empty() && !binding) {
			auto*      ref = game::LookupRef(a_display);
			const auto found = ref ? game::DisplayAt(ref) : std::nullopt;
			const auto fill = home->layout->FillDisplays(Settings::GetSingleton().GetSorting().FillMode());
			if (!found || !core::DisplayAutoUsed(fill, game::FillKindOf(*found), found->unique, false)) {
				return;
			}
		}
		const auto current = slots.empty() ? (binding ? binding->categories : std::vector<std::string>{}) : PlaqueCategories(slots, *home->layout);
		const bool has = std::ranges::any_of(current, [&](const std::string& p) { return core::IEquals(p, a_pattern); });
		const std::span<const std::string> one{ &a_pattern, 1 };
		ChangeDisplayCategories(a_cellId, a_display, has ? std::span<const std::string>{} : one, has ? one : std::span<const std::string>{});
	}

	void Controller::ChangeDisplayCategories(RE::FormID a_cellId, const core::FormRef& a_display, std::span<const std::string> a_add, std::span<const std::string> a_remove)
	{
		auto* home = Registry().CurrentIf(a_cellId);
		if (!home || !home->layout || (a_add.empty() && a_remove.empty())) {
			return;
		}
		// A shield plaque has one category set: changed for all its slots (each still takes only what it can hold).
		if (const auto slots = game::PlaqueSlotsAt(game::LookupRef(a_display)); !slots.empty()) {
			auto& layout = *home->layout;
			auto  patterns = PlaqueCategories(slots, layout);
			if (!EditPatterns(patterns, a_add, a_remove)) {
				return;
			}
			const auto fill = layout.FillDisplays(Settings::GetSingleton().GetSorting().FillMode());
			const bool anyListed = std::ranges::any_of(slots, [&](const game::FoundDisplay& d) {
				const auto sref = game::ToFormRef(RE::TESForm::LookupByID(d.ref));
				return sref && layout.FindDisplay(*sref) != nullptr;
			});
			const bool used = game::PlaqueBinding(slots, layout) != nullptr ||
			                  (!anyListed && core::DisplayAutoUsed(fill, core::DisplayKind::Rack, false, false));
			for (const auto& d : slots) {
				auto*      slot = RE::TESForm::LookupByID<RE::TESObjectREFR>(d.ref);
				const auto ref = game::ToFormRef(slot);
				auto*      binding = ref ? layout.FindDisplay(*ref) : nullptr;
				if (!binding && ref && used) {
					// An unlisted slot gets its own entry, with the plaque's set.
					core::DisplayBinding b;
					b.ref = *ref;
					b.label = DisplayName(slot, core::DisplayKind::Rack);
					layout.displays.push_back(std::move(b));
					binding = &layout.displays.back();
				}
				if (binding && !binding->ignored) {
					binding->categories = patterns;
				}
			}
			logger::info("Display {}: shield plaque bound {}; unbound {}", game::Describe(RE::TESForm::LookupByID(slots.front().plaqueRef)), JoinPatterns(a_add), JoinPatterns(a_remove));
			SaveLayout(*home);
			return;
		}
		auto* binding = home->layout->FindDisplay(a_display);
		if (!binding) {
			auto*      ref = game::LookupRef(a_display);
			const auto found = ref ? game::DisplayAt(ref) : std::nullopt;
			const auto fill = home->layout->FillDisplays(Settings::GetSingleton().GetSorting().FillMode());
			if (!found || !core::DisplayAutoUsed(fill, game::FillKindOf(*found), found->unique, false)) {
				return;
			}
			core::DisplayBinding b;
			b.ref = a_display;
			b.label = DisplayName(ref, found->kind);
			home->layout->displays.push_back(std::move(b));
			binding = &home->layout->displays.back();
		}
		auto patterns = binding->categories;
		if (!EditPatterns(patterns, a_add, a_remove)) {
			return;
		}
		// Changing the categories of a mannequin switches it into Auto (by category) mode.
		// Layout entries omit `binding->kind` for recognized displays, so inspect the live reference too.
		const bool isMannequin = binding->kind == core::DisplayKind::Mannequin || [&]() {
			auto* ref = game::LookupRef(a_display);
			const auto found = ref ? game::DisplayAt(ref) : std::nullopt;
			return found && found->kind == core::DisplayKind::Mannequin;
		}();
		if (isMannequin) {
			core::ForgetLearnedDisplay(*binding);
			binding->set.reset();
			binding->only = false;
			binding->items.clear();
			binding->unparsedItems.clear();
			binding->outfit.clear();
		}
		binding->categories = std::move(patterns);
		logger::info("Display {}: bound {}; unbound {}", game::Describe(game::LookupRef(a_display)), JoinPatterns(a_add), JoinPatterns(a_remove));
		SaveLayout(*home);
	}

	void Controller::FillDisplay(RE::FormID a_cellId, const core::FormRef& a_display)
	{
		RunWhenContainerMenuClosed([this, a_cellId, a_display]() {
			auto* home = Registry().CurrentIf(a_cellId);
			if (!home) {
				return;
			}
			const auto result = sort::FillDisplay(*home, a_display);
			if (!result.message.empty()) {
				Notify(ui::Notice::Fill, result.message, OutcomeOf(result));
			}
		});
	}

	void Controller::RedressMannequin(RE::FormID a_cellId, const core::FormRef& a_mannequin, bool a_asked)
	{
		RunWhenContainerMenuClosed([this, a_cellId, a_mannequin, a_asked, load = _loadSerial]() {
			if (load != _loadSerial) {
				return;
			}
			auto* home = Registry().CurrentIf(a_cellId);
			if (!home || !home->layout) {
				return;
			}
			const auto* binding = home->layout->FindDisplay(a_mannequin);
			if (binding && binding->ignored) {
				return;
			}
			// A Fill still running refuses the new pieces: wait for it before the old ones go (they would leave it bare).
			if (display::Busy()) {
				Later(std::chrono::milliseconds(500), [this, a_cellId, a_mannequin, a_asked, load]() {
					if (load == _loadSerial) {
						RedressMannequin(a_cellId, a_mannequin, a_asked);
					}
				});
				return;
			}
			// Decide before stashing anything. Saving a new outfit can leave the current one on display.
			const auto sorting = Settings::GetSingleton().GetSorting();
			const auto role = core::DisplayRoleOf(home->layout->FillDisplays(sorting.FillMode()), core::DisplayKind::Mannequin,
				false, { binding != nullptr, false, binding && binding->IsLearned(), false }, a_asked, home->layout->manualFill.value_or(sorting.ManualFill()));
			if (role != core::DisplayRole::Fill) {
				return;
			}
			// Keep pieces that already match the target set, learned outfit or custom outfit so we don't strip and re-equip them.
			std::set<core::FormRef> keepForms;
			if (binding && binding->IsLearned()) {
				keepForms.insert(binding->learned->begin(), binding->learned->end());
			} else if (binding && binding->set) {
				const auto index = game::GetArmorIndex();
				if (const auto s = game::SetOf(*index, *binding->set)) {
					for (const auto p : index->sets[*s].pieces) {
						keepForms.insert(index->pieces[p].form);
					}
				}
			} else if (binding && binding->only && !binding->items.empty()) {
				keepForms.insert(binding->items.begin(), binding->items.end());
			}

			const auto stashed = sort::StashMannequinArmor(*home, a_mannequin, keepForms);
			auto       dress = [this, a_cellId, a_mannequin, load, stashedCount = stashed.items]() {
                if (load != _loadSerial) {
                    return;
                }
                auto* current = Registry().CurrentIf(a_cellId);
                if (!current || !current->layout) {
                    return;
                }
                const auto result = sort::FillDisplay(*current, a_mannequin, true);
                if (!result.ran && !result.message.empty()) {
                    if (stashedCount > 0 && !result.failed) {
                        const auto* cur = current->layout->FindDisplay(a_mannequin);
                        if (cur && cur->set) {
                            const auto index = game::GetArmorIndex();
                            Notify(ui::Notice::Dress, std::format("Dova Stash: stashed {} old piece{}; no pieces of {} found in your inventory or stash",
                                stashedCount, stashedCount == 1 ? "" : "s", game::SetName(*index, *cur->set)));
                        } else {
                            Notify(ui::Notice::Dress, std::format("Dova Stash: stashed {} old piece{}; nothing in your inventory or stash fits", stashedCount, stashedCount == 1 ? "" : "s"));
                        }
                    } else {
                        Notify(ui::Notice::Dress, result.message, OutcomeOf(result));
                    }
                }
                UI().OnHomeChanged();
			};
			if (stashed.ran) {
				// Let MannequinActivatorSCRIPT::OnItemRemoved clear its armor slots before adding new pieces.
				Later(std::chrono::milliseconds(250), std::move(dress));
			} else {
				dress();
			}
		});
	}

	void Controller::StashMannequinArmor(RE::FormID a_cellId, const core::FormRef& a_mannequin)
	{
		RunWhenContainerMenuClosed([this, a_cellId, a_mannequin]() {
			auto* home = Registry().CurrentIf(a_cellId);
			if (!home || !home->layout) {
				return;
			}
			const auto result = sort::StashMannequinArmor(*home, a_mannequin);
			if (result.ran) {
				Notify(ui::Notice::Deposit, result.message);
				UI().OnHomeChanged();
			} else {
				Notify(ui::Notice::Deposit, "Dova Stash: mannequin has no armor to stash", ui::Outcome::Nothing);
			}
		});
	}

	void Controller::RememberMannequinOutfit(RE::FormID a_cellId, const core::FormRef& a_mannequin, bool a_fromHandClose)
	{
		auto* home = Registry().CurrentIf(a_cellId);
		if (!home || !home->layout) {
			return;
		}
		if (home->layoutBroken) {
			Notify("Dova Stash: this home's setup file is broken (see DovaStash.log)", true);
			return;
		}
		auto*      ref = game::LookupRef(a_mannequin);
		const auto found = ref ? game::DisplayAt(ref) : std::nullopt;
		if (!found || found->kind != core::DisplayKind::Mannequin) {
			return;
		}
		std::vector<core::FormRef> pieces;
		for (auto* obj : game::DisplayHolds(*found)) {
			if (auto f = game::ToFormRef(obj); f && std::ranges::find(pieces, *f) == pieces.end()) {
				pieces.push_back(std::move(*f));
			}
		}
		const auto name = DisplayName(ref, core::DisplayKind::Mannequin);
		if (pieces.empty()) {
			if (!a_fromHandClose) {
				Notify(std::format("Dova Stash: {} is not wearing anything to keep", name), true);
			}
			return;
		}

		auto&      displays = home->layout->displays;
		const auto it = std::ranges::find(displays, a_mannequin, &core::DisplayBinding::ref);
		if (a_fromHandClose && (it == displays.end() || it->ignored)) {
			// Auto-fill off: it stays as the player dressed it, and dressing it never turns Auto-fill on.
			logger::debug("Mannequin {}: dressed by hand, not used; nothing learned", game::Describe(ref));
			return;
		}
		std::optional<core::DisplayBinding> previous;
		if (it != displays.end()) {
			previous = *it;
		}
		// Skip if already remembering this exact custom outfit.
		if (a_fromHandClose && it != displays.end() && !it->ignored && !it->set && it->only) {
			auto existing = it->items;
			auto sortedNew = pieces;
			std::ranges::sort(existing);
			std::ranges::sort(sortedNew);
			if (existing == sortedNew) {
				return;
			}
		}

		core::DisplayBinding* binding = nullptr;
		if (it != displays.end()) {
			binding = &*it;
		} else {
			core::DisplayBinding created;
			created.ref = a_mannequin;
			created.kind = core::DisplayKind::Mannequin;
			displays.push_back(std::move(created));
			binding = &displays.back();
		}
		core::ForgetLearnedDisplay(*binding);
		binding->ignored = false;
		binding->set.reset();
		binding->categories.clear();
		binding->items = pieces;
		binding->unparsedItems.clear();
		binding->only = true;
		// The pieces of a saved outfit are that outfit again (its name shows); any others are its own.
		const auto* saved = core::OutfitWithPieces(home::Store::Get().Outfits(), pieces);
		binding->outfit = saved ? saved->id : std::string{};
		SaveLayout(*home);

		const auto count = pieces.size();
		if (a_fromHandClose) {
			const auto undoSeconds = Settings::GetSingleton().GetSorting().learnUndoSeconds;
			if (undoSeconds > 0) {
				_displayUndo = PendingDisplayUndo{ a_cellId, name + " outfit", { { a_mannequin, std::move(previous) } },
					std::chrono::steady_clock::now() + std::chrono::seconds(undoSeconds) };
				Notify(ui::Notice::Remember, std::format("Dova Stash: {} outfit learned ({} piece{}). {}: undo", name, count, count == 1 ? "" : "s", HotkeyName()));
			} else {
				Notify(ui::Notice::Remember, std::format("Dova Stash: {} outfit learned ({} piece{})", name, count, count == 1 ? "" : "s"));
			}
		} else {
			Notify(ui::Notice::Remember, std::format("Dova Stash: {} outfit kept ({} piece{})", name, count, count == 1 ? "" : "s"));  // Keep outfit
		}
		logger::info("Mannequin {} in {}: remembered custom outfit ({} pieces)", game::Describe(ref), home->name, count);
	}

	void Controller::LearnDisplayByHand(RE::FormID a_cellId, const game::FoundDisplay& a_display)
	{
		// Learned displays (DESIGN §8.4, core/DisplayLearn.h): what the player placed or swapped by hand is kept in
		// the layout as the display's contents; Auto-fill leaves it alone from now on (Put back restores it).
		if (!Settings::GetSingleton().GetSorting().learn) {
			return;
		}
		// Dedicated single-item unique displays (mask busts, claws, Axe, Fishfork) only ever hold their one item:
		// placing it by hand never turns Auto-fill off or marks the slot as learned.
		if (a_display.kind == core::DisplayKind::Item && a_display.unique && a_display.items.size() <= 1) {
			return;
		}
		auto* home = Registry().CurrentIf(a_cellId);
		if (!home || !home->layout || home->layoutBroken) {
			return;
		}
		auto* ref = RE::TESForm::LookupByID<RE::TESObjectREFR>(a_display.ref);
		if (!ref) {
			return;
		}
		// A shield plaque is one display: each occupied slot learns what it holds now.
		const auto slots = a_display.plaqueRef ? game::PlaqueSlots(a_display) : std::vector<game::FoundDisplay>{};
		const auto parts = slots.empty() ? std::vector{ a_display } : slots;
		const auto name = slots.empty() ? DisplayName(ref, a_display.kind) : game::PlaqueName(slots, &*home->layout);
		auto&      layout = *home->layout;

		std::vector<std::pair<core::FormRef, std::optional<core::DisplayBinding>>> previous;
		std::size_t                                                                 count = 0;
		bool                                                                        changed = false;
		for (const auto& part : parts) {
			const auto partRef = game::ToFormRef(RE::TESForm::LookupByID(part.ref));
			const auto contents = game::DisplayContents(part);
			if (!partRef || !contents) {
				logger::debug("Learn: {} not learned (what it holds is unknown)", game::Describe(RE::TESForm::LookupByID(part.ref)));
				continue;
			}
			// Storage and the player's "leave it alone" stay as they are.
			if (layout.IsAnyMaster(*partRef)) {
				continue;
			}
			if (const auto* container = layout.FindContainer(*partRef); container && !container->ignored) {
				continue;
			}
			auto& displays = layout.displays;
			auto  it = std::ranges::find(displays, *partRef, &core::DisplayBinding::ref);
			if (it != displays.end() && it->ignored && !it->IsLearned()) {
				logger::debug("Learn: {} is left alone (Auto-fill off); nothing learned", game::Describe(RE::TESForm::LookupByID(part.ref)));
				continue;
			}
			std::optional<core::DisplayBinding> before;
			if (it != displays.end()) {
				before = *it;
			} else {
				core::DisplayBinding created;
				created.ref = *partRef;
				created.kind = part.kind;
				displays.push_back(std::move(created));
				it = std::prev(displays.end());
			}
			if (core::LearnDisplay(*it, part.kind, *contents)) {
				changed = true;
				count += contents->size();
				previous.emplace_back(*partRef, std::move(before));
			} else if (!before) {
				displays.erase(it);  // nothing new: no entry made for it
			}
		}
		if (!changed) {
			return;
		}
		SaveLayout(*home);
		UI().OnHomeChanged();
		const auto what = count == 0 ? "empty"s : std::format("{} item{}", count, count == 1 ? "" : "s");
		logger::info("Learn: {} in {} placed by hand: {} (Auto-fill leaves it as it is)", name, home->name, what);
		const auto undoSeconds = Settings::GetSingleton().GetSorting().learnUndoSeconds;
		if (undoSeconds > 0) {
			_displayUndo = PendingDisplayUndo{ a_cellId, name, std::move(previous), std::chrono::steady_clock::now() + std::chrono::seconds(undoSeconds) };
			Notify(ui::Notice::Remember, std::format("Dova Stash: {} learned ({}). {}: undo", name, what, HotkeyName()));
		} else {
			Notify(ui::Notice::Remember, std::format("Dova Stash: {} learned ({})", name, what));
		}
	}

	void Controller::ClearMannequinMode(RE::FormID a_cellId, const core::FormRef& a_mannequin)
	{
		auto* home = Registry().CurrentIf(a_cellId);
		if (!home || !home->layout || home->layoutBroken) {
			return;
		}
		auto* binding = home->layout->FindDisplay(a_mannequin);
		if (!binding || binding->ignored) {
			return;
		}
		core::ForgetLearnedDisplay(*binding);
		binding->set.reset();
		binding->only = false;
		binding->items.clear();
		binding->unparsedItems.clear();
		binding->outfit.clear();
		SaveLayout(*home);
		RedressMannequin(a_cellId, a_mannequin);
	}

	void Controller::OpenMannequinInventory(RE::FormID a_cellId, const core::FormRef& a_mannequin)
	{
		auto* home = Registry().CurrentIf(a_cellId);
		if (!home) {
			Notify("Dova Stash: you are no longer in that home", true);
			return;
		}
		auto* ref = game::LookupRef(a_mannequin);
		auto* player = game::Player();
		const auto found = ref ? game::DisplayAt(ref) : std::nullopt;
		if (!ref || !player || !found || found->kind != core::DisplayKind::Mannequin || !game::DisplayAvailable(*found)) {
			Notify("Dova Stash: mannequin is not available here", true);
			return;
		}
		// The page closes first: a bare activation 150 ms later was dropped while it was still closing (nothing opened).
		// Opened with Actor.OpenInventory(true), as the mannequin's script does: activating it from code opened nothing.
		ActivateWatched(ref, player, [](RE::TESObjectREFR* a_ref) { return game::PapyrusOpenInventory(a_ref); });
	}

	void Controller::SaveMannequinOutfit(RE::FormID a_cellId, const core::FormRef& a_mannequin, const std::string& a_name)
	{
		auto* home = Registry().CurrentIf(a_cellId);
		if (!home || !home->layout) {
			return;
		}
		if (home->layoutBroken) {
			Notify("Dova Stash: this home's setup file is broken (see DovaStash.log)", true);
			return;
		}
		auto&      store = home::Store::Get();
		auto*      ref = game::LookupRef(a_mannequin);
		const auto found = ref ? game::DisplayAt(ref) : std::nullopt;
		auto*      binding = home->layout->FindDisplay(a_mannequin);
		const auto fill = home->layout->FillDisplays(Settings::GetSingleton().GetSorting().FillMode());
		const bool autoUsed = !binding && found && core::DisplayAutoUsed(fill, core::DisplayKind::Mannequin, false, false);
		if (!found || found->kind != core::DisplayKind::Mannequin || (!binding && !autoUsed) || (binding && binding->ignored)) {
			return;  // the card offers Save only on a mannequin in use
		}
		const auto name = DisplayName(ref, core::DisplayKind::Mannequin);
		std::vector<core::FormRef> pieces;
		for (auto* obj : game::DisplayHolds(*found)) {
			if (auto f = game::ToFormRef(obj); f && std::ranges::find(pieces, *f) == pieces.end()) {
				pieces.push_back(std::move(*f));
			}
		}
		if (pieces.empty() && binding) {
			// Wearing nothing (its pieces are not here yet): its own outfit, or what it learned, is what gets a name.
			const auto& own = binding->IsLearned() ? *binding->learned : core::HasOwnOutfit(*binding) ? binding->items : pieces;
			for (const auto& f : own) {
				if (std::ranges::find(pieces, f) == pieces.end()) {
					pieces.push_back(f);
				}
			}
		}
		if (pieces.empty()) {
			Notify(std::format("Dova Stash: {} is not wearing anything to save", name), true);
			return;
		}
		if (const auto why = core::OutfitNameProblem(store.Outfits(), a_name)) {
			Notify("Dova Stash: " + *why, true);
			return;
		}
		auto        list = store.Outfits();
		core::Outfit outfit;
		outfit.id = core::NewOutfitId(a_name, [&](std::string_view a_id) { return core::FindOutfit(list, a_id) != nullptr; });
		outfit.name = a_name;
		while (!outfit.name.empty() && std::isspace(static_cast<unsigned char>(outfit.name.back()))) {
			outfit.name.pop_back();
		}
		outfit.name.erase(0, outfit.name.find_first_not_of(" \t"));
		outfit.pieces = pieces;
		list.outfits.push_back(outfit);
		if (const auto why = store.SaveOutfits(std::move(list))) {
			Notify("Dova Stash: outfit not saved: " + *why, true);
			return;
		}
		if (!binding) {
			core::DisplayBinding b;
			b.ref = a_mannequin;
			b.label = name;
			home->layout->displays.push_back(std::move(b));
			binding = &home->layout->displays.back();
		}
		core::WearOutfit(*binding, outfit);
		SaveLayout(*home);
		logger::info("Mannequin {} in {}: saved outfit {} ({}, {} pieces)", game::Describe(ref), home->name, outfit.id, outfit.name, pieces.size());
		Notify(ui::Notice::Remember, std::format("Dova Stash: saved outfit {} ({} piece{})", outfit.name, pieces.size(), pieces.size() == 1 ? "" : "s"));
	}

	void Controller::UseOutfit(RE::FormID a_cellId, const core::FormRef& a_mannequin, const std::string& a_id)
	{
		auto* home = Registry().CurrentIf(a_cellId);
		if (!home || !home->layout) {
			return;
		}
		if (home->layoutBroken) {
			Notify("Dova Stash: this home's setup file is broken (see DovaStash.log)", true);
			return;
		}
		const auto* saved = core::FindOutfit(home::Store::Get().Outfits(), a_id);
		if (!saved) {
			Notify("Dova Stash: that outfit is no longer saved", true);
			return;
		}
		const auto outfit = *saved;
		auto*      ref = game::LookupRef(a_mannequin);
		const auto name = DisplayName(ref, core::DisplayKind::Mannequin);
		auto*      binding = home->layout->FindDisplay(a_mannequin);
		if (binding && binding->ignored) {
			Notify(std::format("Dova Stash: {} isn't used", name), true);
			return;
		}
		if (!binding) {
			SetDisplayUsed(a_cellId, a_mannequin, true);  // with every check Use makes
			home = Registry().CurrentIf(a_cellId);
			binding = home && home->layout ? home->layout->FindDisplay(a_mannequin) : nullptr;
			if (!binding || binding->ignored) {
				return;
			}
		}
		core::WearOutfit(*binding, outfit);
		SaveLayout(*home);
		logger::info("Mannequin {} in {}: wears saved outfit {} ({} pieces)", game::Describe(ref), home->name, outfit.id, outfit.pieces.size());
		Notify(ui::Notice::Dress, std::format("Dova Stash: {} outfit set to {}", name, outfit.name));
		if (ref && ref->GetParentCell() && ref->GetParentCell()->GetFormID() == a_cellId) {
			RedressMannequin(a_cellId, a_mannequin);  // what it wears that is not the outfit goes to the containers first
		}
	}

	void Controller::RenameOutfit(const std::string& a_id, const std::string& a_name)
	{
		auto& store = home::Store::Get();
		auto  list = store.Outfits();
		auto* outfit = core::FindOutfit(list, a_id);
		if (!outfit) {
			return;
		}
		if (const auto why = core::OutfitNameProblem(list, a_name, a_id)) {
			Notify("Dova Stash: " + *why, true);
			return;
		}
		const auto before = outfit->name;
		const auto first = a_name.find_first_not_of(" \t");
		outfit->name = a_name.substr(first, a_name.find_last_not_of(" \t") - first + 1);  // OutfitNameProblem: not blank
		if (const auto why = store.SaveOutfits(std::move(list))) {
			Notify("Dova Stash: outfit not renamed: " + *why, true);
			return;
		}
		logger::info("Outfits: {} renamed from {} to {}", a_id, before, a_name);
		UI().OnHomeChanged();
	}

	void Controller::DeleteOutfit(RE::FormID a_cellId, const std::string& a_id)
	{
		auto& store = home::Store::Get();
		auto  list = store.Outfits();
		const auto it = std::ranges::find(list.outfits, a_id, &core::Outfit::id);
		if (it == list.outfits.end()) {
			return;
		}
		const auto name = it->name;
		list.outfits.erase(it);
		if (const auto why = store.SaveOutfits(std::move(list))) {
			Notify("Dova Stash: outfit not deleted: " + *why, true);
			return;
		}
		// This home's mannequins keep the pieces; only the link goes (other homes' links name nothing from now on).
		if (auto* home = Registry().CurrentIf(a_cellId); home && home->layout && !home->layoutBroken) {
			bool changed = false;
			for (auto& d : home->layout->displays) {
				if (d.outfit == a_id) {
					d.outfit.clear();
					changed = true;
				}
			}
			if (changed) {
				SaveLayout(*home);
			}
		}
		logger::info("Outfits: deleted {} ({})", a_id, name);
		Notify(ui::Notice::Remove, std::format("Dova Stash: deleted outfit {}", name));
	}

	void Controller::RestoreOutfits()
	{
		if (!home::Store::Get().RestoreOutfits()) {
			Notify("Outfits not restored (see DovaStash.log)", true);
		}
	}

	void Controller::SetFillDisplays(RE::FormID a_cellId, std::optional<core::DisplayFill> a_fill, std::optional<core::DisplayFill> a_manual)
	{
		auto* home = Registry().CurrentIf(a_cellId);
		if (!home || !home->layout) {
			return;
		}
		if (home->layoutBroken) {
			Notify("Dova Stash: this home's setup file is broken (see DovaStash.log)", true);
			return;
		}
		const auto before = home->layout->fillDisplays;
		const auto beforeManual = home->layout->manualFill;
		home->layout->fillDisplays = a_fill ? std::optional{ core::DisplayFillBits(static_cast<int>(*a_fill)) } : std::nullopt;
		home->layout->manualFill = a_fill ? a_manual : std::nullopt;
		if (home->layout->fillDisplays == before && home->layout->manualFill == beforeManual) {
			return;
		}
		SaveEdit(*home, home->cell, { ui::Notice::Fill,
			[fill = home->layout->fillDisplays, manual = home->layout->manualFill, name = home->name](const core::Layout& a_saved) {
				if (a_saved.fillDisplays != fill || a_saved.manualFill != manual) {
					return ""s;
				}
				const auto sorting = Settings::GetSingleton().GetSorting();
				logger::debug("Displays: {} enabled {}, Fill now only {}{}", name,
					display::FillKindsText(a_saved.FillDisplays(sorting.FillMode())),
					display::FillKindsText(manual.value_or(sorting.ManualFill())), fill ? "" : " (from settings)");
				return fill ? "Dova Stash: display settings saved for this home"s : "Dova Stash: using default display settings"s;
			} }, EditKind::FillSettings);
	}

	void Controller::UseDisplays(RE::FormID a_cellId, const std::vector<core::FormRef>& a_displays)
	{
		auto* home = Registry().CurrentIf(a_cellId);
		if (!home || !home->layout) {
			return;
		}
		if (home->layoutBroken) {
			Notify("Dova Stash: this home's setup file is broken (see DovaStash.log)", true);
			return;
		}
		auto&       layout = *home->layout;
		std::vector<core::FormRef> added;
		for (const auto& display : a_displays) {
			if (layout.FindDisplay(display)) {
				continue;  // listed: used already, or turned off by the player
			}
			const auto* container = layout.FindContainer(display);
			if (layout.IsAnyMaster(display) || (container && !container->ignored)) {
				continue;  // storage, not a display
			}
			auto* ref = game::LookupRef(display);
			const auto found = ref ? game::DisplayAt(ref) : std::nullopt;
			core::DisplayBinding binding;
			binding.ref = display;
			binding.label = game::DisplayName(ref, found ? std::optional{ found->kind } : std::nullopt);
			layout.displays.push_back(std::move(binding));
			added.push_back(display);
		}
		if (added.empty()) {
			return;
		}
		RecordDisplayItems(layout);
		const auto first = added.front();
		SaveEdit(*home, first, { ui::Notice::Fill, [added = std::move(added), name = home->name](const core::Layout& a_saved) {
			const auto count = std::ranges::count_if(added, [&](const core::FormRef& ref) {
				const auto* binding = a_saved.FindDisplay(ref);
				return binding && !binding->ignored && !binding->IsLearned();
			});
			if (!count) {
				return ""s;
			}
			logger::info("{} display(s) in {} used now (panel)", count, name);
			return std::format("Dova Stash: {} display{} used now", count, count == 1 ? "" : "s");
		} }, EditKind::DisplayBatch);
	}

	void Controller::Browse(RE::FormID a_cellId, const core::FormRef& a_container)
	{
		auto* home = Registry().CurrentIf(a_cellId);
		if (!home) {
			Notify("Dova Stash: you are no longer in that home", true);
			return;
		}
		auto* ref = UsableContainer(*home, a_container);  // tells the player why it can't be used
		auto* player = game::Player();
		if (!ref || !player) {
			return;
		}
		ActivateWatched(ref, player);
	}

	// Opens a ref's ContainerMenu by activating it as the player (a container, or a mannequin's inventory): waits for the
	// game to settle, retries the console's way, and says so when nothing opened. Shared by Open and Dress by hand.
	void Controller::ActivateWatched(RE::TESObjectREFR* ref, RE::PlayerCharacter* player, std::function<bool(RE::TESObjectREFR*)> a_open)
	{
		// Default activation of a container by the player opens its ContainerMenu, exactly as if the player had
		// walked up to it. An activation while a ContainerMenu is still closing is dropped by the game, so it waits
		// for the last close to settle first (BrowseSettled, up to 3 s). Activated on the main thread (a task); if no
		// ContainerMenu shows 3 s later (a big container can take a few seconds; a paused menu still closing does not
		// count), it is activated once more the console's way ("activate player") unless the lid is already
		// opening. In that case the same 8 s are spent waiting for the original activation instead.
		using Clock = std::chrono::steady_clock;
		using Step = std::function<void(int, int, bool)>;  // (activations left, paused waits left, activate now)
		// When the same animated container is reopened immediately, ActivateRef can deliver the
		// activation event without starting Open. Use the reliable console route once, up front.
		// Decide before settle so a slow closing animation cannot change the chosen route.
		const auto closed = Clock::time_point(Clock::duration(_containerClosedAt.load()));
		const bool reopen = !a_open && ref->GetFormID() == _lastClosedContainer && Clock::now() - closed < std::chrono::seconds(3) &&
		                    game::IsContainerRef(ref) && ref->GetSequence("Open");
		auto                 step = std::make_shared<Step>();
		std::weak_ptr<Step>  weak = step;
		*step = [this, weak, target = RE::NiPointer<RE::TESObjectREFR>(ref), player, name = game::RefName(ref), load = _loadSerial,
					opens = _containerOpens.load(), open = std::move(a_open), reopen,
					retryAt = Clock::time_point{}, watchOnlyUntil = std::optional<Clock::time_point>{}](int a_retries, int a_waits, bool a_activate) mutable {
			auto self = weak.lock();
			if (!self || load != _loadSerial) {
				return;
			}
			if (a_activate && (_containerOpens.load() != opens || LidMoving(target.get(), "Open"))) {
				// Another activation may already have arrived during settle.
				a_activate = false;
			}
			if (!a_activate) {
				auto* ui = RE::UI::GetSingleton();
				// It opened (and may have closed again since): never activate a second time.
				if (!ui || ui->IsMenuOpen(RE::ContainerMenu::MENU_NAME) || _containerOpens.load() != opens) {
					logger::debug("Browse: {} opened ({})", name, reopen ? "reopen activation" : (a_retries > 0 ? "activated" : "console activation"));
					return;
				}
				if (a_retries > 0 && (watchOnlyUntil || LidMoving(target.get(), "Open"))) {
					// Once we see Open, never issue another activation in the gap between the last
					// animation key and delivery of the menu event. Keep the original timeout budget.
					const auto now = Clock::now();
					if (!watchOnlyUntil) {
						watchOnlyUntil = std::max(now, retryAt) + std::chrono::seconds(8);
						logger::debug("Browse: {} is opening; waiting for its menu", name);
					}
					if (now < *watchOnlyUntil) {
						Later(std::chrono::milliseconds(500), [self, a_retries, a_waits]() { (*self)(a_retries, a_waits, false); });
						return;
					}
					a_retries = 0;
				}
				if (a_retries > 0 && Clock::now() < retryAt) {
					// Sample before the timeout too. A short Open can finish while a busy UI is
					// still preparing the inventory. Its final resting pose alone tells us nothing.
					Later(std::chrono::milliseconds(250), [self, a_retries, a_waits]() { (*self)(a_retries, a_waits, false); });
					return;
				}
				if (ui->GameIsPaused() && a_waits > 0) {
					--a_waits;  // another menu still pauses the game: the activation may be waiting for it to close
				} else if (a_retries > 0) {
					logger::info("Browse: {} did not open ({}); activating it the console's way", name, ActivationState());
					--a_retries;
					a_activate = true;
				} else {
					logger::info("Browse: {} did not open ({})", name, ActivationState());
					Notify(std::format("Dova Stash: {} did not open", name), true);
					return;
				}
			}
			if (a_activate) {
				if (reopen) {
					logger::debug("Browse: activating recently closed {:08X} once", target->GetFormID());
					ConsoleActivate(target.get());
					watchOnlyUntil = Clock::now() + std::chrono::seconds(11);
					Later(std::chrono::milliseconds(250), [self, a_retries, a_waits]() { (*self)(a_retries, a_waits, false); });
					return;
				} else if (a_retries > 0 && open) {
					if (!open(target.get())) {
						logger::info("Browse: {} could not be opened its own way; activating it", name);
						target->ActivateRef(player, 0, nullptr, 1, false);
					}
				} else if (a_retries > 0) {
					target->ActivateRef(player, 0, nullptr, 1, false);  // as the game's own activation and ObjectReference.Activate
					if (target->GetSequence("Open")) {
						retryAt = Clock::now() + std::chrono::seconds(3);
						Later(std::chrono::milliseconds(250), [self, a_retries, a_waits]() { (*self)(a_retries, a_waits, false); });
						return;
					}
				} else {
					ConsoleActivate(target.get());
				}
			}
			Later(std::chrono::milliseconds(a_retries > 0 ? 3000 : 8000), [self, a_retries, a_waits]() { (*self)(a_retries, a_waits, false); });
		};
		// The settle deadline includes the longer wait for the same container to finish closing.
		using Settle = std::function<void(Clock::time_point)>;
		auto                  settle = std::make_shared<Settle>();
		std::weak_ptr<Settle> weakSettle = settle;
		*settle = [this, weakSettle, step, target = RE::NiPointer<RE::TESObjectREFR>(ref), load = _loadSerial, reopen](Clock::time_point a_deadline) {
			auto self = weakSettle.lock();
			if (!self || load != _loadSerial) {
				return;
			}
			if (!BrowseSettled(reopen) || LidMoving(target.get(), "Close")) {
				if (Clock::now() < a_deadline) {
					Later(std::chrono::milliseconds(100), [self, a_deadline]() { (*self)(a_deadline); });
					return;
				}
				logger::debug("Browse: activating although the game is not settled ({})", ActivationState());
			}
			(*step)(1, 5, true);
		};
		RunWhenContainerMenuClosed([settle]() {
			SKSE::GetTaskInterface()->AddTask([settle]() { (*settle)(Clock::now() + std::chrono::seconds(3)); });
		});
	}

	bool Controller::BrowseSettled(bool a_reopen) const
	{
		auto*       ui = RE::UI::GetSingleton();
		const auto* controls = RE::ControlMap::GetSingleton();
		if (!ui || ui->IsMenuOpen(RE::ContainerMenu::MENU_NAME) || ui->GameIsPaused() || (controls && !controls->IsActivateControlsEnabled())) {
			return false;
		}
		const auto closed = std::chrono::steady_clock::time_point(std::chrono::steady_clock::duration(_containerClosedAt.load()));
		const auto elapsed = std::chrono::steady_clock::now() - closed;
		if (elapsed < std::chrono::milliseconds(a_reopen ? 1000 : 500)) {
			return false;
		}
		// With long frames the game can advance much less than a second in 1000 ms of
		// wall time. Reopening the same chest then interrupts its unfinished closing cycle.
		// Only use the calendar during this short interval, and tolerate frozen clocks.
		if (a_reopen && elapsed < std::chrono::seconds(3)) {
			const auto* calendar = RE::Calendar::GetSingleton();
			if (calendar && calendar->timeScale && calendar->GetTimescale() > 0.0f) {
				const auto hours = calendar->GetHour() - _closedGameHour;
				return hours < 0.0f || hours * 3600.0f >= calendar->GetTimescale();
			}
		}
		return true;
	}

	std::string Controller::ActivationState() const
	{
		auto*       ui = RE::UI::GetSingleton();
		const auto* controls = RE::ControlMap::GetSingleton();
		std::string menus;
		if (ui) {
			for (const auto& [menuName, entry] : ui->menuMap) {
				if (ui->IsMenuOpen(menuName.c_str())) {
					menus += (menus.empty() ? "" : ", ") + std::string(menuName.c_str());
				}
			}
		}
		const auto since = std::chrono::steady_clock::now() - std::chrono::steady_clock::time_point(std::chrono::steady_clock::duration(_containerClosedAt.load()));
		return std::format("paused {}, activate controls {}, open menus: {}, last container close {} ms ago", ui && ui->GameIsPaused() ? "yes" : "no",
			controls && controls->IsActivateControlsEnabled() ? "on" : "off", menus.empty() ? "none"s : menus,
			std::chrono::duration_cast<std::chrono::milliseconds>(since).count());
	}

	// --- manager actions ----------------------------------------------------------------------------

	void Controller::UseTemplate(RE::FormID a_cellId, std::string_view a_source)
	{
		auto* home = Registry().CurrentIf(a_cellId);
		if (!home) {
			Notify("Dova Stash: you are no longer in that home", true);
			return;
		}
		if (const auto* best = home->BestTemplate(); best && best->source == a_source) {
			UseTemplate(a_cellId);
			return;
		}
		if (home->layoutBroken) {
			Notify("Dova Stash: this home's setup file is broken (see DovaStash.log)", true);
			return;
		}
		// Only templates the resolver found eligible for this cell (cell match + requirements met).
		const auto                     templates = home::Store::Get().Templates();
		const core::TemplateCandidate* chosen = nullptr;
		for (const auto index : home->resolution.alternatives) {
			if (index < templates.size() && templates[index].source == a_source) {
				chosen = &templates[index];
				break;
			}
		}
		if (!chosen) {
			Notify("Dova Stash: that template is not available for this home", true);
			return;
		}
		if (!Registry().ApplyTemplate(*home, *chosen)) {
			if (!home::Store::Get().LayoutPending(home->cell)) {
				Notify("Dova Stash: could not apply the template (see DovaStash.log)", true);
			}
			return;
		}
		if (RecordDisplayItems(*home->layout)) {
			SaveLayout(*home);
		}
		if (!home->dirty) {
			Notify(ui::Notice::Template, SetupEnabledText(chosen->layout.name, CheckSetupContainers(*home)));
		}
		SyncHomeWarningBanner();
		SortHomeStock(a_cellId);
	}

	void Controller::SetTemplateHidden(RE::FormID a_cellId, std::string_view a_source, bool a_hidden)
	{
		auto* home = Registry().CurrentIf(a_cellId);
		if (!home || !home->layout) {
			return;
		}
		if (home->layoutBroken) {
			Notify("Dova Stash: this home's setup file is broken (see DovaStash.log)", true);
			return;
		}
		std::string name(a_source);
		for (const auto& t : home::Store::Get().Templates()) {
			if (core::IEquals(t.source, a_source)) {
				name = t.layout.name;
				break;
			}
		}
		if (!Registry().SetTemplateHidden(*home, a_source, a_hidden)) {
			if (!home::Store::Get().LayoutPending(home->cell)) {
				Notify("Dova Stash: could not change this home's templates (see DovaStash.log)", true);
			}
			return;
		}
		Notify(a_hidden ? ui::Notice::Hide : ui::Notice::Add, a_hidden ? std::format("Dova Stash: {} removed from this home", name) : std::format("Dova Stash: {} added back to this home", name));
	}

	void Controller::SetLabel(RE::FormID a_cellId, const core::FormRef& a_container, std::string a_label)
	{
		auto* home = Registry().CurrentIf(a_cellId);
		if (!home || !home->layout) {
			return;
		}
		auto* ref = game::LookupRef(a_container);
		if (!ref) {
			return;
		}

		// The name lives in the layout (`names`, DESIGN §6.4), never in the save: hooks::refnames answers the game's
		// GetDisplayFullName with it, so every UI that asks the reference for its name shows it (activate prompt,
		// QuickLoot, our lists) and a template exported from the home carries it. Without that detour (VR) it is also
		// put on the reference, as a cache nothing marks for the save. An empty name restores the game's one; either way
		// a name the save carries from before (a player-set ExtraTextDisplayData) comes off. Names compare exactly:
		// "master" -> "Master" is a rename. The setup's label (the manager's descriptive name) is not touched.
		if (home->layoutBroken) {
			Notify("Dova Stash: this home's setup file is broken (see DovaStash.log)", true);
			return;
		}
		auto&      layout = *home->layout;
		auto       label = Trim(a_label);
		const bool restored = label.empty();
		const bool master = layout.IsAnyMaster(a_container);
		if (!restored && !master && !layout.FindContainer(a_container) && !UsableContainer(*home, a_container)) {
			return;
		}
		const auto named = layout.names.find(a_container);
		const bool namesChanged = restored ? named != layout.names.end() : named == layout.names.end() || named->second != label;
		if (restored) {
			layout.names.erase(a_container);
		} else {
			layout.names[a_container] = label;
		}
		const bool hooked = hooks::refnames::Hooked();
		if (hooked && game::ClearSavedRefName(ref)) {
			logger::debug("{}: name the save carried taken off", game::Describe(ref));
		}
		const bool saved = !namesChanged || SaveLayout(*home);
		// With the detour, saving the layout published the new name; without it, the reference gets it now.
		const auto shown = hooked ? game::RefName(ref) : game::SetRefName(ref, restored ? std::string_view{} : std::string_view{ label });
		integrations::quickloot::Refresh();
		if (!saved) {
			return;
		}
		if (restored) {
			logger::info("{}: custom name removed (shows \"{}\")", game::Describe(ref), shown);
			label = shown;
		} else if (shown != label) {
			// Only without the detour: the game keeps one spelling of a name while anything holds it (its string pool
			// ignores case). The layout has the name asked for all the same.
			logger::warn("{}: renamed to \"{}\", but the game shows \"{}\" (that spelling is in use elsewhere)", game::Describe(ref), label, shown);
			Notify(std::format("Dova Stash: the game kept the name \"{}\" (in use elsewhere)", shown), true);
			return;
		} else {
			logger::info("{}: renamed to \"{}\"", game::Describe(ref), label);
		}
		if (!namesChanged && !restored) {
			return;
		}
		Notify(ui::Notice::Rename, master ? std::format("Dova Stash: master container is now \"{}\"", label) : std::format("Dova Stash: renamed to \"{}\"", label));
	}

	void Controller::ForgetLearned(RE::FormID a_cellId, const core::FormRef& a_container)
	{
		auto* home = Registry().CurrentIf(a_cellId);
		if (!home || !home->layout) {
			return;
		}
		const auto removed = std::erase_if(home->layout->learned, [&](const auto& a_pair) { return a_pair.second == a_container; });
		if (removed == 0) {
			return;
		}
		if (!SaveLayout(*home)) {
			return;
		}
		const auto* binding = home->layout->FindContainer(a_container);
		const auto  label = binding ? binding->label : a_container.ToString();
		logger::info("{}: forgot {} learned destination(s)", label, removed);
		Notify(ui::Notice::Remove, std::format("Dova Stash: forgot {} learned item{} for {}", removed, removed == 1 ? "" : "s", label));
	}

	void Controller::RemoveLearned(RE::FormID a_cellId, const core::FormRef& a_item)
	{
		auto* home = Registry().CurrentIf(a_cellId);
		if (!home || !home->layout) {
			return;
		}
		if (home->layout->learned.erase(a_item) > 0) {
			logger::info("Learned destination of {} removed", a_item.ToString());
			SaveLayout(*home);
		}
	}

	void Controller::ForgetStaleLearned(RE::FormID a_cellId)
	{
		auto* home = Registry().CurrentIf(a_cellId);
		if (!home || !home->layout) {
			return;
		}
		auto&      layout = *home->layout;
		const auto removed = std::erase_if(layout.learned, [&](const auto& a_pair) {
			const auto* c = layout.FindContainer(a_pair.second);
			return !c || c->ignored || layout.IsAnyMaster(a_pair.second);
		});
		if (removed == 0) {
			Notify(ui::Notice::Remove, "Dova Stash: nothing to forget", ui::Outcome::Nothing);
			return;
		}
		if (!SaveLayout(*home)) {
			return;
		}
		logger::info("{}: forgot {} learned item(s) whose container is no longer used", home->name, removed);
		Notify(ui::Notice::Remove, std::format("Dova Stash: forgot {} learned item{}", removed, removed == 1 ? "" : "s"));
	}

	void Controller::AcceptSuggestion(RE::FormID a_cellId, const core::FormRef& a_container, const std::string& a_category)
	{
		auto* home = Registry().CurrentIf(a_cellId);
		if (!home || !home->layout) {
			return;
		}
		if (home->layoutBroken) {
			Notify("Dova Stash: this home's setup file is broken (see DovaStash.log)", true);
			return;
		}
		const core::ItemLookup lookup = [](const core::FormRef& a_form) -> std::optional<core::ItemInfo> {
			auto*          form = game::LookupForm(a_form);
			auto*          object = form ? form->As<RE::TESBoundObject>() : nullptr;
			core::ItemInfo info;
			if (!object || !game::FillBaseInfo(info, object)) {
				return std::nullopt;
			}
			info.count = 1;
			return info;
		};
		const auto pruned = core::AcceptSuggestion(*home->layout, a_container, a_category, home::Store::Get().Categories(), lookup);
		if (!pruned) {
			return;  // master, ignored or unknown: nothing changed
		}
		SaveLayout(*home);
		UI().OnHomeChanged();
		const auto* binding = home->layout->FindContainer(a_container);
		const auto  label = binding && !binding->label.empty() ? binding->label : game::RefName(game::LookupRef(a_container));
		logger::info("{}: bound {} from a suggestion ({} learned item(s) now covered by it dropped)", label, a_category, *pruned);
		Notify(ui::Notice::Add, std::format("Dova Stash: {} now takes {}", label, ui::CategoryName(a_category)));
	}

	void Controller::DeclineSuggestion(RE::FormID a_cellId, const core::FormRef& a_container, const std::string& a_category)
	{
		auto* home = Registry().CurrentIf(a_cellId);
		if (!home || !home->layout || home->layoutBroken) {
			return;
		}
		if (core::DeclineSuggestion(*home->layout, a_container, a_category)) {
			SaveLayout(*home);
			UI().OnHomeChanged();
			logger::info("{}: {} declined for {} (not asked again)", home->name, a_category, a_container.ToString());
		}
	}

	void Controller::ClearDeclined(RE::FormID a_cellId, const core::FormRef& a_container, const std::string& a_category)
	{
		auto* home = Registry().CurrentIf(a_cellId);
		if (!home || !home->layout || home->layoutBroken) {
			return;
		}
		if (core::ClearDeclined(*home->layout, a_container, a_category) > 0) {
			SaveLayout(*home);
			UI().OnHomeChanged();
			logger::info("{}: suggestion(s) for {} may be asked again", home->name, a_container.ToString());
		}
	}

	void Controller::SetKeep(RE::FormID a_cellId, std::optional<core::KeepConfig> a_keep, bool a_clear)
	{
		auto* home = Registry().CurrentIf(a_cellId);
		if (!home || !home->layout) {
			return;
		}
		if (home->layoutBroken) {
			Notify("Dova Stash: this home's setup file is broken (see DovaStash.log)", true);
			return;
		}
		const auto* before = home->layout->keep ? &*home->layout->keep : nullptr;
		if (!a_clear && core::KeepDropsAllRules(before, a_keep ? &*a_keep : nullptr)) {
			// Never lose a rule (2026-12-10: leaving a keep-rule editor sent an empty set and wiped a home's rules).
			logger::warn("Keep rules of {}: refused a save that drops every rule of the home's own without the player removing the last one ({})",
				home->name, before ? core::KeepConfigToJson(*before).dump() : "none"s);
			Notify("Dova Stash: keep rules not changed (see DovaStash.log)", true);
			UI().OnHomeChanged();  // the menu shows the rules as they still are
			return;
		}
		if (!a_keep) {
			home->layout->keep.reset();
			if (SaveLayout(*home)) {
				Notify(ui::Notice::Done, "Dova Stash: keep rules saved (every home's apply here)");
			}
			return;
		}

		core::Diagnostics diags;
		auto              parsed = NormalizeKeep(std::move(*a_keep), diags);
		home::Store::LogDiagnostics(diags, "Keep rules");
		if (!parsed) {
			Notify("Dova Stash: keep rules not saved (see DovaStash.log)", true);
			return;
		}
		home->layout->keep = std::move(*parsed);
		if (!SaveLayout(*home)) {
			return;
		}
		core::Diagnostics catDiags;
		core::ValidateLayoutCategories(*home->layout, home::Store::Get().Categories(), home->name, catDiags);
		home::Store::LogDiagnostics(catDiags, "Keep rules");
		const auto warnings = diags.Items().size() + catDiags.Items().size();
		Notify(ui::Notice::Done, warnings == 0 ? "Dova Stash: keep rules saved"s :
									std::format("Dova Stash: keep rules saved ({} warning{}, see DovaStash.log)", warnings, warnings == 1 ? "" : "s"));
	}

	void Controller::SetGlobalKeep(core::KeepConfig a_keep, bool a_clear)
	{
		if (const auto& before = home::Store::Get().GlobalKeep(); !a_clear && core::KeepDropsAllRules(&before, &a_keep)) {
			logger::warn("Keep defaults: refused a save that drops every rule without the player removing the last one ({})", core::KeepConfigToJson(before).dump());
			Notify("Dova Stash: default keep rules not changed (see DovaStash.log)", true);
			return;
		}
		core::Diagnostics diags;
		auto              parsed = NormalizeKeep(std::move(a_keep), diags);
		home::Store::LogDiagnostics(diags, "Keep defaults");
		if (!parsed || !home::Store::Get().SaveGlobalKeep(std::move(*parsed))) {
			Notify("Dova Stash: default keep rules not saved (see DovaStash.log)", true);
			return;
		}
		Notify(ui::Notice::Done, "Dova Stash: default keep rules saved (all homes)");
	}

	void Controller::ReloadTemplates()
	{
		home::Store::Get().ReloadTemplates();
		Registry().RefreshTemplates();
		UI().OnTemplatesChanged();
		UI().OnHomeChanged();
	}

	Controller::ExportResult Controller::ExportTemplate(RE::FormID a_cellId, const ExportRequest& a_request)
	{
		ExportResult result;
		auto*        home = Registry().CurrentIf(a_cellId);
		if (!home || !home->layout) {
			result.message = "You are no longer in that home, or it is not set up.";
			return result;
		}
		result.name = Trim(a_request.name);
		if (result.name.empty()) {
			result.message = "Enter a template name.";
			return result;
		}
		if (!IsValidUtf8(result.name)) {
			result.message = "The name has characters that can't be saved; use another one.";
			return result;
		}
		auto author = Trim(a_request.author);
		if (author.empty() || !IsValidUtf8(author)) {
			author = PlayerName();
		}

		const auto stem = core::TemplateFileStem(result.name);
		result.source = std::format("{}{}.json", core::kUserTemplatePrefix, stem);
		// The player data folder (DESIGN §6.5, §6.6): out of Data, so clearing MO2's overwrite folder never deletes it.
		const auto path = home::Store::PlayerFile("Templates/User") / (stem + ".json");
		result.path = home::Store::PathText(path);

		// A file of that name: read its version (the new one is one patch higher) and whose home it is.
		std::error_code ec;
		const bool      exists = std::filesystem::exists(path, ec);
		if (ec) {
			logger::error("Template export: cannot check {}: {}", result.path, ec.message());
			result.message = std::format("Could not check {} (see DovaStash.log).", result.path);
			return result;
		}
		std::optional<core::Layout> existing;
		if (exists) {
			core::Diagnostics ignored;  // an unreadable file is still replaced (after its backup)
			try {
				existing = core::LoadLayoutFile(path, result.source, ignored);
			} catch (const std::exception& e) {
				logger::warn("Template export: cannot read {}: {}", result.path, e.what());
			}
			if (existing) {
				result.existingVersion = existing->version;
				result.existingOtherHome = existing->cell && *existing->cell != home->cell;
			}
		}
		result.version = Trim(a_request.version);
		if (result.version.empty()) {
			result.version = existing ? core::NextPatchVersion(existing->version) : "1.0.0"s;
		}
		if (exists && !a_request.overwrite) {
			result.status = ExportResult::Status::Exists;
			// The page's question (Yes / No).
			result.message = std::format("Replace the template \"{}\"? {}{} is saved as v{}; the old file is backed up.{}", result.name, result.source,
				result.existingVersion.empty() ? ""s : std::format(" (v{})", result.existingVersion), result.version,
				result.existingOtherHome ? " It is the template of another home."s : ""s);
			logger::debug("Template export: {} exists, asking before replacing it", result.path);
			return result;
		}
		if (exists && !home::Store::BackupFile(path, "Template export")) {
			result.message = std::format("Could not back up {}; nothing was written (see DovaStash.log).", result.path);
			return result;
		}

		auto layout = *home->layout;
		layout.cell = home->cell;  // the cell being edited decides the home, as for saving
		auto tpl = core::ExportAsTemplate(layout, { .learnedAsForms = a_request.learnedAsForms }, &result.learnedKept);
		if (const auto carried = core::CarryFilters(tpl, home::Store::Get().Categories()); carried > 0) {
			logger::debug("Template export: carries {} filter(s)", carried);  // DESIGN §7.3
		}
		if (const auto carried = core::CarryOutfits(tpl, home::Store::Get().Outfits()); carried > 0) {
			logger::debug("Template export: carries {} saved outfit(s)", carried);  // DESIGN §8.4
		}
		tpl.name = result.name;
		tpl.author = author;
		tpl.version = result.version;

		bool ok = false;
		try {
			ok = core::SaveLayoutFile(path, tpl);
		} catch (const std::exception& e) {
			logger::error("Template export to {} failed: {}", result.path, e.what());
		}
		if (!ok) {
			logger::error("Template export to {} failed", result.path);
			result.message = std::format("Could not write {} (see DovaStash.log).", result.path);
			return result;
		}

		core::Diagnostics diags;
		core::ValidateTemplate(tpl, result.source, diags);
		core::ValidateLayoutCategories(tpl, home::Store::Get().Categories(), result.source, diags);
		home::Store::LogDiagnostics(diags, "Template export");
		for (const auto& d : diags.Items()) {
			result.warnings.push_back(d.ToString());
		}
		logger::info("Exported {} as template \"{}\" v{} by {} to {} ({} container(s), {} display(s), {} learned item(s) {}, requires {})", home->name, tpl.name,
			tpl.version, tpl.author, result.path, tpl.containers.size(), tpl.displays.size(),
			a_request.learnedAsForms ? result.learnedKept : layout.learned.size(), a_request.learnedAsForms ? "kept as item bindings" : "left out",
			tpl.requiredPlugins.size());

		// Offered right away: scan the templates again and resolve this home against them.
		ReloadTemplates();
		home = Registry().CurrentIf(a_cellId);
		const auto templates = home::Store::Get().Templates();
		const auto offered = [&](std::size_t a_index) { return a_index < templates.size() && core::IEquals(templates[a_index].source, result.source); };
		const bool here = home && ((home->resolution.chosen && offered(*home->resolution.chosen)) || std::ranges::any_of(home->resolution.alternatives, offered));
		const auto missing = core::MissingRequirements(tpl, game::LoadedPlugins());
		std::string missingText;
		for (const auto& p : missing) {
			missingText += missingText.empty() ? p : ", " + p;
		}
		if (!missing.empty()) {
			// The layout still names forms of a plugin that is gone (kept, never deleted): the template
			// requires it, so it is offered where that plugin is loaded, not in this game.
			result.warnings.push_back(std::format("Not offered in this game: it requires {} (not loaded).", missingText));
			logger::warn("Template export: {} requires {}, which is not loaded; it is not offered in this game", result.source, missingText);
		}

		result.status = ExportResult::Status::Ok;
		result.message = here ? std::format("Saved to {}. This home offers it now.", result.path) : std::format("Saved to {}.", result.path);
		if (result.learnedKept > 0) {
			result.message += std::format(" {} learned item{} kept as fixed item bindings.", result.learnedKept, result.learnedKept == 1 ? "" : "s");
		}
		logger::debug("Template export: {} is {}offered in {}", result.source, here ? "" : "not ", home ? home->name : "(left the home)"s);
		const auto  warnings = result.warnings.size();
		std::string extras;
		if (result.learnedKept > 0) {
			extras = std::format("incl. {} learned item{}", result.learnedKept, result.learnedKept == 1 ? "" : "s");
		}
		if (warnings > 0) {
			extras += std::format("{}{} warning{}, see DovaStash.log", extras.empty() ? "" : ", ", warnings, warnings == 1 ? "" : "s");
		}
		Notify(ui::Notice::Share, extras.empty() ? std::format("Dova Stash: saved as template \"{}\"", tpl.name) :
		                                           std::format("Dova Stash: saved as template \"{}\" ({})", tpl.name, extras));
		return result;
	}
}
