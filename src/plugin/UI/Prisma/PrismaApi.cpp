#include "UI/Prisma/PrismaApi.h"

// Includes <Windows.h> (WIN32_LEAN_AND_MEAN/NOMINMAX come from CMake): only here.
#include <PrismaUI_API.h>

namespace dova::ui::prisma
{
	namespace
	{
		PRISMA_UI_API::IVPrismaUI1* g_api = nullptr;
		PRISMA_UI_API::IVPrismaUI2* g_apiV2 = nullptr;  // null on Prisma UI older than the console callback
		bool                        g_asked = false;

		PRISMA_UI_API::IVPrismaUI1* Api()
		{
			if (!g_asked) {
				g_asked = true;
				g_apiV2 = PRISMA_UI_API::RequestPluginAPI<PRISMA_UI_API::IVPrismaUI2>();
				g_api = g_apiV2 ? g_apiV2 : PRISMA_UI_API::RequestPluginAPI<PRISMA_UI_API::IVPrismaUI1>();
				if (g_api) {
					logger::info("Prisma UI: API v{} ready", g_apiV2 ? 2 : 1);
				} else if (GetModuleHandleW(L"PrismaUI.dll")) {
					logger::warn("Prisma UI: PrismaUI.dll is loaded but gave no API");
				}
			}
			return g_api;
		}

		void OnConsole(PrismaView, PRISMA_UI_API::ConsoleMessageLevel a_level, const char* a_message)
		{
			using Level = PRISMA_UI_API::ConsoleMessageLevel;
			const std::string_view message = a_message ? a_message : "";
			switch (a_level) {
			case Level::Error:
				logger::error("View: {}", message);
				break;
			case Level::Warning:
				logger::warn("View: {}", message);
				break;
			default:
				logger::debug("View: {}", message);
				break;
			}
		}
	}

	bool Available()
	{
		return Api() != nullptr;
	}

	View CreateView(const char* a_htmlPath, DomReadyFn a_onDomReady)
	{
		auto* api = Api();
		return api ? api->CreateView(a_htmlPath, a_onDomReady) : 0;
	}

	void Call(View a_view, const char* a_function, const std::string& a_argument)
	{
		if (auto* api = Api(); api && a_view) {
			api->InteropCall(a_view, a_function, a_argument.c_str());
		}
	}

	void Listen(View a_view, const char* a_function, ListenerFn a_callback)
	{
		if (auto* api = Api(); api && a_view) {
			api->RegisterJSListener(a_view, a_function, a_callback);
		}
	}

	void ForwardConsole(View a_view)
	{
		if (Api() && g_apiV2 && a_view) {
			g_apiV2->RegisterConsoleCallback(a_view, OnConsole);
		}
	}

	bool Focus(View a_view, bool a_pause)
	{
		auto* api = Api();
		return api && a_view && api->Focus(a_view, a_pause);
	}

	void Unfocus(View a_view)
	{
		if (auto* api = Api(); api && a_view) {
			api->Unfocus(a_view);
		}
	}

	bool HasFocus(View a_view)
	{
		auto* api = Api();
		return api && a_view && api->HasFocus(a_view);
	}

	void Show(View a_view)
	{
		if (auto* api = Api(); api && a_view) {
			api->Show(a_view);
		}
	}

	void Hide(View a_view)
	{
		if (auto* api = Api(); api && a_view) {
			api->Hide(a_view);
		}
	}

	void SetOrder(View a_view, int a_order)
	{
		if (auto* api = Api(); api && a_view) {
			api->SetOrder(a_view, a_order);
		}
	}

	void ShowInspector(View a_view, bool a_visible)
	{
		auto* api = Api();
		if (!api || !a_view) {
			return;
		}
		if (a_visible) {
			api->CreateInspectorView(a_view);
		}
		api->SetInspectorVisibility(a_view, a_visible);
	}
}
