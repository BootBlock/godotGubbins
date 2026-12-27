#include "modules/gpu_passes/pass_meter.h"

#include "core/text.h"
#include "modules/gpu_passes/gpu_passes_settings.h"

namespace gubbins::gpu_passes {

PassMeter &PassMeter::shared() {
	static PassMeter meter;
	return meter;
}

void PassMeter::hold() {
	if (holds_++ > 0) {
		return;
	}
	reader_ = MarkReader(grammar_in_force());
	window_.clear();
	paths_.clear();
	lost_ = false;
	has_device_ = MarkFeed::shared().hold(*this);
}

void PassMeter::release() {
	if (holds_ == 0 || --holds_ > 0) {
		return;
	}
	MarkFeed::shared().release(*this);
	window_.clear();
}

void PassMeter::shut_down() {
	MarkFeed::shared().release(*this);
	holds_ = 0;
	window_.clear();
	reader_ = MarkReader();
	paths_ = {};
}

std::optional<PassId> PassMeter::find(const godot::StringName &path, bool renderer) const {
	if (!held()) {
		return std::nullopt;
	}
	for (PassId pass = 0; pass < paths_.size(); ++pass) {
		if (paths_[pass] == path && table().passes()[pass].renderer == renderer) {
			return pass;
		}
	}
	return std::nullopt;
}

GubbinsGpuPassResult::Reason PassMeter::reason() const {
	if (!has_device_) {
		return GubbinsGpuPassResult::REASON_NO_RENDERING_DEVICE;
	}
	if (lost_) {
		return GubbinsGpuPassResult::REASON_MARKS_LOST;
	}
	return window_.frames() == 0 ? GubbinsGpuPassResult::REASON_NO_FRAMES : GubbinsGpuPassResult::REASON_AVAILABLE;
}

void PassMeter::gpu_frame(const GpuFrame &frame) {
	lost_ = false;
	if (!frame.measured) {
		return;
	}
	reader_.read(frame);
	const PassTable &table = reader_.table();
	for (std::size_t pass = paths_.size(); pass < table.passes().size(); ++pass) {
		paths_.emplace_back(string_of(table.path_of(static_cast<PassId>(pass))));
	}
	window_.add(table);
}

void PassMeter::gpu_frames_lost() {
	// The times of before the loss are not the game's now.
	lost_ = true;
	window_.clear();
}

} // namespace gubbins::gpu_passes
