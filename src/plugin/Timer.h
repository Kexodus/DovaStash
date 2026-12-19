#pragma once

// Shared lightweight delayed-task scheduler. Replaces ad-hoc detached std::thread sleeps across the plugin
// with a single background worker thread (min-heap + condition_variable) that posts due callbacks to SKSE's
// task or UI-task queue and stops cleanly on process teardown.

#include <chrono>
#include <functional>

namespace dova::timer
{
	// Schedules `a_fn` to run on SKSE's task queue after `a_delay`. Thread-safe.
	void After(std::chrono::milliseconds a_delay, std::function<void()> a_fn);
	// Schedules `a_fn` to run on SKSE's UI task queue after `a_delay`. Thread-safe.
	void AfterUI(std::chrono::milliseconds a_delay, std::function<void()> a_fn);
}
