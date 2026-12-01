#pragma once

// --drive <file>: the editor used without a person (design reviews, tests). The window draws off-screen and takes
// its mouse and keyboard from the commands appended to <file>, one per line, as they arrive: the same ImGui input
// events a person's clicks make, so every panel runs its real code. A `shot` saves the frame and appends
// "shot <path>" to <file>.ack, which a script waits for. Commands: docs/EDITOR.md §9 (or --help).

#include <cstdint>
#include <deque>
#include <filesystem>
#include <functional>
#include <string>

namespace dova::editor::ui
{
	class Driver
	{
	public:
		explicit Driver(std::filesystem::path a_script);

		// Before ImGui::NewFrame: reads new lines and feeds this frame's input. `a_idle`: nothing is loading.
		void Frame(bool a_idle);
		// After the frame is rendered: the screenshot a `shot` asked for, if any (saved by `a_save`).
		void AfterRender(const std::function<bool(const std::filesystem::path&)>& a_save);
		[[nodiscard]] bool Quit() const { return _quit; }

	private:
		struct Step
		{
			std::function<void()> run;
			int                   frames{ 1 };      // frames to wait after it
			bool                  untilIdle{ false };
		};
		void Read();
		void Parse(const std::string& a_line);
		void Ack(const std::string& a_text);

		std::filesystem::path _script;
		std::uintmax_t        _offset{ 0 };
		std::string           _partial;
		std::deque<Step>      _steps;
		int                   _wait{ 0 };
		bool                  _waitIdle{ false };
		int                   _poll{ 0 };
		std::filesystem::path _shot;
		bool                  _quit{ false };
	};
}
