#pragma once

#include <cstdint>
#include <string_view>

namespace gubbins::logic {

/// The free memory, of either kind, below which the machine is short of it, where the project's budgets name no other
/// amount: 512 MiB. A system near it writes memory to the disk, which a game feels as long frames.
inline constexpr std::int64_t DEFAULT_FREE_FLOOR = 512LL * 1024 * 1024;

/// How far the machine is short of memory.
struct MemoryShortage {
	/// The bytes that are missing, or 0 for enough memory.
	std::int64_t shortfall = 0;
	/// What is free of the kind of memory that misses the most, or below zero for enough memory.
	std::int64_t free = -1;
};

/// The bytes by which the video memory in use passes what the system lets the process have, or 0 where one of the two is
/// not known (NAN, or a budget that is not above 0).
std::int64_t video_shortfall(double used, double budget);

/// One reading of the machine's memory, in bytes: the physical memory (RAM) and the commit memory, each with its limit.
/// A figure that is not read yet, or that the system does not give, is `UNKNOWN`.
///
/// Commit memory is what the system promised to all programs, in RAM or in the page file. An allocation fails where none
/// is free, also while RAM is free.
struct MemoryReading {
	static constexpr std::int64_t UNKNOWN = -1;

	std::int64_t physical = UNKNOWN;
	/// The RAM that programs can take now. What the system can give up at once, such as its cache of files, is free.
	std::int64_t physical_free = UNKNOWN;
	std::int64_t commit_limit = UNKNOWN;
	std::int64_t commit_free = UNKNOWN;

	/// How far the free memory is below its floors, in bytes. A figure that is unknown, or a floor that is not a number,
	/// is no shortage.
	MemoryShortage shortage(double physical_floor, double commit_floor) const;

	/// The reading of four raw figures. A limit that is not above 0 is unknown, and so is what is free of it.
	static MemoryReading of(std::int64_t physical, std::int64_t physical_free, std::int64_t commit_limit,
			std::int64_t commit_free);
	/// The reading of the text of Linux's `/proc/meminfo`. `overcommit` is the text of `/proc/sys/vm/overcommit_memory`:
	/// only the mode 2 holds programs to a commit limit, so in each other mode the commit figures are unknown.
	static MemoryReading of_meminfo(std::string_view meminfo, std::string_view overcommit);
};

} // namespace gubbins::logic
