#include <array>
#include <string_view>

#include <godot_cpp/core/class_db.hpp>

#include "core/figures/figure_catalogue.h"
#include "core/module_definition.h"
#include "modules/diagnose/bound_by_feed.h"
#include "modules/diagnose/gubbins_bound_by.h"
#include "modules/diagnose/gubbins_diagnosis.h"
#include "modules/diagnose/gubbins_finding.h"
#include "modules/diagnose/gubbins_rule.h"
#include "modules/diagnose/gubbins_scripted_metrics.h"
#include "modules/diagnose/gubbins_verify_source.h"
#include "modules/diagnose/hook_scan.h"
#include "modules/diagnose/log_figures.h"
#include "modules/diagnose/log_meter.h"
#include "modules/diagnose/rule_packs.h"

namespace {

constexpr std::array<std::string_view, 1> DIAGNOSE_NEEDS{ "core" };

void register_diagnose_classes() {
	GDREGISTER_INTERNAL_CLASS(gubbins::LogMeter);
	GDREGISTER_INTERNAL_CLASS(gubbins::HookScan);
	GDREGISTER_CLASS(gubbins::GubbinsBoundBy);
	GDREGISTER_CLASS(gubbins::GubbinsRule);
	GDREGISTER_CLASS(gubbins::GubbinsFinding);
	GDREGISTER_CLASS(gubbins::GubbinsScriptedMetrics);
	GDREGISTER_ABSTRACT_CLASS(gubbins::GubbinsVerifySource);
	GDREGISTER_CLASS(gubbins::GubbinsDiagnosis);
	gubbins::declare_rule_settings();
}

/// Adds the "Bound by" and the log figures to the catalogue, so a board shows them and a rule reads them.
void start_diagnose() {
	gubbins::register_figure_family(gubbins::GubbinsDiagnosis::MODULE, gubbins::bound_by_family());
	gubbins::register_figure_family(gubbins::GubbinsDiagnosis::MODULE, gubbins::log_family());
}

void unload_diagnose() {
	gubbins::unregister_figure_family(gubbins::log_family());
	gubbins::unregister_figure_family(gubbins::bound_by_family());
	gubbins::LogMeter::shut_down();
	gubbins::HookScan::shut_down();
	gubbins::GubbinsVerifySource::install(godot::Ref<gubbins::GubbinsVerifySource>());
}

} // namespace

/// Diagnose: the "Bound by" verdict, the rules engine and its findings.
const gubbins::ModuleDefinition gubbins_module_diagnose{
	{ gubbins::GubbinsDiagnosis::MODULE, DIAGNOSE_NEEDS, true },
	&register_diagnose_classes,
	&unload_diagnose,
	&start_diagnose,
};
