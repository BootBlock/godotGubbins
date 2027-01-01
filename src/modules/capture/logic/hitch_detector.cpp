#include "modules/capture/logic/hitch_detector.h"

namespace gubbins::capture {

namespace {

constexpr double MEDIAN = 0.5;

} // namespace

bool is_hitch(double frame_ms, double median_ms, const HitchThresholds &thresholds) {
	return frame_ms > median_ms * thresholds.factor && frame_ms > median_ms + thresholds.min_ms;
}

bool HitchDetector::judge(const logic::FrameParts &frame) {
	const bool warm = warmed_up();
	judged_frame_ms_ = static_cast<double>(frames_.percentile(MEDIAN));
	judged_work_ms_ = static_cast<double>(work_.percentile(MEDIAN));
	frames_.push(static_cast<float>(frame.frame_ms));
	work_.push(static_cast<float>(frame.work_ms));
	return (warm && is_hitch(frame.frame_ms, judged_frame_ms_, thresholds_)) || (limit_ms_ > 0.0 && frame.frame_ms >= limit_ms_);
}

void HitchDetector::restart() {
	frames_.clear();
	work_.clear();
	judged_frame_ms_ = 0.0;
	judged_work_ms_ = 0.0;
}

} // namespace gubbins::capture
