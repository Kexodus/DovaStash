#include "UI/Panel/PanelInternal.h"

#include "Input/InputHandler.h"
#include "UI/Panel/EditorInfo.h"
#include "UI/Panel/PanelModel.h"
#include "UI/Panel/Strings.h"

// The vendored header uses std::filesystem without including it and includes <windows.h>
// (WIN32_LEAN_AND_MEAN / NOMINMAX come from CMake). Keep it the last include of this file.
#include <filesystem>

#include <SKSEMenuFramework.h>

#include "UI/Panel/Widgets.h"  // needs ImGuiMCP from the header above

// RENDER THREAD ONLY: About page (version, hotkey, Diagnostics, For bug reports).

namespace dova::ui::panel
{
	namespace
	{
		namespace ImGui = ImGuiMCP;
		using namespace widgets;

		std::string Count(std::int64_t a_n, std::string_view a_one, std::string_view a_many)
		{
			return std::format("{} {}", a_n, a_n == 1 ? a_one : a_many);
		}

		void DiagnosticsLines(std::string_view a_title, std::size_t a_errors, const std::vector<std::string>& a_lines, const std::vector<bool>& a_isError)
		{
			if (a_lines.empty()) {
				Text(std::format(text::kDiagLine, a_title, ""));
				ImGui::SameLine();
				Colored(kGreen, text::kDiagNone);
				return;
			}
			Text(std::format(text::kDiagLine, a_title,
				std::format(text::kDiagCounts, Count(static_cast<std::int64_t>(a_errors), text::kDiagError, text::kDiagErrors),
					Count(static_cast<std::int64_t>(a_lines.size() - a_errors), text::kIssue, text::kIssues))));
			ImGui::Indent();
			for (std::size_t i = 0; i < a_lines.size(); ++i) {
				ColoredWrapped(a_isError[i] ? kRed : kYellow, a_lines[i]);
			}
			ImGui::Unindent();
		}

		void DiagnosticsSection(std::string_view a_title, const std::vector<core::Diagnostic>& a_items)
		{
			std::vector<std::string> lines;
			std::vector<bool>        isError;
			std::size_t              errors = 0;
			for (const auto& d : a_items) {
				const bool error = d.severity == core::Diagnostic::Severity::Error;
				errors += error ? 1 : 0;
				lines.push_back(d.ToString());
				isError.push_back(error);
			}
			DiagnosticsLines(a_title, errors, lines, isError);
		}
	}

	void __stdcall RenderAboutPage()
	{
		PanelModel::Get().MarkRendered(Page::About);
		const auto global = PanelModel::Get().Global();
		if (!global) {
			Disabled(text::kLoading);
			return;
		}
		Colored(kAccent, std::format(text::kAboutTitle, global->version));
		Hint(text::kAboutText);
		ImGui::Spacing();
		if (const auto pad = global->settings.input.gamepadHotkey; pad != Settings::kNoKey) {
			Text(std::format(text::kAboutHotkeyPad, global->hotkeyName, input::KeyName(pad)));
		} else {
			Text(std::format(text::kAboutHotkey, global->hotkeyName));
		}
		if (const auto& editor = EditorInstallPath(); !editor.empty()) {
			Wrapped(std::format(text::kAboutEditor, editor));
		}
		Disabled(text::kAboutLicense);

		ImGui::SeparatorText(text::kDiagHeader);
		Tooltip(text::kDiagIntro);
		DiagnosticsSection(text::kDiagCategories, global->categoryDiagnostics);
		DiagnosticsSection(text::kDiagTemplates, global->templateDiagnostics);
		DiagnosticsSection(text::kDiagSettings, global->settingsDiagnostics);
		DiagnosticsSection(text::kDiagSelfSorting, global->selfSortingDiagnostics);
		if (const auto snap = PanelModel::Get().Home(); snap && snap->inHome && snap->enabled) {
			DiagnosticsLines(std::format(text::kDiagHome, snap->homeName), 0, snap->layoutWarnings, std::vector<bool>(snap->layoutWarnings.size(), false));
		}

		ImGui::Spacing();
		const bool open = ImGui::CollapsingHeader(text::kAboutBugsHeader);
		Tooltip(text::kAboutBugsTip);
		if (open) {
			const auto available = [](bool a_yes) { return std::string(a_yes ? text::kAboutAvailable : text::kAboutNotAvailable); };
			Text(std::format(text::kAboutRuntime, global->runtime));
			Text(std::format(text::kAboutFramework, global->frameworkVersion));
			Text(std::format(text::kAboutQuickLoot, available(global->quickLootReady)));
			Text(std::format(text::kAboutUIExtensions, available(global->uiExtensions)));
			Text(std::format(text::kAboutCategories, global->categoryCount));
			Text(std::format(text::kAboutTemplates, global->templates.size()));
			Wrapped(text::kAboutData);
			Wrapped(text::kAboutLog);
			Wrapped(text::kAboutBackups);
		}
	}
}
