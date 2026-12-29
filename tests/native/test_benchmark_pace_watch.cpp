// Pins when the time of a frame is a pause. The regressions each catches: a run with no window that reads as slow, a heavy
// frame taken for a pause, a vertical sync whose wait counts as work, a driver that forces it, and a game that takes about
// as long as the screen's refresh called held.
#include <doctest/doctest.h>

#include "modules/benchmark/logic/pace_watch.h"

using gubbins::benchmark::PaceWatch;

namespace {

constexpr PaceWatch::Holds ENGINE{ 6.9, 0.0, false };
constexpr PaceWatch::Holds SCREEN{ 0.0, 16.67, false };
constexpr PaceWatch::Holds SYNCED{ 0.0, 16.67, true };

PaceWatch watched(int frames, double frame_ms, double work_ms, const PaceWatch::Holds &holds, int others = 0, double other_ms = 0.0) {
	PaceWatch watch;
	for (int frame = 0; frame < frames; ++frame) {
		watch.take(frame_ms, work_ms, holds);
	}
	for (int frame = 0; frame < others; ++frame) {
		watch.take(other_ms, work_ms, holds);
	}
	return watch;
}

} // namespace

TEST_CASE("the engine's hold makes a pause of a light frame only, and leaves its work") {
	CHECK(watched(10, 6.9, 0.4, ENGINE).frame_held());
	CHECK_FALSE(watched(10, 6.9, 0.4, ENGINE).work_held());
	CHECK_FALSE(watched(10, 9.0, 8.8, ENGINE).frame_held());
	// A fixed step has no hold, though the window cannot draw.
	CHECK_FALSE(watched(10, 0.5, 0.4, ENGINE).frame_held());
	CHECK_FALSE(watched(5, 6.9, 0.4, ENGINE, 5, 0.5).frame_held());
	CHECK_FALSE(PaceWatch().frame_held());
}

TEST_CASE("the vertical sync holds the work too, whatever the frame took") {
	CHECK(watched(10, 16.7, 16.2, SYNCED).work_held());
	CHECK(watched(10, 16.7, 16.2, SYNCED).frame_held());
	CHECK(watched(10, 33.4, 32.9, SYNCED).work_held());
}

TEST_CASE("frames on the screen's refresh are held though the sync is off, and frames near it are not") {
	// The wait is in the draw, so the work is as long as the frame. Each frame is a little early or late.
	CHECK(watched(10, 16.17, 16.0, SCREEN, 10, 17.17).work_held());
	CHECK_FALSE(watched(10, 16.4, 16.0, SCREEN, 10, 17.2).work_held());
	CHECK_FALSE(watched(8, 16.67, 16.0, SCREEN, 2, 12.0).work_held());
	CHECK_FALSE(watched(10, 12.0, 11.0, SCREEN).frame_held());
	CHECK_FALSE(watched(10, 16.67, 16.0, {}).frame_held());
	// A frame cap of the game at the rate of the screen: it waits outside the work.
	CHECK(watched(10, 16.67, 2.0, { 16.67, 16.67, false }).frame_held());
	CHECK_FALSE(watched(10, 16.67, 2.0, { 16.67, 16.67, false }).work_held());
}
