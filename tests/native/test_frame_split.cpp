// Pins FrameSplit, the split of each frame into its parts. The regressions each catches: a frame timed from the wrong
// marks (so its parts do not add up to its work), physics timed from a later step than the first, a part carried over
// from the frame before, and a frame closed before a whole turn was seen.
#include <doctest/doctest.h>

#include "core/logic/frame_split.h"

using gubbins::logic::FrameSplit;
using Mark = gubbins::logic::FrameSplit::Mark;

TEST_CASE("a frame runs from one process mark to the next, with its physics, process and draw") {
	FrameSplit split;
	CHECK_FALSE(split.mark(Mark::PROCESS, 1'000)); // the first process mark opens a frame and closes none
	split.mark(Mark::PRE_DRAW, 3'000);
	split.mark(Mark::POST_DRAW, 4'500);
	split.mark(Mark::PHYSICS, 6'000);
	split.mark(Mark::PHYSICS, 6'800); // a second physics step in the same turn
	REQUIRE(split.mark(Mark::PROCESS, 8'000));
	const auto &frame = split.last();
	CHECK(frame.frame_ms == doctest::Approx(7.0));
	CHECK(frame.process_ms == doctest::Approx(2.0));
	CHECK(frame.draw_ms == doctest::Approx(1.5));
	CHECK(frame.physics_ms == doctest::Approx(2.0)); // from the first physics mark
	CHECK(frame.work_ms == doctest::Approx(5.5));
}

TEST_CASE("a part missing from a turn reads 0, never the frame before's") {
	FrameSplit split;
	split.mark(Mark::PROCESS, 0);
	split.mark(Mark::PHYSICS, 500);
	split.mark(Mark::PRE_DRAW, 1'000);
	split.mark(Mark::POST_DRAW, 2'000);
	REQUIRE(split.mark(Mark::PROCESS, 3'000));
	REQUIRE(split.mark(Mark::PROCESS, 4'000)); // a turn with no physics and no draw
	const auto &frame = split.last();
	CHECK(frame.frame_ms == doctest::Approx(1.0));
	CHECK(frame.physics_ms == 0.0);
	CHECK(frame.process_ms == 0.0);
	CHECK(frame.draw_ms == 0.0);
	CHECK(frame.work_ms == 0.0);
}

// Without this, each script of a headless game seems to take no time.
TEST_CASE("the turn's end ends the process part of a turn that draws nothing") {
	FrameSplit split;
	split.mark(Mark::TURN_END, 100); // before the first process mark: no part to end
	split.mark(Mark::PROCESS, 1'000);
	split.mark(Mark::TURN_END, 3'500);
	split.mark(Mark::PHYSICS, 6'000);
	REQUIRE(split.mark(Mark::PROCESS, 7'000));
	CHECK(split.last().process_ms == doctest::Approx(2.5));
	CHECK(split.last().draw_ms == 0.0);
	CHECK(split.last().work_ms == doctest::Approx(3.5)); // the wait between the turns is no work
	// A drawn turn ends its process part at the draw, and its end changes nothing.
	split.mark(Mark::PRE_DRAW, 8'000);
	split.mark(Mark::POST_DRAW, 9'000);
	split.mark(Mark::TURN_END, 9'500);
	REQUIRE(split.mark(Mark::PROCESS, 10'000));
	CHECK(split.last().process_ms == doctest::Approx(1.0));
	CHECK(split.last().draw_ms == doctest::Approx(1.0));
}

TEST_CASE("a reset forgets the frame in flight") {
	FrameSplit split;
	split.mark(Mark::PROCESS, 0);
	split.reset();
	CHECK_FALSE(split.mark(Mark::PROCESS, 10'000)); // opens afresh, not a 10 ms frame
	CHECK(split.last().frame_ms == 0.0);
}

// The marks a capture and a trace place a frame's parts by: a mark taken from the wrong part, or carried over from the
// frame before, puts a part at the wrong time in an exported trace.
TEST_CASE("a closed frame's marks place its parts in time") {
	FrameSplit split;
	split.mark(Mark::PROCESS, 1'000);
	split.mark(Mark::PRE_DRAW, 3'000);
	split.mark(Mark::POST_DRAW, 4'500);
	split.mark(Mark::PHYSICS, 6'000);
	split.mark(Mark::PHYSICS, 6'800);
	REQUIRE(split.mark(Mark::PROCESS, 8'000));
	const auto &marks = split.last_marks();
	CHECK(marks.start_usec == 1'000);
	CHECK(marks.end_usec == 8'000);
	CHECK(marks.draw_start_usec == 3'000);
	CHECK(marks.draw_end_usec == 4'500);
	CHECK(marks.physics_start_usec == 6'000);

	REQUIRE(split.mark(Mark::PROCESS, 9'000)); // a turn with no physics and no draw
	const auto &bare = split.last_marks();
	CHECK(bare.start_usec == 8'000);
	CHECK(bare.end_usec == 9'000);
	CHECK(bare.draw_start_usec == -1);
	CHECK(bare.draw_end_usec == -1);
	CHECK(bare.physics_start_usec == -1);
}
