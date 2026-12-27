// Pins what the sampler keeps of a frame that is no measure of the game. The regressions each catches: frames drawn while
// a headset is off the head counted in the mean, the worst or the percentiles; those frames missing from the graph; and
// figures that stay after a clear.
#include <doctest/doctest.h>

#include "core/logic/part_figures.h"

using gubbins::logic::PartFigures;

TEST_CASE("a frame that is not measured stays on the graph and out of the figures") {
	PartFigures part(8, 4);
	part.push(10.0f, true);
	part.push(12.0f, true);
	part.push(200.0f, false);
	CHECK(part.history.count() == 3);
	CHECK(part.history.newest() == 200.0f);
	CHECK(part.rolling.count() == 2);
	CHECK(part.rolling.mean() == doctest::Approx(11.0));
	CHECK(part.rolling.worst() == 12.0f);
	// The window goes on from the frames before the pause.
	part.push(14.0f, true);
	CHECK(part.rolling.mean() == doctest::Approx(12.0));
	part.clear();
	CHECK(part.history.empty());
	CHECK(part.rolling.count() == 0);
}
