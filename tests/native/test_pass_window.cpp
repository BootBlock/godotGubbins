// Pins RatioHistogram and PassWindow, which keep the passes' figures while the game runs. The regressions each catches:
// a small pass told as nothing by bins too wide for it, a percentile outside 1 part in 128, a rank rule other than the
// run's, a frame that leaves the window left in a sum, a pass met late whose share forgets the frames before it, an
// unknown time counted as 0, a share given without the renderer's marks, and a level that only holds passes told as one
// that marks time.
#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string_view>
#include <utility>
#include <vector>

#include "modules/gpu_passes/logic/pass_table.h"
#include "modules/gpu_passes/logic/pass_window.h"
#include "modules/gpu_passes/logic/ratio_histogram.h"

using gubbins::gpu_passes::Mark;
using gubbins::gpu_passes::PassId;
using gubbins::gpu_passes::PassTable;
using gubbins::gpu_passes::PassWindow;
using gubbins::gpu_passes::RatioHistogram;

namespace {

using Frame = std::vector<std::pair<std::string_view, std::uint64_t>>;

void add(PassWindow &window, PassTable &table, const Frame &frame) {
	std::vector<Mark> marks;
	for (const auto &[name, at] : frame) {
		marks.push_back({ table.intern(name), at });
	}
	table.read(marks);
	window.add(table);
}

PassId pass_at(const PassTable &table, std::string_view path) {
	for (PassId pass = 0; pass < table.passes().size(); ++pass) {
		if (table.path_of(pass) == path) {
			return pass;
		}
	}
	FAIL("no such pass");
	return 0;
}

/// A frame of 10 ms with the pass `a` of `usec` microseconds.
Frame frame_of(std::uint64_t usec) {
	return { { "Frame Begin", 0 }, { "a|begin", 1000 }, { "a|end", 1000 + usec * 1000 }, { "Frame End", 10'000'000 } };
}

} // namespace

TEST_CASE("RatioHistogram: a rank is within 1 part in 128 at every size") {
	RatioHistogram histogram;
	std::vector<std::uint32_t> values;
	std::uint32_t seed = 12345;
	for (int index = 0; index < 5000; ++index) {
		seed = seed * 1664525u + 1013904223u;
		// Every size there is, from a few nanoseconds to seconds.
		values.push_back(seed >> (index % 32));
		histogram.add(values.back());
	}
	std::vector<std::uint32_t> gone(values.begin(), values.begin() + 2000);
	for (const std::uint32_t value : gone) {
		histogram.remove(value);
	}
	values.erase(values.begin(), values.begin() + 2000);
	std::sort(values.begin(), values.end());
	for (std::size_t rank = 0; rank < values.size(); rank += 7) {
		const double exact = values[rank];
		CHECK(std::abs(histogram.at_rank(rank) - exact) <= exact / 128.0);
	}
}

TEST_CASE("PassWindow: the figures are of the frames in the window") {
	PassTable table;
	PassWindow window(4);
	for (const std::uint64_t usec : { 9000u, 100u, 200u, 300u, 400u }) {
		add(window, table, frame_of(usec));
	}
	const PassId a = pass_at(table, "a");
	CHECK(window.frames() == 4);
	CHECK(window.known(a) == 4);
	CHECK(*window.mean_ms(a) == doctest::Approx(0.25));
	CHECK(*window.worst_ms(a) == doctest::Approx(0.4));
	CHECK(*window.share_percent(a) == doctest::Approx(2.5));
	// The rank rule of a run: floor(4 * 0.5) is the third shortest.
	CHECK(*window.percentile_ms(a, 0.5) == doctest::Approx(0.3).epsilon(1.0 / 128));
	CHECK(*window.percentile_ms(a, 0.0) == doctest::Approx(0.1).epsilon(1.0 / 128));

	window.clear();
	CHECK(window.frames() == 0);
	CHECK_FALSE(window.mean_ms(a).has_value());
}

TEST_CASE("PassWindow: a frame without a pass counts in its share alone") {
	PassTable table;
	PassWindow window(4);
	const Frame without{ { "Frame Begin", 0 }, { "Frame End", 10'000'000 } };
	add(window, table, without);
	add(window, table, frame_of(1000));
	add(window, table, without);
	const PassId a = pass_at(table, "a");
	CHECK(window.known(a) == 1);
	CHECK(*window.mean_ms(a) == doctest::Approx(1.0));
	// 1 ms of three frames of 10 ms, the first of them from before the pass was met.
	CHECK(*window.share_percent(a) == doctest::Approx(100.0 / 30.0));
	for (int frame = 0; frame < 4; ++frame) {
		add(window, table, without);
	}
	CHECK(window.ran(a) == 0);
	CHECK_FALSE(window.mean_ms(a).has_value());
	CHECK_FALSE(window.worst_ms(a).has_value());
	CHECK_FALSE(window.share_percent(a).has_value());
}

TEST_CASE("PassWindow: a pass that runs rarely costs less in total than a shorter one in every frame") {
	PassTable table;
	PassWindow window(8);
	for (int frame = 0; frame < 8; ++frame) {
		Frame marks = frame_of(2000);
		if (frame == 3) {
			marks.insert(marks.end() - 1, { { "bake|begin", 3'000'000 }, { "bake|end", 9'000'000 } });
		}
		add(window, table, marks);
	}
	const PassId steady = pass_at(table, "a");
	const PassId bake = pass_at(table, "bake");
	CHECK(*window.mean_ms(bake) > *window.mean_ms(steady));
	CHECK(*window.total_ms(steady) == doctest::Approx(16.0));
	CHECK(*window.total_ms(bake) == doctest::Approx(6.0));
	add(window, table, frame_of(2000));
	for (int frame = 0; frame < 3; ++frame) {
		add(window, table, frame_of(2000));
	}
	CHECK_FALSE(window.total_ms(bake).has_value());
}

TEST_CASE("PassWindow: an unknown time is no figure, and no share without the renderer's marks") {
	PassTable table;
	PassWindow window(8);
	add(window, table, { { "Frame Begin", 0 }, { "a|begin", 1000 }, { "Frame End", 10'000'000 } });
	const PassId a = pass_at(table, "a");
	CHECK(window.ran(a) == 1);
	CHECK(window.known(a) == 0);
	CHECK_FALSE(window.mean_ms(a).has_value());
	CHECK_FALSE(window.share_percent(a).has_value());

	window.clear();
	add(window, table, { { "a|begin", 0 }, { "a|end", 2'000'000 } });
	CHECK(*window.mean_ms(a) == doctest::Approx(2.0));
	CHECK_FALSE(window.share_percent(a).has_value());
}

TEST_CASE("PassTable: a level that only holds passes marks no time itself") {
	PassTable table;
	PassWindow window(2);
	add(window, table,
			{ { "Frame Begin", 0 }, { "> Shadows", 10 }, { "Cascade", 20 }, { "< Shadows", 40 }, { "water/blur|begin", 50 },
					{ "water/blur|end", 60 }, { "Frame End", 70 } });
	CHECK_FALSE(table.passes()[pass_at(table, "water")].timed);
	CHECK(table.passes()[pass_at(table, "water/blur")].timed);
	CHECK_FALSE(table.passes()[pass_at(table, "Shadows")].timed);
	CHECK(table.passes()[pass_at(table, "Shadows/Cascade")].timed);
	CHECK(window.known(pass_at(table, "water")) == 1);
}
