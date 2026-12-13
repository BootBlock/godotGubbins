// Pins the probe counts. The regressions each catches: a probe turned off under a second holder, a probe left on after
// its last holder let go, an unbalanced release that turns a probe off or goes below zero, and one key's holders
// counted against another's.
#include <doctest/doctest.h>

#include <cstdint>

#include "core/logic/probe_counts.h"

using gubbins::logic::KeyedProbeCounts;
using gubbins::logic::ProbeChange;
using gubbins::logic::ProbeCount;

TEST_CASE("the first holder turns a probe on and the last turns it off") {
	ProbeCount count;
	CHECK(count.acquire() == ProbeChange::TURNED_ON);
	CHECK(count.acquire() == ProbeChange::HELD);
	CHECK(count.release() == ProbeChange::HELD);
	CHECK(count.on());
	CHECK(count.release() == ProbeChange::TURNED_OFF);
	CHECK_FALSE(count.on());
	CHECK(count.release() == ProbeChange::UNBALANCED);
	CHECK(count.acquire() == ProbeChange::TURNED_ON); // an unbalanced release did not go below zero
}

TEST_CASE("each key keeps its own holders") {
	KeyedProbeCounts<std::uint64_t> counts;
	CHECK(counts.acquire(1) == ProbeChange::TURNED_ON);
	CHECK(counts.acquire(2) == ProbeChange::TURNED_ON);
	CHECK(counts.acquire(1) == ProbeChange::HELD);
	CHECK(counts.keys_on() == 2);
	CHECK(counts.release(2) == ProbeChange::TURNED_OFF);
	CHECK_FALSE(counts.on(2));
	CHECK(counts.on(1));
	CHECK(counts.release(2) == ProbeChange::UNBALANCED);
	CHECK(counts.release(1) == ProbeChange::HELD);
	CHECK(counts.release(1) == ProbeChange::TURNED_OFF);
	CHECK(counts.keys_on() == 0);
}
