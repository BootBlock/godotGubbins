#include "modules/xr/logic/refresh_interval.h"

#include <cmath>
#include <limits>

namespace gubbins::xr {

bool RefreshInterval::set_rate(double hertz) {
	const std::int64_t before = nanoseconds();
	const bool known = std::isfinite(hertz) && hertz > 0.0;
	rate_ = known ? hertz : 0.0;
	rate_ns_ = known ? static_cast<std::int64_t>(std::llround(1e9 / hertz)) : 0;
	return nanoseconds() != before;
}

bool RefreshInterval::offer_period(std::int64_t period_ns) {
	if (period_ns <= 0 || (shortest_ns_ > 0 && period_ns >= shortest_ns_ - shortest_ns_ / JITTER_SHARE)) {
		return false;
	}
	const std::int64_t before = nanoseconds();
	shortest_ns_ = period_ns;
	return nanoseconds() != before;
}

std::int32_t late_refreshes(std::int64_t advance_ns, std::int64_t interval_ns) {
	if (interval_ns <= 0 || advance_ns <= interval_ns + interval_ns / 2) {
		return 0;
	}
	const std::int64_t refreshes = (advance_ns + interval_ns / 2) / interval_ns;
	const std::int64_t late = refreshes > 1 ? refreshes - 1 : 1;
	constexpr std::int64_t MOST = std::numeric_limits<std::int32_t>::max();
	return static_cast<std::int32_t>(late < MOST ? late : MOST);
}

} // namespace gubbins::xr
