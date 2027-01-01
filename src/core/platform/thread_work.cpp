#include "core/platform/thread_work.h"

#include <algorithm>
#include <chrono>
#include <cmath>

#if defined(_WIN32) && defined(_M_X64)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <intrin.h>
#elif defined(__linux__)
#include <ctime>
#endif

namespace gubbins::thread_work {

namespace {

constexpr double NS_PER_USEC = 1000.0;

/// Reads the counters of `mark`, where the system has them.
void read_counters(Mark &mark) {
#if defined(_WIN32) && defined(_M_X64)
	// Windows counts a thread in the cycles of the processor's time stamp counter, and tells no length of a cycle. The
	// same counter read beside it gives the share of the time that was the thread's.
	ULONG64 cycles = 0;
	if (QueryThreadCycleTime(GetCurrentThread(), &cycles) != 0) {
		mark.spent = cycles;
		mark.passed = __rdtsc();
	}
#elif defined(__linux__)
	timespec time{};
	if (clock_gettime(CLOCK_THREAD_CPUTIME_ID, &time) == 0) {
		mark.spent = static_cast<std::uint64_t>(time.tv_sec) * 1'000'000'000u + static_cast<std::uint64_t>(time.tv_nsec);
		mark.passed = static_cast<std::uint64_t>(mark.wall_ns);
	}
#else
	static_cast<void>(mark);
#endif
}

} // namespace

Mark mark() {
	Mark now;
	now.wall_ns = std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
	read_counters(now);
	return now;
}

std::int64_t usec_since(const Mark &start) {
	const Mark now = mark();
	const auto wall = static_cast<double>(now.wall_ns - start.wall_ns);
	const bool known = start.passed != 0 && now.passed > start.passed && now.spent >= start.spent;
	// The counters are read one after the other, so the share of a thread that never stopped can come out just over 1.
	const double share = known ?
			std::min(static_cast<double>(now.spent - start.spent) / static_cast<double>(now.passed - start.passed), 1.0) :
			1.0;
	return std::llround(wall * share / NS_PER_USEC);
}

} // namespace gubbins::thread_work
