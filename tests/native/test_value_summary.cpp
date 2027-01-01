#include <cmath>
#include <limits>
#include <vector>

#include <doctest/doctest.h>

#include "core/logic/value_summary.h"

using gubbins::logic::FEWEST_FOR_SHARE;
using gubbins::logic::summed_up;
using gubbins::logic::ValueSummary;

TEST_CASE("a summary leaves out the worst share of too few samples") {
	std::vector<float> samples(FEWEST_FOR_SHARE - 1, 10.0f);
	samples[5] = 90.0f;
	const ValueSummary few = summed_up(samples, true);
	CHECK(few.worst == 90.0);
	CHECK(few.middle == 10.0);
	CHECK_FALSE(few.worst_share.has_value());

	// Of 300 frames, the third slowest stands for the worst 1 %.
	samples.assign(FEWEST_FOR_SHARE, 10.0f);
	samples[1] = 90.0f;
	samples[100] = 70.0f;
	samples[200] = 50.0f;
	CHECK(summed_up(samples, true).worst_share == 50.0);
}

TEST_CASE("the worst of a figure where more is better is its smallest") {
	std::vector<float> samples{ 60.0f, 20.0f, 58.0f, 62.0f };
	const ValueSummary summary = summed_up(samples, false);
	CHECK(summary.worst == 20.0);
	CHECK(summary.middle == 59.0);
}

TEST_CASE("a sample that was not measured counts for nothing") {
	const float none = std::numeric_limits<float>::quiet_NaN();
	std::vector<float> samples{ none, 3.0f, none };
	CHECK(summed_up(samples, true).samples == 1);
	CHECK(samples.size() == 1);
	samples.assign(4, none);
	const ValueSummary nothing = summed_up(samples, true);
	CHECK(nothing.samples == 0);
	CHECK_FALSE(nothing.worst.has_value());
	CHECK_FALSE(nothing.middle.has_value());
}
