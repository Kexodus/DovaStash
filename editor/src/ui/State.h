#pragma once

// What the editor remembers between runs (docs/EDITOR.md §3.6): the MO2 instance and profile last opened, the
// author name, the save target, the panels' layout, and each home's to-do stage (drafted -> reviewed -> validated -> saved) with where it was saved.
// One JSON file, %LOCALAPPDATA%\DovaStashEditor\state.json, written atomically after each change. Homes are keyed
// by their main cell's form reference ("Skyrim.esm|0x000165A8"), which does not depend on the load order.

#include <filesystem>
#include <map>
#include <optional>
#include <string>

namespace dova::editor::ui
{
	enum class HomeStage : int
	{
		None = 0,
		Drafted = 1,    // a draft was made and looked at
		Reviewed = 2,   // the author accepted, rejected or edited something
		Validated = 3,  // reviewed, and the checks find no problem
		Saved = 4,      // written to a template file
		Opened = 5      // opened on its template, no draft of it open: ranks between None and Drafted (StageRank)
	};

	[[nodiscard]] const char* HomeStageName(HomeStage a_stage);
	[[nodiscard]] int         StageRank(HomeStage a_stage);  // the order Advance raises in (Opened after None, before Drafted)

	struct HomeRecord
	{
		std::string name;
		HomeStage   stage{ HomeStage::None };
		std::string savedPath;
		std::string updated;  // "2026-10-12 14:03"
	};

	// The workspace's panels (docs/EDITOR-UX.md §2): open or collapsed, and their size in pixels.
	struct UiLayout
	{
		bool  railOpen{ true };
		float railWidth{ 0.0f };  // 0: the default
		bool  inspectorOpen{ true };
		float inspectorWidth{ 0.0f };
		bool  drawerOpen{ true };   // EDITOR-UX §2.5: the drawer opens at a third of the height
		float drawerHeight{ 0.0f };  // a fraction of the window's height; 0: a third (above 1: pixels, an older file)
		int   view{ 0 };             // 0 3D, 1 plan
		float textScale{ 0.0f };     // UI size factor on top of the DPI; 0 = Auto (from the monitor)
		std::string theme;           // the colour theme's name (ui/Themes.h); empty = Dova Stash
		bool  recordOpen{ false };   // the Selection panel's "Record details" unfolded

		friend bool operator==(const UiLayout&, const UiLayout&) = default;
	};

	// A short window at large text sizes cannot fit both side panels and the drawer. The strips
	// open one panel at a time here, leaving the normal workspace's saved preferences untouched.
	struct SidePanels
	{
		bool compact{ false };
		bool homes{ false };
		bool inspector{ false };

		void Fit(float a_width, float a_scale)
		{
			compact = a_width < (200.0f + 280.0f + 320.0f) * a_scale;  // the two minimum widths and a usable centre
		}
		[[nodiscard]] bool HomesOpen(const UiLayout& a_ui) const { return compact ? homes : a_ui.railOpen; }
		[[nodiscard]] bool InspectorOpen(const UiLayout& a_ui) const { return compact ? inspector : a_ui.inspectorOpen; }
		void ShowHomes(UiLayout& a_ui, bool a_open)
		{
			if (!compact) {
				a_ui.railOpen = a_open;
			} else {
				homes = a_open;
				if (a_open) {
					inspector = false;
				}
			}
		}
		void ShowInspector(UiLayout& a_ui, bool a_open)
		{
			if (!compact) {
				a_ui.inspectorOpen = a_open;
			} else {
				inspector = a_open;
				if (a_open) {
					homes = false;
				}
			}
		}
	};

	class EditorState
	{
	public:
		void Load();
		void Save() const;

		std::filesystem::path path;         // empty: File()
		bool                  memoryOnly{ false };  // screenshots: the defaults, never read or written

		std::optional<std::string> mo2;
		std::optional<std::string> profile;
		std::optional<std::string> data;  // a Skyrim Data folder picked without MO2 (used when no instance is remembered)
		std::string                author;
		std::map<std::string, HomeRecord> homes;  // main cell form ref -> record
		UiLayout                   ui;
		std::optional<UiLayout>    uiOnDisk;  // set: written instead of `ui` (the command line's view and drawer are for one run)
		std::string                saveTarget;  // the mod templates are saved into; empty: "Dova Stash Templates"

		// Raises a home's stage (never lowers it, except `a_force`) and saves.
		void Advance(const std::string& a_cell, const std::string& a_name, HomeStage a_stage, const std::string& a_savedPath = {}, bool a_force = false);
		[[nodiscard]] HomeStage StageOf(const std::string& a_cell) const;

		[[nodiscard]] static std::filesystem::path File();
	};
}
