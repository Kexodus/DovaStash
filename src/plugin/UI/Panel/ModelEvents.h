#pragma once

// "A model published a new snapshot" (main thread). The Prisma UI host listens, so the page mirrors the models
// without polling (docs/PRISMA-UI.md §3). One listener; null clears it.

namespace dova::ui::panel
{
	enum class Model : std::uint8_t
	{
		Home,      // PanelModel::Home()
		Global,    // PanelModel::Global()
		Displays,  // DisplaysModel
		Sets       // ArmorSetsModel
	};

	using RebuiltFn = void (*)(Model);

	inline std::atomic<RebuiltFn> g_rebuiltHook{ nullptr };

	inline void SetRebuiltHook(RebuiltFn a_fn) { g_rebuiltHook = a_fn; }

	inline void NotifyRebuilt(Model a_model)
	{
		if (const auto fn = g_rebuiltHook.load()) {
			fn(a_model);
		}
	}
}
