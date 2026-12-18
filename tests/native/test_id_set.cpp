// Pins the set of ids the census's walk keeps. The regressions each catches: an id visited twice (a second insert that
// answers new), an id lost as the table grows, a cleared set that still holds an id, a clear that gives its table back
// (so each walk allocates again), and the empty id (0, never an object) taken as one.
#include <doctest/doctest.h>

#include <cstdint>

#include "core/logic/id_set.h"

using gubbins::logic::IdSet;

TEST_CASE("an id is new once, and found after") {
	IdSet set;
	CHECK(set.insert(42));
	CHECK_FALSE(set.insert(42));
	CHECK(set.contains(42));
	CHECK_FALSE(set.contains(43));
	CHECK(set.size() == 1);
}

TEST_CASE("the empty id is never added") {
	IdSet set;
	CHECK_FALSE(set.insert(0));
	CHECK_FALSE(set.contains(0));
	CHECK(set.size() == 0);
}

TEST_CASE("every id survives the table growing, each still new once") {
	IdSet set;
	// Ids shaped as an engine's instance ids: a slot index in the low bits and a check in the high bits.
	constexpr std::uint64_t COUNT = 5000;
	for (std::uint64_t index = 1; index <= COUNT; ++index) {
		REQUIRE(set.insert((index << 24) | index));
	}
	CHECK(set.size() == COUNT);
	CHECK(set.capacity() >= COUNT);
	for (std::uint64_t index = 1; index <= COUNT; ++index) {
		REQUIRE(set.contains((index << 24) | index));
		REQUIRE_FALSE(set.insert((index << 24) | index));
	}
	CHECK_FALSE(set.contains((COUNT + 1) << 24 | (COUNT + 1)));
}

TEST_CASE("a clear empties the set and keeps its table") {
	IdSet set;
	for (std::uint64_t id = 1; id <= 300; ++id) {
		set.insert(id);
	}
	const std::size_t capacity = set.capacity();
	set.clear();
	CHECK(set.size() == 0);
	CHECK(set.capacity() == capacity);
	for (std::uint64_t id = 1; id <= 300; ++id) {
		REQUIRE_FALSE(set.contains(id));
	}
	// A second walk of the same size reuses the table.
	for (std::uint64_t id = 1; id <= 300; ++id) {
		REQUIRE(set.insert(id));
	}
	CHECK(set.capacity() == capacity);
}
