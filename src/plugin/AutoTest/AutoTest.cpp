#include "AutoTest/AutoTest.h"

#include "AutoTest/LogCapture.h"
#include "AutoTest/Steps.h"
#include "Controller.h"
#include "Events/EventSinks.h"
#include "Game/FormUtil.h"
#include "Home/HomeRegistry.h"
#include "Home/Store.h"
#include "Settings.h"
#include "UI/MessageBox.h"

#include <DovaStash/Version.h>
#include <dova/core/TextFile.h>

#include <Windows.h>

#include <ctime>
#include <stdexcept>
#include <sstream>
#include <thread>

namespace dova::autotest
{
	namespace
	{
		constexpr auto kPlanDir = "Data/SKSE/Plugins/DovaStash/AutoTest"sv;

		// Removes the "AutoTest *.json" templates an earlier plan saved (Save as template): a saved copy of a home
		// outranks its shipped template, so it would decide what a later plan of the same home is offered. Only names
		// that start with "AutoTest " (every plan's export does): never a player's own template.
		void RemoveTestExports()
		{
			std::error_code ec;
			std::vector<std::filesystem::path> found;
			for (auto it = std::filesystem::directory_iterator(home::Store::PlayerFile("Templates/User"), ec); !ec && it != std::filesystem::directory_iterator(); it.increment(ec)) {
				const auto name = it->path().filename().string();
				if (it->is_regular_file() && name.starts_with("AutoTest ") && core::IEquals(it->path().extension().string(), ".json")) {
					found.push_back(it->path());
				}
			}
			for (const auto& path : found) {
				std::error_code rm;
				if (std::filesystem::remove(path, rm)) {
					logger::info("AutoTest: removed an earlier plan's export {}", home::Store::PathText(path));
				} else {
					logger::warn("AutoTest: could not remove {}: {}", home::Store::PathText(path), rm.message());
				}
			}
		}

		struct Test
		{
			std::string       id;
			std::string       title;
			std::vector<Json> steps;
			std::string       manual;      // not automated: why (listed in the results as "manual")
			std::string       expectFail;  // a known gap: why ("xfail" when it fails, "xpass" when it passes)
		};

		struct Plan
		{
			std::string                  file;
			std::string                  name;
			std::optional<core::FormRef> home;
			std::string                  coc;
			bool                         suppressDetection{ false };
			std::vector<Test>            tests;
			std::vector<std::string>     required;   // plugins the plan needs ("requires": ["WynterBreezehomeRedux.esp"], or an SKSE DLL: "PrismaUI.dll")
			std::vector<std::string>     templates;  // the Templates/AutoTest files it uses ("templates": ["LakeviewManor.json"])
			std::string                  refused;   // why the plan does not run although it should (status "blocked")
			std::string                  skipped;   // why it does not run in this load order (a required plugin is missing)
		};

		struct Options
		{
			double startDelay{ 5.0 };       // seconds at the main menu before the first coc
			double timeoutMinutes{ 20.0 };  // the whole run
			bool   quit{ true };            // qqq when done
			// Message boxes the game or another mod shows by itself (not Dova Stash's): answered when their text
			// contains `first`, with button `second`.
			std::vector<std::pair<std::string, std::int32_t>> answers;
		};

		enum class Phase : std::uint8_t
		{
			Off,
			Boot,
			Running,
			Done
		};

		struct Run
		{
			Phase                              phase{ Phase::Off };
			Options                            options;
			std::vector<std::filesystem::path> files;
			std::vector<Plan>                  plans;
			std::filesystem::path              outDir;
			std::string                        startedAt;

			std::size_t plan{ 0 };
			std::size_t test{ 0 };
			std::size_t step{ 0 };
			bool        inTest{ false };
			bool        planStarted{ false };
			std::optional<bool> previousDetection;
			std::optional<Settings::Values> settings;  // as the run started: every plan starts from them
			Clock::time_point   nextCombatCheck{};

			std::optional<Clock::time_point> mainMenuSince;
			Clock::time_point                started;
			Clock::time_point                deadline;
			Clock::time_point                testStarted;
			std::optional<Wait>              wait;
			Context                          ctx;
			std::vector<TestResult>          results;
			std::string                      pendingResults;
			Clock::time_point                nextResultsWrite{};
			Clock::time_point                resultsDeadline{};
			std::atomic<bool>                tickQueued{ false };
			std::atomic<bool>                stop{ false };
			std::string                      lastBox;
			std::optional<Clock::time_point>  boxCloseDeadline;
		};

		Run& R()
		{
			static Run run;
			return run;
		}

		std::string Now()
		{
			const auto  t = std::time(nullptr);
			std::tm     local{};
			char        buffer[32]{};
			if (localtime_s(&local, &t) == 0) {
				std::strftime(buffer, sizeof(buffer), "%Y-%m-%d %H:%M:%S", &local);
			}
			return buffer;
		}

		std::string FileName(const std::filesystem::path& a_path)
		{
			const auto text = a_path.filename().u8string();
			return std::string(text.begin(), text.end());
		}

		// --- plans -----------------------------------------------------------------------------------------

		Json ReadPlanFile(const std::filesystem::path& a_path)
		{
			std::string error;
			const auto text = core::ReadTextFile(a_path, &error);
			if (!text) {
				throw std::runtime_error(error);
			}
			return Json::parse(*text, nullptr, true, true);  // comments allowed
		}

		std::optional<Plan> LoadPlan(const std::filesystem::path& a_path)
		{
			Plan plan;
			plan.file = FileName(a_path);
			try {
				const auto doc = ReadPlanFile(a_path);
				plan.name = doc.value("name", plan.file);
				if (doc.contains("home")) {
					plan.home = core::FormRef::Parse(doc["home"].get<std::string>());
					if (!plan.home) {
						plan.refused = "\"home\" is not a form ref";
					}
				}
				plan.coc = doc.value("coc", ""s);
				plan.suppressDetection = doc.value("suppressDetection", false);
				for (const auto& t : doc.value("templates", Json::array())) {
					if (t.is_string()) {
						plan.templates.push_back(t.get<std::string>());
					}
				}
				if (const auto it = doc.find("requires"); it != doc.end()) {
					for (const auto& r : it->is_array() ? *it : Json::array({ *it })) {
						if (r.is_string()) {
							plan.required.push_back(r.get<std::string>());
						}
					}
				}
				for (const auto& t : doc.value("tests", Json::array())) {
					Test test;
					test.id = t.value("id", ""s);
					test.title = t.value("title", ""s);
					test.manual = t.value("manual", ""s);
					test.expectFail = t.value("expectFail", ""s);
					for (const auto& s : t.value("steps", Json::array())) {
						test.steps.push_back(s);
					}
					plan.tests.push_back(std::move(test));
				}
			} catch (const std::exception& e) {
				logger::error("AutoTest: {} could not be read: {}", plan.file, e.what());
				plan.refused = std::format("could not be read: {}", e.what());
			}
			return plan;
		}

		// --- results ---------------------------------------------------------------------------------------

		// A sync client may deny replacement even when the runner shares deletion. Keep only the
		// latest complete snapshot and retry between ticks, never sleep while the game is running.
		void FlushResults()
		{
			auto& run = R();
			const auto path = run.outDir / "results.json";
			std::string error;
			const auto result = core::TryWriteTextFileAtomic(path, run.pendingResults, &error);
			if (result == core::AtomicWriteResult::Busy && Clock::now() < run.resultsDeadline) {
				if (run.nextResultsWrite == Clock::time_point{}) {
					logger::debug("AutoTest: retrying {} on later ticks: {}", home::Store::PathText(path), error);
				}
				run.nextResultsWrite = Clock::now() + 250ms;
				return;
			}
			if (result != core::AtomicWriteResult::Saved) {
				if (run.phase == Phase::Done) {
					// Never truncate the previous snapshot. The runner also accepts this run's final copy.
					const auto fallback = run.outDir / "results.final.json";
					std::string other;
					if (core::TryWriteTextFileAtomic(fallback, run.pendingResults, &other) == core::AtomicWriteResult::Saved) {
						logger::warn("AutoTest: {}: {}; saved final results to {}", home::Store::PathText(path), error, home::Store::PathText(fallback));
					} else {
						logger::error("AutoTest: could not write {}: {}; or {}: {}", home::Store::PathText(path), error, home::Store::PathText(fallback), other);
					}
				} else {
					logger::error("AutoTest: could not write {}: {}", home::Store::PathText(path), error);
				}
			}
			run.pendingResults.clear();
			run.nextResultsWrite = {};
		}

		void WriteResults(bool a_finished, std::string_view a_reason)
		{
			auto&                 run = R();
			nlohmann::ordered_json doc;
			doc["schema"] = "dovastash-autotest-results-1";
			doc["plugin"] = std::format("{} v{}", version::kName, version::kString);
			doc["runtime"] = REL::Module::get().version().string();
			doc["started"] = run.startedAt;
			doc["written"] = Now();
			doc["finished"] = a_finished;
			doc["reason"] = a_reason;
			std::map<std::string, int> summary{ { "pass", 0 }, { "fail", 0 }, { "skip", 0 }, { "manual", 0 }, { "blocked", 0 }, { "xfail", 0 }, { "xpass", 0 } };
			auto                       tests = nlohmann::ordered_json::array();
			for (const auto& t : run.results) {
				++summary[t.status];
				nlohmann::ordered_json entry;
				entry["id"] = t.id;
				entry["title"] = t.title;
				entry["plan"] = t.plan;
				entry["status"] = t.status;
				if (!t.note.empty()) {
					entry["note"] = t.note;
				}
				entry["seconds"] = std::round(t.seconds * 10.0) / 10.0;
				auto checks = nlohmann::ordered_json::array();
				for (const auto& c : t.checks) {
					checks.push_back({ { "ok", c.ok }, { "what", c.what }, { "detail", c.detail } });
				}
				entry["checks"] = std::move(checks);
				tests.push_back(std::move(entry));
			}
			doc["summary"] = summary;
			doc["tests"] = std::move(tests);

			run.pendingResults = doc.dump(2);
			if (a_finished || run.nextResultsWrite == Clock::time_point{}) {
				run.resultsDeadline = Clock::now() + 5s;
				FlushResults();
			}
		}

		// --- the run ---------------------------------------------------------------------------------------

		void Quit()
		{
			logger::info("AutoTest: quitting the game");
			spdlog::default_logger()->flush();
			Console("qqq");
			// If the console command did not end the game, the process ends (nothing to save).
			std::thread([]() {
				std::this_thread::sleep_for(20s);
				spdlog::default_logger()->flush();
				TerminateProcess(GetCurrentProcess(), 0);
			}).detach();
		}

		// In an unbuilt Hearthfire exterior random encounters can push the player into a different
		// cell and block every station until combat ends. Save the actual detection state instead of
		// issuing a blind tdetect toggle. Only opted-in AutoTest plans ever touch this flag.
		void IsolateGrounds(Run& a_run)
		{
			auto* lists = RE::ProcessLists::GetSingleton();
			if (!lists) {
				return;
			}
			if (!a_run.previousDetection.has_value()) {
				a_run.previousDetection = lists->runDetection;
				a_run.nextCombatCheck = {};
				logger::info("AutoTest: suppressing detection for this plan (previously {})", lists->runDetection);
			}
			if (lists->runDetection) {
				lists->runDetection = false;
			}
			// An encounter may have started in the preceding plan, or been started by a script.
			const auto now = Clock::now();
			if (now >= a_run.nextCombatCheck && InCell(std::nullopt)) {
				a_run.nextCombatCheck = now + 1s;
				if (auto* player = game::Player(); player && !player->IsDead() && player->IsInCombat()) {
					logger::info("AutoTest: ending combat in the Hearthfire test session");
					lists->StopCombatAndAlarmOnActor(player, false);
					player->StopCombat();
				}
			}
		}

		void RestoreDetection(Run& a_run)
		{
			if (!a_run.previousDetection.has_value()) {
				return;
			}
			if (auto* lists = RE::ProcessLists::GetSingleton()) {
				lists->runDetection = *a_run.previousDetection;
				logger::info("AutoTest: restored detection to {}", lists->runDetection);
			}
			a_run.previousDetection.reset();
		}

		void Finish(std::string_view a_reason)
		{
			auto& run = R();
			if (run.phase == Phase::Done) {
				return;
			}
			RestoreDetection(run);
			run.phase = Phase::Done;
			int pass = 0, fail = 0, blocked = 0, xfail = 0, other = 0;
			for (const auto& t : run.results) {
				(t.status == "pass" ? pass : t.status == "fail" || t.status == "xpass" ? fail : t.status == "blocked" ? blocked : t.status == "xfail" ? xfail : other)++;
			}
			logger::info("AutoTest: run {} after {:.0f} s: {} passed, {} failed, {} blocked, {} expected to fail, {} skipped or manual", a_reason,
				std::chrono::duration<double>(Clock::now() - run.started).count(), pass, fail, blocked, xfail, other);
			WriteResults(true, a_reason);
		}

		void StopTicker()
		{
			auto& run = R();
			run.stop = true;
			if (run.options.quit) {
				std::thread([]() {
					std::this_thread::sleep_for(2s);
					SKSE::GetTaskInterface()->AddTask([]() { Quit(); });
				}).detach();
			}
		}

		void EndTest()
		{
			auto& run = R();
			if (!run.inTest) {
				return;
			}
			auto& result = run.results.back();
			result.seconds = std::chrono::duration<double>(Clock::now() - run.testStarted).count();
			// A message box left open blocks every container and crafting menu of the tests that follow (and of the
			// next plans): name the culprit here, then close it with its last button (Cancel / No on ours) so the
			// run does not cascade.
			if (const auto box = MessageBoxText(); !box.empty()) {
				run.ctx.Record(false, "left a message box open (it blocks every later menu)", box);
				if (const auto buttons = ui::LastMessageBoxButtons(); box.starts_with("Dova Stash") && !buttons.empty()) {
					logger::info("AutoTest: closing the message box left open with \"{}\"", buttons.back());
					PressMessageBoxButton(static_cast<std::int32_t>(buttons.size() - 1));
				}
			}
			if (result.status.empty() && !run.ctx.skipReason.empty() && std::ranges::all_of(result.checks, [](const CheckRecord& c) { return c.ok; })) {
				result.status = "skip";
				result.note = run.ctx.skipReason;
			}
			if (result.status.empty()) {
				const bool failed = std::ranges::any_of(result.checks, [](const CheckRecord& c) { return !c.ok; });
				result.status = failed ? "fail" : "pass";
				if (!result.expectFail.empty()) {
					// A known gap: its failure does not fail the run; a pass is reported, so the mark gets removed.
					result.status = failed ? "xfail" : "xpass";
					result.note = failed ? result.expectFail : "passed although marked expectFail: " + result.expectFail;
				}
			}
			logger::info("AutoTest: [{}] {} {}: {}", result.status, result.id, result.title,
				result.status == "fail" || result.status == "xfail" ? std::format("{} of {} checks failed", std::ranges::count_if(result.checks, [](const CheckRecord& c) { return !c.ok; }),
											  result.checks.size()) :
											std::format("{} checks", result.checks.size()));
			run.inTest = false;
			run.ctx.layoutLocks.clear();  // also on an aborted test
			run.ctx.test = nullptr;
			run.ctx.abortTest = false;
			++run.test;
			run.step = 0;
			WriteResults(false, "running");
		}

		void StartTest(const Plan& a_plan, const Test& a_test)
		{
			auto& run = R();
			run.results.push_back(TestResult{ .id = a_test.id, .title = a_test.title, .plan = a_plan.file, .expectFail = a_test.expectFail });
			run.inTest = true;
			run.testStarted = Clock::now();
			run.ctx.test = &run.results.back();
			run.ctx.testMark = logcap::Mark();
			run.ctx.abortTest = false;
			run.ctx.skipReason.clear();
			events::OverrideCrosshair(std::nullopt);  // an "aim" of the last test ends with it
			logger::info("AutoTest: --- {} {} ({})", a_test.id, a_test.title, a_plan.name);
		}

		// Runs steps until one has to wait. Main thread.
		void Advance()
		{
			auto& run = R();
			for (int budget = 0; budget < 40 && run.phase == Phase::Running; ++budget) {
				if (run.plan >= run.plans.size()) {
					Finish("done");
					return;
				}
				auto& plan = run.plans[run.plan];
				if (!run.planStarted) {
					run.planStarted = true;
					run.ctx.home = plan.home.value_or(core::FormRef{});
					run.ctx.homeCoc = plan.coc;
					run.ctx.planMark = logcap::Mark();
					run.ctx.abortPlan = false;
					run.ctx.snapshots.clear();
					run.ctx.planCells.clear();
					run.ctx.planSaves.clear();
					run.ctx.planEnabled.clear();
					run.ctx.quote.reset();
					// A test that stopped halfway leaves its "settings" step in force: the next plan must not run with it.
					if (!run.settings) {
						run.settings = Settings::GetSingleton().Get();
					} else {
						Controller::Get().ApplySettings(*run.settings);
					}
					logger::info("AutoTest: === plan {} ({})", plan.name, plan.file);
					if (plan.suppressDetection && plan.skipped.empty() && plan.refused.empty()) {
						IsolateGrounds(run);
					}
					// Test templates only for the plan that declares them: one with a higher priority would shadow the
					// shipped template of its home in every other plan of the run.
					home::Store::Get().ScopeTestTemplates(plan.templates);
					RemoveTestExports();
					home::Store::Get().ReloadTemplates();
					home::HomeRegistry::Get().RefreshTemplates();
					std::string inUse;
					for (const auto& t : plan.templates) {
						inUse += (inUse.empty() ? "" : ", ") + t;
					}
					logger::info("AutoTest: test templates in use: {}", inUse.empty() ? "none"s : inUse);
				}
				if (run.test >= plan.tests.size()) {
					RestoreDetection(run);
					++run.plan;
					run.test = 0;
					run.step = 0;
					run.planStarted = false;
					continue;
				}
				const auto& test = plan.tests[run.test];
				if (!run.inTest) {
					StartTest(plan, test);
					auto& result = run.results.back();
					if (!test.manual.empty()) {
						result.status = "manual";
						result.note = test.manual;
					} else if (!plan.skipped.empty()) {
						result.status = "skip";
						result.note = plan.skipped;
					} else if (!plan.refused.empty()) {
						// Not a failure of the test, but the run is not green either (run.ps1 prints one line per plan).
						result.status = "blocked";
						result.note = "plan not run: " + plan.refused;
					} else if (run.ctx.abortPlan) {
						result.status = "skip";
						result.note = "the plan's home could not be entered";
					}
					if (!result.status.empty()) {
						EndTest();
						continue;
					}
				}
				if (run.step >= test.steps.size() || run.ctx.abortTest) {
					if (run.ctx.abortTest && run.step < test.steps.size() && run.ctx.skipReason.empty()) {
						auto next = test.steps[run.step].dump();
						if (next.size() > 160) {
							next = next.substr(0, 157) + "...";
						}
						run.ctx.Record(false, std::format("{} step(s) not run after a failed action", test.steps.size() - run.step), "next: " + next);
					}
					EndTest();
					continue;
				}
				run.ctx.stepMark = logcap::Mark();
				auto wait = RunStep(test.steps[run.step], run.ctx);
				++run.step;
				if (wait) {
					run.wait = std::move(wait);
					return;
				}
			}
		}

		void Tick()
		{
			auto& run = R();
			if (run.stop || run.phase == Phase::Off) {
				return;
			}
			const auto now = Clock::now();
			if (!run.pendingResults.empty() && now >= run.nextResultsWrite) {
				FlushResults();
			}
			if (run.phase == Phase::Done) {
				if (run.pendingResults.empty()) {
					StopTicker();
				}
				return;
			}
			if (const auto box = MessageBoxText(); box != run.lastBox) {
				run.lastBox = box;
				run.boxCloseDeadline.reset();
				if (!box.empty()) {
					logger::info("AutoTest: a message box is up: \"{}\"", box);
					// A death or a stray quickload can ask to load an unrelated save. This is never
					// a valid AutoTest answer. Stop before another test or _run.json can act on it.
					if (IsLoadConfirmation(box)) {
						auto* player = game::Player();
						logger::error("AutoTest: refusing save load (player dead {}, in combat {})",
							player && player->IsDead(), player && player->IsInCombat());
						if (run.inTest) {
							run.ctx.Record(false, "unexpected save load confirmation", box);
							EndTest();
						}
						Finish("unexpected save load confirmation");
						return;
					}
					for (const auto& [contains, button] : run.options.answers) {
						if (!contains.empty() && box.find(contains) != std::string::npos) {
							logger::info("AutoTest: answering it with button {} (_run.json)", button);
							if (PressMessageBoxButton(button)) {
								// Scaleform removes the answered menu asynchronously. Don't end a test on that same tick.
								run.boxCloseDeadline = now + 2s;
							}
							break;
						}
					}
				}
			}
			if (run.phase == Phase::Running && now > run.deadline) {
				if (run.inTest) {
					run.ctx.Record(false, "the run's timeout passed", run.wait ? "waiting for: " + run.wait->what : "");
					EndTest();
				}
				Finish("timeout");
				return;
			}
			if (run.boxCloseDeadline) {
				if (now >= *run.boxCloseDeadline) {
					logger::error("AutoTest: answered message box did not close: {}", run.lastBox);
					if (run.inTest) {
						EndTest();  // records the still-open dialog
					}
					Finish("answered message box did not close");
				}
				return;
			}
			if (run.phase == Phase::Boot) {
				auto* ui = RE::UI::GetSingleton();
				if (!ui || !ui->IsMenuOpen(RE::MainMenu::MENU_NAME)) {
					run.mainMenuSince.reset();
					return;
				}
				if (!run.mainMenuSince) {
					run.mainMenuSince = now;
					logger::info("AutoTest: main menu is up; starting in {} s", run.options.startDelay);
				}
				if (now - *run.mainMenuSince < std::chrono::milliseconds(static_cast<std::int64_t>(run.options.startDelay * 1000.0))) {
					return;
				}
				run.phase = Phase::Running;
				run.started = now;
				run.deadline = now + std::chrono::milliseconds(static_cast<std::int64_t>(run.options.timeoutMinutes * 60000.0));
			}
			// The process list may first become available on loading the first cell from the main menu.
			if (run.planStarted && run.plans[run.plan].suppressDetection && run.plans[run.plan].skipped.empty() && run.plans[run.plan].refused.empty()) {
				IsolateGrounds(run);
			}
			if (run.wait) {
				auto& wait = *run.wait;
				const bool done = wait.done();
				if (!done && now < wait.deadline) {
					return;
				}
				auto finish = std::move(wait.finish);
				run.wait.reset();
				if (finish) {
					finish(!done);
				}
				if (run.ctx.loadFailed) {
					EndTest();
					Finish("test save did not reload");
					return;
				}
				if (run.ctx.next) {  // the step goes on with another wait (a fallback)
					run.wait = std::move(run.ctx.next);
					run.ctx.next.reset();
					return;
				}
			}
			Advance();
		}

		// Which thread opens the menus the steps drive (the crafting menu counts and consumes materials there; SKSE
		// tasks run on other threads): logged once per menu, for the crafting checks.
		class MenuThreadSink final : public RE::BSTEventSink<RE::MenuOpenCloseEvent>
		{
		public:
			RE::BSEventNotifyControl ProcessEvent(const RE::MenuOpenCloseEvent* a_event, RE::BSTEventSource<RE::MenuOpenCloseEvent>*) override
			{
				if (a_event && a_event->opening &&
					(a_event->menuName == RE::CraftingMenu::MENU_NAME || a_event->menuName == RE::ContainerMenu::MENU_NAME)) {
					std::ostringstream id;
					id << std::this_thread::get_id();
					logger::info("AutoTest: {} opened (event on thread {})", a_event->menuName.c_str(), id.str());
				} else if (a_event && !a_event->opening && a_event->menuName == RE::CraftingMenu::MENU_NAME) {
					logger::debug("AutoTest: {} closed", a_event->menuName.c_str());
				}
				return RE::BSEventNotifyControl::kContinue;
			}
		};

		void StartTicker()
		{
			std::thread([]() {
				auto& run = R();
				while (!run.stop) {
					std::this_thread::sleep_for(100ms);
					if (!run.tickQueued.exchange(true)) {
						SKSE::GetTaskInterface()->AddTask([]() {
							R().tickQueued = false;
							try {
								Tick();
							} catch (const std::exception& e) {
								logger::error("AutoTest: tick failed: {}", e.what());
							}
						});
					}
				}
			}).detach();
		}
	}

	bool Init()
	{
		std::error_code ec;
		if (!std::filesystem::is_directory(kPlanDir, ec)) {
			return false;
		}
		auto& run = R();
		for (auto it = std::filesystem::directory_iterator(kPlanDir, ec); !ec && it != std::filesystem::directory_iterator(); it.increment(ec)) {
			const auto name = FileName(it->path());
			if (it->path().extension() == ".json" && !name.starts_with("_")) {
				run.files.push_back(it->path());
			}
		}
		if (run.files.empty()) {
			return false;
		}
		std::ranges::sort(run.files, {}, [](const std::filesystem::path& p) { return FileName(p); });
		run.phase = Phase::Boot;
		logcap::Install();
		run.ctx.runMark = logcap::Mark();
		run.startedAt = Now();

		if (const auto options = std::filesystem::path{ kPlanDir } / "_run.json"; std::filesystem::exists(options, ec)) {
			try {
				const auto doc = ReadPlanFile(options);
				run.options.startDelay = doc.value("startDelay", run.options.startDelay);
				run.options.timeoutMinutes = doc.value("timeoutMinutes", run.options.timeoutMinutes);
				run.options.quit = doc.value("quit", run.options.quit);
				for (const auto& a : doc.value("messageBoxes", Json::array())) {
					run.options.answers.emplace_back(a.value("contains", ""s), a.value("button", 0));
				}
			} catch (const std::exception& e) {
				logger::error("AutoTest: _run.json could not be read: {}", e.what());
			}
		}

		auto dir = SKSE::log::log_directory();
		run.outDir = dir ? *dir / "DovaStash" / "AutoTest" : std::filesystem::path{ "DovaStashAutoTest" };
		// A test run's player data (setups, templates, filters, their history) and the legacy Data folder it migrates from
		// live in the run's folder: the player's own (Documents/.../DovaStash, Data/SKSE/Plugins/DovaStash) are never read
		// or written (DESIGN §6.6).
		std::filesystem::create_directories(run.outDir / "PlayerData", ec);
		home::Store::RedirectPlayerData(run.outDir / "PlayerData", run.outDir / "Legacy");
		logger::info("AutoTest: {} plan(s) in {}: this is a test run (results: {})", run.files.size(), kPlanDir, home::Store::PathText(run.outDir / "results.json"));
		WriteResults(false, "starting");
		return true;
	}

	bool Enabled() noexcept
	{
		return R().phase != Phase::Off;
	}

	void OnDataLoaded()
	{
		auto& run = R();
		if (run.phase == Phase::Off) {
			return;
		}
		for (const auto& file : run.files) {
			auto plan = LoadPlan(file);
			if (!plan) {
				continue;
			}
			if (plan->refused.empty()) {
				auto* data = RE::TESDataHandler::GetSingleton();
				for (const auto& name : plan->required) {
					// A plugin file (.esp/.esm/.esl), or an SKSE DLL that is loaded ("PrismaUI.dll").
					const bool dll = name.size() > 4 && core::IEquals(std::string_view(name).substr(name.size() - 4), ".dll");
					const bool loaded = dll ? GetModuleHandleA(name.c_str()) != nullptr :
					                          data && (data->LookupLoadedModByName(name) || data->LookupLoadedLightModByName(name));
					if (!loaded) {
						plan->skipped = std::format("needs {}", name);
						logger::info("AutoTest: plan {} is skipped: it needs {} (not in this load order)", plan->file, name);
						break;
					}
				}
			}
			if (plan->refused.empty() && plan->skipped.empty() && plan->home) {
				if (!game::LookupForm(*plan->home)) {
					plan->refused = std::format("its home {} is not in this load order", plan->home->ToString());
				} else if (home::Store::Get().HasPlayerLayoutFile(*plan->home)) {
					// The player's own setup (MO2 shows the overwrite folder to every profile): never touched.
					plan->refused = std::format("a layout for {} already exists ({}); the run only changes setups it makes itself",
						plan->home->ToString(), home::Store::PathText(home::Store::Get().LayoutPath(*plan->home)));
				}
			}
			if (!plan->refused.empty()) {
				logger::warn("AutoTest: plan {} will not run: {}", plan->file, plan->refused);
			}
			logger::info("AutoTest: plan {} ({}): {} test(s)", plan->file, plan->name, plan->tests.size());
			run.plans.push_back(std::move(*plan));
		}
		static MenuThreadSink menuThreads;
		if (auto* ui = RE::UI::GetSingleton()) {
			ui->AddEventSink<RE::MenuOpenCloseEvent>(&menuThreads);
		}
		StartTicker();
	}
}
