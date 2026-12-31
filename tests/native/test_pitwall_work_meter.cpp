// Pins when a game that does not answer counts as busy. The regressions each catches: a game that only reads its files, or whose
// launcher ended, is called quiet, and one whose main thread waits for a lock is called busy because of its other threads.
#include <doctest/doctest.h>

#include <chrono>

#include "pitwall/work_meter.h"

using namespace gubbins::pitwall;
using namespace std::chrono_literals;

TEST_CASE("a game is busy while it uses the processor or reads files, and else quiet since then") {
	const WorkMeter::Time began{};
	WorkMeter meter(began);
	meter.add({ 1s, 0 }, began + 2s);
	CHECK(meter.quiet() == 0ms);
	// Reads alone.
	meter.add({ 1s, 50'000'000 }, began + 4s);
	CHECK(meter.quiet() == 0ms);
	// What the sound of a game that hangs uses.
	meter.add({ 1s + 40ms, 50'000'100 }, began + 6s);
	meter.add({ 1s + 80ms, 50'000'200 }, began + 9s);
	CHECK(meter.quiet() == 5s);
	CHECK(meter.work().processor == 1s + 80ms);
	meter.add({ 2s, 50'000'200 }, began + 11s);
	CHECK(meter.quiet() == 0ms);
}

TEST_CASE("a process that is gone with its part of the work makes no work, and a look that comes too soon counts nothing") {
	const WorkMeter::Time began{};
	WorkMeter meter(began);
	meter.add({ 3s, 9'000'000 }, began + 2s);
	meter.add({ 1s, 1'000'000 }, began + 4s);
	CHECK(meter.quiet() == 2s);
	meter.add({ 9s, 9'000'000 }, began + 4s + 10ms);
	CHECK(meter.quiet() == 2s);
	meter.add({ 1s + 500ms, 1'000'000 }, began + 6s);
	CHECK(meter.quiet() == 0ms);
}
