// Pins which rows of figures have a picture. The regression it catches: the first row after a minimised window is restored,
// which has frames from before, shown as measured and told as an event.
#include <doctest/doctest.h>

#include <optional>

#include "core/logic/drawn_window.h"

using gubbins::logic::DrawnWindow;
using gubbins::logic::Undrawn;

TEST_CASE("the row in which a minimised window is restored has no picture") {
	DrawnWindow drawn;
	drawn.start(std::nullopt);
	drawn.next(std::nullopt);
	CHECK_FALSE(drawn.why().has_value());
	drawn.next(Undrawn::MINIMISED);
	CHECK(drawn.why() == Undrawn::MINIMISED);
	// Restored since the last row.
	drawn.next(std::nullopt);
	CHECK(drawn.why() == Undrawn::MINIMISED);
	drawn.next(std::nullopt);
	CHECK_FALSE(drawn.why().has_value());
}

TEST_CASE("the first row has no picture where the window was minimised as it began") {
	DrawnWindow drawn;
	drawn.start(Undrawn::MINIMISED);
	drawn.next(std::nullopt);
	CHECK(drawn.why() == Undrawn::MINIMISED);
	// A new start forgets the time before it.
	drawn.next(Undrawn::MINIMISED);
	drawn.start(std::nullopt);
	drawn.next(std::nullopt);
	CHECK_FALSE(drawn.why().has_value());
}
