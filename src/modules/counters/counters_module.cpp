#include <array>
#include <string_view>

#include <godot_cpp/core/class_db.hpp>

#include "core/figures/figure_catalogue.h"
#include "core/module_definition.h"
#include "modules/counters/counter_figures.h"
#include "modules/counters/counter_reader.h"
#include "modules/counters/counters_settings.h"
#include "modules/counters/gubbins_counters.h"

namespace {

constexpr std::array<std::string_view, 1> COUNTERS_NEEDS{ "core" };

void register_counters_classes() {
	GDREGISTER_ABSTRACT_CLASS(gubbins::GubbinsCounters);
}

/// Adds the counter figures to the catalogue, so a board shows them and a rule reads them; nothing is read until one
/// is held.
void start_counters() {
	gubbins::register_figure_family(gubbins::COUNTERS_MODULE, gubbins::counters::counter_family());
}

void unload_counters() {
	gubbins::unregister_figure_family(gubbins::counters::counter_family());
	gubbins::counters::CounterReader::shared().shut_down();
}

} // namespace

/// Counters: the machine's and the process's processor use, the process's memory, the GPU's load and the video
/// memory, read once a second on a worker thread while a figure of theirs is held.
const gubbins::ModuleDefinition gubbins_module_counters{
	{ gubbins::COUNTERS_MODULE, COUNTERS_NEEDS, true },
	&register_counters_classes,
	&unload_counters,
	&start_counters,
};
