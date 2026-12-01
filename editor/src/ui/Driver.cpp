// --drive <file> (Driver.h): commands in, ImGui input events out, one step per frame.

#include "ui/Driver.h"

#include <algorithm>
#include <fstream>
#include <sstream>
#include <vector>

#include <imgui.h>

#include "Log.h"
#include "Util.h"
#include "dova/core/FormRef.h"

namespace dova::editor::ui
{
	namespace
	{
		ImGuiKey KeyNamed(std::string a_name)
		{
			static const std::pair<const char*, const char*> aliases[] = { { "esc", "Escape" }, { "return", "Enter" }, { "del", "Delete" },
				{ "up", "UpArrow" }, { "down", "DownArrow" }, { "left", "LeftArrow" }, { "right", "RightArrow" }, { "pgup", "PageUp" },
				{ "pgdn", "PageDown" }, { "plus", "Equal" }, { "minus", "Minus" } };
			for (const auto& [from, to] : aliases) {
				if (core::IEquals(a_name, from)) {
					a_name = to;
				}
			}
			for (int k = ImGuiKey_NamedKey_BEGIN; k < ImGuiKey_NamedKey_END; ++k) {
				if (core::IEquals(a_name, ImGui::GetKeyName(static_cast<ImGuiKey>(k)))) {
					return static_cast<ImGuiKey>(k);
				}
			}
			return ImGuiKey_None;
		}

		int ButtonNamed(const std::string& a_name)
		{
			return a_name == "right" ? ImGuiMouseButton_Right : a_name == "middle" ? ImGuiMouseButton_Middle : ImGuiMouseButton_Left;
		}
	}

	Driver::Driver(std::filesystem::path a_script) :
		_script(std::move(a_script))
	{
		Log("drive: commands from {}", Narrow(_script.wstring()));
		Ack("ready");
	}

	void Driver::Ack(const std::string& a_text)
	{
		std::ofstream out(_script.wstring() + L".ack", std::ios::app | std::ios::binary);
		out << a_text << '\n';
	}

	void Driver::Read()
	{
		std::ifstream in(_script, std::ios::binary);
		if (!in) {
			return;
		}
		in.seekg(0, std::ios::end);
		const auto size = static_cast<std::uintmax_t>(in.tellg());
		if (size <= _offset) {
			return;
		}
		in.seekg(static_cast<std::streamoff>(_offset));
		std::string chunk(static_cast<std::size_t>(size - _offset), '\0');
		in.read(chunk.data(), static_cast<std::streamsize>(chunk.size()));
		_offset = size;
		_partial += chunk;
		std::size_t eol;
		while ((eol = _partial.find('\n')) != std::string::npos) {
			auto line = _partial.substr(0, eol);
			_partial.erase(0, eol + 1);
			if (!line.empty() && line.back() == '\r') {
				line.pop_back();
			}
			if (!line.empty() && line[0] != '#') {
				Parse(line);
			}
		}
	}

	void Driver::Parse(const std::string& a_line)
	{
		std::istringstream       in(a_line);
		std::string              cmd;
		std::vector<std::string> a;
		in >> cmd;
		for (std::string s; in >> s;) {
			a.push_back(s);
		}
		auto num = [&](std::size_t i, float d = 0.0f) { return i < a.size() ? std::strtof(a[i].c_str(), nullptr) : d; };
		auto has = [&](const char* w) { return std::ranges::any_of(a, [&](const std::string& s) { return core::IEquals(s, w); }); };
		auto& io = ImGui::GetIO();
		auto  push = [&](std::function<void()> f, int frames = 1) { _steps.push_back({ std::move(f), frames }); };
		// "click x y ctrl", "drag ... shift": the modifiers named on the line are held around the mouse work (Ctrl+click
		// adds to the selection, Alt+drag orbits), then released.
		auto mods = [&](bool a_down) {
			return [&io, ctrl = has("ctrl"), shift = has("shift"), alt = has("alt"), a_down] {
				if (ctrl) {
					io.AddKeyEvent(ImGuiMod_Ctrl, a_down);
				}
				if (shift) {
					io.AddKeyEvent(ImGuiMod_Shift, a_down);
				}
				if (alt) {
					io.AddKeyEvent(ImGuiMod_Alt, a_down);
				}
			};
		};
		if (cmd == "move") {
			push([&io, x = num(0), y = num(1)] { io.AddMousePosEvent(x, y); }, 2);
		} else if (cmd == "click" || cmd == "rclick" || cmd == "mclick" || cmd == "dclick") {
			const int  b = cmd == "rclick" ? ImGuiMouseButton_Right : cmd == "mclick" ? ImGuiMouseButton_Middle : ImGuiMouseButton_Left;
			const int  times = cmd == "dclick" ? 2 : 1;
			const auto x = num(0), y = num(1);
			push([&io, x, y] { io.AddMousePosEvent(x, y); }, 2);
			push(mods(true), 2);
			for (int i = 0; i < times; ++i) {
				push([&io, b] { io.AddMouseButtonEvent(b, true); });
				push([&io, b] { io.AddMouseButtonEvent(b, false); }, 2);
			}
			push(mods(false), 2);
		} else if (cmd == "down" || cmd == "up") {
			const bool down = cmd == "down";
			const int  b = ButtonNamed(a.size() > 2 ? a[2] : "");
			push([&io, x = num(0), y = num(1)] { io.AddMousePosEvent(x, y); });
			push([&io, b, down] { io.AddMouseButtonEvent(b, down); }, 2);
		} else if (cmd == "drag") {
			const int   b = ButtonNamed(a.size() > 4 ? a[4] : "");
			const float x1 = num(0), y1 = num(1), x2 = num(2), y2 = num(3);
			push([&io, x1, y1] { io.AddMousePosEvent(x1, y1); }, 2);
			push(mods(true), 2);
			push([&io, b] { io.AddMouseButtonEvent(b, true); }, 2);
			for (int i = 1; i <= 20; ++i) {
				const float f = static_cast<float>(i) / 20.0f;
				push([&io, x = x1 + (x2 - x1) * f, y = y1 + (y2 - y1) * f] { io.AddMousePosEvent(x, y); });
			}
			push([&io, b] { io.AddMouseButtonEvent(b, false); }, 2);
			push(mods(false), 2);
		} else if (cmd == "wheel") {
			if (a.size() >= 3) {
				push([&io, x = num(1), y = num(2)] { io.AddMousePosEvent(x, y); });
			}
			push([&io, n = num(0, 1.0f)] { io.AddMouseWheelEvent(0.0f, n); }, 2);
		} else if (cmd == "key" || cmd == "hold") {
			const ImGuiKey key = a.empty() ? ImGuiKey_None : KeyNamed(a[0]);
			if (key == ImGuiKey_None) {
				Log("drive: no key named \"{}\"", a.empty() ? std::string{} : a[0]);
				Ack("error no key " + (a.empty() ? std::string{} : a[0]));
				return;
			}
			const bool ctrl = has("ctrl"), shift = has("shift"), alt = has("alt");
			const int  holdFor = cmd == "hold" ? std::max(1, static_cast<int>(num(1, 30.0f))) : 1;
			push([&io, key, ctrl, shift, alt] {
				io.AddKeyEvent(ImGuiMod_Ctrl, ctrl);
				io.AddKeyEvent(ImGuiMod_Shift, shift);
				io.AddKeyEvent(ImGuiMod_Alt, alt);
				io.AddKeyEvent(key, true);
			}, holdFor);
			push([&io, key] {
				io.AddKeyEvent(key, false);
				io.AddKeyEvent(ImGuiMod_Ctrl, false);
				io.AddKeyEvent(ImGuiMod_Shift, false);
				io.AddKeyEvent(ImGuiMod_Alt, false);
			}, 2);
		} else if (cmd == "type") {
			const auto at = a_line.find(' ');
			push([&io, text = at == std::string::npos ? std::string{} : a_line.substr(at + 1)] { io.AddInputCharactersUTF8(text.c_str()); }, 2);
		} else if (cmd == "wait") {
			push([] {}, std::max(1, static_cast<int>(num(0, 30.0f))));
		} else if (cmd == "idle") {
			_steps.push_back({ [] {}, 30, true });
		} else if (cmd == "shot") {
			const auto at = a_line.find(' ');
			push([this, path = at == std::string::npos ? std::string("drive.png") : a_line.substr(at + 1)] { _shot = PathFromUtf8(path); }, 1);
		} else if (cmd == "quit") {
			push([this] { _quit = true; });
		} else {
			Log("drive: unknown command \"{}\"", a_line);
			Ack("error unknown " + a_line);
		}
	}

	void Driver::Frame(bool a_idle)
	{
		if (++_poll >= 6) {
			_poll = 0;
			Read();
		}
		if (_waitIdle) {
			if (!a_idle) {
				return;
			}
			_waitIdle = false;
		}
		if (_wait > 0) {
			--_wait;
			return;
		}
		if (_steps.empty()) {
			return;
		}
		auto step = std::move(_steps.front());
		_steps.pop_front();
		step.run();
		_wait = step.frames - 1;
		_waitIdle = step.untilIdle;
	}

	void Driver::AfterRender(const std::function<bool(const std::filesystem::path&)>& a_save)
	{
		if (_shot.empty()) {
			return;
		}
		const auto path = std::exchange(_shot, {});
		Ack((a_save(path) ? "shot " : "error shot ") + Narrow(path.wstring()));
	}
}
