// Pins the pace that the time of a measurement is estimated from. The regression it catches: a stall of a compilation, or
// the frames from before the measurement, taken for the pace, which ends a measurement that would have fitted, and a time that is
// told before any pace is known.
#include <doctest/doctest.h>

#include <array>
#include <cstdint>

#include "core/logic/turn_meter.h"
#include "core/logic/turn_pace.h"

using gubbins::logic::TurnMeter;
using gubbins::logic::TurnPace;

namespace {

void play(TurnPace &pace, std::int64_t &now_usec, int frames, std::int64_t frame_usec) {
	for (int frame = 0; frame < frames; ++frame) {
		now_usec += frame_usec;
		pace.on_frame(now_usec);
	}
}

} // namespace

TEST_CASE("the pace is that of the last frames of each turn") {
	TurnPace pace;
	std::int64_t now_usec = 50'000'000;
	play(pace, now_usec, 120, 33'000);
	CHECK_FALSE(pace.frame_s().has_value());
	play(pace, now_usec, 1, 400'000);
	play(pace, now_usec, 10, 4'000);
	pace.on_turn_end();
	CHECK(pace.frame_s().value_or(0.0) == doctest::Approx(0.004));
	play(pace, now_usec, 1, 900'000);
	play(pace, now_usec, 10, 6'000);
	pace.on_turn_end();
	CHECK(pace.frame_s().value_or(0.0) == doctest::Approx(0.005));
}

TEST_CASE("a turn without enough frames gives no pace") {
	TurnPace pace;
	std::int64_t now_usec = 0;
	play(pace, now_usec, 10, 4'000);
	pace.on_turn_end();
	CHECK_FALSE(pace.frame_s().has_value());
}

TEST_CASE("without a pace no time is told, and with one the time of the frames") {
	TurnPace pace;
	std::int64_t now_usec = 0;
	// The engine counts 0 or 1 frames a second here, as the first second of a game is not over.
	play(pace, now_usec, 10, 20'000);
	CHECK_FALSE(pace.needed_s(470).has_value());
	pace.on_turn_end();
	CHECK_FALSE(pace.needed_s(470).has_value());
	play(pace, now_usec, 10, 20'000);
	pace.on_turn_end();
	CHECK(pace.needed_s(470) == 10);
	CHECK(pace.needed_s(0) == 0);
}

TEST_CASE("the pace is known as the shortest preparation ends, so that no measurement is refused for a guess") {
	TurnMeter::Plan plan;
	plan.settle_frames = { 1 };
	plan.figures = 1;
	TurnMeter meter(plan);
	TurnPace pace;
	std::int64_t now_usec = 0;
	const std::array<double, 1> figures{ 1.0 };
	while (meter.is_preparing()) {
		play(pace, now_usec, 1, 16'000);
		if (meter.on_frame(figures, 0)) {
			pace.on_turn_end();
		}
	}
	CHECK(pace.frame_s().value_or(0.0) == doctest::Approx(0.016));
}
