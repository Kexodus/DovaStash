#pragma once

// The in-game UI (docs/PRISMA-UI.md): each hotkey context opens its card in the one Prisma UI view. The Controller's
// routing (what the hotkey found) decides which; this class only points the models at the target and tells the page
// which card to show. Main thread. Implementations must not keep Home& or REFR pointers across frames: the page's
// actions carry the cell id and FormRefs back through the Controller, which re-validates them.
//
// Prisma UI is the only menu interface. Without it (Available() false) the Controller does not open cards: the hotkey
// says "Dova Stash needs Prisma UI" (kNeedsPrismaUI), notices go to the HUD and questions to native message boxes;
// quick keys, sorting, QuickLoot and the overlay work as usual.

#include "Home/HomeRegistry.h"
#include "UI/DisplayMenu.h"
#include "UI/MessageBox.h"

namespace dova::ui
{
	class PrismaStashUI
	{
	public:
		[[nodiscard]] static PrismaStashUI& Get();

		// kDataLoaded: creates the view and hands it the questions (ShowMessageBox). False, with an error in the log,
		// when Prisma UI is not installed or the view cannot be made.
		bool Init();
		// The view is there (Prisma UI installed and the view made).
		[[nodiscard]] bool Available() const;

		// `a_master` may be null (pressed the hotkey at nothing, or the master is not loaded/available).
		void OpenMasterMenu(home::Home& a_home, RE::TESObjectREFR* a_master);
		void OpenContainerMenu(home::Home& a_home, RE::TESObjectREFR* a_container);
		// Home without a player layout: restore the last setup, make the container the master, or the template.
		// `a_container` may be null.
		void OpenSetupPrompt(home::Home& a_home, RE::TESObjectREFR* a_container);
		// A cell another home's template lists (Home::PartOfTemplate, DESIGN §6.7), no setup anywhere: Use template
		// "<name>" (Controller::UsePartOfTemplate), which sets up the whole home from here.
		void OpenPartOfPrompt(home::Home& a_home, std::string_view a_template);
		// Outside a home, in a cell that can join the home the player came from (DESIGN §6.7).
		void OpenAreaPrompt(const home::HomeRegistry::AreaOffer& a_offer);
		// The hotkey outside any home: the global settings.
		void OpenSettings();
		// The home manager on one of its tabs ("containers", "displays", "learned", "home", "settings"; empty: the tab
		// the player left it on): the hotkey's long press and its letter chords (DESIGN §11.1). `a_part`: where the page lands
		// ("keep" or "restock": the keep rules' Restock section, for the Restock quick key with nothing to restock).
		void OpenManager(home::Home& a_home, std::string_view a_tab, std::string_view a_part = {});
		// The search chord: the spotlight (docs/PRISMA-UI.md §4.5) over `a_home` (null outside a set-up home: Settings only).
		void OpenSearch(home::Home* a_home);
		// The hotkey in a home whose setup file is broken: the recovery card (its latest backup and Reset home).
		void OpenSetupRecovery(home::Home& a_home);
		// A display's card: use it, pick its categories, fill it now; a mannequin's armor set and outfit.
		void OpenDisplayMenu(const DisplayMenu& a_menu);
		// A door of a set-up home (DESIGN §8.7): its mark, Restock when used, Never or Automatic.
		void OpenDoorMenu(home::Home& a_home, RE::TESObjectREFR* a_door);
		// A toast on the page (with or without the input), led by the icon of what it is about (`a_icon`, MessageBox.h);
		// the HUD without Prisma UI, plain text. `a_outcome` Failed: the action did not happen (the warning mark, a red rule).
		void Notify(std::string_view a_message, Notice a_icon, Outcome a_outcome = Outcome::Done);
		// The current home or its layout may have changed outside the page (cell change, learned items).
		void OnHomeChanged();
		// The template list was scanned again (a template was saved).
		void OnTemplatesChanged();
		// True while the page is on screen with the input.
		[[nodiscard]] bool IsActive() const;
		// Takes the page off the screen so the world takes input again (before a container menu opens from it).
		void Close();

	private:
		PrismaStashUI() = default;
	};
}
