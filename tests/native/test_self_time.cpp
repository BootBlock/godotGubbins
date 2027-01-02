// Pins SelfTime, a panel's own cost over the last ten seconds. The regressions each catches: a frame that still counts
// once the clock reaches the tenth whole second after it (or stops counting a second early), a slot reused ten seconds
// later that keeps the old second's frames, a long pause after which stale buckets count again, a worst that stays after
// its frame left the window, and a mean over many buckets that differs from the mean of the frames inside the window.
#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <random>
#include <utility>
#include <vector>

#include "core/logic/self_time.h"

using gubbins::logic::SelfTime;

namespace {

constexpr std::int64_t SECOND = 1'000'000;

} // namespace

TEST_CASE("an empty record reads 0") {
	SelfTime self;
	CHECK(self.mean_usec(0) == 0.0);
	CHECK(self.worst_usec(0) == 0);
	CHECK(self.frames(0) == 0);
}

TEST_CASE("the costs of no frame are not known, and the worst is never below the mean") {
	SelfTime time;
	CHECK(std::isnan(time.costs(0).mean_usec));
	CHECK(std::isnan(time.costs(0).worst_usec));
	time.add(0, 40);
	time.add(1, 100);
	CHECK(time.costs(2).mean_usec == doctest::Approx(70.0));
	CHECK(time.costs(2).worst_usec == doctest::Approx(100.0));
	// Long after the last frame nothing is known again.
	CHECK(std::isnan(time.costs(60'000'000).worst_usec));
}

TEST_CASE("a frame leaves the window exactly at the tenth whole second after its own") {
	SelfTime self;
	self.add(3 * SECOND + 400'000, 250);
	CHECK(self.frames(3 * SECOND + 400'000) == 1);
	CHECK(self.frames(13 * SECOND - 1) == 1);
	CHECK(self.mean_usec(13 * SECOND - 1) == 250.0);
	CHECK(self.worst_usec(13 * SECOND - 1) == 250);
	CHECK(self.frames(13 * SECOND) == 0);
	CHECK(self.mean_usec(13 * SECOND) == 0.0);
	CHECK(self.worst_usec(13 * SECOND) == 0);
}

TEST_CASE("a slot reused ten seconds later starts afresh") {
	SelfTime self;
	self.add(2 * SECOND, 1000);
	self.add(12 * SECOND, 10);
	CHECK(self.frames(12 * SECOND) == 1);
	CHECK(self.worst_usec(12 * SECOND) == 10);
	CHECK(self.mean_usec(12 * SECOND) == 10.0);
}

TEST_CASE("a gap longer than the window empties everything") {
	SelfTime self;
	for (std::int64_t second = 0; second < 10; ++second) {
		self.add(second * SECOND + 1, 100 + second);
	}
	REQUIRE(self.frames(9 * SECOND + 1) == 10);
	// 47 seconds on, no bucket shares a second with the window, though some share a slot.
	CHECK(self.frames(57 * SECOND) == 0);
	self.add(57 * SECOND, 5);
	CHECK(self.frames(57 * SECOND) == 1);
	CHECK(self.worst_usec(57 * SECOND) == 5);
	CHECK(self.mean_usec(57 * SECOND) == 5.0);
}

TEST_CASE("the worst leaves with its frame") {
	SelfTime self;
	self.add(0, 9000);
	self.add(4 * SECOND, 300);
	self.add(8 * SECOND, 200);
	CHECK(self.worst_usec(9 * SECOND) == 9000);
	CHECK(self.worst_usec(10 * SECOND) == 300);
	CHECK(self.worst_usec(14 * SECOND) == 200);
	CHECK(self.worst_usec(18 * SECOND) == 0);
}

TEST_CASE("the mean over many buckets matches the frames inside the window") {
	std::mt19937 random(7);
	std::uniform_int_distribution<std::int64_t> step(1'000, 40'000);
	std::uniform_int_distribution<std::int64_t> cost(0, 5'000);
	SelfTime self;
	std::vector<std::pair<std::int64_t, std::int64_t>> frames;
	std::int64_t now = 0;
	for (int index = 0; index < 4000; ++index) {
		// Now and then a pause of a few seconds, so whole buckets fall empty.
		now += index % 500 == 499 ? 4 * SECOND : step(random);
		const std::int64_t spent = cost(random);
		self.add(now, spent);
		frames.emplace_back(now, spent);

		const std::int64_t first_second = now / SECOND - 9;
		std::int64_t sum = 0;
		std::int64_t count = 0;
		std::int64_t worst = 0;
		for (const auto &[at, usec] : frames) {
			if (at / SECOND >= first_second) {
				sum += usec;
				++count;
				worst = std::max(worst, usec);
			}
		}
		REQUIRE(self.frames(now) == count);
		REQUIRE(self.worst_usec(now) == worst);
		REQUIRE(self.mean_usec(now) == doctest::Approx(static_cast<double>(sum) / static_cast<double>(count)));
	}
}

TEST_CASE("clear forgets every frame and a cost below 0 counts as 0") {
	SelfTime self;
	self.add(SECOND, 400);
	self.clear();
	CHECK(self.frames(SECOND) == 0);
	self.add(SECOND, -50);
	CHECK(self.frames(SECOND) == 1);
	CHECK(self.mean_usec(SECOND) == 0.0);
	CHECK(self.worst_usec(SECOND) == 0);
}
