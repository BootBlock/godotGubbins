#pragma once

#include <cmath>
#include <cstdint>

namespace gubbins::benchmark {

/// Tells whether something held the frames of a run back that the benchmark did not ask for, so that the time of a frame
/// is a pause and not the cost of the game.
///
/// - The engine: it holds a frame to a set time while its window cannot draw (minimised, or a run with no window), and in
///   its low processor mode.
/// - The system or the graphics driver: the frames end on the screen's refresh although the vertical sync is off.
class PaceWatch {
public:
	/// What holds a frame, in milliseconds, 0 for what does not.
	struct Holds {
		/// The time to which the engine holds this frame.
		double engine_ms = 0.0;
		/// The refresh interval of the screen, where neither the vertical sync nor a frame cap was asked for.
		double refresh_ms = 0.0;
	};

	/// Takes a measured frame of `frame_ms`, in which the main thread worked for `work_ms`.
	void take(double frame_ms, double work_ms, const Holds &holds) {
		++frames_;
		// A frame with more work than the hold took its own time.
		by_engine_ += holds.engine_ms > 0.0 && work_ms < holds.engine_ms * NEAR_BELOW && frame_ms >= holds.engine_ms * NEAR_BELOW ? 1 : 0;
		by_refresh_ += holds.refresh_ms > 0.0 && work_ms < holds.refresh_ms * IDLE_SHARE &&
						std::abs(frame_ms - holds.refresh_ms) <= holds.refresh_ms * REFRESH_SPREAD ?
				1 :
				0;
	}

	/// Whether most of the frames were held. The refresh needs nearly all, since frames that wait for the graphics card may
	/// come near it by chance.
	bool paced() const {
		return frames_ > 0 && (by_engine_ * 2 > frames_ || static_cast<double>(by_refresh_) >= static_cast<double>(frames_) * REFRESH_FRAMES);
	}

private:
	/// A sleep of the system may end a little early.
	static constexpr double NEAR_BELOW = 0.95;
	static constexpr double IDLE_SHARE = 0.9;
	static constexpr double REFRESH_SPREAD = 0.1;
	static constexpr double REFRESH_FRAMES = 0.9;

	std::int64_t frames_ = 0;
	std::int64_t by_engine_ = 0;
	std::int64_t by_refresh_ = 0;
};

} // namespace gubbins::benchmark
