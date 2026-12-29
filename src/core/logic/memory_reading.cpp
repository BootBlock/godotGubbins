#include "core/logic/memory_reading.h"

#include <algorithm>
#include <cmath>
#include <optional>

#include "core/logic/keyed_lines.h"

namespace gubbins::logic {

namespace {

/// What is free of `limit`, or unknown where one of the two is.
std::int64_t free_of(std::int64_t limit, std::int64_t free) {
	return limit > 0 && free >= 0 && free <= limit ? free : MemoryReading::UNKNOWN;
}

} // namespace

std::int64_t video_shortfall(double used, double budget) {
	return budget > 0.0 && used > budget ? static_cast<std::int64_t>(std::ceil(used - budget)) : 0;
}

MemoryShortage MemoryReading::shortage(double physical_floor, double commit_floor) const {
	MemoryShortage shortage;
	const auto judge = [&shortage](std::int64_t free, double floor) {
		if (free == UNKNOWN || !(static_cast<double>(free) < floor)) {
			return;
		}
		const auto missing = static_cast<std::int64_t>(std::ceil(floor - static_cast<double>(free)));
		if (missing > shortage.shortfall) {
			shortage = { missing, free };
		}
	};
	judge(physical_free, physical_floor);
	judge(commit_free, commit_floor);
	return shortage;
}

MemoryReading MemoryReading::of(std::int64_t physical, std::int64_t physical_free, std::int64_t commit_limit,
		std::int64_t commit_free) {
	MemoryReading reading;
	reading.physical = physical > 0 ? physical : UNKNOWN;
	reading.physical_free = free_of(physical, physical_free);
	reading.commit_limit = commit_limit > 0 ? commit_limit : UNKNOWN;
	reading.commit_free = free_of(commit_limit, commit_free);
	return reading;
}

MemoryReading MemoryReading::of_meminfo(std::string_view meminfo, std::string_view overcommit) {
	const auto field = [meminfo](std::string_view key) { return find_kib_field(meminfo, key).value_or(UNKNOWN); };
	std::int64_t commit_limit = UNKNOWN;
	std::int64_t commit_free = UNKNOWN;
	if (overcommit.starts_with('2')) {
		commit_limit = field("CommitLimit");
		const std::int64_t committed = field("Committed_AS");
		if (committed != UNKNOWN) {
			// The kernel's own processes may pass the limit.
			commit_free = std::max<std::int64_t>(commit_limit - committed, 0);
		}
	}
	return of(field("MemTotal"), field("MemAvailable"), commit_limit, commit_free);
}

} // namespace gubbins::logic
