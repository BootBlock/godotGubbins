#include "core/logic/frame_split.h"

namespace gubbins::logic {

namespace {

double ms_between(std::int64_t from_usec, std::int64_t to_usec) {
	return static_cast<double>(to_usec - from_usec) / 1000.0;
}

} // namespace

bool FrameSplit::mark(Mark kind, std::int64_t usec) {
	switch (kind) {
		case Mark::PHYSICS:
			if (physics_at_ < 0) {
				physics_at_ = usec;
			}
			return false;
		case Mark::PROCESS: {
			const double physics_ms = physics_at_ >= 0 ? ms_between(physics_at_, usec) : 0.0;
			const bool closed = process_at_ >= 0;
			if (closed) {
				last_ = FrameParts{ ms_between(process_at_, usec), physics_ms, process_ms_, draw_ms_,
					physics_ms + process_ms_ + draw_ms_ };
				const bool drawn = pre_draw_at_ >= 0 && post_draw_at_ >= 0;
				last_marks_ = FrameMarks{ process_at_, usec, drawn ? pre_draw_at_ : -1, drawn ? post_draw_at_ : -1,
					physics_at_ };
			}
			process_at_ = usec;
			physics_at_ = -1;
			pre_draw_at_ = -1;
			post_draw_at_ = -1;
			process_ms_ = 0.0;
			draw_ms_ = 0.0;
			return closed;
		}
		case Mark::PRE_DRAW:
			if (process_at_ >= 0) {
				process_ms_ = ms_between(process_at_, usec);
			}
			pre_draw_at_ = usec;
			return false;
		case Mark::POST_DRAW:
			if (pre_draw_at_ >= 0) {
				draw_ms_ = ms_between(pre_draw_at_, usec);
				post_draw_at_ = usec;
			}
			return false;
		case Mark::TURN_END:
			if (process_at_ >= 0 && pre_draw_at_ < 0) {
				process_ms_ = ms_between(process_at_, usec);
			}
			return false;
	}
	return false;
}

void FrameSplit::reset() {
	last_ = FrameParts{};
	last_marks_ = FrameMarks{};
	process_at_ = -1;
	physics_at_ = -1;
	pre_draw_at_ = -1;
	post_draw_at_ = -1;
	process_ms_ = 0.0;
	draw_ms_ = 0.0;
}

} // namespace gubbins::logic
