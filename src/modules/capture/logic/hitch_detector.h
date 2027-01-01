#pragma once

#include <cstddef>

#include "core/logic/frame_split.h"
#include "core/logic/rolling_stats.h"
#include "modules/capture/capture_settings.h"

namespace gubbins::capture {

/// What makes a frame a hitch: its frame time past both `factor` times the rolling median frame time and the median
/// plus `min_ms` (the Project Settings `gubbins/capture/hitch_factor` and `gubbins/capture/hitch_min_ms`, their defaults
/// here), so a frame twice a slow median is not a hitch and a jump of a few milliseconds on a fast one is not either.
struct HitchThresholds {
	double factor = DEFAULT_HITCH_FACTOR;
	double min_ms = DEFAULT_HITCH_MIN_MS;

	bool operator==(const HitchThresholds &other) const = default;
};

/// The frame time that a hitch is longer than, against the median `median_ms`.
double hitch_over_ms(double median_ms, const HitchThresholds &thresholds);

/// Whether a frame of `frame_ms` is a hitch against the median `median_ms`.
bool is_hitch(double frame_ms, double median_ms, const HitchThresholds &thresholds);

/// Judges each frame fed to it against the rolling median of the `WINDOW_FRAMES` frames before it (its frame time, and
/// its work for the hitch's summary), then adds it to the window. No frame is judged a hitch until the window is full
/// (`warmed_up`): a median of a few frames, at a game's start or as the recording starts, is no measure of the pace. It
/// keeps no clock: it judges the frames it is given. The medians are read from `logic::RollingStats`, so they are within
/// one histogram bin (0.05 ms below 100 ms) of the exact figure, and nothing is allocated after it is made.
class HitchDetector {
public:
	/// The frames the median spans, and the warm-up: two seconds at 60 frames a second.
	static constexpr std::size_t WINDOW_FRAMES = 120;

	explicit HitchDetector(const HitchThresholds &thresholds) : thresholds_(thresholds) {}

	/// Judges `frame` (true: a hitch) against the median of the frames before it, then adds it to the window. The
	/// medians it was judged against stay readable until the next frame (`judged_frame_ms`, `judged_work_ms`).
	bool judge(const logic::FrameParts &frame);

	/// Whether the window is full, so a frame can be judged a hitch.
	bool warmed_up() const { return frames_.count() == frames_.capacity(); }
	/// The medians the last frame was judged against, in milliseconds (0 before the first).
	double judged_frame_ms() const { return judged_frame_ms_; }
	double judged_work_ms() const { return judged_work_ms_; }

	/// A frame of `limit_ms` or longer is a hitch too, whatever the median is. 0 for no such limit.
	void set_limit_ms(double limit_ms) { limit_ms_ = limit_ms; }

	/// The frame time that the next frame is a hitch over, or 0 while nothing can be one.
	double over_ms() const;

	/// Forgets every frame: the next `WINDOW_FRAMES` frames warm it up again.
	void restart();

private:
	HitchThresholds thresholds_;
	logic::RollingStats frames_{ WINDOW_FRAMES };
	logic::RollingStats work_{ WINDOW_FRAMES };
	double judged_frame_ms_ = 0.0;
	double judged_work_ms_ = 0.0;
	double limit_ms_ = 0.0;
};

} // namespace gubbins::capture
