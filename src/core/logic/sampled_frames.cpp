#include "core/logic/sampled_frames.h"

#include "core/logic/headset_state.h"

namespace gubbins::logic {

double part_of(const FrameParts &frame, SampledPart part) {
	switch (part) {
		case SampledPart::FRAME:
			return frame.frame_ms;
		case SampledPart::PHYSICS:
			return frame.physics_ms;
		case SampledPart::PROCESS:
			return frame.process_ms;
		case SampledPart::DRAW:
			return frame.draw_ms;
		case SampledPart::WORK:
		case SampledPart::COUNT:
			break;
	}
	return frame.work_ms;
}

bool SampledFrames::mark(FrameSplit::Mark kind, std::int64_t usec) {
	if (kind == FrameSplit::Mark::PROCESS) {
		last_measured_ = measured_.turn(!headset_unused());
	}
	if (!split_.mark(kind, usec)) {
		return false;
	}
	const FrameParts &frame = split_.last();
	for (std::size_t index = 0; index < parts_.size(); ++index) {
		parts_[index].push(static_cast<float>(part_of(frame, static_cast<SampledPart>(index))), last_measured_);
	}
	if (last_measured_) {
		totals_.add(frame);
	}
	++number_;
	return true;
}

void SampledFrames::clear() {
	for (PartFigures &figures : parts_) {
		figures.clear();
	}
}

} // namespace gubbins::logic
