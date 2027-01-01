// Where the cards of a page go. The regressions it catches: a card cut at half the width, a line with an empty half, and
// two cards that overlap.
#include <doctest/doctest.h>

#include <array>

#include "core/logic/card_flow.h"

using gubbins::logic::CardBlock;
using gubbins::logic::flow_cards;

namespace {

constexpr float GAP = 8.0f;
constexpr float LEAST_HALF = 150.0f;

CardBlock card(float least_width) {
	return { .height = 50.0f, .below = GAP, .least_width = least_width };
}

} // namespace

TEST_CASE("two cards that fit share a line, and the last one alone takes the whole of it") {
	std::array blocks{ card(100.0f), card(100.0f), card(100.0f) };
	CHECK(flow_cards(blocks, 408.0f, GAP, LEAST_HALF) == doctest::Approx(108.0f));
	CHECK(blocks[0].width == doctest::Approx(200.0f));
	CHECK(blocks[1].x == doctest::Approx(208.0f));
	CHECK(blocks[1].y == doctest::Approx(0.0f));
	CHECK(blocks[2].y == doctest::Approx(58.0f));
	CHECK(blocks[2].width == doctest::Approx(408.0f));
}

TEST_CASE("a card too wide for half a line takes a line, and so does the one before it") {
	std::array blocks{ card(100.0f), card(300.0f), card(100.0f) };
	flow_cards(blocks, 408.0f, GAP, LEAST_HALF);
	CHECK(blocks[0].width == doctest::Approx(408.0f));
	CHECK(blocks[1].width == doctest::Approx(408.0f));
	CHECK(blocks[2].y == doctest::Approx(116.0f));
}

TEST_CASE("a card alone on its line takes its one-line form only where that fits") {
	CardBlock fits = card(100.0f);
	fits.line_height = 30.0f;
	fits.line_width = 408.0f;
	CardBlock too_wide = fits;
	too_wide.line_width = 409.0f;
	// Neither shares a line, because each needs more than half of it.
	fits.least_width = too_wide.least_width = 300.0f;
	std::array blocks{ fits, too_wide };
	CHECK(flow_cards(blocks, 408.0f, GAP, LEAST_HALF) == doctest::Approx(88.0f));
	CHECK(blocks[0].in_line);
	CHECK_FALSE(blocks[1].in_line);
	CHECK(blocks[1].y == doctest::Approx(38.0f));
}

TEST_CASE("two cards that share a line stay as tall as each other") {
	CardBlock block = card(100.0f);
	block.line_height = 30.0f;
	block.line_width = 150.0f;
	std::array blocks{ block, block };
	CHECK(flow_cards(blocks, 408.0f, GAP, LEAST_HALF) == doctest::Approx(50.0f));
	CHECK_FALSE(blocks[0].in_line);
	CHECK_FALSE(blocks[1].in_line);
}

TEST_CASE("a narrow page has one column") {
	std::array blocks{ card(60.0f), card(60.0f) };
	CHECK(flow_cards(blocks, 248.0f, GAP, LEAST_HALF) == doctest::Approx(108.0f));
	CHECK(blocks[1].x == doctest::Approx(0.0f));
}

TEST_CASE("a heading parts the cards, and has no space above it at the top of the page") {
	const CardBlock heading{ .height = 20.0f, .above = 16.0f, .whole = true };
	std::array blocks{ heading, card(60.0f), heading, card(60.0f) };
	flow_cards(blocks, 408.0f, GAP, LEAST_HALF);
	CHECK(blocks[1].y == doctest::Approx(20.0f));
	CHECK(blocks[2].y == doctest::Approx(94.0f));
}
