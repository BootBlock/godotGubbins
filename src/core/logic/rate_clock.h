#pragma once

#include <algorithm>
#include <cstdint>

namespace gubbins::logic {

/// A clock that says when a fixed-rate task (a panel's text refresh, a source's poll) is due. It is due at its first
/// call and then once each interval, kept to the schedule rather than to the call that answered it, so a frame's jitter
/// never makes it drift. After a pause longer than an interval it is due once and starts a fresh schedule from then,
/// so a pause never causes a burst of catching up.
class RateClock {
public:
	/// A clock due once each `interval_usec` microseconds (an interval not above 0 is due at every call).
	explicit RateClock(std::int64_t interval_usec) : interval_(std::max<std::int64_t>(interval_usec, 0)) {}

	/// Whether the task is due at `now_usec`; a true answer counts as the task having run.
	bool due(std::int64_t now_usec) {
		if (!started_) {
			started_ = true;
			last_due_ = now_usec;
			return true;
		}
		const std::int64_t next = last_due_ + interval_;
		if (now_usec < next) {
			return false;
		}
		// A whole interval past the schedule: a pause, so the schedule starts afresh from now.
		last_due_ = now_usec - next >= interval_ ? now_usec : next;
		return true;
	}

	/// Makes the next call due, whenever it comes.
	void reset() { started_ = false; }

	/// Changes the interval; the next due is the last due plus the new interval.
	void set_interval(std::int64_t interval_usec) { interval_ = std::max<std::int64_t>(interval_usec, 0); }

	std::int64_t interval() const { return interval_; }

private:
	std::int64_t interval_;
	/// The scheduled time of the last due (not the call that answered it, which may have come late).
	std::int64_t last_due_ = 0;
	bool started_ = false;
};

} // namespace gubbins::logic
