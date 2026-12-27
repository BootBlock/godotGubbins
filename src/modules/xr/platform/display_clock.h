#pragma once

#include <cstdint>

#include <openxr/openxr.h>

namespace gubbins::xr {

/// The platform's OpenXR extension that converts the runtime's times to a clock of the system's, and the call that does.
/// One file a platform defines them.

/// The extension's name, or null where this build knows none for the platform.
const char *display_clock_extension();
/// The name of the extension's call.
const char *display_clock_call();
/// `time` on `Time.get_ticks_usec`'s clock, through `call`, the address of `display_clock_call`; `UNKNOWN_USEC` where
/// the runtime does not convert it.
std::int64_t display_ticks_usec(PFN_xrVoidFunction call, XrInstance instance, XrTime time);

} // namespace gubbins::xr
