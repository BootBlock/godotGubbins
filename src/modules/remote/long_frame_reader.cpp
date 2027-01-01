#include "modules/remote/long_frame_reader.h"

#include <string>
#include <utility>

#include "core/hitch_marks.h"
#include "core/text.h"

namespace gubbins::remote {

bool LongFrameReader::hold(double over_ms) {
	HitchMarks *hitches = hitch_marks();
	if (hitches == nullptr || !hitches->hold()) {
		return false;
	}
	hitches->add_limit(over_ms);
	if (holders_++ == 0) {
		seen_ = hitches->frames().empty() ? 0 : hitches->frames().back();
	}
	return true;
}

void LongFrameReader::release(double over_ms) {
	look();
	--holders_;
	if (HitchMarks *hitches = hitch_marks()) {
		hitches->drop_limit(over_ms);
		hitches->release();
	}
}

void LongFrameReader::look() {
	const HitchMarks *hitches = holders_ == 0 ? nullptr : hitch_marks();
	if (hitches == nullptr) {
		return;
	}
	for (const std::int64_t frame : hitches->frames()) {
		if (frame <= seen_) {
			continue;
		}
		seen_ = frame;
		const HitchMarks::Note told = hitches->note(frame);
		if (!told.part.is_empty()) {
			frames_.add({ 0, told.began_usec, told.peak_ms, told.is_long_here,
					"largest part " + utf8_of(told.part) + ", top scope " + (told.scope.is_empty() ? std::string("none") : utf8_of(told.scope)) });
		}
	}
}

} // namespace gubbins::remote
