// Pins what counts as a held pace. The regressions each catches: a frame that only the cap holds shown as over its
// budget; a real slow frame excused because the mean is held; and a cap that excuses a game too slow to reach it.
#include <doctest/doctest.h>

#include <limits>

#include "core/logic/pace.h"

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
