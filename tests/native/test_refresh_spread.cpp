// Pins RefreshSpread, which spreads a rate group's rows over the frames of its interval. The regressions each catches:
// a pass that refreshes every row in its first frame (the burst it exists to stop); a pass that drops or repeats a row;
// a pass that leaves rows past its deadline when the frame rate falls mid-pass; a frame given no row while rows are left
// and time has run out; and a restarted pass that loses the rows its predecessor had not reached.
#include <doctest/doctest.h>

#include <cstddef>
#include <cstdint>
#include <vector>

#include "core/logic/refresh_spread.h"

using gubbins::logic::RefreshSpread;

namespace {

/// Runs a pass of `rows` over an interval at the frame times `frames` (repeated), each frame told the time of the
/// frame before it (as a view knows it), and returns the rows taken a frame, up to and including the first frame at
/// or past the deadline.
std::vector<std::size_t> pass(std::size_t rows, std::int64_t interval, const std::vector<std::int64_t> &frames) {
	RefreshSpread spread;
	std::int64_t now = 1'000'000;
	spread.start(rows, now, interval);
	const std::int64_t deadline = now + interval;
	std::vector<std::size_t> taken;
	std::int64_t last_frame = frames.front();
	for (std::size_t frame = 0;; ++frame) {
		taken.push_back(spread.take(now, last_frame));
		if (now >= deadline) {
			break;
		}
		last_frame = frames[frame % frames.size()];
		now += last_frame;
	}
	return taken;
}

std::size_t total(const std::vector<std::size_t> &taken) {
	std::size_t sum = 0;
	for (const std::size_t rows : taken) {
		sum += rows;
	}
	return sum;
}

} // namespace

TEST_CASE("a pass with more frames than rows refreshes at most one row a frame, every row once") {
	const std::vector<std::size_t> taken = pass(12, 250'000, { 16'667 });
	CHECK(total(taken) == 12);
	for (const std::size_t rows : taken) {
		CHECK(rows <= 1);
	}
}

TEST_CASE("a pass with more rows than frames shares them evenly and finishes in its interval") {
	const std::vector<std::size_t> taken = pass(40, 100'000, { 16'667 });
	CHECK(total(taken) == 40);
	// Six frames fall inside the interval; the seventh, at the deadline, finds the pass done.
	REQUIRE(taken.size() == 7);
	CHECK(taken.back() == 0);
	for (std::size_t frame = 0; frame + 1 < taken.size(); ++frame) {
		CHECK(taken[frame] >= 6);
		CHECK(taken[frame] <= 7);
	}
}

TEST_CASE("a frame rate that falls mid-pass still refreshes every row by the first frame at the deadline") {
	const std::vector<std::size_t> taken = pass(16, 250'000, { 4'000, 4'000, 60'000, 90'000 });
	CHECK(total(taken) == 16);
}

TEST_CASE("past the deadline every row left is taken at once") {
	RefreshSpread spread;
	spread.start(9, 0, 100'000);
	CHECK(spread.take(0, 10'000) == 1);
	CHECK(spread.take(200'000, 10'000) == 8);
	CHECK(spread.remaining() == 0);
	CHECK(spread.take(210'000, 10'000) == 0);
}

TEST_CASE("a restarted pass covers the rows its predecessor had not reached") {
	RefreshSpread spread;
	spread.start(10, 0, 100'000);
	std::size_t first = 0;
	for (std::int64_t now = 0; now < 50'000; now += 10'000) {
		first += spread.take(now, 10'000);
	}
	CHECK(first == 5);
	spread.start(10, 50'000, 100'000);
	CHECK(spread.remaining() == 10);
}

TEST_CASE("no rows, or a zero frame time, takes nothing extra and never divides by zero") {
	RefreshSpread spread;
	spread.start(0, 0, 100'000);
	CHECK(spread.take(0, 16'000) == 0);
	spread.start(3, 0, 100'000);
	CHECK(spread.take(0, 0) == 1);
}
