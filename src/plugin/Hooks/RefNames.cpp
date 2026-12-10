#include "Hooks/RefNames.h"

#include <MinHook.h>

#include <atomic>
#include <memory>
#include <mutex>
#include <unordered_map>

namespace dova::hooks::refnames
{
	namespace
	{
		using Table = std::unordered_map<RE::FormID, std::string>;

		// The table the detour reads, without a lock (it is called from many threads, often). Every table ever made is
		// kept (they are small and few: one per change of names), so a name a caller still holds never dangles.
		std::atomic<const Table*>                 g_table{ nullptr };
		std::mutex                                g_tablesLock;
		std::vector<std::unique_ptr<const Table>> g_tables;

		using GetDisplayFullName_t = const char* (*)(RE::TESObjectREFR*);
		GetDisplayFullName_t g_original{ nullptr };
		std::atomic<bool>    g_hooked{ false };
		bool                 g_tried{ false };

		const char* GetDisplayFullName(RE::TESObjectREFR* a_this)
		{
			if (a_this) {
				if (const auto* table = g_table.load(std::memory_order_acquire); table && !table->empty()) {
					if (const auto it = table->find(a_this->GetFormID()); it != table->end()) {
						return it->second.c_str();
					}
				}
			}
			return g_original(a_this);
		}
	}

	void Install()
	{
		if (g_tried) {
			return;
		}
		g_tried = true;
		if (REL::Module::IsVR()) {
			// The SE ID is not checked against the VR Address Library, and a missing ID ends the game: never resolved here.
			logger::info("Names: on VR, the names you give containers are put on them when a home loads (no detour)");
			return;
		}
		try {
			const auto address = REL::Relocation<std::uintptr_t>{ RELOCATION_ID(19354, 19781) }.address();
			if (const auto status = MH_Initialize(); status != MH_OK && status != MH_ERROR_ALREADY_INITIALIZED) {
				logger::warn("Names: MinHook could not start ({}); names are put on the containers when a home loads", MH_StatusToString(status));
				return;
			}
			const auto target = reinterpret_cast<void*>(address);
			if (MH_CreateHook(target, reinterpret_cast<void*>(&GetDisplayFullName), reinterpret_cast<void**>(&g_original)) != MH_OK ||
				MH_EnableHook(target) != MH_OK) {
				MH_RemoveHook(target);
				g_original = nullptr;
				logger::warn("Names: GetDisplayFullName at {:X} could not be hooked; names are put on the containers when a home loads", address);
				return;
			}
			g_hooked = true;
			logger::info("Names: GetDisplayFullName hooked at {:X}; the names you give containers stay out of the save", address);
		} catch (const std::exception& e) {
			logger::warn("Names: not hooked ({}); names are put on the containers when a home loads", e.what());
		}
	}

	bool Hooked() noexcept
	{
		return g_hooked.load(std::memory_order_relaxed);
	}

	void Set(std::vector<std::pair<RE::FormID, std::string>> a_names)
	{
		auto table = std::make_unique<Table>();
		for (auto& [id, name] : a_names) {
			if (id != 0 && !name.empty()) {
				table->try_emplace(id, std::move(name));
			}
		}
		std::scoped_lock lock(g_tablesLock);
		if (const auto* current = g_table.load(std::memory_order_acquire); current ? *current == *table : table->empty()) {
			return;
		}
		logger::debug("Names: {} reference name{} in force", table->size(), table->size() == 1 ? "" : "s");
		g_tables.push_back(std::move(table));
		g_table.store(g_tables.back().get(), std::memory_order_release);
	}

	const char* Find(RE::FormID a_ref) noexcept
	{
		const auto* table = g_table.load(std::memory_order_acquire);
		if (!table) {
			return nullptr;
		}
		const auto it = table->find(a_ref);
		return it != table->end() ? it->second.c_str() : nullptr;
	}

	const char* GameName(RE::TESObjectREFR* a_ref)
	{
		if (!a_ref) {
			return nullptr;
		}
		return Hooked() && g_original ? g_original(a_ref) : a_ref->GetDisplayFullName();
	}
}
