// Pins how many samples a graph holds back to scroll into between its draws. The regressions each catches: a lag
// that never comes down after a burst of frames (the newest sample then drawn seconds late for the rest of the run);
// a lag that comes down within a window still taking long spans (the graph then stalls before each draw); a lag past
// its most; and a graph that steps once a draw (reduced motion) still holding samples back.
#include <doctest/doctest.h>

#include "core/draw/graph_lag.h"

using gubbins::draw::GraphLag;

namespace {

constexpr std::int64_t MOST = 150;

void draws(GraphLag &lag, std::int64_t between, std::int32_t count) {
	for (std::int32_t draw = 0; draw < count; ++draw) {
		lag.drawn(between, true);
	}
}

} // namespace

TEST_CASE("a graph's lag grows at once to the longest span between two draws, plus a quarter") {
	GraphLag lag(MOST);
	CHECK(lag.drawn(0, true) == 0);
	CHECK(lag.drawn(15, true) == 15 + 3 + 1);
	CHECK(lag.drawn(40, true) == 40 + 10 + 1);
	CHECK(lag.drawn(15, true) == 40 + 10 + 1);
}

TEST_CASE("a graph's lag stops at its most") {
	GraphLag lag(MOST);
	CHECK(lag.drawn(1000, true) == MOST);
}

TEST_CASE("after a burst of frames a graph's lag comes down within two windows of draws") {
	GraphLag lag(MOST);
	draws(lag, 15, GraphLag::WINDOW_DRAWS);
	lag.drawn(400, true);
	CHECK(lag.lag() == MOST);
	draws(lag, 15, 2 * GraphLag::WINDOW_DRAWS);
	CHECK(lag.lag() == lag.need(15));
}

TEST_CASE("a graph's lag does not come down while its window still takes long spans") {
	GraphLag lag(MOST);
	draws(lag, 60, 3 * GraphLag::WINDOW_DRAWS);
	CHECK(lag.lag() == lag.need(60));
}

TEST_CASE("a graph that steps once a draw holds nothing back") {
	GraphLag lag(MOST);
	draws(lag, 40, 3);
	CHECK(lag.drawn(40, false) == 0);
	CHECK(lag.lag() == 0);
	CHECK(lag.drawn(40, true) == lag.need(40));
}
