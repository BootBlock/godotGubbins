#include "modules/advisor/logic/calibration.h"

#include <cmath>

namespace gubbins::advisor {

std::optional<std::string> calibration_problem(const CalibrationEntry &entry) {
	if (entry.shape.empty()) {
		return "it names no shape";
	}
	if (!is_port(entry.target)) {
		return "its target is not a rewrite for the GPU or in C++";
	}
	if (entry.platform.empty()) {
		return "it names no platform";
	}
	if (!std::isfinite(entry.low) || !std::isfinite(entry.high) || entry.low <= 0.0 || entry.high < entry.low) {
		return "its ratios are not a range above 0";
	}
	if (entry.engine.empty() || entry.measured_on.empty() || entry.method.empty()) {
		return "it does not say on which engine, when and how it was measured";
	}
	return std::nullopt;
}

const CalibrationEntry *calibration_for(
		std::span<const CalibrationEntry> entries, std::string_view shape, Target target, std::string_view platform) {
	const CalibrationEntry *found = nullptr;
	for (const CalibrationEntry &entry : entries) {
		if (!shape.empty() && entry.shape == shape && entry.target == target && entry.platform == platform &&
				!calibration_problem(entry).has_value()) {
			found = &entry;
		}
	}
	return found;
}

} // namespace gubbins::advisor
