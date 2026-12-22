#include "modules/xr/logic/frame_log.h"
#include "modules/xr/platform/display_clock.h"

namespace gubbins::xr {

const char *display_clock_extension() {
	return nullptr;
}

const char *display_clock_call() {
	return nullptr;
}

std::int64_t display_ticks_usec(PFN_xrVoidFunction /*call*/, XrInstance /*instance*/, XrTime /*time*/) {
	return UNKNOWN_USEC;
}

} // namespace gubbins::xr
