#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>

namespace gubbins::counters {

/// A share of the processor time between two readings of busy and total time, in percent of `total_delta`, clamped
/// to 0 to 100: NAN where no time passed or either counter ran backwards (a counter that wrapped or was reset).
inline double busy_share(std::int64_t busy_delta, std::int64_t total_delta) {
	if (total_delta <= 0 || busy_delta < 0) {
		return std::numeric_limits<double>::quiet_NaN();
	}
	return std::clamp(100.0 * static_cast<double>(busy_delta) / static_cast<double>(total_delta), 0.0, 100.0);
}

/// The process's processor time over a span as a share of the whole machine's, in percent: its processor time
/// `cpu_delta` over `elapsed_delta` of wall time (both in one unit) on each of `cores` logical processors. NAN where
/// no time passed, there are no cores, or the processor time ran backwards.
inline double process_share(std::int64_t cpu_delta, std::int64_t elapsed_delta, std::int64_t cores) {
	if (cores <= 0 || elapsed_delta <= 0 || elapsed_delta > std::numeric_limits<std::int64_t>::max() / cores) {
		return std::numeric_limits<double>::quiet_NaN();
	}
	return busy_share(cpu_delta, elapsed_delta * cores);
}

/// The machine's processor use over a span from two readings of its counters of all time (Linux's `/proc/stat`
/// `cpu` line): the busy share of the total, where busy is the total less the idle and the I/O wait.
inline double machine_share(std::int64_t total_delta, std::int64_t idle_delta, std::int64_t iowait_delta) {
	if (idle_delta < 0 || iowait_delta < 0) {
		return std::numeric_limits<double>::quiet_NaN();
	}
	return busy_share(total_delta - idle_delta - iowait_delta, total_delta);
}

/// The process's share of the machine's processor time between consecutive readings of its processor time and of a
/// wall clock (both in one unit): each `next` closes the span the last opened. The first has no span (NAN).
class ProcessShare {
public:
	/// The share since the last reading, in percent, or NAN for the first, for no time passed or a counter that ran
	/// backwards; the reading opens the next span either way.
	double next(std::int64_t cpu_time, std::int64_t wall_time, std::int64_t cores) {
		const double share = has_last_ ? process_share(cpu_time - last_cpu_, wall_time - last_wall_, cores) :
										 std::numeric_limits<double>::quiet_NaN();
		last_cpu_ = cpu_time;
		last_wall_ = wall_time;
		has_last_ = true;
		return share;
	}

private:
	std::int64_t last_cpu_ = 0;
	std::int64_t last_wall_ = 0;
	bool has_last_ = false;
};

/// The machine's processor use between consecutive readings of its counters of all time (`/proc/stat`'s `cpu`
/// line): each `next` closes the span the last opened. The first has no span (NAN).
class MachineShare {
public:
	/// The busy share since the last reading, in percent, or NAN for the first, for no time passed or a counter that
	/// ran backwards; the reading opens the next span either way.
	double next(std::int64_t total, std::int64_t idle, std::int64_t iowait) {
		const double share = has_last_ ? machine_share(total - last_total_, idle - last_idle_, iowait - last_iowait_) :
										 std::numeric_limits<double>::quiet_NaN();
		last_total_ = total;
		last_idle_ = idle;
		last_iowait_ = iowait;
		has_last_ = true;
		return share;
	}

private:
	std::int64_t last_total_ = 0;
	std::int64_t last_idle_ = 0;
	std::int64_t last_iowait_ = 0;
	bool has_last_ = false;
};

} // namespace gubbins::counters
