// Pins the processor time of a thread. The regressions each catches: the time in which the thread did not run counted as
// its work, so that a panel shows the cost of other programs as its own; and work that is not counted, or in another unit.
#include <doctest/doctest.h>

#include <chrono>
#include <cstdint>
#include <thread>

#include "core/platform/thread_work.h"

namespace thread_work = gubbins::thread_work;

namespace {

using Clock = std::chrono::steady_clock;

std::int64_t wall_usec_since(Clock::time_point start) {
	return std::chrono::duration_cast<std::chrono::microseconds>(Clock::now() - start).count();
}

} // namespace

#if defined(_WIN32) || defined(__linux__)
TEST_CASE("a thread that does not run costs no time") {
	const thread_work::Mark start = thread_work::mark();
	std::this_thread::sleep_for(std::chrono::milliseconds(50));
	CHECK(thread_work::usec_since(start) < 5'000);
}

TEST_CASE("the work of another thread is not this one's") {
	const thread_work::Mark start = thread_work::mark();
	std::thread other([] {
		const Clock::time_point began = Clock::now();
		while (wall_usec_since(began) < 50'000) {
		}
	});
	other.join();
	CHECK(thread_work::usec_since(start) < 10'000);
}
#endif

TEST_CASE("a thread that runs costs its time, and never more than the time that passed") {
	// A busy machine can take the processor away from one run, so the best of some runs counts.
	double best = 0.0;
	for (int run = 0; run < 20 && best < 0.8; ++run) {
		const Clock::time_point began = Clock::now();
		const thread_work::Mark start = thread_work::mark();
		while (wall_usec_since(began) < 10'000) {
		}
		const std::int64_t cost = thread_work::usec_since(start);
		const std::int64_t wall = wall_usec_since(began);
		CHECK(cost <= wall + 1);
		best = static_cast<double>(cost) / static_cast<double>(wall);
	}
	CHECK(best >= 0.8);
}
