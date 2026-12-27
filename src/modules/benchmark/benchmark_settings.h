#pragma once

namespace gubbins {

/// The module whose switch turns benchmarks and their reports off.
inline constexpr const char *BENCHMARK_MODULE = "benchmark";

/// The Project Setting of the folder that baselines are kept in, and its default: in the project, so that they are
/// under version control with it.
inline constexpr const char *BASELINES_SETTING = "gubbins/benchmark/baselines";
inline constexpr const char *DEFAULT_BASELINES = "res://benchmarks/baselines";

/// Declares the benchmark module's Project Settings; the module calls it as the library loads.
void declare_benchmark_settings();

} // namespace gubbins
