#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <span>

namespace gubbins::draw {

/// The reference lines a graph draws under its data, each labelled with its value at the graph's right edge: up to
/// `MAX_GRID` grid lines at round values, and the budget line. Values are in the graph's own unit.
struct GraphGuides {
	static constexpr std::size_t MAX_GRID = 3;
	/// The grid lines' values, highest first; `count` of them are in use, the rest are 0.
	std::array<float, MAX_GRID> grid{};
	std::size_t count = 0;
	/// The budget line's value, or 0 when the graph shows none.
	float budget = 0.0f;

	bool operator==(const GraphGuides &other) const = default;
};

/// The frame times of the frame rates a player meets (10 to 240 frames a second), in milliseconds, longest first: the
/// round values a graph of times draws its grid at (8.3 ms is 120 frames a second, 16.7 ms is 60, 33.3 ms is 30).
inline constexpr std::array<float, 6> FRAME_TIME_GUIDES{ { 1000.0f / 10.0f, 1000.0f / 20.0f, 1000.0f / 30.0f,
		1000.0f / 60.0f, 1000.0f / 120.0f, 1000.0f / 240.0f } };

namespace guides_detail {

/// The grid lines of `candidates` a graph keeps: the highest first, each inside the graph (at least half a label above
/// its base, and below its top), and at least `label_px` from the budget line and from every line kept before it, so
/// no two labels overlap.
inline GraphGuides pick(float top, float height_px, float label_px, float budget_px,
		std::span<const float> candidates) {
	GraphGuides picked;
	// The candidates highest first, whatever order the caller gives them in.
	std::array<float, 8> sorted{};
	const std::size_t total = std::min(candidates.size(), sorted.size());
	std::copy_n(candidates.begin(), total, sorted.begin());
	std::sort(sorted.begin(), sorted.begin() + static_cast<std::ptrdiff_t>(total),
			[](float left, float right) { return left > right; });
	std::array<float, GraphGuides::MAX_GRID> placed{};
	for (std::size_t index = 0; index < total && picked.count < GraphGuides::MAX_GRID; ++index) {
		const float value = sorted[index];
		if (!(value > 0.0f) || !(value < top)) {
			continue;
		}
		const float at = value / top * height_px;
		if (at < label_px * 0.5f || at > height_px - 1.0f) {
			continue;
		}
		const bool crowded = (budget_px >= 0.0f && std::fabs(at - budget_px) < label_px) ||
				std::any_of(placed.begin(), placed.begin() + static_cast<std::ptrdiff_t>(picked.count),
						[at, label_px](float other) { return std::fabs(at - other) < label_px; });
		if (crowded) {
			continue;
		}
		placed[picked.count] = at;
		picked.grid[picked.count++] = value;
	}
	return picked;
}

} // namespace guides_detail

/// The guides of a graph `height_px` tall whose axis tops at `top`, with labels `label_px` tall: its budget line where
/// `budget` is above 0 and at most `top`, and grid lines from `preferred` (round values of the graph's unit, such as
/// `FRAME_TIME_GUIDES`), or from `fallback` (the axis's own nice steps) when the preferred ones keep fewer than two
/// and the fallback keeps more. Lines lie inside the graph and never closer than a label's height to another line.
inline GraphGuides choose_guides(float top, float budget, float height_px, float label_px,
		std::span<const float> preferred, std::span<const float> fallback) {
	if (!(top > 0.0f) || !(height_px > 0.0f)) {
		return {};
	}
	const bool has_budget = budget > 0.0f && budget <= top;
	const float budget_px = has_budget ? budget / top * height_px : -1.0f;
	GraphGuides guides = guides_detail::pick(top, height_px, label_px, budget_px, preferred);
	if (guides.count < 2) {
		const GraphGuides other = guides_detail::pick(top, height_px, label_px, budget_px, fallback);
		if (other.count > guides.count) {
			guides = other;
		}
	}
	guides.budget = has_budget ? budget : 0.0f;
	return guides;
}

/// Places the labels of a graph's guide lines, `label_px` tall, in a graph `height_px` tall (y down from its top):
/// each just above its line (`line_y`), or just below it where there is no room above, and hidden (`shown` false)
/// where it would overlap a label placed before it. Lines are placed in their order, so the first (the budget's) is
/// never the one hidden; a line whose `shown` is false on the way in is skipped. Lines a label's height apart can
/// still have labels that meet (one above its line, one below the line over it): this keeps them apart.
inline void place_guide_labels(std::span<const float> line_y, std::span<float> label_y, std::span<bool> shown,
		float label_px) {
	const std::size_t count = std::min({ line_y.size(), label_y.size(), shown.size() });
	for (std::size_t index = 0; index < count; ++index) {
		if (!shown[index]) {
			continue;
		}
		const float above = line_y[index] - label_px;
		const float y = above >= 0.0f ? above : line_y[index] + 1.0f;
		label_y[index] = y;
		for (std::size_t before = 0; before < index; ++before) {
			if (shown[before] && std::fabs(label_y[before] - y) < label_px) {
				shown[index] = false;
				break;
			}
		}
	}
}

/// The decimal places a guide's label shows `value` with: none for a whole number, one from 1 up (16.7), two below 1
/// (0.25).
inline int guide_precision(float value) {
	if (std::fabs(value - std::round(value)) < 0.005f) {
		return 0;
	}
	return std::fabs(value) >= 1.0f ? 1 : 2;
}

} // namespace gubbins::draw
