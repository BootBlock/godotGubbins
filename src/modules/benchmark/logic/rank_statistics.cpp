#include "modules/benchmark/logic/rank_statistics.h"

#include <algorithm>
#include <cmath>
#include <numeric>
#include <utility>

namespace gubbins::benchmark {

namespace {

/// Twice the rank of each of `values` among them, smallest first, in `values`' order: equal values share the mean of
/// their ranks, which twice over is whole.
std::vector<std::size_t> doubled_ranks(std::span<const double> values) {
	std::vector<std::size_t> order(values.size());
	std::iota(order.begin(), order.end(), std::size_t{ 0 });
	std::sort(order.begin(), order.end(), [&](std::size_t a, std::size_t b) { return values[a] < values[b]; });
	std::vector<std::size_t> ranks(values.size());
	for (std::size_t first = 0; first < order.size();) {
		std::size_t end = first + 1;
		while (end < order.size() && values[order[end]] == values[order[first]]) {
			++end;
		}
		// The ranks first + 1 to end, whose mean doubled is their ends' sum.
		for (std::size_t at = first; at < end; ++at) {
			ranks[order[at]] = first + 1 + end;
		}
		first = end;
	}
	return ranks;
}

/// Twice the ranks 1 to `count`, as values with no ties have.
std::vector<std::size_t> plain_ranks(std::size_t count) {
	std::vector<std::size_t> ranks(count);
	for (std::size_t index = 0; index < count; ++index) {
		ranks[index] = 2 * (index + 1);
	}
	return ranks;
}

/// How many subsets of `ranks` have each sum.
std::vector<double> subset_sums(std::span<const std::size_t> ranks) {
	std::vector<double> counts(std::accumulate(ranks.begin(), ranks.end(), std::size_t{ 0 }) + 1, 0.0);
	counts[0] = 1.0;
	for (const std::size_t rank : ranks) {
		for (std::size_t sum = counts.size(); sum-- > rank;) {
			counts[sum] += counts[sum - rank];
		}
	}
	return counts;
}

/// How many subsets of `size` of `ranks` have each sum.
std::vector<double> sized_subset_sums(std::span<const std::size_t> ranks, std::size_t size) {
	const std::size_t width = std::accumulate(ranks.begin(), ranks.end(), std::size_t{ 0 }) + 1;
	std::vector<std::vector<double>> counts(size + 1, std::vector<double>(width, 0.0));
	counts[0][0] = 1.0;
	for (const std::size_t rank : ranks) {
		for (std::size_t taken = size; taken > 0; --taken) {
			for (std::size_t sum = rank; sum < width; ++sum) {
				counts[taken][sum] += counts[taken - 1][sum - rank];
			}
		}
	}
	return std::move(counts[size]);
}

/// The two-sided p value of the sum `seen` in the distribution `counts`: twice its smaller tail.
double two_sided(const std::vector<double> &counts, std::size_t seen) {
	const auto at = counts.begin() + static_cast<std::ptrdiff_t>(seen);
	const double below = std::accumulate(counts.begin(), at + 1, 0.0);
	const double above = std::accumulate(at, counts.end(), 0.0);
	const double all = below + above - *at;
	return std::min(1.0, 2.0 * std::min(below, above) / all);
}

/// How many values an interval drops at each end: the most whose chance is at most half of `SIGNIFICANCE`, counted in
/// steps of a whole rank (two of the doubled) from the least sum `counts` has. Nothing where even none is too likely.
std::optional<std::size_t> dropped(const std::vector<double> &counts, std::size_t least) {
	const double limit = std::accumulate(counts.begin(), counts.end(), 0.0) * SIGNIFICANCE / 2.0;
	double below = counts[least];
	if (below > limit) {
		return std::nullopt;
	}
	std::size_t critical = 0;
	for (std::size_t sum = least + 2; sum < counts.size() && below + counts[sum] <= limit; sum += 2) {
		below += counts[sum];
		++critical;
	}
	return critical;
}

/// The median of `sorted` and the values `drop` places in from its ends.
Interval interval_of(std::vector<double> sorted, std::size_t drop) {
	std::sort(sorted.begin(), sorted.end());
	const double low = sorted[drop];
	const double high = sorted[sorted.size() - 1 - drop];
	return { median_of(std::move(sorted)), low, high };
}

} // namespace

double median_of(std::vector<double> values) {
	if (values.empty()) {
		return 0.0;
	}
	std::sort(values.begin(), values.end());
	const std::size_t middle = values.size() / 2;
	return values.size() % 2 == 1 ? values[middle] : (values[middle - 1] + values[middle]) / 2.0;
}

std::optional<Interval> centre_of(std::span<const double> values) {
	if (values.size() < MIN_ROUNDS) {
		return std::nullopt;
	}
	const std::optional<std::size_t> drop = dropped(subset_sums(plain_ranks(values.size())), 0);
	if (!drop.has_value()) {
		return std::nullopt;
	}
	std::vector<double> means;
	means.reserve(values.size() * (values.size() + 1) / 2);
	for (std::size_t first = 0; first < values.size(); ++first) {
		for (std::size_t second = first; second < values.size(); ++second) {
			means.push_back((values[first] + values[second]) / 2.0);
		}
	}
	return interval_of(std::move(means), *drop);
}

std::optional<Interval> shift_between(std::span<const double> before, std::span<const double> after) {
	if (before.empty() || after.empty()) {
		return std::nullopt;
	}
	const std::size_t size = after.size();
	const std::optional<std::size_t> drop =
			dropped(sized_subset_sums(plain_ranks(before.size() + size), size), size * (size + 1));
	if (!drop.has_value()) {
		return std::nullopt;
	}
	std::vector<double> differences;
	differences.reserve(before.size() * size);
	for (const double later : after) {
		for (const double earlier : before) {
			differences.push_back(later - earlier);
		}
	}
	return interval_of(std::move(differences), *drop);
}

double signed_rank_p(std::span<const double> differences) {
	std::vector<double> sizes;
	std::vector<bool> positive;
	for (const double difference : differences) {
		if (difference != 0.0) {
			sizes.push_back(std::abs(difference));
			positive.push_back(difference > 0.0);
		}
	}
	if (sizes.empty()) {
		return 1.0;
	}
	const std::vector<std::size_t> ranks = doubled_ranks(sizes);
	std::size_t seen = 0;
	for (std::size_t index = 0; index < ranks.size(); ++index) {
		seen += positive[index] ? ranks[index] : 0;
	}
	return two_sided(subset_sums(ranks), seen);
}

double rank_sum_p(std::span<const double> before, std::span<const double> after) {
	if (before.empty() || after.empty()) {
		return 1.0;
	}
	std::vector<double> all(before.begin(), before.end());
	all.insert(all.end(), after.begin(), after.end());
	const std::vector<std::size_t> ranks = doubled_ranks(all);
	const auto later = ranks.begin() + static_cast<std::ptrdiff_t>(before.size());
	const std::size_t seen = std::accumulate(later, ranks.end(), std::size_t{ 0 });
	return two_sided(sized_subset_sums(ranks, after.size()), seen);
}

double least_signed_rank_p(std::size_t rounds) {
	return std::min(1.0, 2.0 / std::pow(2.0, static_cast<double>(rounds)));
}

double least_rank_sum_p(std::size_t before, std::size_t after) {
	double ways = 1.0;
	for (std::size_t taken = 1; taken <= after; ++taken) {
		ways *= static_cast<double>(before + taken) / static_cast<double>(taken);
	}
	return std::min(1.0, 2.0 / ways);
}

std::size_t rounds_for(std::size_t tests) {
	std::size_t rounds = MIN_ROUNDS;
	while (rounds < MAX_RUNS && least_signed_rank_p(rounds) * static_cast<double>(tests) > SIGNIFICANCE) {
		++rounds;
	}
	return rounds;
}

std::vector<double> holm(std::span<const double> p_values) {
	std::vector<std::size_t> order(p_values.size());
	std::iota(order.begin(), order.end(), std::size_t{ 0 });
	std::sort(order.begin(), order.end(), [&](std::size_t a, std::size_t b) { return p_values[a] < p_values[b]; });
	std::vector<double> corrected(p_values.size());
	double most = 0.0;
	for (std::size_t place = 0; place < order.size(); ++place) {
		const double raised = p_values[order[place]] * static_cast<double>(order.size() - place);
		most = std::max(most, std::min(1.0, raised));
		corrected[order[place]] = most;
	}
	return corrected;
}

} // namespace gubbins::benchmark
