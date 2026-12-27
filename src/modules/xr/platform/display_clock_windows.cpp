#include "modules/xr/platform/display_clock.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
// openxr_platform.h names IUnknown, which WIN32_LEAN_AND_MEAN leaves out of windows.h.
#include <unknwn.h>
#define XR_USE_PLATFORM_WIN32
#include <openxr/openxr_platform.h>

#include <godot_cpp/classes/time.hpp>

#include "modules/xr/logic/frame_log.h"

namespace gubbins::xr {

const char *display_clock_extension() {
	return XR_KHR_WIN32_CONVERT_PERFORMANCE_COUNTER_TIME_EXTENSION_NAME;
}

const char *display_clock_call() {
	return "xrConvertTimeToWin32PerformanceCounterKHR";
}

std::int64_t display_ticks_usec(PFN_xrVoidFunction call, XrInstance instance, XrTime time) {
	LARGE_INTEGER counter;
	if (XR_FAILED(reinterpret_cast<PFN_xrConvertTimeToWin32PerformanceCounterKHR>(call)(instance, time, &counter))) {
		return UNKNOWN_USEC;
	}
	// The engine's clock counts the same counter from its own start: read both now and keep the difference.
	LARGE_INTEGER now;
	LARGE_INTEGER frequency;
	QueryPerformanceCounter(&now);
	const auto now_usec = static_cast<std::int64_t>(godot::Time::get_singleton()->get_ticks_usec());
	QueryPerformanceFrequency(&frequency);
	return now_usec + (counter.QuadPart - now.QuadPart) * 1'000'000 / frequency.QuadPart;
}

} // namespace gubbins::xr
