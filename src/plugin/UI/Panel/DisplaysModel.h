#pragma once

// Data for the Menu Framework "Displays" page (DESIGN §10.1, §8.4): every display Dova Stash recognises in
// the current home's loaded cells, plus the layout's display entries it cannot see from here. Same
// threading contract as PanelModel: the snapshot is built on the MAIN thread (SKSE task) and only read on
// the render thread; every action is a closure posted to the main thread, followed by a rebuild.
//
// Scanning a cell for displays runs the VM's script lookups for every reference, so it happens only when
// the home or its loaded cells change, or on the page's Refresh button. The periodic rebuild while the page
// is shown only re-reads the state of the displays already found (used, full, what they hold).
//
// Display kinds are handled generically (core::DisplayKindName): a kind added later shows up with its own
// name, and gets the category picker when ui::DisplayCategoryChoices offers it any (per what it holds: a
// shield rack's picker is not a weapon rack's).

#include "Game/Displays.h"

#include <dova/core/Icons.h>

#include <mutex>

namespace dova::ui::panel
{
	// One line of a display's category picker.
	struct DisplayChoice
	{
		std::string pattern;  // "weapons.*", "weapons.bows"
		std::string label;    // "All Weapons", "Bows"
	};

	// A display kind present in this home (filters, bulk actions).
	struct DisplayKindInfo
	{
		core::DisplayKind kind{ core::DisplayKind::Rack };
		std::string       name;    // "Rack", "Plaque"
		std::string       plural;  // "racks", "plaques"
		std::size_t       total{ 0 };  // displays: a display case once, however many slots
		std::size_t       unlisted{ 0 };  // not in the setup: what "Use all" turns on (a display case once, however many slots)
		std::size_t       ignored{ 0 };   // in the setup but turned off: "Use all" leaves them off
		std::vector<core::FormRef> unlistedRefs;  // every one, slots of a case each
	};

	struct DisplayRow
	{
		core::FormRef                    ref;
		std::string                      refText;
		std::string                      name;  // the entry's label, else the game name
		std::optional<core::DisplayKind> kind;  // nullopt: a layout entry without `kind` that is not loaded here
		std::optional<core::DisplayFit>  fit;   // what it holds (its category picker); nullopt with `kind`
		std::string                      kindName;
		// A rack slot inside a vanilla display case (game::FoundDisplay::caseRef): the case's glass lid and its name. The
		// page lists the case under Display cases, its slots inside it; the slot keeps its own entry (keyed by `ref`) and
		// fills as a rack, under the Display cases switch. `name` is the case's (unless labelled) and `kindName` "Display case".
		std::optional<core::FormRef>     caseRef;
		std::string                      caseName;
		// A shield plaque (game::FoundDisplay::plaqueRef): its slots' rows are merged into one, keyed by its key slot
		// (`ref`), listing every slot (`slots`, as they hang) and what each holds; its picker (`choices`) offers what one
		// of them takes. Actions on `ref` apply to every slot (Controller).
		bool                             plaque{ false };
		std::optional<core::FormRef>     plaqueRef;  // a slot's row before the merge
		std::vector<core::FormRef>       slots;
		std::vector<DisplayChoice>       choices;
		std::string                      area;  // multi-cell homes: its area ("" otherwise, or unknown)
		bool                             here{ false };    // in the player's cell: Fill now works
		bool                             loaded{ false };  // found in a loaded cell of the home
		bool                             available{ false };  // built (racks: the trigger has 3D)
		bool                             listed{ false };  // has a layout entry
		bool                             used{ false };    // in use (core::DisplayInUse): listed and not ignored, or Uniques only's
		bool                             unique{ false };  // bound to its own items (core::IsUniqueDisplay): the Uniques filter, Uniques only
		bool                             autoUsed{ false };  // used by Uniques only without a setup entry
		bool                             ignored{ false };
		bool                             full{ false };   // nothing more goes on it (Fill now is not offered)
		bool                             empty{ false };  // holds nothing
		std::vector<std::string>         categories;     // the entry's patterns
		std::string                      categoriesText;  // their names, or "any weapon" / "any armor"
		bool                             mannequin{ false };
		bool                             hasSet{ false };
		std::optional<core::FormRef>     set;      // the entry's `set` (a piece of it)
		std::string                      setName;  // mannequins: "Ebony", "Auto"
		std::vector<std::string>         madeFor;  // plaques, cases: what it is made for; racks, mannequins: preferred items
		bool                             only{ false };
		// Mannequins (core/Outfit.h): the saved outfit it wears (linked, same pieces; "" none), and whether it wears a piece
		// its dressing would not put on (a chosen set's or its own outfit's; dressed by hand or changed since): the card's
		// Custom mark.
		std::string                      outfitId;
		std::string                      outfitName;
		bool                             custom{ false };
		// Learned (core/DisplayLearn.h): the player placed, took off or swapped what it holds by hand, and Auto-fill leaves it
		// as it is. `putBack`: a template brought what it learned, and the next fill puts it back. A plaque: any slot.
		bool                             learned{ false };
		bool                             putBack{ false };
		// The pieces the card lists one by one, with where each is now (read when the model is built, never per frame): a
		// learned display's contents, else a mannequin's own or saved outfit. A plaque: its slots' in order.
		struct Piece
		{
			enum class State : std::uint8_t
			{
				On,       // on the display now
				Have,     // on the player or in a stash container (`where`)
				Missing,  // nowhere Dova Stash can reach: Put back / Redress skips it
			};
			std::string   name;
			core::IconRef icon;
			State         state{ State::Missing };
			std::string   where;  // Have: "on you" or the container's name
		};
		std::vector<Piece>               pieces;
		// Other named targets (e.g. a plaque's item). Search can show where they are without counting
		// them as learned pieces for Put back, including on a plaque with a mix of learned and free slots.
		std::vector<Piece>               targets;
		std::string                      takesText;  // one line: categories, set, made for
		std::string                      holdsText;  // "Ebony Cuirass, Ebony Boots", "full", "empty"
		std::vector<std::string>         holdsNames; // every held name (a title can hold a comma), for the Prisma list
		std::vector<std::string>         holdsCategories;  // each held item's category id ("" when none), beside holdsNames: the rail's pills
		std::vector<core::IconRef>       holdsIcons;       // each held item's inventory icon (icons::ForInventoryItem: I4 over SkyUI), beside holdsNames
		std::string                      haystack;   // lowercase text the search box looks in
	};

	struct DisplaysSnapshot
	{
		std::uint64_t serial{ 0 };

		bool          inHome{ false };
		bool          enabled{ false };  // the home has a player layout
		bool          broken{ false };   // its setup file does not parse
		bool          multiCell{ false };
		std::uint32_t cellId{ 0 };
		std::string   homeName;
		std::string   hereArea;  // multi-cell homes: the area the player is in
		// Which displays fill (DESIGN §8.4): the home's own choice (nullopt: the settings'), and the settings' one.
		std::optional<core::DisplayFill> homeFill;
		core::DisplayFill                globalFill{ core::DisplayFill::All };
		std::optional<core::DisplayFill> homeManualFill;
		core::DisplayFill                globalManualFill{ core::DisplayFill::Off };

		std::vector<DisplayRow>                                 rows;
		std::vector<DisplayKindInfo>                            kinds;    // kinds present, in enum order
		std::map<core::DisplayFit, std::vector<DisplayChoice>> choices;  // category picker per fit (none for plaques, cases)
		// The player's saved outfits (Outfits.json): the mannequin card's outfit picker. `pieces` are names ("" for a piece
		// whose plugin is not loaded is left out; `missing` counts those). `outfitsProblem`: "" fine, "missing", "broken";
		// `outfitsBackup` the copy's date when there is a problem.
		struct OutfitRow
		{
			std::string              id;
			std::string              name;
			std::vector<std::string> pieces;
			std::size_t              missing{ 0 };
		};
		std::vector<OutfitRow> outfits;
		std::string            outfitsProblem;
		std::string            outfitsBackup;
		// The display the player looks at, found as the hotkey finds it (the crosshair, else the one in view):
		// marked "(looking at it)", selected when nothing is, and scrolled into view once each time it changes.
		std::optional<std::size_t> aimedRow;
	};

	class DisplaysModel
	{
	public:
		[[nodiscard]] static DisplaysModel& Get();

		// Any thread.
		[[nodiscard]] std::shared_ptr<const DisplaysSnapshot> Snapshot() const;
		// Any thread. Coalesced; at most every few seconds unless `a_now`. `a_rescan` looks for displays in
		// the loaded cells again (the page's Refresh button).
		void RequestRefresh(bool a_now = false, bool a_rescan = false);
		// Runs `a_action` on the main thread, then rebuilds the snapshot.
		void Post(std::function<void()> a_action);

	private:
		DisplaysModel() = default;

		void Rebuild();  // main thread

		mutable std::mutex                      _lock;
		std::shared_ptr<const DisplaysSnapshot> _snapshot;
		std::atomic<bool>                       _queued{ false };
		std::atomic<bool>                       _rescan{ false };
		std::atomic<std::int64_t>               _lastMs{ 0 };
		std::uint64_t                           _serial{ 0 };  // main thread

		// main thread: the displays found in the last scan, and what was scanned (the player's cell, then the
		// home's other loaded cells).
		std::vector<RE::FormID>         _scannedCells;
		std::vector<game::FoundDisplay> _found;
		std::map<RE::FormID, core::DisplayFit> _fits;  // what each found display holds (racks: read once per scan)
		RE::RefHandle                _aimedHandle{ 0 };  // the crosshair target `_aimed` was worked out for
		std::optional<core::FormRef> _aimed;
	};
}
