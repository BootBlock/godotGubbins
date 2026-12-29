#pragma once

#include <cstdint>
#include <string_view>

namespace gubbins::logic {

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

	/// The reading of four raw figures. A limit that is not above 0 is unknown, and so is what is free of it.
	static MemoryReading of(std::int64_t physical, std::int64_t physical_free, std::int64_t commit_limit,
			std::int64_t commit_free);
	/// The reading of the text of Linux's `/proc/meminfo`. `overcommit` is the text of `/proc/sys/vm/overcommit_memory`:
	/// only the mode 2 holds programs to a commit limit, so in each other mode the commit figures are unknown.
	static MemoryReading of_meminfo(std::string_view meminfo, std::string_view overcommit);
};

} // namespace gubbins::logic
