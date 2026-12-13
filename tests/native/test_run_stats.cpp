// Pins RunStats, the exact statistics of a bounded run. The regressions each catches: a percentile read at another
// rank than floor(count * share) (so a 99th percentile means two things), a mean or worst that ignores a frame, an
// order kept after a frame is added or the run cleared (so a figure reads frames that are gone), and a sum taken in
// another precision or order than a GDScript run's (so the two disagree in the last bit).
#include <doctest/doctest.h>

#include <cmath>
#include <cstdint>
#include <random>
#include <vector>

#include "core/logic/run_stats.h"

using gubbins::logic::RunStats;

TEST_CASE("a percentile is the frame at its rank, shortest first") {
	RunStats stats;
	for (int ms = 200; ms > 0; --ms) {
		stats.add(static_cast<float>(ms));
	}
	CHECK(stats.percentile(0.99) == 199.0f); // the 99th of 200 frames is the second longest
	CHECK(stats.percentile(0.5) == 101.0f); // the median of 200 is the 101st shortest
	CHECK(stats.percentile(0.0) == 1.0f);
	CHECK(stats.percentile(1.0) == 200.0f);

	RunStats between;
	for (int ms = 1; ms <= 150; ++ms) {
		between.add(static_cast<float>(ms));
	}
	CHECK(between.percentile(0.99) == 149.0f); // rank 148.5 of 150 takes the shorter

	RunStats few;
	for (const float ms : { 5.0f, 9.0f, 7.0f }) {
		few.add(ms);
	}
	CHECK(few.percentile(0.99) == 9.0f); // of fewer than 100 frames the 99th is the longest
}

TEST_CASE("a share outside 0 to 1, or not a number, reads the nearest end") {
	RunStats stats;
	for (const float ms : { 3.0f, 1.0f, 2.0f }) {
		stats.add(ms);
	}
	CHECK(stats.percentile(-0.5) == 1.0f);
	CHECK(stats.percentile(-3.0) == 1.0f);
	CHECK(stats.percentile(7.0) == 3.0f);
	CHECK(stats.percentile(std::nan("")) == 1.0f);
}

TEST_CASE("the sums take every frame") {
	RunStats stats;
	for (const float ms : { 4.0f, 6.0f, 20.0f }) {
		stats.add(ms);
	}
	CHECK(stats.count() == 3);
	CHECK(stats.mean() == doctest::Approx(10.0));
	CHECK(stats.worst() == 20.0f);
	CHECK(stats.best() == 4.0f);
}

TEST_CASE("a figure reads the frames as they are now") {
	RunStats stats;
	stats.add(3.0f);
	CHECK(stats.worst() == 3.0f);
	stats.add(30.0f);
	CHECK(stats.worst() == 30.0f); // a frame added after a figure was read counts
	stats.add(1.0f);
	CHECK(stats.best() == 1.0f);
	CHECK(stats.percentile(0.5) == 3.0f);
	stats.clear();
	stats.add(2.0f);
	CHECK(stats.worst() == 2.0f); // a cleared run forgets its frames
	stats.clear();
	CHECK(stats.worst() == 0.0f); // no frames read 0
	CHECK(stats.percentile(0.99) == 0.0f);
	CHECK(stats.mean() == 0.0);
}

TEST_CASE("the order kept by insertion is the order a fresh sort gives") {
	std::mt19937 random(1234);
	std::uniform_real_distribution<float> frame(0.5f, 40.0f);
	RunStats kept;
	for (int index = 0; index < 50; ++index) {
		kept.add(frame(random));
	}
	(void)kept.worst(); // sorts once; every add after this inserts in order
	for (int index = 0; index < 500; ++index) {
		kept.add(frame(random));
		if (index % 37 == 0) {
			RunStats fresh;
			for (const float ms : kept.times()) {
				fresh.add(ms);
			}
			REQUIRE(kept.ordered() == fresh.ordered());
			for (const double share : { 0.0, 0.01, 0.5, 0.9, 0.99, 0.999, 1.0 }) {
				CHECK(kept.percentile(share) == fresh.percentile(share));
			}
		}
	}
}

TEST_CASE("the mean is the 32-bit frames summed in 64 bits in the order they came") {
	// A GDScript run stores a PackedFloat32Array and sums it into a 64-bit float, first frame first: the same figure,
	// bit for bit, is the parity the suite promises.
	std::mt19937 random(99);
	std::uniform_real_distribution<double> frame(0.1, 50.0);
	RunStats stats;
	double gdscript_sum = 0.0;
	std::vector<float> stored;
	for (int index = 0; index < 10000; ++index) {
		const double ms = frame(random);
		stats.add(static_cast<float>(ms));
		stored.push_back(static_cast<float>(ms));
	}
	for (const float ms : stored) {
		gdscript_sum += static_cast<double>(ms);
	}
	CHECK(stats.total() == gdscript_sum);
	CHECK(stats.mean() == gdscript_sum / static_cast<double>(stored.size()));
}

TEST_CASE("a frame that is not a number is refused") {
	RunStats stats;
	CHECK_FALSE(stats.add(std::nanf("")));
	CHECK(stats.count() == 0);
	CHECK(stats.add(1.0f));
}

TEST_CASE("the rank rule truncates toward zero and clamps") {
	CHECK(RunStats::rank_of(200, 0.99) == 198);
	CHECK(RunStats::rank_of(150, 0.99) == 148);
	CHECK(RunStats::rank_of(3, 0.99) == 2);
	CHECK(RunStats::rank_of(1, 0.5) == 0);
	CHECK(RunStats::rank_of(10, 2.0) == 9);
}
