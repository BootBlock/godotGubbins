// Pins MeasuringWindow, which says when a measurement has seen enough. The regressions each catches: a window that one
// long frame completes before anything was recorded, a window that its frames alone complete, and a window opened again
// that keeps the frames of the one before.
#include <doctest/doctest.h>

#include "modules/advisor/logic/measuring_window.h"

using gubbins::advisor::MeasuringWindow;

TEST_CASE("frames shorter than the window complete it by its time") {
	MeasuringWindow window;
	window.open(1'000, 100'000, 3);
	for (int frame = 1; frame <= 9; ++frame) {
		CHECK_FALSE(window.frame(1'000 + frame * 10'000));
	}
	CHECK_FALSE(window.frame(100'999));
	CHECK(window.frame(101'000));
}

TEST_CASE("one frame longer than the window does not complete it") {
	MeasuringWindow window;
	window.open(0, 100'000, 3);
	CHECK_FALSE(window.frame(2'000'000));
	CHECK_FALSE(window.frame(2'010'000));
	CHECK(window.frame(2'020'000));
}

TEST_CASE("a window opened again counts its own frames") {
	MeasuringWindow window;
	window.open(0, 10, 2);
	CHECK_FALSE(window.frame(100));
	CHECK(window.frame(200));
	window.open(200, 10, 2);
	CHECK_FALSE(window.frame(300));
	CHECK(window.frame(400));
}
