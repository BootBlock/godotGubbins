// Pins the clock text a finding's moments are shown in. The regressions each catches: a tenth rounded up (a moment shown
// later than it was), seconds or minutes not padded to two digits, an hour shown as 60 minutes or more, a negative
// moment shown as a time, and a write past the caller's capacity.
#include <doctest/doctest.h>

#include <array>
#include <cstdint>
#include <string>

#include "core/logic/clock_format.h"

using gubbins::logic::format_clock;
using gubbins::logic::MAX_CLOCK_FORMATTED;

namespace {

std::string clock(std::int64_t usec) {
	std::array<char, MAX_CLOCK_FORMATTED> text{};
	return { text.data(), format_clock(usec, text.data(), text.size()) };
}

} // namespace

TEST_CASE("a moment under an hour reads minutes, seconds and a tenth") {
	CHECK(clock(0) == "0:00.0");
	CHECK(clock(7'499'999) == "0:07.4");
	CHECK(clock(61'000'000) == "1:01.0");
	CHECK(clock(3'599'999'999) == "59:59.9");
}

TEST_CASE("a moment from an hour reads hours, padded minutes, seconds and a tenth") {
	CHECK(clock(3'600'000'000) == "1:00:00.0");
	CHECK(clock(3'723'400'000) == "1:02:03.4");
	CHECK(clock(36'000'000'000LL * 10) == "100:00:00.0");
}

TEST_CASE("a moment that has not come reads as dashes") {
	CHECK(clock(-1) == "---");
}

TEST_CASE("the text never passes the caller's capacity") {
	std::array<char, 4> text{ 'x', 'x', 'x', 'x' };
	CHECK(format_clock(3'723'400'000, text.data(), 3) == 3);
	CHECK(std::string(text.data(), 3) == "1:0");
	CHECK(text[3] == 'x');
	CHECK(clock(INT64_MAX).size() < MAX_CLOCK_FORMATTED);
}
