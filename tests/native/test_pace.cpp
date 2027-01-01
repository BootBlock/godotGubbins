// Pins what counts as a held pace. The regressions each catches: a frame that only the cap holds shown as over its
// budget, also as the work that holds the wait; scripts past their budget excused because the draw waits; a real slow frame excused because the mean is held; and a cap that excuses a game too slow to reach it.
#include <doctest/doctest.h>

#include <limits>

#include "core/logic/pace.h"

using gubbins::logic::Band;
using gubbins::logic::band_of_work;
using gubbins::logic::Pace;

TEST_CASE("a frame held by the cap may be all wait, and a longer one may not") {
	const Pace held{ .mean_frame_ms = 16.75, .cap_ms = 16.67 };
	CHECK(held.held());
	CHECK(held.may_be_wait(17.4));
	CHECK_FALSE(held.may_be_wait(17.6));
}

TEST_CASE("a cap excuses no game that is too slow to reach it") {
	const Pace slow{ .mean_frame_ms = 22.0, .cap_ms = 16.67 };
	CHECK_FALSE(slow.held());
	CHECK_FALSE(slow.may_be_wait(10.0));
}

TEST_CASE("nothing holds an uncapped game, or one that is not measured") {
	CHECK_FALSE(Pace{ .mean_frame_ms = 4.0 }.held());
	CHECK_FALSE(Pace{ .mean_frame_ms = std::numeric_limits<double>::quiet_NaN(), .cap_ms = 16.67 }.held());
}

TEST_CASE("work that holds the wait for the screen is judged by the scripts in it") {
	const Pace screen{ .mean_frame_ms = 16.7, .cap_ms = 16.67, .waits_in_draw = true };
	// The draw waited: what it worked is not known, so nothing is red and nothing is praised.
	CHECK(band_of_work(17.3, 1.0, 16.67, 0.85, screen) == Band::NONE);
	CHECK(band_of_work(16.0, 14.0, 12.0, 0.85, screen) == Band::BAD);
	CHECK(band_of_work(16.0, 11.0, 12.0, 0.85, screen) == Band::WARNING);
	// Longer than the cap, so the draw did not only wait.
	CHECK(band_of_work(25.0, 1.0, 16.67, 0.85, screen) == Band::BAD);
}

TEST_CASE("the wait for a frame cap is in no work, so the work is judged as it is") {
	const Pace capped{ .mean_frame_ms = 33.4, .cap_ms = 33.33 };
	CHECK(band_of_work(31.0, 1.0, 16.67, 0.85, capped) == Band::BAD);
	CHECK(band_of_work(5.0, 1.0, 16.67, 0.85, capped) == Band::GOOD);
}
