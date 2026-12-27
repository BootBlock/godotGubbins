// Pins which frames a benchmark's run measures. The regressions each catches: a frame drawn while a headset is not in use
// counted for the run or its warm-up, a run that waits for ever for such a headset, and cost scopes refused for spans that
// no measured frame dropped, or trusted although one did.
#include <doctest/doctest.h>

#include "modules/benchmark/logic/frame_gate.h"

using gubbins::benchmark::FrameGate;
using gubbins::logic::UnusedLimit;
using Frame = FrameGate::Frame;

TEST_CASE("a frame drawn with the headset not in use counts neither for a run nor for its warm-up") {
	FrameGate gate(2);
	CHECK(gate.take(true, 0, 0) == Frame::WARM_UP);
	CHECK(gate.take(false, 1, 0) == Frame::LEFT_OUT);
	CHECK(gate.warming_up());
	CHECK(gate.take(true, 2, 0) == Frame::WARM_UP);
	CHECK_FALSE(gate.warming_up());
	CHECK(gate.take(false, 3, 0) == Frame::LEFT_OUT);
	CHECK(gate.take(true, 4, 0) == Frame::MEASURED);
}

TEST_CASE("a run gives up a headset that stays unused, in the warm-up too") {
	FrameGate gate(1);
	CHECK(gate.take(false, 0, 0) == Frame::LEFT_OUT);
	CHECK(gate.take(false, UnusedLimit::LIMIT_USEC - 1, 0) == Frame::LEFT_OUT);
	CHECK(gate.take(false, UnusedLimit::LIMIT_USEC, 0) == Frame::GIVE_UP);
}

TEST_CASE("only the spans that a measured frame dropped are lost to a run") {
	FrameGate gate(1, 5);
	CHECK(gate.take(true, 0, 9) == Frame::WARM_UP);
	CHECK(gate.take(true, 1, 9) == Frame::MEASURED);
	CHECK(gate.take(false, 2, 12) == Frame::LEFT_OUT);
	CHECK(gate.take(true, 3, 12) == Frame::MEASURED);
	CHECK_FALSE(gate.spans_lost());
	CHECK(gate.take(true, 4, 13) == Frame::MEASURED);
	CHECK(gate.take(true, 5, 13) == Frame::MEASURED);
	CHECK(gate.spans_lost());
}
