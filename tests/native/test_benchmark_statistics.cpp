// Pins the exact rank statistics a benchmark is judged by, against the published tables. The regressions each catches:
// an interval that drops one value too many or too few (so its 95 % is another figure), a wild round that widens it where
// there are rounds enough to drop it, a p value read from the wrong tail or spoilt by ties, and a correction for the
// count that is left out or out of order.
#include <doctest/doctest.h>

#include <cmath>
#include <vector>

#include "modules/benchmark/logic/rank_statistics.h"

using namespace gubbins::benchmark;

namespace {

/// Powers of two, whose pairs all have means of their own, so the place of each bound can be told.
std::vector<double> powers(int count) {
	std::vector<double> values;
	for (int index = 0; index < count; ++index) {
		values.push_back(std::pow(2.0, index));
	}
	return values;
}

/// How many of the means of every pair of `values` lie under `bound`.
int means_under(const std::vector<double> &values, double bound) {
	int under = 0;
	for (std::size_t first = 0; first < values.size(); ++first) {
		for (std::size_t second = first; second < values.size(); ++second) {
			under += (values[first] + values[second]) / 2.0 < bound ? 1 : 0;
		}
	}
	return under;
}

/// How many differences of `after` less `before` lie under `bound`.
int differences_under(const std::vector<double> &before, const std::vector<double> &after, double bound) {
	int under = 0;
	for (const double later : after) {
		for (const double earlier : before) {
			under += later - earlier < bound ? 1 : 0;
		}
	}
	return under;
}

} // namespace

TEST_CASE("a paired interval drops as many means as the signed-rank table says") {
	// Wilcoxon's table at 5 %, two-sided: 6 rounds 0, 9 rounds 5, 20 rounds 52.
	CHECK(means_under(powers(6), centre_of(powers(6))->low) == 0);
	CHECK(means_under(powers(9), centre_of(powers(9))->low) == 5);
	CHECK(means_under(powers(20), centre_of(powers(20))->low) == 52);
	CHECK_FALSE(centre_of(powers(5)).has_value());
	CHECK_FALSE(centre_of({}).has_value());
}

TEST_CASE("an interval of two sets of runs drops as many differences as the rank-sum table says") {
	// Mann and Whitney's table at 5 %, two-sided: 4 and 4 runs 0, 5 and 5 runs 2, 9 and 9 runs 17, 6 and 9 runs 10.
	const auto under = [](int before, int after) {
		std::vector<double> later;
		for (const double value : powers(after)) {
			later.push_back(value * 1.37);
		}
		return differences_under(powers(before), later, shift_between(powers(before), later)->low);
	};
	CHECK(under(4, 4) == 0);
	CHECK(under(5, 5) == 2);
	CHECK(under(9, 9) == 17);
	CHECK(under(6, 9) == 10);
	CHECK(under(9, 6) == 10);
	CHECK_FALSE(shift_between(powers(3), powers(3)).has_value());
	CHECK_FALSE(shift_between({}, powers(9)).has_value());
}

TEST_CASE("the estimate is the shift itself, and one wild run does not move it far") {
	const std::vector<double> before{ 5.0, 5.1, 4.9, 5.05, 4.95, 5.02, 4.98, 5.03, 4.97 };
	std::vector<double> after;
	for (const double value : before) {
		after.push_back(value + 2.0);
	}
	CHECK(shift_between(before, after)->estimate == doctest::Approx(2.0));
	after[3] = 500.0;
	const Interval shift = *shift_between(before, after);
	CHECK(shift.estimate == doctest::Approx(2.0).epsilon(0.05));
	CHECK(shift.high < 3.0);
	std::vector<double> differences(9, 0.1);
	differences[0] = 90.0;
	CHECK(centre_of(differences)->estimate == doctest::Approx(0.1));
	// Nine rounds drop five means at each end, and the wild round is in nine of them: the interval must stay wide.
	CHECK(centre_of(differences)->low == doctest::Approx(0.1));
	CHECK(centre_of(differences)->high == doctest::Approx(45.05));
	// Twelve rounds drop thirteen, more than the twelve means the wild round is in.
	differences.resize(12, 0.1);
	CHECK(centre_of(differences)->high == doctest::Approx(0.1));
}

TEST_CASE("the p values are exact") {
	// All of n differences above 0: 2 of the 2^n signs are as far out.
	CHECK(signed_rank_p(std::vector<double>{ 1, 2, 3, 4, 5, 6 }) == doctest::Approx(2.0 / 64.0));
	CHECK(signed_rank_p(std::vector<double>{ -1, -2, -3, -4, -5, -6 }) == doctest::Approx(2.0 / 64.0));
	// The least one is below 0: the sums 0 and 1 from that end, 2 signs of 64, twice over.
	CHECK(signed_rank_p(std::vector<double>{ -1, 2, 3, 4, 5, 6 }) == doctest::Approx(4.0 / 64.0));
	CHECK(signed_rank_p(std::vector<double>{ -1, 1, -2, 2, -3, 3 }) == doctest::Approx(1.0));
	// 4 and 4 runs wholly apart: 2 of the 70 ways to choose 4 of 8.
	CHECK(rank_sum_p(std::vector<double>{ 1, 2, 3, 4 }, std::vector<double>{ 5, 6, 7, 8 }) == doctest::Approx(2.0 / 70.0));
	CHECK(rank_sum_p(std::vector<double>{ 5, 6, 7, 8 }, std::vector<double>{ 1, 2, 3, 4 }) == doctest::Approx(2.0 / 70.0));
	CHECK(rank_sum_p(std::vector<double>{ 1, 4 }, std::vector<double>{ 2, 3 }) == doctest::Approx(1.0));
}

TEST_CASE("ties and unchanged runs are no evidence of a change") {
	CHECK(signed_rank_p(std::vector<double>(9, 0.0)) == 1.0);
	CHECK(rank_sum_p(std::vector<double>(9, 7.0), std::vector<double>(9, 7.0)) == 1.0);
	// Six equal differences are as far out as six different ones; the 0 is left out.
	CHECK(signed_rank_p(std::vector<double>{ 3, 3, 3, 3, 3, 3, 0 }) == doctest::Approx(2.0 / 64.0));
	CHECK(rank_sum_p(std::vector<double>(4, 1.0), std::vector<double>(4, 2.0)) == doctest::Approx(2.0 / 70.0));
}

TEST_CASE("the least p value is the one of runs wholly apart") {
	CHECK(least_signed_rank_p(6) == doctest::Approx(2.0 / 64.0));
	CHECK(least_rank_sum_p(4, 4) == doctest::Approx(2.0 / 70.0));
	CHECK(least_rank_sum_p(6, 9) == doctest::Approx(2.0 / 5005.0));
	CHECK(least_signed_rank_p(0) == 1.0);
}

TEST_CASE("the rounds for a set of figures are the fewest whose least p value stands the correction") {
	CHECK(rounds_for(0) == MIN_ROUNDS);
	CHECK(rounds_for(1) == 6); // 2/64
	CHECK(rounds_for(2) == 7); // 4/64 is above 0.05, 4/128 is not
	CHECK(rounds_for(12) == 9);
	CHECK(rounds_for(17) == 10);
	CHECK(rounds_for(std::size_t{ 1 } << 40) == MAX_RUNS);
}

TEST_CASE("Holm's correction multiplies the least by the count, the next by one fewer, and never falls") {
	const std::vector<double> corrected = holm(std::vector<double>{ 0.04, 0.01, 0.03, 0.9 });
	CHECK(corrected[1] == doctest::Approx(0.04));
	CHECK(corrected[2] == doctest::Approx(0.09));
	CHECK(corrected[0] == doctest::Approx(0.09)); // 0.04 * 2 is under the last, which it may not be
	CHECK(corrected[3] == doctest::Approx(0.9));
	CHECK(holm({}).empty());
}
