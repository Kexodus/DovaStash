#include "Timer.h"

#include <condition_variable>
#include <mutex>
#include <queue>
#include <thread>

namespace dova::timer
{
	namespace
	{
		using Clock = std::chrono::steady_clock;

		struct Entry
		{
			Clock::time_point     when;
			std::uint64_t         seq{ 0 };
			bool                  ui{ false };
			std::function<void()> fn;

			bool operator>(const Entry& a_other) const noexcept
			{
				return when != a_other.when ? when > a_other.when : seq > a_other.seq;
			}
		};

		class Scheduler
		{
		public:
			static Scheduler& Get()
			{
				static Scheduler instance;
				return instance;
			}

			void Schedule(std::chrono::milliseconds a_delay, bool a_ui, std::function<void()> a_fn)
			{
				if (!a_fn) {
					return;
				}
				const auto when = Clock::now() + a_delay;
				{
					std::scoped_lock lock(_lock);
					if (_stopping) {
						return;
					}
					if (!_started) {
						_started = true;
						_worker = std::thread([this]() { Run(); });
					}
					_queue.push(Entry{ when, ++_seq, a_ui, std::move(a_fn) });
				}
				_cv.notify_one();
			}

			~Scheduler()
			{
				{
					std::scoped_lock lock(_lock);
					_stopping = true;
					while (!_queue.empty()) {
						_queue.pop();
					}
				}
				_cv.notify_all();
				// Never join() during DllMain(DLL_PROCESS_DETACH): the Windows loader lock would deadlock thread exit.
				if (_worker.joinable()) {
					_worker.detach();
				}
			}

		private:
			Scheduler() = default;

			void Run()
			{
				std::unique_lock lock(_lock);
				for (;;) {
					if (_stopping) {
						return;
					}
					if (_queue.empty()) {
						_cv.wait(lock, [this]() { return _stopping || !_queue.empty(); });
						continue;
					}
					const auto next = _queue.top().when;
					if (Clock::now() < next) {
						_cv.wait_until(lock, next, [this, next]() { return _stopping || (!_queue.empty() && _queue.top().when < next); });
						continue;
					}
					auto entry = std::move(const_cast<Entry&>(_queue.top()));
					_queue.pop();
					lock.unlock();
					if (const auto* tasks = SKSE::GetTaskInterface()) {
						if (entry.ui) {
							tasks->AddUITask(std::move(entry.fn));
						} else {
							tasks->AddTask(std::move(entry.fn));
						}
					}
					lock.lock();
				}
			}

			std::mutex                                                      _lock;
			std::condition_variable                                         _cv;
			std::priority_queue<Entry, std::vector<Entry>, std::greater<>>  _queue;
			std::uint64_t                                                   _seq{ 0 };
			bool                                                            _started{ false };
			bool                                                            _stopping{ false };
			std::thread                                                     _worker;
		};
	}

	void After(std::chrono::milliseconds a_delay, std::function<void()> a_fn)
	{
		Scheduler::Get().Schedule(a_delay, false, std::move(a_fn));
	}

	void AfterUI(std::chrono::milliseconds a_delay, std::function<void()> a_fn)
	{
		Scheduler::Get().Schedule(a_delay, true, std::move(a_fn));
	}
}
