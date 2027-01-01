#pragma once

#include <cstdint>

/// The time that the processor spends on one thread, for a panel that shows its own cost. A clock on the wall counts the
/// time too in which the system runs other programs on the same core, and that time is no cost of the panel.
namespace gubbins::thread_work {

/// A moment of the calling thread.
struct Mark {
	/// The clock on the wall, in nanoseconds.
	std::int64_t wall_ns = 0;
	/// What the processor spent on this thread so far, and the same counter's reading of the time that passed, both in
	/// the unit of the platform. Both are 0 where the system tells neither.
	std::uint64_t spent = 0;
	std::uint64_t passed = 0;
};

Mark mark();

/// The processor time of this thread from `start` to now, in microseconds: the time on the wall where the system does
/// not tell it. `start` is a mark of the same thread.
std::int64_t usec_since(const Mark &start);

} // namespace gubbins::thread_work
