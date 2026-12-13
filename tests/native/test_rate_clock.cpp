// Pins RateClock, the schedule of a fixed-rate task. The regressions each catches: a first call that is not due, a due
// a frame early or late at the exact interval, a schedule that drifts by the lateness of each frame, a pause that
// replays every missed interval as a burst of dues, a reset that does not make the next call due, and a new interval
// that does not take effect.
#include <doctest/doctest.h>

#include <cstdint>

#include "core/logic/rate_clock.h"

using gubbins::logic::RateClock;

TEST_CASE("the first call is due, then once each interval exactly") {
	RateClock clock(100'000);
	CHECK(clock.interval() == 100'000);
	CHECK(clock.due(5'000));
	CHECK_FALSE(clock.due(5'000));
	CHECK_FALSE(clock.due(104'999));
	CHECK(clock.due(105'000));
	CHECK_FALSE(clock.due(105'001));
	CHECK_FALSE(clock.due(204'999));
	CHECK(clock.due(205'000));
}

TEST_CASE("frames that miss the schedule do not make it drift") {
	// Frames every 30 ms against a 100 ms interval: each due is answered up to 20 ms late. Kept to the schedule, ten
	// seconds give exactly 100 dues; a clock that rescheduled from each answer would give about 84.
	RateClock clock(100'000);
	std::int64_t dues = 0;
	for (std::int64_t now = 0; now < 10'000'000; now += 30'000) {
		if (clock.due(now)) {
			++dues;
		}
	}
	CHECK(dues == 100);
}

TEST_CASE("jitter keeps the schedule on whole intervals") {
	RateClock clock(100'000);
	REQUIRE(clock.due(0));
	CHECK(clock.due(160'000)); // 60 ms late
	// A drifting clock would next be due at 260 ms; this one is due at 200 ms.
	CHECK(clock.due(200'000));
	CHECK_FALSE(clock.due(299'999));
	CHECK(clock.due(300'000));
}

TEST_CASE("a pause gives one due, not a burst, and starts the schedule afresh") {
	RateClock clock(100'000);
	REQUIRE(clock.due(0));
	CHECK(clock.due(5'000'000));
	CHECK_FALSE(clock.due(5'000'001));
	CHECK_FALSE(clock.due(5'099'999));
	CHECK(clock.due(5'100'000));
}

TEST_CASE("a frame just under two intervals late is caught up once, not twice") {
	RateClock clock(100'000);
	REQUIRE(clock.due(0));
	CHECK(clock.due(199'999)); // the 100 ms due, answered late
	CHECK_FALSE(clock.due(199'999));
	CHECK(clock.due(200'000));
}

TEST_CASE("reset makes the next call due and a new interval takes effect") {
	RateClock clock(100'000);
	REQUIRE(clock.due(0));
	CHECK_FALSE(clock.due(50'000));
	clock.reset();
	CHECK(clock.due(50'000));
	CHECK_FALSE(clock.due(60'000));
	clock.set_interval(20'000);
	CHECK(clock.interval() == 20'000);
	CHECK(clock.due(70'000));
	CHECK_FALSE(clock.due(89'999));
	CHECK(clock.due(90'000));
	clock.set_interval(-5);
	CHECK(clock.interval() == 0);
	CHECK(clock.due(90'000));
	CHECK(clock.due(90'000));
}
