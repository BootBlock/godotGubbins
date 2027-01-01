// The state of the frame that the panel says in words. The regression it catches: a worse fact hidden by a better one.
#include <doctest/doctest.h>

#include "core/logic/frame_verdict.h"

using gubbins::logic::Band;
using gubbins::logic::frame_verdict;
using gubbins::logic::FrameVerdict;

TEST_CASE("nothing is said of a frame that nobody has timed") {
	CHECK(frame_verdict(false, Band::BAD, Band::BAD, Band::BAD) == FrameVerdict::MEASURING);
}

TEST_CASE("the worst news of the frame comes first") {
	CHECK(frame_verdict(true, Band::BAD, Band::BAD, Band::GOOD) == FrameVerdict::OVER);
	CHECK(frame_verdict(true, Band::NONE, Band::BAD, Band::BAD) == FrameVerdict::UNEVEN);
	CHECK(frame_verdict(true, Band::NONE, Band::GOOD, Band::BAD) == FrameVerdict::TIGHT);
	CHECK(frame_verdict(true, Band::WARNING, Band::GOOD, Band::GOOD) == FrameVerdict::TIGHT);
}

TEST_CASE("a frame that only its cap holds is on time") {
	CHECK(frame_verdict(true, Band::NONE, Band::NONE, Band::GOOD) == FrameVerdict::ON_TIME);
}
