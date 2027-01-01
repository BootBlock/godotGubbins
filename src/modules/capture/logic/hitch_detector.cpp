#include "modules/capture/logic/hitch_detector.h"

#include <algorithm>

namespace gubbins::capture {

namespace {

constexpr double MEDIAN = 0.5;

} // namespace

double hitch_over_ms(double median_ms, const HitchThresholds &thresholds) {
	return std::max(median_ms * thresholds.factor, median_ms + thresholds.min_ms);
}

bool is_hitch(double frame_ms, double median_ms, const HitchThresholds &thresholds) {
	return frame_ms > hitch_over_ms(median_ms, thresholds);
}

bool HitchDetector::judge(const logic::FrameParts &frame) {
	const bool warm = warmed_up();
	judged_frame_ms_ = static_cast<double>(frames_.percentile(MEDIAN));
	judged_work_ms_ = static_cast<double>(work_.percentile(MEDIAN));
	frames_.push(static_cast<float>(frame.frame_ms));
	work_.push(static_cast<float>(frame.work_ms));
	return (warm && is_hitch(frame.frame_ms, judged_frame_ms_, thresholds_)) || (limit_ms_ > 0.0 && frame.frame_ms >= limit_ms_);
}

double HitchDetector::over_ms() const {
	if (!warmed_up()) {
		return limit_ms_;
	}
	const double over = hitch_over_ms(static_cast<double>(frames_.percentile(MEDIAN)), thresholds_);
	return limit_ms_ > 0.0 ? std::min(over, limit_ms_) : over;
}

void HitchDetector::restart() {
	frames_.clear();
	work_.clear();
	judged_frame_ms_ = 0.0;
	judged_work_ms_ = 0.0;
}

} // namespace gubbins::capture
