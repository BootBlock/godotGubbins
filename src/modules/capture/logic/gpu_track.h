#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

#include "modules/capture/logic/capture_record.h"

namespace gubbins::capture {

/// A run of a pass on the GPU as a trace draws it, in microseconds on the capture's own clock.
struct GpuEvent {
	std::int64_t start_usec = 0;
	std::int64_t end_usec = 0;
	/// The pass, by its place among the record's names.
	std::uint32_t name = 0;
	/// The line it is drawn on: on one line, a run inside another ends no later than it.
	std::uint32_t lane = 0;
	/// Its own length, not rounded.
	std::uint64_t nsec = 0;
};

/// The passes of `record`, frame after frame. Only frames that the render thread wrote during the frames recorded are
/// given.
///
/// The GPU's clock and the processor's do not count from the same moment, so nothing says when the GPU began a frame.
/// Each frame's runs start where the render thread began to write it, or where the runs of the frame before end,
/// whichever is later: the GPU does neither sooner. Inside a frame, every run is where the GPU timed it.
std::vector<GpuEvent> gpu_events(const CaptureRecord &record);

} // namespace gubbins::capture
