#include <array>
#include <string_view>

#include <godot_cpp/core/class_db.hpp>

#include "core/module_definition.h"
#include "modules/diagnose/gubbins_verify_source.h"
#include "modules/guide/guide_settings.h"
#include "modules/guide/gubbins_evidence.h"
#include "modules/guide/gubbins_evidence_writer.h"
#include "modules/guide/gubbins_findings_view.h"
#include "modules/guide/gubbins_guidance.h"
#include "modules/guide/gubbins_guidebook.h"
#include "modules/guide/gubbins_prompt_builder.h"
#include "modules/guide/gubbins_prompt_preview.h"
#include "modules/guide/gubbins_prompt_template.h"
#include "modules/guide/gubbins_rewrite_source.h"
#include "modules/guide/gubbins_scripted_rewrite_source.h"
#include "modules/guide/linked_findings.h"

namespace {

constexpr std::array<std::string_view, 2> GUIDE_NEEDS{ "core", "diagnose" };

void register_guide_classes() {
	GDREGISTER_CLASS(gubbins::GubbinsGuidanceFix);
	GDREGISTER_CLASS(gubbins::GubbinsGuidanceLink);
	GDREGISTER_CLASS(gubbins::GubbinsGuidance);
	GDREGISTER_CLASS(gubbins::GubbinsGuidebook);
	GDREGISTER_CLASS(gubbins::GubbinsPromptTemplate);
	GDREGISTER_CLASS(gubbins::GubbinsEvidence);
	GDREGISTER_CLASS(gubbins::GubbinsPrompt);
	GDREGISTER_CLASS(gubbins::GubbinsPromptBuilder);
	GDREGISTER_CLASS(gubbins::GubbinsEvidenceWriter);
	GDREGISTER_ABSTRACT_CLASS(gubbins::GubbinsRewriteSource);
	GDREGISTER_CLASS(gubbins::GubbinsScriptedRewriteSource);
	GDREGISTER_CLASS(gubbins::GubbinsPromptPreview);
	GDREGISTER_CLASS(gubbins::GubbinsFindingsView);
	gubbins::declare_guide_settings();
}

/// Makes the shared guidebook every diagnosis's verify source. It reads no pack until a diagnosis or a view asks.
void start_guide() {
	gubbins::GubbinsVerifySource::install(gubbins::GubbinsGuidebook::get_shared());
	gubbins::LinkedFindings::start_shared();
}

void unload_guide() {
	gubbins::LinkedFindings::free_shared();
	gubbins::GubbinsRewriteSource::install(godot::Ref<gubbins::GubbinsRewriteSource>());
	gubbins::GubbinsVerifySource::install(godot::Ref<gubbins::GubbinsVerifySource>());
	gubbins::GubbinsGuidebook::free_shared();
}

} // namespace

/// Guide: guidance for each rule, the findings view, "Copy prompt for an agent" with its preview, and evidence bundles.
const gubbins::ModuleDefinition gubbins_module_guide{
	{ gubbins::GUIDE_MODULE, GUIDE_NEEDS, true },
	&register_guide_classes,
	&unload_guide,
	&start_guide,
};
