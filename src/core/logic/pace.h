#pragma once

#include "core/logic/bands.h"

namespace gubbins::logic {

/// How far over the cap's interval a frame may be and still be held by the cap: a held frame's mean reads a little
/// over the interval, from the frames that missed it.
inline constexpr double CAP_TOLERANCE = 0.05;
/// The same where some frames come late: no more than the clock of a cap is off by. A longer time there is a missed cap,
/// not a wait for it.
inline constexpr double LATE_CAP_TOLERANCE = 0.01;

/// How far under the cap's interval the mean of some frames may be while the cap holds them. After a late frame, the ones that
/// wait in the queue of the screen come faster. A pace that is faster still shows that the cap holds nothing: a screen does
/// not hold a game whose window is minimised, whatever the setting says.
inline constexpr double EARLY_CAP_TOLERANCE = 0.15;

/// Whether a frame of `frame_ms` takes no longer than a cap of `cap_ms` (0 for none) lets it.
constexpr bool within_cap(double frame_ms, double cap_ms, double tolerance = CAP_TOLERANCE) {
	return cap_ms > 0.0 && frame_ms <= cap_ms * (1.0 + tolerance);
}

/// Whether a cap of `cap_ms` (0 for none) holds the pace of frames with the mean `mean_ms`: no slower, and not much faster.
constexpr bool held_by_cap(double mean_ms, double cap_ms) {
	return within_cap(mean_ms, cap_ms) && mean_ms >= cap_ms * (1.0 - EARLY_CAP_TOLERANCE);
}

/// The pace of the game while its figures are judged. The wait for a cap is in the frame's time and is no cost of the
/// game, so a held frame is judged by the work in it.
struct Pace {
	/// The mean frame, in milliseconds, NAN before the first.
	double mean_frame_ms = 0.0;
	/// The shortest frame the game is held to, in milliseconds, or 0 when uncapped.
	double cap_ms = 0.0;
	/// The mean of the slowest frames (`FrameTimes::slowest_ms`), in milliseconds.
	double slowest_ms = 0.0;
	/// Whether the wait is inside the draw (the vertical sync, a headset) and not between two frames (the frame cap).
	bool waits_in_draw = false;

	/// Whether the cap holds the game's pace.
	constexpr bool held() const { return held_by_cap(mean_frame_ms, cap_ms); }
	/// Whether the cap holds the slowest frames too, so none comes late.
	constexpr bool even() const { return within_cap(slowest_ms, cap_ms); }
	/// Whether a frame time of `value_ms` is the wait for the cap, and no cost: the pace is held, and the time is no longer
	/// than the cap.
	constexpr bool may_be_wait(double value_ms) const {
		return held() && within_cap(value_ms, cap_ms, even() ? CAP_TOLERANCE : LATE_CAP_TOLERANCE);
	}
	/// Whether the main thread's work of `work_ms` can hold the wait, which is in the draw.
	constexpr bool may_hide_wait(double work_ms) const { return waits_in_draw && held() && within_cap(work_ms, cap_ms); }
	/// What of the work is a cost for certain. Only the draw can hold a wait, so the scripts (physics and process) always are.
	constexpr double certain_work_ms(double work_ms, double scripts_ms) const { return may_hide_wait(work_ms) ? scripts_ms : work_ms; }
};

/// How a frame time of `frame_ms` stands against `budget_ms`. NONE where a cap explains it. A longer one missed the cap, so
/// it is judged as it is, whatever the work in it was.
constexpr Band band_of_frame(double frame_ms, double budget_ms, double warning_share, const Pace &pace) {
	return pace.may_be_wait(frame_ms) ? Band::NONE : band_of(frame_ms, budget_ms, warning_share, true);
}

/// How the work of a frame stands against `budget_ms`. NONE where the work can hold the wait and its certain part is small:
/// how long the draw worked is then not known, so it is no praise.
constexpr Band band_of_work(double work_ms, double scripts_ms, double budget_ms, double warning_share, const Pace &pace) {
	const Band band = band_of(pace.certain_work_ms(work_ms, scripts_ms), budget_ms, warning_share, true);
	return band == Band::GOOD && pace.may_hide_wait(work_ms) ? Band::NONE : band;
}

} // namespace gubbins::logic
