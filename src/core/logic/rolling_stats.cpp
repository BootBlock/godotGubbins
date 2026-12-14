#include "core/logic/rolling_stats.h"

#include <algorithm>
#include <cmath>
#include <limits>

#include "core/logic/run_stats.h"

namespace gubbins::logic {

RollingStats::RollingStats(std::size_t capacity) : window_(capacity), peaks_(window_.capacity()) {}

std::size_t RollingStats::bin_of(float ms) {
	const double value = static_cast<double>(ms);
	if (!(value > 0.0)) {
		return 0;
	}
	if (value < FINE_LIMIT_MS) {
		return std::min(static_cast<std::size_t>(value / FINE_WIDTH_MS), FINE_BINS - 1);
	}
	if (value < COARSE_LIMIT_MS) {
		return FINE_BINS +
			   std::min(static_cast<std::size_t>((value - FINE_LIMIT_MS) / COARSE_WIDTH_MS), COARSE_BINS - 1);
	}
	return BIN_COUNT - 1;
}

double RollingStats::bin_lower(std::size_t bin) {
	if (bin < FINE_BINS) {
		return static_cast<double>(bin) * FINE_WIDTH_MS;
	}
	if (bin < FINE_BINS + COARSE_BINS) {
		return FINE_LIMIT_MS + static_cast<double>(bin - FINE_BINS) * COARSE_WIDTH_MS;
	}
	return COARSE_LIMIT_MS;
}

double RollingStats::bin_width(std::size_t bin) {
	if (bin < FINE_BINS) {
		return FINE_WIDTH_MS;
	}
	if (bin < FINE_BINS + COARSE_BINS) {
		return COARSE_WIDTH_MS;
	}
	return std::numeric_limits<double>::infinity();
}

bool RollingStats::push(float ms) {
	if (std::isnan(ms)) {
		return false;
	}
	const bool evicts = window_.full();
	const float evicted = window_.push(ms);
	if (evicts) {
		count_in_bin(bin_of(evicted), -1);
		sum_ -= static_cast<double>(evicted);
	}
	count_in_bin(bin_of(ms), 1);
	sum_ += static_cast<double>(ms);
	if (++since_resum_ >= window_.capacity()) {
		resum();
	}

	const std::size_t size = peaks_.size();
	const std::uint64_t sequence = ++sequence_;
	// A sample older than the window leaves the front; a sample no longer than the newest leaves the back.
	if (peak_count_ > 0 && peaks_[peak_front_].sequence + size <= sequence) {
		peak_front_ = (peak_front_ + 1) % size;
		--peak_count_;
	}
	while (peak_count_ > 0 && peaks_[(peak_front_ + peak_count_ - 1) % size].value <= ms) {
		--peak_count_;
	}
	peaks_[(peak_front_ + peak_count_) % size] = Peak{ ms, sequence };
	++peak_count_;
	return true;
}

std::uint64_t RollingStats::middle_units(std::size_t bin) {
	// A fine middle is (2 bin + 1) x 0.025 ms; a coarse one is 100 ms + (2 k + 1) x 2.5 ms.
	static_assert(FINE_WIDTH_MS == 2.0 * MIDDLE_UNIT_MS && COARSE_WIDTH_MS == 200.0 * MIDDLE_UNIT_MS &&
			FINE_LIMIT_MS == 4000.0 * MIDDLE_UNIT_MS);
	if (bin < FINE_BINS) {
		return 2 * static_cast<std::uint64_t>(bin) + 1;
	}
	if (bin < FINE_BINS + COARSE_BINS) {
		return 4000 + 100 * (2 * static_cast<std::uint64_t>(bin - FINE_BINS) + 1);
	}
	return 0;
}

void RollingStats::count_in_bin(std::size_t bin, int by) {
	const std::size_t block = bin / BLOCK_BINS;
	if (by > 0) {
		++bins_[bin];
		++blocks_[block];
		block_middles_[block] += middle_units(bin);
	} else {
		--bins_[bin];
		--blocks_[block];
		block_middles_[block] -= middle_units(bin);
	}
}

void RollingStats::resum() {
	double sum = 0.0;
	for (std::size_t index = 0; index < window_.count(); ++index) {
		sum += static_cast<double>(window_.at(index));
	}
	sum_ = sum;
	since_resum_ = 0;
}

void RollingStats::clear() {
	window_.clear();
	bins_.fill(0);
	blocks_.fill(0);
	block_middles_.fill(0);
	sum_ = 0.0;
	since_resum_ = 0;
	peak_front_ = 0;
	peak_count_ = 0;
}

double RollingStats::mean() const {
	return window_.empty() ? 0.0 : sum_ / static_cast<double>(window_.count());
}

float RollingStats::worst() const {
	return peak_count_ > 0 ? peaks_[peak_front_].value : 0.0f;
}

float RollingStats::representative(std::size_t bin, float worst) const {
	if (bin == BIN_COUNT - 1) {
		return worst;
	}
	const double middle = bin_lower(bin) + bin_width(bin) * 0.5;
	return std::min(static_cast<float>(middle), worst);
}

float RollingStats::percentile(double share) const {
	const std::size_t count = window_.count();
	if (count == 0) {
		return 0.0f;
	}
	const std::size_t rank = RunStats::rank_of(count, share);
	std::size_t seen = 0;
	for (std::size_t block = 0; block < BLOCK_COUNT; ++block) {
		if (seen + blocks_[block] <= rank) {
			seen += blocks_[block];
			continue;
		}
		const std::size_t end = std::min(BIN_COUNT, (block + 1) * BLOCK_BINS);
		for (std::size_t bin = block * BLOCK_BINS; bin < end; ++bin) {
			seen += bins_[bin];
			if (seen > rank) {
				return representative(bin, worst());
			}
		}
	}
	return worst();
}

float RollingStats::low(double share) const {
	const std::size_t count = window_.count();
	if (count == 0) {
		return 0.0f;
	}
	// A share that is not a number reads the one longest sample, as a percentile's reads the shortest rank.
	const double bounded = std::isnan(share) ? 0.0 : std::clamp(share, 0.0, 1.0);
	const double wanted = std::ceil(static_cast<double>(count) * bounded);
	const std::size_t take = std::clamp<std::size_t>(static_cast<std::size_t>(wanted), 1, count);
	const float top = worst();
	std::size_t left = take;
	double sum = 0.0;
	// The highest block that holds a sample holds the worst, whose bin's middle may pass it (and the bin beyond the
	// coarse has no middle), so it is read bin by bin, as is the block the take ends in; every block between is taken
	// whole from its sum of middles.
	bool opened_top = false;
	for (std::size_t block = BLOCK_COUNT; block-- > 0 && left > 0;) {
		if (blocks_[block] == 0) {
			continue;
		}
		if (opened_top && blocks_[block] <= left) {
			sum += static_cast<double>(block_middles_[block]) * MIDDLE_UNIT_MS;
			left -= blocks_[block];
			continue;
		}
		opened_top = true;
		const std::size_t begin = block * BLOCK_BINS;
		for (std::size_t bin = std::min(BIN_COUNT, begin + BLOCK_BINS); bin-- > begin && left > 0;) {
			const std::size_t from_bin = std::min<std::size_t>(bins_[bin], left);
			sum += static_cast<double>(representative(bin, top)) * static_cast<double>(from_bin);
			left -= from_bin;
		}
	}
	return static_cast<float>(sum / static_cast<double>(take));
}

} // namespace gubbins::logic
