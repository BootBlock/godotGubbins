// Pins the drain of the cost scopes into a frame's totals and the figures' windows, on fed times (no clock). The
// regressions each catches: a frame's time or calls summed wrongly across threads, a scope nested in one of its own
// name counted twice, a clear that leaves a name's totals behind for the next frame, a figure that reads a value before
// any frame is recorded, a window mean that counts a frame without the name as missing rather than 0, and a window
// that keeps frames past its length or after a clear.
#include <doctest/doctest.h>

#include <cmath>
#include <vector>

#include "modules/capture/logic/scope_totals.h"
#include "modules/capture/logic/thread_scopes.h"

using gubbins::capture::ScopeSpan;
using gubbins::capture::ScopeTotals;
using gubbins::capture::ScopeWindows;
using gubbins::capture::ThreadScopes;

namespace {

void drain_into(ThreadScopes &scopes, ScopeTotals &totals) {
	scopes.drain([&](const ScopeSpan &span) { totals.add(span); });
}

} // namespace

TEST_CASE("a frame's totals add every thread's spans of a name, its calls and its time") {
	ThreadScopes main_thread(ThreadScopes::OpenBefore::NOTHING, 64);
	ThreadScopes worker(ThreadScopes::OpenBefore::UNKNOWN, 64);
	main_thread.restart(1);
	worker.restart(1);
	main_thread.begin(1, 1'000);
	main_thread.end(3'000); // 2 ms
	main_thread.begin(1, 4'000);
	main_thread.end(4'500); // 0.5 ms
	worker.begin(1, 2'000);
	worker.end(3'250); // 1.25 ms on another thread
	worker.begin(2, 5'000);
	worker.end(5'100);

	ScopeTotals totals;
	drain_into(main_thread, totals);
	drain_into(worker, totals);
	CHECK(totals.ms(1) == doctest::Approx(3.75));
	CHECK(totals.calls(1) == 3);
	CHECK(totals.ms(2) == doctest::Approx(0.1));
	CHECK(totals.calls(2) == 1);
	REQUIRE(totals.touched().size() == 2);
	CHECK(totals.touched()[0] == 1);
	CHECK(totals.touched()[1] == 2);
}

TEST_CASE("a scope nested in one of its own name adds its call but not its time again") {
	ThreadScopes scopes(ThreadScopes::OpenBefore::NOTHING, 64);
	scopes.restart(1);
	scopes.begin(4, 0);
	scopes.begin(4, 1'000); // recursion
	scopes.end(2'000);
	scopes.end(5'000);
	ScopeTotals totals;
	drain_into(scopes, totals);
	CHECK(totals.calls(4) == 2);
	CHECK(totals.ms(4) == doctest::Approx(5.0)); // the outer span's time alone
}

TEST_CASE("a clear forgets the frame's names, so the next frame starts from nothing") {
	ThreadScopes scopes(ThreadScopes::OpenBefore::NOTHING, 64);
	scopes.restart(1);
	scopes.begin(9, 0);
	scopes.end(1'000);
	ScopeTotals totals;
	drain_into(scopes, totals);
	totals.clear();
	CHECK(totals.ms(9) == 0.0);
	CHECK(totals.calls(9) == 0);
	CHECK(totals.touched().empty());
}

TEST_CASE("a watched name's window is the mean of its frames, a frame without it counted as 0") {
	ScopeWindows windows(4);
	windows.watch(3);
	CHECK(std::isnan(windows.mean_ms(3))); // nothing recorded yet
	CHECK(std::isnan(windows.mean_ms(5))); // not watched

	ScopeTotals frame;
	ScopeSpan span;
	span.id = 3;
	span.start_usec = 0;
	span.end_usec = 2'000;
	frame.add(span);
	frame.add(span);
	windows.push(frame); // 4 ms, 2 calls
	frame.clear();
	windows.push(frame); // a frame without it
	CHECK(windows.frames(3) == 2);
	CHECK(windows.mean_ms(3) == doctest::Approx(2.0));
	CHECK(windows.mean_calls(3) == doctest::Approx(1.0));

	for (int index = 0; index < 4; ++index) {
		windows.push(frame); // the window holds the last 4 frames only
	}
	CHECK(windows.frames(3) == 4);
	CHECK(windows.mean_ms(3) == doctest::Approx(0.0));

	windows.clear();
	CHECK(std::isnan(windows.mean_ms(3)));
	CHECK(windows.watched(3)); // a clear keeps the names watched
}
