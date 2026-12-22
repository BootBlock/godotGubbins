#include "modules/xr/platform/display_clock.h"

#include <ctime>

#define XR_USE_TIMESPEC
#include <openxr/openxr_platform.h>

#include <godot_cpp/classes/time.hpp>

#include "modules/xr/logic/frame_log.h"

namespace gubbins::xr {

namespace {

std::int64_t usec_of(const timespec &time) {
	return static_cast<std::int64_t>(time.tv_sec) * 1'000'000 + time.tv_nsec / 1'000;
}

} // namespace

const char *display_clock_extension() {
	return XR_KHR_CONVERT_TIMESPEC_TIME_EXTENSION_NAME;
}

const char *display_clock_call() {
	return "xrConvertTimeToTimespecTimeKHR";
}

std::int64_t display_ticks_usec(PFN_xrVoidFunction call, XrInstance instance, XrTime time) {
	timespec shown{};
	if (XR_FAILED(reinterpret_cast<PFN_xrConvertTimeToTimespecTimeKHR>(call)(instance, time, &shown))) {
		return UNKNOWN_USEC;
	}
	// The runtime's clock is CLOCK_MONOTONIC and the engine's is not: read both now and keep the difference.
	timespec now{};
	clock_gettime(CLOCK_MONOTONIC, &now);
	const auto now_usec = static_cast<std::int64_t>(godot::Time::get_singleton()->get_ticks_usec());
	return now_usec + usec_of(shown) - usec_of(now);
}

} // namespace gubbins::xr
