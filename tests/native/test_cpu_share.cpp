// Pins the processor shares the counters read. The regressions each catches: a process's share not divided by the
// logical processors (one busy core read as 100 % of an eight-core machine); a span with no time passed, or a counter
// that ran backwards (reset or wrapped), read as a number rather than unknown; a share past 100 % or below 0 shown
// unclamped; the machine's busy time counting the idle or the I/O wait; and the first reading of a process's span
// read as a share although no span had begun (the process's or the machine's).
#include <doctest/doctest.h>

#include <cmath>
#include <cstdint>
#include <limits>

#include "modules/counters/logic/cpu_share.h"

using gubbins::counters::busy_share;
using gubbins::counters::machine_share;
using gubbins::counters::MachineShare;
using gubbins::counters::process_share;
using gubbins::counters::ProcessShare;

TEST_CASE("a process's share is its processor time over the wall time of every logical processor") {
	CHECK(process_share(1'000, 1'000, 8) == doctest::Approx(12.5)); // one core busy of eight
	CHECK(process_share(4'000, 1'000, 8) == doctest::Approx(50.0));
	CHECK(process_share(500, 1'000, 1) == doctest::Approx(50.0));
	CHECK(process_share(0, 1'000, 4) == doctest::Approx(0.0));
}

TEST_CASE("a span with no time, no processors or a counter run backwards has no share") {
	CHECK(std::isnan(process_share(100, 0, 8)));
	CHECK(std::isnan(process_share(100, -5, 8)));
	CHECK(std::isnan(process_share(100, 1'000, 0)));
	CHECK(std::isnan(process_share(-1, 1'000, 8)));
	CHECK(std::isnan(process_share(1, std::numeric_limits<std::int64_t>::max(), 8))); // the total would overflow
	CHECK(std::isnan(busy_share(10, 0)));
}

TEST_CASE("a share is clamped to 0 to 100") {
	CHECK(process_share(9'000, 1'000, 8) == doctest::Approx(100.0)); // sampled across a span edge
	CHECK(busy_share(150, 100) == doctest::Approx(100.0));
}

TEST_CASE("the machine's busy time is the total less the idle and the I/O wait") {
	CHECK(machine_share(1'000, 600, 100) == doctest::Approx(30.0));
	CHECK(machine_share(1'000, 1'000, 0) == doctest::Approx(0.0));
	CHECK(std::isnan(machine_share(1'000, -1, 0)));
	CHECK(std::isnan(machine_share(1'000, 600, -1)));
	CHECK(std::isnan(machine_share(1'000, 900, 200))); // idle and wait past the total: a counter reset
	CHECK(std::isnan(machine_share(0, 0, 0)));
}

TEST_CASE("each reading closes the span the last opened; the first has none") {
	ProcessShare share;
	CHECK(std::isnan(share.next(5'000, 10'000, 4)));
	CHECK(share.next(7'000, 11'000, 4) == doctest::Approx(50.0));
	CHECK(std::isnan(share.next(6'000, 12'000, 4))); // the processor time ran backwards
	CHECK(share.next(6'400, 13'000, 4) == doctest::Approx(10.0)); // the backwards reading still opened the span
}

TEST_CASE("each machine reading closes the span the last opened; the first has none") {
	MachineShare share;
	CHECK(std::isnan(share.next(10'000, 6'000, 1'000)));
	CHECK(share.next(11'000, 6'600, 1'100) == doctest::Approx(30.0)); // 300 busy of 1000
	CHECK(std::isnan(share.next(12'000, 7'500, 1'000))); // the I/O wait ran backwards
	CHECK(share.next(13'000, 8'000, 1'000) == doctest::Approx(50.0)); // the backwards reading still opened the span
}
