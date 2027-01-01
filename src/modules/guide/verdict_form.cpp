#include "modules/guide/verdict_form.h"

#include <cmath>

#include <godot_cpp/classes/time.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/typed_array.hpp>

#include "core/gubbins_host.h"
#include "core/gubbins_info.h"
#include "core/run_environment.h"
#include "core/text.h"
#include "modules/diagnose/logic/rule_engine.h"
#include "modules/diagnose/rule_packs.h"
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

/// What stands at the top of the form of a project's own rule.
constexpr const char *PROJECT_RULE = "This rule and its text belong to your project, not to godotGubbins. Its names can tell about your project. "
									 "Keep this form in your project.\n\n";

godot::String seconds_text(int64_t usec) {
	return godot::String::num_int64(std::llround(static_cast<double>(usec) / USEC_A_SECOND)) + " s";
}

/// Whether `rule` is one of the suite's own. A project can put a rule of its own in the place of one, under the same id.
bool is_of_the_suite(const godot::Ref<GubbinsRule> &rule) {
	return rule.is_valid() && rule->get_path().begins_with(CORE_PACK);
}

/// Whether the rule's own check of a cure waits for its time to pass.
bool is_checking(const GubbinsFinding &finding, const GubbinsDiagnosis &diagnosis) {
	const godot::TypedArray<GubbinsFinding> watched = diagnosis.get_verifying();
	for (int64_t index = 0; index < watched.size(); ++index) {
		const godot::Ref<GubbinsFinding> one = watched[index];
		if (one.is_valid() && one->get_number() == finding.get_number()) {
			return true;
		}
	}
	return false;
}

godot::String state_of(const GubbinsFinding &finding, const GubbinsDiagnosis &diagnosis) {
	const bool runs = diagnosis.is_held();
	if (!finding.is_resolved()) {
		return runs ? "It still stands."
					: "It stood when the diagnosis stopped, " +
						seconds_text(static_cast<int64_t>(godot::Time::get_singleton()->get_ticks_usec()) - diagnosis.get_stopped_usec()) +
						" ago. Nothing has measured it since. Use the action `findings`, and then ask for this form again.";
	}
	godot::String ended = "It ended after " + seconds_text(finding.get_resolved_usec() - finding.get_raised_usec()) + ". ";
	if (finding.is_verified()) {
		return ended + "The rule's own check says that its cause is cured.";
	}
	if (!is_checking(finding, diagnosis)) {
		return ended + "No check of a cure was completed.";
	}
	return ended + (runs ? "The rule's own check of a cure still runs. Ask for this form again later."
						 : "The diagnosis stopped before the rule's own check of a cure was over.");
}

} // namespace

godot::String verdict_form(const GubbinsFinding &finding, const GubbinsDiagnosis &diagnosis) {
	const godot::Ref<GubbinsRule> rule = finding.get_rule();
	const godot::Ref<GubbinsHost> english = GubbinsHost::in_source_language();
	const RunEnvironment environment = RunEnvironment::gather(**english);
	godot::String form = "# Verdict on the advice of " + finding.get_rule_id() + "\n\n";
	if (!is_of_the_suite(rule)) {
		form += PROJECT_RULE;
	}
	if (rule.is_valid()) {
		form += "- Rule: " + finding.get_rule_id() + ", version " + godot::String::num_int64(rule->get_version()) + ", " +
				string_of(diagnose::severity_name(static_cast<diagnose::Severity>(finding.get_severity()))) + "\n";
	}
	form += "- godotGubbins " + GubbinsInfo::get_version() + ", " + environment.engine + ", " + environment.renderer + ", " +
			environment.platform + "\n- Finding: " + state_of(finding, diagnosis) + "\n\n" +
			"| Figure | When it was raised | After your fix |\n|---|---|---|\n";
	const BlockWriter writer(**english);
	const godot::Dictionary measured = finding.get_evidence();
	const godot::Array ids = measured.keys();
	for (int64_t index = 0; index < ids.size(); ++index) {
		const godot::String id = ids[index];
		form += "| " + markdown_code(id) + " | " + writer.value(id, static_cast<double>(measured[ids[index]])) + " | |\n";
	}
	return form + QUESTIONS;
}

} // namespace gubbins::guide
