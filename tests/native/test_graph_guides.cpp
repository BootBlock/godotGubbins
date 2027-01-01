// Pins the choice of a graph's guides, the labelled reference lines under its data. The regressions each catches: a
// grid line that lands on (or a label's height from) the budget line or another grid line, so two labels overlap; a
// line above the axis's top or on its base; a frame graph that loses its frame-rate lines to plain steps; a graph
// whose preferred values give no line and so shows no grid at all; a budget line drawn above the top; and a label
// with too few or too many decimal places; and two labels drawn over each other, one above its line and one below
// the line over it.
#include <doctest/doctest.h>

#include <array>
#include <cmath>
#include <cstddef>
#include <span>

#include "core/draw/graph_guides.h"

using gubbins::draw::choose_guides;
using gubbins::draw::FRAME_TIME_GUIDES;
using gubbins::draw::GraphGuides;
using gubbins::draw::guide_precision;
using gubbins::draw::place_guide_labels;

namespace {

constexpr float HEIGHT = 48.0f;
constexpr float LABEL = 14.0f;

/// Whether every pair of the guides' lines (the budget's included) lies at least a label's height apart, and every line
/// lies inside the graph.
bool spaced(const GraphGuides &guides, float top) {
	std::array<float, GraphGuides::MAX_GRID + 1> at{};
	std::size_t lines = 0;
	for (std::size_t index = 0; index < guides.count; ++index) {
		const float value = guides.grid[index];
		if (!(value > 0.0f) || !(value < top)) {
			return false;
		}
		at[lines++] = value / top * HEIGHT;
	}
	if (guides.budget > 0.0f) {
		at[lines++] = guides.budget / top * HEIGHT;
	}
	for (std::size_t first = 0; first < lines; ++first) {
		for (std::size_t second = first + 1; second < lines; ++second) {
			if (std::fabs(at[first] - at[second]) < LABEL) {
				return false;
			}
		}
	}
	return true;
}

} // namespace

TEST_CASE("a frame graph at rest shows its budget and the 120 frames a second line") {
	const std::array<float, 4> nice{ 20.0f, 15.0f, 10.0f, 5.0f };
	const GraphGuides guides = choose_guides(20.0f, 16.67f, HEIGHT, LABEL, FRAME_TIME_GUIDES, nice);
	CHECK(guides.budget == doctest::Approx(16.67f));
	REQUIRE(guides.count == 1);
	CHECK(guides.grid[0] == doctest::Approx(1000.0f / 120.0f));
	CHECK(spaced(guides, 20.0f));
}

TEST_CASE("a grid line never sits on the budget line or within a label of it") {
	// 16.7 ms is the budget itself, and 4.2 ms lies within a label of 8.3 ms.
	const GraphGuides guides = choose_guides(40.0f, 16.67f, HEIGHT, LABEL, FRAME_TIME_GUIDES, {});
	CHECK(spaced(guides, 40.0f));
	for (std::size_t index = 0; index < guides.count; ++index) {
		CHECK(guides.grid[index] != doctest::Approx(16.67f).epsilon(0.01));
	}
}

TEST_CASE("a tall graph keeps up to three frame-rate lines, highest first") {
	const GraphGuides guides = choose_guides(50.0f, 0.0f, 200.0f, LABEL, FRAME_TIME_GUIDES, {});
	REQUIRE(guides.count == 3);
	CHECK(guides.grid[0] == doctest::Approx(1000.0f / 30.0f));
	CHECK(guides.grid[1] == doctest::Approx(1000.0f / 60.0f));
	CHECK(guides.grid[2] == doctest::Approx(1000.0f / 120.0f));
	CHECK(guides.budget == 0.0f);
}

TEST_CASE("a graph whose preferred values give no line takes its nice steps") {
	// A top of 2 ms is below every frame time; given in ascending order, as GraphScale writes them.
	const std::array<float, 4> nice{ 0.5f, 1.0f, 1.5f, 2.0f };
	const GraphGuides guides = choose_guides(2.0f, 0.0f, HEIGHT, LABEL, FRAME_TIME_GUIDES, nice);
	REQUIRE(guides.count == 2);
	CHECK(guides.grid[0] == doctest::Approx(1.5f));
	CHECK(guides.grid[1] == doctest::Approx(0.5f));
	CHECK(spaced(guides, 2.0f));
}

TEST_CASE("the preferred values win a tie with the nice steps") {
	const std::array<float, 4> nice{ 10.0f, 20.0f, 30.0f, 40.0f };
	const GraphGuides guides = choose_guides(40.0f, 16.67f, HEIGHT, LABEL, FRAME_TIME_GUIDES, nice);
	REQUIRE(guides.count == 1);
	CHECK(guides.grid[0] == doctest::Approx(1000.0f / 30.0f));
}

TEST_CASE("no line lies above the top, on the base or outside a graph with no height") {
	CHECK(choose_guides(0.0f, 16.67f, HEIGHT, LABEL, FRAME_TIME_GUIDES, {}) == GraphGuides{});
	CHECK(choose_guides(20.0f, 16.67f, 0.0f, LABEL, FRAME_TIME_GUIDES, {}) == GraphGuides{});
	// A budget above the top is not drawn; a line a few pixels over the base has no room for its label.
	const GraphGuides guides = choose_guides(10.0f, 12.0f, HEIGHT, LABEL, FRAME_TIME_GUIDES, {});
	CHECK(guides.budget == 0.0f);
	for (std::size_t index = 0; index < guides.count; ++index) {
		CHECK(guides.grid[index] < 10.0f);
		CHECK(guides.grid[index] / 10.0f * HEIGHT >= LABEL * 0.5f);
	}
}

TEST_CASE("a guide's label shows whole numbers bare and frame times to a tenth") {
	CHECK(guide_precision(50.0f) == 0);
	CHECK(guide_precision(12.0f) == 0);
	CHECK(guide_precision(1000.0f / 60.0f) == 1);
	CHECK(guide_precision(2.5f) == 1);
	CHECK(guide_precision(0.25f) == 2);
}

TEST_CASE("a guide label is centred on its line, and stays inside the height of the graph") {
	const std::array<float, 3> lines{ 24.0f, 2.0f, 47.0f };
	std::array<float, 3> labels{};
	std::array<bool, 3> shown{ true, true, true };
	place_guide_labels(lines, labels, shown, HEIGHT, LABEL);
	CHECK(labels[0] == doctest::Approx(24.0f - LABEL * 0.5f));
	CHECK(labels[1] == doctest::Approx(0.0f));
	CHECK(labels[2] == doctest::Approx(HEIGHT - LABEL));
	CHECK(shown[0]);
	CHECK(shown[1]);
	CHECK(shown[2]);
}

TEST_CASE("two guide labels that would meet keep the first line's and hide the later one's") {
	// The budget at 18 px puts its label at 11; the grid line at 3 px has its label at the top, so the two would be drawn
	// over each other, though their lines are a label apart.
	const std::array<float, 2> lines{ 18.0f, 3.0f };
	std::array<float, 2> labels{};
	std::array<bool, 2> shown{ true, true };
	place_guide_labels(lines, labels, shown, HEIGHT, LABEL);
	CHECK(shown[0]);
	CHECK_FALSE(shown[1]);
}

TEST_CASE("a guide line hidden on the way in takes no room from the lines after it") {
	const std::array<float, 2> lines{ 18.0f, 18.0f };
	std::array<float, 2> labels{};
	std::array<bool, 2> shown{ false, true };
	place_guide_labels(lines, labels, shown, HEIGHT, LABEL);
	CHECK_FALSE(shown[0]);
	CHECK(shown[1]);
}
