#pragma once

#include <cstdint>

#include "core/logic/bands.h"

namespace gubbins::logic {

/// The state of the frame in one word.
enum class FrameVerdict : std::uint8_t {
	MEASURING, ///< No frame is timed yet.
	ON_TIME, ///< The frames are on time, and the work leaves room.
	TIGHT, ///< The frames are on time, and the work leaves little room.
	UNEVEN, ///< The mean frame is on time, and the slowest frames are not.
	OVER, ///< The mean frame is past its budget.
};

/// The verdict on a frame: `mean` is the band of the mean frame, `slowest` that of the slowest frames and `work` that of
/// the mean work. The worst news comes first.
constexpr FrameVerdict frame_verdict(bool measured, Band mean, Band slowest, Band work) {
	if (!measured) {
		return FrameVerdict::MEASURING;
	}
	if (mean == Band::BAD) {
		return FrameVerdict::OVER;
	}
	if (slowest == Band::BAD) {
		return FrameVerdict::UNEVEN;
	}
	const bool tight = mean == Band::WARNING || work == Band::WARNING || work == Band::BAD;
	return tight ? FrameVerdict::TIGHT : FrameVerdict::ON_TIME;
}

} // namespace gubbins::logic
