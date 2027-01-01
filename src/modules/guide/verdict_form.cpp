#include "modules/guide/verdict_form.h"

#include <cmath>

#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/dictionary.hpp>

#include "core/gubbins_info.h"
#include "core/run_environment.h"
#include "core/text.h"
#include "modules/diagnose/logic/rule_engine.h"
#include "modules/guide/prompt_blocks.h"

namespace gubbins::guide {

namespace {

constexpr double USEC_A_SECOND = 1'000'000.0;

/// What is left for the reader of the prompt to say. A question with a yes or no comes before the reason.
constexpr const char *QUESTIONS = R"(
## Yours to fill in

Write "not checked" where you did not check. Leave out the names of your project, its scenes, nodes, scripts and people.

- Text used (prompt, rewrite, both):
- Was the finding true (yes, no)? How you measured it yourself:
- Was the cause in the text the right one (yes, no)? The real cause:
- Did the advised fix work (yes, in part, no, not tried)? What you changed:
- What was wrong, missing or not clear in the text. Quote the sentence:
)";

godot::String state_of(const GubbinsFinding &finding) {
	if (!finding.is_resolved()) {
		return "It still stands.";
	}
	const double stood_s = static_cast<double>(finding.get_resolved_usec() - finding.get_raised_usec()) / USEC_A_SECOND;
	return "It ended after " + godot::String::num_int64(std::llround(stood_s)) + " s. " +
			(finding.is_verified() ? "The rule's own check says that its cause is cured." : "The rule's own check did not confirm a cure.");
}

} // namespace

godot::String verdict_form(const GubbinsFinding &finding, const GubbinsHost &host) {
	const godot::Ref<GubbinsRule> rule = finding.get_rule();
	const RunEnvironment environment = RunEnvironment::gather(host);
	godot::String form = "# Verdict on the advice of " + finding.get_rule_id() + "\n\n";
	if (rule.is_valid()) {
		form += "- Rule: " + finding.get_rule_id() + ", version " + godot::String::num_int64(rule->get_version()) + ", " +
				string_of(diagnose::severity_name(static_cast<diagnose::Severity>(finding.get_severity()))) + "\n";
	}
	form += "- godotGubbins " + GubbinsInfo::get_version() + ", " + environment.engine + ", " + environment.renderer + ", " +
			environment.platform + "\n- Finding: " + state_of(finding) + "\n\n" +
			"| Figure | When it was raised | After your fix |\n|---|---|---|\n";
	const BlockWriter writer(host);
	const godot::Dictionary measured = finding.get_evidence();
	const godot::Array ids = measured.keys();
	for (int64_t index = 0; index < ids.size(); ++index) {
		const godot::String id = ids[index];
		form += "| " + markdown_code(id) + " | " + writer.value(id, static_cast<double>(measured[ids[index]])) + " | |\n";
	}
	return form + QUESTIONS;
}

} // namespace gubbins::guide
