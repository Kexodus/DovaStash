#include "home/Cell.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <utility>

#include "Util.h"
#include "dova/core/Template.h"
#include "esp/Pex.h"
#include "esp/Vmad.h"

namespace dova::editor::home
{
	using esp::FormKey;
	using esp::MakeSig;
	using esp::Sig;

	namespace
	{
		constexpr Sig kACHR = MakeSig("ACHR");
		constexpr Sig kCONT = MakeSig("CONT");
		constexpr Sig kNPC_ = MakeSig("NPC_");
		constexpr Sig kFLST = MakeSig("FLST");

		// Item record types a plaque or case script can be made for (esm_dump.py DISPLAY_ITEM_TYPES).
		constexpr Sig kDisplayItemTypes[] = { MakeSig("ARMO"), MakeSig("WEAP"), MakeSig("BOOK"), MakeSig("MISC"), MakeSig("ALCH"),
			MakeSig("INGR"), MakeSig("SLGM"), MakeSig("AMMO"), MakeSig("SCRL") };

		// A script's properties after merging the base record's with the reference's (the reference wins).
		struct MergedProp
		{
			esp::VmadProperty::Type type{ esp::VmadProperty::Type::None };
			std::vector<FormKey>    forms;
			std::int32_t            intValue{ 0 };
			bool                    boolValue{ false };
		};
		struct MergedScript
		{
			std::string                       name;
			std::map<std::string, MergedProp> props;  // lower-case property name
		};

		void Merge(esp::LoadOrder& a_lo, std::uint32_t a_plugin, std::span<const std::byte> a_vmad, std::vector<MergedScript>& a_out)
		{
			for (auto& s : esp::DecodeVmad(a_vmad)) {
				auto it = std::ranges::find_if(a_out, [&](const MergedScript& m) { return core::IEquals(m.name, s.name); });
				if (it == a_out.end()) {
					a_out.push_back(MergedScript{ s.name, {} });
					it = std::prev(a_out.end());
				}
				for (const auto& p : s.properties) {
					MergedProp mp{ p.type, {}, p.intValue, p.boolValue };
					for (const auto raw : p.objects) {
						mp.forms.push_back(a_lo.Resolve(a_plugin, raw));
					}
					it->props[core::ToLower(p.name)] = std::move(mp);
				}
			}
		}

		bool IsDisplayItem(const esp::RecordRef* a_rec)
		{
			return a_rec && std::ranges::find(kDisplayItemTypes, a_rec->type) != std::end(kDisplayItemTypes);
		}

		std::vector<FormKey> DisplayItems(esp::LoadOrder& a_lo, const MergedScript& a_script)
		{
			std::vector<FormKey> out;
			auto                 add = [&](const FormKey& k) {
                if (std::ranges::find(out, k) == out.end()) {
                    out.push_back(k);
                }
			};
			for (const auto& [name, prop] : a_script.props) {
				for (const auto& f : prop.forms) {
					const auto* rec = a_lo.Find(f);
					if (IsDisplayItem(rec)) {
						add(f);
					} else if (rec && rec->type == kFLST) {
						const auto subs = a_lo.Read(*rec);
						for (const auto& lnam : subs.GetAll(MakeSig("LNAM"))) {
							const auto item = a_lo.Resolve(rec->plugin, esp::Read<std::uint32_t>(lnam, 0));
							if (IsDisplayItem(a_lo.Find(item))) {
								add(item);
							}
						}
					}
				}
			}
			return out;
		}

		std::string RecordLabel(esp::LoadOrder& a_lo, const FormKey& a_key)
		{
			const auto* rec = a_lo.Find(a_key);
			if (!rec) {
				return a_lo.Format(a_key);
			}
			const auto subs = a_lo.Read(*rec);
			auto       edid = a_lo.EditorId(subs);
			return edid.empty() ? a_lo.Format(a_key) : edid;
		}

		std::optional<FormKey> FindExteriorCell(esp::LoadOrder& a_lo, const FormKey& a_world, std::int32_t a_x, std::int32_t a_y)
		{
			std::optional<FormKey> found;
			for (std::uint32_t i = 0; i < a_lo.PluginCount(); ++i) {
				for (const auto& c : a_lo.CellsOf(i)) {
					if (c.worldPersistent || c.world != a_world) {
						continue;
					}
					const auto subs = a_lo.Read(c.rec);
					const auto xclc = subs.Get(MakeSig("XCLC"));
					if (xclc && xclc->size() >= 8 && esp::Read<std::int32_t>(*xclc, 0) == a_x && esp::Read<std::int32_t>(*xclc, 4) == a_y) {
						found = c.key;
					}
				}
			}
			return found;
		}

		std::string LandTexture(esp::LoadOrder& a_lo, const FormKey& a_ltex)
		{
			const auto* ltex = a_lo.Find(a_ltex, MakeSig("LTEX"));
			if (!ltex) {
				return {};
			}
			const auto ls = a_lo.Read(*ltex);
			const auto tnam = ls.Get(MakeSig("TNAM"));
			if (!tnam || tnam->size() < 4) {
				return {};
			}
			const auto* txst = a_lo.Find(a_lo.Resolve(ltex->plugin, esp::Read<std::uint32_t>(*tnam, 0)), MakeSig("TXST"));
			if (!txst) {
				return {};
			}
			const auto ts = a_lo.Read(*txst);
			const auto tx00 = ts.Get(MakeSig("TX00"));
			return tx00 ? esp::ZString(*tx00) : std::string{};
		}

		std::optional<CellLand> LoadLand(esp::LoadOrder& a_lo, const FormKey& a_cell)
		{
			auto rec = a_lo.CellLandRecord(a_cell);
			if (!rec) {
				// A child worldspace (a walled city) using its parent's land: the parent's cell at the same grid.
				const auto* entry = a_lo.FindCell(a_cell);
				const auto* world = entry && entry->world ? a_lo.Find(*entry->world, MakeSig("WRLD")) : nullptr;
				if (!world) {
					return std::nullopt;
				}
				const auto ws = a_lo.Read(*world);
				const auto wnam = ws.Get(MakeSig("WNAM"));
				const auto pnam = ws.Get(MakeSig("PNAM"));
				const auto xclc = a_lo.Read(entry->rec).Get(MakeSig("XCLC"));
				if (!wnam || wnam->size() < 4 || !xclc || xclc->size() < 8 || (pnam && !pnam->empty() && (static_cast<std::uint8_t>((*pnam)[0]) & 1) == 0)) {
					return std::nullopt;
				}
				const auto parent = a_lo.Resolve(world->plugin, esp::Read<std::uint32_t>(*wnam, 0));
				if (const auto parentCell = FindExteriorCell(a_lo, parent, esp::Read<std::int32_t>(*xclc, 0), esp::Read<std::int32_t>(*xclc, 4))) {
					rec = a_lo.CellLandRecord(*parentCell);
				}
				if (!rec) {
					return std::nullopt;
				}
			}
			const auto subs = a_lo.Read(*rec);
			const auto vhgt = subs.Get(MakeSig("VHGT"));
			const auto* cell = a_lo.FindCell(a_cell);
			if (!vhgt || vhgt->size() < 4 + 33 * 33 || !cell) {
				return std::nullopt;
			}
			CellLand land;
			float     row = esp::Read<float>(*vhgt, 0);
			for (std::size_t y = 0; y < 33; ++y) {
				row += static_cast<float>(static_cast<std::int8_t>((*vhgt)[4 + y * 33]));
				float col = row;
				land.heights[y * 33] = col * 8.0f;
				for (std::size_t x = 1; x < 33; ++x) {
					col += static_cast<float>(static_cast<std::int8_t>((*vhgt)[4 + y * 33 + x]));
					land.heights[y * 33 + x] = col * 8.0f;
				}
			}
			if (const auto vnml = subs.Get(MakeSig("VNML")); vnml && vnml->size() >= 33 * 33 * 3) {
				land.normals.resize(33 * 33);
				for (std::size_t i = 0; i < 33 * 33; ++i) {
					for (std::size_t k = 0; k < 3; ++k) {
						land.normals[i][k] = static_cast<float>(static_cast<std::int8_t>((*vnml)[i * 3 + k])) / 127.0f;
					}
				}
			}
			if (const auto vclr = subs.Get(MakeSig("VCLR")); vclr && vclr->size() >= 33 * 33 * 3) {
				land.colors.resize(33 * 33);
				for (std::size_t i = 0; i < 33 * 33; ++i) {
					land.colors[i] = static_cast<std::uint32_t>((*vclr)[i * 3]) | (static_cast<std::uint32_t>((*vclr)[i * 3 + 1]) << 8) |
					                 (static_cast<std::uint32_t>((*vclr)[i * 3 + 2]) << 16) | 0xFF000000u;
				}
			}
			for (const auto& btxt : subs.GetAll(MakeSig("BTXT"))) {
				if (btxt.size() < 8) {
					continue;
				}
				const auto quadrant = static_cast<std::uint8_t>(btxt[4]);
				const auto raw = esp::Read<std::uint32_t>(btxt, 0);
				if (quadrant < 4 && raw != 0) {
					land.textures[quadrant] = LandTexture(a_lo, a_lo.Resolve(rec->plugin, raw));
				}
			}
			return land;
		}

		// The body a mannequin stands in: the NPC's skin (WNAM), else its race's, first armor addon's male model.
		std::string MannequinModel(esp::LoadOrder& a_lo, const FormKey& a_npc)
		{
			const auto* npc = a_lo.Find(a_npc, kNPC_);
			if (!npc) {
				return {};
			}
			const auto             ns = a_lo.Read(*npc);
			std::optional<FormKey> skin;
			if (const auto wnam = ns.Get(MakeSig("WNAM")); wnam && wnam->size() >= 4) {
				skin = a_lo.Resolve(npc->plugin, esp::Read<std::uint32_t>(*wnam, 0));
			} else if (const auto rnam = ns.Get(MakeSig("RNAM")); rnam && rnam->size() >= 4) {
				if (const auto* race = a_lo.Find(a_lo.Resolve(npc->plugin, esp::Read<std::uint32_t>(*rnam, 0)), MakeSig("RACE"))) {
					const auto rs = a_lo.Read(*race);
					if (const auto rw = rs.Get(MakeSig("WNAM")); rw && rw->size() >= 4) {
						skin = a_lo.Resolve(race->plugin, esp::Read<std::uint32_t>(*rw, 0));
					}
				}
			}
			const auto* armo = skin ? a_lo.Find(*skin, MakeSig("ARMO")) : nullptr;
			if (!armo) {
				return {};
			}
			// The addon covering the body (biped slot 32), else the first one with a model.
			const auto  as = a_lo.Read(*armo);
			std::string first;
			for (const auto& modl : as.GetAll(MakeSig("MODL"))) {
				if (modl.size() < 4) {
					continue;
				}
				if (const auto* arma = a_lo.Find(a_lo.Resolve(armo->plugin, esp::Read<std::uint32_t>(modl, 0)), MakeSig("ARMA"))) {
					const auto ms = a_lo.Read(*arma);
					const auto mod2 = ms.Get(MakeSig("MOD2"));
					if (!mod2 || mod2->size() <= 1) {
						continue;
					}
					auto slots = ms.Get(MakeSig("BOD2"));
					if (!slots) {
						slots = ms.Get(MakeSig("BODT"));
					}
					if (slots && slots->size() >= 4 && (esp::Read<std::uint32_t>(*slots, 0) & 0x4) != 0) {
						return esp::ZString(*mod2);
					}
					if (first.empty()) {
						first = esp::ZString(*mod2);
					}
				}
			}
			return first;
		}

		bool HasScript(const PlacedRef& a_ref, std::string_view a_name)
		{
			return std::ranges::any_of(a_ref.scripts, [&](const std::string& s) { return core::IEquals(s, a_name); });
		}
	}

	bool PlacedRef::IsContainer() const noexcept { return baseType == kCONT; }

	bool UsableContainer(const PlacedRef& a_ref) noexcept
	{
		return a_ref.IsContainer() && !a_ref.display && !a_ref.deleted && !a_ref.RemovedByMod() && !a_ref.respawns && !a_ref.ownedByOther && !(a_ref.enableParent && a_ref.enableOpposite);
	}

	bool UsableDisplay(const PlacedRef& a_ref) noexcept { return a_ref.display && !a_ref.deleted && !a_ref.RemovedByMod() && !(a_ref.enableParent && a_ref.enableOpposite); }

	namespace
	{
		// The words of an EditorID, lower case: "FXMistLow01" -> fx mist low, "defaultBlankTrigger" -> default blank
		// trigger (CamelCase and acronyms split, digits and separators dropped).
		std::vector<std::string> Words(std::string_view a_id)
		{
			std::vector<std::string> out;
			std::string              cur;
			auto flush = [&] {
				if (!cur.empty()) {
					out.push_back(std::exchange(cur, {}));
				}
			};
			auto upper = [](char c) { return c >= 'A' && c <= 'Z'; };
			auto lower = [](char c) { return c >= 'a' && c <= 'z'; };
			for (std::size_t i = 0; i < a_id.size(); ++i) {
				const char c = a_id[i];
				if (!upper(c) && !lower(c)) {
					flush();
					continue;
				}
				// A new word at an upper-case letter after a lower-case one, or at the last capital of an acronym.
				if (upper(c) && !cur.empty() && (lower(a_id[i - 1]) || (i + 1 < a_id.size() && lower(a_id[i + 1])))) {
					flush();
				}
				cur.push_back(static_cast<char>(upper(c) ? c - 'A' + 'a' : c));
			}
			flush();
			return out;
		}

		// Fog, mist, glows and light rays by name: Bethesda's effect statics all start with "FX" (FXMistLow01,
		// fxFogRolling, FXLightRaysVol...), mods name theirs after them. Whole words only: an alchemist's shelf, a
		// glowing mushroom, glow dust or a ceiling beam stay structure.
		bool EffectName(std::string_view a_id)
		{
			if (a_id.size() >= 2 && (a_id[0] == 'f' || a_id[0] == 'F') && (a_id[1] == 'x' || a_id[1] == 'X')) {
				return true;
			}
			const auto words = Words(a_id);
			for (std::size_t i = 0; i < words.size(); ++i) {
				const auto& w = words[i];
				const std::string_view next = i + 1 < words.size() ? std::string_view(words[i + 1]) : std::string_view{};
				if (w == "fx" || w == "mist" || w == "fog" || (w == "glow" && next != "dust") || w == "godrays" || w == "lightrays") {
					return true;  // glow dust is an ingredient
				}
				if ((w == "light" || w == "god") && (next == "ray" || next == "rays" || next == "beam" || next == "beams" || next == "shaft" || next == "shafts")) {
					return true;
				}
			}
			return false;
		}

		// An effect mesh: under meshes\effects, or a file named fx*.
		bool EffectModel(std::string_view a_model)
		{
			std::string m(a_model);
			std::ranges::replace(m, '/', '\\');
			std::ranges::transform(m, m.begin(), [](char c) { return static_cast<char>(c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c); });
			if (m.starts_with("meshes\\")) {
				m.erase(0, 7);
			}
			if (m.starts_with("effects\\") || m.find("\\effects\\") != std::string::npos) {
				return true;
			}
			const auto slash = m.rfind('\\');
			const std::string_view file = slash == std::string::npos ? std::string_view(m) : std::string_view(m).substr(slash + 1);
			return file.starts_with("fx");
		}
	}

	RefLayer LayerOf(const PlacedRef& a_ref)
	{
		// What a template can use, doors and people keep their layer whatever their mesh (a hidden chest on a
		// marker mesh, a rack's trigger).
		if (a_ref.display) {
			return RefLayer::Display;
		}
		if (a_ref.IsContainer()) {
			return RefLayer::Container;
		}
		const Sig t = a_ref.baseType;
		if (t == MakeSig("DOOR")) {
			return RefLayer::Door;
		}
		if (a_ref.recordType == kACHR || t == kNPC_ || t == MakeSig("LVLN")) {
			return RefLayer::Actor;
		}
		if (t == 0) {
			return RefLayer::Other;  // the base is in no loaded plugin
		}
		if (t == MakeSig("FURN")) {
			return RefLayer::Furniture;  // crafting stations and sit markers too (their mesh is a marker)
		}
		// Markers (room and portal bounds, multibounds, idle markers, xmarkers), trigger volumes, decals.
		if (IContains(a_ref.model, "marker") || IContains(a_ref.baseEditorId, "marker") || IContains(a_ref.baseEditorId, "trigger") ||
			IContains(a_ref.editorId, "trigger") || t == MakeSig("IDLM") || t == MakeSig("TXST")) {
			return RefLayer::Other;
		}
		if (t == MakeSig("EXPL") || t == MakeSig("HAZD") || t == MakeSig("SOUN") || t == MakeSig("PROJ") || t == MakeSig("ARTO")) {
			return RefLayer::Effect;
		}
		if (EffectName(a_ref.baseEditorId) || EffectName(a_ref.editorId) || (!a_ref.model.empty() && EffectModel(a_ref.model))) {
			return RefLayer::Effect;
		}
		if (t == MakeSig("LIGH")) {
			// A light emitter; a candle or a lantern (a light with a mesh) is an object, its flame an effect shader.
			return a_ref.model.empty() ? RefLayer::Effect : RefLayer::Structure;
		}
		if (a_ref.model.empty()) {
			return RefLayer::Other;  // activator volumes, statics without a mesh
		}
		if (t == MakeSig("ACTI")) {
			return RefLayer::Furniture;
		}
		return RefLayer::Structure;
	}

	std::string DisplayWord(const PlacedRef& a_ref)
	{
		if (!a_ref.display) {
			return {};
		}
		switch (*a_ref.display) {
		case core::DisplayKind::Rack:
			return "Rack";
		case core::DisplayKind::Mannequin:
			return "Mannequin";
		case core::DisplayKind::Item:
			return "Plaque";  // made for one item (the Displays table's Plaque filter)
		case core::DisplayKind::Case:
			return "Case";
		case core::DisplayKind::Bookshelf:
			return "Bookshelf";
		default:
			return "Display";
		}
	}

	std::string DisplayLabel(const PlacedRef& a_ref)
	{
		if (!a_ref.display) {
			return {};
		}
		std::string s = DisplayWord(a_ref);
		if (a_ref.rackType) {
			// What it holds first, in words that tell the kinds apart ("Weapon rack" takes no dagger or bow; "Any rack" anything).
			static constexpr const char* names[] = { "Rack", "Any rack", "Shield rack", "Weapon rack", "Dagger rack", "Large case rack" };
			const auto                   t = static_cast<int>(*a_ref.rackType);
			s = (t >= 1 && t <= 5) ? names[t] : names[0];
		} else if (!a_ref.displayItems.empty()) {
			s += " (" + std::to_string(a_ref.displayItems.size()) + " item" + (a_ref.displayItems.size() == 1 ? "" : "s") + ")";
		}
		return s;
	}

	std::string PlaceName(esp::LoadOrder& a_lo, const FormKey& a_cell)
	{
		if (auto name = a_lo.FirstCellName(a_cell); !name.empty()) {
			return name;
		}
		const auto* entry = a_lo.FindCell(a_cell);
		if (!entry) {
			return a_lo.Format(a_cell);
		}
		const auto subs = a_lo.Read(entry->rec);
		if (const auto xclc = subs.Get(MakeSig("XCLC")); entry->world && !entry->worldPersistent && xclc && xclc->size() >= 8) {
			const auto* world = a_lo.Find(*entry->world);
			const auto  worldName = world ? a_lo.FullName(*world, a_lo.Read(*world)) : std::string{};
			return (worldName.empty() ? RecordLabel(a_lo, *entry->world) : worldName) + " (" + std::to_string(esp::Read<std::int32_t>(*xclc, 0)) + ", " +
			       std::to_string(esp::Read<std::int32_t>(*xclc, 4)) + ")";
		}
		auto edid = a_lo.EditorId(subs);
		return edid.empty() ? a_lo.Format(a_cell) : edid;
	}

	std::optional<CellInfo> LoadCell(esp::LoadOrder& a_lo, const FormKey& a_cell, const LoadCellOptions& a_options)
	{
		const auto* entry = a_lo.FindCell(a_cell);
		if (!entry) {
			return std::nullopt;
		}
		CellInfo info;
		info.key = a_cell;
		info.world = entry->world;
		info.lastOverride = a_lo.PluginAt(entry->rec.plugin).Name();
		{
			const auto subs = a_lo.Read(entry->rec);
			info.editorId = a_lo.EditorId(subs);
			info.name = a_lo.FullName(entry->rec, subs);
			if (const auto data = subs.Get(MakeSig("DATA")); data && !data->empty()) {
				info.interior = (static_cast<std::uint8_t>((*data)[0]) & 1) != 0;
			}
			if (const auto xclc = subs.Get(MakeSig("XCLC")); xclc && xclc->size() >= 8) {
				info.grid = std::array{ esp::Read<std::int32_t>(*xclc, 0), esp::Read<std::int32_t>(*xclc, 4) };
			}
			if (const auto xown = subs.Get(MakeSig("XOWN")); xown && xown->size() >= 4) {
				info.owner = a_lo.Resolve(entry->rec.plugin, esp::Read<std::uint32_t>(*xown, 0));
				info.ownerLabel = RecordLabel(a_lo, *info.owner);
				const bool skyrim = core::IEquals(a_lo.FileName(info.owner->file), "Skyrim.esm");
				info.ownedByPlayer = skyrim && (info.owner->id == 0x7 || info.owner->id == 0xDB1);  // Player, PlayerFaction
				static constexpr const char* kGame[] = { "Skyrim.esm", "Update.esm", "Dawnguard.esm", "HearthFires.esm", "Dragonborn.esm" };
				const auto&                  ownerFile = a_lo.FileName(info.owner->file);
				info.ownedByHomeFaction = !info.ownedByPlayer && info.owner->file == a_cell.file &&
				                          std::ranges::none_of(kGame, [&](const char* g) { return core::IEquals(ownerFile, g); }) &&
				                          a_lo.Find(*info.owner, MakeSig("FACT")) != nullptr;
			}
			if (const auto xlcn = subs.Get(MakeSig("XLCN")); xlcn && xlcn->size() >= 4) {
				info.location = a_lo.Resolve(entry->rec.plugin, esp::Read<std::uint32_t>(*xlcn, 0));
				info.locationLabel = RecordLabel(a_lo, *info.location);
				if (const auto* loc = a_lo.Find(*info.location, MakeSig("LCTN"))) {
					const auto ls = a_lo.Read(*loc);
					if (const auto kwda = ls.Get(MakeSig("KWDA"))) {
						for (std::size_t i = 0; i + 4 <= kwda->size(); i += 4) {
							info.locationKeywords.push_back(RecordLabel(a_lo, a_lo.Resolve(loc->plugin, esp::Read<std::uint32_t>(*kwda, i))));
						}
					}
				}
			}
			if (const auto xezn = subs.Get(MakeSig("XEZN")); xezn && xezn->size() >= 4) {
				const auto ez = a_lo.Resolve(entry->rec.plugin, esp::Read<std::uint32_t>(*xezn, 0));
				info.encounterZone = RecordLabel(a_lo, ez);
				if (const auto* ezRec = a_lo.Find(ez, MakeSig("ECZN"))) {
					const auto es = a_lo.Read(*ezRec);
					if (const auto data = es.Get(MakeSig("DATA")); data && data->size() >= 11) {
						info.neverResets = (static_cast<std::uint8_t>((*data)[10]) & 1) != 0;
					}
				}
			}
		}

		if (!entry->world) {
			info.interior = true;  // in the CELL group, not a worldspace's: an override without the DATA flag (USCCCP's Myrwatch) is still inside
		}
		if (info.interior && info.name.empty()) {
			info.name = a_lo.FirstCellName(a_cell);  // an override that dropped the name (Myrwatch under a patch)
		}
		if (!info.interior) {
			info.land = LoadLand(a_lo, a_cell);
		}

		std::vector<std::pair<std::size_t, FormKey>> fronts;  // ref index -> linked ref (keyword-less XLKR)
		for (const auto& rec : a_lo.CellRefRecords(a_cell)) {
			if (rec.flags & esp::kRecDeleted) {
				continue;
			}
			const auto subs = a_lo.Read(rec);
			PlacedRef  r;
			r.key = a_lo.KeyOf(rec);
			r.recordType = rec.type;
			r.editorId = a_lo.EditorId(subs);
			r.persistent = (rec.flags & esp::kRecPersistent) != 0;
			r.initiallyDisabled = (rec.flags & esp::kRecInitiallyDisabled) != 0;
			if (const auto name = subs.Get(MakeSig("NAME")); name && name->size() >= 4) {
				r.base = a_lo.Resolve(rec.plugin, esp::Read<std::uint32_t>(*name, 0));
			}
			if (const auto data = subs.Get(MakeSig("DATA")); data && data->size() >= 24) {
				for (std::size_t i = 0; i < 3; ++i) {
					r.position[i] = esp::Read<float>(*data, i * 4);
					r.rotation[i] = esp::Read<float>(*data, 12 + i * 4);
				}
			}
			if (const auto xscl = subs.Get(MakeSig("XSCL")); xscl && xscl->size() >= 4) {
				r.scale = esp::Read<float>(*xscl, 0);
			}
			if (const auto xown = subs.Get(MakeSig("XOWN")); xown && xown->size() >= 4) {
				const auto owner = a_lo.Resolve(rec.plugin, esp::Read<std::uint32_t>(*xown, 0));
				const bool skyrim = core::IEquals(a_lo.FileName(owner.file), "Skyrim.esm");
				r.ownedByOther = !(skyrim && (owner.id == 0x7 || owner.id == 0xDB1)) &&  // Player, PlayerFaction
				                 !(info.ownedByHomeFaction && owner == *info.owner);      // the faction the player joins with the home
			}
			if (const auto xesp = subs.Get(MakeSig("XESP")); xesp && xesp->size() >= 4) {
				r.enableParent = a_lo.Resolve(rec.plugin, esp::Read<std::uint32_t>(*xesp, 0));
				r.enableOpposite = xesp->size() >= 8 && (esp::Read<std::uint32_t>(*xesp, 4) & 1) != 0;
				r.oppositePlayer = r.enableOpposite && r.enableParent->id == 0x14 && core::IEquals(a_lo.FileName(r.enableParent->file), "Skyrim.esm");
			}
			if (const auto xtel = subs.Get(MakeSig("XTEL")); xtel && xtel->size() >= 4) {
				r.teleportDoor = a_lo.Resolve(rec.plugin, esp::Read<std::uint32_t>(*xtel, 0));
				if (xtel->size() >= 16) {
					r.teleportPosition = std::array{ esp::Read<float>(*xtel, 4), esp::Read<float>(*xtel, 8), esp::Read<float>(*xtel, 12) };
				}
			}
			for (const auto& xlkr : subs.GetAll(MakeSig("XLKR"))) {
				if (xlkr.size() >= 8 && esp::Read<std::uint32_t>(xlkr, 0) == 0) {
					fronts.emplace_back(info.refs.size(), a_lo.Resolve(rec.plugin, esp::Read<std::uint32_t>(xlkr, 4)));
				}
			}

			std::vector<MergedScript> scripts;
			if (const auto* base = r.base.Valid() ? a_lo.Find(r.base) : nullptr) {
				r.baseType = base->type;
				const auto bs = a_lo.Read(*base);
				r.baseEditorId = a_lo.EditorId(bs);
				r.baseName = a_lo.FullName(*base, bs);
				// Armor: MODL links the armature; the world model is MOD2 (male) or MOD4 (female).
				const bool armor = base->type == MakeSig("ARMO");
				for (const auto sig : armor ? std::initializer_list<Sig>{ MakeSig("MOD2"), MakeSig("MOD4") } : std::initializer_list<Sig>{ MakeSig("MODL") }) {
					if (const auto modl = bs.Get(sig); modl && modl->size() > 1) {
						r.model = esp::ZString(*modl);
						break;
					}
				}
				if (const auto obnd = bs.Get(MakeSig("OBND")); obnd && obnd->size() >= 12) {
					for (std::size_t i = 0; i < 6; ++i) {
						r.bounds[i] = esp::Read<std::int16_t>(*obnd, i * 2);
					}
					r.hasBounds = true;
				}
				if (const auto kwda = bs.Get(MakeSig("KWDA"))) {
					r.keywords = a_lo.KeywordIds(base->plugin, *kwda);
				}
				if (base->type == kCONT) {
					if (const auto cd = bs.Get(MakeSig("DATA")); cd && !cd->empty()) {
						r.respawnFlag = (static_cast<std::uint8_t>((*cd)[0]) & 0x02) != 0;
						r.respawns = r.respawnFlag && !info.neverResets;
					}
				}
				if (const auto vmad = bs.Get(MakeSig("VMAD"))) {
					Merge(a_lo, base->plugin, *vmad, scripts);
				}
			}
			if (const auto vmad = subs.Get(MakeSig("VMAD"))) {
				Merge(a_lo, rec.plugin, *vmad, scripts);
			}
			for (const auto& s : scripts) {
				r.scripts.push_back(s.name);
			}

			// Displays (DESIGN §8.4, as esm_dump.py find_displays).
			const auto findScript = [&](std::string_view n) -> const MergedScript* {
				const auto it = std::ranges::find_if(scripts, [&](const MergedScript& m) { return core::IEquals(m.name, n); });
				return it == scripts.end() ? nullptr : &*it;
			};
			if (rec.type == kACHR || r.baseType == kNPC_) {
				if (findScript("MannequinActivatorSCRIPT")) {
					r.display = core::DisplayKind::Mannequin;
					r.model = MannequinModel(a_lo, r.base);
				}
			} else if (const auto* rack = findScript("WeaponRackActivateSCRIPT")) {
				r.display = core::DisplayKind::Rack;
				int type = 1;
				if (const auto it = rack->props.find("racktype"); it != rack->props.end()) {
					type = it->second.intValue;
				}
				if (const auto it = rack->props.find("patch14coaracks"); it != rack->props.end() && it->second.boolValue) {
					type = 3;
				}
				if (type >= 1 && type <= 5) {
					r.rackType = static_cast<core::RackType>(type);
				}
			} else if (r.baseType == kCONT && findScript("PlayerBookShelfContainerScript")) {
				r.display = core::DisplayKind::Bookshelf;
			} else if (auto* pex = a_lo.Scripts();
					   pex && (r.baseType == MakeSig("ACTI") || r.baseType == kCONT || r.baseType == MakeSig("MSTT") || r.baseType == MakeSig("STAT"))) {
				// As the game sees it (src/plugin/Game/Displays.cpp InspectDisplay): a script pointing at items is a
				// plaque only when it keeps a "placed" flag or shows the item on a linked marker (the Creation Club's
				// display scripts), a case only when it takes items in (OnItemAdded). Any other script that names an
				// item (a dining table that sets out a meal) is no display.
				for (const auto& s : scripts) {
					auto items = DisplayItems(a_lo, s);
					if (!items.empty() && (r.baseType == kCONT ? pex->Handles(s.name, "OnItemAdded") : pex->HasPlacedFlag(s.name) || pex->IsMarkerDisplay(s.name))) {
						r.display = r.baseType == kCONT ? core::DisplayKind::Case : core::DisplayKind::Item;
						r.displayItems = std::move(items);
						break;
					}
				}
			}
			info.refs.push_back(std::move(r));
		}

		for (const auto& [index, target] : fronts) {
			const auto it = std::ranges::find_if(info.refs, [&](const PlacedRef& p) { return p.key == target; });
			if (it != info.refs.end() && it->IsContainer() && info.refs[index].baseType == MakeSig("ACTI")) {
				info.refs[index].opens = target;
			}
		}

		if (a_options.resolveDoors) {
			esp::FormKeySet wanted;
			for (const auto& r : info.refs) {
				if (r.teleportDoor) {
					wanted.insert(*r.teleportDoor);
				}
			}
			const auto cells = wanted.empty() ? esp::FormKeyMap<FormKey>{} : a_lo.FindCellsOfRefs(wanted);
			for (const auto& r : info.refs) {
				if (!r.teleportDoor) {
					continue;
				}
				DoorLink   link{ r.key, *r.teleportDoor, std::nullopt, {}, false };
				const auto it = cells.find(*r.teleportDoor);
				const auto* dest = it != cells.end() ? a_lo.FindCell(it->second) : nullptr;
				link.destinationWorld = dest ? dest->world : std::nullopt;
				if (!dest) {
					link.destinationLabel = "(other side not in the loaded plugins)";
				} else if (dest->worldPersistent && dest->world && r.teleportPosition) {
					// A persistent exterior door lives in the worldspace's persistent cell: the place the
					// player arrives at (XTEL position) gives the grid cell.
					const auto gx = static_cast<std::int32_t>(std::floor((*r.teleportPosition)[0] / 4096.0f));
					const auto gy = static_cast<std::int32_t>(std::floor((*r.teleportPosition)[1] / 4096.0f));
					link.destinationCell = FindExteriorCell(a_lo, *dest->world, gx, gy);
					// The names players see: the exterior cell's own ("Whiterun"), else its world's at the grid cell ("Skyrim (-3, -17)").
					std::string name = link.destinationCell ? a_lo.FirstCellName(*link.destinationCell) : std::string{};
					if (name.empty()) {
						const auto* world = a_lo.Find(*dest->world);
						const auto  worldName = world ? a_lo.FullName(*world, a_lo.Read(*world)) : std::string{};
						name = (worldName.empty() ? RecordLabel(a_lo, *dest->world) : worldName) + " (" + std::to_string(gx) + ", " + std::to_string(gy) + ")";
					}
					link.destinationLabel = std::move(name);
				} else {
					link.destinationCell = it->second;
					link.destinationInterior = !dest->world.has_value();
					link.destinationLabel = PlaceName(a_lo, it->second);
				}
				info.doors.push_back(std::move(link));
			}
		}
		return info;
	}

	std::vector<CellInfo> LoadNeighbourCells(esp::LoadOrder& a_lo, const CellInfo& a_cell, int a_radius)
	{
		std::vector<CellInfo> out;
		if (a_cell.interior || !a_cell.world || !a_cell.grid) {
			return out;
		}
		// One pass over the worldspace's cells instead of one per neighbour.
		std::map<std::pair<std::int32_t, std::int32_t>, FormKey> wanted;
		for (std::uint32_t i = 0; i < a_lo.PluginCount(); ++i) {
			for (const auto& c : a_lo.CellsOf(i)) {
				if (c.worldPersistent || c.world != a_cell.world) {
					continue;
				}
				const auto subs = a_lo.Read(c.rec);
				const auto xclc = subs.Get(MakeSig("XCLC"));
				if (!xclc || xclc->size() < 8) {
					continue;
				}
				const auto x = esp::Read<std::int32_t>(*xclc, 0), y = esp::Read<std::int32_t>(*xclc, 4);
				if (std::abs(x - (*a_cell.grid)[0]) <= a_radius && std::abs(y - (*a_cell.grid)[1]) <= a_radius && !(c.key == a_cell.key)) {
					wanted[{ x, y }] = c.key;
				}
			}
		}
		for (const auto& [grid, key] : wanted) {
			if (auto cell = LoadCell(a_lo, key, LoadCellOptions{ .resolveDoors = false })) {
				out.push_back(std::move(*cell));
			}
		}
		return out;
	}

	HomeCandidate ScoreHome(const CellInfo& a_cell, bool a_overridesOther)
	{
		HomeCandidate h;
		h.cell = a_cell.key;
		h.editorId = a_cell.editorId;
		h.name = a_cell.name;
		h.interior = a_cell.interior;
		h.overridesOther = a_overridesOther;
		h.references = static_cast<int>(a_cell.refs.size());
		for (const auto& r : a_cell.refs) {
			if (r.IsContainer()) {
				++h.containers;
				h.respawning += r.respawns ? 1 : 0;
			}
			h.usable += UsableContainer(r) ? 1 : 0;
			h.usableDisplays += UsableDisplay(r) ? 1 : 0;
			if (r.display) {
				switch (*r.display) {
				case core::DisplayKind::Rack:
					++h.racks;
					break;
				case core::DisplayKind::Mannequin:
					++h.mannequins;
					break;
				default:
					++h.plaques;
					break;
				}
			}
		}
		h.playerHouseKeyword = std::ranges::any_of(a_cell.locationKeywords, [](const std::string& k) { return core::IEquals(k, "LocTypePlayerHouse"); });
		h.ownedByPlayer = a_cell.ownedByPlayer;
		h.ownedByHomeFaction = a_cell.ownedByHomeFaction;
		h.neverResets = a_cell.neverResets;
		if (h.playerHouseKeyword) {
			h.score += 4;
			h.reasons.push_back("LocTypePlayerHouse");
		}
		if (h.ownedByPlayer) {
			h.score += 3;
			h.reasons.push_back("owned by the player");
		}
		if (h.ownedByHomeFaction) {
			h.score += 2;
			h.reasons.push_back("owned by its mod's faction");
		}
		if (h.neverResets) {
			h.score += 1;
			h.reasons.push_back("never resets");
		}
		const int usable = h.containers - h.respawning;
		if (usable >= 1) {
			h.score += usable >= 5 ? 2 : 1;
			h.reasons.push_back(std::to_string(usable) + " containers in its main cell that keep their items");
		}
		if (h.racks + h.mannequins + h.plaques > 0) {
			h.score += 1;
			h.reasons.push_back("displays");
		}
		if (h.mannequins > 0 && h.respawning == 0) {
			h.score += 2;
			h.reasons.push_back("mannequins, nothing respawns");
		}
		return h;
	}

	std::vector<HomeCandidate> FindHomes(esp::LoadOrder& a_lo, std::uint32_t a_plugin, bool a_exteriors)
	{
		std::vector<HomeCandidate> out;
		const auto                 self = a_lo.FileId(a_lo.PluginAt(a_plugin).Name());
		for (const auto& c : a_lo.CellsOf(a_plugin)) {
			if (c.worldPersistent || (c.world && !a_exteriors)) {
				continue;
			}
			const auto cell = LoadCell(a_lo, c.key, LoadCellOptions{ .resolveDoors = false });
			if (!cell || (!cell->interior && !a_exteriors)) {
				continue;
			}
			auto h = ScoreHome(*cell, c.key.file != self);
			if (h.containers > 0 || h.score >= 2) {
				out.push_back(std::move(h));
			}
		}
		std::ranges::stable_sort(out, [](const HomeCandidate& a, const HomeCandidate& b) {
			return a.score != b.score ? a.score > b.score : a.containers > b.containers;
		});
		return out;
	}

}
