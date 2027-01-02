#include <godot_cpp/core/class_db.hpp>

#include "core/figures/figure_catalogue.h"
#include "core/gubbins_budget.h"
#include "core/gubbins_census.h"
#include "core/gubbins_child_engine.h"
#include "core/gubbins_figures.h"
#include "core/figures/gubbins_figure_reader.h"
#include "core/gubbins_host.h"
#include "core/gubbins_info.h"
#include "core/gubbins_machine_memory.h"
#include "core/gubbins_modules.h"
#include "core/gubbins_probes.h"
#include "core/gubbins_redactor.h"
#include "core/gubbins_run_stats.h"
#include "core/gubbins_sampler.h"
#include "core/gubbins_source.h"
#include "core/gubbins_ui_theme.h"
#include "core/log_listener.h"
#include "core/module_definition.h"
#include "core/platform/screen_rate.h"

namespace {

void register_core_classes() {
	GDREGISTER_INTERNAL_CLASS(gubbins::LogListener);
	GDREGISTER_ABSTRACT_CLASS(gubbins::GubbinsInfo);
	GDREGISTER_ABSTRACT_CLASS(gubbins::GubbinsModules);
	GDREGISTER_ABSTRACT_CLASS(gubbins::GubbinsChildEngine);
	GDREGISTER_ABSTRACT_CLASS(gubbins::GubbinsMachineMemory);
	GDREGISTER_CLASS(gubbins::GubbinsRunStats);
	GDREGISTER_CLASS(gubbins::GubbinsRedactor);
	GDREGISTER_ABSTRACT_CLASS(gubbins::GubbinsSampler);
	GDREGISTER_ABSTRACT_CLASS(gubbins::GubbinsCensus);
	GDREGISTER_CLASS(gubbins::GubbinsProbes);
	GDREGISTER_CLASS(gubbins::GubbinsFigureReader);
	GDREGISTER_CLASS(gubbins::GubbinsBudget);
	GDREGISTER_ABSTRACT_CLASS(gubbins::GubbinsUiTheme);
	GDREGISTER_CLASS(gubbins::GubbinsHost);
	GDREGISTER_CLASS(gubbins::GubbinsRowSpec);
	GDREGISTER_CLASS(gubbins::GubbinsSource);
	GDREGISTER_ABSTRACT_CLASS(gubbins::GubbinsFigures);
}

void unload_core() {
	gubbins::clear_figure_sources();
	gubbins::GubbinsProbes::free_shared();
	gubbins::GubbinsHost::free_installed();
	gubbins::GubbinsMachineMemory::shut_down();
	gubbins::screen_rate::shut_down();
	gubbins::LogListener::shut_down();
}

} // namespace

/// The core: what every other module builds on. It always runs.
const gubbins::ModuleDefinition gubbins_module_core{
	{ "core", {}, false },
	&register_core_classes,
	&unload_core,
};
