// Pins HitchDetector, what judges a frame a hitch. The regressions each catches: a frame judged before the median has a
// full window (a spike at the recording's start taken against a median of a few frames); a frame judged by the factor
// alone (a slow game's frame twice its median flagged as a few milliseconds' jump), or by the floor alone (a fast
// game's frame of ten times a tiny median passed over while it stays under the floor), or against a median that
// already holds the frame itself (pinned on a window the frame would tip); and a restart that keeps the old frames'
// median.
#include <doctest/doctest.h>

#include "core/logic/run_stats.h"
#include "modules/capture/logic/hitch_detector.h"

using gubbins::capture::HitchDetector;
using gubbins::capture::HitchThresholds;
using gubbins::capture::is_hitch;
using gubbins::logic::FrameParts;

namespace {

FrameParts frame_of(double frame_ms, double work_ms = 0.0) {
	FrameParts parts;
	parts.frame_ms = frame_ms;
	parts.work_ms = work_ms;
	return parts;
}

/// Feeds `count` frames of `frame_ms`, answering whether any was judged a hitch.
bool feed(HitchDetector &detector, double frame_ms, std::size_t count) {
	bool any = false;
	for (std::size_t index = 0; index < count; ++index) {
		any = detector.judge(frame_of(frame_ms, frame_ms / 2.0)) || any;
	}
	return any;
}

} // namespace

TEST_CASE("a frame is a hitch only past both the factor and the floor") {
	const HitchThresholds thresholds;
	CHECK(is_hitch(25.1, 10.0, thresholds)); // 2.51 times, and 15.1 ms past the median
	CHECK_FALSE(is_hitch(24.9, 10.0, thresholds)); // past the floor, under the factor
	CHECK_FALSE(is_hitch(9.9, 2.0, thresholds)); // nearly five times, under the floor
	CHECK(is_hitch(10.1, 2.0, thresholds));
	CHECK_FALSE(is_hitch(25.0, 10.0, thresholds)); // exactly the factor is not past it
	const HitchThresholds strict{ 4.0, 20.0 };
	CHECK_FALSE(is_hitch(35.0, 10.0, strict));
	CHECK(is_hitch(41.0, 10.0, strict));
}

TEST_CASE("no frame is judged a hitch until the median has a full window") {
	HitchDetector detector{ HitchThresholds{} };
	CHECK_FALSE(feed(detector, 10.0, HitchDetector::WINDOW_FRAMES - 1));
	CHECK_FALSE(detector.warmed_up());
	CHECK_FALSE(detector.judge(frame_of(500.0))); // judged against 119 frames: still warming up
	CHECK(detector.warmed_up());
	HitchDetector warm{ HitchThresholds{} };
	CHECK_FALSE(feed(warm, 10.0, HitchDetector::WINDOW_FRAMES));
	CHECK(warm.judge(frame_of(500.0)));
}

TEST_CASE("a frame is judged against the median of the frames before it") {
	HitchDetector detector{ HitchThresholds{} };
	feed(detector, 10.0, HitchDetector::WINDOW_FRAMES);
	CHECK(detector.judge(frame_of(30.0, 12.0)));
	CHECK(detector.judged_frame_ms() == doctest::Approx(10.0));
	CHECK(detector.judged_work_ms() == doctest::Approx(5.0));
	// The hitch frame joined the window; one frame never moves the median of 120 past its histogram bin (0.05 ms).
	CHECK(detector.judge(frame_of(30.0)));
	CHECK(detector.judged_frame_ms() == doctest::Approx(10.0).epsilon(0.005));
	CHECK_FALSE(detector.judge(frame_of(10.0)));
}

TEST_CASE("a frame that would tip the median is judged against the median without it") {
	// The window balanced on the median's rank: the frames up to it short, those past it long, the oldest short. A
	// frame added before it is judged pushes the oldest short frame out and a long one in, so the median read would be a
	// long frame's.
	constexpr double SHORT_MS = 4.0;
	constexpr double LONG_MS = 10.0;
	const std::size_t rank = gubbins::logic::RunStats::rank_of(HitchDetector::WINDOW_FRAMES, 0.5);
	HitchDetector detector{ HitchThresholds{} };
	feed(detector, SHORT_MS, rank + 1);
	feed(detector, LONG_MS, HitchDetector::WINDOW_FRAMES - (rank + 1));
	REQUIRE(detector.warmed_up());
	// 19 ms: past 2.5 times and 8 ms over the short median, under 2.5 times the long one.
	CHECK(detector.judge(frame_of(19.0)));
	CHECK(detector.judged_frame_ms() == doctest::Approx(SHORT_MS).epsilon(0.02));
}

TEST_CASE("the median follows a slower pace, so frames at the new pace are not hitches") {
	HitchDetector detector{ HitchThresholds{} };
	feed(detector, 4.0, HitchDetector::WINDOW_FRAMES);
	CHECK(detector.judge(frame_of(40.0)));
	CHECK(feed(detector, 40.0, HitchDetector::WINDOW_FRAMES / 4)); // hitches while the old pace holds the median
	feed(detector, 40.0, HitchDetector::WINDOW_FRAMES);
	CHECK_FALSE(feed(detector, 40.0, 10)); // the new pace is the median now
	CHECK(detector.judged_frame_ms() == doctest::Approx(40.0));
}

TEST_CASE("a restart warms up afresh") {
	HitchDetector detector{ HitchThresholds{} };
	feed(detector, 10.0, HitchDetector::WINDOW_FRAMES);
	detector.restart();
	CHECK_FALSE(detector.warmed_up());
	CHECK(detector.judged_frame_ms() == 0.0);
	CHECK_FALSE(feed(detector, 100.0, 1));
}

TEST_CASE("a limit makes a frame a hitch that the median lets pass, also in the warm-up") {
	HitchDetector detector{ HitchThresholds{} };
	detector.set_limit_ms(20.0);
	CHECK_FALSE(feed(detector, 19.9, HitchDetector::WINDOW_FRAMES - 1));
	CHECK_FALSE(detector.warmed_up());
	CHECK(detector.judge(frame_of(20.0))); // the limit itself, at the pace of the median
	CHECK_FALSE(detector.judge(frame_of(19.9)));
	CHECK(detector.judge(frame_of(60.0)));
	// A limit above a hitch takes none away, and no limit changes nothing.
	detector.set_limit_ms(200.0);
	CHECK(detector.judge(frame_of(60.0)));
	detector.set_limit_ms(0.0);
	CHECK_FALSE(detector.judge(frame_of(20.0)));
}

// The regression it catches: a tooltip that tells another limit than the one frames are judged by.
TEST_CASE("the frame time told as the limit is the one that the next frame is judged by") {
	HitchDetector detector(HitchThresholds{ .factor = 2.5, .min_ms = 8.0 });
	CHECK(detector.over_ms() == 0.0);
	for (std::size_t frame = 0; frame < HitchDetector::WINDOW_FRAMES; ++frame) {
		detector.judge(frame_of(10.0, 5.0));
	}
	const double over = detector.over_ms();
	CHECK(over == doctest::Approx(25.0).epsilon(0.02));
	CHECK_FALSE(detector.judge(frame_of(over, 5.0)));
	// Asked again, because the frame before moved the median a little.
	CHECK(detector.judge(frame_of(detector.over_ms() + 0.01, 5.0)));
	detector.set_limit_ms(12.0);
	CHECK(detector.over_ms() == 12.0);
}
