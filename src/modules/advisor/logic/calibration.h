#pragma once

#include <limits>
#include <optional>
#include <span>
#include <string>
#include <string_view>

#include "modules/advisor/logic/rewrite_target.h"

namespace gubbins::advisor {

/// How many times faster one shape of work ran on a target than in GDScript, as a calibration measured it on one
/// platform: the least and the most of its runs, and where the figures come from.
struct CalibrationEntry {
	/// The shape's name, a folder of the calibration pairs: `arithmetic_loop`.
	std::string shape;
	Target target = Target::NATIVE_CPP;
	/// The platform's name in lower case, as `OS.get_name()` gives it: `windows`.
	std::string platform;
	double low = std::numeric_limits<double>::quiet_NaN();
	double high = std::numeric_limits<double>::quiet_NaN();
	/// The engine's version, when it was measured, and how.
	std::string engine;
	std::string measured_on;
	std::string method;
};

/// What is wrong with `entry` (a missing shape, platform, engine, date or method, or a ratio that is no range above
/// 0), or nothing.
std::optional<std::string> calibration_problem(const CalibrationEntry &entry);

/// The entry of `entries` for this shape on this target and platform, or null for none: the last of them. Entries with
/// a problem never fit.
const CalibrationEntry *calibration_for(
		std::span<const CalibrationEntry> entries, std::string_view shape, Target target, std::string_view platform);

} // namespace gubbins::advisor
