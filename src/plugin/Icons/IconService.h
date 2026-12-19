#pragma once

// Icons borrowed from the player's own UI (DESIGN §1 principle 6, §10.3). Dova Stash ships no art:
// every icon is a frame label in an SWF the player already has. Container icons come from the
// category definitions ("icon" in Categories/*.json), resolved against the SWFs the player's SkyUI is
// configured with (Interface/skyui/config.txt [Appearance] icons.item.source / icons.category.source), and over
// those the settings the player changed in game (SkyUI's MCM keeps them in the save: Refresh).
//
// Any thread after Load() (kDataLoaded, after home::Store::Load()). Refresh swaps the sources atomically.

namespace dova::icons
{
	// Reads SkyUI's config.txt icon settings (which SWFs the player's icons live in). Logs them.
	void Load();
	// Applies SkyUI's in-game overrides (SKI_SettingsManager's _overrideKeys/_overrideValues on SkyUI's configuration
	// quest) over config.txt: a game loaded, the Journal Menu (where the MCM lives) closed, or the inventory opened. Main thread. True when
	// the sources changed (logged at info); callers drop what they cached from the old ones.
	bool Refresh(std::string_view a_why);

	// The category's own "icon" (falling back to the nearest ancestor category that has one), with
	// SkyUI's default SWFs replaced by the player's configured ones. Empty when none. Accepts a binding
	// pattern too ("weapons.*" -> "weapons"; "*" -> empty).
	[[nodiscard]] core::IconRef ForCategory(std::string_view a_categoryId);

	// The master's icon in the icon rows (overlay, QuickLoot): the Dova Stash logo (Data/Interface/DovaStash/logo-icon.dds,
	// user-approved, DESIGN §1 principle 6). An image, not an SWF frame: IsImage.
	[[nodiscard]] core::IconRef MasterIcon();
	// The icon is a whole image file (loadMovie shows it as is; no frame label to go to).
	[[nodiscard]] bool IsImage(const core::IconRef& a_icon) noexcept;
	// Gives an icon clip on a Scaleform movie (the overlay's, QuickLoot's) its colour: `a_color` flat, as SkyUI's setRGB, or
	// the art's own colours for nullopt (core::TintFor). Call on every icon change, coloured or not: a reused clip keeps its
	// last colour otherwise (DESIGN §10.3). Returns the transform the clip has afterwards, read back (Color.getTransform),
	// nullopt when it cannot be read. UI thread.
	std::optional<core::IconTint> ApplyTint(RE::GFxMovieView* a_movie, RE::GFxValue& a_clip, const std::optional<std::uint32_t>& a_color);
	// The icon "Mark in the world" floats over a display (overlay::SetMarked), by its kind (overlay::MarkIconKey: "rack",
	// "mannequin", "item", "case", "bookshelf"): Dova Stash's own display-kind art, the page's KIND_ICONS drawn white
	// (Data/Interface/DovaStash/mark-<key>.dds, tools/prisma-preview/mark-icons.js), since the game has no icon for a weapon
	// rack or a mannequin. An image, like MasterIcon. Empty when the file is missing (loose or in an archive; checked once).
	[[nodiscard]] core::IconRef ForDisplayMark(std::string_view a_key);

	// ForCategory, plus "*" -> SkyUI's "All" category icon. For showing every pattern a container is
	// bound to.
	[[nodiscard]] core::IconRef ForPattern(std::string_view a_pattern);

	// The sell chest's icon: SkyUI's "All" category icon with the gold icon as its badge (DESIGN §10.3), both from the
	// SWFs the player's SkyUI is configured with; the gold is SkyUI's own (`misc_gold`, its colour unless item colours
	// are off).
	[[nodiscard]] core::IconRef SellIcon();

	// The icon the player's inventory shows for an item (SkyUI's own pick, core::SkyUIDefaultIcon: a cuirass, boots, a
	// sword), from the item SWF their SkyUI is configured with, uncoloured when they turned item colours off. I4 rules
	// are not applied.
	[[nodiscard]] core::IconRef ForItem(const core::ItemInfo& a_item);
	// The same with the player's I4 rules applied (Data/SKSE/Plugins/InventoryInjector/*.json, read at Load()): the icon
	// their inventory shows ("Note"'s scroll). ForItem when they have none.
	[[nodiscard]] core::IconRef ForInventoryItem(const core::ItemInfo& a_item);
	// Player filters' own icons (DESIGN §7.3): the icon most of a filter's items wear (sort::RefreshFilterIcons). ForCategory
	// gives a filter's before its group's. True when anything changed (the page's icons are then sent again).
	bool SetFilterIcons(std::unordered_map<std::string, core::IconRef> a_icons);

	// Icon for a container, stable for as long as its layout entry does not change (DESIGN §10.3):
	// master -> the Dova Stash logo (MasterIcon); sell chest -> SkyUI's "All" category icon; bound -> the first bound pattern's category icon ("*" ->
	// "All"); learned-only -> the icon of the category most of its learned items belong to; ignored or
	// unmanaged -> empty. The container's current contents never matter.
	[[nodiscard]] core::IconRef ForContainer(const core::Layout& a_layout, RE::TESObjectREFR* a_container);

	// Everything a container holds, as icons: QuickLoot's bottom-right row and the floating overlay show
	// the same row. Master: the Dova Stash logo (MasterIcon). Sell chest: SkyUI's "All" icon alone. Bound: one icon per bound pattern in binding order
	// (duplicates shown once), at most `a_max`, the rest counted in `extra` ("+N"). Learned-only: its
	// single ForContainer icon. Ignored or unmanaged: empty.
	struct IconRow
	{
		std::vector<core::IconRef> icons;
		std::size_t                extra{ 0 };

		[[nodiscard]] bool Empty() const noexcept { return icons.empty(); }
		bool               operator==(const IconRow&) const = default;
	};
	[[nodiscard]] IconRow RowForContainer(const core::Layout& a_layout, RE::TESObjectREFR* a_container, std::size_t a_max = 5);

	// The icon as SVG, for the Prisma page (docs/PRISMA-UI.md §3.2): the frame `label` of the SWF the icon names (loose
	// or in an archive, so a mod that replaces the SWF wins as it does in SkyUI), converted by core::SwfMovie and drawn
	// in the icon's colour; a badge is drawn into its bottom-right quarter (core::ComposeBadgeSvg), and left off when it
	// has no SVG. nullopt when the SWF or the label is missing or the frame is not plain vector art (bitmaps):
	// the page shows its dot then. Cached per (source, label, colour); each failure is logged once, at debug.
	[[nodiscard]] std::optional<std::string> Svg(const core::IconRef& a_icon);

	// The player's button art for a key, as SVG (docs/PRISMA-UI.md §4.5): frame `a_code` (an SKSE key code: keyboard,
	// mouse or gamepad) of the "ButtonArt" sprite in Interface/skyui/buttonart.swf, the file SkyUI's menus and QuickLoot
	// IE import, so whatever UI skin replaces it (loose or in an archive) draws it. nullopt without that file or frame:
	// the page names the key in plain text then, as the game does without SkyUI. Cached per code.
	[[nodiscard]] std::optional<std::string> KeyArtSvg(std::int32_t a_code);
	// Drops parsed SwfMovie geometry trees after SVG generation while keeping rendered SVGs cached. Any thread.
	void ReleaseSwfMovies();
}
