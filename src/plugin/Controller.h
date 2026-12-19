#pragma once

// "What does the hotkey mean here?" (DESIGN §5) plus every player-facing action.
//
// Threading: every method runs on the main thread. Event sinks and the input sink only enqueue
// (SKSE::GetTaskInterface()->AddTask) calls into the Controller; message-box callbacks arrive through
// the same queue. Actions take the cell id captured when the menu was opened and do nothing if the
// player has since left that cell.

#include "Game/Displays.h"
#include "Settings.h"
#include "Sort/SortEngine.h"
#include "UI/Prisma/PrismaStashUI.h"

namespace dova
{
	namespace sort::selling
	{
		struct Quote;
	}

	class Controller
	{
	public:
		[[nodiscard]] static Controller& Get();

		// kDataLoaded: data, the Prisma UI view.
		void Init();
		// The in-game UI: Prisma UI's page (DESIGN §10.3).
		[[nodiscard]] ui::PrismaStashUI& UI();

		// --- triggers (main thread) ------------------------------------------------------------------
		void OnHotkey(RE::RefHandle a_crosshairTarget);
		// A quick key (modifier + key, Input/InputHandler.h) in a set-up home: the verb runs on the whole home, as its menu
		// runs it (Sell asks first unless [Selling] bConfirmSell is off). Outside one the input hook leaves the key alone.
		void OnQuickKey(Settings::QuickVerb a_verb);
		// The hotkey held down (`a_tab` "containers") or a tab's letter chord (K+C, K+D, K+L, K+H, K+S): the manager on
		// that tab in a set-up home; elsewhere the hotkey's own job (settings outside a home).
		void OpenManager(std::string_view a_tab, RE::RefHandle a_crosshairTarget = 0);
		// The search chord (modifier + iQuickSearch): the spotlight, a search bar over the game (docs/PRISMA-UI.md §4.5).
		// In a set-up home it searches the home and Settings; anywhere else Settings only.
		void OpenSearch();
		// `a_source`: what queued it ("actor cell", "cell loaded", "load game"); one change sends up to three.
		void OnCellMaybeChanged(std::string_view a_source);
		// The player activated a door (`a_door`; a load door leads to `a_linked`, 0 for a plain door; TESActivateEvent,
		// before the move) in the set-up home they are in: Restock runs right then, with every container of the home in
		// reach, when the door is marked Restock when used, or, unmarked, when Restock on leaving is on and the load door
		// leads out of the home (core::DecideDoorRestock, DESIGN §8.7).
		void OnDoorActivated(RE::FormID a_door, RE::FormID a_linked);
		void OnContainerMenuOpened(RE::FormID a_target);
		void OnContainerMenuClosed();
		// QuickLoot IE closed or switched away from `a_container` (0 = unknown/LootMenu closed): kicks off any
		// deferred master arrival sort once neither QuickLoot IE nor SkyUI ContainerMenu is active on it.
		void OnQuickLootClosed(RE::FormID a_container);
		// Any item entering a master or area master (player, QuickLoot, script, follower, console, another container):
		// true when `a_container` is a master of the current home; schedules a Distribute once arrivals settle and
		// neither QuickLoot IE nor SkyUI ContainerMenu is active on it.
		bool OnMasterArrival(RE::FormID a_container);
		// A display::Fill job finished in `a_cellId`: runs a follow-up arrival pass if items arrived while displays were busy.
		void OnDisplayFillFinished(RE::FormID a_cellId);
		// Player -> container transfer (TESContainerChangedEvent) — candidate for learning.
		void OnItemStored(RE::FormID a_container, RE::FormID a_baseObject);
		// Container -> player transfer: an item a script hands back right after Dova Stash stored it.
		// `a_byHand`: the player took it through a loot menu (QuickLoot IE), which is never a script.
		void OnItemReturned(RE::FormID a_container, RE::FormID a_baseObject, bool a_byHand = false);
		void OnSaveGame();
		// Coalesce busy layout writes per home. The delayed task captures no setup data.
		void ScheduleLayoutRetry(const core::FormRef& a_cell, std::size_t a_attempt = 0);
		bool ConfirmSavedEdits(const core::FormRef& a_cell, const core::Layout& a_layout, bool a_retry);
		// Player-wide files outlive the current game. The callback returns true when finished.
		static void SchedulePlayerFileRetry(std::function<bool(bool)> a_retry, std::size_t a_attempt = 0);
		// kPreLoadGame / kNewGame (messaging thread, like OnSaveGame): forget everything that belongs
		// to the save being left — the open container, learn/undo/suggestion state and arrivals waiting
		// to be sorted. Pending Later callbacks are invalidated by bumping their serials, so a sort or
		// a category question scheduled in the old save can never fire in the new one.
		void OnPreLoadGame();

		// --- actions (main thread; all validate a_cellId against the current cell) --------------------
		// `a_source`: Distribute only, the master (default) or an area master to distribute.
		void RunOperation(RE::FormID a_cellId, sort::Op a_op, std::string a_pattern = {}, std::optional<core::FormRef> a_source = std::nullopt);
		void MakeMaster(RE::FormID a_cellId, const core::FormRef& a_container);
		// `a_area` (the container's cell) an extra area of a multi-cell home: makes `a_container` that area's master
		// (`cells[].master`, DESIGN §6.7), forgetting its binding and learned items as MakeMaster does. The main cell:
		// MakeMaster.
		void MakeAreaMaster(RE::FormID a_cellId, const core::FormRef& a_container, const core::FormRef& a_area);
		void UseTemplate(RE::FormID a_cellId);
		// In a cell another home's template lists, with no setup anywhere (PrismaStashUI::OpenPartOfPrompt): that template
		// set up from here for its main cell (HomeRegistry::ApplyTemplateToMainCell); this cell is then an area of it.
		void UsePartOfTemplate(RE::FormID a_cellId);
		void ResetHome(RE::FormID a_cellId);
		// Brings back a copy of this home's setup kept outside Data (DESIGN §6.6): `a_backup` is one of
		// Store::HomeBackups (anything else is refused); empty means the latest copy. The current setup file,
		// if any, is backed up first. A copy that does not load is never used (the HUD says so).
		void RestoreBackup(RE::FormID a_cellId, std::filesystem::path a_backup = {});
		void ToggleCategory(RE::FormID a_cellId, const core::FormRef& a_container, const std::string& a_pattern);
		// The category picker's Done (docs/PRISMA-UI.md §2): `a_remove` out, `a_add` in, one save.
		void ChangeCategories(RE::FormID a_cellId, const core::FormRef& a_container, std::span<const std::string> a_add, std::span<const std::string> a_remove);
		void ClearCategories(RE::FormID a_cellId, const core::FormRef& a_container);
		// The player's filters (DESIGN §7.3; the category picker's Advanced builder). SaveFilter adds a filter (no id)
		// or changes one, and binds a new one to `a_container`; DeleteFilter takes the filter out of Filters.json, only
		// once nothing uses it (HomeRegistry::FilterUses: every home, the global keep rules), and refuses otherwise;
		// RemoveFilterUse takes it off one container or display of this home and nothing else (the builder's Remove from
		// here); RestoreFilters brings back the copy of Filters.json outside Data. The HUD says what went wrong.
		void SaveFilter(RE::FormID a_cellId, const std::optional<core::FormRef>& a_container, core::FilterSpec a_spec, bool a_enableStorage);
		void DeleteFilter(RE::FormID a_cellId, const std::string& a_id);
		void RemoveFilterUse(RE::FormID a_cellId, const core::FormRef& a_ref, const std::string& a_id);
		void RestoreFilters();
		void SetIgnored(RE::FormID a_cellId, const core::FormRef& a_container, bool a_ignored);
		// The sell chest (DESIGN §8.8). Marking one only changes the setup: nothing is sold and no default category
		// is added.
		void SetSellChest(RE::FormID a_cellId, const core::FormRef& a_container, bool a_sell);
		// "Sell now": works out the sale (one sell chest, or every one of the home) and asks ("Sell 14 items for 862
		// gold?": Sell, Look inside, Cancel); Sell sells exactly that (SellConfirmed), Cancel runs `a_onNo` (the hotkey
		// menu it came from; none from the panel). Look inside opens a sell chest with something to sell (the
		// `a_look`-th of them, so asking again after it steps to the next) and asks again when it closes, with the
		// total worked out anew. [Selling] bConfirmSell off: sells at once. Waits for an open container menu to close.
		void SellNow(RE::FormID a_cellId, std::optional<core::FormRef> a_chest, std::function<void()> a_onNo = {}, std::size_t a_look = 0);
		// Keep the whole approved quote until the container menu closes and the fresh sale can be compared.
		void SellConfirmed(RE::FormID a_cellId, std::optional<core::FormRef> a_chest, sort::selling::Quote a_quote);
		// The last sale of the session, bought back for the same gold (asks first; BuyBackConfirmed does it; No runs
		// `a_onNo`, as for SellNow).
		void BuyBack(RE::FormID a_cellId, std::function<void()> a_onNo = {});
		void BuyBackConfirmed(RE::FormID a_cellId);
		// Takes the container out of the layout: its entry (categories, explicit items, label) and the
		// learned destinations pointing at it go; what is inside stays. Not the master. Unlike Ignore,
		// nothing is kept, so Learn may add it again when items are put in by hand.
		// `a_notify` false: no "removed" line (Empty to master says what happened in its own).
		void RemoveContainer(RE::FormID a_cellId, const core::FormRef& a_container, bool a_notify = true);
		// Remove from setup's Empty to master: moves what the container holds to the home's master (sort::EmptyToMaster),
		// then, only once the move has run, removes it as RemoveContainer does. When the move can't run (the master or
		// the container out of reach) nothing moves and nothing is removed. One notice with the result.
		void RemoveContainerToMaster(RE::FormID a_cellId, const core::FormRef& a_container);
		void RecoverContents(RE::FormID a_cellId, const core::FormRef& a_container, std::int32_t a_confirmed);
		// Displays (DESIGN §8.4): only the ones the layout uses are filled, by Deposit and Sort all (or Fill
		// now). Turning one off keeps it in the layout as ignored (nothing is taken down).
		void SetDisplayUsed(RE::FormID a_cellId, const core::FormRef& a_display, bool a_used);
		// Racks and mannequins: the categories they take, like a container's (none: anything that fits).
		void ToggleDisplayCategory(RE::FormID a_cellId, const core::FormRef& a_display, const std::string& a_pattern);
		void ChangeDisplayCategories(RE::FormID a_cellId, const core::FormRef& a_display, std::span<const std::string> a_add, std::span<const std::string> a_remove);
		void FillDisplay(RE::FormID a_cellId, const core::FormRef& a_display);
		// Mannequins: swap armor immediately (stashes non-matching worn armor back to Dova Stash, then fills
		// the newly chosen set / category / custom outfit), stash all worn armor, remember the currently worn
		// outfit as a Custom outfit (`items` + `only`), switch back to Auto/Category, or open its inventory to
		// dress by hand (auto-learned on close when bLearn is on).
		// Only the Redress command passes true. Mode and outfit edits follow the home's timing.
		void RedressMannequin(RE::FormID a_cellId, const core::FormRef& a_mannequin, bool a_asked = false);
		void StashMannequinArmor(RE::FormID a_cellId, const core::FormRef& a_mannequin);
		void RememberMannequinOutfit(RE::FormID a_cellId, const core::FormRef& a_mannequin, bool a_fromHandClose = false);
		void ClearMannequinMode(RE::FormID a_cellId, const core::FormRef& a_mannequin);
		void OpenMannequinInventory(RE::FormID a_cellId, const core::FormRef& a_mannequin);
		// Saved outfits (core/Outfit.h, DESIGN §8.4): SaveMannequinOutfit saves what the mannequin wears under `a_name`
		// (Outfits.json) and makes it the mannequin's outfit (nothing moves); UseOutfit makes a saved outfit the mannequin's
		// and redresses it (Redress's safe moves); RenameOutfit and DeleteOutfit change the list only: a mannequin keeps the
		// pieces it was given, and Delete drops this home's links to it. The HUD says what went wrong.
		void SaveMannequinOutfit(RE::FormID a_cellId, const core::FormRef& a_mannequin, const std::string& a_name);
		void UseOutfit(RE::FormID a_cellId, const core::FormRef& a_mannequin, const std::string& a_id);
		void RenameOutfit(const std::string& a_id, const std::string& a_name);
		void DeleteOutfit(RE::FormID a_cellId, const std::string& a_id);
		void RestoreOutfits();
		// The panel's "Use all racks" (Displays page): adds the displays that are not in the layout yet, as
		// SetDisplayUsed does, with one save and one line. Ones the layout lists (used, or turned off) stay as
		// they are; a case the layout uses for storage is skipped. Nothing is moved.
		void UseDisplays(RE::FormID a_cellId, const std::vector<core::FormRef>& a_displays);
		// Enabled types and which ones wait for Fill now. Reset both to follow Settings.
		void SetFillDisplays(RE::FormID a_cellId, std::optional<core::DisplayFill> a_fill, std::optional<core::DisplayFill> a_manual = std::nullopt);
		// The player changed a display by hand (display::watch, or a display's container menu closing; DESIGN §8.4,
		// Learned displays): it learns what it holds now (core::LearnDisplay; a shield plaque's occupied slots), so Dova Stash
		// leaves it as placed. Nothing when learning is off, the home has no setup, the display is used for storage, or it
		// learned exactly that already. One notice, with the hotkey's undo for iLearnUndoSeconds.
		void LearnDisplayByHand(RE::FormID a_cellId, const game::FoundDisplay& a_display);
		// Writes the home's setup file (display::watch, after a put back finished).
		bool SaveHomeLayout(home::Home& a_home) { return SaveLayout(a_home); }
		// A door's mark (DESIGN §8.7): Always restocks whenever the player takes it, Never skips Restock on leaving
		// there, Auto takes the mark off. Saved in the setup's "doors" with the door's name as its label.
		void SetDoorRestock(RE::FormID a_cellId, const core::FormRef& a_door, core::DoorRestock a_mark);
		// Opens the container's real ContainerMenu (SkyUI and the player's icon mods draw it), from
		// anywhere in the home.
		void Browse(RE::FormID a_cellId, const core::FormRef& a_container);
		// Multi-cell homes (DESIGN §6.7). Adds the player's cell (`a_cellId`) to the home they just came from
		// (HomeRegistry::OfferArea, checked again here); no items are moved. `a_label`: the name the player gave
		// the area (the area card asks for it); empty keeps the cell's own name.
		void AddArea(RE::FormID a_cellId, std::string a_label = {});
		// Names an extra area of the home ("Grounds"); empty brings the cell's own name back. Not the main cell.
		void RenameArea(RE::FormID a_cellId, const core::FormRef& a_area, std::string a_label);
		// Takes an extra cell out of the home's layout (its containers stay listed, out of reach); not the main cell.
		void RemoveArea(RE::FormID a_cellId, const core::FormRef& a_area);

		// --- manager actions (main thread, validate a_cellId like the actions above) ---------
		// Applies a specific eligible template for this cell (by TemplateCandidate::source).
		void UseTemplate(RE::FormID a_cellId, std::string_view a_source);
		// Removes a template from this home (`a_hidden`: no longer offered, chosen or applied here; the file stays) or
		// adds it back (HomeRegistry::SetTemplateHidden). Needs a setup: the list lives in it.
		void SetTemplateHidden(RE::FormID a_cellId, std::string_view a_source, bool a_hidden);
		void SetLabel(RE::FormID a_cellId, const core::FormRef& a_container, std::string a_label);
		// Drops every learned destination that points at `a_container`.
		void ForgetLearned(RE::FormID a_cellId, const core::FormRef& a_container);
		// Drops the learned destination of one base form.
		void RemoveLearned(RE::FormID a_cellId, const core::FormRef& a_item);
		// Drops the learned destinations whose container is no longer used: not in the setup, ignored, or the
		// master (the panel's Learned tab, DESIGN §8.6). Entries for containers that are merely unavailable
		// right now (unbuilt, out of reach) stay.
		void ForgetStaleLearned(RE::FormID a_cellId);
		// Category suggestions (DESIGN §8.6, core/Learning.h). Accept binds the category to the container and
		// drops the learned entries it covers; Decline remembers the No in the layout (never asked again);
		// ClearDeclined forgets a No (the panel's "Ask again"; empty category: every No for the container).
		void AcceptSuggestion(RE::FormID a_cellId, const core::FormRef& a_container, const std::string& a_category);
		void DeclineSuggestion(RE::FormID a_cellId, const core::FormRef& a_container, const std::string& a_category);
		void ClearDeclined(RE::FormID a_cellId, const core::FormRef& a_container, const std::string& a_category);
		// The suggestion the panel shows for a container, if any (main thread; the live layout).
		[[nodiscard]] std::optional<core::CategorySuggestion> SuggestionFor(home::Home& a_home, const core::FormRef& a_container);
		// Replaces the layout's keep block (nullopt = remove it, i.e. use the global defaults only). Never lose a rule: a
		// save that would drop every rule the home has of its own (core::KeepDropsAllRules) needs `a_clear`, the player's
		// explicit removal of the last one; without it the save is refused and logged.
		void SetKeep(RE::FormID a_cellId, std::optional<core::KeepConfig> a_keep, bool a_clear = false);
		// Keep defaults for every home (Data/SKSE/Plugins/DovaStash/Settings.json). The same guard, with `a_clear`.
		void SetGlobalKeep(core::KeepConfig a_keep, bool a_clear = false);

		struct ExportRequest
		{
			std::string name;
			std::string author;   // empty: the player character's name ("Player" if it has none)
			std::string version;  // empty: 1.0.0, or the replaced file's version with the patch bumped
			bool        overwrite{ false };
			// Learned destinations become fixed item bindings (core::ExportOptions::learnedAsForms), so the
			// items go to the same containers for anyone using the template. On in every UI by default.
			bool learnedAsForms{ true };
		};
		struct ExportResult
		{
			enum class Status : std::uint8_t
			{
				Ok,
				Exists,  // the file exists and overwrite was false: ask, then retry with overwrite
				Failed
			};
			Status                   status{ Status::Failed };
			std::string              name;      // the template's name (trimmed)
			std::string              path;      // the template file (UTF-8), in the player data folder (DESIGN §6.6)
			std::string              source;    // "Templates/User/<stem>.json"
			std::string              version;   // written, or (Exists) the version it would get
			std::string              existingVersion;           // Exists: the file's version ("" if unreadable)
			bool                     existingOtherHome{ false };  // Exists: the file is a template for another home
			std::size_t              learnedKept{ 0 };  // Ok: learned items written as item bindings
			std::string              message;   // one line for the UI
			std::vector<std::string> warnings;  // template lint (ValidateTemplate / categories), plugins not loaded
		};
		// "Save as template" (the manager's Home tab): writes this home's
		// layout as a shareable template to Data/SKSE/Plugins/DovaStash/Templates/User/<stem>.json
		// (core::ExportAsTemplate: learned destinations as item bindings or dropped, see learnedAsForms;
		// requires = every referenced plugin). A file
		// that is replaced is backed up first (timestamped .bak). The templates are then scanned again and
		// the home re-resolved, so "Use template" offers it at once. Notifies the HUD on success.
		[[nodiscard]] ExportResult ExportTemplate(RE::FormID a_cellId, const ExportRequest& a_request);

		[[nodiscard]] static std::string HotkeyName();

		// A line for the player: a toast on Prisma UI's page led by the icon of what it is about (`a_icon`, ui::Notice), the
		// HUD without Prisma UI. Main thread. `a_outcome`: Nothing dims the icon (nothing to do); Failed, the action did not
		// happen (the warning mark, shown red). Logged as "Notify: <text>".
		void Notify(ui::Notice a_icon, std::string_view a_message, ui::Outcome a_outcome = ui::Outcome::Done);
		// A failure (`a_failed`: the warning mark) or a hint (the info mark).
		void Notify(std::string_view a_message, bool a_failed = false);

		// Settings page (main thread): validates, applies and saves to the INI. Everything takes effect
		// immediately. No restart needed.
		void ApplySettings(Settings::Values a_values);

	private:
		Controller() = default;

		// Runs `a_fn` once no ContainerMenu is open (DESIGN §8.2: never sort while one is open), polling
		// every 100 ms for up to ~5 s.
		void RunWhenContainerMenuClosed(std::function<void()> a_fn, int a_retries = 50);
		// Browse: a ContainerMenu that just closed has settled (none open, nothing pauses the game, activation
		// controls on, 500 ms since the close or a second for the same animated container).
		// `a_open` replaces the first activation (Dress by hand opens the mannequin the way its script does).
		void               ActivateWatched(RE::TESObjectREFR* a_ref, RE::PlayerCharacter* a_player, std::function<bool(RE::TESObjectREFR*)> a_open = {});
		[[nodiscard]] bool BrowseSettled(bool a_reopen) const;
		// What may keep an activation from opening a menu, for the log ("paused no, activate controls on, ...").
		[[nodiscard]] std::string ActivationState() const;

		// Sell's Look inside: opens `a_open` (a sell chest) and asks SellNow's question again when it closes.
		void LookInsideSellChest(RE::FormID a_cellId, std::optional<core::FormRef> a_chest, std::function<void()> a_onNo, std::size_t a_next, const core::FormRef& a_open);
		// The hotkey aimed at a display (game::DisplayAt): opens its menu and returns true.
		bool OpenDisplayMenu(home::Home& a_home, RE::TESObjectREFR* a_target);
		// SetDisplayUsed on a shield plaque (game::PlaqueSlots): every slot on or off together, with the plaque's
		// categories; one save, one notice.
		void SetPlaqueUsed(home::Home& a_home, std::span<const game::FoundDisplay> a_slots, bool a_used);
		// The hotkey in a cell that is no home but can join the home the player came from: the area card.
		void OpenAreaPrompt(const home::HomeRegistry::AreaOffer& a_offer);
		// Binding for `a_container`, created (as a plain managed container) if needed.
		core::ContainerBinding* EnsureBinding(home::Home& a_home, const core::FormRef& a_container);
		// Container ref by FormRef if it is currently usable in this home; notifies the reason otherwise.
		RE::TESObjectREFR* UsableContainer(home::Home& a_home, const core::FormRef& a_container);
		// The home's own stock (sort::stock, DESIGN §8.1a), queued until no container menu is open: the whole home after a
		// setup (once: the setup's setupSorted mark), or `a_only` (a new sell chest, a container's first role). One notice
		// when something moved.
		void SortHomeStock(RE::FormID a_cellId, std::optional<core::FormRef> a_only = std::nullopt);

		// Sort on arrival (DESIGN §8.1): waits until neither QuickLoot IE nor SkyUI ContainerMenu is active on
		// `a_source` (and no paused ContainerMenu is open), then distributes from `a_source`.
		[[nodiscard]] bool IsMasterUIOpen(const home::Home& a_home, const core::FormRef& a_source, const char** a_reason = nullptr) const;
		[[nodiscard]] bool CrosshairOnMaster(const home::Home& a_home, const core::FormRef& a_source) const;
		void               ScheduleArrivalCheck(RE::FormID a_cellId, const core::FormRef& a_source, std::chrono::milliseconds a_delay);
		void               SortArrivals(RE::FormID a_cellId, const core::FormRef& a_source);
		// Learn feedback: batches "this container now holds X" into one notification per burst (with the
		// undo offer when iLearnUndoSeconds > 0).
		void ReportLearned(const std::string& a_container, const std::string& a_item);
		// Undo (DESIGN §8.6): the hotkey within the window after a learn forgets the whole batch. True when
		// the press was consumed. The window starts with the HUD line and again when the container closes.
		bool TryUndoLearn();
		void OpenUndoWindow();
		// Category suggestion (DESIGN §8.6): asked once the container is closed and the undo window has
		// passed, never during a sort; a No is remembered in the layout.
		void ScheduleSuggestion();
		void AskSuggestion(std::uint64_t a_serial);

		// Saves the layout and lets UI surfaces that show it (QuickLoot info bar) refresh.
		bool SaveLayout(home::Home& a_home);
		// Keep one outstanding edit per target and setting. Re-evaluate its message against the
		// saved layout, returning empty when a later change superseded it. Never capture game pointers.
		struct EditNotice
		{
			ui::Notice icon;
			std::function<std::string(const core::Layout&)> message;
		};
		enum class EditKind { Binding, Display, FillSettings, DisplayBatch, Sell, Categories };
		std::map<core::FormRef, std::map<std::pair<core::FormRef, EditKind>, EditNotice>> _editNotices;
		void SaveEdit(home::Home& a_home, const core::FormRef& a_target, EditNotice a_notice, EditKind a_kind = EditKind::Binding);
		// Scans the templates again, re-resolves the current home and tells the UIs (after an export).
		void ReloadTemplates();
		// Without Prisma UI every menu is out of reach: says so on the HUD (kNeedsPrismaUI) and returns true.
		bool NeedsPrismaUI();
		// Persistent unfocused HUD warning banner for active home category issues (missing category mod like OCF,
		// missing custom filters, unknown categories). Syncs on home entry / layout changes; dismissed by the hotkey.
		void SyncHomeWarningBanner();
		bool TryAcknowledgeWarning();

		struct ActiveWarning
		{
			core::FormRef cell;
			std::string   signature;
		};
		std::optional<ActiveWarning> _activeWarning;

		// Bumped by OnPreLoadGame: a RunWhenContainerMenuClosed retry chain started in the save being left
		// (Distribute on master close, Browse, Fill now) stops instead of running in the next one.
		std::uint64_t _loadSerial{ 0 };
		std::set<core::FormRef> _layoutRetries;
		// The cell OnCellMaybeChanged last handled while it was attached, and when (steady clock): the other
		// triggers of the same change skip it (an unattached interior is handled again when it has loaded).
		RE::FormID                            _cellHandled{ 0 };
		std::chrono::steady_clock::time_point _cellHandledAt{};
		// Restock on leaving (DESIGN §8.7): the home the player is in, and when they have left one (CheckDeparture,
		// from OnCellMaybeChanged; reset by OnPreLoadGame).
		core::DepartureWatch _departures;
		void                 CheckDeparture(RE::TESObjectCELL* a_cell, bool a_loaded);
		// The last load door the player took in a set-up home with its mark (OnDoorActivated): the cell change it
		// makes leaves the restock to the door when it was marked (core::RestockAfterDoor). Dropped by the next change
		// of cell, by a game load, or after a minute.
		struct DoorTaken
		{
			core::FormRef                         home;  // the home's main cell
			RE::FormID                            cell{ 0 };  // the cell the door stands in
			core::DoorRestock                     mark{ core::DoorRestock::Auto };
			std::chrono::steady_clock::time_point at;
		};
		std::optional<DoorTaken> _doorTaken;
		std::atomic<std::uint64_t> _containerOpens{ 0 };  // ContainerMenus opened so far (Browse: did its activation open one?)
		// When the last ContainerMenu closed (steady clock ticks): Browse waits for that close to settle.
		std::atomic<std::int64_t> _containerClosedAt{ 0 };
		RE::FormID _lastClosedContainer{ 0 };
		float      _closedGameHour{ 0.0f };
		std::uint64_t                            _arrivalEpoch{ 0 };  // bumped on game load to invalidate pending arrival timers
		std::map<core::FormRef, std::uint64_t>   _arrivalSerials;     // per-master debounce serial
		RE::FormID                               _arrivalDeferredCell{ 0 };     // arrivals waiting for QuickLoot / ContainerMenu on the master to close
		std::set<core::FormRef>                  _arrivalDeferredSources;       // ... and the master(s) they arrived in
		RE::FormID                               _arrivalDisplayWaitCell{ 0 };  // arrivals that ran while display::Busy() was true
		std::set<core::FormRef>                  _arrivalDisplayWaitSources;
		std::uint64_t _learnSerial{ 0 };
		std::map<std::string, std::vector<std::string>> _learnBatch;  // container label -> item names
		RE::FormID                    _openContainer{ 0 };  // target of the open ContainerMenu (0 = none)

		// Undo: what the current learn batch changed (core::UndoLearn takes it back, newest first), the home it
		// belongs to, and until when the hotkey means "undo" (steady clock; nullopt = no window open).
		struct PendingUndo
		{
			RE::FormID                    cellId{ 0 };
			std::vector<core::LearnUndo>  learns;
			std::vector<std::string>      itemNames;
			std::optional<std::chrono::steady_clock::time_point> until;
		};
		std::optional<PendingUndo> _undo;
		// What a display held when the player opened it as a container (a mannequin's inventory, a case, a bookshelf): if
		// it holds something else when the menu closes, it is learned (LearnDisplayByHand, with the hotkey's undo).
		struct OpenDisplay
		{
			RE::FormID                                cellId{ 0 };
			game::FoundDisplay                        display;
			std::optional<std::vector<core::FormRef>> before;
		};
		std::optional<OpenDisplay> _openDisplay;
		// The entries a hand-placed display (or a shield plaque's slots) had before it was learned, for the hotkey's undo.
		struct PendingDisplayUndo
		{
			RE::FormID                                                           cellId{ 0 };
			std::string                                                          name;
			std::vector<std::pair<core::FormRef, std::optional<core::DisplayBinding>>> previous;  // nullopt: had no layout entry before
			std::chrono::steady_clock::time_point                                until;
		};
		std::optional<PendingDisplayUndo> _displayUndo;
		// Category suggestion waiting for the container to close (one at a time: the latest learn's).
		struct PendingSuggestion
		{
			RE::FormID    cellId{ 0 };
			core::FormRef container;
			std::string   category;
		};
		std::optional<PendingSuggestion> _suggestion;
		// Sell's Look inside: the sell chest opened to look in (its FormID), and the question to ask again when it closes.
		struct SellReview
		{
			RE::FormID                   cellId{ 0 };
			std::optional<core::FormRef> chest;  // what SellNow was asked to sell (nullopt: every sell chest)
			std::function<void()>        onNo;
			std::size_t                  next{ 0 };
			RE::FormID                   opened{ 0 };
		};
		std::optional<SellReview> _sellReview;
		std::uint64_t                    _suggestionSerial{ 0 };
		int                              _suggestionRetries{ 0 };  // AskSuggestion attempts for the pending question
	};
}
