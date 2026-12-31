#pragma once

namespace gubbins::logic {

/// How far over the cap's interval a frame may be and still be held by the cap: a held frame's mean reads a little
/// over the interval, from the frames that missed it.
inline constexpr double CAP_TOLERANCE = 0.05;

/// Whether a frame of `frame_ms` is held by a cap of `cap_ms` (0 for none).
constexpr bool within_cap(double frame_ms, double cap_ms) {
	return cap_ms > 0.0 && frame_ms <= cap_ms * (1.0 + CAP_TOLERANCE);
}

/// The pace of the game while its figures are judged. The wait for a cap is in the frame's time and is no cost of the
/// game, so a held frame is judged by the work in it.
struct Pace {
	/// The mean frame, in milliseconds, NAN before the first.
	double mean_frame_ms = 0.0;
	/// The shortest frame the game is held to, in milliseconds, or 0 when uncapped.
	double cap_ms = 0.0;
	/// Whether the wait is inside the draw (the vertical sync, a headset) and not between two frames (the frame cap).
	bool waits_in_draw = false;

	/// Whether the cap holds the game's pace.
	constexpr bool held() const { return within_cap(mean_frame_ms, cap_ms); }
	/// Whether a time of `value_ms` can be all wait: the pace is held, and the time is no longer than the cap.
	constexpr bool may_be_wait(double value_ms) const { return held() && within_cap(value_ms, cap_ms); }
};

} // namespace gubbins::logic
