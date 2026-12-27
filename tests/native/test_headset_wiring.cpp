// Pins that a registered headset reaches what the sampler and the host answer from. The regressions each catches: a
// frame drawn with the headset off the head in the sampler's windows or totals, or lost from its histories and its count
// (a hitch's mark then stands at the wrong frame); a budget or a frame cap that ignores the headset, or keeps its
// interval once it has gone; and the screen asked for its rate while a headset shows the game.
#include <doctest/doctest.h>

#include <cstdint>
#include <string_view>

#include "core/logic/frame_budget.h"
#include "core/logic/frame_cap.h"
#include "core/logic/headset_state.h"
#include "core/logic/sampled_frames.h"

using namespace gubbins::logic;

namespace {

/// A headset whose state the test sets, registered while it lives.
class FakeHeadset : public HeadsetState {
public:
	FakeHeadset() { set_headset_state(this); }
	~FakeHeadset() override { set_headset_state(nullptr); }
	FakeHeadset(const FakeHeadset &) = delete;
	FakeHeadset &operator=(const FakeHeadset &) = delete;

	double interval_ms() const override { return interval; }
	bool out_of_focus() const override { return unused; }

	double interval = 0.0;
	bool unused = false;
};

double budget_of(std::string_view figure, double limit) {
	return budget_in_force(limit, [&] { return figure; }, [] { return 16.0; });
}

} // namespace

TEST_CASE("the sampler's frames leave out those drawn while the registered headset is unused") {
	FakeHeadset headset;
	SampledFrames frames;
	std::int64_t now = 0;
	const auto turn = [&](std::int64_t usec, bool unused) {
		now += usec;
		headset.unused = unused;
		return frames.mark(FrameSplit::Mark::PROCESS, now);
	};
	CHECK_FALSE(turn(0, false));
	CHECK(turn(10'000, false));
	CHECK(frames.last_measured());
	CHECK(turn(500'000, true));
	CHECK(turn(500'000, true));
	CHECK(turn(500'000, false));
	CHECK_FALSE(frames.last_measured());
	CHECK(turn(20'000, false));
	CHECK(frames.last_measured());

	const PartFigures &whole = frames.figures(SampledPart::FRAME);
	CHECK(whole.rolling.worst() == doctest::Approx(20.0));
	CHECK(whole.rolling.mean() == doctest::Approx(15.0));
	CHECK(whole.history.count() == 5);
	CHECK(frames.number() == 5);
	CHECK(frames.totals().frames == 2);
	CHECK(frames.totals().frame_ms == doctest::Approx(30.0));
}

TEST_CASE("the budget follows the registered headset, and is the project's again once it has gone") {
	{
		FakeHeadset headset;
		CHECK(budget_of("frame_ms", 16.0) == 16.0); // no interval known yet
		headset.interval = 8.0;
		CHECK(budget_of("frame_ms", 16.0) == 8.0);
		CHECK(budget_of("gpu_ms", 12.0) == doctest::Approx(6.0));
	}
	CHECK(budget_of("frame_ms", 16.0) == 16.0);
}

TEST_CASE("the registered headset holds the frame in place of the screen") {
	int asked = 0;
	const auto screen_hz = [&asked] {
		++asked;
		return 50.0;
	};
	{
		FakeHeadset headset;
		headset.interval = 12.5;
		const FrameCaps caps = caps_in_force(0, screen_hz);
		CHECK(caps.shortest_ms() == 12.5);
		CHECK(frame_holder(caps) == FrameHolder::HEADSET);
		CHECK(asked == 0);
	}
	const FrameCaps caps = caps_in_force(100, screen_hz);
	CHECK(asked == 1);
	CHECK(caps.fps_cap_ms == doctest::Approx(10.0));
	CHECK(caps.shortest_ms() == doctest::Approx(20.0));
	CHECK(frame_holder(caps) == FrameHolder::SCREEN);
}
