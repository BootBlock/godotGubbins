// Pins the reading of the machine's memory. The regressions each catches: a limit given as what is free (Windows' commit
// limit, which never falls); Linux's free memory without its cache of files, so that a healthy machine looks full; a
// commit limit that the kernel does not hold programs to; an absent figure read as 0 rather than unknown; and a reader
// whose figures do not follow a large allocation.
#include <doctest/doctest.h>

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <string>
#include <string_view>
#include <thread>

#include "core/logic/memory_reading.h"
#include "core/platform/machine_memory.h"

#ifdef _WIN32
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

using gubbins::logic::MemoryReading;

namespace {

constexpr std::int64_t KIB = 1024;
constexpr std::string_view MEMINFO = "MemTotal:       16000000 kB\nMemFree:          500000 kB\n"
									 "MemAvailable:   12000000 kB\nCached:         11000000 kB\n"
									 "CommitLimit:    10000000 kB\nCommitted_AS:    4000000 kB\n";

} // namespace

TEST_CASE("the video memory is short only by what is known to pass its budget") {
	using gubbins::logic::video_shortfall;
	constexpr double GIB = 1024.0 * 1024.0 * 1024.0;
	constexpr double UNKNOWN = std::numeric_limits<double>::quiet_NaN();
	CHECK(video_shortfall(3.0 * GIB, 2.0 * GIB) == 1024LL * 1024 * 1024);
	CHECK(video_shortfall(2.0 * GIB, 2.0 * GIB) == 0);
	CHECK(video_shortfall(1.0 * GIB, 2.0 * GIB) == 0);
	CHECK(video_shortfall(3.0 * GIB, UNKNOWN) == 0);
	CHECK(video_shortfall(UNKNOWN, 2.0 * GIB) == 0);
	CHECK(video_shortfall(3.0 * GIB, 0.0) == 0);
}

TEST_CASE("a memory figure that the system does not give is unknown, and 0 is a figure") {
	const MemoryReading none = MemoryReading::of(0, 6'000, -1, 5);
	CHECK(none.physical == MemoryReading::UNKNOWN);
	CHECK(none.physical_free == MemoryReading::UNKNOWN);
	CHECK(none.commit_limit == MemoryReading::UNKNOWN);
	CHECK(none.commit_free == MemoryReading::UNKNOWN);
	CHECK(MemoryReading::of(16'000, -1, 1, 1).physical_free == MemoryReading::UNKNOWN);
	CHECK(MemoryReading::of(16'000, 17'000, 1, 1).physical_free == MemoryReading::UNKNOWN); // more than there is
	CHECK(MemoryReading::of(16'000, 0, 20'000, 0).physical_free == 0);
	CHECK(MemoryReading::of(16'000, 0, 20'000, 0).commit_free == 0);
}

TEST_CASE("Linux's cache of files is free memory") {
	const MemoryReading reading = MemoryReading::of_meminfo(MEMINFO, "0\n");
	CHECK(reading.physical == 16'000'000 * KIB);
	CHECK(reading.physical_free == 12'000'000 * KIB);
	// A kernel before 3.14 has no such line.
	const MemoryReading old = MemoryReading::of_meminfo("MemTotal: 16000000 kB\nMemFree: 500000 kB\n", "0\n");
	CHECK(old.physical == 16'000'000 * KIB);
	CHECK(old.physical_free == MemoryReading::UNKNOWN);
}

TEST_CASE("Linux has a commit limit only where the kernel holds programs to it") {
	for (const std::string_view overcommit : { "0\n", "1\n", "" }) {
		CAPTURE(overcommit);
		CHECK(MemoryReading::of_meminfo(MEMINFO, overcommit).commit_limit == MemoryReading::UNKNOWN);
		CHECK(MemoryReading::of_meminfo(MEMINFO, overcommit).commit_free == MemoryReading::UNKNOWN);
	}
	const MemoryReading strict = MemoryReading::of_meminfo(MEMINFO, "2\n");
	CHECK(strict.commit_limit == 10'000'000 * KIB);
	CHECK(strict.commit_free == 6'000'000 * KIB);
	CHECK(MemoryReading::of_meminfo("CommitLimit: 100 kB\nCommitted_AS: 130 kB\n", "2").commit_free == 0);
	CHECK(MemoryReading::of_meminfo("CommitLimit: 100 kB\n", "2").commit_free == MemoryReading::UNKNOWN);
}

TEST_CASE("a machine is short of the memory that misses the most of its floor, and never of an unknown one") {
	const MemoryReading reading = MemoryReading::of(16'000, 300, 20'000, 100);
	CHECK(reading.shortage(200.0, 100.0).shortfall == 0); // at the floor is enough
	CHECK(reading.shortage(200.0, 100.0).free < 0);
	CHECK(reading.shortage(350.0, 0.0).shortfall == 50);
	CHECK(reading.shortage(350.0, 0.0).free == 300);
	CHECK(reading.shortage(350.0, 500.0).shortfall == 400);
	CHECK(reading.shortage(350.0, 500.0).free == 100);
	CHECK(reading.shortage(std::numeric_limits<double>::quiet_NaN(), 0.0).shortfall == 0);
	CHECK(MemoryReading().shortage(500.0, 500.0).shortfall == 0);
}

#if defined(_WIN32) || defined(__linux__)
TEST_CASE("the system gives its memory") {
	const MemoryReading reading = gubbins::machine_memory::read();
	CHECK(reading.physical > 0);
	CHECK(reading.physical_free > 0);
	CHECK(reading.physical_free < reading.physical);
#ifdef _WIN32
	CHECK(reading.commit_limit >= reading.physical);
	CHECK(reading.commit_free > 0);
	CHECK(reading.commit_free < reading.commit_limit);
#endif
}
#endif

#ifdef _WIN32
// By hand, as it takes 4 GiB for a moment: gubbins_native_tests --no-skip -tc="both free figures fall*"
TEST_CASE("both free figures fall with a large allocation, the physical one as its pages are touched" * doctest::skip()) {
	constexpr std::int64_t SIZE = 4LL * 1024 * 1024 * 1024;
	// What the other programs may take or give back meanwhile.
	constexpr std::int64_t OTHERS = SIZE / 4;
	const auto within = [](std::int64_t value, std::int64_t wanted) {
		return value > wanted - OTHERS && value < wanted + OTHERS;
	};
	const MemoryReading before = gubbins::machine_memory::read();
	auto *memory = static_cast<volatile char *>(
			VirtualAlloc(nullptr, static_cast<SIZE_T>(SIZE), MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE));
	REQUIRE(memory != nullptr);
	const MemoryReading committed = gubbins::machine_memory::read();
	for (std::int64_t at = 0; at < SIZE; at += 4096) {
		memory[at] = 1;
	}
	const MemoryReading touched = gubbins::machine_memory::read();
	VirtualFree(const_cast<char *>(memory), 0, MEM_RELEASE);
	const MemoryReading after = gubbins::machine_memory::read();
	const auto show = [](const char *when, const MemoryReading &reading) {
		MESSAGE(std::string(when) << ": physical free " << reading.physical_free << " of " << reading.physical << ", commit free "
					 << reading.commit_free << " of " << reading.commit_limit);
	};
	show("before", before);
	show("committed", committed);
	show("touched", touched);
	show("after", after);
	CHECK(within(before.commit_free - committed.commit_free, SIZE));
	CHECK(within(before.physical_free - committed.physical_free, 0));
	CHECK(within(before.physical_free - touched.physical_free, SIZE));
	CHECK(within(before.commit_free - after.commit_free, 0));
	CHECK(within(before.physical_free - after.physical_free, 0));
}
#endif
