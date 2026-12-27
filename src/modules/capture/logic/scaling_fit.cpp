#include "modules/capture/logic/scaling_fit.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace gubbins::capture {

ScalingFit::ScalingFit(std::size_t calls) : calls_(std::max(calls, MIN_CALLS)) {}

void ScalingFit::add(std::uint32_t elements, double ms) {
	if (elements == 0 || !(ms > 0.0)) {
		return;
	}
	calls_[next_] = Call{ elements, static_cast<float>(ms) };
	next_ = (next_ + 1) % calls_.size();
	count_ = std::min(count_ + 1, calls_.size());
	stale_ = true;
}

void ScalingFit::clear() {
	next_ = 0;
	count_ = 0;
	stale_ = true;
}

double ScalingFit::slope() const {
	if (stale_) {
		slope_ = fit();
		stale_ = false;
	}
	return slope_;
}

double ScalingFit::fit() const {
	constexpr double UNKNOWN = std::numeric_limits<double>::quiet_NaN();
	if (count_ < MIN_CALLS) {
		return UNKNOWN;
	}
	// The ring holds its newest `count_` calls from slot 0 until it is full, and every slot once it is.
	std::uint32_t fewest = std::numeric_limits<std::uint32_t>::max();
	std::uint32_t most = 0;
	double mean_x = 0.0;
	double mean_y = 0.0;
	for (std::size_t index = 0; index < count_; ++index) {
		const Call &call = calls_[index];
		fewest = std::min(fewest, call.elements);
		most = std::max(most, call.elements);
		mean_x += std::log(static_cast<double>(call.elements));
		mean_y += std::log(static_cast<double>(call.ms));
	}
	if (static_cast<double>(most) < MIN_SPAN * static_cast<double>(fewest)) {
		return UNKNOWN;
	}
	const auto calls = static_cast<double>(count_);
	mean_x /= calls;
	mean_y /= calls;
	double covariance = 0.0;
	double variance = 0.0;
	for (std::size_t index = 0; index < count_; ++index) {
		const double x = std::log(static_cast<double>(calls_[index].elements)) - mean_x;
		const double y = std::log(static_cast<double>(calls_[index].ms)) - mean_y;
		covariance += x * y;
		variance += x * x;
	}
	return variance > 0.0 ? covariance / variance : UNKNOWN;
}

} // namespace gubbins::capture
