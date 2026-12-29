// Pins the drain of the cost scopes into a frame's totals and the figures' windows, on fed times (no clock). The
// regressions each catches: a frame's time or calls summed wrongly across threads, a scope nested in one of its own
// name counted twice, a clear that leaves a name's totals behind for the next frame, a figure that reads a value before
// any frame is recorded, a window mean that counts a frame without the name as missing rather than 0, a window
// that keeps frames past its length or after a clear, a window or its notes let go while a reader is left or kept once
// none is, a name interned because a reader watches it, a watch lost, doubled or late as its scope first begins, and an own
// time that holds a nested scope's, takes one off twice, or reads 0 rather than nothing for a scope of other threads.
#include <doctest/doctest.h>

#include <cmath>
#include <vector>

#include "modules/capture/logic/own_time.h"
#include "modules/capture/logic/pending_watches.h"
#include "modules/capture/logic/scope_names.h"
#include "modules/capture/logic/scope_totals.h"
#include "modules/capture/logic/thread_scopes.h"

using gubbins::capture::OwnTimes;
using gubbins::capture::PendingWatches;
using gubbins::capture::ScopeNames;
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

TEST_CASE("a window knows its longest frame, and the mean of the frames that ran the scope") {
	ScopeWindows windows(4);
	windows.watch(3);
	CHECK(std::isnan(windows.worst_ms(3)));
	ScopeTotals none;
	windows.push(none);
	CHECK(std::isnan(windows.active_ms(3))); // it never ran
	CHECK(windows.worst_ms(3) == 0.0);

	const auto push = [&windows](std::int64_t usec) {
		ScopeTotals frame;
		ScopeSpan span;
		span.id = 3;
		span.start_usec = 0;
		span.end_usec = usec;
		frame.add(span);
		windows.push(frame);
	};
	push(6'000);
	windows.push(none);
	push(2'000);
	CHECK(windows.mean_ms(3) == doctest::Approx(2.0));
	CHECK(windows.active_ms(3) == doctest::Approx(4.0));
	CHECK(windows.worst_ms(3) == doctest::Approx(6.0));

	windows.push(none);
	windows.push(none); // the frame of 6 ms has left the window
	CHECK(windows.active_ms(3) == doctest::Approx(2.0));
	CHECK(windows.worst_ms(3) == doctest::Approx(2.0));
	windows.clear();
	CHECK(std::isnan(windows.active_ms(3)));
}

TEST_CASE("a window and its notes live exactly as long as a reader watches them") {
	ScopeWindows windows(4);
	windows.watch(3); // a board's time
	windows.watch(3, true); // an advice's notes
	windows.watch(3, true); // another's
	CHECK_FALSE(windows.unwatch(3, true));
	CHECK(windows.notes_watched(3));
	CHECK(windows.unwatch(3, true)); // the last reader of the notes
	CHECK_FALSE(windows.notes_watched(3));
	CHECK(windows.watched(3)); // the board's window stays

	ScopeTotals frame;
	ScopeSpan span;
	span.id = 3;
	span.end_usec = 1'000;
	frame.add(span);
	windows.push(frame);
	CHECK(windows.mean_ms(3) == doctest::Approx(1.0));
	CHECK_FALSE(windows.unwatch(3)); // it had no notes to let go of
	CHECK_FALSE(windows.watched(3));
	windows.push(frame); // no window is left behind to add to
	CHECK(std::isnan(windows.mean_ms(3)));
	CHECK_FALSE(windows.unwatch(3)); // nothing to take back
	windows.watch(3);
	CHECK(windows.frames(3) == 0); // watched afresh
}

TEST_CASE("a watch waits for its scope to begin, and never interns its name") {
	const char first = 0;
	const char second = 0;
	const auto keep_nothing = [](const ScopeNames::Interned &) {};
	ScopeNames names;
	ScopeWindows windows(4);
	PendingWatches pending;
	pending.add(&first, false);
	pending.add(&first, true);
	pending.add(&second, true);
	pending.settle(names, windows);
	CHECK(names.count() == 0);
	CHECK(pending.size() == 3);

	const gubbins::capture::ScopeId id = names.intern(&first, keep_nothing).id;
	pending.settle(names, windows);
	CHECK(pending.size() == 1); // the other scope has not begun
	CHECK(windows.notes_watched(id));
	CHECK_FALSE(pending.take(&first, true)); // its watches are the windows' now, each once
	CHECK(windows.unwatch(id, true));
	CHECK_FALSE(windows.unwatch(id));
	CHECK_FALSE(windows.watched(id));

	CHECK_FALSE(pending.take(&second, false));
	CHECK(pending.take(&second, true));
	const gubbins::capture::ScopeId other = names.intern(&second, keep_nothing).id;
	pending.settle(names, windows);
	CHECK_FALSE(windows.watched(other)); // taken back before it began
}

TEST_CASE("a scope's own time is its time less that of the scopes directly inside it") {
	ThreadScopes scopes(ThreadScopes::OpenBefore::NOTHING, 64);
	scopes.restart(1);
	OwnTimes own;
	ScopeTotals totals;
	const auto drain_own = [&] {
		scopes.drain([&](const ScopeSpan &span) {
			totals.add(span);
			totals.add_own(span.id, own.of(span));
		});
	};
	scopes.begin(1, 0); // the frame's wrapper
	scopes.begin(2, 1'000);
	scopes.begin(3, 2'000);
	scopes.end(5'000); // 3 ms, inside 2 and so inside 1 but once
	scopes.end(6'000); // 5 ms, 2 of them its own
	scopes.begin(2, 7'000);
	scopes.begin(2, 7'500); // in one of its own name
	scopes.end(8'500);
	scopes.end(9'000); // 2 ms, 1 + 1 of them its own
	scopes.end(10'000);
	scopes.begin(1, 11'000); // what was inside the last takes nothing off the next
	scopes.end(11'500);
	drain_own();
	CHECK(totals.own(1).usec == 3'500); // 10 - 5 - 2, and 0.5
	CHECK(totals.own(1).calls == 2);
	CHECK(totals.own(2).usec == 4'000);
	CHECK(totals.own(2).calls == 3);
	CHECK(totals.own(3).usec == 3'000);

	totals.clear();
	CHECK(totals.own(1).usec == 0);
	CHECK(totals.own(1).calls == 0);
	// A scope left open as a frame ends: what ended inside it is taken off in the frame it ends in.
	scopes.begin(1, 20'000);
	scopes.begin(2, 20'000);
	scopes.end(24'000);
	drain_own();
	CHECK(totals.own(1).calls == 0);
	scopes.end(25'000);
	drain_own();
	CHECK(totals.own(1).usec == 1'000);
}

TEST_CASE("the own time of a name is unknown where it ran on other threads alone") {
	ScopeWindows windows(2);
	windows.watch(1);
	CHECK(std::isnan(windows.mean_own_ms(1))); // nothing recorded yet
	CHECK(std::isnan(windows.mean_own_ms(2))); // not watched
	ScopeSpan span;
	span.id = 1;
	span.end_usec = 4'000;

	ScopeTotals frame;
	windows.push(frame);
	CHECK(windows.mean_own_ms(1) == 0.0); // it did not run at all
	frame.add(span); // a worker's
	windows.push(frame);
	CHECK(windows.mean_ms(1) == doctest::Approx(2.0));
	CHECK(std::isnan(windows.mean_own_ms(1)));

	frame.add(span);
	frame.add_own(1, 1'000); // the main thread's
	windows.push(frame);
	CHECK(windows.mean_ms(1) == doctest::Approx(6.0));
	CHECK(windows.mean_own_ms(1) == doctest::Approx(0.5)); // of the two frames
	frame.clear();
	frame.add(span);
	windows.push(frame);
	windows.push(frame); // the main thread's call leaves the window
	CHECK(std::isnan(windows.mean_own_ms(1)));
	windows.clear();
	CHECK(std::isnan(windows.mean_own_ms(1)));
}
