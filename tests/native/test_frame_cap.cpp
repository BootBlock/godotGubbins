// Pins what holds a frame back. The regressions each catches: a desktop screen's refresh taken for the cap while a headset
// shows the game (a 60 Hz screen beside a 90 Hz headset would make every headset frame look held); a headset's refresh
// still in force after its session ended; and the wrong holder named where the frame cap is the longer. The system asked for the screen's rate more often than it is
// needed, and an old rate kept once it is due.
#include <doctest/doctest.h>

#include <cstdint>

#include "core/logic/frame_cap.h"

using gubbins::logic::frame_holder;
using gubbins::logic::FrameCaps;
using gubbins::logic::FrameHolder;
using gubbins::logic::KeptScreenRate;

TEST_CASE("a headset's refresh stands in for the screen's while its session runs") {
	FrameCaps caps{ .screen_ms = 16.7, .headset_ms = 11.1 };
	CHECK(caps.shortest_ms() == 11.1);
	CHECK(frame_holder(caps) == FrameHolder::HEADSET);
	caps.headset_ms = 0.0;
	CHECK(caps.shortest_ms() == 16.7);
	CHECK(frame_holder(caps) == FrameHolder::SCREEN);
}

TEST_CASE("the longer of the frame cap and the refresh holds the frame") {
	CHECK(FrameCaps{ .fps_cap_ms = 20.0, .headset_ms = 11.1 }.shortest_ms() == 20.0);
	CHECK(frame_holder({ .fps_cap_ms = 20.0, .headset_ms = 11.1 }) == FrameHolder::FPS_CAP);
	CHECK(frame_holder({ .fps_cap_ms = 20.0, .screen_ms = 16.7 }) == FrameHolder::FPS_CAP);
	CHECK(frame_holder({ .fps_cap_ms = 5.0, .headset_ms = 11.1 }) == FrameHolder::HEADSET);
	CHECK(frame_holder({ .fps_cap_ms = 16.0, .screen_ms = 16.0 }) == FrameHolder::SCREEN);
}

TEST_CASE("an uncapped frame has no shortest time") {
	CHECK(FrameCaps{}.shortest_ms() == 0.0);
	CHECK(frame_holder({}) == FrameHolder::FPS_CAP);
}

TEST_CASE("the rate of the screen is kept, and a new one is known after the interval") {
	KeptScreenRate rate;
	int asked = 0;
	double screen_hz = 144.0;
	const auto ask = [&] {
		++asked;
		return screen_hz;
	};
	constexpr std::int64_t BEGIN = 7'000'000;
	CHECK(rate.at(BEGIN, ask) == 144.0);
	screen_hz = 30.0;
	CHECK(rate.at(BEGIN + KeptScreenRate::INTERVAL_USEC - 1, ask) == 144.0);
	CHECK(asked == 1);
	CHECK(rate.at(BEGIN + KeptScreenRate::INTERVAL_USEC, ask) == 30.0);
	CHECK(asked == 2);
	screen_hz = 60.0;
	rate.forget();
	CHECK(rate.at(BEGIN + KeptScreenRate::INTERVAL_USEC + 1, ask) == 60.0);
	CHECK(asked == 3);
}
