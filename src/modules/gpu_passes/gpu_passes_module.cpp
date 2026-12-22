#include <array>
#include <string_view>

#include <godot_cpp/core/class_db.hpp>

#include "core/figures/figure_catalogue.h"
#include "core/gpu_pass_track.h"
#include "core/module_definition.h"
#include "modules/gpu_passes/gpu_passes_settings.h"
#include "modules/gpu_passes/gubbins_gpu_pass_result.h"
#include "modules/gpu_passes/gubbins_gpu_pass_run.h"
#include "modules/gpu_passes/gubbins_gpu_passes.h"
#include "modules/gpu_passes/mark_feed.h"
#include "modules/gpu_passes/pass_figures.h"
#include "modules/gpu_passes/pass_meter.h"
#include "modules/gpu_passes/pass_table_figure.h"
#include "modules/gpu_passes/pass_track.h"

namespace {

constexpr std::array<std::string_view, 1> GPU_PASSES_NEEDS{ "core" };

void register_gpu_passes_classes() {
	GDREGISTER_CLASS(gubbins::GubbinsGpuPassResult);
	GDREGISTER_CLASS(gubbins::GubbinsGpuPassRun);
	GDREGISTER_ABSTRACT_CLASS(gubbins::GubbinsGpuPasses);
	gubbins::declare_gpu_passes_settings();
}

/// Adds the pass figures and their table to the catalogue, and offers the passes to a capture; nothing is read until a
/// reader holds one.
void start_gpu_passes() {
	gubbins::register_figure_family(gubbins::GPU_PASSES_MODULE, gubbins::gpu_passes::pass_family());
	gubbins::register_figure_family(gubbins::GPU_PASSES_MODULE, gubbins::gpu_passes::renderer_pass_family());
	gubbins::register_figure_family(gubbins::GPU_PASSES_MODULE, gubbins::gpu_passes::pass_table_family());
	gubbins::set_gpu_pass_track(&gubbins::gpu_passes::PassTrack::shared());
}

void unload_gpu_passes() {
	gubbins::set_gpu_pass_track(nullptr);
	gubbins::unregister_figure_family(gubbins::gpu_passes::pass_table_family());
	gubbins::unregister_figure_family(gubbins::gpu_passes::renderer_pass_family());
	gubbins::unregister_figure_family(gubbins::gpu_passes::pass_family());
	gubbins::GubbinsGpuPassRun::drop_all();
	gubbins::gpu_passes::PassMeter::shared().shut_down();
	gubbins::gpu_passes::PassTrack::shared().shut_down();
	gubbins::gpu_passes::MarkFeed::shared().shut_down();
}

} // namespace

/// GPU passes: the GPU time of each render and compute pass, from the rendering device's timestamps, read on the render
/// thread while a run records or a figure is read.
const gubbins::ModuleDefinition gubbins_module_gpu_passes{
	{ gubbins::GPU_PASSES_MODULE, GPU_PASSES_NEEDS, true },
	&register_gpu_passes_classes,
	&unload_gpu_passes,
	&start_gpu_passes,
};
