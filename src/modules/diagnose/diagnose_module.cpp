#include <array>
#include <string_view>

#include <godot_cpp/core/class_db.hpp>

#include "core/module_definition.h"
#include "modules/diagnose/gubbins_diagnosis.h"
#include "modules/diagnose/gubbins_finding.h"
#include "modules/diagnose/gubbins_rule.h"
#include "modules/diagnose/gubbins_scripted_metrics.h"
#include "modules/diagnose/rule_packs.h"

namespace {

constexpr std::array<std::string_view, 1> DIAGNOSE_NEEDS{ "core" };

void register_diagnose_classes() {
	GDREGISTER_CLASS(gubbins::GubbinsRule);
	GDREGISTER_CLASS(gubbins::GubbinsFinding);
	GDREGISTER_CLASS(gubbins::GubbinsScriptedMetrics);
	GDREGISTER_CLASS(gubbins::GubbinsDiagnosis);
	gubbins::declare_rule_settings();
}

} // namespace

/// Diagnose: the rules engine and its findings.
const gubbins::ModuleDefinition gubbins_module_diagnose{
	{ "diagnose", DIAGNOSE_NEEDS, true },
	&register_diagnose_classes,
	nullptr,
};
