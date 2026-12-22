#pragma once

#include <algorithm>
#include <cstdint>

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
