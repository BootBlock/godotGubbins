#include <godot_cpp/core/class_db.hpp>

#include "core/gubbins_host.h"
#include "core/gubbins_info.h"
#include "core/gubbins_machine_memory.h"
#include "core/gubbins_modules.h"
#include "core/gubbins_probes.h"
#include "core/gubbins_run_stats.h"
#include "core/gubbins_sampler.h"
#include "core/gubbins_source.h"
#include "core/module_definition.h"

namespace {

void register_core_classes() {
	GDREGISTER_ABSTRACT_CLASS(gubbins::GubbinsInfo);
	GDREGISTER_ABSTRACT_CLASS(gubbins::GubbinsModules);
	GDREGISTER_ABSTRACT_CLASS(gubbins::GubbinsMachineMemory);
	GDREGISTER_CLASS(gubbins::GubbinsRunStats);
	GDREGISTER_ABSTRACT_CLASS(gubbins::GubbinsSampler);
	GDREGISTER_CLASS(gubbins::GubbinsProbes);
	GDREGISTER_CLASS(gubbins::GubbinsHost);
	GDREGISTER_CLASS(gubbins::GubbinsRowSpec);
	GDREGISTER_CLASS(gubbins::GubbinsSource);
}

void unload_core() {
	gubbins::GubbinsProbes::free_shared();
	gubbins::GubbinsHost::free_installed();
	gubbins::GubbinsMachineMemory::shut_down();
}

} // namespace

/// The core: what every other module builds on. It always runs.
const gubbins::ModuleDefinition gubbins_module_core{
	{ "core", {}, false },
	&register_core_classes,
	&unload_core,
};
