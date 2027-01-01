#include "modules/remote/logic/long_frames.h"

#include <algorithm>
#include <utility>

namespace gubbins::remote {

void LongFrames::add(LongFrame frame) {
	frame.number = ++last_number_;
	frames_.push_back(std::move(frame));
	if (frames_.size() > MOST_KEPT) {
		let_go_usec_ = frames_.front().at_usec;
		has_let_go_ = true;
		frames_.pop_front();
	}
}

LongFrameSpan LongFrames::between(std::int64_t from_usec, std::int64_t to_usec, double over_ms, std::size_t most, std::optional<LongFrame> open) const {
	LongFrameSpan span;
	span.has_lost = has_let_go_ && let_go_usec_ >= from_usec;
	const auto take = [&](const LongFrame &frame) {
		if (frame.at_usec >= from_usec && frame.at_usec <= to_usec && frame.counts(over_ms)) {
			span.frames.push_back(frame);
		}
	};
	std::for_each(frames_.begin(), frames_.end(), take);
	if (open.has_value()) {
		open->number = last_number_ + 1;
		take(*open);
	}
	if (span.frames.size() > most) {
		span.left_out = static_cast<std::int64_t>(span.frames.size() - most);
		std::stable_sort(span.frames.begin(), span.frames.end(), [](const LongFrame &one, const LongFrame &other) { return one.peak_ms > other.peak_ms; });
		span.frames.resize(most);
		std::sort(span.frames.begin(), span.frames.end(), [](const LongFrame &one, const LongFrame &other) { return one.number < other.number; });
	}
	return span;
}

void LongFrames::clear() {
	frames_.clear();
	has_let_go_ = false;
}

} // namespace gubbins::remote
