// Pins which presses of the person are one event. The regressions each catches: two quick presses that give two events, and
// presses that stay one event although time passed between them.
#include <cstdint>

#include <doctest/doctest.h>

#include "modules/remote/logic/mark_run.h"

using namespace gubbins::remote;

TEST_CASE("a press within a second of the last one is of the same event") {
	constexpr std::int64_t START = 5'000'000;
	constexpr std::int64_t SHORT = MarkRun::SAME_USEC * 9 / 10;
	MarkRun run;
	CHECK(run.press(START) == 0);
	run.begin(7);
	// It counts from the last press and not from the first.
	CHECK(run.press(START + SHORT) == 7);
	CHECK(run.press(START + SHORT * 2) == 7);
	CHECK(run.press(START + SHORT * 2 + MarkRun::SAME_USEC) == 0);
	run.begin(8);
	CHECK(run.press(START + SHORT * 3 + MarkRun::SAME_USEC) == 8);
}

TEST_CASE("after a press that was not kept the next one is a new event") {
	MarkRun run;
	CHECK(run.press(1) == 0);
	run.begin(0);
	CHECK(run.press(2) == 0);
}
