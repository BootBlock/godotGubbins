#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <mutex>

#include "modules/xr/logic/refresh_interval.h"

namespace gubbins::xr {

/// A time that is not known, in microseconds.
inline constexpr std::int64_t UNKNOWN_USEC = std::numeric_limits<std::int64_t>::min();

/// One headset frame. Times are microseconds on `Time.get_ticks_usec`'s clock, except the runtime's own, which are
/// nanoseconds on the runtime's.
struct FrameRecord {
	std::uint64_t number = 0;
	/// When the main thread called for the frame, and when the runtime let it go on.
	std::int64_t wait_start_usec = UNKNOWN_USEC;
	std::int64_t wait_end_usec = UNKNOWN_USEC;
	/// When the runtime predicts the frame is shown, on its own clock and on the engine's.
	std::int64_t display_ns = 0;
	std::int64_t display_usec = UNKNOWN_USEC;
	/// The period the runtime predicts, or 0.
	std::int64_t period_ns = 0;
	/// The render thread's time from the frame's begin to its submission; unknown for a frame with nothing to show.
	std::int64_t submit_usec = UNKNOWN_USEC;
	/// The refreshes that passed with no new frame before this one.
	std::int32_t late = 0;
	bool should_render = false;
	/// Whether the session had the user's focus. A frame without it is kept, and left out of every figure.
	bool focused = false;
};

/// The render thread's half of one frame.
struct SubmitTime {
	std::uint64_t number = 0;
	std::int64_t usec = UNKNOWN_USEC;
};

/// Times each frame's submission on the render thread. The main thread's number for the frame comes first (in the render
/// thread's own order), then the frame's begin, then its end; a frame that never reaches its end gives nothing.
class SubmitClock {
public:
	void frame(std::uint64_t number) {
		number_ = number;
		begun_usec_ = UNKNOWN_USEC;
	}
	/// Whether a numbered frame waits for its begin or its end, so the clock is read for no other.
	bool waiting() const { return number_ != 0; }
	void begin(std::int64_t now_usec) { begun_usec_ = number_ != 0 ? now_usec : UNKNOWN_USEC; }
	/// The frame's time, or a number of 0 where no numbered frame was begun.
	SubmitTime end(std::int64_t now_usec) {
		if (begun_usec_ == UNKNOWN_USEC) {
			return {};
		}
		const SubmitTime time{ number_, now_usec - begun_usec_ };
		number_ = 0;
		begun_usec_ = UNKNOWN_USEC;
		return time;
	}

private:
	std::uint64_t number_ = 0;
	std::int64_t begun_usec_ = UNKNOWN_USEC;
};

/// Hands the render thread's times to the main thread. It never allocates; where the main thread falls `ROOM` frames
/// behind, the oldest time is lost and its frame's stays unknown.
class SubmitQueue {
public:
	static constexpr std::size_t ROOM = 8;

	void push(const SubmitTime &time);
	/// Takes the oldest time; false where there is none.
	bool pop(SubmitTime &time);

private:
	std::mutex mutex_;
	std::array<SubmitTime, ROOM> times_{};
	std::size_t first_ = 0;
	std::size_t count_ = 0;
};

/// What the runtime said as it let a frame go on.
struct WaitResult {
	std::int64_t now_usec = UNKNOWN_USEC;
	std::int64_t display_ns = 0;
	std::int64_t display_usec = UNKNOWN_USEC;
	std::int64_t period_ns = 0;
	bool should_render = false;
	bool focused = false;
};

/// The means and counts of the focused frames in a span of time. A mean with nothing to count is NaN.
struct FrameSummary {
	std::int32_t frames = 0;
	double wait_ms = std::numeric_limits<double>::quiet_NaN();
	double submit_ms = std::numeric_limits<double>::quiet_NaN();
	double period_ms = std::numeric_limits<double>::quiet_NaN();
	/// From the moment the runtime let the frame go on to the moment it predicts the frame is shown.
	double lead_ms = std::numeric_limits<double>::quiet_NaN();
	/// The frames that came late, and the refreshes that passed without a new frame.
	std::int32_t late_frames = 0;
	std::int32_t late_refreshes = 0;
};

/// The newest headset frames, in a ring sized once. The main thread alone uses it.
class FrameLog {
public:
	/// Over four seconds at 120 Hz.
	static constexpr std::size_t CAPACITY = 512;

	/// The main thread calls for a frame.
	void wait_begins(std::int64_t now_usec) { wait_start_usec_ = now_usec; }
	/// The runtime let the frame go on; `interval_ns` is the headset's refresh interval (0: not known). Returns the
	/// frame's number, which is never 0.
	std::uint64_t wait_ends(const WaitResult &result, std::int64_t interval_ns);
	/// Gives a held frame its submission; one no longer held is passed over.
	void submitted(const SubmitTime &time);
	/// The next frame follows no other (the session changed state, or nothing was read for a while), so the time before
	/// it is not counted as late.
	void break_run() {
		last_display_ns_ = 0;
		wait_start_usec_ = UNKNOWN_USEC;
	}
	/// Forgets every frame; numbers go on, so a submission of a forgotten frame is never taken for a new one's.
	void clear();

	std::size_t count() const { return count_; }
	/// The frame `index` places from the oldest held.
	const FrameRecord &at(std::size_t index) const { return frames_[(write_ + CAPACITY - count_ + index) % CAPACITY]; }

	/// The focused frames that the runtime let go on in the `span_usec` before `now_usec`.
	FrameSummary summarise(std::int64_t now_usec, std::int64_t span_usec) const;

private:
	std::array<FrameRecord, CAPACITY> frames_{};
	std::size_t write_ = 0;
	std::size_t count_ = 0;
	std::uint64_t number_ = 0;
	std::int64_t wait_start_usec_ = UNKNOWN_USEC;
	std::int64_t last_display_ns_ = 0;
};

} // namespace gubbins::xr
