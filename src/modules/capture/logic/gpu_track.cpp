#include "modules/capture/logic/gpu_track.h"

#include <algorithm>

namespace gubbins::capture {

namespace {

/// The first line that can hold `event`, whose runs so far are open in `lanes` (each the ends of the runs around the
/// next one, outermost first), and opens it there.
std::uint32_t place_in_lane(std::vector<std::vector<std::int64_t>> &lanes, const GpuEvent &event) {
	for (std::size_t lane = 0;; ++lane) {
		if (lane == lanes.size()) {
			lanes.emplace_back();
		}
		std::vector<std::int64_t> &open = lanes[lane];
		while (!open.empty() && open.back() <= event.start_usec) {
			open.pop_back();
		}
		if (open.empty() || open.back() >= event.end_usec) {
			open.push_back(event.end_usec);
			return static_cast<std::uint32_t>(lane);
		}
	}
}

std::int64_t usec_of(std::uint64_t nsec) {
	return static_cast<std::int64_t>((nsec + 500) / 1000);
}

} // namespace

std::vector<GpuEvent> gpu_events(const CaptureRecord &record) {
	std::vector<GpuEvent> events;
	const auto frames = record.frames();
	if (frames.empty()) {
		return events;
	}
	events.reserve(record.gpu_spans().size());
	const std::int64_t from = frames.front().marks.start_usec;
	const std::int64_t until = frames.back().marks.end_usec;
	std::int64_t free_at = from;
	std::vector<std::vector<std::int64_t>> lanes;
	for (const CapturedGpuFrame &frame : record.gpu_frames()) {
		if (frame.written_usec < from || frame.written_usec >= until) {
			continue;
		}
		const std::int64_t start = std::max(frame.written_usec, free_at);
		const std::size_t first = events.size();
		for (const GpuPassSpan &span : record.gpu_spans_of(frame)) {
			GpuEvent event;
			event.start_usec = start + usec_of(span.start_nsec);
			event.end_usec = start + usec_of(span.end_nsec);
			event.name = span.name;
			event.nsec = span.end_nsec - span.start_nsec;
			free_at = std::max(free_at, event.end_usec);
			events.push_back(event);
		}
		// An enclosing run before what it encloses.
		std::stable_sort(events.begin() + static_cast<std::ptrdiff_t>(first), events.end(),
				[](const GpuEvent &a, const GpuEvent &b) {
					return a.start_usec != b.start_usec ? a.start_usec < b.start_usec : a.end_usec > b.end_usec;
				});
		for (std::size_t index = first; index < events.size(); ++index) {
			events[index].lane = place_in_lane(lanes, events[index]);
		}
	}
	return events;
}

} // namespace gubbins::capture
