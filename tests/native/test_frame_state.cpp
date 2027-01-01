// Pins the one rule for the state of the frame, and how an agent reads it. The regressions each catches: a mean frame past its
// budget told as close to it, a game that its cap holds told as over budget, a hitch that nobody is told of, and a game
// without a budget told as on time.
#include <doctest/doctest.h>

#include <limits>

#include "core/logic/frame_state.h"
#include "modules/remote/logic/frame_text.h"

using namespace gubbins::logic;

namespace {

constexpr double NONE = std::numeric_limits<double>::quiet_NaN();
constexpr double BUDGET = 16.67;
constexpr double SHARE = 0.85;

FrameState state_of(const FrameTimes &times, double cap_ms = 0.0, double budget_ms = BUDGET) {
	return frame_state(times, { .mean_frame_ms = times.mean_ms, .cap_ms = cap_ms }, budget_ms, SHARE);
}

/// The same for a game that waits for the screen in its draw.
FrameState synchronised(const FrameTimes &times) {
	return frame_state(times, { .mean_frame_ms = times.mean_ms, .cap_ms = BUDGET, .waits_in_draw = true }, BUDGET, SHARE);
}

} // namespace

TEST_CASE("a mean frame past its budget is over it, however little") {
	CHECK(state_of({ 16.68, 16.9, 5.0 }) == FrameState::OVER);
	CHECK(state_of({ 17.18, 30.0, 16.0 }) == FrameState::OVER);
	// Too slow to reach its cap.
	CHECK(state_of({ 22.0, 25.0, 20.0 }, 16.67) == FrameState::OVER);
}

TEST_CASE("the wait for a cap is never over budget") {
	CHECK(state_of({ 17.18, 17.4, 5.0 }, 16.67) == FrameState::HELD);
	CHECK(state_of({ 33.4, 34.0, 5.0 }, 33.33) == FrameState::HELD);
	CHECK(state_of({ 33.4, 34.0, 5.0 }, 33.33, NONE) == FrameState::HELD);
	// The work of a held frame can hold the wait for the screen, so it says nothing of the room.
	CHECK(synchronised({ 16.7, 16.9, 16.5, 3.0 }) == FrameState::HELD);
	// A frame that misses a fast cap is still on time where the budget allows it.
	CHECK(state_of({ 7.0, 12.0, 5.0 }, 6.94) == FrameState::HELD);
}

TEST_CASE("a cap hides no work that fills the budget") {
	// A cap of 30 FPS over a budget for 60.
	CHECK(state_of({ 33.4, 34.0, 31.0 }, 33.33) == FrameState::OVER);
	CHECK(state_of({ 16.7, 16.9, 16.5 }, 16.67) == FrameState::TIGHT);
	CHECK(synchronised({ 16.7, 16.9, 16.5, 15.0 }) == FrameState::TIGHT);
	CHECK(state_of({ 33.4, 34.0, 31.0 }, 33.33, NONE) == FrameState::HELD);
}

TEST_CASE("slow frames among good ones are uneven, held or not") {
	CHECK(state_of({ 10.0, 16.68, 5.0 }) == FrameState::UNEVEN);
	CHECK(state_of({ 16.7, 30.0, 5.0 }, 16.67) == FrameState::UNEVEN);
	CHECK(state_of({ 33.4, 50.0, 5.0 }, 33.33) == FrameState::UNEVEN);
}

TEST_CASE("little time is left from the warning share on, by the frame or by the work in it") {
	CHECK(state_of({ 14.0, 15.0, 5.0 }) == FrameState::ON_TIME);
	CHECK(state_of({ 14.5, 15.0, 5.0 }) == FrameState::TIGHT);
	CHECK(state_of({ 14.0, 15.0, 14.5 }) == FrameState::TIGHT);
}

TEST_CASE("without a frame or a budget, nothing is judged") {
	CHECK(state_of({ NONE, NONE, NONE }) == FrameState::MEASURING);
	CHECK(state_of({ NONE, NONE, NONE }, 16.67) == FrameState::MEASURING);
	CHECK(state_of({ 40.0, 90.0, 30.0 }, 0.0, NONE) == FrameState::NO_BUDGET);
}

TEST_CASE("only a frame over its budget is red") {
	CHECK(band_of(FrameState::OVER) == Band::BAD);
	CHECK(band_of(FrameState::UNEVEN) == Band::WARNING);
	CHECK(band_of(FrameState::HELD) == Band::GOOD);
	CHECK(band_of(FrameState::NO_BUDGET) == Band::NONE);
}

TEST_CASE("an agent reads the state with the times that it was judged by") {
	using gubbins::remote::frame_text;
	FrameReading frame{ FrameState::OVER, { 17.18, 24.0, 16.46 }, BUDGET, { .mean_frame_ms = 17.18 } };
	CHECK(frame_text(frame, "VSync") == "\nState of the frame: Over budget. Mean 17.18 ms, slowest 1 % 24.00 ms, work 16.46 ms, budget 16.67 ms.");
	frame.state = FrameState::HELD;
	frame.pace.cap_ms = 16.67;
	CHECK(frame_text(frame, "VSync") == "\nState of the frame: Held by a cap. Mean 17.18 ms, slowest 1 % 24.00 ms, work 16.46 ms, budget 16.67 ms. Held by VSync at 60 FPS.");
	frame = { FrameState::NO_BUDGET, { 5.0, 6.0, 4.0 }, NONE, { .mean_frame_ms = 5.0 } };
	CHECK(frame_text(frame, "") == "\nState of the frame: No budget. Mean 5.00 ms, slowest 1 % 6.00 ms, work 4.00 ms.");
	CHECK(frame_text({}, "") == "\nState of the frame: Measuring.");
}
