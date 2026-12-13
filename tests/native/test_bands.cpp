// Pins band_of, the colour a value takes against its budget. The regressions each catches: a boundary value that falls
// into the worse band (or the better band past it), the two directions swapped (frames a second judged as if higher were
// worse), the warning share applied the wrong way round for frames a second, and a band given for a value or a budget
// that cannot be judged (NaN, a budget not above 0, a warning share outside (0, 1]).
#include <doctest/doctest.h>

#include <cmath>
#include <limits>

#include "core/logic/bands.h"

using gubbins::logic::Band;
using gubbins::logic::band_of;

namespace {

constexpr double NAN_VALUE = std::numeric_limits<double>::quiet_NaN();

} // namespace

TEST_CASE("where higher is worse, each boundary belongs to the better band") {
	// A 16 ms budget with a warning at 0.75 of it (12 ms); both figures are exact in binary.
	CHECK(band_of(0.0, 16.0, 0.75, true) == Band::GOOD);
	CHECK(band_of(12.0, 16.0, 0.75, true) == Band::GOOD);
	CHECK(band_of(std::nextafter(12.0, 13.0), 16.0, 0.75, true) == Band::WARNING);
	CHECK(band_of(16.0, 16.0, 0.75, true) == Band::WARNING);
	CHECK(band_of(std::nextafter(16.0, 17.0), 16.0, 0.75, true) == Band::BAD);
	CHECK(band_of(1.0e9, 16.0, 0.75, true) == Band::BAD);
}

TEST_CASE("where lower is worse, the warning starts below budget over the share") {
	// A 60 fps target with a 0.75 share: good from 80 fps, a warning from 60, bad below.
	CHECK(band_of(144.0, 60.0, 0.75, false) == Band::GOOD);
	CHECK(band_of(80.0, 60.0, 0.75, false) == Band::GOOD);
	CHECK(band_of(std::nextafter(80.0, 0.0), 60.0, 0.75, false) == Band::WARNING);
	CHECK(band_of(60.0, 60.0, 0.75, false) == Band::WARNING);
	CHECK(band_of(std::nextafter(60.0, 0.0), 60.0, 0.75, false) == Band::BAD);
	CHECK(band_of(0.0, 60.0, 0.75, false) == Band::BAD);
}

TEST_CASE("a share of 1 leaves no warning band") {
	CHECK(band_of(16.0, 16.0, 1.0, true) == Band::GOOD);
	CHECK(band_of(std::nextafter(16.0, 17.0), 16.0, 1.0, true) == Band::BAD);
	CHECK(band_of(60.0, 60.0, 1.0, false) == Band::GOOD);
	CHECK(band_of(std::nextafter(60.0, 0.0), 60.0, 1.0, false) == Band::BAD);
}

TEST_CASE("a value or a budget that cannot be judged has no band") {
	CHECK(band_of(NAN_VALUE, 16.0, 0.75, true) == Band::NONE);
	CHECK(band_of(10.0, NAN_VALUE, 0.75, true) == Band::NONE);
	CHECK(band_of(10.0, 0.0, 0.75, true) == Band::NONE);
	CHECK(band_of(10.0, -16.0, 0.75, false) == Band::NONE);
	CHECK(band_of(10.0, 16.0, 0.0, true) == Band::NONE);
	CHECK(band_of(10.0, 16.0, -0.5, true) == Band::NONE);
	CHECK(band_of(10.0, 16.0, 1.5, false) == Band::NONE);
	CHECK(band_of(10.0, 16.0, NAN_VALUE, true) == Band::NONE);
	// An infinite value is still judged: past any budget, and short of any frame rate target only when it is -inf.
	CHECK(band_of(std::numeric_limits<double>::infinity(), 16.0, 0.75, true) == Band::BAD);
	CHECK(band_of(std::numeric_limits<double>::infinity(), 60.0, 0.75, false) == Band::GOOD);
}

TEST_CASE("the band is usable in a constant expression") {
	static_assert(band_of(12.0, 16.0, 0.75, true) == Band::GOOD);
	static_assert(band_of(70.0, 60.0, 0.75, false) == Band::WARNING);
	static_assert(band_of(NAN_VALUE, 60.0, 0.75, false) == Band::NONE);
	CHECK(band_of(70.0, 60.0, 0.75, false) == Band::WARNING);
}
