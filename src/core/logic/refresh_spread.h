#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>

namespace gubbins::logic {

/// Spreads one pass of a rate group's rows over the frames of its interval, so a view's due rows never all refresh in
/// one frame: a pass of N rows due once an interval refreshes about N / (frames in the interval) rows a frame, at least
/// one. A pass finishes by its deadline (the next due) while the frame rate holds, and at the first frame at or past
/// it when the rate falls mid-pass. Every row is refreshed once a pass; none is dropped or repeated.
class RefreshSpread {
public:
	/// Starts a pass of `rows` rows at `now_usec`, to finish by `now_usec + interval_usec`. A pass still running
	/// starts again: its rows not yet refreshed are the first of the new one.
	void start(std::size_t rows, std::int64_t now_usec, std::int64_t interval_usec) {
		remaining_ = rows;
		deadline_ = now_usec + std::max<std::int64_t>(interval_usec, 0);
	}

	/// How many rows to refresh in a frame at `now_usec`, given the frame time `frame_usec`: the rows left shared
	/// evenly over the frames left before the deadline (all of them once it has passed).
	std::size_t take(std::int64_t now_usec, std::int64_t frame_usec) {
		if (remaining_ == 0) {
			return 0;
		}
		const std::int64_t left_usec = deadline_ - now_usec;
		// This frame counts as one of those left, so the share rounds the frames up.
		const std::int64_t frame = std::max<std::int64_t>(frame_usec, 1);
		const std::int64_t frames = left_usec > 0 ? (left_usec + frame - 1) / frame : 1;
		const auto frames_left = static_cast<std::size_t>(frames);
		const std::size_t taken = (remaining_ + frames_left - 1) / frames_left;
		remaining_ -= taken;
		return taken;
	}

	/// The rows of the pass not yet refreshed.
	std::size_t remaining() const { return remaining_; }

private:
	std::size_t remaining_ = 0;
	std::int64_t deadline_ = 0;
};

} // namespace gubbins::logic
