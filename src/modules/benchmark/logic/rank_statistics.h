#pragma once

#include <cstddef>
#include <optional>
#include <span>
#include <vector>

namespace gubbins::benchmark {

/// The chance that a 95 % interval, or a verdict of a change, is wrong where nothing changed.
inline constexpr double SIGNIFICANCE = 0.05;
/// The fewest paired rounds (or runs of one figure) whose 95 % interval has bounds: with five, even the widest covers
/// only 1 - 2/32 of the time.
inline constexpr std::size_t MIN_ROUNDS = 6;
/// The most runs a side, which bounds the work of the exact distributions.
inline constexpr std::size_t MAX_RUNS = 30;

/// An estimate and its 95 % interval.
struct Interval {
	double estimate = 0.0;
	double low = 0.0;
	double high = 0.0;
};

/// The centre of `values`: the Hodges-Lehmann estimate (the median of the means of every pair, each value with itself
/// too) and its exact interval from Wilcoxon's signed-rank test. One wild value moves the bounds by a few places at
/// most, and never widens the interval to its own size. Nothing for fewer than `MIN_ROUNDS` values.
std::optional<Interval> centre_of(std::span<const double> values);

/// How far `after` lies above `before`, two sets of runs that share no rounds: the Hodges-Lehmann shift (the median of
/// every difference between them) and its exact interval from the rank-sum test. Nothing where the sets are too small
/// for an interval.
std::optional<Interval> shift_between(std::span<const double> before, std::span<const double> after);

/// The two-sided p value of Wilcoxon's signed-rank test that `differences` centre on 0, exact, ties among them
/// included; differences of 0 are left out. 1 where every one is 0.
double signed_rank_p(std::span<const double> differences);
/// The two-sided p value of the rank-sum test that `before` and `after` are alike, exact, ties included.
double rank_sum_p(std::span<const double> before, std::span<const double> after);

/// The least p value the tests can give: for `rounds` paired rounds, and for two sets of runs.
double least_signed_rank_p(std::size_t rounds);
double least_rank_sum_p(std::size_t before, std::size_t after);
/// The fewest paired rounds that can show a change in one of `tests` figures after Holm's correction, `MAX_RUNS` at
/// most.
std::size_t rounds_for(std::size_t tests);

/// Holm's correction of `p_values` for their count, each in its own place: a value at or under `SIGNIFICANCE` is a
/// change even though so many figures were looked at.
std::vector<double> holm(std::span<const double> p_values);

/// The median of `values` (the mean of the middle two of an even count), or 0 with none.
double median_of(std::vector<double> values);

} // namespace gubbins::benchmark
