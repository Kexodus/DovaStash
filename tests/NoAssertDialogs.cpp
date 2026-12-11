// Unattended runs: a Debug assertion in the MSVC runtime ("vector subscript out of range") or an abort() prints to
// stderr and ends the test process, which ctest reports as a failure, instead of a modal dialog waiting for a click.

#if defined(_MSC_VER) && defined(_DEBUG)

#	include <crtdbg.h>
#	include <cstdlib>

#	include <catch2/reporters/catch_reporter_event_listener.hpp>
#	include <catch2/reporters/catch_reporter_registrars.hpp>

namespace
{
	class NoAssertDialogs : public Catch::EventListenerBase
	{
	public:
		using Catch::EventListenerBase::EventListenerBase;

		void testRunStarting(const Catch::TestRunInfo&) override
		{
			for (const int type : { _CRT_WARN, _CRT_ERROR, _CRT_ASSERT }) {
				_CrtSetReportMode(type, _CRTDBG_MODE_DEBUG | _CRTDBG_MODE_FILE);
				_CrtSetReportFile(type, _CRTDBG_FILE_STDERR);
			}
			_set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
		}
	};
}

CATCH_REGISTER_LISTENER(NoAssertDialogs)

#endif
