#pragma once

// The world UI on Prisma UI (docs/PRISMA-UI.md): each hotkey context opens its card in the one Prisma view. The
// Controller's routing (what the hotkey found) is unchanged; this class only points the models at the target and
// tells the page which card to show. Main thread.

#include "UI/IStashUI.h"

namespace dova::ui
{
	class PrismaStashUI final : public IStashUI
	{
	public:
		// Null when Prisma UI is not installed or the view cannot be made.
		[[nodiscard]] static std::shared_ptr<PrismaStashUI> Create();
		~PrismaStashUI() override;

		void OpenMasterMenu(home::Home& a_home, RE::TESObjectREFR* a_master) override;
		void OpenContainerMenu(home::Home& a_home, RE::TESObjectREFR* a_container) override;
		void OpenSetupPrompt(home::Home& a_home, RE::TESObjectREFR* a_container) override;
		void OpenPartOfPrompt(home::Home& a_home, std::string_view a_template) override;
		bool OpenAreaPrompt(const home::HomeRegistry::AreaOffer& a_offer) override;
		bool OpenSettings() override;
		bool OpenSetupRecovery(home::Home& a_home) override;
		void OpenDisplayMenu(const DisplayMenu& a_menu) override;
		void OpenArmorSetMenu(const ArmorSetMenu& a_menu) override;
		void Notify(std::string_view a_message, bool a_failed = false) override;
		void OnHomeChanged() override;
		void OnTemplatesChanged() override;
		[[nodiscard]] bool IsActive() const override;

	private:
		PrismaStashUI() = default;
	};
}
