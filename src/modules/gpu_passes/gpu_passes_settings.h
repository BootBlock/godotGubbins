#pragma once

#include "modules/gpu_passes/logic/pass_grammar.h"

namespace gubbins {

/// The module whose switch turns the GPU time per pass off.
inline constexpr const char *GPU_PASSES_MODULE = "gpu_passes";

/// The Project Settings of how a pair of timestamps names its pass (`gpu_passes::PassGrammar`, whose own defaults they
/// take).
inline constexpr const char *GPU_PASSES_BEGIN_SETTING = "gubbins/gpu_passes/begin_suffix";
inline constexpr const char *GPU_PASSES_END_SETTING = "gubbins/gpu_passes/end_suffix";
inline constexpr const char *GPU_PASSES_SEPARATORS_SETTING = "gubbins/gpu_passes/separators";
inline constexpr const char *GPU_PASSES_PREFIX_SETTING = "gubbins/gpu_passes/prefix";

/// The engine's own Project Setting of the most timestamps a frame holds, and its default.
inline constexpr const char *MAX_TIMESTAMPS_SETTING = "debug/settings/profiler/max_timestamp_query_elements";
inline constexpr int DEFAULT_MAX_TIMESTAMPS = 256;

/// Declares the module's Project Settings; the module calls it as the library loads.
void declare_gpu_passes_settings();
/// The grammar the Project Settings give now.
gpu_passes::PassGrammar grammar_in_force();

} // namespace gubbins
