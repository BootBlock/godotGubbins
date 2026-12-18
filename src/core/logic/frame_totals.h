#pragma once

#include <cstdint>

#include "core/logic/frame_split.h"

namespace gubbins::logic {

/// The running totals of every frame timed: how many, and the sum of each part, in milliseconds. They only ever grow,
/// so a reader keeps a copy as a mark and takes the means of the frames since it (`means_since`) with no ring, no
/// allocation and no work of its own a frame: the sampler adds each frame once, whoever reads.
struct FrameTotals {
	std::int64_t frames = 0;
	double frame_ms = 0.0;
	double physics_ms = 0.0;
	double process_ms = 0.0;
	double draw_ms = 0.0;
	double work_ms = 0.0;

	/// Adds one frame's parts.
	void add(const FrameParts &frame) {
		++frames;
		frame_ms += frame.frame_ms;
		physics_ms += frame.physics_ms;
		process_ms += frame.process_ms;
		draw_ms += frame.draw_ms;
		work_ms += frame.work_ms;
	}

	/// How many frames were added since `mark` (an earlier copy of these totals).
	std::int64_t frames_since(const FrameTotals &mark) const { return frames - mark.frames; }

	/// The mean of each part over the frames added since `mark`, written to `means`; false (and `means` untouched) when
	/// no frame was added since.
	bool means_since(const FrameTotals &mark, FrameParts &means) const {
		const std::int64_t count = frames_since(mark);
		if (count <= 0) {
			return false;
		}
		const double scale = 1.0 / static_cast<double>(count);
		means.frame_ms = (frame_ms - mark.frame_ms) * scale;
		means.physics_ms = (physics_ms - mark.physics_ms) * scale;
		means.process_ms = (process_ms - mark.process_ms) * scale;
		means.draw_ms = (draw_ms - mark.draw_ms) * scale;
		means.work_ms = (work_ms - mark.work_ms) * scale;
		return true;
	}
};

} // namespace gubbins::logic
