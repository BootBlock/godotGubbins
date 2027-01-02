#pragma once

#include <algorithm>
#include <cstdint>

#include "core/logic/headset_state.h"
#include "core/logic/rate_clock.h"

namespace gubbins::logic {

/// What can hold a frame back, in milliseconds (0: it does not): the frame cap (`Engine.max_fps`), the main screen's
/// refresh interval with vertical sync on, and the refresh interval of a headset while its session runs.
struct FrameCaps {
	double fps_cap_ms = 0.0;
	double screen_ms = 0.0;
	double headset_ms = 0.0;

	/// The refresh interval of what shows the frame: the headset, else the screen. The engine does not wait for the
	/// screen while a headset shows the game.
	double refresh_ms() const { return headset_ms > 0.0 ? headset_ms : screen_ms; }
	/// The shortest frame the game is held to, or 0 when uncapped.
	double shortest_ms() const { return std::max(fps_cap_ms, refresh_ms()); }
};

/// The caps in force: the frame cap `max_fps` (0 for none), and the headset's refresh or, with none, the screen's.
/// `screen_hz()` gives the screen's rate, or 0 where it holds no frame, and is not asked while a headset shows the game.
template <typename ScreenHz>
FrameCaps caps_in_force(int max_fps, ScreenHz &&screen_hz) {
	FrameCaps caps;
	caps.fps_cap_ms = max_fps > 0 ? 1000.0 / static_cast<double>(max_fps) : 0.0;
	caps.headset_ms = headset_interval_ms();
	if (caps.headset_ms <= 0.0) {
		const double refresh_hz = screen_hz();
		caps.screen_ms = refresh_hz > 0.0 ? 1000.0 / refresh_hz : 0.0;
	}
	return caps;
}

/// The refresh rate of the screen, which the system takes long to tell and which seldom changes: asked for once each
/// `INTERVAL_USEC`, and kept in between.
class KeptScreenRate {
public:
	static constexpr std::int64_t INTERVAL_USEC = 1'500'000;

	/// The rate at `now_usec`. `ask()` gives the one of the system.
	template <typename Ask>
	double at(std::int64_t now_usec, Ask &&ask) {
		if (clock_.due(now_usec)) {
			hz_ = ask();
		}
		return hz_;
	}
	/// Makes the next `at` ask, for a judgement that an old rate would make wrong.
	void forget() { clock_.reset(); }

private:
	RateClock clock_{ INTERVAL_USEC };
	double hz_ = 0.0;
};

/// What holds the frame to `FrameCaps::shortest_ms`.
enum class FrameHolder : std::uint8_t { FPS_CAP, SCREEN, HEADSET };

/// The longest of `caps`; the refresh where it equals the frame cap, and the frame cap where nothing holds the frame.
inline FrameHolder frame_holder(const FrameCaps &caps) {
	if (caps.refresh_ms() <= 0.0 || caps.refresh_ms() < caps.fps_cap_ms) {
		return FrameHolder::FPS_CAP;
	}
	return caps.headset_ms > 0.0 ? FrameHolder::HEADSET : FrameHolder::SCREEN;
}

} // namespace gubbins::logic
