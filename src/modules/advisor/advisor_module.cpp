#include <array>
#include <string_view>

#include <godot_cpp/core/class_db.hpp>

#include "core/module_definition.h"
#include "modules/advisor/advisor_settings.h"
#include "modules/advisor/gubbins_advice.h"
#include "modules/advisor/gubbins_advisor.h"
#include "modules/advisor/gubbins_calibration.h"
#include "modules/advisor/gubbins_rewrite_evidence.h"
#include "modules/advisor/gubbins_rewrite_prompt_builder.h"
#include "modules/advisor/gubbins_rewrite_rule.h"
#include "modules/advisor/gubbins_static_read.h"

namespace {

constexpr std::array<std::string_view, 3> ADVISOR_NEEDS{ "core", "diagnose", "guide" };

void register_advisor_classes() {
	GDREGISTER_CLASS(gubbins::GubbinsRewriteBlocker);
	GDREGISTER_CLASS(gubbins::GubbinsRewriteRule);
	GDREGISTER_CLASS(gubbins::GubbinsCalibration);
	GDREGISTER_CLASS(gubbins::GubbinsStaticRead);
	GDREGISTER_CLASS(gubbins::GubbinsAdvice);
	GDREGISTER_CLASS(gubbins::GubbinsRewriteEvidence);
	GDREGISTER_CLASS(gubbins::GubbinsRewritePromptBuilder);
	GDREGISTER_CLASS(gubbins::GubbinsAdvisor);
	gubbins::declare_advisor_settings();
}

} // namespace

/// The advisor: which change a finding's hot path needs, and the prompt to make it. It does nothing until a findings
/// view watches a diagnosis with a finding it advises on.
const gubbins::ModuleDefinition gubbins_module_advisor{
	{ gubbins::ADVISOR_MODULE, ADVISOR_NEEDS, true },
	&register_advisor_classes,
	&gubbins::GubbinsAdvisor::free_shared,
	&gubbins::GubbinsAdvisor::start_shared,
};
