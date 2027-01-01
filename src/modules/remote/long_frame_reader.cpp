#include "modules/remote/long_frame_reader.h"

#include <algorithm>
#include <string>
#include <utility>

#include "core/hitch_marks.h"
#include "core/text.h"

namespace gubbins::remote {

namespace {

/// The long frame that peaked in `frame`, or nothing where the recorder has none.
std::optional<LongFrame> read(const HitchMarks &hitches, std::int64_t frame) {
	const HitchMarks::Note told = hitches.note(frame);
	if (told.part.is_empty()) {
		return std::nullopt;
	}
	return LongFrame{ 0, told.began_usec, told.peak_ms, told.is_long_here,
		"largest part " + utf8_of(told.part) + ", top scope " + (told.scope.is_empty() ? std::string("none") : utf8_of(told.scope)) };
}

} // namespace

bool LongFrameReader::hold(double over_ms) {
	HitchMarks *hitches = hitch_marks();
	if (hitches == nullptr || !hitches->hold()) {
		return false;
	}
	hitches->add_limit(over_ms);
	if (holders_++ == 0 && !hitches->frames().empty()) {
		// `release` kept the one that was open, so it can be newer.
		seen_ = std::max(seen_, hitches->frames().back());
	}
	return true;
}

void LongFrameReader::release(double over_ms) {
	look();
	HitchMarks *hitches = hitch_marks();
	if (std::optional<LongFrame> last = open(); last.has_value() && holders_ == 1) {
		// Nobody looks at it later.
		seen_ = hitches->open_frame();
		frames_.add(std::move(*last));
	}
	--holders_;
	if (hitches != nullptr) {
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
		if (std::optional<LongFrame> found = read(*hitches, frame)) {
			frames_.add(std::move(*found));
		}
	}
}

std::optional<LongFrame> LongFrameReader::open() const {
	const HitchMarks *hitches = holders_ == 0 ? nullptr : hitch_marks();
	// `release` can have kept it before another watch began.
	return hitches == nullptr || hitches->open_frame() <= seen_ ? std::nullopt : read(*hitches, hitches->open_frame());
}

bool LongFrameReader::is_ready(double over_ms) const {
	const HitchMarks *hitches = holders_ == 0 ? nullptr : hitch_marks();
	return hitches != nullptr && (over_ms > 0.0 || hitches->is_warmed_up());
}

} // namespace gubbins::remote
