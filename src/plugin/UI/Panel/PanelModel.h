#pragma once

// The home and global snapshots the Prisma UI page renders (UI/Prisma/PrismaJson.cpp, DESIGN §5 "Threading").
//
// - Snapshots (Snapshot.h) are BUILT on the main thread only (Rebuild/Focus/BuildGlobal), from
//   HomeRegistry/Store/game forms, and published as immutable shared_ptrs under `_lock`.
// - Readers (Home()/Global()) may be on any thread and never touch RE:: objects, HomeRegistry or Store.
// - The page's actions run Controller actions on the main thread (UI/Prisma/PrismaActions.cpp), which
//   re-validate the cell id, then ask for a rebuild. RequestRefresh() coalesces rebuild requests from any thread.

#include "UI/Panel/Snapshot.h"

#include <mutex>

namespace dova::ui::panel
{
	// How a category pattern reads everywhere on the page: "*" Everything, "<id>.*" All <name>, "<id>" its name.
	// `a_nameOf` names a category id; nullopt (unknown) leaves the pattern as it is.
	[[nodiscard]] std::string PatternName(std::string_view a_pattern, const std::function<std::optional<std::string>(std::string_view)>& a_nameOf);
	// The same with the names of a snapshot's category tree (render thread).
	[[nodiscard]] std::string PatternName(const CategoryTree& a_tree, std::string_view a_pattern);

	enum class Refresh : std::uint8_t
	{
		Light,  // layout, containers, learned, keep (cheap)
		Full    // + per-category item counts (scans every managed container inventory)
	};

	class PanelModel
	{
	public:
		[[nodiscard]] static PanelModel& Get();

		// --- any thread ------------------------------------------------------------------------------
		[[nodiscard]] std::shared_ptr<const HomeSnapshot>   Home() const;
		[[nodiscard]] std::shared_ptr<const GlobalSnapshot> Global() const;

		// Coalesced: at most one rebuild task is queued at a time.
		void RequestRefresh(Refresh a_refresh);

		// --- main thread only ------------------------------------------------------------------------
		void Rebuild(Refresh a_refresh);
		// A card opened by the hotkey in cell `a_cellId`: remember the container to focus and the tab to
		// show, then rebuild (the focus is ignored once the player is in another cell).
		void Focus(std::uint32_t a_cellId, std::optional<core::FormRef> a_container, Tab a_tab);
		void BuildGlobal();

	private:
		PanelModel() = default;

		[[nodiscard]] std::shared_ptr<const CategoryTree> Categories();

		mutable std::mutex                    _lock;
		std::shared_ptr<const HomeSnapshot>   _home;
		std::shared_ptr<const GlobalSnapshot> _global;

		// main thread only
		std::shared_ptr<const CategoryTree> _categories;
		std::uint64_t                       _categoriesSerial{ 0 };  // Store::CategoriesSerial the tree was built for
		std::optional<core::FormRef>        _focus;
		std::uint32_t                       _focusCell{ 0 };
		std::uint64_t                       _focusSerial{ 0 };
		Tab                                 _focusTab{ Tab::None };
		std::uint64_t                       _serial{ 0 };
		std::uint64_t                       _globalSerial{ 0 };
		// The crosshair target last seen and the container it stands for (worked out again only when it changes:
		// a bookshelf's activator is found through its script).
		RE::RefHandle                _aimedHandle{ 0 };
		std::optional<core::FormRef> _aimed;
		// HomeSnapshot::ownChanges and what it was worked out for (home, template list, the setup as serialized).
		std::string _ownChangesKey;
		bool        _ownChanges{ false };

		std::atomic<bool>         _refreshQueued{ false };
		std::atomic<bool>         _fullQueued{ false };
	};
}
