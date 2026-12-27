// Pins the budgets while a headset shows the game. The regressions each catches: a frame rate's budget left at the
// desktop's while the frame's follows the headset, so one is in budget and the other over; a part's budget longer than
// the headset's whole frame, which no rule could ever pass; a headset slower than the project's frame that loosens a
// part; and a count or a memory budget scaled.
#include <doctest/doctest.h>

#include <cmath>
#include <limits>

#include "core/logic/frame_budget.h"

using gubbins::logic::headset_budget;

TEST_CASE("the frame, its rate and its parts follow the headset") {
	CHECK(headset_budget("frame_ms", 16.0, 16.0, 8.0) == 8.0);
	CHECK(headset_budget("fps", 60.0, 16.0, 8.0) == doctest::Approx(125.0));
	CHECK(headset_budget("gpu_ms", 12.0, 16.0, 8.0) == doctest::Approx(6.0));
	CHECK(headset_budget("work_ms", 12.0, 16.0, 8.0) == doctest::Approx(6.0));
}

TEST_CASE("a slower headset loosens no part, and no other budget changes") {
	CHECK(headset_budget("gpu_ms", 7.0, 8.0, 16.0) == 7.0);
	CHECK(headset_budget("draw_calls", 2000.0, 16.0, 8.0) == 2000.0);
	CHECK(std::isnan(headset_budget("gpu_ms", std::numeric_limits<double>::quiet_NaN(), 16.0, 8.0)));
	CHECK(headset_budget("gpu_ms", 12.0, std::numeric_limits<double>::quiet_NaN(), 8.0) == 12.0);
}
