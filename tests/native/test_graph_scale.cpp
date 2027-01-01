// Pins GraphScale, the top of a graph's vertical axis. The regressions each catches: a top that lags a rising peak, a
// top that shrinks (or grows) while the peak with headroom stays between half the top and the top, an axis that flaps
// when the peak wavers about a growth or a shrink boundary, a top that is not a nice value or falls below the floor,
// and grid lines that are not nice steps, include 0, leave out the top or overrun the caller's buffer.
#include <doctest/doctest.h>

#include <array>
#include <cmath>
#include <cstddef>
#include <limits>

#include "core/logic/graph_scale.h"

using gubbins::logic::GraphScale;

namespace {

/// Whether `value` is 1, 2, 2.5, 3, 4, 5, 6 or 8 times a power of ten, to float precision.
bool is_nice(float value) {
	const double power = std::pow(10.0, std::floor(std::log10(static_cast<double>(value)) + 1e-9));
	const double mantissa = static_cast<double>(value) / power;
	for (const double nice : { 1.0, 2.0, 2.5, 3.0, 4.0, 5.0, 6.0, 8.0, 10.0 }) {
		if (std::fabs(mantissa - nice) < 1e-5) {
			return true;
		}
	}
	return false;
}

} // namespace

TEST_CASE("nice values round up to 1, 2, 2.5, 3, 4, 5, 6 or 8 times a power of ten") {
	CHECK(GraphScale::nice_above(1.0f) == 1.0f);
	CHECK(GraphScale::nice_above(1.01f) == 2.0f);
	CHECK(GraphScale::nice_above(2.0f) == 2.0f);
	CHECK(GraphScale::nice_above(2.2f) == 2.5f);
	CHECK(GraphScale::nice_above(2.6f) == 3.0f);
	CHECK(GraphScale::nice_above(5.1f) == 6.0f);
	CHECK(GraphScale::nice_above(16.67f) == 20.0f);
	CHECK(GraphScale::nice_above(0.1f) == 0.1f);
	CHECK(GraphScale::nice_above(0.031f) == doctest::Approx(0.04f));
	CHECK(GraphScale::nice_above(999.0f) == 1000.0f);
	CHECK(GraphScale::nice_above(1000.0f) == 1000.0f);
	CHECK(GraphScale::nice_above(0.0f) == 0.0f);
	CHECK(GraphScale::nice_above(-3.0f) == 0.0f);
	CHECK(GraphScale::nice_above(std::numeric_limits<float>::quiet_NaN()) == 0.0f);
	for (float value = 0.0013f; value < 1.0e7f; value *= 1.37f) {
		const float nice = GraphScale::nice_above(value);
		REQUIRE(nice >= value);
		REQUIRE(nice < value * 2.0f + 1e-6f);
		REQUIRE(is_nice(nice));
	}
}

TEST_CASE("the top grows at once to a nice value over the peak with headroom") {
	GraphScale scale;
	CHECK(scale.top() == 1.0f);
	CHECK(scale.update(10.0f) == 20.0f); // 10.5 rounds up to 20
	CHECK(scale.update(20.0f) == 25.0f); // 21 rounds up to 25
	CHECK(scale.update(40.0f) == 50.0f); // 42 rounds up to 50
	CHECK(scale.top() == 50.0f);
}

TEST_CASE("the top holds while the peak with headroom stays between half the top and the top") {
	GraphScale scale;
	REQUIRE(scale.update(40.0f) == 50.0f);
	for (const float peak : { 47.4f, 30.0f, 23.9f, 25.0f, 47.0f }) {
		CHECK(scale.update(peak) == 50.0f);
	}
}

TEST_CASE("the top shrinks once the peak with headroom falls below half of it") {
	GraphScale scale;
	REQUIRE(scale.update(40.0f) == 50.0f);
	// 3 * 1.05 = 3.15 is below 25; the top shrinks to a nice value at or above it with headroom again (3.31).
	CHECK(scale.update(3.0f) == 4.0f);
	CHECK(scale.update(3.0f) == 4.0f);
}

TEST_CASE("a peak wavering about a boundary never makes the axis flap") {
	GraphScale scale;
	REQUIRE(scale.update(8.0f) == 10.0f);
	// About the growth boundary: 9.6 * 1.05 passes 10, 9.5 * 1.05 does not.
	const float grown = scale.update(9.6f);
	CHECK(grown == 20.0f);
	for (int index = 0; index < 20; ++index) {
		REQUIRE(scale.update(index % 2 == 0 ? 9.5f : 9.6f) == grown);
	}
	// About the shrink boundary of the grown top: 9.6 * 1.05 is just above 10 and 9.5 * 1.05 just below.
	GraphScale shrinking;
	REQUIRE(shrinking.update(17.0f) == 20.0f);
	float last = shrinking.update(9.5f);
	int changes = 0;
	for (int index = 0; index < 20; ++index) {
		const float top = shrinking.update(index % 2 == 0 ? 9.6f : 9.5f);
		changes += top != last ? 1 : 0;
		last = top;
	}
	CHECK(changes == 0);
	// Every top keeps the peak in view.
	CHECK(last >= 9.6f * GraphScale::HEADROOM);
}

TEST_CASE("the top never falls below the floor") {
	GraphScale scale(16.67f);
	CHECK(scale.top() == 20.0f);
	CHECK(scale.update(0.5f) == 20.0f);
	CHECK(scale.update(30.0f) == 40.0f);
	CHECK(scale.update(0.5f) == 20.0f);
	scale.set_floor(33.3f);
	CHECK(scale.top() == 40.0f);
	CHECK(scale.update(0.0f) == 40.0f);
	scale.set_floor(std::numeric_limits<float>::quiet_NaN());
	CHECK(scale.floor() == 1.0f);
	CHECK(scale.update(0.1f) == 1.0f);
	CHECK(scale.update(std::numeric_limits<float>::infinity()) == 1.0f);
}

TEST_CASE("grid lines are two to five nice steps up to the top") {
	std::array<float, 8> lines{};
	GraphScale scale;
	struct Expected {
		float peak;
		float top;
		std::size_t count;
	};
	for (const Expected expected : { Expected{ 0.9f, 1.0f, 5 }, Expected{ 1.5f, 2.0f, 4 }, Expected{ 2.3f, 2.5f, 5 },
				 Expected{ 2.8f, 3.0f, 3 }, Expected{ 3.5f, 4.0f, 4 }, Expected{ 4.5f, 5.0f, 5 }, Expected{ 5.5f, 6.0f, 3 },
				 Expected{ 7.0f, 8.0f, 4 }, Expected{ 80.0f, 100.0f, 5 } }) {
		GraphScale fresh(0.001f);
		REQUIRE(fresh.update(expected.peak) == expected.top);
		const std::size_t count = fresh.grid_lines(lines.data(), lines.size());
		REQUIRE(count == expected.count);
		CHECK(lines[count - 1] == doctest::Approx(expected.top));
		const float step = lines[0];
		CHECK(step > 0.0f);
		CHECK(is_nice(step));
		for (std::size_t index = 1; index < count; ++index) {
			CHECK(lines[index] - lines[index - 1] == doctest::Approx(step));
		}
	}
	// A buffer too small takes the lowest lines and no more.
	REQUIRE(scale.update(1.5f) == 2.0f);
	std::array<float, 3> small{ -1.0f, -1.0f, -1.0f };
	CHECK(scale.grid_lines(small.data(), 2) == 2);
	CHECK(small[0] == doctest::Approx(0.5f));
	CHECK(small[1] == doctest::Approx(1.0f));
	CHECK(small[2] == -1.0f);
}
