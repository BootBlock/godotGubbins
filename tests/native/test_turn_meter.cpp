// Pins the measurement in turns. The regressions each catches: a drift of the machine taken for a cost, a turn that
// counts frames of the state before it or of a compilation, a cost told where nothing changed more often than the
// statistics allow, and a figure that was not measured told as 0.
#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <random>
#include <span>
#include <vector>

#include "core/logic/turn_meter.h"

using namespace gubbins::logic;

namespace {

constexpr double NOT_MEASURED = std::numeric_limits<double>::quiet_NaN();

/// Plays frames until the meter is done or has a problem. `figure` gives the time of a frame in a state.
template <typename Figure>
std::size_t play(TurnMeter &meter, Figure figure, std::uint64_t compilations = 0) {
	std::size_t frames = 0;
	while (!meter.is_done() && meter.problem().empty()) {
		const double value = figure(meter.state(), frames);
		meter.on_frame(std::span<const double>(&value, 1), compilations);
		++frames;
	}
	return frames;
}

} // namespace

TEST_CASE("a change is measured against the originals on both sides of it, so a drift is no cost") {
	TurnMeter meter({ { 10, 10 }, 1, 3 });
	const std::size_t frames = play(meter, [](std::size_t state, std::size_t frame) {
		return 5.0 + 0.001 * static_cast<double>(frame) + (state == 2 ? 1.0 : 0.0);
	});
	CHECK(frames == meter.expected_frames());
	CHECK(meter.left_frames() == 0);
	const auto costs = meter.costs();
	REQUIRE(costs[0][0].cost.has_value());
	CHECK(std::abs(costs[0][0].cost->estimate) < 1e-9);
	CHECK_FALSE(costs[0][0].is_clear);
	REQUIRE(costs[1][0].cost.has_value());
	CHECK(costs[1][0].cost->estimate == doctest::Approx(1.0));
	CHECK(costs[1][0].is_clear);
}

TEST_CASE("the frames that settle after a change count neither for it nor for the original after it") {
	TurnMeter meter({ { 25 }, 1, 1 });
	std::size_t last = 0;
	std::size_t since = 0;
	const std::size_t frames = play(meter, [&](std::size_t state, std::size_t) {
		since = state == last ? since + 1 : 1;
		last = state;
		// The first 25 frames of each state are wild.
		return since <= 25 ? 1'000.0 : state == 1 ? 3.0
												 : 2.0;
	});
	CHECK(frames == meter.expected_frames());
	const TurnCost cost = meter.costs()[0][0];
	CHECK(cost.original == doctest::Approx(2.0));
	CHECK(cost.cost->estimate == doctest::Approx(1.0));
}

TEST_CASE("a turn with a compilation is repeated and counts for nothing") {
	TurnMeter meter({ { 10 }, 1, 1 });
	std::uint64_t compilations = 4;
	std::size_t frames = 0;
	while (!meter.is_done()) {
		// One compilation in the counted part of a turn of the third round.
		const bool compiles = frames == 215;
		compilations += compiles ? 1 : 0;
		const double value = compiles ? 90.0 : 2.0;
		meter.on_frame(std::span<const double>(&value, 1), compilations);
		++frames;
	}
	CHECK(frames > meter.expected_frames());
	CHECK(meter.costs()[0][0].original == doctest::Approx(2.0));
	CHECK(meter.costs()[0][0].cost->high == doctest::Approx(0.0));
}

TEST_CASE("a renderer that always compiles ends the measurement with the reason") {
	TurnMeter meter({ { 10 }, 1, 1 });
	const double value = 1.0;
	std::uint64_t compilations = 0;
	while (meter.problem().empty() && compilations < 2 * TurnMeter::MOST_PREPARED) {
		meter.on_frame(std::span<const double>(&value, 1), ++compilations);
	}
	CHECK_FALSE(meter.problem().empty());
	CHECK_FALSE(meter.is_done());
}

TEST_CASE("a figure that was not measured has no cost") {
	TurnMeter meter({ { 10 }, 2, 1 });
	for (std::size_t frame = 0; !meter.is_done(); ++frame) {
		const std::array<double, 2> values{ NOT_MEASURED, 2.0 + 0.1 * static_cast<double>(frame % 7) };
		meter.on_frame(values, 0);
	}
	const auto costs = meter.costs();
	CHECK_FALSE(costs[0][0].cost.has_value());
	CHECK_FALSE(costs[0][0].is_clear);
	CHECK(costs[0][1].cost.has_value());
}

namespace {

/// How often a measurement of `changes` changes goes wrong in the noise of a machine, out of `MEASUREMENTS`: it calls a
/// change clear that costs nothing, or it gives the first change a range without its cost `cost`. Each frame of the noise
/// follows the one before it in part, and a few are far out.
struct Wrong {
	int clear = 0;
	int ranges = 0;
};
constexpr int MEASUREMENTS = 3'000;
/// 5 % of them, and 3.5 standard deviations of that count above it.
constexpr int MOST_WRONG = 192;

Wrong wrong_of(std::size_t changes, double cost, double follows) {
	std::mt19937 random(20270101);
	std::normal_distribution<double> noise(0.0, 0.1);
	Wrong wrong;
	for (int measurement = 0; measurement < MEASUREMENTS; ++measurement) {
		TurnMeter meter({ std::vector<std::size_t>(changes, 10), 1, static_cast<std::uint32_t>(measurement + 1) });
		double carried = 0.0;
		play(meter, [&](std::size_t state, std::size_t) {
			carried = follows * carried + noise(random);
			return 8.0 + carried + (random() % 200 == 0 ? 6.0 : 0.0) + (state == 1 ? cost : 0.0);
		});
		const auto costs = meter.costs();
		wrong.clear += std::any_of(costs.begin() + (cost == 0.0 ? 0 : 1), costs.end(), [](const auto &found) { return found[0].is_clear; }) ? 1 : 0;
		const Interval range = costs[0][0].cost.value();
		wrong.ranges += range.low > cost || range.high < cost ? 1 : 0;
	}
	return wrong;
}

} // namespace

TEST_CASE("a time that is the same in every frame is an old one, and is not measured") {
	TurnMeter meter({ { 10 }, 1, 1 });
	play(meter, [](std::size_t, std::size_t) { return 0.265; });
	CHECK(meter.is_done());
	CHECK_FALSE(meter.costs()[0][0].cost.has_value());
	CHECK_FALSE(meter.costs()[0][0].is_clear);
}

TEST_CASE("changes without an effect are told as costs no more often than one measurement in twenty") {
	CHECK(wrong_of(4, 0.0, 0.8).clear <= MOST_WRONG);
	// A single change, whose rounds lie side by side: with a whole original in both of them it was 7.5 %.
	CHECK(wrong_of(1, 0.0, 0.0).clear <= MOST_WRONG);
	CHECK(wrong_of(1, 0.0, 0.5).clear <= MOST_WRONG);
}

TEST_CASE("the range of a cost has the true cost in it at least nineteen times in twenty") {
	CHECK(wrong_of(1, 0.7, 0.0).ranges <= MOST_WRONG);
	CHECK(wrong_of(3, 0.7, 0.5).ranges <= MOST_WRONG);
}
