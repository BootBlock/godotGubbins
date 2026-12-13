// Pins the machine memory reading and its schedule. The regressions each catches: RAM in use read from a free figure
// the platform did not give (or one larger than the physical memory), an absent figure read as 0 rather than unknown,
// a second read started while one is in flight, and a read started before the interval passed.
#include <doctest/doctest.h>

#include "core/logic/memory_reading.h"

using gubbins::logic::MemoryReading;
using gubbins::logic::ReadSchedule;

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

TEST_CASE("a read is due once the reading has aged past the interval, and never two at once") {
	ReadSchedule schedule(1'000'000);
	CHECK(schedule.due(0, -1)); // no reading yet
	schedule.started();
	CHECK_FALSE(schedule.due(5'000'000, -1)); // one in flight
	schedule.finished();
	CHECK_FALSE(schedule.due(1'500'000, 600'000));
	CHECK(schedule.due(1'600'000, 600'000));
}
