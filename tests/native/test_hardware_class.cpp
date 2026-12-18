// Pins the hardware classes a prompt states. The regressions each catches: a memory tier that names the exact figure,
// or that puts a 16 GiB machine (which reads a little under 16) in the 32 GiB tier, or 16.5 GiB in the 16 GiB tier; an
// unknown reading given a tier; and a vendor read from a model name wrongly (a Radeon taken for other, a word inside
// another, "Intel" inside a longer word) or a model given in place of its vendor.
#include <doctest/doctest.h>

#include <cstdint>

#include "modules/guide/logic/hardware_class.h"

using gubbins::guide::hardware_vendor;
using gubbins::guide::memory_tier_gib;

namespace {

constexpr std::int64_t GIB = 1024LL * 1024 * 1024;

} // namespace

TEST_CASE("memory is the smallest tier that holds it") {
	CHECK_FALSE(memory_tier_gib(-1).has_value());
	CHECK_FALSE(memory_tier_gib(0).has_value());
	CHECK(memory_tier_gib(3 * GIB) == 4);
	CHECK(memory_tier_gib(16 * GIB - 200 * 1024 * 1024) == 16);
	CHECK(memory_tier_gib(16 * GIB) == 16);
	CHECK(memory_tier_gib(16 * GIB + GIB / 2) == 32);
	CHECK(memory_tier_gib(256 * GIB) == 256);
	CHECK(memory_tier_gib(300 * GIB) == 512);
}

TEST_CASE("a vendor is read from a model or vendor name, as a word") {
	CHECK(hardware_vendor("AMD Ryzen 9 7950X 16-Core Processor") == "AMD");
	CHECK(hardware_vendor("Intel(R) Core(TM) i7-12700K") == "Intel");
	CHECK(hardware_vendor("NVIDIA Corporation") == "NVIDIA");
	CHECK(hardware_vendor("AMD Radeon(TM) Graphics") == "AMD");
	CHECK(hardware_vendor("ATI Technologies Inc.") == "AMD");
	CHECK(hardware_vendor("Apple M2 Pro") == "Apple");
	CHECK(hardware_vendor("Qualcomm Technologies") == "Qualcomm");
	CHECK(hardware_vendor("ARM") == "ARM");
	CHECK(hardware_vendor("Intellisense Widgets") == "other");
	CHECK(hardware_vendor("Pharmatic") == "other");
	CHECK(hardware_vendor("") == "other");
}
