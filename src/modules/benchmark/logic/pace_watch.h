#pragma once

#include <cmath>
#include <cstdint>

namespace gubbins::benchmark {

/// Tells whether something held the frames of a run back that the benchmark did not ask for, so that the time of a frame
/// is a pause and not the cost of the game.
///
/// - The engine: it holds a frame to a set time while its window cannot draw (minimised, or a run with no window), in its
///   low processor mode, and with a frame cap. It waits between two frames, so the work of the frame stays a measure.
/// - The screen: the vertical sync is on, or the graphics driver forces it. The draw itself waits then, so the work holds
///   the wait too.
class PaceWatch {
public:
	/// What may hold a frame.
	struct Holds {
		/// The time to which the engine holds this frame, in milliseconds, or 0.
		double engine_ms = 0.0;
		/// The refresh interval of the screen in milliseconds, or 0 where no frame can wait for it, or a frame cap was asked for.
		double refresh_ms = 0.0;
		/// Whether the vertical sync is on.
		bool synced = false;
	};

	/// Takes a measured frame of `frame_ms`, in which the main thread worked for `work_ms`.
	void take(double frame_ms, double work_ms, const Holds &holds) {
		++frames_;
		// A frame with more work than the hold took its own time.
		by_engine_ += holds.engine_ms > 0.0 && work_ms < holds.engine_ms * NEAR_BELOW && frame_ms >= holds.engine_ms * NEAR_BELOW ? 1 : 0;
		by_sync_ += holds.synced ? 1 : 0;
		// A cap at the rate of the screen looks the same, and it waits outside the work.
		if (holds.engine_ms <= 0.0 && holds.refresh_ms > 0.0 && std::abs(frame_ms - holds.refresh_ms) <= holds.refresh_ms * REFRESH_SPREAD) {
			++near_refresh_;
			off_refresh_ += frame_ms / holds.refresh_ms - 1.0;
		}
	}

	/// Whether the time of the frame is the time of a pause.
	bool frame_held() const { return by_engine_ * 2 > frames_ || work_held(); }
	/// Whether the work holds the pause too.
	bool work_held() const { return by_sync_ * 2 > frames_ || on_refresh(); }

private:
	/// Whether the frames ended on the refresh of the screen. A game that takes about as long by its own work comes near
	/// the interval in many frames, but its mean is not the interval itself.
	bool on_refresh() const {
		const auto near = static_cast<double>(near_refresh_);
		return near_refresh_ > 0 && near >= static_cast<double>(frames_) * REFRESH_FRAMES && std::abs(off_refresh_ / near) <= REFRESH_MEAN;
	}

	/// A sleep of the system may end a little early.
	static constexpr double NEAR_BELOW = 0.95;
	static constexpr double REFRESH_SPREAD = 0.1;
	static constexpr double REFRESH_FRAMES = 0.9;
	static constexpr double REFRESH_MEAN = 0.002;

	std::int64_t frames_ = 0;
	std::int64_t by_engine_ = 0;
	std::int64_t by_sync_ = 0;
	std::int64_t near_refresh_ = 0;
	/// How far the frames near the interval were from it, as a share of it, added up.
	double off_refresh_ = 0.0;
};

} // namespace gubbins::benchmark
