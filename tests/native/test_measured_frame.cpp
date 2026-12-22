// Pins which frames measure the game. The regressions each catches: the last frame drawn with the headset off the head
// taken for the first one with it on (a false hitch and a false worst frame at each return), and the frame in which the
// player takes it off counted.
#include <doctest/doctest.h>

#include "core/logic/measured_frame.h"

using gubbins::logic::MeasuredFrame;

TEST_CASE("a frame is a measure only where it opened and closed with the game in use") {
	MeasuredFrame frame;
	CHECK(frame.turn(true));
	CHECK_FALSE(frame.turn(false)); // the focus went during it
	CHECK_FALSE(frame.turn(false));
	CHECK_FALSE(frame.turn(true)); // it opened without the focus
	CHECK(frame.turn(true));
}
