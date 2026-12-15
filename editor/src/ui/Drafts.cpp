// Homes and drafts (docs/EDITOR.md §3.4, EDITOR-UX.md §2.4, §2.8): every player home of the active load order
// with its template status, a draft per home made by core::SuggestDraft (when the home is opened, or for all of
// them by "Draft all homes" on the worker), and the Draft panel: the open home's master with its reason, then per
// container the suggested categories as chips coloured by confidence (the reason in the tooltip), accepted or
// rejected straight on the template being made. Reviewed drafts stay in memory until saved ("Save N drafts...").

#include <algorithm>
#include <cctype>
#include <cfloat>
#include <format>
#include <tuple>
#include <unordered_map>

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <Windows.h>

#include <imgui.h>
#include <imgui_stdlib.h>

#include "Log.h"
#include "Util.h"
#include "dova/core/Template.h"
#include "home/TemplateFile.h"
#include "ui/App.h"
#include "ui/Common.h"

namespace fs = std::filesystem;

namespace dova::editor::ui
{
	using namespace detail;

	namespace
	{
		std::string Label(const core::DraftObject& a_o) { return a_o.name.empty() ? (a_o.editorId.empty() ? a_o.id : a_o.editorId) : a_o.name; }
	}

	std::string EditorApp::HomeStatus(const home::HomeEntry& a_home, bool* a_user, bool* a_autoDraft) const
	{
		if (!_homes) {
			return {};
		}
		auto list = _homes->templates.ForCell(_homes->lo->ToFormRef(a_home.cell));
		for (const auto& e : a_home.extra) {
			for (const auto* t : _homes->templates.ForCell(_homes->lo->ToFormRef(e.cell))) {
				if (std::ranges::find(list, t) == list.end()) {
					list.push_back(t);
				}
			}
		}
		// The player's own: Templates/User, the "Dova Stash Templates" mod, or the mod picked under Save to. An
		// auto-draft (DESIGN §6.8) is nobody's yet: the home still counts as without a template.
		auto       mine = [&](const home::KnownTemplate* t) { return t->user || (!_state.saveTarget.empty() && core::IEquals(t->origin, _state.saveTarget)); };
		auto       auto_ = [](const home::KnownTemplate* t) { return t->layout.autoDraft; };
		const bool user = std::ranges::any_of(list, [&](const home::KnownTemplate* t) { return !auto_(t) && mine(t); });
		const bool shipped = std::ranges::any_of(list, [&](const home::KnownTemplate* t) { return !auto_(t) && !mine(t); });
		if (a_user) {
			*a_user = user;
		}
		if (a_autoDraft) {
			*a_autoDraft = std::ranges::any_of(list, auto_);
		}
		return user && shipped ? "yours + shipped" : user ? "yours" : shipped ? "shipped" : "";
	}

	bool EditorApp::UnsavedDrafts() const
	{
		if (_homes) {
			for (std::size_t i = 0; i < _homes->entries.size(); ++i) {
				if (_homes->entries[i].reviewed && _state.StageOf(_homes->homes[i].cellRef) != HomeStage::Saved) {
					return true;
				}
			}
		}
		return false;
	}

	bool EditorApp::AnyUnsaved() const
	{
		return (_cell && _cell->dirty) || UnsavedDrafts();
	}

	bool EditorApp::OpenUnsaved() const
	{
		// A home of the rail keeps the changes to its draft (SyncCellToDraft); a template file keeps none.
		return _cell && _cell->dirty && (_cellDraft < 0 || !_cell->filePath.empty());
	}

	int EditorApp::SaveableDrafts() const
	{
		// As the Save drafts dialog counts: a draft with a master (something to sort into), of a home without a template.
		int n = 0;
		if (_homes) {
			for (std::size_t i = 0; i < _homes->homes.size(); ++i) {
				const auto& d = _homes->entries[i].draft;
				n += d && d->layout.master && HomeStatus(_homes->homes[i]).empty() ? 1 : 0;
			}
		}
		return n;
	}

	void EditorApp::ScanHomes()
	{
		if (!_ws) {
			return;
		}
		if (Busy()) {
			_homesRequested = true;
			Queue([this] { ScanHomes(); });
			return;
		}
		_homesRequested = true;
		LoadCategories();
		_progress = std::make_shared<Progress>();
		const Workspace*         ws = _ws.get();
		const core::CategorySet* cats = _categorySet ? &*_categorySet : nullptr;
		auto                     progress = _progress;
		StartJob("Finding homes", [this, ws, cats, progress]() -> std::function<void()> {
			const auto start = std::chrono::steady_clock::now();
			auto       data = std::make_shared<HomesData>();
			auto       setStage = [&](std::string a_stage) {
				std::scoped_lock lock(progress->mutex);
				// A stage change, not per plugin ("Reading the cells of X" logs once): shows where a slow scan sits.
				constexpr std::string_view perPlugin = "Reading the cells of ";
				const bool samePlugins = a_stage.starts_with(perPlugin) && progress->stage.starts_with(perPlugin);
				if (progress->stage != a_stage && !samePlugins) {
					Log("finding homes: {}", a_stage.starts_with(perPlugin) ? std::string("reading the plugins' cells") : a_stage);
				}
				progress->stage = std::move(a_stage);
			};
			setStage("opening the load order");
			data->lo = std::shared_ptr<esp::LoadOrder>(ws->OpenLoadOrder(data->errors, [&](std::size_t a_done, std::size_t a_total) {
				progress->done = a_done;
				progress->total = a_total;
			}));
			// The templates first: a cell one names is a home whatever the heuristics say.
			setStage("reading templates");
			data->templates = home::LoadTemplateIndex(*ws);
			const auto templateCells = home::TemplateCellsOf(*data->lo, data->templates);
			data->homes = home::FindAllHomes(
				*data->lo,
				[&](std::size_t a_done, std::size_t a_total, const std::string& a_stage) {
					progress->done = a_done;
					progress->total = a_total;
					setStage(a_stage);
				},
				nullptr, &templateCells);
			// The rail's storage summary: the containers and displays a template can use (HomeEntry counts every
			// container reference, respawning barrels and upgrade leftovers included).
			setStage("counting storage");
			data->storage.resize(data->homes.size());
			for (std::size_t i = 0; i < data->homes.size(); ++i) {
				const auto& h = data->homes[i];
				auto&       st = data->storage[i];
				std::vector<esp::FormKey> cells{ h.cell };
				for (const auto& x : h.extra) {
					cells.push_back(x.cell);
				}
				for (const auto& key : cells) {
					const auto cell = home::LoadCell(*data->lo, key, home::LoadCellOptions{ .resolveDoors = false });
					if (!cell) {
						continue;
					}
					for (const auto& r : cell->refs) {
						st.displays += home::UsableDisplay(r) ? 1 : 0;
						st.containers += home::UsableContainer(r) ? 1 : 0;
					}
				}
			}
			setStage("reading items");
			progress->total = 0;
			data->catalog = std::make_shared<esp::ItemCatalog>(esp::BuildItemCatalog(*data->lo));
			if (cats) {
				data->itemNames = home::BuildItemNameIndex(*data->catalog, *cats);
			}
			data->entries.resize(data->homes.size());
			data->ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count();
			Log("finding homes: {} homes in {} ms", data->homes.size(), data->ms);
			return [this, data]() {
				_homes = data;
				GroupHomes();
				// A rescan with a home open: the rail scrolls back to its row (the list was rebuilt from the top).
				if (_cell && _cell->lo) {
					const auto open = _cell->lo->ToFormRef(_cell->info.key).ToString();
					for (std::size_t i = 0; i < _homes->homes.size(); ++i) {
						const auto& h = _homes->homes[i];
						if (core::IEquals(h.cellRef, open) || std::ranges::any_of(h.extra, [&](const home::HomeEntry::Extra& x) { return core::IEquals(x.cellRef, open); })) {
							_railCursor = static_cast<int>(i);
							_railReveal = true;
							_railRevealFrames = 0;
							break;
						}
					}
				}
				ResolvePendingCell();
				if (_pendingDrafts) {
					// --drafts: the bulk draft, the rail showing the homes without a template.
					_pendingDrafts = false;
					_onlyWithoutTemplate = true;
					Queue([this] { StartBulkDraft(); });
				}
				if (_pendingHome) {
					Queue([this] {
						const auto wanted = *std::exchange(_pendingHome, std::nullopt);
						if (const auto i = home::FindHome(_homes->homes, wanted)) {
							if (!_pendingPanel && _onlyWithoutTemplate) {
								_pendingPanel = Panel::Draft;  // --drafts --home: its review
							}
							OpenHome(static_cast<int>(*i));
							return;
						}
						SetStatus("No home matches " + wanted, true);
						NoHomeMatches(wanted);
					});
				}
			};
		});
	}

	void EditorApp::Rescan()
	{
		if (!_ws) {
			return;
		}
		if (UnsavedDrafts() && !_confirmRescan) {
			_confirmRescan = true;  // DrawRescanPopup asks first
			return;
		}
		_confirmRescan = false;
		if (Busy()) {
			Queue([this] { Rescan(); });
			return;
		}
		SyncCellToDraft();
		// Meshes and textures are read again too (folders listed afresh, archives indexed again): what changed in
		// MO2 meanwhile shows the next time a cell opens.
		_assets.reset();
		Log("rescan: load order, loose files and archives read again");
		_homes.reset();
		_homeGroups.clear();
		_cellDraft = -1;  // the open cell keeps its template (and its dirty flag)
		_scans.clear();
		_selectedMod = -2;
		_bulkDone = false;
		_categoriesLoaded = false;
		ScanHomes();
	}

	void EditorApp::DrawRescanPopup()
	{
		if (_confirmRescan && !ImGui::IsPopupOpen("Rescan?")) {
			ImGui::OpenPopup("Rescan?");
		}
		if (ImGui::BeginPopupModal("Rescan?", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
			ImGui::TextUnformatted("Reviewed drafts are not saved");
			w::Muted("Read the load order again and drop them?");
			w::Spacer();
			// One look for the asks that lose work (w::ConfirmAsk): the verb first, in the error colour.
			const int answer = w::ConfirmAsk("Drop and rescan", "Keep them");
			if (answer == 1) {
				if (_homes) {
					for (auto& e : _homes->entries) {
						e.reviewed = false;
					}
				}
				ImGui::CloseCurrentPopup();
				Rescan();
			}
			if (answer == 2) {
				_confirmRescan = false;
				ImGui::CloseCurrentPopup();
			}
			ImGui::EndPopup();
		}
	}

	void EditorApp::StartBulkDraft()
	{
		if (!_ws) {
			return;
		}
		if (!_homes) {
			_pendingDrafts = true;  // after the scan
			if (!_homesRequested) {
				ScanHomes();
			}
			return;
		}
		if (Busy()) {
			Queue([this] { StartBulkDraft(); });
			return;
		}
		LoadCategories();
		SyncCellToDraft();
		// Every home the rail lists without a draft (ListedHomes': not those hidden for having no chest), on the worker; the
		// UI does not touch the load order meanwhile (one job at a time).
		std::vector<int> todo;
		for (std::size_t i = 0; i < _homes->homes.size(); ++i) {
			if (!_homes->entries[i].draft && !HomeHiddenEmpty(i)) {
				todo.push_back(static_cast<int>(i));
			}
		}
		if (todo.empty()) {
			// Nothing left to draft: said at once, no job and no bar.
			SetStatus(std::format("Every home has a draft · {} to save", SaveableDrafts()));
			return;
		}
		// The bar counts the rail's homes, those drafted before included, so it ends on the count the status then gives.
		_progress = std::make_shared<Progress>();
		_progress->total = std::max(ListedHomes(), todo.size());
		_progress->done = _progress->total - todo.size();
		auto                     homes = _homes;
		auto                     progress = _progress;
		const home::DraftContext ctx{ _categorySet ? &*_categorySet : nullptr, &_draftRules, &_homes->itemNames };
		const std::string        author = _templateAuthor;
		StartJob("Drafting all homes", [this, homes, progress, ctx, todo, author]() -> std::function<void()> {
			auto made = std::make_shared<std::vector<std::pair<int, std::unique_ptr<home::HomeDraft>>>>();
			for (const int i : todo) {
				auto d = std::make_unique<home::HomeDraft>(home::DraftHome(*homes->lo, homes->homes[static_cast<std::size_t>(i)], ctx));
				if (!author.empty()) {
					d->layout.author = author;
				}
				made->emplace_back(i, std::move(d));
				++progress->done;
			}
			return [this, homes, made]() {
				if (_homes != homes) {
					return;  // rescanned meanwhile
				}
				for (auto& [i, d] : *made) {
					auto& e = _homes->entries[static_cast<std::size_t>(i)];
					if (!e.draft) {
						e.problems = d->diagnostics;
						e.draft = std::move(d);
					}
				}
				_bulkDone = true;
				_bannerClosed = false;
				SetStatus(std::format("{} homes drafted · {} to save", ListedHomes(), SaveableDrafts()));  // the rail's count; the second is its banner's
			};
		});
	}

	EditorApp::DraftEntry& EditorApp::EnsureDraft(int a_index)
	{
		auto& e = _homes->entries[static_cast<std::size_t>(a_index)];
		const auto& h = _homes->homes[static_cast<std::size_t>(a_index)];
		if (!e.draft) {
			const home::DraftContext ctx{ _categorySet ? &*_categorySet : nullptr, &_draftRules, &_homes->itemNames };
			e.draft = std::make_unique<home::HomeDraft>(home::DraftHome(*_homes->lo, h, ctx));
			if (!_templateAuthor.empty()) {
				e.draft->layout.author = _templateAuthor;
			}
			e.problems = e.draft->diagnostics;
		}
		return e;  // "drafted" is said where the draft opens (OpenHome, Draft again, Use the draft), not for the Draft panel's comparison
	}

	void EditorApp::MarkDraftOpen()
	{
		if (_cellDraft >= 0 && _homes && static_cast<std::size_t>(_cellDraft) < _homes->homes.size()) {
			const auto& h = _homes->homes[static_cast<std::size_t>(_cellDraft)];
			_state.Advance(h.cellRef, h.name, HomeStage::Drafted);
		}
	}

	bool EditorApp::DraftExists() const
	{
		if (!_cell) {
			return false;
		}
		if (_cellDraft >= 0 && _homes) {
			return _homes->entries[static_cast<std::size_t>(_cellDraft)].draft != nullptr;
		}
		return _localDraft && _localDraftCell == _cell.get();
	}

	home::HomeDraft* EditorApp::OpenDraft()
	{
		if (!_cell) {
			return nullptr;
		}
		if (_cellDraft >= 0 && _homes) {
			auto& e = _homes->entries[static_cast<std::size_t>(_cellDraft)];
			if (!e.draft && !Busy()) {
				EnsureDraft(_cellDraft);
			}
			return e.draft.get();
		}
		// Not a home of the rail (any cell of a mod, a template file, --cell): a draft of the open cell.
		if (_localDraftCell != _cell.get() && !Busy()) {
			LoadCategories();
			auto d = std::make_unique<home::HomeDraft>();
			d->cells = { _cell->info };
			const home::DraftContext ctx{ _categorySet ? &*_categorySet : nullptr, &_draftRules, _homes ? &_homes->itemNames : nullptr };
			d->objects = home::BuildDraftObjects(*_cell->lo, d->cells, ctx.categories, &d->where);
			d->plan = core::SuggestDraft(d->objects, _draftRules, home::MakeDraftOptions(_cell->lo->Format(_cell->info.key), ctx));
			d->layout = home::LayoutFromPlan(*_cell->lo, d->cells, d->objects, d->plan, &_draftRules);
			d->diagnostics = home::ValidateDraft(d->layout, ctx.categories);
			_localDraft = std::move(d);
			_localDraftCell = _cell.get();
		}
		return _localDraftCell == _cell.get() ? _localDraft.get() : nullptr;
	}

	void EditorApp::DraftThisHome()
	{
		_panels.ShowInspector(_state.ui, true);
		if (_cell) {
			_panel = Panel::Draft;
			_showStart = false;
			return;
		}
		if (_homes && _railCursor >= 0) {
			_pendingPanel = Panel::Draft;
			OpenHome(_railCursor);
		}
	}

	void EditorApp::SetSuggestionOn(OpenCell& a_cell, home::HomeDraft& a_draft, std::size_t a_container, std::size_t a_suggestion, bool a_on)
	{
		auto& c = a_draft.plan.containers[a_container];
		auto& s = c.suggestions[a_suggestion];
		s.accepted = a_on;
		const auto ref = core::FormRef::Parse(a_draft.objects[c.object].id);
		if (!ref || a_cell.layout.IsMaster(*ref)) {
			return;
		}
		auto* b = a_cell.layout.FindContainer(*ref);
		if (!b) {
			if (!a_on) {
				return;
			}
			core::ContainerBinding nb;
			nb.ref = *ref;
			nb.label = Label(a_draft.objects[c.object]);
			a_cell.layout.containers.push_back(std::move(nb));
			b = &a_cell.layout.containers.back();
			_acceptMade.insert(ref->ToString());  // listed by this accept: a reject that empties it takes it out again
		}
		const auto has = std::ranges::find(b->categories, s.pattern);
		if (a_on && has == b->categories.end()) {
			b->categories.push_back(s.pattern);
		} else if (!a_on && has != b->categories.end()) {
			b->categories.erase(has);
		}
		// Accepted then rejected: the entry the accept made goes, so the template is what it was (and clean again).
		if (!a_on && b->categories.empty() && b->forms.empty() && b->note.empty() && !b->ignored && !b->sell && _acceptMade.erase(ref->ToString()) > 0) {
			std::erase_if(a_cell.layout.containers, [&](const core::ContainerBinding& x) { return x.ref == *ref; });
		}
	}

	void EditorApp::AcceptAll()
	{
		auto* d = OpenDraft();
		if (!d || !_cell) {
			return;
		}
		for (std::size_t ci = 0; ci < d->plan.containers.size(); ++ci) {
			for (std::size_t si = 0; si < d->plan.containers[ci].suggestions.size(); ++si) {
				if (d->plan.containers[ci].suggestions[si].lostTo.empty() && !d->plan.containers[ci].ignored) {
					SetSuggestionOn(*_cell, *d, ci, si, true);
				}
			}
		}
		_cell->dirty = true;
		Revalidate(*_cell);
		_panel = Panel::Draft;
	}

	void EditorApp::RejectWeak()
	{
		auto* d = OpenDraft();
		if (!d || !_cell) {
			return;
		}
		for (std::size_t ci = 0; ci < d->plan.containers.size(); ++ci) {
			for (std::size_t si = 0; si < d->plan.containers[ci].suggestions.size(); ++si) {
				if (d->plan.containers[ci].suggestions[si].confidence < 0.5f) {
					SetSuggestionOn(*_cell, *d, ci, si, false);
				}
			}
		}
		_cell->dirty = true;
		Revalidate(*_cell);
		_panel = Panel::Draft;
	}

	void EditorApp::DraftAgain()
	{
		if (!_cell || Busy()) {
			return;
		}
		// A template open (shipped or saved): the draft is made again beside it and the template stays open, as it was;
		// Use the draft is still the one way to put the draft over it (EDITOR-UX §2.4), so nothing is lost and nothing asks.
		if (!_cell->filePath.empty()) {
			_stationNames = {};
			if (_cellDraft >= 0 && _homes) {
				auto& e = _homes->entries[static_cast<std::size_t>(_cellDraft)];
				e.draft.reset();
				e.reviewed = false;
				EnsureDraft(_cellDraft);
			} else {
				_localDraftCell = nullptr;
				OpenDraft();
			}
			_panel = Panel::Draft;
			SetStatus("Drafted again; the template stays open: Use the draft to switch");
			return;
		}
		if (_cell->dirty && !_confirmDraftAgain) {
			_confirmDraftAgain = true;  // DrawDraftAgainPopup asks first
			return;
		}
		_confirmDraftAgain = false;
		_stationNames = {};  // the rules may have changed
		if (_cellDraft >= 0 && _homes) {
			auto& e = _homes->entries[static_cast<std::size_t>(_cellDraft)];
			e.draft.reset();
			e.reviewed = false;
			EnsureDraft(_cellDraft);
			_cell->layout = e.draft->layout;
		} else {
			_localDraftCell = nullptr;
			if (auto* d = OpenDraft()) {
				_cell->layout = d->layout;
			}
		}
		if (!_templateAuthor.empty()) {
			_cell->layout.author = _templateAuthor;
		}
		_cell->dirty = false;
		_cell->filePath.clear();
		Revalidate(*_cell);
		_panel = Panel::Draft;
		MarkDraftOpen();
	}

	void EditorApp::UseDraft()
	{
		if (!_cell || Busy()) {
			return;
		}
		if (_cell->dirty && !_confirmUseDraft) {
			_confirmUseDraft = true;  // DrawDraftAgainPopup asks first
			return;
		}
		_confirmUseDraft = false;
		auto* d = OpenDraft();
		if (!d) {
			return;
		}
		_cell->layout = d->layout;
		if (!_templateAuthor.empty()) {
			_cell->layout.author = _templateAuthor;
		}
		_cell->dirty = _cellDraft >= 0 && _homes && _homes->entries[static_cast<std::size_t>(_cellDraft)].reviewed;
		_cell->filePath.clear();
		_cell->savedPath.clear();
		_cell->saveMessage.clear();
		Revalidate(*_cell);
		_panel = Panel::Draft;
		MarkDraftOpen();
	}

	void EditorApp::DrawDraftAgainPopup()
	{
		if (_confirmUseDraft && !ImGui::IsPopupOpen("Use the draft?")) {
			ImGui::OpenPopup("Use the draft?");
		}
		if (ImGui::BeginPopupModal("Use the draft?", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
			ImGui::TextUnformatted("The template has changes");
			w::Muted("Open the draft and lose them?");
			w::Spacer();
			// One look for the asks that lose work (w::ConfirmAsk): the verb first, in the error colour.
			const int answer = w::ConfirmAsk("Use the draft", "Keep my changes##usedraft");
			if (answer == 1) {
				ImGui::CloseCurrentPopup();
				UseDraft();  // _confirmUseDraft is set: it goes ahead
			}
			if (answer == 2) {
				_confirmUseDraft = false;
				ImGui::CloseCurrentPopup();
			}
			ImGui::EndPopup();
		}
		if (_confirmDraftAgain && !ImGui::IsPopupOpen("Draft again?")) {
			ImGui::OpenPopup("Draft again?");
		}
		if (ImGui::BeginPopupModal("Draft again?", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
			// What goes, in the panel's words: the suggestions accepted and the edits made since the draft.
			ImGui::TextUnformatted("Draft again replaces your accepted suggestions and edits");
			w::Muted("Ctrl+Z brings them back");
			w::Spacer();
			// One look for the asks that lose work (w::ConfirmAsk): the verb first, in the error colour.
			const int answer = w::ConfirmAsk("Draft again", "Keep my changes");
			if (answer == 1) {
				ImGui::CloseCurrentPopup();
				DraftAgain();  // _confirmDraftAgain is set: it goes ahead
			}
			if (answer == 2) {
				_confirmDraftAgain = false;
				ImGui::CloseCurrentPopup();
			}
			ImGui::EndPopup();
		}
	}

	void EditorApp::DrawQuitPopup()
	{
		if (_confirmQuit && !ImGui::IsPopupOpen("Quit?")) {
			ImGui::OpenPopup("Quit?");
		}
		if (ImGui::BeginPopupModal("Quit?", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
			ImGui::TextUnformatted("The template or reviewed drafts have unsaved changes");
			w::Muted("Quit and lose them?");
			w::Spacer();
			// One look for the asks that lose work (w::ConfirmAsk): the verb first, in the error colour.
			const int answer = w::ConfirmAsk("Quit without saving", "Keep editing");
			if (answer == 1) {
				_quit = true;
				_confirmQuit = false;
				ImGui::CloseCurrentPopup();
			}
			if (answer == 2) {
				_confirmQuit = false;
				ImGui::CloseCurrentPopup();
			}
			ImGui::EndPopup();
		}
	}

	void EditorApp::RequestClose()
	{
		SyncCellToDraft();
		if (AnyUnsaved()) {
			_confirmQuit = true;
		} else {
			_quit = true;
		}
	}

	void EditorApp::OpenTemplateFile()
	{
		if (!_ws) {
			return;
		}
		if (Busy()) {
			Queue([this] { OpenTemplateFile(); });
			return;
		}
		if (const auto file = PickJsonFile()) {
			OpenTemplateAt(*file);
		}
	}

	void EditorApp::OpenTemplateAt(std::string a_path)
	{
		if (!_ws) {
			return;
		}
		if (Busy()) {
			Queue([this, a_path] { OpenTemplateAt(a_path); });
			return;
		}
		core::Diagnostics diags;
		auto              layout = core::LoadLayoutFile(PathFromUtf8(a_path), a_path, diags);
		if (!layout || !layout->cell) {
			SetStatus("Not a Dova Stash template or layout with a cell: " + a_path, true);
			return;
		}
		const Workspace* ws = _ws.get();
		auto             lo = _homes ? _homes->lo : nullptr;
		const auto       cellRef = layout->cell->ToString();
		auto             shared = std::make_shared<core::Layout>(std::move(*layout));
		const auto       path = a_path;
		const auto       problems = FileProblems(diags);
		auto             open = [this, ws, lo, cellRef, shared, path, problems]() mutable {
            StartJob("Opening the template's home", [this, ws, lo, cellRef, shared, path, problems]() mutable -> std::function<void()> {
                std::vector<std::string> errors;
                if (!lo) {
                    lo = std::shared_ptr<esp::LoadOrder>(ws->OpenLoadOrder(errors));
                }
                const auto key = lo->ParseFormRef(cellRef);
                if (!key || !lo->FindCell(*key)) {
                    return [this, cellRef] { SetStatus("The template's cell " + cellRef + " is not in the active load order", true); };
                }
                return [this, lo, k = *key, shared, path, problems]() {
                    _pendingLayout = *shared;
                    _pendingLayoutDirty = false;
                    _pendingFilePath = path;
                    _pendingFileProblems = problems;
                    _cellDraft = -1;
                    ClearHistory();
                    OpenCellAsync(lo, k, false);
                };
            });
		};
		if (OpenUnsaved()) {
			_pendingOpen = open;
			return;
		}
		SyncCellToDraft();
		open();
	}

	void EditorApp::SyncCellToDraft()
	{
		if (!_cell || !_homes || _cellDraft < 0 || static_cast<std::size_t>(_cellDraft) >= _homes->entries.size()) {
			return;
		}
		auto& e = _homes->entries[static_cast<std::size_t>(_cellDraft)];
		if (!_cell->filePath.empty()) {
			return;  // a template file is open: the draft stays as it is
		}
		if (!e.draft || !_cell->layout.cell || !e.draft->layout.cell || *_cell->layout.cell != *e.draft->layout.cell) {
			return;
		}
		if (core::SerializeLayout(_cell->layout) != core::SerializeLayout(e.draft->layout)) {
			e.draft->layout = _cell->layout;
			e.reviewed = true;
			e.problems = home::ValidateDraft(e.draft->layout, _categorySet ? &*_categorySet : nullptr);
			const auto& h = _homes->homes[static_cast<std::size_t>(_cellDraft)];
			_state.Advance(h.cellRef, h.name, e.problems.empty() ? HomeStage::Validated : HomeStage::Reviewed);
		}
	}

	home::SaveResult EditorApp::SaveDraft(int a_index, bool a_autoDraft, const std::string& a_fileHome)
	{
		auto&      e = EnsureDraft(a_index);
		const auto& h = _homes->homes[static_cast<std::size_t>(a_index)];
		const bool ownMod = _ws && _ws->Instance() && _state.saveTarget.empty();
		if (!_templateAuthor.empty()) {
			e.draft->layout.author = _templateAuthor;
		}
		// A bulk save never replaces a template someone made; an unreviewed draft goes out marked as an auto-draft.
		const auto r = home::SaveTemplateFile(SaveBase(), e.draft->layout, { .modMeta = ownMod, .autoDraft = a_autoDraft, .onlyOverAutoDrafts = true },
			a_fileHome.empty() ? h.name : a_fileHome);
		if (r.ok) {
			e.saveMessage = std::format("Saved {}version {} to {}{}", a_autoDraft ? "as an auto-draft, " : "", r.version, PathToUtf8(r.path),
				r.replaced ? " (the old file is kept as .bak)" : "");
			e.reviewed = false;
			if (!a_autoDraft) {
				_state.Advance(h.cellRef, h.name, HomeStage::Saved, PathToUtf8(r.path));  // an auto-draft is not the author's save (EDITOR-UX.md §2.8)
			}
			if (_cellDraft == a_index && _cell) {
				_cell->layout = e.draft->layout;
				_cell->dirty = false;
				_cell->savedPath = PathToUtf8(r.path);
				Revalidate(*_cell);
			}
		} else {
			e.saveMessage = "Not saved: " + r.error;
		}
		return r;
	}

	void EditorApp::PlanBulkSave()
	{
		_bulkSave.clear();
		if (!_homes || !_ws) {
			return;
		}
		const auto            base = SaveBase();
		const auto            files = core::ScanTemplateFiles(home::TemplatesDir(base));
		std::vector<fs::path> planned;
		for (std::size_t i = 0; i < _homes->homes.size(); ++i) {
			const auto& e = _homes->entries[i];
			if (!e.draft || !HomeStatus(_homes->homes[i]).empty()) {
				continue;
			}
			// Nothing to sort into (no usable container, so no master): no file.
			if (!e.draft->layout.master) {
				_bulkSave.push_back({ static_cast<int>(i), {}, e.reviewed, true, {} });
				continue;
			}
			auto copy = e.draft->layout;
			if (!_templateAuthor.empty()) {
				copy.author = _templateAuthor;
			}
			// Two homes with the same name: the first listed keeps the name, the next gets its cell's EditorID added
			// ("Keep (YngolKeep02)"), and so does one whose name another home's auto-draft already has on disk.
			const auto& h = _homes->homes[i];
			const auto  cells = home::HomeCellRefs(*_homes->lo, h);
			auto        plan = [&](bool a_clash) {
				auto       name = home::TemplateHomeName(h, a_clash);
				const auto target = home::TemplatePath(base, copy, name);
				auto       check = core::CheckAutoDraftTarget(files, target, cells);
				if (std::ranges::any_of(planned, [&](const fs::path& p) { return core::IEquals(PathToUtf8(p), PathToUtf8(target)); }) &&
					(check.verdict == core::AutoDraftVerdict::New || check.verdict == core::AutoDraftVerdict::Refresh)) {
					check = { core::AutoDraftVerdict::OtherHome, target };
				}
				return std::tuple{ std::move(name), target, std::move(check) };
			};
			auto [name, target, check] = plan(false);
			if (check.verdict == core::AutoDraftVerdict::OtherHome) {
				std::tie(name, target, check) = plan(true);
			}
			planned.push_back(target);
			// A draft made again that says what its auto-draft on disk says: no backup and no new version for nothing.
			const bool same = check.verdict == core::AutoDraftVerdict::Refresh && !e.reviewed && home::SameAsFile(target, copy, true);
			_bulkSave.push_back({ static_cast<int>(i), std::move(check), e.reviewed, false, std::move(name), same });
		}
	}

	void EditorApp::DrawSaveDraftsPopup()
	{
		if (_confirmSaveAll && !ImGui::IsPopupOpen("Save drafts")) {
			SyncCellToDraft();
			PlanBulkSave();
			ImGui::OpenPopup("Save drafts");
		}
		if (ImGui::BeginPopupModal("Save drafts", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
			if (!_homes || !_ws) {
				_confirmSaveAll = false;
				ImGui::CloseCurrentPopup();
				ImGui::EndPopup();
				return;
			}
			const auto base = SaveBase();
			const auto blocked = [](const BulkSaveItem& a_item) {
				return a_item.empty || a_item.check.verdict == core::AutoDraftVerdict::Person || a_item.check.verdict == core::AutoDraftVerdict::OtherHome;
			};
			int fresh = 0, refresh = 0, reviewed = 0, empty = 0, same = 0;
			for (const auto& item : _bulkSave) {
				empty += item.empty ? 1 : 0;
				same += item.same ? 1 : 0;
				fresh += !item.empty && item.check.verdict == core::AutoDraftVerdict::New ? 1 : 0;
				refresh += !item.empty && !item.same && item.check.verdict == core::AutoDraftVerdict::Refresh ? 1 : 0;
				reviewed += item.reviewed && !blocked(item) ? 1 : 0;
			}
			const int skipped = static_cast<int>(_bulkSave.size()) - fresh - refresh - empty - same;
			if (fresh + refresh == 0 && same > 0) {
				ImGui::Text("Nothing new to save: %d auto-draft%s in", same, same == 1 ? " is already" : "s are already");
			} else {
				ImGui::Text("Save %d draft%s of homes without a template into", fresh + refresh, fresh + refresh == 1 ? "" : "s");
			}
			// A path is as long as the instance's folder: it wraps, the dialog keeps to the width of its sentences.
			ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + 640.0f * w::Th().scale);
			w::Mono(PathToUtf8(std::filesystem::path(base).make_preferred()).c_str());
			ImGui::PopTextWrapPos();
			if (refresh == 0) {
				if (fresh > 0) {
					ImGui::Text("%d new file%s", fresh, fresh == 1 ? "" : "s");
				}
			} else {
				ImGui::Text("%s%d refreshed (backed up as .bak, version raised)", fresh > 0 ? std::format("{} new, ", fresh).c_str() : "", refresh);
			}
			if (same > 0 && fresh + refresh > 0) {
				w::Muted(std::format("{} already saved say the same: left as they are", same).c_str());
			}
			w::Muted("Marked as auto-drafts: the next Draft all homes may refresh them. Save one (Ctrl+S) to make it yours.");
			if (reviewed > 0) {
				w::Muted(std::format("{} reviewed draft{} {} saved as yours, without the mark", reviewed, reviewed == 1 ? "" : "s", reviewed == 1 ? "is" : "are").c_str());
			}
			if (empty > 0) {
				// By name, folded: which homes, not only how many.
				ImGui::PushStyleColor(ImGuiCol_Text, w::Th().muted);
				// The real condition: the draft found no chest it could make the master (the rail may count 8 chests that all
				// respawn), each home's own reason after its name.
				if (w::Disclosure(std::format("{} home{} left alone: no chest the draft could make the master###emptyhomes", empty, empty == 1 ? "" : "s").c_str(), _emptyHomesOpen)) {
					ImGui::Indent(std::round(20.0f * w::Th().scale));
					for (const auto& item : _bulkSave) {
						if (!item.empty) {
							continue;
						}
						const auto& e = _homes->entries[static_cast<std::size_t>(item.home)];
						int         all = 0, respawn = 0;
						if (e.draft) {
							for (const auto& o : e.draft->objects) {
								if (o.kind == core::DraftObject::Kind::Container) {
									++all;
									respawn += o.respawns ? 1 : 0;
								}
							}
						}
						const std::string why = all == 0        ? std::string("no container")
						                        : respawn == all ? std::format("{} container{}, {} respawn{}", all, all == 1 ? "" : "s", all == 1 ? "it" : "all", all == 1 ? "s" : "")
						                                         : std::format("{} container{}: each respawns, has a script, is someone else's or comes later", all, all == 1 ? "" : "s");
						ImGui::TextUnformatted(_homes->homes[static_cast<std::size_t>(item.home)].name.c_str());
						ImGui::SameLine(0.0f, w::Th().gap);
						ImGui::PushFont(w::Th().smallFont);
						w::Muted(why.c_str());
						ImGui::PopFont();
					}
					ImGui::Unindent(std::round(20.0f * w::Th().scale));
				}
				ImGui::PopStyleColor();
			}
			if (skipped > 0) {
				// The homes left alone, by name; the file in the way in the tooltip.
				const auto others = std::ranges::count_if(_bulkSave, [](const BulkSaveItem& a_item) { return a_item.check.verdict == core::AutoDraftVerdict::OtherHome; });
				w::Coloured(w::Kind::Warn, std::format("{} home{} left alone: {}", skipped, skipped == 1 ? "" : "s",
											   others == 0        ? "a template someone made is there"
											   : others == skipped ? "another home of the same name has the file"
																   : "a template someone made, or another home of the same name, has the file")
											   .c_str());
				int shown = 0;
				for (const auto& item : _bulkSave) {
					if (!blocked(item) || item.empty) {
						continue;
					}
					if (++shown > 8) {
						w::Muted(std::format("and {} more", skipped - 8).c_str());
						break;
					}
					ImGui::BulletText("%s", _homes->homes[static_cast<std::size_t>(item.home)].name.c_str());
					w::Tip((PathToUtf8(item.check.blocker) + (item.check.verdict == core::AutoDraftVerdict::Person ? "\na template someone made" : "\nanother home of the same name")).c_str());
				}
			}
			// No author yet: the name first, as the single Save asks (never "Unknown"), kept as Setup's Author.
			const bool needName = _templateAuthor.empty();
			const bool named = std::ranges::any_of(_saveName, [](char c) { return !std::isspace(static_cast<unsigned char>(c)); });
			bool       enter = false;  // Enter in the name field saves, as the button does
			if (needName) {
				w::Spacer();
				w::FieldLabel("Your name");
				if (ImGui::IsWindowAppearing()) {
					_saveName.clear();
					ImGui::SetKeyboardFocusHere();
				}
				ImGui::SetNextItemWidth(ImGui::GetFontSize() * 18.0f);
				enter = ImGui::InputTextWithHint("##author", "Shown in game; names the files", &_saveName, ImGuiInputTextFlags_EnterReturnsTrue);
				w::Muted("Kept for later saves (Setup > Author)");
			}
			w::Spacer();
			if (w::PrimaryButton("Save them", fresh + refresh > 0 && (!needName || named), needName && !named ? "Type your name first" : nullptr) ||
				(enter && named && fresh + refresh > 0)) {
				if (needName) {
					_templateAuthor = _saveName;
					_state.author = _templateAuthor;
					_state.Save();
					PlanBulkSave();  // the files go under the name: check them again
				}
				int saved = 0, left = 0, failed = 0;
				for (const auto& item : _bulkSave) {
					if (blocked(item)) {
						++left;
						continue;
					}
					if (item.same) {
						continue;
					}
					const auto r = SaveDraft(item.home, !item.reviewed, item.fileHome);
					(r.ok ? saved : r.skipped ? left : failed) += 1;
				}
				_homes->templates = home::LoadTemplateIndex(*_ws);
				SetStatus(std::format("Saved {} draft{}{}{}{}", saved, saved == 1 ? "" : "s", same ? std::format(", {} unchanged", same) : std::string{},
							  left ? std::format(", {} home{} left alone", left, left == 1 ? "" : "s") : std::string{},
							  failed ? std::format(", {} not saved", failed) : std::string{}),
					failed > 0);
				Log("saved drafts: {} to {}, {} left alone, {} not saved", saved, PathToUtf8(base), left, failed);
				if (failed == 0) {
					_bannerClosed = true;  // the offer is taken: the rail's "N drafts  Save all..." has nothing left to say
				}
				_confirmSaveAll = false;
				ImGui::CloseCurrentPopup();
			}
			ImGui::SameLine();
			if (ImGui::Button(fresh + refresh == 0 ? "Close" : "Cancel") || ImGui::IsKeyPressed(ImGuiKey_Escape)) {
				if (fresh + refresh == 0 && skipped == 0) {
					_bannerClosed = true;  // every draft is on disk already: the banner has nothing to offer
				}
				_confirmSaveAll = false;
				ImGui::CloseCurrentPopup();
			}
			ImGui::EndPopup();
		}
	}

	void EditorApp::DrawDraftPanel(OpenCell& a_cell)
	{
		const auto& t = w::Th();
		auto*       d = OpenDraft();
		if (!d) {
			w::Heading(Busy() ? "Drafting..." : "No draft");  // the panels' one empty look: a heading from the top
			return;
		}
		const bool busy = Busy();
		// Another home's draft (or the same one made again) starts at its top, not where the last one was scrolled to.
		if (_draftPanelFor != d) {
			_draftPanelFor = d;
			ImGui::SetScrollY(0.0f);
		}
		ImGui::BeginDisabled(busy);
		// A template file is open (a home opens on its template): the draft is one click away.
		if (!a_cell.filePath.empty()) {
			ImGui::PushFont(t.smallFont);
			ImGui::PushTextWrapPos(0.0f);
			w::MutedWrapped("Showing the template. Accept a chip to change it, or use the whole draft.");
			ImGui::PopTextWrapPos();
			ImGui::PopFont();
			// Secondary: the template open is often far better than the draft. The tip says how far they agree.
			// The words of the line under the other templates (below) and of the same line once the draft is in use: what goes
			// where, by category, against the template named by the rail's word and its mod.
			std::string agree;
			if (_categorySet) {
				const auto  cmp = home::CompareToTemplate(d->layout, a_cell.layout, *_categorySet);
				std::string named = "this template";
				for (const auto* tp : TemplatesFor(a_cell)) {
					std::error_code ec;
					if (fs::equivalent(tp->path, PathFromUtf8(a_cell.filePath), ec)) {
						named = std::format("the {} template ({})", TemplateWord(*tp, nullptr), tp->origin);
						break;
					}
				}
				agree = std::format("The draft sends {} of the {} categories to the same container as {}", cmp.sameDestination, cmp.categories, named);
			}
			if (w::Button("Use the draft", "Open this draft in place of the template (Save writes it as yours)")) {  // how far they agree is the line under it
				UseDraft();
			}
			if (!agree.empty()) {
				ImGui::PushFont(t.smallFont);
				ImGui::PushTextWrapPos(0.0f);
				w::MutedWrapped(agree.c_str());
				ImGui::PopTextWrapPos();
				ImGui::PopFont();
			}
			w::Spacer(t.gap);
		}
		const float rowRight = ImGui::GetCursorScreenPos().x + ImGui::GetContentRegionAvail().x;
		if (w::Button("Accept all", "Accept every suggestion no other container has a stronger claim on")) {
			AcceptAll();
		}
		if (ImGui::GetItemRectMax().x + ImGui::GetStyle().ItemSpacing.x + ImGui::CalcTextSize("Reject the weak ones").x + 24.0f * t.scale <= rowRight) {
			ImGui::SameLine();  // framed buttons: parted by the item spacing
		}
		if (w::Button("Reject the weak ones", "Every suggestion under 50%")) {
			RejectWeak();
		}
		if (ImGui::GetItemRectMax().x + ImGui::GetStyle().ItemSpacing.x + ImGui::CalcTextSize("Draft again").x + 24.0f * t.scale <= rowRight) {
			ImGui::SameLine();  // framed buttons: parted by the item spacing
		}
		if (w::Button("Draft again", "Make the draft again from the plugins (after editing DraftRules.json)")) {
			DraftAgain();
			ImGui::EndDisabled();
			return;  // the draft `d` points at is gone: the next frame draws the new one
		}
		ImGui::EndDisabled();

		// The templates this home already has, and how far the draft agrees.
		if (_cellDraft >= 0 && _homes && _categorySet) {
			const auto& h = _homes->homes[static_cast<std::size_t>(_cellDraft)];
			for (const auto* tp : _homes->templates.ForCell(_homes->lo->ToFormRef(h.cell))) {
				if (!tp->layout.cell || !a_cell.layout.cell || *tp->layout.cell != *a_cell.layout.cell) {
					continue;
				}
				std::error_code ec;
				if (!a_cell.filePath.empty() && fs::equivalent(tp->path, PathFromUtf8(a_cell.filePath), ec)) {
					continue;  // the open one
				}
				// What is open (the draft, or a template) against it, named by the word of the rail and its mod; a template
				// open, the draft against it too.
				const bool        templateOpen = !a_cell.filePath.empty();
				const auto        cmp = home::CompareToTemplate(a_cell.layout, tp->layout, *_categorySet);
				w::Kind           kind = w::Kind::Neutral;
				const std::string word = TemplateWord(*tp, &kind);
				ImGui::PushFont(t.smallFont);
				ImGui::PushTextWrapPos(0.0f);
				w::ColouredWrapped(kind, std::format("{} sends {} of the {} categories to the same container as the {} template ({}), {}", templateOpen ? "This template" : "The draft",
											 cmp.sameDestination, cmp.categories, word, tp->origin, cmp.sameMaster ? "the same master" : "another master")
											 .c_str());
				ImGui::PopTextWrapPos();
				if (ImGui::BeginItemTooltip()) {
					// In words, wrapped, a handful of lines: how many containers differ, then each one's two sides by the
					// categories' names ("Hides & pelts in the template, nothing in the draft"), then how many more.
					ImGui::PushTextWrapPos(ImGui::GetFontSize() * 28.0f);
					ImGui::TextUnformatted(tp->source.c_str());
					w::Muted(std::format("{}, version {}", tp->origin, tp->layout.version).c_str());
					const auto& diff = cmp.differences;
					ImGui::TextUnformatted(diff.empty() ? std::format("Every one of its {} containers with categories agrees", cmp.containers).c_str()
					                                    : std::format("{} of its {} containers with categories differ{}", diff.size(), cmp.containers, diff.size() == 1 ? "s" : "").c_str());
					const std::string other = templateOpen ? "this template" : "the draft";
					for (std::size_t k = 0; k < diff.size() && k < 8; ++k) {
						const auto& e    = diff[k];
						const auto  name = e.container.empty() ? HomeRefName(a_cell, e.ref) : e.container;
						const auto  ours = e.draftMaster ? other + " makes it the master" : e.draftIgnores ? "off-limits in " + other
						                 : e.inDraft.empty() ? "nothing in " + other : CategoryTexts(e.inDraft) + " in " + other;
						w::Muted(std::format("{}: {} in the {} template, {}", name, CategoryTexts(e.inTemplate), word, ours).c_str());
					}
					if (diff.size() > 8) {
						w::Muted(std::format("+{} more", diff.size() - 8).c_str());
					}
					ImGui::PopTextWrapPos();
					ImGui::EndTooltip();
				}
				if (templateOpen) {
					const auto drafted = home::CompareToTemplate(d->layout, tp->layout, *_categorySet);
					w::Muted(std::format("The draft sends {} of the {} categories to the same container as the {} template", drafted.sameDestination, drafted.categories, word).c_str());
				}
				ImGui::PopFont();
			}
		}

		auto selectObject = [&](std::size_t a_object) {
			const auto& o = d->objects[a_object];
			if (const int i = RefIndexOf(a_cell, o.id); i >= 0) {
				Select(i, true);  // the panel stays: the review goes on
			} else if (_cellDraft >= 0 && a_object < d->where.size() && d->where[a_object].first < d->cells.size()) {
				_pendingSelect = o.id;  // in another cell of the home: open it, the template comes along
				OpenCellAsync(a_cell.lo, d->cells[d->where[a_object].first].key, true, true);
			}
		};

		// Master.
		w::SectionHead("Master");
		if (d->plan.master) {
			const auto& o = d->objects[*d->plan.master];
			ImGui::PushStyleColor(ImGuiCol_Text, t.accent);
			if (ImGui::Selectable((Label(o) + "##master").c_str(), RefIndexOf(a_cell, o.id) == _selectedRef && _selectedRef >= 0)) {
				selectObject(*d->plan.master);
			}
			ImGui::PopStyleColor();
			if (ImGui::BeginItemTooltip()) {
				ImGui::PushTextWrapPos(ImGui::GetFontSize() * 32.0f);
				ImGui::TextUnformatted(d->plan.masterReason.c_str());
				if (!d->plan.masterRunnersUpObjects.empty()) {
					// Named as the Draft rows name them (the template's label, else the name), with the height above the
					// cell's floor when two share a name ("Drawers · 14.2 m"), then the score.
					w::Spacer();
					w::Muted("Next best");
					auto nameOf = [&](std::size_t a_object) {
						const auto& ro = d->objects[a_object];
						const auto  ref = core::FormRef::Parse(ro.id);
						return ref ? RefLabel(a_cell.layout, *ref, Label(ro)) : Label(ro);
					};
					std::vector<std::size_t> shown{ *d->plan.master };
					for (const auto& [object, score] : d->plan.masterRunnersUpObjects) {
						shown.push_back(object);
					}
					for (const auto& [object, score] : d->plan.masterRunnersUpObjects) {
						auto       name = nameOf(object);
						const bool tie = std::ranges::count_if(shown, [&](std::size_t a_other) { return nameOf(a_other) == name; }) > 1;
						if (tie) {
							const auto&        ro = d->objects[object];
							std::vector<float> z;
							for (const auto& c : d->plan.containers) {
								if (d->objects[c.object].cell == ro.cell && !d->objects[c.object].appearsLater) {
									z.push_back(d->objects[c.object].center[2]);
								}
							}
							const auto  floor = FloorOf(std::move(z));
							const float m = floor.Metres(ro.center[2]);
							name += floor.OutsideAt(ro.center) ? std::string(" · outside") : std::format(" · {:.1f} m", std::abs(m) < 0.05f ? 0.0f : m);  // the tables' Height
						}
						ImGui::BulletText("%s (%.2f)", name.c_str(), score);
					}
				}
				ImGui::PopTextWrapPos();
				ImGui::EndTooltip();
			}
			// The reason in one line: its first clause, without the name the row above already shows ("Chest: ...").
			auto reason = d->plan.masterReason;
			if (const auto cut = reason.find(';'); cut != std::string::npos) {
				reason.resize(cut);
			}
			for (const auto& name : { o.name, o.editorId, o.id, Label(o) }) {
				if (!name.empty() && reason.size() > name.size() + 2 && reason.starts_with(name) && reason.compare(name.size(), 2, ": ") == 0) {
					reason.erase(0, name.size() + 2);
					reason[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(reason[0])));
					break;
				}
			}
			ImGui::PushFont(t.smallFont);
			ImGui::PushTextWrapPos(0.0f);
			w::MutedWrapped(reason.c_str());
			ImGui::PopTextWrapPos();
			ImGui::PopFont();
			if (const auto ref = core::FormRef::Parse(o.id); ref && !a_cell.layout.IsMaster(*ref)) {
				ImGui::PushFont(t.smallFont);
				w::Muted("The template uses another master");
				ImGui::SameLine();
				if (w::LinkButton("Use this one")) {
					if (const int i = RefIndexOf(a_cell, o.id); i >= 0) {
						MakeMaster(a_cell, i);
					}
				}
				ImGui::PopFont();
			}
		} else {
			w::MutedWrapped(d->plan.masterReason.empty() ? "No usable container." : d->plan.masterReason.c_str());
		}

		// Containers and their suggestions, accepted or not on the template being made.
		// Of the usable ones over the home's cells, the rail's number (else the draft's own). The drawer tab counts
		// this cell alone, so a home of more than one cell names its scope here: "20 accepted · 52 in the home".
		int accepted = 0, usable = 0;
		for (const auto& c : d->plan.containers) {
			const auto  ref = core::FormRef::Parse(d->objects[c.object].id);
			const auto* b = ref ? a_cell.layout.FindContainer(*ref) : nullptr;
			accepted += b && !b->ignored && !b->categories.empty() ? 1 : 0;
			usable += c.ignored ? 0 : 1;
		}
		if (const auto st = HomeStorageFor(a_cell)) {
			usable = st->containers;
		}
		const auto* homeEntry = HomeEntryFor(a_cell);
		const bool  multiCell = homeEntry && !homeEntry->extra.empty();
		w::SectionHead("Containers", "Click a chip to accept or reject it (a check: accepted); hover it for the reason.",
			(multiCell ? std::format("{} accepted · {} in the home", accepted, usable) : std::format("{} accepted of {}", accepted, usable)).c_str());
		// What a chip's colour says: how sure the suggestion is (ConfidenceKind's bands).
		ImGui::PushFont(t.smallFont);
		for (const auto& [kind, word, tip] : { std::tuple{ w::Kind::Ok, "75%+", "Strong: 75% or more" },
				 std::tuple{ w::Kind::Warn, "50 to 74%", "Fair: 50 to 74%" }, std::tuple{ w::Kind::Error, "under 50%", "Under 50%: what Reject the weak ones removes" } }) {
			if (kind != w::Kind::Ok) {
				ImGui::SameLine(0.0f, 2.0f * t.pad);
			}
			w::StatusDot(kind, tip);
			ImGui::SameLine(0.0f, 4.0f * t.scale);
			w::Muted(word);
			w::Tip(tip);
		}
		ImGui::PopFont();
		w::Spacer(2.0f * t.scale);

		std::vector<std::size_t> order(d->plan.containers.size());
		for (std::size_t k = 0; k < order.size(); ++k) {
			order[k] = k;
		}
		auto rank = [&](std::size_t k) {
			const auto& c = d->plan.containers[k];
			if (d->plan.master && *d->plan.master == c.object) {
				return 0;
			}
			if (c.ignored) {
				return 3;
			}
			return c.suggestions.empty() ? 2 : 1;
		};
		std::ranges::stable_sort(order, [&](std::size_t a, std::size_t b) { return rank(a) < rank(b); });
		// The names the other panels use (RefLabel: the template's landmark label first). Rows still of the same name
		// ("Barrel", "Barrel") get their height above the cell's floor (FloorOf, as the tables), then (second), (third).
		std::vector<std::string>                            rowLabels(d->plan.containers.size());
		std::unordered_map<std::string, std::vector<float>> heights, allHeights;  // per cell: the containers there from the start, all
		std::unordered_map<std::string, Floor>              floors;
		std::unordered_map<std::string, std::vector<std::array<float, 3>>> points;  // per cell: OutsideAt's neighbours
		std::unordered_map<std::string, int>                named, seen;
		auto labelOf = [&](const core::DraftObject& a_o) {
			const auto ref = core::FormRef::Parse(a_o.id);
			return ref ? RefLabel(a_cell.layout, *ref, Label(a_o)) : Label(a_o);
		};
		for (const auto& c : d->plan.containers) {
			const auto& o = d->objects[c.object];
			if (!o.appearsLater) {
				heights[o.cell].push_back(o.center[2]);
				points[o.cell].push_back(o.center);  // neighbours: the ones there from the start (Common.h Floor)
			}
			allHeights[o.cell].push_back(o.center[2]);
			++named[labelOf(o)];
		}
		for (auto& [cell, z] : allHeights) {
			auto& start = heights[cell];
			floors[cell] = FloorOf(start.empty() ? std::move(z) : std::move(start));
			floors[cell].points = std::move(points[cell]);
		}
		for (const auto ci : order) {
			rowLabels[ci] = labelOf(d->objects[d->plan.containers[ci].object]);
		}
		// A height as the tables give it: in the open cell, the Height (m) column's (its floor, a front's place); in
		// another cell of the home, above that cell's containers.
		const Floor tableFloor = FloorOf(a_cell.info);
		auto        heightOf = [&](const core::DraftObject& a_o) {
			if (const int index = RefIndexOf(a_cell, a_o.id); index >= 0) {
				const auto& at = tableFloor.SeenAt(a_cell.info.refs[static_cast<std::size_t>(index)]);
				const float m = tableFloor.Metres(at[2]);
				return tableFloor.OutsideAt(at) ? std::string("out of the home") : std::format("{:.1f} m", std::abs(m) < 0.05f ? 0.0f : m);
			}
			const auto f = floors.find(a_o.cell);
			return f == floors.end()                ? std::string{}
			       : f->second.OutsideAt(a_o.center) ? std::string("out of the home")
			                                         : std::format("{:.1f} m", f->second.Metres(a_o.center[2]));
		};
		// Told apart by what a player sees, in turn while names stay the same: the cell (Cellar, Grounds), the wing
		// (a Hearthfire room), the nearest station ("by the oven"), the side of the room, then the height.
		const auto cellRef = [&](const core::DraftObject& a_o) { return core::FormRef::Parse(a_o.cell); };
		std::vector<char> byHeight(d->plan.containers.size(), 0);
		const auto        tellApart = [&](auto&& a_part) {
			std::unordered_map<std::string, int> count;
			for (const auto ci : order) {
				++count[rowLabels[ci]];
			}
			for (const auto ci : order) {
				if (count[rowLabels[ci]] > 1) {
					if (const auto part = a_part(ci); !part.empty()) {
						rowLabels[ci] += " · " + part;
					}
				}
			}
		};
		tellApart([&](std::size_t ci) -> std::string {
			// The home's other cells (the main cell has no entry in `cells`).
			const auto ref = cellRef(d->objects[d->plan.containers[ci].object]);
			for (const auto& hc : d->layout.cells) {
				if (ref && hc.cell == *ref) {
					return hc.label;
				}
			}
			return {};
		});
		tellApart([&](std::size_t ci) {
			const auto& o = d->objects[d->plan.containers[ci].object];
			auto        wing = home::WingName(o.appearsWith);
			return core::IEquals(wing, "Cellar") ? std::string{} : wing;  // the cell says it
		});
		if (_stationNames.draft != d || _stationNames.objects != d->objects.size()) {
			_stationNames = { d, d->objects.size(), home::NearestStations(d->objects, _draftRules) };
		}
		tellApart([&](std::size_t ci) {
			const auto& station = _stationNames.names[d->plan.containers[ci].object];
			return station.empty() ? station : "by the " + station;
		});
		{
			// The side: along the tied rows' long axis (the room's), each half from the middle of their spread, named as
			// the plan shows it (north up). Rows within half a metre of the middle have none (the height tells them).
			std::unordered_map<std::string, std::vector<std::size_t>> ties;
			for (const auto ci : order) {
				ties[rowLabels[ci]].push_back(ci);
			}
			std::vector<std::string> side(d->plan.containers.size());
			for (const auto& [label, rows] : ties) {
				if (rows.size() < 2) {
					continue;
				}
				float lo[2] = { FLT_MAX, FLT_MAX }, hi[2] = { -FLT_MAX, -FLT_MAX };
				for (const auto ci : rows) {
					const auto& o = d->objects[d->plan.containers[ci].object];
					for (int k = 0; k < 2; ++k) {
						lo[k] = std::min(lo[k], o.center[k]);
						hi[k] = std::max(hi[k], o.center[k]);
					}
				}
				const int   axis = hi[0] - lo[0] >= hi[1] - lo[1] ? 0 : 1;
				const float mid = (lo[axis] + hi[axis]) * 0.5f;
				for (const auto ci : rows) {
					const float off = d->objects[d->plan.containers[ci].object].center[axis] - mid;
					if (std::abs(off) >= 0.5f * kUnitsPerMetre) {
						side[ci] = axis == 0 ? (off < 0.0f ? "west" : "east") : (off < 0.0f ? "south" : "north");
					}
				}
			}
			tellApart([&](std::size_t ci) { return side[ci]; });
		}
		tellApart([&](std::size_t ci) {
			byHeight[ci] = 1;
			return heightOf(d->objects[d->plan.containers[ci].object]);
		});
		// The first of a tie stays plain, the next ones take the templates' words: (second), (third), (fourth), then (5).
		std::unordered_map<std::string, int> ties;
		for (const auto ci : order) {
			++ties[rowLabels[ci]];
		}
		for (const auto ci : order) {
			if (const std::string base = rowLabels[ci]; ties[base] > 1) {
				static constexpr const char* kNth[] = { "second", "third", "fourth" };
				if (const int n = ++seen[base]; n > 1) {
					rowLabels[ci] += n <= 4 ? std::format(" ({})", kNth[n - 2]) : std::format(" ({})", n);
				}
			}
		}
		bool changed = false;
		for (const auto ci : order) {
			auto&       c = d->plan.containers[ci];
			const auto& o = d->objects[c.object];
			const auto  ref = core::FormRef::Parse(o.id);
			const bool  master = d->plan.master && *d->plan.master == c.object;
			const int   index = RefIndexOf(a_cell, o.id);
			ImGui::PushID(static_cast<int>(ci));
			if (c.ignored) {
				ImGui::PushStyleColor(ImGuiCol_Text, t.muted);
			}
			// The tables' row: the name ends in an ellipsis in a narrow panel, "other cell" muted after it while there is room.
			const bool otherCell = index < 0 && o.cell != a_cell.cellText;
			if (RowSelectable(rowLabels[ci].c_str(), index >= 0 && IsSelected(index), ImGuiSelectableFlags_None, otherCell ? "other cell" : nullptr)) {
				selectObject(c.object);
			}
			if (c.ignored) {
				ImGui::PopStyleColor();
			}
			if (index >= 0 && ImGui::IsItemHovered()) {
				_listHoveredRef = index;  // highlighted in the 3D view
			}
			w::Tip((o.id + "\n" + o.editorId + (byHeight[ci] ? "\nThe height: above the cell's floor" : "")).c_str());
			ImGui::Indent(t.pad);
			const float rightX = ImGui::GetCursorScreenPos().x + ImGui::GetContentRegionAvail().x;
			const auto* b = ref ? a_cell.layout.FindContainer(*ref) : nullptr;
			if (master) {
				w::Chip("master", w::Kind::Accent);
			} else if (c.ignored) {
				ImGui::PushFont(t.smallFont);
				ImGui::PushTextWrapPos(0.0f);
				w::MutedWrapped(("off-limits: " + c.note).c_str());  // the Role list's word, wrapped in a narrow panel
				ImGui::PopTextWrapPos();
				ImGui::PopFont();
			} else if (c.suggestions.empty()) {
				ImGui::PushFont(t.smallFont);
				w::Muted("no categories");
				w::Tip("Receives nothing: the master takes what has no place");
				ImGui::PopFont();
			}
			for (std::size_t si = 0; si < c.suggestions.size() && !c.ignored && !master; ++si) {
				auto&      s = c.suggestions[si];
				const bool on = b && std::ranges::find(b->categories, s.pattern) != b->categories.end();
				const auto text = std::format("{} {:.0f}%", CategoryText(s.pattern), s.confidence * 100.0f);
				ImGui::PushID(static_cast<int>(si));
				if (si > 0) {
					w::FlowNext(w::ChipWidth(text.c_str(), false, true), rightX);  // one width on or off: a click never reflows the row
				}
				if (w::ChipButton(text.c_str(), w::ConfidenceKind(s.confidence), on) && !busy) {
					SetSuggestionOn(a_cell, *d, ci, si, !on);
					changed = true;
				}
				// The state first, in words (a grey chip is one not accepted), then the category and its id, then why.
				std::string tip = std::format("{}: {}\n{} ({}) · {} · {:.0f}% sure\n\n{}", on ? "Accepted" : "Not accepted", on ? "click to take it back" : "click to accept it",
					CategoryText(s.pattern), s.pattern, core::DraftSourceName(s.source), s.confidence * 100.0f, s.reason);
				if (!s.lostTo.empty()) {
					tip += "\n\nAnother container has a stronger claim; accepting it here too is allowed (the first one listed wins in game).";
				}
				if (ImGui::BeginItemTooltip()) {
					ImGui::PushTextWrapPos(ImGui::GetFontSize() * 32.0f);
					ImGui::TextUnformatted(tip.c_str());
					ImGui::PopTextWrapPos();
					ImGui::EndTooltip();
				}
				ImGui::PopID();
			}
			ImGui::Unindent(t.pad);
			w::Spacer(2.0f * t.scale);
			ImGui::PopID();
		}
		if (changed) {
			a_cell.dirty = true;
			Revalidate(a_cell);
		}

		// The displays the draft uses.
		// A fold as the Record details one (Inspector.cpp), not a filled bar.
		if (w::Disclosure(std::format("Displays {}###draftdisplays", d->layout.displays.size()).c_str(), _draftDisplaysOpen)) {
			// Rows as the containers' above: the name, its height while two share it ("Weapon Rack · 33.9 m"), then (second);
			// what it is for muted under it; a click selects it.
			const auto&              displays = d->layout.displays;
			std::vector<std::string> dispLabels(displays.size());
			std::vector<int>         dispObject(displays.size(), -1);
			std::unordered_map<std::string, int> dispCount, dispSeen;
			for (std::size_t k = 0; k < displays.size(); ++k) {
				const auto id = displays[k].ref.ToString();
				for (std::size_t oi = 0; oi < d->objects.size(); ++oi) {
					if (core::IEquals(d->objects[oi].id, id)) {
						dispObject[k] = static_cast<int>(oi);
						break;
					}
				}
				dispLabels[k] = displays[k].label.empty() ? id : displays[k].label;
				++dispCount[dispLabels[k]];
			}
			for (std::size_t k = 0; k < displays.size(); ++k) {
				if (dispCount[dispLabels[k]] > 1 && dispObject[k] >= 0) {
					if (const auto h = heightOf(d->objects[static_cast<std::size_t>(dispObject[k])]); !h.empty()) {
						dispLabels[k] += " · " + h;
					}
				}
			}
			dispCount.clear();
			for (const auto& l : dispLabels) {
				++dispCount[l];
			}
			for (std::size_t k = 0; k < displays.size(); ++k) {
				static constexpr const char* kNth[] = { "second", "third", "fourth" };
				if (dispCount[dispLabels[k]] > 1) {
					const std::string base = dispLabels[k];
					if (const int n = ++dispSeen[base]; n > 1) {
						dispLabels[k] += n <= 4 ? std::format(" ({})", kNth[n - 2]) : std::format(" ({})", n);
					}
				}
			}
			for (std::size_t k = 0; k < displays.size(); ++k) {
				const auto& disp = displays[k];
				// The kind only when the name does not say it already ("Weapon Rack", not "Weapon Rack: rack").
				const std::string kind = disp.kind ? std::string(core::DisplayKindName(*disp.kind)) : std::string{};
				std::string       what = kind.empty() || IContains(disp.label, kind) ? std::string{} : kind;
				if (!disp.categories.empty()) {
					what += (what.empty() ? "for " : " for ") + CategoryText(disp.categories.front());
				}
				if (!disp.items.empty()) {
					what += std::format("{}{} {} from its script", what.empty() ? "" : ", ", disp.items.size(), disp.items.size() == 1 ? "item" : "items");
				}
				const int index = RefIndexOf(a_cell, disp.ref.ToString());
				ImGui::PushID(static_cast<int>(d->objects.size() + k));  // past the container rows' ids
				if (RowSelectable(dispLabels[k].c_str(), index >= 0 && IsSelected(index), ImGuiSelectableFlags_None, index < 0 ? "other cell" : nullptr) && dispObject[k] >= 0) {
					selectObject(static_cast<std::size_t>(dispObject[k]));
				}
				if (index >= 0 && ImGui::IsItemHovered()) {
					_listHoveredRef = index;  // highlighted in the 3D view
				}
				w::Tip(disp.ref.ToString().c_str());
				if (!what.empty()) {
					ImGui::Indent(t.pad);
					ImGui::PushFont(t.smallFont);
					ImGui::PushTextWrapPos(0.0f);
					w::MutedWrapped(what.c_str());
					ImGui::PopTextWrapPos();
					ImGui::PopFont();
					ImGui::Unindent(t.pad);
				}
				w::Spacer(2.0f * t.scale);
				ImGui::PopID();
			}
			if (d->layout.displays.empty()) {
				w::Muted("No racks, mannequins, plaques or cases");
			}
		}
	}
}
