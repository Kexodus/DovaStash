#include "Game/FormUtil.h"

namespace dova::game
{
	namespace
	{
		// The engine's file names are in the ANSI code page (Skyrim is a non-Unicode application); FormRefs,
		// JSON files and our file names are UTF-8.
		std::string AnsiToUtf8(std::string_view a_text)
		{
			if (std::ranges::all_of(a_text, [](char c) { return static_cast<unsigned char>(c) < 0x80; })) {
				return std::string(a_text);
			}
			const int wide = MultiByteToWideChar(CP_ACP, 0, a_text.data(), static_cast<int>(a_text.size()), nullptr, 0);
			if (wide <= 0) {
				return std::string(a_text);
			}
			std::wstring w(static_cast<std::size_t>(wide), L'\0');
			MultiByteToWideChar(CP_ACP, 0, a_text.data(), static_cast<int>(a_text.size()), w.data(), wide);
			const int narrow = WideCharToMultiByte(CP_UTF8, 0, w.data(), wide, nullptr, 0, nullptr, nullptr);
			if (narrow <= 0) {
				return std::string(a_text);
			}
			std::string out(static_cast<std::size_t>(narrow), '\0');
			WideCharToMultiByte(CP_UTF8, 0, w.data(), wide, out.data(), narrow, nullptr, nullptr);
			return out;
		}

		struct CaseInsensitiveHash
		{
			using is_transparent = void;
			[[nodiscard]] std::size_t operator()(std::string_view a_sv) const noexcept
			{
				std::size_t h = 14695981039346656037ull;
				for (unsigned char ch : a_sv) {
					if (ch >= 'A' && ch <= 'Z') {
						ch = static_cast<unsigned char>(ch - 'A' + 'a');
					}
					h ^= ch;
					h *= 1099511628211ull;
				}
				return h;
			}
		};

		struct CaseInsensitiveEqual
		{
			using is_transparent = void;
			[[nodiscard]] bool operator()(std::string_view a_lhs, std::string_view a_rhs) const noexcept
			{
				return core::IEquals(a_lhs, a_rhs);
			}
		};

		struct FileSlot
		{
			const RE::TESFile* file{ nullptr };
			std::string        utf8;
		};

		struct FileTables
		{
			std::array<FileSlot, 256>                                                                   full{};
			std::vector<FileSlot>                                                                       light;   // index = smallFileCompileIndex
			std::unordered_map<std::string, const RE::TESFile*, CaseInsensitiveHash, CaseInsensitiveEqual> byName;  // UTF-8 file name (transparent CI lookup)
			std::vector<std::string>                                                                    names;   // UTF-8
			bool                                                                                        ready{ false };
		};

		FileTables& Tables()
		{
			static FileTables tables;
			return tables;
		}

		std::string AddFile(FileTables& a_tables, const RE::TESFile* a_file)
		{
			const auto name = a_file->GetFilename();
			if (name.empty()) {
				return {};
			}
			auto utf8 = AnsiToUtf8(name);
			a_tables.byName.emplace(utf8, a_file);
			a_tables.names.emplace_back(utf8);
			return utf8;
		}

		bool IsLightLoaded(const RE::TESFile* a_file) noexcept
		{
			return a_file->compileIndex == 0xFE;
		}
	}

	void InitFormUtil()
	{
		auto& t = Tables();
		t = FileTables{};

		auto* dh = RE::TESDataHandler::GetSingleton();
		if (!dh) {
			logger::error("FormUtil: TESDataHandler unavailable");
			return;
		}

		const auto fullCount = dh->GetLoadedModCount();
		if (auto** mods = dh->GetLoadedMods()) {
			for (std::uint32_t i = 0; i < fullCount; ++i) {
				const auto* file = mods[i];
				if (!file) {
					continue;
				}
				auto utf8 = AddFile(t, file);
				t.full[file->compileIndex] = FileSlot{ file, std::move(utf8) };
			}
		}

		const auto lightCount = dh->GetLoadedLightModCount();
		if (auto** mods = dh->GetLoadedLightMods()) {
			for (std::uint32_t i = 0; i < lightCount; ++i) {
				const auto* file = mods[i];
				if (!file) {
					continue;
				}
				const auto idx = file->smallFileCompileIndex;
				if (idx >= t.light.size()) {
					t.light.resize(static_cast<std::size_t>(idx) + 1);
				}
				auto utf8 = AddFile(t, file);
				t.light[idx] = FileSlot{ file, std::move(utf8) };
			}
		}

		t.ready = true;
		logger::info("FormUtil: {} full + {} light plugins loaded", fullCount, lightCount);
	}

	bool IsFormUtilReady() noexcept
	{
		return Tables().ready;
	}

	std::optional<core::FormRef> ToFormRef(const RE::TESForm* a_form)
	{
		if (!a_form) {
			return std::nullopt;
		}
		const auto id = a_form->GetFormID();
		const auto hi = id >> 24;
		if (hi == 0xFF) {
			return std::nullopt;  // created at runtime: no stable identity
		}

		const auto&     t = Tables();
		const FileSlot* slot = nullptr;
		std::uint32_t   local = 0;
		if (hi == 0xFE) {
			const auto idx = (id >> 12) & 0xFFF;
			if (idx < t.light.size() && t.light[idx].file) {
				slot = &t.light[idx];
			}
			local = id & 0xFFF;
		} else {
			if (t.full[hi].file) {
				slot = &t.full[hi];
			}
			local = id & 0x00FFFFFF;
		}

		if (slot) {
			return core::FormRef{ slot->utf8, local };
		}
		// Should not happen once InitFormUtil ran; fall back to the defining file.
		const auto* file = a_form->GetFile(0);
		if (!file) {
			return std::nullopt;
		}
		local = a_form->GetLocalFormID() & core::FormRef::kMaxLocalId;
		return core::FormRef{ AnsiToUtf8(file->GetFilename()), local };
	}

	std::optional<RE::FormID> FormIdOf(const core::FormRef& a_ref)
	{
		if (!a_ref.IsValid()) {
			return std::nullopt;
		}
		const auto& t = Tables();
		const auto  it = t.byName.find(std::string_view(a_ref.plugin));
		if (it == t.byName.end()) {
			return std::nullopt;
		}
		const auto* file = it->second;
		if (IsLightLoaded(file)) {
			if (a_ref.localId > 0xFFF) {
				return std::nullopt;  // not addressable in a light plugin; never guess
			}
			return 0xFE000000u | (static_cast<std::uint32_t>(file->smallFileCompileIndex) << 12) | a_ref.localId;
		}
		return (static_cast<std::uint32_t>(file->compileIndex) << 24) | (a_ref.localId & 0x00FFFFFF);
	}

	RE::TESForm* LookupForm(const core::FormRef& a_ref)
	{
		const auto id = FormIdOf(a_ref);
		return id ? RE::TESForm::LookupByID(*id) : nullptr;
	}

	RE::TESObjectREFR* LookupRef(const core::FormRef& a_ref)
	{
		auto* form = LookupForm(a_ref);
		return form ? form->AsReference() : nullptr;
	}

	const std::vector<std::string>& LoadedPlugins()
	{
		return Tables().names;
	}

	RE::PlayerCharacter* Player()
	{
		return RE::PlayerCharacter::GetSingleton();
	}

	std::string Describe(const RE::TESForm* a_form)
	{
		if (!a_form) {
			return "<none>";
		}
		std::string name = a_form->GetName();
		if (name.empty()) {
			name = a_form->GetFormEditorID();
		}
		if (const auto* ref = a_form->AsReference(); ref && name.empty()) {
			// References rarely have a name of their own: "Chest (ref)" from the base object.
			if (const auto* base = ref->GetBaseObject()) {
				name = base->GetName();
				if (name.empty()) {
					name = base->GetFormEditorID();
				}
				if (!name.empty()) {
					name += " (ref)";
				}
			}
		}
		const auto ref = ToFormRef(a_form);
		return std::format("{} [{}]", name.empty() ? "?" : name,
			ref ? ref->ToString() : std::format("dynamic {:08X}", a_form->GetFormID()));
	}

	std::string RefName(RE::TESObjectREFR* a_ref)
	{
		if (!a_ref) {
			return {};
		}
		if (const char* name = a_ref->GetDisplayFullName(); name && *name) {
			return name;
		}
		if (const auto* base = a_ref->GetBaseObject()) {
			if (const char* name = base->GetName(); name && *name) {
				return name;
			}
			if (const char* edid = base->GetFormEditorID(); edid && *edid) {
				return edid;
			}
		}
		return std::format("{:08X}", a_ref->GetFormID());
	}

	std::string SetRefName(RE::TESObjectREFR* a_ref, std::string_view a_name)
	{
		if (!a_ref) {
			return {};
		}
		// CommonLib's SetDisplayName assigns the new name while the old ExtraTextDisplayData still holds the old one, and
		// BSFixedString's pool matches case-insensitively: the lookup would hand back the old spelling. Remove first.
		a_ref->extraList.RemoveByType(RE::ExtraDataType::kTextDisplayData);
		if (!a_name.empty()) {
			const RE::BSFixedString name(std::string(a_name).c_str());
			a_ref->SetDisplayName(name, true);
		}
		return SavedRefName(a_ref).empty() ? BaseName(a_ref) : SavedRefName(a_ref);
	}

	namespace
	{
		const RE::ExtraTextDisplayData* PlayerText(RE::TESObjectREFR* a_ref)
		{
			const auto* text = a_ref ? a_ref->extraList.GetByType<RE::ExtraTextDisplayData>() : nullptr;
			if (!text || text->displayNameText || text->ownerQuest ||
				text->ownerInstance.get() != RE::ExtraTextDisplayData::DisplayDataType::kCustomName || text->displayName.empty()) {
				return nullptr;
			}
			return text;
		}
	}

	std::string SavedRefName(RE::TESObjectREFR* a_ref)
	{
		const auto* text = PlayerText(a_ref);
		return text ? std::string(text->displayName.c_str()) : std::string{};
	}

	bool ClearSavedRefName(RE::TESObjectREFR* a_ref)
	{
		if (!PlayerText(a_ref)) {
			return false;
		}
		a_ref->extraList.RemoveByType(RE::ExtraDataType::kTextDisplayData);
		return true;
	}

	std::string BaseName(RE::TESObjectREFR* a_ref)
	{
		const auto* base = a_ref ? a_ref->GetBaseObject() : nullptr;
		if (!base) {
			return {};
		}
		if (const char* name = base->GetName(); name && *name) {
			return name;
		}
		const char* edid = base->GetFormEditorID();
		return edid ? edid : std::string{};
	}

	std::string DisplayName(RE::TESObjectREFR* a_ref, std::optional<core::DisplayKind> a_kind)
	{
		if (a_ref) {
			if (const char* full = a_ref->GetDisplayFullName(); full && *full) {
				return full;
			}
			if (const auto* base = a_ref->GetBaseObject()) {
				if (const char* baseName = base->GetName(); baseName && *baseName) {
					return baseName;
				}
			}
		}
		if (a_kind) {
			switch (*a_kind) {
			case core::DisplayKind::Mannequin:
				return "Mannequin";
			case core::DisplayKind::Rack:
				return "Weapon rack";
			case core::DisplayKind::Bookshelf:
				return "Bookshelf";
			case core::DisplayKind::Case:
				return "Display case";
			default:
				break;
			}
		}
		return "Display";
	}

	std::string CellName(RE::TESObjectCELL* a_cell)
	{
		if (!a_cell) {
			return {};
		}
		if (const char* name = a_cell->GetName(); name && *name) {
			return name;
		}
		if (const char* edid = a_cell->GetFormEditorID(); edid && *edid) {
			return edid;
		}
		return std::format("cell {:08X}", a_cell->GetFormID());
	}

	bool IsDoor(RE::TESObjectREFR* a_ref)
	{
		const auto* base = a_ref ? a_ref->GetBaseObject() : nullptr;
		return base && base->Is(RE::FormType::Door);
	}

	RE::NiPointer<RE::TESObjectREFR> LinkedDoor(RE::TESObjectREFR* a_door)
	{
		const auto* teleport = a_door ? a_door->extraList.GetByType<RE::ExtraTeleport>() : nullptr;
		return teleport && teleport->teleportData ? teleport->teleportData->linkedDoor.get() : RE::NiPointer<RE::TESObjectREFR>{};
	}

	RE::TESObjectREFR* DoorInView(RE::TESObjectCELL* a_cell, float a_reach)
	{
		auto* camera = RE::PlayerCamera::GetSingleton();
		auto* root = camera ? camera->cameraRoot.get() : nullptr;
		if (!a_cell || !root) {
			return nullptr;
		}
		const auto&  m = root->world.rotate;
		RE::NiPoint3 forward{ m.entry[0][1], m.entry[1][1], m.entry[2][1] };
		if (forward.Unitize() <= 0.0f) {
			return nullptr;
		}
		const auto eye = root->world.translate;
		float      reach = a_reach;
		if (auto* player = Player()) {
			reach += eye.GetDistance(player->GetPosition() + RE::NiPoint3{ 0.0f, 0.0f, 100.0f });
		}
		RE::TESObjectREFR* best = nullptr;
		float              bestAlong = reach;
		a_cell->ForEachReference([&](RE::TESObjectREFR* a_ref) {
			if (!a_ref || a_ref->IsDeleted() || a_ref->IsDisabled() || !IsDoor(a_ref) || !LinkedDoor(a_ref)) {
				return RE::BSContainer::ForEachResult::kContinue;
			}
			const auto* doorBase = a_ref->GetBaseObject()->As<RE::TESObjectDOOR>();
			const bool  automatic = doorBase && doorBase->flags.any(RE::TESObjectDOOR::Flag::kAutomatic);
			RE::NiPoint3 center = a_ref->GetPosition();
			float        radius = automatic ? 128.0f : 64.0f;
			if (auto* node = a_ref->Get3D(); node && node->worldBound.radius > 1.0f) {
				center = node->worldBound.center;
				radius = std::max(node->worldBound.radius * 0.85f, radius);
			} else if (doorBase) {
				const auto& b = doorBase->boundData;
				const float scale = a_ref->GetScale();
				const float dx = (b.boundMax.x - b.boundMin.x) * 0.5f * scale;
				const float dy = (b.boundMax.y - b.boundMin.y) * 0.5f * scale;
				const float dz = (b.boundMax.z - b.boundMin.z) * 0.5f * scale;
				const float baseRadius = std::sqrt(dx * dx + dy * dy + dz * dz);
				center.z += (b.boundMin.z + b.boundMax.z) * 0.5f * scale;
				radius = std::max(baseRadius * 0.85f, radius);
			}
			const auto  to = center - eye;
			const float along = to.Dot(forward);
			if (along < -radius * 0.5f || along >= bestAlong || to.Length() > reach) {
				return RE::BSContainer::ForEachResult::kContinue;
			}
			const auto off = to - forward * std::max(0.0f, along);
			if (off.Length() > radius) {
				return RE::BSContainer::ForEachResult::kContinue;
			}
			best = a_ref;
			bestAlong = std::max(0.0f, along);
			return RE::BSContainer::ForEachResult::kContinue;
		});
		return best;
	}

	RE::NiPointer<RE::TESObjectREFR> RefFromHandle(RE::RefHandle a_handle)
	{
		if (a_handle == 0) {
			return {};
		}
		return RE::TESObjectREFR::LookupByHandle(a_handle);
	}
}
