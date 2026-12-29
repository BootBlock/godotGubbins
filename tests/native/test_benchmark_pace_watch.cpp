// Pins when the time of a frame is a pause. The regressions each catches: a run with no window that reads as slow, a heavy
// frame taken for a pause, a driver that forces the vertical sync, and a game that waits for the graphics card called held.
#include <doctest/doctest.h>

#include "modules/benchmark/logic/pace_watch.h"

using gubbins::benchmark::PaceWatch;

namespace {

constexpr PaceWatch::Holds ENGINE{ 6.9, 0.0 };
constexpr PaceWatch::Holds SCREEN{ 0.0, 16.67 };

bool paced(int frames, double frame_ms, double work_ms, const PaceWatch::Holds &holds, int others = 0, double other_ms = 0.0) {
	PaceWatch watch;
	for (int frame = 0; frame < frames; ++frame) {
		watch.take(frame_ms, work_ms, holds);
	}
	for (int frame = 0; frame < others; ++frame) {
		watch.take(other_ms, work_ms, holds);
	}
	return watch.paced();
}

} // namespace

TEST_CASE("the engine's hold makes a pause of a light frame only") {
	CHECK(paced(10, 6.9, 0.4, ENGINE));
	CHECK_FALSE(paced(10, 9.0, 8.8, ENGINE));
	// A fixed step has no hold, though the window cannot draw.
	CHECK_FALSE(paced(10, 0.5, 0.4, ENGINE));
	CHECK_FALSE(paced(5, 6.9, 0.4, ENGINE, 5, 0.5));
	CHECK_FALSE(PaceWatch().paced());
}

TEST_CASE("frames on the screen's refresh are held, and frames of the graphics card are not") {
	CHECK(paced(10, 16.7, 2.0, SCREEN));
	CHECK_FALSE(paced(8, 16.7, 2.0, SCREEN, 2, 12.0));
	CHECK_FALSE(paced(10, 16.7, 16.0, SCREEN));
	CHECK_FALSE(paced(10, 12.0, 2.0, SCREEN));
	CHECK_FALSE(paced(10, 16.7, 2.0, {}));
}
