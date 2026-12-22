#pragma once

#include <algorithm>
#include <array>
#include <string_view>

namespace gubbins::logic {

/// The budget of `figure` while a headset refreshes each `interval_ms`, from the project's own `limit` for it and for the
/// whole frame (`frame_ms`). The frame's budget is the interval and the frame rate's follows it. Each part of the frame
/// keeps its share of the project's frame where the headset's is shorter, so a frame within every part's budget is
/// within the frame's; a longer interval loosens no part. Every other budget stays as it is.
inline double headset_budget(std::string_view figure, double limit, double frame_ms, double interval_ms) {
	constexpr std::array<std::string_view, 6> PARTS{ "draw_ms", "gpu_ms", "physics_ms", "process_ms", "render_cpu_ms",
		"work_ms" };
	if (figure == "frame_ms") {
		return interval_ms;
	}
	if (figure == "fps") {
		return 1000.0 / interval_ms;
	}
	// A project with no budget for the frame (NAN) gives its parts no share to keep.
	if (frame_ms > interval_ms && std::find(PARTS.begin(), PARTS.end(), figure) != PARTS.end()) {
		return limit * interval_ms / frame_ms;
	}
	return limit;
}

} // namespace gubbins::logic
