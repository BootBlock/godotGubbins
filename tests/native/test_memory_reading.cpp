// Pins the machine memory reading. The regressions each catches: RAM in use read from a free figure the platform did
// not give (or one larger than the physical memory), and an absent figure read as 0 rather than unknown.
#include <doctest/doctest.h>

#include "core/logic/memory_reading.h"

using gubbins::logic::MemoryReading;

TEST_CASE("the RAM in use is the physical less the free, both of one reading") {
	const MemoryReading reading = MemoryReading::of(16'000, 6'000, 20'000, 5);
	CHECK(reading.physical == 16'000);
	CHECK(reading.in_use == 10'000);
	CHECK(reading.available == 20'000); // the commit headroom can pass the physical memory
	CHECK(reading.taken_at_usec == 5);
}

TEST_CASE("a figure the platform does not give reads unknown") {
	const MemoryReading no_physical = MemoryReading::of(0, 6'000, -1, 0);
	CHECK(no_physical.physical == MemoryReading::UNKNOWN);
	CHECK(no_physical.in_use == MemoryReading::UNKNOWN);
	CHECK(no_physical.available == MemoryReading::UNKNOWN);
	CHECK(MemoryReading::of(16'000, -1, 0, 0).in_use == MemoryReading::UNKNOWN);
	CHECK(MemoryReading::of(16'000, 17'000, 0, 0).in_use == MemoryReading::UNKNOWN); // free past physical
	CHECK(MemoryReading::of(16'000, 0, 0, 0).available == 0);
}
