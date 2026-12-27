// Pins PassGrammar and PassTable, which turn a frame's GPU timestamps into the time of each pass. The regressions each
// catches: two levels of one name read as one pass, a prefix that empties a name, nested or overlapping passes counted
// twice in what holds them, a pair that ends the renderer's pass around it, a pass with no end or no start given a
// time, a clock that runs back given a huge time, a pass of the last frame left standing in the next, and the
// renderer's passes taken as free when the renderer marked none.
#include <doctest/doctest.h>

#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "modules/gpu_passes/logic/pass_grammar.h"
#include "modules/gpu_passes/logic/pass_table.h"

using gubbins::gpu_passes::Mark;
using gubbins::gpu_passes::MarkKind;
using gubbins::gpu_passes::MarkName;
using gubbins::gpu_passes::PassGrammar;
using gubbins::gpu_passes::PassId;
using gubbins::gpu_passes::PassTable;
using gubbins::gpu_passes::PassTime;

namespace {

using Frame = std::vector<std::pair<std::string_view, std::uint64_t>>;

void read(PassTable &table, const Frame &frame) {
	std::vector<Mark> marks;
	for (const auto &[name, at] : frame) {
		marks.push_back({ table.intern(name), at });
	}
	table.read(marks);
}

/// What the last frame says of the pass at `path`; a pass never met reads as one not seen.
PassTime time_of(const PassTable &table, std::string_view path) {
	for (PassId pass = 0; pass < table.passes().size(); ++pass) {
		if (table.path_of(pass) == path) {
			return table.times()[pass];
		}
	}
	return {};
}

std::uint64_t known_nsec(const PassTable &table, std::string_view path) {
	const PassTime time = time_of(table, path);
	REQUIRE(time.known);
	return time.nsec;
}

} // namespace

TEST_CASE("a pair's name gives its levels, without the prefix it starts with") {
	PassGrammar grammar;
	grammar.prefix = "Kit|";
	const MarkName begin = grammar.read("Kit|Fog|march/near|begin");
	CHECK(begin.kind == MarkKind::BEGIN);
	CHECK(begin.levels == std::vector<std::string_view>{ "Fog", "march", "near" });
	CHECK(grammar.read("Fog|end").kind == MarkKind::END);
	// Nothing would be left of either, so each keeps what it has.
	CHECK(grammar.read("Kit||begin").levels == std::vector<std::string_view>{ "Kit" });
	CHECK(grammar.read("||begin").levels == std::vector<std::string_view>{ "|" });
	CHECK(grammar.read("|begin").kind == MarkKind::POINT);
}

TEST_CASE("the renderer's names are kept as written, its groups and viewport edges told apart") {
	const PassGrammar grammar;
	const MarkName shadows = grammar.read("Render Directional/SpotLight Shadows");
	CHECK(shadows.kind == MarkKind::POINT);
	CHECK(shadows.levels == std::vector<std::string_view>{ "Render Directional/SpotLight Shadows" });
	CHECK(grammar.read("> Resolve MSAA").kind == MarkKind::GROUP_OPEN);
	CHECK(grammar.read("< Resolve MSAA").kind == MarkKind::GROUP_CLOSE);
	CHECK(grammar.read("< Resolve MSAA").levels == std::vector<std::string_view>{ "Resolve MSAA" });
	CHECK(grammar.read("vp_begin_12").kind == MarkKind::EDGE);
	CHECK(grammar.read(">").levels == std::vector<std::string_view>{ "" });
}

TEST_CASE("a level's time is the union of the passes under it") {
	PassTable table;
	// Nested, overlapping, and apart: 10 to 50 and 60 to 70.
	read(table, { { "Fog|a|begin", 10 }, { "Fog|b|begin", 20 }, { "Fog|b|end", 30 }, { "Fog|c|begin", 35 },
						{ "Fog|a|end", 40 }, { "Fog|c|end", 50 }, { "Fog|a|begin", 60 }, { "Fog|a|end", 70 } });
	CHECK(known_nsec(table, "Fog/a") == 40);
	CHECK(known_nsec(table, "Fog/b") == 10);
	CHECK(known_nsec(table, "Fog/c") == 15);
	CHECK(known_nsec(table, "Fog") == 50);
	CHECK(table.frame_nsec().value_or(0) == 60);
	CHECK_FALSE(table.has_renderer_marks());
}

TEST_CASE("a pass nested in itself counts once") {
	PassTable table;
	read(table, { { "Blur|begin", 0 }, { "Blur|begin", 10 }, { "Blur|end", 20 }, { "Blur|end", 30 } });
	CHECK(known_nsec(table, "Blur") == 30);
}

TEST_CASE("a renderer's point lasts to the next point, whatever pairs are inside it") {
	PassTable table;
	read(table, { { "Frame Begin", 0 }, { "Opaque", 10 }, { "Fog|begin", 20 }, { "Fog|end", 50 }, { "Sky", 100 },
						{ "Glow|begin", 110 }, { "Tonemap", 130 }, { "Glow|end", 140 }, { "Last", 150 } });
	CHECK(table.has_renderer_marks());
	CHECK(known_nsec(table, "Opaque") == 90);
	CHECK(time_of(table, "Opaque").own_nsec == 60);
	CHECK(known_nsec(table, "Fog") == 30);
	// A pair across two points takes from each only what lies inside it.
	CHECK(known_nsec(table, "Sky") == 30);
	CHECK(time_of(table, "Sky").own_nsec == 10);
	CHECK(known_nsec(table, "Tonemap") == 20);
	CHECK(time_of(table, "Tonemap").own_nsec == 10);
	CHECK_FALSE(time_of(table, "Last").seen);
}

TEST_CASE("a group holds its points, and a viewport's edge ends one") {
	PassTable table;
	read(table, { { "Frame Begin", 0 }, { "> Resolve", 10 }, { "Colour", 12 }, { "Depth", 20 }, { "< Resolve", 25 },
						{ "Sky", 30 }, { "vp_end_1", 40 }, { "Sky", 60 }, { "> Resolve", 65 }, { "Colour", 66 },
						{ "< Other", 70 }, { "Depth", 71 }, { "End", 75 } });
	CHECK(known_nsec(table, "Resolve/Colour") == 12);
	CHECK(known_nsec(table, "Resolve/Depth") == 9);
	CHECK(known_nsec(table, "Resolve") == 21);
	CHECK(known_nsec(table, "Sky") == 15);
}

TEST_CASE("a pass without its end or its start is unknown, and so is what holds it") {
	PassTable table;
	read(table, { { "Frame Begin", 0 }, { "Fog|a|end", 5 }, { "Fog|b|begin", 10 }, { "Fog|b|end", 20 },
						{ "Glow|begin", 30 }, { "Opaque", 40 }, { "Last", 60 } });
	CHECK(time_of(table, "Fog/a").seen);
	CHECK_FALSE(time_of(table, "Fog/a").known);
	CHECK_FALSE(time_of(table, "Fog").known);
	CHECK(known_nsec(table, "Fog/b") == 10);
	CHECK(time_of(table, "Glow").seen);
	CHECK_FALSE(time_of(table, "Glow").known);
	// Which part of the renderer's pass the open pair took is unknown; the pass itself is not.
	CHECK(known_nsec(table, "Opaque") == 20);
	CHECK_FALSE(time_of(table, "Opaque").own_known);
}

TEST_CASE("a pair may be named as the engine names a viewport's marks") {
	PassTable table;
	read(table, { { "Frame Begin", 0 }, { "Opaque", 10 }, { "vp_blur|begin", 20 }, { "vp_blur|end", 25 },
						{ "Last", 40 } });
	CHECK(known_nsec(table, "vp_blur") == 5);
	CHECK(known_nsec(table, "Opaque") == 30);
}

TEST_CASE("a clock that runs back leaves the pass unknown") {
	PassTable table;
	read(table, { { "Fog|begin", 100 }, { "Fog|end", 40 }, { "Sky", 90 }, { "Opaque", 80 }, { "Last", 95 } });
	CHECK_FALSE(time_of(table, "Fog").known);
	CHECK_FALSE(time_of(table, "Sky").known);
	CHECK(known_nsec(table, "Opaque") == 15);
	CHECK_FALSE(table.frame_nsec().has_value());
}

TEST_CASE("each frame starts anew and keeps the ids") {
	PassTable table;
	read(table, { { "Fog|begin", 0 }, { "Fog|end", 10 }, { "Glow|begin", 10 } });
	const std::size_t passes = table.passes().size();
	read(table, { { "Glow|begin", 100 }, { "Glow|end", 107 } });
	CHECK(table.passes().size() == passes);
	CHECK_FALSE(time_of(table, "Fog").seen);
	CHECK(known_nsec(table, "Glow") == 7);
	read(table, {});
	CHECK_FALSE(time_of(table, "Glow").seen);
	CHECK_FALSE(table.frame_nsec().has_value());
}

TEST_CASE("a pair and a renderer's point of one name are two passes") {
	PassTable table;
	read(table, { { "Sky", 0 }, { "Sky|begin", 10 }, { "Sky|end", 20 }, { "Last", 50 } });
	REQUIRE(table.passes().size() == 2);
	CHECK(table.passes()[0].renderer != table.passes()[1].renderer);
}

TEST_CASE("PassTable: each run of each pass is kept where a reader asks for them") {
	PassTable table;
	const Frame frame{ { "Frame Begin", 0 }, { "> Shadows", 10 }, { "Cascade", 20 }, { "a|begin", 25 }, { "a|end", 30 },
		{ "< Shadows", 40 }, { "a|begin", 50 }, { "a|end", 60 }, { "b|begin", 65 }, { "Frame End", 70 } };
	read(table, frame);
	CHECK(table.spans().empty());
	table.keep_spans();
	read(table, frame);
	std::vector<std::string> runs;
	for (const gubbins::gpu_passes::PassSpan &span : table.spans()) {
		runs.push_back(table.path_of(span.pass) + ' ' + std::to_string(span.begin_nsec) + '-' + std::to_string(span.end_nsec));
	}
	// The pass that never ends has no run.
	CHECK(runs == std::vector<std::string>{ "Frame Begin 0-10", "a 25-30", "Shadows/Cascade 20-40", "Shadows 10-40", "a 50-60" });
}
