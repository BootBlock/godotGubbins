// Pins the pace that the time of a measurement is estimated from. The regression it catches: a stall of a compilation, or
// the frames from before the measurement, taken for the pace, which ends a measurement that would have fitted.
#include <doctest/doctest.h>

#include <cstdint>

#include "core/logic/turn_pace.h"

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
	CHECK(pace.frame_s() == 0.0);
	play(pace, now_usec, 1, 400'000);
	play(pace, now_usec, 10, 4'000);
	pace.on_turn_end();
	CHECK(pace.frame_s() == doctest::Approx(0.004));
	play(pace, now_usec, 1, 900'000);
	play(pace, now_usec, 10, 6'000);
	pace.on_turn_end();
	CHECK(pace.frame_s() == doctest::Approx(0.005));
}

TEST_CASE("a turn without enough frames gives no pace") {
	TurnPace pace;
	std::int64_t now_usec = 0;
	play(pace, now_usec, 10, 4'000);
	pace.on_turn_end();
	CHECK(pace.frame_s() == 0.0);
}
