#include <array>
#include <string_view>

#include <godot_cpp/core/class_db.hpp>

#include "core/module_definition.h"
#include "modules/gpu_passes/gpu_passes_settings.h"
#include "modules/gpu_passes/gubbins_gpu_pass_result.h"
#include "modules/gpu_passes/gubbins_gpu_pass_run.h"
#include "modules/gpu_passes/gubbins_gpu_passes.h"
#include "modules/gpu_passes/mark_feed.h"

namespace {

constexpr std::array<std::string_view, 1> GPU_PASSES_NEEDS{ "core" };

void register_gpu_passes_classes() {
	GDREGISTER_CLASS(gubbins::GubbinsGpuPassResult);
	GDREGISTER_CLASS(gubbins::GubbinsGpuPassRun);
	GDREGISTER_ABSTRACT_CLASS(gubbins::GubbinsGpuPasses);
	gubbins::declare_gpu_passes_settings();
}

void unload_gpu_passes() {
	gubbins::GubbinsGpuPassRun::drop_all();
	gubbins::gpu_passes::MarkFeed::shared().shut_down();
}

} // namespace

/// GPU passes: the GPU time of each render and compute pass, from the rendering device's timestamps, read on the render
/// thread while a run records.
const gubbins::ModuleDefinition gubbins_module_gpu_passes{
	{ gubbins::GPU_PASSES_MODULE, GPU_PASSES_NEEDS, true },
	&register_gpu_passes_classes,
	&unload_gpu_passes,
	nullptr,
};
