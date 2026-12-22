#include <array>
#include <string_view>

#include <godot_cpp/core/class_db.hpp>

#include "core/baseline_list.h"
#include "core/module_definition.h"
#include "modules/benchmark/benchmark_settings.h"
#include "modules/benchmark/gubbins_benchmark.h"
#include "modules/benchmark/gubbins_benchmark_comparison.h"
#include "modules/benchmark/gubbins_benchmark_report.h"
#include "modules/benchmark/gubbins_benchmark_run.h"

namespace {

/// It is built with Capture and GPU passes, but runs without them: their figures then say that their module is off.
constexpr std::array<std::string_view, 1> BENCHMARK_NEEDS{ "core" };

void register_benchmark_classes() {
	GDREGISTER_CLASS(gubbins::GubbinsBenchmarkCondition);
	GDREGISTER_CLASS(gubbins::GubbinsBenchmarkLimit);
	GDREGISTER_CLASS(gubbins::GubbinsBenchmark);
	GDREGISTER_CLASS(gubbins::GubbinsBenchmarkRun);
	GDREGISTER_CLASS(gubbins::GubbinsBenchmarkReport);
	GDREGISTER_CLASS(gubbins::GubbinsBenchmarkComparison);
	gubbins::declare_benchmark_settings();
}

void start_benchmark() {
	gubbins::set_baseline_reader(&gubbins::GubbinsBenchmarkReport::read_baselines);
}

void unload_benchmark() {
	gubbins::set_baseline_reader(nullptr);
	gubbins::GubbinsBenchmarkRun::drop_all();
}

} // namespace

/// Benchmark: runs of a fixed work under named conditions, limits with an exit code, baselines, and the report of a
/// change against them.
const gubbins::ModuleDefinition gubbins_module_benchmark{
	{ gubbins::BENCHMARK_MODULE, BENCHMARK_NEEDS, true },
	&register_benchmark_classes,
	&unload_benchmark,
	&start_benchmark,
};
