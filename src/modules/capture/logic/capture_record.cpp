#include "modules/capture/logic/capture_record.h"

#include <algorithm>
#include <array>

namespace gubbins::capture {

CaptureRecord::CaptureRecord(std::size_t max_frames, std::size_t max_spans, std::size_t counters) :
		max_frames_(std::max<std::size_t>(max_frames, 1)), max_spans_(std::max<std::size_t>(max_spans, 1)),
		counter_count_(counters) {
	frames_.reserve(max_frames_);
	spans_.reserve(max_spans_);
	counters_.reserve(max_frames_ * counter_count_);
}

bool CaptureRecord::add_span(const ScopeSpan &span, std::uint8_t thread) {
	if (ended_ != CaptureEnd::RECORDING || spans_overflowed_) {
		return false;
	}
	if (spans_.size() == max_spans_) {
		spans_overflowed_ = true;
		return false;
	}
	spans_.push_back(CapturedSpan{ span, thread });
	return true;
}

bool CaptureRecord::add_frame(
		const logic::FrameParts &parts, const logic::FrameMarks &marks, std::span<const double> counters) {
	if (ended_ != CaptureEnd::RECORDING) {
		return false;
	}
	if (spans_overflowed_) {
		end(CaptureEnd::SPANS_FULL);
		return false;
	}
	CapturedFrame frame;
	frame.parts = parts;
	frame.marks = marks;
	frame.first_span = static_cast<std::uint32_t>(open_frame_spans_);
	frame.span_count = static_cast<std::uint32_t>(spans_.size() - open_frame_spans_);
	frames_.push_back(frame);
	for (std::size_t index = 0; index < counter_count_; ++index) {
		counters_.push_back(index < counters.size() ? counters[index] : 0.0);
	}
	for (std::size_t index = open_frame_spans_; index < spans_.size(); ++index) {
		threads_ |= std::uint64_t{ 1 } << (spans_[index].thread & 63u);
	}
	open_frame_spans_ = spans_.size();
	if (frames_.size() == max_frames_) {
		end(CaptureEnd::FRAMES_FULL);
		return false;
	}
	return true;
}

void CaptureRecord::reserve_gpu() {
	gpu_frames_.reserve(max_frames_);
	gpu_spans_.reserve(max_spans_);
}

bool CaptureRecord::add_gpu_frame(std::int64_t written_usec, std::span<const GpuPassSpan> spans) {
	if (ended_ != CaptureEnd::RECORDING) {
		return false;
	}
	if (gpu_frames_.size() == max_frames_ || spans.size() > max_spans_ - gpu_spans_.size()) {
		++gpu_dropped_;
		return false;
	}
	gpu_frames_.push_back({ written_usec, static_cast<std::uint32_t>(gpu_spans_.size()),
			static_cast<std::uint32_t>(spans.size()) });
	gpu_spans_.insert(gpu_spans_.end(), spans.begin(), spans.end());
	return true;
}

void CaptureRecord::end(CaptureEnd why) {
	if (ended_ != CaptureEnd::RECORDING || why == CaptureEnd::RECORDING) {
		return;
	}
	spans_.resize(open_frame_spans_);
	ended_ = why;
}

void CaptureRecord::restart() {
	frames_.clear();
	spans_.clear();
	counters_.clear();
	gpu_frames_.clear();
	gpu_spans_.clear();
	gpu_names_.clear();
	gpu_dropped_ = 0;
	open_frame_spans_ = 0;
	threads_ = 0;
	spans_overflowed_ = false;
	ended_ = CaptureEnd::RECORDING;
}

std::vector<ScopeId> CaptureRecord::scope_ids() const {
	std::array<bool, SCOPE_IDS> present{};
	for (const CapturedSpan &kept : spans_) {
		present[kept.span.id] = true;
	}
	std::vector<ScopeId> ids;
	for (std::size_t id = 0; id < SCOPE_IDS; ++id) {
		if (present[id]) {
			ids.push_back(static_cast<ScopeId>(id));
		}
	}
	return ids;
}

std::int64_t CaptureRecord::origin_usec() const {
	if (frames_.empty()) {
		return 0;
	}
	std::int64_t origin = frames_.front().marks.start_usec;
	for (const CapturedSpan &kept : spans_) {
		origin = std::min(origin, kept.span.start_usec);
	}
	return origin;
}

const char *capture_end_name(CaptureEnd why) {
	switch (why) {
		case CaptureEnd::RECORDING:
			return "recording";
		case CaptureEnd::ASKED:
			return "asked";
		case CaptureEnd::FRAMES_FULL:
			return "frames_full";
		case CaptureEnd::SPANS_FULL:
			return "spans_full";
	}
	return "recording";
}

} // namespace gubbins::capture
