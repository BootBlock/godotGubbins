#include "core/logic/bound_by.h"

#include <algorithm>
#include <cmath>

namespace gubbins::logic {

void BoundBy::set_host_parts(std::span<const FramePart> parts) {
	host_parts_.assign(parts.begin(), parts.end());
	host_totals_.assign(parts.size(), HostTotal{});
	restart();
}

void BoundBy::add(std::int64_t now_usec, double frame_ms, double physics_ms, double process_ms, double draw_ms,
		double gpu_ms, std::span<const double> host_ms) {
	if (opened_usec_ < 0) {
		opened_usec_ = now_usec;
	}
	frame_sum_ += frame_ms;
	physics_sum_ += physics_ms;
	process_sum_ += process_ms;
	draw_sum_ += draw_ms;
	++samples_;
	if (!std::isnan(gpu_ms)) {
		gpu_sum_ += gpu_ms;
		++gpu_samples_;
	}
	const std::size_t given = std::min(host_ms.size(), host_totals_.size());
	for (std::size_t row = 0; row < given; ++row) {
		if (!std::isnan(host_ms[row])) {
			host_totals_[row].sum += host_ms[row];
			++host_totals_[row].samples;
		}
	}
}

void BoundBy::restart() {
	frame_sum_ = 0.0;
	physics_sum_ = 0.0;
	process_sum_ = 0.0;
	draw_sum_ = 0.0;
	gpu_sum_ = 0.0;
	samples_ = 0;
	gpu_samples_ = 0;
	opened_usec_ = -1;
	std::fill(host_totals_.begin(), host_totals_.end(), HostTotal{});
}

double BoundBy::host_ms(std::size_t row) const {
	return row < host_totals_.size() ? mean(host_totals_[row].sum, host_totals_[row].samples) : 0.0;
}

double BoundBy::part_ms(FramePart part) const {
	switch (part) {
		case FramePart::PHYSICS:
			return physics_ms();
		case FramePart::PROCESS:
			return process_ms();
		case FramePart::DRAW:
			return draw_ms();
		case FramePart::NONE:
			break;
	}
	return 0.0;
}

BoundCause BoundBy::judge(const BoundByLimits &limits) {
	host_row_ = NO_HOST_ROW;
	if (samples_ == 0) {
		return BoundCause::NONE;
	}
	const double frame = frame_ms();
	if (limits.cap_ms > 0.0 && frame <= limits.cap_ms * (1.0 + CAP_TOLERANCE)) {
		return BoundCause::CAPPED;
	}
	if (frame > limits.target_frame_ms) {
		if (limits.system_shortfall > 0) {
			return BoundCause::MEMORY;
		}
		if (limits.video_shortfall > 0) {
			return BoundCause::VIDEO_MEMORY;
		}
	}
	if (gpu_samples_ > 0 && gpu_ms() >= GPU_SHARE * frame) {
		return BoundCause::GPU;
	}
	const double physics = physics_ms();
	const double process = process_ms();
	const double draw = draw_ms();
	if (physics + process + draw < WORK_SHARE * frame) {
		return BoundCause::WAITING;
	}
	FramePart largest = FramePart::PROCESS;
	BoundCause cause = BoundCause::PROCESS;
	if (physics >= process && physics >= draw) {
		largest = FramePart::PHYSICS;
		cause = BoundCause::PHYSICS;
	} else if (draw >= process) {
		largest = FramePart::DRAW;
		cause = BoundCause::DRAW;
	}
	// The host row spent inside the largest part with the largest mean, if it is enough of that part.
	const double part = part_ms(largest);
	double best = -1.0;
	for (std::size_t row = 0; row < host_parts_.size(); ++row) {
		if (host_parts_[row] == largest && host_totals_[row].samples > 0 && host_ms(row) > best) {
			best = host_ms(row);
			host_row_ = row;
		}
	}
	if (host_row_ != NO_HOST_ROW && best >= HOST_SHARE * part) {
		return BoundCause::HOST;
	}
	host_row_ = NO_HOST_ROW;
	return cause;
}

} // namespace gubbins::logic
