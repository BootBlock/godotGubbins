#pragma once

#include <cstdint>

namespace gubbins::logic {

/// One frame's whole time and its parts, in milliseconds.
struct FrameParts {
	double frame_ms = 0.0;
	double physics_ms = 0.0;
	double process_ms = 0.0;
	double draw_ms = 0.0;
	/// Physics, process and draw together: what the main thread spent on the frame, its wait for the pace left out.
	double work_ms = 0.0;
};

/// Splits each frame into its parts from the engine's own marks. Each turn of the main loop runs its physics steps
/// (none or more), then its process step, then draws. A frame runs from one process mark to the next; its physics time
/// from its first physics mark to its process mark; its process time from the process mark to the draw's start; its
/// draw time from the draw's start to its end. `mark` takes each mark with its time, so the sums are tested on times a
/// test gives.
class FrameSplit {
public:
	/// The marks, in the order a turn of the main loop makes them.
	enum class Mark : std::uint8_t { PHYSICS, PROCESS, PRE_DRAW, POST_DRAW };

	/// Takes one mark at `usec` microseconds. Returns true when the mark closed a frame, which `last` then holds.
	bool mark(Mark kind, std::int64_t usec);

	/// The last frame closed.
	const FrameParts &last() const { return last_; }

	/// Forgets the frame in flight and the last frame; the next process mark starts a frame.
	void reset();

private:
	FrameParts last_;
	std::int64_t process_at_ = -1;
	std::int64_t physics_at_ = -1;
	std::int64_t pre_draw_at_ = -1;
	double process_ms_ = 0.0;
	double draw_ms_ = 0.0;
};

} // namespace gubbins::logic
