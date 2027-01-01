// Pins RecentMap, which keeps the shaped texts of a board. The regressions each catches: a map that grows without end
// where the texts change all the time; an entry in use that goes with the old ones, so its text is shaped again; an entry
// that moves between the generations and so loses its address while a caller reads it; and one that a clear leaves behind.
#include <doctest/doctest.h>

#include <cstddef>
#include <functional>
#include <string>

#include "core/logic/recent_map.h"

using Map = gubbins::logic::RecentMap<int, std::string, std::hash<int>>;

namespace {

constexpr std::size_t LIMIT = 8;

} // namespace

TEST_CASE("RecentMap gives back what it was given, and nothing for a key that it does not hold") {
	Map map(LIMIT);
	CHECK(map.find(1) == nullptr);
	CHECK(map.insert(1, "one") == "one");
	REQUIRE(map.find(1) != nullptr);
	CHECK(*map.find(1) == "one");
	CHECK(map.find(2) == nullptr);
	map.clear();
	CHECK(map.find(1) == nullptr);
	CHECK(map.size() == 0);
}

TEST_CASE("RecentMap never holds more than two generations") {
	Map map(LIMIT);
	for (int key = 0; key < 1000; ++key) {
		map.insert(key, std::to_string(key));
		CHECK(map.size() <= LIMIT * 2);
	}
	CHECK(map.find(0) == nullptr);
	CHECK(map.find(999) != nullptr);
}

TEST_CASE("RecentMap keeps an entry through as many others as its limit, and for ever while somebody asks for it") {
	Map map(LIMIT);
	const std::string *const used = &map.insert(-1, "used");
	map.insert(-2, "left");
	int next = 0;
	for (std::size_t added = 0; added < LIMIT; ++added) {
		map.insert(next, "");
		++next;
	}
	CHECK(map.find(-1) == used);
	for (int round = 0; round < 50; ++round) {
		for (std::size_t added = 0; added < LIMIT - 1; ++added) {
			map.insert(next, "");
			++next;
		}
		// The same address, so a caller that reads one entry while it asks for the next reads the right one.
		REQUIRE(map.find(-1) == used);
		CHECK(*used == "used");
	}
	CHECK(map.find(-2) == nullptr);
}
