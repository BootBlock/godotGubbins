#include "modules/gpu_passes/pass_track.h"

#include <algorithm>

#include "modules/gpu_passes/gpu_passes_settings.h"

namespace gubbins::gpu_passes {

PassTrack &PassTrack::shared() {
	static PassTrack track;
	return track;
}

bool PassTrack::hold(GpuPassListener &listener) {
	if (std::find(held_.begin(), held_.end(), &listener) != held_.end()) {
		return true;
	}
	if (held_.empty()) {
		reader_ = MarkReader(grammar_in_force());
		reader_.keep_spans();
		if (!MarkFeed::shared().hold(*this)) {
			return false;
		}
	}
	held_.push_back(&listener);
	listeners_.add(&listener);
	return true;
}

void PassTrack::release(GpuPassListener &listener) {
	if (std::erase(held_, &listener) == 0) {
		return;
	}
	listeners_.remove(&listener);
	if (held_.empty()) {
		MarkFeed::shared().release(*this);
	}
}

std::vector<std::string> PassTrack::names() const {
	const PassTable &table = reader_.table();
	std::vector<std::string> names;
	names.reserve(table.passes().size());
	for (PassId pass = 0; pass < table.passes().size(); ++pass) {
		names.push_back(table.path_of(pass));
	}
	return names;
}

void PassTrack::shut_down() {
	for (GpuPassListener *listener : held_) {
		listeners_.remove(listener);
	}
	held_.clear();
	MarkFeed::shared().release(*this);
	reader_ = MarkReader();
}

void PassTrack::gpu_frame(const GpuFrame &frame) {
	reader_.read(frame);
	spans_.clear();
	for (const PassSpan &span : reader_.table().spans()) {
		// The feed's own mark opens the frame: a time before it is of a clock that ran backwards.
		if (span.begin_nsec >= frame.start_nsec) {
			spans_.push_back({ span.pass, span.begin_nsec - frame.start_nsec, span.end_nsec - frame.start_nsec });
		}
	}
	listeners_.tell([&](GpuPassListener &listener) { listener.gpu_passes(frame.written_usec, spans_); });
}

} // namespace gubbins::gpu_passes
