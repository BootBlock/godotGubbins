#include "core/logic/value_summary.h"

#include <algorithm>
#include <cmath>
#include <functional>

namespace gubbins::logic {

ValueSummary summed_up(std::vector<float> &samples, bool higher_is_worse) {
	std::erase_if(samples, [](float value) { return std::isnan(value); });
	ValueSummary summary;
	summary.samples = samples.size();
	if (samples.empty()) {
		return summary;
	}
	// The worst first, so that each statistic is the value at a place.
	if (higher_is_worse) {
		std::sort(samples.begin(), samples.end(), std::greater<>());
	} else {
		std::sort(samples.begin(), samples.end());
	}
	const std::size_t half = samples.size() / 2;
	summary.worst = samples.front();
	summary.middle = samples.size() % 2 == 1 ? samples[half] : (static_cast<double>(samples[half - 1]) + samples[half]) / 2.0;
	if (samples.size() >= FEWEST_FOR_SHARE) {
		summary.worst_share = samples[samples.size() / 100 - 1];
	}
	return summary;
}

} // namespace gubbins::logic
