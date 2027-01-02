// Pins how the refresh rate of the screen is kept. The regressions each catches: the system asked for it more often than it is
// needed, a caller that waits for the system at a beat, an old rate given after a pause, a rate from before a row taken for
// one after it, and an old reading that comes late and replaces a newer one.
#include <doctest/doctest.h>

#include <cstdint>

#include "core/logic/kept_screen_rate.h"
#include "fake_rate_reader.h"

using Rate = gubbins::logic::KeptScreenRate<FakeRateReader>;

namespace {

constexpr std::int64_t BEGIN = 7'000'000;
constexpr std::int64_t INTERVAL = Rate::INTERVAL_USEC;

} // namespace

TEST_CASE("the rate of the screen is asked for once an interval, and nobody waits for it") {
	FakeScreen screen{ .hz = 144.0, .now_usec = BEGIN };
	Rate rate(screen);
	CHECK(rate.hz(BEGIN) == 144.0);
	CHECK(screen.read_at_once == 1);
	screen.hz = 30.0;
	CHECK(rate.hz(BEGIN + INTERVAL - 1) == 144.0);
	CHECK(screen.asked == 0);
	screen.now_usec = BEGIN + INTERVAL;
	CHECK(rate.hz(screen.now_usec) == 144.0);
	CHECK(screen.asked == 1);
	screen.answer();
	CHECK(rate.hz(screen.now_usec + 1) == 30.0);
	CHECK(screen.asked == 1);
	CHECK(screen.read_at_once == 1);
}

TEST_CASE("after a pause the rate of the screen is read at once") {
	FakeScreen screen{ .hz = 144.0, .now_usec = BEGIN };
	Rate rate(screen);
	rate.hz(BEGIN);
	screen.hz = 60.0;
	screen.now_usec = BEGIN + Rate::PAUSE_USEC + 1;
	CHECK(rate.hz(screen.now_usec) == 60.0);
}

TEST_CASE("nobody waits for a system that takes long to answer") {
	FakeScreen screen{ .hz = 144.0, .now_usec = BEGIN };
	Rate rate(screen);
	for (; screen.now_usec < BEGIN + 3 * Rate::PAUSE_USEC; screen.now_usec += INTERVAL) {
		CHECK(rate.hz(screen.now_usec) == 144.0);
	}
	CHECK(screen.asked == 1);
	CHECK(screen.read_at_once == 1);
}

TEST_CASE("a reading that was on its way for longer than a newer one is of no use") {
	FakeScreen screen{ .hz = 144.0, .now_usec = BEGIN };
	Rate rate(screen);
	rate.hz(BEGIN);
	screen.now_usec += INTERVAL;
	rate.hz(screen.now_usec);
	screen.hz = 60.0;
	screen.now_usec += Rate::PAUSE_USEC + 1;
	CHECK(rate.hz(screen.now_usec) == 60.0);
	screen.answer();
	CHECK(rate.hz(screen.now_usec + 1) == 60.0);
}

TEST_CASE("only a reading that began after a moment tells of it") {
	FakeScreen screen{ .hz = 144.0, .now_usec = BEGIN };
	Rate rate(screen);
	rate.hz(BEGIN);
	CHECK(rate.is_known_since(BEGIN, BEGIN));
	screen.now_usec = BEGIN + INTERVAL;
	rate.hz(screen.now_usec);
	// The reading on its way is from before the row, so another one comes after it.
	screen.hz = 30.0;
	const std::int64_t row_usec = screen.now_usec + 1000;
	screen.now_usec = row_usec;
	CHECK_FALSE(rate.is_known_since(row_usec, row_usec));
	screen.answer();
	CHECK_FALSE(rate.is_known_since(row_usec, row_usec));
	CHECK(rate.hz(row_usec) == 144.0);
	CHECK(screen.asked == 2);
	screen.answer();
	CHECK(rate.is_known_since(row_usec, row_usec));
	CHECK(rate.hz(row_usec) == 30.0);
}
