#pragma once

#include <cstdint>

namespace gubbins::advisor {

/// When a measurement that is asked once a frame has seen enough: its time has passed, and with it the least frames
/// that give its figures. Time alone is not enough: one long frame can take all of it, and a recording that begins at
/// the end of a frame has then no frame to read.
class MeasuringWindow {
public:
	/// Opens it at `now_usec`, for `usec` microseconds and `frames` frames at least.
	void open(std::int64_t now_usec, std::int64_t usec, std::int32_t frames) {
		due_usec_ = now_usec + usec;
		frames_left_ = frames;
	}

	/// Counts the frame that ended before `now_usec`; true once the window is complete.
	bool frame(std::int64_t now_usec) {
		if (frames_left_ > 0) {
			--frames_left_;
		}
		return frames_left_ == 0 && now_usec >= due_usec_;
	}

private:
	std::int64_t due_usec_ = 0;
	std::int32_t frames_left_ = 0;
};

} // namespace gubbins::advisor
