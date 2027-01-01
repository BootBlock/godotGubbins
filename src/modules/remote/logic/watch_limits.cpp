#include "modules/remote/logic/watch_limits.h"

#include <algorithm>

namespace gubbins::remote {

WatchLimits::WatchLimits() {
	for (std::size_t limit = 0; limit < RANGES.size(); ++limit) {
		values_[limit] = RANGES[limit].usual;
		ceilings_[limit] = RANGES[limit].highest;
	}
}

WatchLimit WatchLimits::named(std::string_view name) {
	const auto found = std::find_if(RANGES.begin(), RANGES.end(), [name](const Range &range) { return range.name == name; });
	return static_cast<WatchLimit>(found - RANGES.begin());
}

void WatchLimits::set_ceiling(WatchLimit limit, std::int64_t ceiling) {
	const auto at = static_cast<std::size_t>(limit);
	ceilings_[at] = std::clamp(ceiling, RANGES[at].lowest, RANGES[at].highest);
	values_[at] = std::min(values_[at], ceilings_[at]);
}

std::string WatchLimits::set(WatchLimit limit, std::int64_t value) {
	const auto at = static_cast<std::size_t>(limit);
	if (value < RANGES[at].lowest || value > ceilings_[at]) {
		return "`" + std::string(RANGES[at].name) + "` is from " + std::to_string(RANGES[at].lowest) + " to " + std::to_string(ceilings_[at]) +
				(is_of_project(limit) ? ". The Project Settings of this game set the highest value." : ".");
	}
	values_[at] = value;
	return {};
}

} // namespace gubbins::remote
