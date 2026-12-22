#include "modules/xr/logic/frame_log.h"

#include <algorithm>

namespace gubbins::xr {

namespace {

/// A mean, in milliseconds, of the values that were known.
struct Mean {
	double sum_ms = 0.0;
	std::int32_t count = 0;

	void add(double value_ms) {
		sum_ms += value_ms;
		++count;
	}
	double value() const { return count > 0 ? sum_ms / count : std::numeric_limits<double>::quiet_NaN(); }
};

} // namespace

void SubmitQueue::push(const SubmitTime &time) {
	const std::scoped_lock lock(mutex_);
	if (count_ == ROOM) {
		first_ = (first_ + 1) % ROOM;
		--count_;
	}
	times_[(first_ + count_) % ROOM] = time;
	++count_;
}

bool SubmitQueue::pop(SubmitTime &time) {
	const std::scoped_lock lock(mutex_);
	if (count_ == 0) {
		return false;
	}
	time = times_[first_];
	first_ = (first_ + 1) % ROOM;
	--count_;
	return true;
}

std::uint64_t FrameLog::wait_ends(const WaitResult &result, std::int64_t interval_ns) {
	FrameRecord &frame = frames_[write_];
	frame = FrameRecord();
	frame.number = ++number_;
	frame.wait_start_usec = wait_start_usec_;
	frame.wait_end_usec = result.now_usec;
	frame.display_ns = result.display_ns;
	frame.display_usec = result.display_usec;
	frame.period_ns = result.period_ns;
	frame.should_render = result.should_render;
	frame.focused = result.focused;
	if (result.focused && last_display_ns_ > 0 && result.display_ns > 0) {
		frame.late = late_refreshes(result.display_ns - last_display_ns_, interval_ns);
	}
	last_display_ns_ = result.focused ? result.display_ns : 0;
	wait_start_usec_ = UNKNOWN_USEC;
	write_ = (write_ + 1) % CAPACITY;
	count_ = std::min(count_ + 1, CAPACITY);
	return frame.number;
}

void FrameLog::submitted(const SubmitTime &time) {
	// Numbers follow one another, so the frame's place is its distance from the newest.
	if (time.number == 0 || time.number > number_ || number_ - time.number >= count_) {
		return;
	}
	const auto back = static_cast<std::size_t>(number_ - time.number);
	frames_[(write_ + CAPACITY - 1 - back) % CAPACITY].submit_usec = time.usec;
}

void FrameLog::clear() {
	write_ = 0;
	count_ = 0;
	break_run();
}

FrameSummary FrameLog::summarise(std::int64_t now_usec, std::int64_t span_usec) const {
	FrameSummary summary;
	Mean wait;
	Mean submit;
	Mean period;
	Mean lead;
	for (std::size_t back = 0; back < count_; ++back) {
		const FrameRecord &frame = at(count_ - 1 - back);
		if (now_usec - frame.wait_end_usec > span_usec) {
			break;
		}
		if (!frame.focused) {
			continue;
		}
		++summary.frames;
		if (frame.wait_start_usec != UNKNOWN_USEC) {
			wait.add(static_cast<double>(frame.wait_end_usec - frame.wait_start_usec) / 1e3);
		}
		if (frame.submit_usec != UNKNOWN_USEC) {
			submit.add(static_cast<double>(frame.submit_usec) / 1e3);
		}
		if (frame.period_ns > 0) {
			period.add(static_cast<double>(frame.period_ns) / 1e6);
		}
		if (frame.display_usec != UNKNOWN_USEC) {
			lead.add(static_cast<double>(frame.display_usec - frame.wait_end_usec) / 1e3);
		}
		summary.late_frames += frame.late > 0 ? 1 : 0;
		summary.late_refreshes += frame.late;
	}
	summary.wait_ms = wait.value();
	summary.submit_ms = submit.value();
	summary.period_ms = period.value();
	summary.lead_ms = lead.value();
	return summary;
}

} // namespace gubbins::xr
