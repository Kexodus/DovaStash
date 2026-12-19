#include "Sort/DisplayWatch.h"

#include "Controller.h"
#include "Game/FormUtil.h"
#include "Game/ItemMover.h"
#include "Home/HomeRegistry.h"
#include "Settings.h"
#include "Sort/DisplayFiller.h"
#include "Timer.h"

namespace dova::display::watch
{
	namespace
	{
		using namespace std::chrono_literals;

		struct Entry
		{
			game::FoundDisplay                        display;
			std::optional<std::vector<core::FormRef>> contents;
		};

		// Main thread only (g_watchedCell is atomic for EventSinks fast-path filtering).
		RE::FormID                  g_cell{ 0 };
		std::atomic<RE::FormID>     g_watchedCell{ 0 };
		std::map<RE::FormID, Entry> g_base;
		std::atomic<std::uint64_t>  g_generation{ 0 };  // bumped by Dova Stash's own changes, cell changes, and Reset()
		bool                        g_rebuilding{ false };

		constexpr float kReach = 1024.0f;  // displays this near what the player activated are read again

		void Later(std::chrono::milliseconds a_delay, std::function<void()> a_fn)
		{
			timer::After(a_delay, std::move(a_fn));
		}

		RE::TESObjectCELL* PlayerCell()
		{
			auto* player = game::Player();
			return player ? player->GetParentCell() : nullptr;
		}

		// The set-up home the player is in; null otherwise. Note: even when bLearn is false,
		// template-marked putBack displays still need to settle (core::SettlePutBack).
		home::Home* WatchedHome()
		{
			auto* home = home::HomeRegistry::Get().Current();
			if (!home || !home->layout || home->layoutBroken) {
				return nullptr;
			}
			if (Settings::GetSingleton().GetSorting().learn) {
				return home;
			}
			const bool hasPutBack = std::ranges::any_of(home->layout->displays, [](const auto& d) { return d.putBack; });
			return hasPutBack ? home : nullptr;
		}

		// A menu the player is busy in: the rack's weapon list, a plaque's message, a container.
		bool MenuUp()
		{
			auto* ui = RE::UI::GetSingleton();
			return !ui || ui->GameIsPaused() || ui->IsMenuOpen(RE::ContainerMenu::MENU_NAME) || ui->IsMenuOpen(RE::InventoryMenu::MENU_NAME) ||
			       ui->IsMenuOpen(RE::FavoritesMenu::MENU_NAME) || ui->IsMenuOpen(RE::MessageBoxMenu::MENU_NAME) || ui->IsMenuOpen(RE::GiftMenu::MENU_NAME);
		}

		bool Ours()
		{
			return Busy() || game::ItemMover::IsSuppressing();
		}

		void Build(std::string_view a_why)
		{
			g_base.clear();
			auto* home = WatchedHome();
			auto* cell = PlayerCell();
			g_cell = home && cell ? cell->GetFormID() : 0;
			g_watchedCell.store(g_cell, std::memory_order_relaxed);
			if (!g_cell) {
				return;
			}
			std::size_t unknown = 0;
			bool        settled = false;
			for (auto& d : game::FindDisplays(cell)) {
				if (!game::DisplayAvailable(d)) {
					continue;
				}
				auto contents = game::DisplayContents(d);
				unknown += contents ? 0 : 1;
				// A learned display waiting to be put back that holds it all now stops waiting (core::SettlePutBack).
				const auto  ref = game::ToFormRef(RE::TESForm::LookupByID(d.ref));
				auto*       entry = ref ? home->layout->FindDisplay(*ref) : nullptr;
				if (entry && contents && core::SettlePutBack(*entry, *contents)) {
					logger::info("Display {}: everything placed is back up", game::Describe(RE::TESForm::LookupByID(d.ref)));
					settled = true;
				}
				const auto id = d.ref;
				g_base.insert_or_assign(id, Entry{ std::move(d), std::move(contents) });
			}
			if (settled) {
				Controller::Get().SaveHomeLayout(*home);
			}
			logger::debug("Display watch ({}): {} displays in {} read ({} unknown)", a_why, g_base.size(), home->name, unknown);
		}

		// Builds once Dova Stash's own work is done (polling every 500 ms, up to a minute), then 1 s later.
		void RebuildWhenQuiet(std::uint64_t a_generation, std::string a_why, int a_tries = 120)
		{
			Later(500ms, [a_generation, why = std::move(a_why), a_tries]() mutable {
				if (a_generation != g_generation) {
					return;  // a newer change of ours, or another cell: that one rebuilds
				}
				if ((Ours() || MenuUp()) && a_tries > 0) {
					RebuildWhenQuiet(a_generation, std::move(why), a_tries - 1);
					return;
				}
				Later(1000ms, [a_generation, why = std::move(why), a_tries]() mutable {
					if (a_generation != g_generation) {
						return;
					}
					// Another move can start during the settling second without scheduling its own fill.
					if (Ours()) {
						if (a_tries > 0) {
							RebuildWhenQuiet(a_generation, std::move(why), a_tries - 1);
						}
						return;
					}
					g_rebuilding = false;
					Build(why);
				});
			});
		}

		// Reads the displays near `a_where` again; a change the player made is learned.
		void Check(std::uint64_t a_generation, RE::NiPoint3 a_where, RE::FormID a_cell)
		{
			if (a_generation != g_generation || g_rebuilding || Ours() || a_cell != g_cell || !PlayerCell() || PlayerCell()->GetFormID() != a_cell) {
				return;
			}
			auto* home = WatchedHome();
			if (!home) {
				return;
			}
			std::vector<game::FoundDisplay> changed;
			for (auto& [id, entry] : g_base) {
				auto* ref = RE::TESForm::LookupByID<RE::TESObjectREFR>(id);
				if (!ref || ref->GetPosition().GetDistance(a_where) > kReach) {
					continue;
				}
				auto after = game::DisplayContents(entry.display);
				// A single-item unique plaque (Axe, Fishfork, mask bust) can only ever hold its one item: placing or
				// taking it by hand is not a choice to learn and must leave Auto-fill on.
				const bool singleUnique = entry.display.kind == core::DisplayKind::Item && entry.display.unique && entry.display.items.size() <= 1;
				// Picking a book off a bookshelf in the world must not learn the remaining books or lock an empty shelf.
				const bool shelfRemoval = entry.display.kind == core::DisplayKind::Bookshelf && !core::AddedByHand(entry.contents, after);
				// A removal must not trigger learning the other slots on a shield plaque. Still record the empty
				// baseline below so placing even the same weapon back by hand is seen.
				if (!singleUnique && !shelfRemoval && core::ChangedByHand(entry.contents, after) && core::CanLearnDisplay(entry.display.kind, *after)) {
					logger::debug("Display watch: {} changed by hand ({} -> {} items)", game::Describe(ref), entry.contents->size(), after->size());
					changed.push_back(entry.display);
				}
				if (after) {
					entry.contents = std::move(after);
				}
			}
			for (const auto& d : changed) {
				Controller::Get().LearnDisplayByHand(home->cellId, d);
			}
		}

		// Waits until no menu is up (polling every 250 ms, up to two minutes), then checks after 1.5 s and again 3 s later.
		void CheckWhenSettled(std::uint64_t a_generation, RE::NiPoint3 a_where, RE::FormID a_cell, int a_tries = 480)
		{
			Later(250ms, [=]() {
				if (a_generation != g_generation) {
					return;
				}
				if (MenuUp() && a_tries > 0) {
					CheckWhenSettled(a_generation, a_where, a_cell, a_tries - 1);
					return;
				}
				Later(1500ms, [=]() {
					Check(a_generation, a_where, a_cell);
					Later(3000ms, [=]() { Check(a_generation, a_where, a_cell); });
				});
			});
		}
	}

	void OnActivated(RE::FormID a_ref, const RE::NiPoint3& a_where)
	{
		if (Ours()) {
			return;  // Dova Stash activating a plaque it fills (for the player), or a script answering its moves
		}
		auto* cell = PlayerCell();
		if (!cell || cell->GetFormID() != g_cell || g_base.empty()) {
			return;  // not a set-up home (or not read yet)
		}
		logger::trace("Display watch: the player activated {:08X}", a_ref);
		CheckWhenSettled(g_generation, a_where, g_cell);
	}

	void Ours(std::string_view a_why)
	{
		// A first fill may supersede the pending arrival or setup read. Even without a baseline yet,
		// replace that read with a fresh one once the fill settles. Build checks the current home.
		++g_generation;
		g_rebuilding = true;
		RebuildWhenQuiet(g_generation, std::string(a_why));
	}

	void OnCell(std::string_view a_why)
	{
		const auto generation = ++g_generation;
		g_base.clear();
		g_cell = 0;
		g_watchedCell.store(0, std::memory_order_relaxed);
		g_rebuilding = false;
		// Skip spawning a timer when the player is not in a set-up home (e.g. wilderness exterior crossings).
		if (!WatchedHome()) {
			return;
		}
		// Racks need their trigger's 3D, a shelf its first load: read a moment after the player arrived.
		Later(3000ms, [generation, why = std::string(a_why)]() {
			if (generation != g_generation.load()) {
				return;
			}
			if (Ours() || MenuUp()) {
				g_rebuilding = true;
				RebuildWhenQuiet(generation, why);
				return;
			}
			Build(why);
		});
	}

	void Reset()
	{
		++g_generation;
		g_watchedCell.store(0, std::memory_order_relaxed);
		if (const auto* tasks = SKSE::GetTaskInterface()) {
			tasks->AddTask([]() {
				g_base.clear();
				g_cell = 0;
				g_rebuilding = false;
			});
		}
	}

	RE::FormID WatchedCell() noexcept
	{
		return g_watchedCell.load(std::memory_order_relaxed);
	}
}
