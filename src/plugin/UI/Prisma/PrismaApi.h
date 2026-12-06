#pragma once

// Thin wrapper around the vendored Prisma UI API (extern/PrismaUI/PrismaUI_API.h, docs/PRISMA-UI.md).
// That header pulls in <Windows.h>, so it is only ever included from PrismaApi.cpp, keeping Win32 macros away
// from CommonLib headers everywhere else (the same rule as UI/MenuFramework.h).
//
// Prisma UI runs every API callback (DOM ready, JS listeners, console) on the game's main thread (Prisma UI
// 1.1.0 and later).

namespace dova::ui::prisma
{
	using View = std::uint64_t;
	using DomReadyFn = void (*)(View);
	using ListenerFn = void (*)(const char*);

	// True when PrismaUI.dll is loaded and gave us its API (call at kPostLoad or later; the first call asks).
	[[nodiscard]] bool Available();

	// `a_htmlPath` is relative to Data/PrismaUI/views/. Returns 0 when Prisma UI is not available.
	[[nodiscard]] View CreateView(const char* a_htmlPath, DomReadyFn a_onDomReady);
	// Calls the global JS function `a_function` with one string argument (Prisma's fast interop path).
	void Call(View a_view, const char* a_function, const std::string& a_argument);
	// Makes `window.<a_function>(string)` call `a_callback` on the main thread.
	void Listen(View a_view, const char* a_function, ListenerFn a_callback);
	// Sends the view's console (errors, warnings, console.log) to DovaStash.log. Needs Prisma UI's v2 API.
	void ForwardConsole(View a_view);

	// Gives the view the input and the cursor. `a_pause`: pause the game while it has it.
	bool Focus(View a_view, bool a_pause);
	void Unfocus(View a_view);
	[[nodiscard]] bool HasFocus(View a_view);
	void Show(View a_view);
	void Hide(View a_view);
	void SetOrder(View a_view, int a_order);
	// The web inspector over the game (debugging: [UI] bPrismaInspector).
	void ShowInspector(View a_view, bool a_visible);
}
