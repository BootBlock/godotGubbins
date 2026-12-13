#include "core/logic/run_stats.h"

#include <algorithm>
#include <cmath>

namespace gubbins::logic {

void RunStats::reserve(std::size_t frames) {
	times_.reserve(frames);
	sorted_.reserve(frames);
}

bool RunStats::add(float ms) {
	if (std::isnan(ms)) {
		return false;
	}
	times_.push_back(ms);
	total_ += static_cast<double>(ms);
	if (sorted_valid_) {
		sorted_.insert(std::upper_bound(sorted_.begin(), sorted_.end(), ms), ms);
	}
	return true;
}

void RunStats::clear() {
	times_.clear();
	sorted_.clear();
	total_ = 0.0;
	sorted_valid_ = false;
}

double RunStats::mean() const {
	return times_.empty() ? 0.0 : total_ / static_cast<double>(times_.size());
}

const std::vector<float> &RunStats::ordered() const {
	if (!sorted_valid_) {
		sorted_.assign(times_.begin(), times_.end());
		std::sort(sorted_.begin(), sorted_.end());
		sorted_valid_ = true;
	}
	return sorted_;
}

float RunStats::percentile(double share) const {
	const std::vector<float> &order = ordered();
	return percentile_of(order.data(), order.size(), share);
}

float RunStats::worst() const {
	return times_.empty() ? 0.0f : ordered().back();
}

float RunStats::best() const {
	return times_.empty() ? 0.0f : ordered().front();
}

std::size_t RunStats::rank_of(std::size_t count, double share) {
	const double rank = static_cast<double>(count) * share;
	if (std::isnan(rank) || rank <= 0.0) {
		return 0;
	}
	if (rank >= static_cast<double>(count - 1)) {
		return count - 1;
	}
	return static_cast<std::size_t>(rank);
}

float RunStats::percentile_of(const float *ordered, std::size_t count, double share) {
	return count == 0 ? 0.0f : ordered[rank_of(count, share)];
}

} // namespace gubbins::logic
