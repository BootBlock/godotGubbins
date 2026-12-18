#include <array>
#include <string_view>

#include <godot_cpp/core/class_db.hpp>

#include "core/figures/figure_catalogue.h"
#include "core/module_definition.h"
#include "modules/capture/capture_settings.h"
#include "modules/capture/gubbins_capture.h"
#include "modules/capture/gubbins_capture_writer.h"
#include "modules/capture/gubbins_scope.h"
#include "modules/capture/scope_figures.h"
#include "modules/capture/scope_recorder.h"

namespace {

constexpr std::array<std::string_view, 1> CAPTURE_NEEDS{ "core" };

void register_capture_classes() {
	GDREGISTER_ABSTRACT_CLASS(gubbins::GubbinsScope);
	GDREGISTER_CLASS(gubbins::GubbinsCapture);
	GDREGISTER_CLASS(gubbins::GubbinsCaptureWriter);
	gubbins::declare_capture_settings();
}

/// Makes the cost scopes' recording (held by nothing, so it records nothing yet) and adds the scope figures to the
/// catalogue, so a board shows them and a rule reads them.
void start_capture() {
	gubbins::capture::ScopeRecorder::start_module();
	gubbins::register_figure_family(gubbins::CAPTURE_MODULE, gubbins::capture::scope_family());
}

void unload_capture() {
	gubbins::unregister_figure_family(gubbins::capture::scope_family());
	gubbins::capture::ScopeRecorder::shut_down();
}

} // namespace

/// Capture: cost scopes and their figures, captures, and their export as CSV, JSON and a Chrome trace.
const gubbins::ModuleDefinition gubbins_module_capture{
	{ gubbins::CAPTURE_MODULE, CAPTURE_NEEDS, true },
	&register_capture_classes,
	&unload_capture,
	&start_capture,
};
