#include "UI/Panel/PanelRender.h"

#include "UI/Panel/DisplaysPage.h"
#include "UI/Panel/KeyCapture.h"
#include "UI/Panel/MannequinsPage.h"
#include "UI/Panel/PanelInternal.h"
#include "UI/Panel/PanelModel.h"
#include "UI/Panel/Strings.h"

#include <algorithm>
#include <atomic>

// The vendored header uses std::filesystem without including it and includes <windows.h>
// (WIN32_LEAN_AND_MEAN / NOMINMAX come from CMake). Keep it the last include of this file.
#include <filesystem>

#include <SKSEMenuFramework.h>

#include "UI/Panel/Widgets.h"  // needs ImGuiMCP from the header above

// Panel shell: standalone stash window, floating mannequin window, and SKSE Menu Framework section registration.
// Pages live in PanelHome.cpp, DisplaysPage.cpp, MannequinsPage.cpp, PanelSettings.cpp, and PanelAbout.cpp.

namespace dova::ui::panel
{
	namespace
	{
		namespace ImGui = ImGuiMCP;
		using namespace widgets;

		std::atomic<SKSEMenuFramework::Model::WindowInterface*> g_window{ nullptr };
		std::atomic<SKSEMenuFramework::Model::WindowInterface*> g_mannequinWindow{ nullptr };

		void __stdcall RenderWindow()
		{
			PanelModel::Get().MarkRendered();
			if (auto* viewport = ImGui::GetMainViewport()) {
				const ImGui::ImVec2 center{ viewport->Pos.x + viewport->Size.x * 0.5f, viewport->Pos.y + viewport->Size.y * 0.5f };
				ImGui::SetNextWindowPos(center, ImGui::ImGuiCond_Appearing, ImGui::ImVec2{ 0.5f, 0.5f });
				const ImGui::ImVec2 maxSize{ viewport->Size.x * 0.9f, viewport->Size.y * 0.85f };
				ImGui::SetNextWindowSize(ImGui::ImVec2{ std::min(780.0f, maxSize.x), std::min(640.0f, maxSize.y) }, ImGui::ImGuiCond_Appearing);
				ImGui::SetNextWindowSizeConstraints(ImGui::ImVec2{ 360.0f, 240.0f }, maxSize);
			}
			bool open = true;
			if (ImGui::Begin(text::kWindowTitle, &open, ImGui::ImGuiWindowFlags_NoCollapse)) {
				if (ImGui::Button(text::kClose)) {
					open = false;
				}
				ImGui::SameLine();
				Disabled(text::kCloseKey);
				if (ImGui::IsKeyPressed(ImGui::ImGuiKey_Escape, false)) {
					open = false;
				}
				RenderHome();
			}
			ImGui::End();
			if (!open) {
				CloseWindow();
			}
		}

		void __stdcall OnFrameworkEvent(SKSEMenuFramework::Model::EventType a_type)
		{
			if (a_type == SKSEMenuFramework::Model::kOpenMenu) {
				PanelModel::Get().ClearStatus();
				PanelModel::Get().RequestRefresh(Refresh::Full);
			}
		}
	}

	void CloseWindow()
	{
		if (auto* window = g_window.load()) {
			window->IsOpen = false;
		}
		CloseMannequinWindow();
	}

	void CloseMannequinWindow()
	{
		if (auto* window = g_mannequinWindow.load()) {
			window->IsOpen = false;
		}
	}

	bool Register()
	{
		static bool attempted = false;  // main thread only
		if (attempted) {
			return g_window.load() != nullptr;
		}
		attempted = true;

		if (!GetMenuFrameworkModule()) {
			logger::warn("SKSE Menu Framework: SKSEMenuFramework.dll is not loaded");
			return false;
		}
		auto* window = SKSEMenuFramework::AddWindow(RenderWindow, true);
		if (!window) {
			logger::warn("SKSE Menu Framework: AddWindow is unavailable (framework too old?)");
			return false;
		}
		g_window = window;
		g_mannequinWindow = SKSEMenuFramework::AddWindow(RenderMannequinWindow, true);

		// Four pages: This home (Actions, Containers, Learned, Keep rules, Setup), Displays, Settings, About.
		SKSEMenuFramework::SetSection(text::kSection);
		SKSEMenuFramework::AddSectionItem(text::kItemHome, RenderHomePage);
		SKSEMenuFramework::AddSectionItem(text::kItemDisplays, RenderDisplaysPage);
		SKSEMenuFramework::AddSectionItem(text::kItemSettings, RenderSettingsPage);
		SKSEMenuFramework::AddSectionItem(text::kItemAbout, RenderAboutPage);
		static auto* event = SKSEMenuFramework::AddEvent(OnFrameworkEvent, 0.0f);
		(void)event;
		key_capture::Register();
		logger::info("SKSE Menu Framework: stash window, mannequin window, and \"{}\" section registered", text::kSection);
		return true;
	}

	void OpenWindow()
	{
		if (auto* window = g_window.load()) {
			window->IsOpen = true;
		}
	}

	void OpenMannequinWindow(std::uint32_t a_cellId, const core::FormRef& a_mannequin)
	{
		if (auto* window = g_mannequinWindow.load()) {
			FocusMannequinWindow(a_cellId, a_mannequin);
			window->IsOpen = true;
		}
	}
}
