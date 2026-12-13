// Pins RollingStats, the live panel's figures over a window of the newest samples. The regressions each catches: a
// percentile or low further than one bin width from the exact figure of the same window, a sample that stays counted
// after it left the window (in the histogram, the mean or the worst), a worst kept wrong as the old worst leaves, and
// rounding that builds up in the running sum over a long session.
#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <deque>
#include <numeric>
#include <random>
#include <vector>

#include "core/logic/rolling_stats.h"
#include "core/logic/run_stats.h"

using gubbins::logic::RollingStats;
using gubbins::logic::RunStats;

namespace {

/// The exact figures of `window`, by sorting a copy.
RunStats exact_of(const std::deque<float> &window) {
	RunStats exact;
	for (const float ms : window) {
		exact.add(ms);
	}
	return exact;
}

double exact_low(const std::deque<float> &window, double share) {
	std::vector<float> sorted(window.begin(), window.end());
	std::sort(sorted.begin(), sorted.end());
	const std::size_t take = std::clamp<std::size_t>(
			static_cast<std::size_t>(std::ceil(static_cast<double>(sorted.size()) * share)), 1, sorted.size());
	const double sum = std::accumulate(sorted.end() - static_cast<std::ptrdiff_t>(take), sorted.end(), 0.0);
	return sum / static_cast<double>(take);
}

} // namespace

TEST_CASE("the bins cover 0.05 ms to 100 ms, 5 ms to 1000 ms, then one bin beyond") {
	CHECK(RollingStats::bin_of(0.0f) == 0);
	CHECK(RollingStats::bin_of(-1.0f) == 0);
	CHECK(RollingStats::bin_of(0.049f) == 0);
	CHECK(RollingStats::bin_of(0.051f) == 1);
	CHECK(RollingStats::bin_of(99.99f) == RollingStats::FINE_BINS - 1);
	CHECK(RollingStats::bin_of(100.0f) == RollingStats::FINE_BINS);
	CHECK(RollingStats::bin_of(999.0f) == RollingStats::FINE_BINS + RollingStats::COARSE_BINS - 1);
	CHECK(RollingStats::bin_of(1000.0f) == RollingStats::BIN_COUNT - 1);
	CHECK(RollingStats::bin_of(1.0e9f) == RollingStats::BIN_COUNT - 1);
	for (std::size_t bin = 0; bin + 1 < RollingStats::BIN_COUNT; ++bin) {
		const double lower = RollingStats::bin_lower(bin);
		CHECK(RollingStats::bin_of(static_cast<float>(lower + RollingStats::bin_width(bin) * 0.5)) == bin);
	}
}

TEST_CASE("every figure is within one bin width of the exact figure of the same window") {
	std::mt19937 random(7);
	// Mostly smooth frames with spikes, as a game makes them; some past 100 ms to reach the coarse bins.
	std::lognormal_distribution<float> frame(2.0f, 0.35f);
	std::uniform_real_distribution<float> spike(20.0f, 400.0f);
	std::bernoulli_distribution spikes(0.02);
	constexpr std::size_t WINDOW = 500;
	RollingStats rolling(WINDOW);
	std::deque<float> window;
	for (int index = 0; index < 4000; ++index) {
		const float ms = spikes(random) ? spike(random) : frame(random);
		rolling.push(ms);
		window.push_back(ms);
		if (window.size() > WINDOW) {
			window.pop_front();
		}
		if (index % 97 != 0) {
			continue;
		}
		const RunStats exact = exact_of(window);
		REQUIRE(rolling.count() == window.size());
		CHECK(rolling.worst() == exact.worst());
		CHECK(rolling.mean() == doctest::Approx(exact.mean()).epsilon(1e-9));
		for (const double share : { 0.0, 0.01, 0.5, 0.9, 0.99, 0.999, 1.0 }) {
			const float truth = exact.percentile(share);
			const double width = RollingStats::bin_width(RollingStats::bin_of(truth));
			CHECK(std::fabs(rolling.percentile(share) - truth) <= width);
		}
		for (const double share : { 0.01, 0.001 }) {
			const double truth = exact_low(window, share);
			// Every sample counted is within its own bin's width, so the mean is within the widest bin it takes from.
			CHECK(std::fabs(rolling.low(share) - truth) <= RollingStats::COARSE_WIDTH_MS);
			if (exact.worst() < RollingStats::FINE_LIMIT_MS) {
				CHECK(std::fabs(rolling.low(share) - truth) <= RollingStats::FINE_WIDTH_MS);
			}
		}
	}
}

TEST_CASE("a sample that leaves the window leaves every figure") {
	RollingStats rolling(3);
	rolling.push(50.0f);
	rolling.push(1.0f);
	rolling.push(2.0f);
	CHECK(rolling.worst() == 50.0f);
	rolling.push(3.0f); // 50 leaves
	CHECK(rolling.count() == 3);
	CHECK(rolling.worst() == 3.0f);
	CHECK(rolling.mean() == doctest::Approx(2.0));
	CHECK(rolling.percentile(1.0) == doctest::Approx(3.0).epsilon(0.01));
	CHECK(rolling.low(0.01) == doctest::Approx(3.0).epsilon(0.01));
}

TEST_CASE("the worst stays right as each older worst leaves") {
	std::mt19937 random(3);
	std::uniform_real_distribution<float> frame(1.0f, 30.0f);
	constexpr std::size_t WINDOW = 16;
	RollingStats rolling(WINDOW);
	std::deque<float> window;
	for (int index = 0; index < 3000; ++index) {
		// Falling runs make the kept run of candidates long; rising runs empty it.
		const float ms = (index / 40) % 2 == 0 ? 100.0f - static_cast<float>(index % 40) : frame(random);
		rolling.push(ms);
		window.push_back(ms);
		if (window.size() > WINDOW) {
			window.pop_front();
		}
		REQUIRE(rolling.worst() == *std::max_element(window.begin(), window.end()));
	}
}

TEST_CASE("the running sum does not drift over a long session") {
	RollingStats rolling(100);
	for (int index = 0; index < 1'000'000; ++index) {
		rolling.push(index % 2 == 0 ? 0.1f : 1000.3f);
	}
	for (int index = 0; index < 100; ++index) {
		rolling.push(0.1f);
	}
	CHECK(rolling.mean() == doctest::Approx(static_cast<double>(0.1f)).epsilon(1e-12));
}

TEST_CASE("beyond 1000 ms a percentile reads the worst, and an empty window reads 0") {
	RollingStats rolling(4);
	CHECK(rolling.percentile(0.5) == 0.0f);
	CHECK(rolling.low(0.01) == 0.0f);
	CHECK(rolling.worst() == 0.0f);
	rolling.push(2500.0f);
	rolling.push(1500.0f);
	CHECK(rolling.percentile(1.0) == 2500.0f);
	CHECK(rolling.percentile(0.0) == 2500.0f);
	CHECK(rolling.low(std::nan("")) == 2500.0f); // a share that is not a number reads the longest
	CHECK_FALSE(rolling.push(std::nanf("")));
	CHECK(rolling.count() == 2);
	rolling.clear();
	CHECK(rolling.count() == 0);
	CHECK(rolling.worst() == 0.0f);
	rolling.push(5.0f);
	CHECK(rolling.worst() == 5.0f);
}
