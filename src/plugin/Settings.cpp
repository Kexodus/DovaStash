#include "Settings.h"

#include "Home/Store.h"

#include <SimpleIni.h>

#include <dova/core/CraftingStorage.h>
#include <dova/core/MenuSize.h>
#include <dova/core/QuickKeys.h>
#include <dova/core/TextFile.h>

namespace dova
{
	namespace
	{
		// SimpleIni's file API uses the process-wide CRT stream pool. Keep parsing in memory
		// and use the same checked OS-handle I/O as layouts, including during long sessions.
		bool ReadIni(CSimpleIniA& a_ini, const std::filesystem::path& a_path, std::string& a_error)
		{
			a_ini.SetUnicode();
			const auto bytes = core::ReadTextFile(a_path, &a_error);
			if (!bytes) {
				return false;
			}
			if (bytes->contains('\0')) {
				a_error = "unexpected NUL in UTF-8 settings";
				return false;
			}
			if (const auto rc = a_ini.LoadData(*bytes); rc < 0) {
				a_error = std::format("SimpleIni parse error {}", static_cast<int>(rc));
				return false;
			}
			return true;
		}

		std::int32_t GetInt(const CSimpleIniA& a_ini, const char* a_section, const char* a_key, std::int32_t a_default)
		{
			return static_cast<std::int32_t>(a_ini.GetLongValue(a_section, a_key, a_default));
		}

		bool GetBool(const CSimpleIniA& a_ini, const char* a_section, const char* a_key, bool a_default)
		{
			return a_ini.GetBoolValue(a_section, a_key, a_default);
		}

		float GetFloat(const CSimpleIniA& a_ini, const char* a_section, const char* a_key, float a_default)
		{
			return static_cast<float>(a_ini.GetDoubleValue(a_section, a_key, a_default));
		}

		// One INI key: section, name, and how to read/write/compare it in Settings::Values. The single
		// table keeps Load, Save and change detection in step.
		struct Key
		{
			const char* section;
			const char* name;
			std::function<void(const CSimpleIniA&, Settings::Values&, const Settings::Values&)> read;
			std::function<std::string(const Settings::Values&)>                                 write;
		};

		template <class T>
		std::string Str(T a_value)
		{
			if constexpr (std::is_same_v<T, bool>) {
				return a_value ? "true" : "false";
			} else {
				return std::format("{}", a_value);
			}
		}

#define DOVA_INT(SECTION, NAME, FIELD)                                                                                                   \
	Key { SECTION, NAME, [](const CSimpleIniA& i, Settings::Values& v, const Settings::Values& d) { v.FIELD = GetInt(i, SECTION, NAME, d.FIELD); }, \
		[](const Settings::Values& v) { return Str(v.FIELD); } }
#define DOVA_BOOL(SECTION, NAME, FIELD)                                                                                                   \
	Key { SECTION, NAME, [](const CSimpleIniA& i, Settings::Values& v, const Settings::Values& d) { v.FIELD = GetBool(i, SECTION, NAME, d.FIELD); }, \
		[](const Settings::Values& v) { return Str(v.FIELD); } }
#define DOVA_FLOAT(SECTION, NAME, FIELD)                                                                                                    \
	Key { SECTION, NAME, [](const CSimpleIniA& i, Settings::Values& v, const Settings::Values& d) { v.FIELD = GetFloat(i, SECTION, NAME, d.FIELD); }, \
		[](const Settings::Values& v) { return Str(v.FIELD); } }

		const std::vector<Key>& Keys()
		{
			static const std::vector<Key> keys{
				DOVA_INT("General", "iLogLevel", general.logLevel),
				DOVA_BOOL("General", "bAutoEnableTemplates", templates.autoEnable),
				DOVA_INT("Input", "iHotkey", input.hotkey),
				DOVA_INT("Input", "iGamepadHotkey", input.gamepadHotkey),
				DOVA_INT("Input", "iQuickModifier", input.quickModifier),
				DOVA_INT("Input", "iQuickDeposit", input.quickDeposit),
				DOVA_INT("Input", "iQuickSortAll", input.quickSortAll),
				DOVA_INT("Input", "iQuickOpenMaster", input.quickOpenMaster),
				DOVA_INT("Input", "iQuickRestock", input.quickRestock),
				DOVA_INT("Input", "iQuickSell", input.quickSell),
				DOVA_INT("Input", "iQuickSearch", input.quickSearch),
				DOVA_BOOL("Sorting", "bDistributeOnMasterClose", sorting.distributeOnMasterClose),
				DOVA_BOOL("Sorting", "bSortOnArrival", sorting.sortOnArrival),
				DOVA_BOOL("Sorting", "bLearn", sorting.learn),
				DOVA_INT("Sorting", "iSuggestCategoryAfter", sorting.suggestCategoryAfter),
				DOVA_INT("Sorting", "iLearnUndoSeconds", sorting.learnUndoSeconds),
				DOVA_INT("Sorting", "iAutoFillDisplays", sorting.fillDisplays),
				DOVA_INT("Sorting", "iManualFillDisplays", sorting.manualFill),
				DOVA_BOOL("Sorting", "bRestockAfterDeposit", sorting.restockAfterDeposit),
				DOVA_BOOL("Sorting", "bRestockOnLeave", sorting.restockOnLeave),
				DOVA_INT("Sorting", "iCraftingSupply", sorting.craftingSupply),
				DOVA_BOOL("Sorting", "bCraftingSupplyGear", sorting.craftingSupplyGear),
				DOVA_INT("Selling", "iSellPricePercent", selling.pricePercent),
				DOVA_INT("Selling", "iAutoSellHours", selling.autoSellHours),
				DOVA_BOOL("Selling", "bConfirmSell", selling.confirm),
				DOVA_INT("UI", "iMenuSize", ui.scale),
				DOVA_BOOL("UI", "bMatchGameUI", ui.matchGameUI),
				DOVA_BOOL("UI", "bPauseGame", ui.pauseGame),
				DOVA_BOOL("Integrations", "bQuickLoot", integrations.quickLoot),
				DOVA_BOOL("Integrations", "bQuickLootItemTags", integrations.quickLootItemTags),
				DOVA_BOOL("Integrations", "bQuickLootIcons", integrations.quickLootIcons),
				DOVA_BOOL("Integrations", "bActivatePrompt", integrations.activatePrompt),
				DOVA_BOOL("Overlay", "bEnabled", overlay.enabled),
				DOVA_FLOAT("Overlay", "fRadius", overlay.radius),
				DOVA_INT("Overlay", "iMaxIcons", overlay.maxIcons),
				DOVA_FLOAT("Overlay", "fIconSize", overlay.iconSize),
				DOVA_BOOL("Overlay", "bRequireLineOfSight", overlay.requireLineOfSight),
			};
			return keys;
		}

#undef DOVA_INT
#undef DOVA_BOOL
#undef DOVA_FLOAT

		// The quick keys by INI name, in the order a shared key is kept (the first verb keeps it; Search comes last).
		std::array<std::pair<const char*, std::int32_t*>, 6> QuickKeys(Settings::Input& a_input)
		{
			return { { { "iQuickDeposit", &a_input.quickDeposit }, { "iQuickSortAll", &a_input.quickSortAll },
				{ "iQuickRestock", &a_input.quickRestock }, { "iQuickOpenMaster", &a_input.quickOpenMaster }, { "iQuickSell", &a_input.quickSell },
				{ "iQuickSearch", &a_input.quickSearch } } };
		}
		static_assert(core::kQuickVerbCount == 6, "QuickKeys lists the verbs in core::QuickKeySet's order");

		// The quick keys as core sees them (core/QuickKeys.h): the modifier resolved, the verbs in QuickKeys' order.
		core::QuickKeySet QuickKeySetOf(Settings::Input a_input)
		{
			core::QuickKeySet set;
			set.modifier = Settings::QuickModifierKey(a_input);
			const auto keys = QuickKeys(a_input);
			for (std::size_t i = 0; i < keys.size(); ++i) {
				set.verbs[i] = *keys[i].second;
			}
			return set;
		}

		void SetQuickVerbs(Settings::Input& a_input, const core::QuickKeySet& a_set)
		{
			const auto keys = QuickKeys(a_input);
			for (std::size_t i = 0; i < keys.size(); ++i) {
				*keys[i].second = a_set.verbs[i];
			}
		}

		const char* QuickSlotName(std::size_t a_slot)
		{
			Settings::Input input;
			return a_slot == core::kQuickModifierSlot ? "iQuickModifier" : QuickKeys(input)[a_slot].first;
		}

		// Quick keys stay where the player put them (DESIGN §11.1): a change that would put two of them on one key, or
		// unbind a verb along with another change, keeps the key in use. The page refuses these first (bindQuick); this
		// holds for every way in (applySettings, the AutoTest's settings step).
		void KeepQuickKeys(const Settings::Values& a_now, Settings::Values& a_wanted)
		{
			auto       wanted = QuickKeySetOf(a_wanted.input);
			const auto refused = core::MergeQuickKeys(QuickKeySetOf(a_now.input), wanted);
			for (const auto& r : refused) {
				if (r.holder) {
					logger::debug("Settings: {} -> {} refused: {} has that key", QuickSlotName(r.slot), r.key, QuickSlotName(*r.holder));
				} else {
					logger::debug("Settings: {} -> {} refused: only its own Off unbinds a quick key, not another change", QuickSlotName(r.slot), r.key);
				}
				if (r.slot == core::kQuickModifierSlot) {
					// The modifier is iQuickModifier, or the hotkey while it follows it: both stay.
					a_wanted.input.quickModifier = a_now.input.quickModifier;
					a_wanted.input.hotkey = a_now.input.hotkey;
				}
			}
			SetQuickVerbs(a_wanted.input, wanted);
		}
	}

	Settings& Settings::GetSingleton() noexcept
	{
		static Settings singleton;
		return singleton;
	}

	void Settings::Validate(Values& a_values)
	{
		const Values def{};
		auto&        v = a_values;
		if (!IsValidKeyCode(v.input.hotkey)) {
			logger::warn("Settings: iHotkey={} is not a valid key code, using default {}", v.input.hotkey, def.input.hotkey);
			v.input.hotkey = def.input.hotkey;
		}
		if (v.input.gamepadHotkey != kNoKey && (v.input.gamepadHotkey < 266 || v.input.gamepadHotkey > 281)) {
			logger::warn("Settings: iGamepadHotkey={} is not a gamepad key code (266-281), disabling", v.input.gamepadHotkey);
			v.input.gamepadHotkey = kNoKey;
		}
		// Quick keys: the modifier a keyboard key, each verb's key a keyboard key or mouse button that is not the
		// modifier and not another verb's (the first verb keeps a shared key; a verb left off stays off).
		if (v.input.quickModifier != kNoKey && v.input.quickModifier != kHotkeyModifier && (v.input.quickModifier <= 0 || v.input.quickModifier > 255)) {
			logger::warn("Settings: iQuickModifier={} is not a keyboard key (1-255) or -2 (the hotkey), quick keys off", v.input.quickModifier);
			v.input.quickModifier = kNoKey;
		}
		for (auto [name, key] : QuickKeys(v.input)) {
			if (*key != kNoKey && (*key <= 0 || *key > 265)) {
				logger::warn("Settings: {}={} is not a keyboard key or mouse button (1-265), unbound", name, *key);
				*key = kNoKey;
			}
		}
		auto quick = QuickKeySetOf(v.input);
		for (const auto& d : core::DropSharedQuickKeys(quick)) {
			logger::warn("Settings: {}={} is {}'s key already, unbound", QuickSlotName(d.slot), d.key, QuickSlotName(*d.holder));
		}
		SetQuickVerbs(v.input, quick);
		if (v.general.logLevel < 0 || v.general.logLevel > 6) {
			logger::warn("Settings: iLogLevel={} is not 0-6, using default {}", v.general.logLevel, def.general.logLevel);
			v.general.logLevel = def.general.logLevel;
		}
		if (v.sorting.fillDisplays < 0 || v.sorting.fillDisplays > core::kDisplayFillMask) {
			logger::warn("Settings: iAutoFillDisplays={} is not 0-{}, using default {}", v.sorting.fillDisplays, core::kDisplayFillMask, def.sorting.fillDisplays);
			v.sorting.fillDisplays = def.sorting.fillDisplays;
		}
		if (v.sorting.manualFill < 0 || v.sorting.manualFill > core::kDisplayFillMask) {
			logger::warn("Settings: iManualFillDisplays={} is not 0-{}, using default {}", v.sorting.manualFill, core::kDisplayFillMask, def.sorting.manualFill);
			v.sorting.manualFill = def.sorting.manualFill;
		}
		if (v.sorting.craftingSupply < 0 || v.sorting.craftingSupply > 3) {
			logger::warn("Settings: iCraftingSupply={} is not 0-3, using default {}", v.sorting.craftingSupply, def.sorting.craftingSupply);
			v.sorting.craftingSupply = def.sorting.craftingSupply;
		}
		v.ui.scale = core::ClampMenuSize(v.ui.scale);  // same range as the settings page
		v.sorting.suggestCategoryAfter = std::clamp(v.sorting.suggestCategoryAfter, 0, 20);  // same ranges as the settings page
		v.sorting.learnUndoSeconds = std::clamp(v.sorting.learnUndoSeconds, 0, 30);
		v.selling.pricePercent = std::clamp(v.selling.pricePercent, 10, 200);
		v.selling.autoSellHours = std::clamp(v.selling.autoSellHours, 0, 168);
		// "nan"/"inf" in the INI parse as floats that std::clamp passes through: back to the defaults.
		if (!std::isfinite(v.overlay.radius)) {
			v.overlay.radius = def.overlay.radius;
		}
		if (!std::isfinite(v.overlay.iconSize)) {
			v.overlay.iconSize = def.overlay.iconSize;
		}
		v.overlay.radius = std::clamp(v.overlay.radius, 100.0f, 5000.0f);  // same ranges as the settings page
		v.overlay.maxIcons = std::clamp(v.overlay.maxIcons, 1, 32);
		v.overlay.iconSize = std::clamp(v.overlay.iconSize, 8.0f, 128.0f);
	}

	void Settings::Log(std::string_view a_prefix) const
	{
		std::string line;
		for (const auto& key : Keys()) {
			line += std::format("{}{}={}", line.empty() ? "" : " ", key.name, key.write(*_v.load()));
		}
		logger::info("{}: {}", a_prefix, line);
	}

	void Settings::Load()
	{
		const std::filesystem::path path{ kPath };

		// A missing INI with a copy in the player data folder (DESIGN §6.6): MO2's overwrite folder was cleared, or the mod
		// reinstalled. The copy brings the player's settings back.
		if (std::error_code ec; !std::filesystem::exists(path, ec) && home::Store::PlayerDataOutsideData()) {
			const auto copy = home::Store::PlayerFile("DovaStash.ini");
			if (std::filesystem::exists(copy, ec)) {
				if (std::filesystem::copy_file(copy, path, ec)) {
					logger::info("Settings: {} brought back from its copy {}", kPath, home::Store::PathText(copy));
				} else {
					logger::warn("Settings: could not bring {} back from {} ({})", kPath, home::Store::PathText(copy), ec.message());
				}
			}
		}
		// The release ships DovaStash.ini.default, never DovaStash.ini: the player's file is made from it on the first
		// load, outside the mod's own files (under MO2: in overwrite), so installing an update never resets it.
		if (std::error_code ec; !std::filesystem::exists(path, ec)) {
			auto shipped = path;
			shipped += ".default";
			if (std::filesystem::exists(shipped, ec)) {
				if (std::filesystem::copy_file(shipped, path, ec)) {
					logger::info("Settings: created {} from the shipped defaults", kPath);
				} else {
					logger::warn("Settings: could not create {} from {} ({}), using defaults", kPath, shipped.filename().string(), ec.message());
				}
			}
		}

		CSimpleIniA ini;
		std::string error;
		if (!ReadIni(ini, path, error)) {
			logger::info("Settings: {} not found or unreadable ({}), using defaults", kPath, error);
			ini.Reset();
		}

		const Values def{};
		Values       values{};
		for (const auto& key : Keys()) {
			key.read(ini, values, def);
		}
		// Before iCraftingSupply there was bCraftingSupply (on by default, and written by every save): only its
		// "false" was a choice, and it still means off.
		if (!ini.GetValue("Sorting", "iCraftingSupply") && !ini.GetBoolValue("Sorting", "bCraftingSupply", true)) {
			values.sorting.craftingSupply = static_cast<std::int32_t>(core::crafting::SupplySetting::Off);
			logger::info("Settings: bCraftingSupply=false (older INI) -> iCraftingSupply=1 (off)");
		}
		// Before iAutoFillDisplays (one switch per kind, Uniques one of them) there was iFillDisplayKinds (the kinds, and 32 for
		// "Uniques only", a mode over them), before it iFillDisplays (0 off, 1 uniques only, 2 all), and before that
		// bFillDisplays (on by default): each is read once as the same displays filled (core::DisplayFillFromKinds) and the
		// INI is written back with iAutoFillDisplays at once, so it never applies twice.
		bool resave = false;
		if (!ini.GetValue("Sorting", "iAutoFillDisplays")) {
			if (const auto* kinds = ini.GetValue("Sorting", "iFillDisplayKinds")) {
				values.sorting.fillDisplays = static_cast<std::int32_t>(core::DisplayFillFromKinds(static_cast<int>(ini.GetLongValue("Sorting", "iFillDisplayKinds", 31))));
				logger::info("Settings: iFillDisplayKinds={} (older INI) -> iAutoFillDisplays={}", kinds, values.sorting.fillDisplays);
				resave = true;
			} else if (const auto* legacy = ini.GetValue("Sorting", "iFillDisplays")) {
				values.sorting.fillDisplays = static_cast<std::int32_t>(core::DisplayFillFromLegacy(static_cast<int>(ini.GetLongValue("Sorting", "iFillDisplays", 2))));
				logger::info("Settings: iFillDisplays={} (older INI) -> iAutoFillDisplays={}", legacy, values.sorting.fillDisplays);
				resave = true;
			} else if (!ini.GetBoolValue("Sorting", "bFillDisplays", true)) {
				values.sorting.fillDisplays = static_cast<std::int32_t>(core::DisplayFill::Off);
				logger::info("Settings: bFillDisplays=false (older INI) -> iAutoFillDisplays=0 (none)");
				resave = true;
			}
		}
		// Before iMenuSize there was iMenuScale, whose 80 drew what 100 draws now (SkyUI's size): read once, the same
		// size on screen, and written back as iMenuSize at once so it never applies twice (core/MenuSize.h).
		if (!ini.GetValue("UI", "iMenuSize")) {
			if (const auto* legacy = ini.GetValue("UI", "iMenuScale")) {
				values.ui.scale = core::MenuSizeFromLegacyScale(GetInt(ini, "UI", "iMenuScale", 100));
				logger::info("Settings: iMenuScale={} (older INI) -> iMenuSize={}", legacy, values.ui.scale);
				resave = true;
			}
		}
		Validate(values);
		_v.store(std::make_shared<const Values>(values));
		Log("Settings");
		if (resave && Save()) {
			logger::info("Settings: saved to {}", kPath);
		}
	}

	Settings::Values Settings::Get() const
	{
		return *_v.load();
	}

	bool Settings::Save() const
	{
		const std::filesystem::path path{ kPath };
		const auto                  current = *_v.load();
		CSimpleIniA                 ini;
		std::string                 error;
		// Read the actual file before merging. A failed read must not erase another mod's
		// keys or the player's comments. Only a genuinely missing file may start empty.
		if (!ReadIni(ini, path, error)) {
			std::error_code ec;
			if (std::filesystem::exists(path, ec) || ec) {
				logger::error("Settings: cannot safely update {} ({})", kPath, error);
				return false;
			}
			ini.Reset();
		}
		if (!ini.GetValue("UI", "iMenuSize")) {  // replaces iMenuScale in an older INI: its comment goes with it
			ini.SetValue("UI", "iMenuSize", Str(current.ui.scale).c_str(),
				"; Size of the Prisma UI menus in percent (85-190). 100 matches SkyUI's menus and follows the screen height.");
		}
		if (!ini.GetValue("Sorting", "bRestockOnLeave")) {  // new key in an older INI: with its comment
			ini.SetValue("Sorting", "bRestockOnLeave", Str(current.sorting.restockOnLeave).c_str(),
				"; true = leaving a home tops you up the same way, from that home's containers (to its restock targets only).");
		}
		if (!ini.GetValue("Sorting", "iAutoFillDisplays")) {  // replaces iFillDisplayKinds in an older INI: its comment goes with it
			ini.SetValue("Sorting", "iAutoFillDisplays", Str(current.sorting.fillDisplays).c_str(),
				"; Enabled displays (add the numbers): 1 weapon racks, 2 mannequins, 4 item plaques,\n"
				"; 8 display cases, 16 bookshelves, 32 uniques (plaques and cases made for one item: masks, claws, Elder Scrolls,\n"
				"; filled in every home, set up or not). 63 = all, 0 = none. Left out: you dress those yourself. A display you\n"
				"; dress by hand is learned and left as you placed it.");
		}
		if (!ini.GetValue("Sorting", "iManualFillDisplays")) {
			ini.SetValue("Sorting", "iManualFillDisplays", Str(current.sorting.manualFill).c_str(),
				"; Among enabled types, these wait for Fill now. Same numbers as iAutoFillDisplays. 0 = all enabled types auto-fill.");
		}
		if (!ini.GetValue("UI", "bPauseGame")) {  // new key in an older INI: with its comment
			ini.SetValue("UI", "bPauseGame", Str(current.ui.pauseGame).c_str(),
				"; true = Dova Stash's menus pause the game while open. false = the world keeps running (the menu still takes the keys).");
		}
		for (const auto& key : Keys()) {
			ini.SetValue(key.section, key.name, key.write(current).c_str());
		}
		ini.Delete("Sorting", "bCraftingSupply");  // replaced by iCraftingSupply (read once by Load)
		ini.Delete("Sorting", "bFillDisplays");      // replaced by iAutoFillDisplays (read once by Load)
		ini.Delete("Sorting", "iFillDisplays");      // the same
		ini.Delete("Sorting", "iFillDisplayKinds");  // the same
		ini.Delete("UI", "iMenuScale");            // replaced by iMenuSize (read once by Load)
		ini.Delete("UI", "iMode");                 // menu style: Prisma UI is the only one now (ignored by Load)
		ini.Delete("UI", "bCenterMenus");          // UIExtensions' naming box, retired with the lists
		ini.Delete("Integrations", "iPromptIcons");  // the prompt's icon-font glyphs, retired: plain text only (ignored by Load)
		std::string bytes;
		if (const auto rc = ini.Save(bytes, true); rc < 0) {  // keep SaveFile's UTF-8 BOM
			logger::error("Settings: could not encode {} (code {})", kPath, static_cast<int>(rc));
			return false;
		}
		if (!core::WriteTextFileAtomic(path, bytes, &error)) {
			logger::error("Settings: could not write {} ({})", kPath, error);
			return false;
		}
		KeepCopy();
		return true;
	}

	void Settings::KeepCopy() const
	{
		if (!home::Store::PlayerDataOutsideData()) {
			return;
		}
		const std::filesystem::path path{ kPath };
		const auto                  copy = home::Store::PlayerFile("DovaStash.ini");
		std::error_code             ec;
		const auto                  written = std::filesystem::last_write_time(path, ec);
		if (ec) {
			return;  // no INI yet: nothing to keep
		}
		if (const auto kept = std::filesystem::last_write_time(copy, ec); !ec && kept == written) {
			return;  // the copy is this file (a copy keeps the write time)
		}
		std::filesystem::create_directories(copy.parent_path(), ec);
		auto temp = copy;
		temp += ".tmp";
		ec.clear();
		if (std::filesystem::copy_file(path, temp, std::filesystem::copy_options::overwrite_existing, ec) && !ec) {
			std::filesystem::rename(temp, copy, ec);
		}
		if (ec) {
			std::error_code ignored;
			std::filesystem::remove(temp, ignored);
			logger::warn("Settings: could not copy {} to {} ({})", kPath, home::Store::PathText(copy), ec.message());
		} else {
			logger::debug("Settings: copied {} to {}", kPath, home::Store::PathText(copy));
		}
	}

	std::vector<std::string> Settings::Update(Values a_values, bool* a_saved)
	{
		if (a_saved) {
			*a_saved = true;
		}
		const auto current = *_v.load();
		KeepQuickKeys(current, a_values);
		Validate(a_values);
		std::vector<std::string> changed;
		for (const auto& key : Keys()) {
			const auto before = key.write(current);
			const auto after = key.write(a_values);
			if (before != after) {
				changed.push_back(std::format("{} {} -> {}", key.name, before, after));
			}
		}
		if (changed.empty()) {
			return changed;
		}
		_v.store(std::make_shared<const Values>(a_values));
		for (const auto& c : changed) {
			logger::info("Settings: {}", c);
		}
		if (Save()) {
			logger::info("Settings: saved to {}", kPath);
		} else if (a_saved) {
			*a_saved = false;
		}
		return changed;
	}
}
