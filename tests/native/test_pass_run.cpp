// Pins PassRun, the bounded run a GPU pass recording keeps. The regressions each catches: a frame's marks counted twice
// when the device gives them again, a frame passed over in silence, warm-up frames in the figures, a pass that did not
// run given as 0 ms in its statistics or as unknown, an unknown time of a pass or of a frame
// counted as 0, a pass met late lined up with the wrong frames, a share given where the marks do not span the
// frame, and a frame drawn while a headset is not in use counted for the run, for its warm-up or as missed.
#include <doctest/doctest.h>

#include <cmath>
#include <cstdint>
#include <string_view>
#include <utility>
#include <vector>

#include "modules/gpu_passes/logic/pass_run.h"
#include "modules/gpu_passes/logic/pass_table.h"

using gubbins::gpu_passes::Mark;
using gubbins::gpu_passes::PassRun;
using gubbins::gpu_passes::PassTable;
using gubbins::gpu_passes::SampleState;

namespace {

constexpr std::uint64_t MSEC = 1'000'000;

struct Recording {
	PassTable table;
	PassRun run;

	bool frame(std::uint64_t number, const std::vector<std::pair<std::string_view, std::uint64_t>> &marks) {
		std::vector<Mark> read;
		for (const auto &[name, at] : marks) {
			read.push_back({ table.intern(name), at * MSEC });
		}
		table.read(read);
		return run.add(table, number, read.size());
	}
};

} // namespace

TEST_CASE("a frame counts once, after the warm-up, and one passed over is missed") {
	Recording recording;
	recording.run.start(3, 2);
	CHECK(recording.frame(10, { { "Fog|begin", 0 }, { "Fog|end", 90 } }));
	CHECK(recording.frame(15, { { "Fog|begin", 0 }, { "Fog|end", 90 } }));
	CHECK(recording.run.frames() == 0);
	CHECK(recording.frame(16, { { "Fog|begin", 0 }, { "Fog|end", 1 } }));
	CHECK_FALSE(recording.frame(16, { { "Fog|begin", 0 }, { "Fog|end", 50 } }));
	CHECK(recording.frame(19, { { "Fog|begin", 0 }, { "Fog|end", 3 } }));
	CHECK(recording.run.missed() == 2);
	CHECK(recording.frame(20, { { "Fog|begin", 0 }, { "Fog|end", 2 } }));
	CHECK(recording.run.full());
	CHECK_FALSE(recording.frame(21, { { "Fog|begin", 0 }, { "Fog|end", 9 } }));
	CHECK(recording.run.stats(0).count() == 3);
	CHECK(recording.run.stats(0).worst() == doctest::Approx(3.0));
	CHECK(recording.run.stats(0).percentile(0.5) == doctest::Approx(2.0));
	CHECK(recording.run.most_marks() == 2);
}

TEST_CASE("a frame left out counts neither for the run, nor for its warm-up, nor as missed") {
	Recording recording;
	recording.run.start(2, 1);
	CHECK(recording.run.leave_out(1));
	CHECK(recording.frame(2, { { "Fog|begin", 0 }, { "Fog|end", 90 } }));
	CHECK(recording.run.frames() == 0);
	CHECK(recording.frame(3, { { "Fog|begin", 0 }, { "Fog|end", 1 } }));
	CHECK(recording.run.leave_out(4));
	CHECK_FALSE(recording.run.leave_out(4));
	CHECK(recording.run.missed() == 0);
	// Frame 5 was lost, with no word of whether the headset was in use.
	CHECK(recording.run.leave_out(6));
	CHECK(recording.run.missed() == 1);
	CHECK(recording.run.frames() == 1);
	CHECK(recording.frame(7, { { "Fog|begin", 0 }, { "Fog|end", 3 } }));
	CHECK(recording.run.full());
	CHECK_FALSE(recording.run.leave_out(8));
	CHECK(recording.run.missed() == 1);
	CHECK(recording.run.stats(0).worst() == doctest::Approx(3.0));
}

TEST_CASE("a pass that did not run is absent, one that could not be told is unknown, and neither is 0 ms") {
	Recording recording;
	recording.run.start(4, 0);
	recording.frame(1, {});
	recording.frame(2, { { "Fog|begin", 0 }, { "Fog|end", 4 } });
	recording.frame(3, { { "Fog|begin", 0 } });
	recording.frame(4, {});
	REQUIRE(recording.run.passes() == 1);
	CHECK(recording.run.sample(0, 0).state == SampleState::ABSENT);
	CHECK(recording.run.sample(0, 1).state == SampleState::KNOWN);
	CHECK(recording.run.sample(0, 1).ms == doctest::Approx(4.0));
	CHECK(recording.run.sample(0, 2).state == SampleState::UNKNOWN);
	CHECK(std::isnan(recording.run.sample(0, 2).own_ms));
	CHECK(recording.run.count(0, SampleState::ABSENT) == 2);
	CHECK(recording.run.count(0, SampleState::UNKNOWN) == 1);
	CHECK(recording.run.stats(0).count() == 1);
	CHECK(recording.run.stats(0).mean() == doctest::Approx(4.0));
}

TEST_CASE("a frame whose clock ran back has no time, and leaves the figures alone") {
	Recording recording;
	recording.run.start(3, 0);
	recording.frame(1, { { "Frame Begin", 0 }, { "Sky", 4 }, { "End", 10 } });
	recording.frame(2, { { "Frame Begin", 50 }, { "Sky", 54 }, { "End", 10 } });
	recording.frame(3, { { "Frame Begin", 0 }, { "Sky", 4 }, { "End", 10 } });
	REQUIRE(recording.run.frame_samples().size() == 3);
	CHECK(std::isnan(recording.run.frame_samples()[1]));
	CHECK(recording.run.frame_samples()[2] == doctest::Approx(10.0));
	CHECK(recording.run.frame_stats().count() == 2);
	CHECK(recording.run.frame_stats().mean() == doctest::Approx(10.0));
	const gubbins::gpu_passes::PassId sky = recording.table.passes()[0].name == "Sky" ? 0 : 1;
	REQUIRE(recording.run.share(sky).has_value());
	CHECK(*recording.run.share(sky) == doctest::Approx(0.6));
}

TEST_CASE("a share needs the renderer's marks in every frame, and counts the frames a pass did not run in") {
	Recording recording;
	recording.run.start(2, 0);
	recording.frame(1, { { "Frame Begin", 0 }, { "Fog|begin", 2 }, { "Fog|end", 4 }, { "End", 10 } });
	recording.frame(2, { { "Frame Begin", 0 }, { "End", 10 } });
	REQUIRE(recording.run.has_renderer_marks());
	// Fog was named before the renderer's passes were met, so it is the first pass.
	REQUIRE(recording.table.passes()[0].name == "Fog");
	REQUIRE(recording.run.share(0).has_value());
	CHECK(*recording.run.share(0) == doctest::Approx(0.1));

	recording.run.start(2, 0);
	recording.frame(3, { { "Frame Begin", 0 }, { "End", 10 } });
	recording.frame(4, { { "Fog|begin", 2 }, { "Fog|end", 4 } });
	CHECK_FALSE(recording.run.has_renderer_marks());
	CHECK_FALSE(recording.run.share(0).has_value());
}
