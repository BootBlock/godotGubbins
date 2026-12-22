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

/// The Project Setting of whether a capture keeps the GPU's passes too, and its default: reading them costs a call on the
/// render thread a frame.
inline constexpr const char *CAPTURE_GPU_PASSES_SETTING = "gubbins/capture/gpu_passes";
inline constexpr bool DEFAULT_CAPTURE_GPU_PASSES = false;

/// The Project Setting that lets Redline's panel and overlay hold the hitch recorder while they are open, and its
/// default.
inline constexpr const char *HITCHES_SETTING = "gubbins/capture/hitches";
inline constexpr bool DEFAULT_HITCHES = true;
/// The hitch recorder's Project Settings, and their defaults: a hitch's frame time passes both `hitch_factor` times the
/// median and the median plus `hitch_min_ms`; it keeps `hitch_pre_roll` frames before it and `hitch_post_roll` after
/// its run, at most `hitch_max_spans` scope spans, and the last `hitch_keep` hitches.
inline constexpr const char *HITCH_FACTOR_SETTING = "gubbins/capture/hitch_factor";
inline constexpr double DEFAULT_HITCH_FACTOR = 2.5;
inline constexpr const char *HITCH_MIN_MS_SETTING = "gubbins/capture/hitch_min_ms";
inline constexpr double DEFAULT_HITCH_MIN_MS = 8.0;
inline constexpr const char *HITCH_PRE_ROLL_SETTING = "gubbins/capture/hitch_pre_roll";
inline constexpr int64_t DEFAULT_HITCH_PRE_ROLL = 120;
inline constexpr const char *HITCH_POST_ROLL_SETTING = "gubbins/capture/hitch_post_roll";
inline constexpr int64_t DEFAULT_HITCH_POST_ROLL = 30;
inline constexpr const char *HITCH_MAX_SPANS_SETTING = "gubbins/capture/hitch_max_spans";
inline constexpr int64_t DEFAULT_HITCH_MAX_SPANS = 8'192;
inline constexpr const char *HITCH_KEEP_SETTING = "gubbins/capture/hitch_keep";
inline constexpr int64_t DEFAULT_HITCH_KEEP = 16;

/// Declares the capture module's Project Settings; the module calls it as the library loads.
void declare_capture_settings();

} // namespace gubbins
