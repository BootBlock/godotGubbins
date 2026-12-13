#pragma once

#include <cstdint>

namespace gubbins::logic {

/// One reading of the machine's memory, in bytes; a figure not read yet or that the platform does not give is
/// `UNKNOWN`.
struct MemoryReading {
	static constexpr std::int64_t UNKNOWN = -1;

	std::int64_t physical = UNKNOWN;
	/// The physical memory less the free physical memory, both of one reading.
	std::int64_t in_use = UNKNOWN;
	/// What can be allocated without growing the swap: on Windows the commit headroom, page file included, so it can
	/// pass the physical memory. Never a measure of the RAM in use.
	std::int64_t available = UNKNOWN;
	/// When it was taken (`Time.get_ticks_usec`), or below zero for none.
	std::int64_t taken_at_usec = -1;

	/// The reading of the platform's raw figures (`OS.get_memory_info`'s physical, free and available, each
	/// below zero when absent).
	static MemoryReading of(std::int64_t physical, std::int64_t free, std::int64_t available, std::int64_t taken_at_usec) {
		MemoryReading reading;
		reading.physical = physical > 0 ? physical : UNKNOWN;
		reading.in_use = reading.physical != UNKNOWN && free >= 0 && free <= reading.physical ? reading.physical - free
																							  : UNKNOWN;
		reading.available = available >= 0 ? available : UNKNOWN;
		reading.taken_at_usec = taken_at_usec;
		return reading;
	}
};

/// When the next read is due: at most one in flight, and none until the reading in force has aged past the interval.
class ReadSchedule {
public:
	explicit constexpr ReadSchedule(std::int64_t interval_usec) : interval_usec_(interval_usec) {}

	/// Whether a read should start at `now_usec`, given the reading in force was taken at `taken_at_usec` (below zero
	/// for none).
	bool due(std::int64_t now_usec, std::int64_t taken_at_usec) const {
		return !in_flight_ && (taken_at_usec < 0 || now_usec - taken_at_usec >= interval_usec_);
	}

	void started() { in_flight_ = true; }
	void finished() { in_flight_ = false; }
	bool in_flight() const { return in_flight_; }

private:
	std::int64_t interval_usec_;
	bool in_flight_ = false;
};

} // namespace gubbins::logic
