// DovaStash.dll entry point.
//
// The SKSE plugin declaration (SKSEPlugin_Version for AE, SKSEPlugin_Query for SE/VR) is generated
// by add_commonlibsse_plugin() in src/plugin/CMakeLists.txt from the root project() version; only
// SKSEPlugin_Load lives here.

#include "AutoTest/AutoTest.h"
#include "Controller.h"
#include "Diagnostics/Environment.h"
#include "Events/EventSinks.h"
#include "Game/FormUtil.h"
#include "Game/ItemMover.h"
#include "Hooks/ActivatePrompt.h"
#include "Hooks/QuietHooks.h"
#include "Hooks/RefNames.h"
#include "Icons/IconService.h"
#include "Input/InputHandler.h"
#include "Integrations/QuickLoot.h"
#include "Integrations/TypingMode.h"
#include "Log.h"
#include "Settings.h"
#include "Sort/CraftingStorage.h"
#include "Sort/CraftingSupply.h"
#include "Sort/DisplayFiller.h"
#include "Sort/DisplayWatch.h"
#include "Sort/SellChest.h"
#include "UI/Labels.h"
#include "UI/MessageBox.h"
#include "UI/Overlay.h"
#include "UI/Prisma/PrismaHost.h"
#include "UI/Prisma/PrismaStashUI.h"

#include <DovaStash/Version.h>

namespace
{
	std::string_view RuntimeName()
	{
		switch (REL::Module::GetRuntime()) {
		case REL::Module::Runtime::AE:
			return "AE"sv;
		case REL::Module::Runtime::SE:
			return "SE"sv;
		case REL::Module::Runtime::VR:
			return "VR"sv;
		default:
			return "Unknown"sv;
		}
	}

	void OnSKSEMessage(SKSE::MessagingInterface::Message* a_msg)
	{
		if (!a_msg) {
			return;
		}

		switch (a_msg->type) {
		case SKSE::MessagingInterface::kPostLoad:
			dova::integrations::quickloot::Init();  // all SKSE plugins are loaded now: QuickLoot IE's API is resolvable
			break;
		case SKSE::MessagingInterface::kDataLoaded:
			logger::info("kDataLoaded: forms are available");
			// Order matters: form tables first (formList resolution needs them), then data + UI, then
			// the sinks that may start enqueueing work.
			dova::game::InitFormUtil();
			dova::icons::Load();
			dova::Controller::Get().Init();
			dova::events::RegisterSinks();
			dova::sort::crafting::RegisterSinks();
			dova::sort::selling::RegisterSinks();
			dova::sort::crafting::ResolveMode("game data loaded");  // after InitFormUtil: reads the loaded plugins
			dova::input::RegisterInputSink();
			dova::integrations::typingmode::Init();  // between Typing Mode's two hooks (its first at its load, its last at a game load)
			dova::hooks::InstallActivatePrompt();
			dova::hooks::quiet::Install();  // Dova Stash's moves make no sound (DESIGN §8.2)
			dova::hooks::refnames::Install();  // the names you give containers, from the layouts, not the save (DESIGN §6.4)
			dova::ui::overlay::Install();
			dova::diagnostics::LogEnvironment();
			dova::autotest::OnDataLoaded();  // a test run only (AutoTest/AutoTest.h); else nothing
			break;
		case SKSE::MessagingInterface::kPreLoadGame:
			logger::info("kPreLoadGame");
			dova::ui::prisma::Host::Get().Reset();
			dova::game::ItemMover::Reset();
			dova::sort::crafting::Reset("loading a game");
			dova::sort::selling::Reset("loading a game");
			dova::display::Reset("loading a game");
			dova::display::watch::Reset();
			dova::ui::overlay::Reset();
			dova::input::Reset();
			dova::home::HomeRegistry::Get().ForgetVisits();
			dova::Controller::Get().OnPreLoadGame();
			break;
		case SKSE::MessagingInterface::kNewGame:
			logger::info("kNewGame");
			dova::ui::prisma::Host::Get().Reset();
			dova::game::ItemMover::Reset();
			dova::sort::crafting::Reset("new game");
			dova::sort::selling::Reset("new game");
			dova::display::Reset("new game");
			dova::display::watch::Reset();
			dova::ui::overlay::Reset();
			dova::input::Reset();
			dova::home::HomeRegistry::Get().ForgetVisits();
			dova::Controller::Get().OnPreLoadGame();
			dova::events::RegisterPlayerSinks();
			dova::events::RefreshIcons("new game");  // a fresh game has no MCM overrides: back to config.txt
			break;
		case SKSE::MessagingInterface::kPostLoadGame:
			logger::info("kPostLoadGame (success: {})", a_msg->data != nullptr);
			if (!a_msg->data) {
				break;
			}
			dova::events::RegisterPlayerSinks();
			// The player may load straight into a home: refresh now (messaging runs on the main thread,
			// but go through the task queue like every other trigger).
			SKSE::GetTaskInterface()->AddTask([]() {
				dova::events::RefreshIcons("game loaded");  // SkyUI's MCM icon choices live in the save
				dova::Controller::Get().OnCellMaybeChanged("load game");
				if (!dova::ui::PrismaStashUI::Get().Available()) {
					dova::ui::ShowNotification(dova::ui::kNeedsPrismaUI);  // the menus are on Prisma UI's page
				}
			});
			break;
		case SKSE::MessagingInterface::kSaveGame:
			dova::Controller::Get().OnSaveGame();
			break;
		default:
			break;
		}
	}
}

SKSEPluginLoad(const SKSE::LoadInterface* a_skse)
{
	// We set up our own logger (pattern, level from INI) instead of CommonLib's default one.
	SKSE::Init(a_skse, { .log = false });

	const bool logOk = dova::log::Init();

	auto& settings = dova::Settings::GetSingleton();
	settings.Load();
	dova::log::SetLevel(settings.GetGeneral().logLevel);

	logger::info("{} v{} loaded", dova::version::kName, dova::version::kString);
	// The in-game test harness: inert unless the MO2 test profile's AutoTest mod provides a plan.
	dova::autotest::Init();
	logger::info("Runtime: Skyrim {} {} (SKSE {:#x}, plugin built against CommonLibSSE-NG SE+AE+VR)",
		RuntimeName(), REL::Module::get().version().string(), SKSE::GetSKSEVersion());
	if (!logOk) {
		// Nothing will reach a file in this case, but keep the call for debugger output.
		logger::warn("Could not open DovaStash.log in the SKSE log directory");
	}

	const auto messaging = SKSE::GetMessagingInterface();
	if (!messaging || !messaging->RegisterListener(OnSKSEMessage)) {
		logger::critical("Failed to register SKSE messaging listener");
		return false;
	}

	// Everything else (data, sinks, input) is set up at kDataLoaded, see OnSKSEMessage.

	logger::info("Dova Stash loaded");
	return true;
}
