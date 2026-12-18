#pragma once

#include <cstdint>

namespace gubbins {

/// The module whose switch turns cost scopes, captures and their export off.
inline constexpr const char *CAPTURE_MODULE = "capture";

/// The Project Setting of the most frames a capture keeps, and its default (a minute at 60 frames a second).
inline constexpr const char *CAPTURE_MAX_FRAMES_SETTING = "gubbins/capture/max_frames";
inline constexpr int64_t DEFAULT_CAPTURE_MAX_FRAMES = 3'600;
/// The Project Setting of the most scope spans a capture keeps, and its default.
inline constexpr const char *CAPTURE_MAX_SPANS_SETTING = "gubbins/capture/max_spans";
inline constexpr int64_t DEFAULT_CAPTURE_MAX_SPANS = 262'144;

/// Declares the capture module's Project Settings; the module calls it as the library loads.
void declare_capture_settings();

} // namespace gubbins
