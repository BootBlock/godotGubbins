// Pins how long a run waits for a headset that nobody uses. The regressions each catches: a run that never ends because
// the headset stays off the head, and one that a short look at a dashboard ends, or several added up.
#include <doctest/doctest.h>

#include "core/logic/unused_limit.h"

using gubbins::logic::UnusedLimit;

TEST_CASE("a run gives up a headset only once it was unused for the whole limit without a break") {
	constexpr auto LIMIT = UnusedLimit::LIMIT_USEC;
	UnusedLimit limit;
	CHECK_FALSE(limit.reached(true, 0));
	CHECK_FALSE(limit.reached(false, 1'000));
	CHECK_FALSE(limit.reached(false, LIMIT - 1));
	CHECK_FALSE(limit.reached(true, LIMIT));
	CHECK_FALSE(limit.reached(false, LIMIT + 10));
	CHECK_FALSE(limit.reached(false, 2 * LIMIT + 9));
	CHECK(limit.reached(false, 2 * LIMIT + 10));
}
