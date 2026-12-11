#include "UI/Prisma/PrismaStashUI.h"

#include "Game/FormUtil.h"
#include "Home/Areas.h"
#include "Home/HomeRegistry.h"
#include "Sort/SortEngine.h"
#include "UI/ArmorSetMenu.h"
#include "UI/Labels.h"
#include "UI/MessageBox.h"
#include "UI/Panel/ArmorSetsModel.h"
#include "UI/Panel/DisplaysModel.h"
#include "UI/Panel/PanelModel.h"
#include "UI/Prisma/PrismaHost.h"
#include "UI/Prisma/PrismaJson.h"

namespace dova::ui
{
	namespace
	{
		using prisma::Host;
		using prisma::Json;

		std::string RefText(RE::TESObjectREFR* a_ref)
		{
			const auto ref = a_ref ? game::ToFormRef(a_ref) : std::nullopt;
			return ref ? ref->ToString() : ""s;
		}

		Json Context(std::string_view a_kind, RE::FormID a_cell, RE::TESObjectREFR* a_ref = nullptr)
		{
			Json ctx{ { "kind", a_kind }, { "cell", a_cell } };
			if (a_ref) {
				ctx["ref"] = RefText(a_ref);
				ctx["name"] = game::RefName(a_ref);
			}
			return ctx;
		}

		// The model rebuild the card needs before it opens (synchronous: the page gets the data with `open`).
		void FocusHome(RE::FormID a_cell, RE::TESObjectREFR* a_target, panel::Tab a_tab)
		{
			panel::PanelModel::Get().Focus(a_cell, a_target ? game::ToFormRef(a_target) : std::nullopt, a_tab);
		}
	}

	PrismaStashUI& PrismaStashUI::Get()
	{
		static PrismaStashUI ui;
		return ui;
	}

	bool PrismaStashUI::Init()
	{
		if (!Host::Get().Init()) {
			logger::error("Prisma UI is not installed (or its view could not be made): Dova Stash's menus need it. Sorting, quick keys, "
						  "QuickLoot and the icons still work; the hotkey says \"{}\"", kNeedsPrismaUI);
			SetQuestionHandler({});
			return false;
		}
		// Questions the Controller asks (sell, buy back, suggestions) go to the page too.
		SetQuestionHandler([](std::string_view a_body, const std::vector<std::string>& a_buttons, MessageBoxCallback a_callback) {
			const auto last = a_buttons.size() - 1;
			return Host::Get().Ask(std::string(a_body), a_buttons, [a_callback = std::move(a_callback), last](std::optional<std::size_t> a_button) {
				if (a_callback) {
					a_callback(a_button.value_or(last));  // closed without an answer: the last button, as Esc on a box
				}
			});
		});
		logger::info("UI: in-world menus are Prisma UI");
		return true;
	}

	bool PrismaStashUI::Available() const
	{
		return Host::Get().Ready();
	}

	void PrismaStashUI::OpenMasterMenu(home::Home& a_home, RE::TESObjectREFR* a_master)
	{
		FocusHome(a_home.cellId, a_master, panel::Tab::Actions);
		auto ctx = Context("home", a_home.cellId, a_master);
		ctx["restock"] = sort::Restocks(a_home);  // Restock is offered only when a keep quota restocks here
		Host::Get().Open(std::move(ctx));
	}

	void PrismaStashUI::OpenContainerMenu(home::Home& a_home, RE::TESObjectREFR* a_container)
	{
		FocusHome(a_home.cellId, a_container, panel::Tab::Containers);
		Host::Get().Open(Context("container", a_home.cellId, a_container));
	}

	void PrismaStashUI::OpenSetupPrompt(home::Home& a_home, RE::TESObjectREFR* a_container)
	{
		FocusHome(a_home.cellId, a_container, panel::Tab::None);
		auto ctx = Context("setup", a_home.cellId, a_container);
		// The best template's walls may not match this home (another mod changed the cell): Use asks first, as the
		// old hotkey lists did.
		const auto* fit = home::HomeRegistry::Get().BestTemplateFit(a_home);
		ctx["mayNotFit"] = fit && !fit->fits;
		Host::Get().Open(std::move(ctx));
	}

	void PrismaStashUI::OpenPartOfPrompt(home::Home& a_home, std::string_view a_template)
	{
		auto ctx = Context("partOf", a_home.cellId);
		ctx["template"] = a_template;
		ctx["name"] = a_home.name;
		Host::Get().Open(std::move(ctx));
	}

	void PrismaStashUI::OpenAreaPrompt(const home::HomeRegistry::AreaOffer& a_offer)
	{
		auto ctx = Context("area", a_offer.cellId);
		ctx["home"] = a_offer.homeName;
		ctx["name"] = home::AreaName(RE::TESForm::LookupByID<RE::TESObjectCELL>(a_offer.cellId), a_offer.cell);
		Host::Get().Open(std::move(ctx));
	}

	void PrismaStashUI::OpenSettings()
	{
		panel::PanelModel::Get().BuildGlobal();
		Host::Get().Open(Context("settings", 0));
	}

	void PrismaStashUI::OpenManager(home::Home& a_home, std::string_view a_tab, std::string_view a_part)
	{
		FocusHome(a_home.cellId, nullptr, panel::Tab::Containers);
		if (a_tab == "settings") {
			panel::PanelModel::Get().BuildGlobal();
		}
		auto ctx = Context("manager", a_home.cellId);
		if (!a_tab.empty()) {
			ctx["tab"] = a_tab;  // empty: the tab the player left it on (the page's saved view)
		}
		if (!a_part.empty()) {
			ctx["part"] = a_part;
		}
		Host::Get().Open(std::move(ctx));
	}

	void PrismaStashUI::OpenSearch(home::Home* a_home)
	{
		// The page builds its search index from the snapshots Open pushes (home, displays, global): nothing else to send.
		panel::PanelModel::Get().BuildGlobal();
		if (a_home) {
			FocusHome(a_home->cellId, nullptr, panel::Tab::Containers);
		}
		Host::Get().Open(Context("spotlight", a_home ? a_home->cellId : 0));
	}

	void PrismaStashUI::OpenSetupRecovery(home::Home& a_home)
	{
		// The setup card reads the broken flag and the backups from the home's snapshot.
		FocusHome(a_home.cellId, nullptr, panel::Tab::None);
		Host::Get().Open(Context("setup", a_home.cellId));
	}

	void PrismaStashUI::OpenDisplayMenu(const DisplayMenu& a_menu)
	{
		const bool mannequin = a_menu.kind == core::DisplayKind::Mannequin;
		// The card opens with what the hotkey found; the Displays model fills in the rest (what it holds) a moment later.
		Json ctx{
			{ "kind", mannequin ? "mannequin" : "display" },
			{ "cell", a_menu.cellId },
			{ "ref", a_menu.ref.ToString() },
			{ "name", a_menu.name },
			{ "displayKind", std::string(core::DisplayKindName(a_menu.kind)) },
			{ "used", a_menu.used },
			{ "full", a_menu.full },
			{ "categories", a_menu.categories },
			{ "fit", prisma::FitKey(a_menu.fit) },
		};
		if (a_menu.inCase) {
			ctx["inCase"] = true;
		}
		if (a_menu.unique) {
			ctx["unique"] = true;
		}
		if (a_menu.learned) {
			ctx["learned"] = true;
		}
		if (a_menu.plaque) {
			ctx["plaque"] = true;
		}
		auto& choices = ctx["choices"] = Json::array();
		for (const auto& pattern : a_menu.fits.empty() ? DisplayCategoryChoices(a_menu.fit) : DisplayCategoryChoices(a_menu.fits)) {
			choices.push_back({ { "pattern", pattern }, { "label", PatternLabel(pattern) } });
		}
		if (mannequin) {
			ctx["set"] = ArmorSetSummary(a_menu.cellId, a_menu.ref);
			ctx["hasSet"] = HasChosenArmorSet(a_menu.cellId, a_menu.ref);
			ctx["outfit"] = CustomOutfitCount(a_menu.cellId, a_menu.ref);
			ctx["wearing"] = MannequinHasArmor(a_menu.ref);
			panel::ArmorSetsModel::Get().RequestRefresh(true);
		}
		panel::DisplaysModel::Get().RequestRefresh(true);
		panel::PanelModel::Get().RequestRefresh(panel::Refresh::Light);
		Host::Get().Open(std::move(ctx));
	}

	void PrismaStashUI::OpenDoorMenu(home::Home& a_home, RE::TESObjectREFR* a_door)
	{
		FocusHome(a_home.cellId, nullptr, panel::Tab::None);
		auto       ctx = Context("door", a_home.cellId, a_door);
		const auto ref = game::ToFormRef(a_door);
		ctx["name"] = home::DoorName(a_home, a_door);  // where a load door leads, else the door's name
		ctx["mark"] = core::DoorRestockName(ref && a_home.layout ? a_home.layout->DoorRestockOf(*ref) : core::DoorRestock::Auto);
		ctx["load"] = static_cast<bool>(game::LinkedDoor(a_door));
		ctx["restocks"] = sort::Restocks(a_home);  // no restocking quota: the card says so (nothing would come)
		if (a_home.MultiCell()) {
			if (const auto* area = home::AreaOf(a_home, a_door)) {
				ctx["area"] = area->name;
			}
		}
		Host::Get().Open(std::move(ctx));
	}

	void PrismaStashUI::Notify(std::string_view a_message, Notice a_icon, Outcome a_outcome)
	{
		if (Available()) {
			Host::Get().Toast(a_message, a_icon, a_outcome);
		} else {
			ShowNotification(a_message);  // the HUD shows a failure like any other line
		}
	}

	void PrismaStashUI::OnHomeChanged()
	{
		if (Host::Get().IsOpen()) {
			panel::PanelModel::Get().RequestRefresh(panel::Refresh::Light);
			panel::DisplaysModel::Get().RequestRefresh(true);
		}
	}

	void PrismaStashUI::OnTemplatesChanged()
	{
		panel::PanelModel::Get().BuildGlobal();
		OnHomeChanged();
	}

	bool PrismaStashUI::IsActive() const
	{
		return Host::Get().IsOpen();
	}

	void PrismaStashUI::Close()
	{
		Host::Get().Close();
	}
}
