// Pins FixedRing, a graph's history. The regressions each catches: the oldest sample not giving way to the newest, a
// read that indexes past the samples held after a wrap, a gap pushed twice or onto an empty ring, and a peak that
// counts a gap.
#include <doctest/doctest.h>

#include <cmath>

#include "core/logic/fixed_ring.h"

using gubbins::logic::FixedRing;

TEST_CASE("the newest samples are kept, oldest first, across a wrap") {
	FixedRing ring(3);
	CHECK(ring.empty());
	CHECK(std::isnan(ring.newest()));
	CHECK(std::isnan(ring.push(1.0f)));
	ring.push(2.0f);
	ring.push(3.0f);
	CHECK(ring.full());
	CHECK(ring.push(4.0f) == 1.0f); // the oldest gives way and is handed back
	CHECK(ring.count() == 3);
	CHECK(ring.at(0) == 2.0f);
	CHECK(ring.at(2) == 4.0f);
	CHECK(ring.newest() == 4.0f);
	float copied[3] = {};
	ring.copy_to(copied);
	CHECK(copied[0] == 2.0f);
	CHECK(copied[1] == 3.0f);
	CHECK(copied[2] == 4.0f);
}

TEST_CASE("a gap is one break, and the peak passes over it") {
	FixedRing ring(5);
	ring.push_gap();
	CHECK(ring.count() == 0); // no gap before the first sample
	ring.push(7.0f);
	ring.push_gap();
	ring.push_gap();
	CHECK(ring.count() == 2); // one gap, however often asked
	CHECK(std::isnan(ring.newest()));
	ring.push(3.0f);
	CHECK(ring.peak() == 7.0f);
}

TEST_CASE("a ring cleared keeps its size, and a ring of 0 holds one") {
	FixedRing ring(2);
	ring.push(1.0f);
	ring.clear();
	CHECK(ring.count() == 0);
	CHECK(ring.capacity() == 2);
	CHECK(ring.peak() == 0.0f);
	FixedRing least(0);
	CHECK(least.capacity() == 1);
}
