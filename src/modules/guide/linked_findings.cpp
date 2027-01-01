#include "modules/guide/linked_findings.h"

#include <algorithm>
#include <memory>
#include <string_view>
#include <utility>

#include <godot_cpp/classes/scene_tree.hpp>
#include <godot_cpp/classes/time.hpp>
#include <godot_cpp/variant/callable_method_pointer.hpp>

#include "core/figures/frame_reading.h"
#include "core/gubbins_host.h"
#include "core/gubbins_sampler.h"
#include "core/running_tree.h"
#include "core/text.h"
#include "modules/diagnose/logic/rule_engine.h"
#include "modules/diagnose/rule_packs.h"
#include "modules/guide/guide_settings.h"
#include "modules/guide/verdict_form.h"

namespace gubbins {

namespace {

constexpr double USEC_A_SECOND = 1'000'000.0;
const char *const SIGNAL_PROCESS = "process_frame";

int64_t now_usec() {
	return static_cast<int64_t>(godot::Time::get_singleton()->get_ticks_usec());
}

double seconds_of(int64_t usec) {
	return static_cast<double>(std::max<int64_t>(usec, 0)) / USEC_A_SECOND;
}

AgentFinding::Rewrite rewrite_of(GubbinsRewriteSource::AdviceState state) {
	using State = GubbinsRewriteSource::AdviceState;
	switch (state) {
		case State::GATHERING:
			return AgentFinding::Rewrite::GATHERING;
		case State::READY:
			return AgentFinding::Rewrite::READY;
		case State::UNKNOWN:
			return AgentFinding::Rewrite::NOT_KNOWN;
		case State::NOT_WORTH_IT:
			return AgentFinding::Rewrite::NOT_WORTH_IT;
		case State::NONE:
			break;
	}
	return AgentFinding::Rewrite::NONE;
}

} // namespace

LinkedFindings *LinkedFindings::shared_ = nullptr;

void LinkedFindings::start_shared() {
	shared_ = new LinkedFindings;
	set_agent_findings_source(shared_);
}

void LinkedFindings::free_shared() {
	set_agent_findings_source(nullptr);
	delete std::exchange(shared_, nullptr);
}

void LinkedFindings::on_shared_frame() {
	if (shared_ != nullptr) {
		shared_->on_frame();
	}
}

bool LinkedFindings::prepare_start() {
	if (holds_) {
		return true;
	}
	if (!ahead_.has_value()) {
		ahead_.emplace();
		ahead_->add(configured_packs());
		ahead_->add(configured_packs(CORE_GUIDANCE_PACK, GUIDANCE_PACKS_SETTING));
	}
	return ahead_->is_ready();
}

void LinkedFindings::run_for(double seconds) {
	if (seconds <= 0.0) {
		until_usec_ = 0;
		if (holders_ == 0) {
			let_go();
		}
		return;
	}
	start();
	until_usec_ = now_usec() + static_cast<int64_t>(seconds * USEC_A_SECOND);
}

void LinkedFindings::run_at_least(double seconds) {
	start();
	until_usec_ = std::max(until_usec_, now_usec() + static_cast<int64_t>(seconds * USEC_A_SECOND));
}

void LinkedFindings::start() {
	if (holds_) {
		return;
	}
	godot::SceneTree *tree = running_tree();
	if (tree == nullptr) {
		return;
	}
	const int64_t began = now_usec();
	diagnosis_ = GubbinsDiagnosis::to_join();
	const bool ran = diagnosis_->is_held();
	holds_ = diagnosis_->acquire();
	ahead_.reset();
	if (!holds_) {
		return;
	}
	rewrites_ = GubbinsRewriteSource::get_serving();
	if (rewrites_.is_valid()) {
		rewrites_->watch(diagnosis_);
	}
	tree->connect(SIGNAL_PROCESS, callable_mp_static(&LinkedFindings::on_shared_frame));
	tree_id_ = godot::ObjectID(tree->get_instance_id());
	seen_usec_ = now_usec();
	paused_usec_ = 0;
	until_usec_ = 0;
	start_us_ = ran ? 0 : seen_usec_ - began;
}

void LinkedFindings::hold() {
	++holders_;
	start();
}

void LinkedFindings::release() {
	// The next frame ends it where no time is left.
	--holders_;
}

void LinkedFindings::let_go() {
	if (!holds_) {
		return;
	}
	holds_ = false;
	if (godot::Object *tree = godot::ObjectDB::get_instance(tree_id_)) {
		tree->disconnect(SIGNAL_PROCESS, callable_mp_static(&LinkedFindings::on_shared_frame));
	}
	if (rewrites_.is_valid()) {
		rewrites_->unwatch(diagnosis_);
		rewrites_.unref();
	}
	diagnosis_->release();
}

void LinkedFindings::on_frame() {
	const int64_t now = now_usec();
	if (const godot::SceneTree *tree = running_tree(); tree != nullptr && tree->is_paused()) {
		paused_usec_ += now - seen_usec_;
	}
	seen_usec_ = now;
	if (now >= until_usec_ && holders_ == 0) {
		let_go();
	}
}

std::vector<godot::Ref<GubbinsFinding>> LinkedFindings::known() const {
	std::vector<godot::Ref<GubbinsFinding>> findings;
	if (diagnosis_.is_null()) {
		return findings;
	}
	const godot::TypedArray<GubbinsFinding> standing = diagnosis_->get_findings();
	for (int64_t index = 0; index < standing.size(); ++index) {
		findings.emplace_back(standing[index]);
	}
	const auto &ended = diagnosis_->ended().kept();
	findings.insert(findings.end(), ended.begin(), ended.end());
	return findings;
}

AgentFinding LinkedFindings::described(const godot::Ref<GubbinsFinding> &finding, int64_t now) const {
	AgentFinding told;
	told.number = finding->get_number();
	told.rule = utf8_of(finding->get_rule_id());
	told.severity = diagnose::severity_name(static_cast<diagnose::Severity>(finding->get_severity()));
	told.cost_ms = finding->get_cost_ms();
	if (const godot::Ref<GubbinsRule> rule = finding->get_rule(); rule.is_valid()) {
		told.rule_version = utf8_of(godot::String::num_int64(rule->get_version()));
		told.title = utf8_of(GubbinsHost::get_installed()->translate(rule->get_title()));
		told.costs_no_time = rule->costs_no_frame_time();
	}
	told.raised_s = seconds_of(now - finding->get_raised_usec());
	told.has_ended = finding->is_resolved();
	told.ended_s = told.has_ended ? seconds_of(now - finding->get_resolved_usec()) : 0.0;
	told.is_verified = finding->is_verified();
	if (rewrites_.is_valid()) {
		const GubbinsRewriteSource::Advice advice = rewrites_->advice_for(finding);
		told.rewrite = rewrite_of(advice.state);
		told.rewrite_reason = utf8_of(advice.reason);
	}
	return told;
}

AgentFindings LinkedFindings::read() {
	AgentFindings told;
	told.has_advisor = GubbinsRewriteSource::get_serving().is_valid();
	if (diagnosis_.is_null()) {
		return told;
	}
	const int64_t now = now_usec();
	// Somebody else, such as a findings view, can keep it running after this hold ended.
	told.runs = diagnosis_->is_held();
	told.is_held_here = holds_;
	told.is_shared = told.runs && (!holds_ || diagnosis_->holder_count() > 1);
	if (diagnosis_->get_started_usec() >= 0) {
		told.ran_s = seconds_of((told.runs ? now : diagnosis_->get_stopped_usec()) - diagnosis_->get_started_usec());
	}
	told.left_s = holds_ ? seconds_of(std::max<int64_t>(until_usec_ - now, 0)) : 0.0;
	told.stopped_s = told.runs ? 0.0 : seconds_of(now - diagnosis_->get_stopped_usec());
	told.paused_s = seconds_of(paused_usec_);
	told.start_us = std::exchange(start_us_, 0);
	for (const godot::Ref<GubbinsFinding> &finding : known()) {
		told.findings.push_back(described(finding, now));
	}
	if (const GubbinsSampler *sampler = diagnosis_->sampler(); told.runs && sampler != nullptr) {
		const godot::Ref<GubbinsHost> host = GubbinsHost::get_installed();
		told.frame = read_frame(*sampler, *host.ptr());
		told.held_by = told.frame->pace.held() ? utf8_of(host->frame_cap_name()) : std::string();
	}
	told.ended_dropped = diagnosis_->ended().dropped();
	const std::vector<GubbinsDiagnosis::RuleGap> gaps = diagnosis_->rule_gaps();
	told.rules = static_cast<std::int64_t>(gaps.size());
	for (const GubbinsDiagnosis::RuleGap &gap : gaps) {
		if (!gap.unmeasured.empty()) {
			told.no_value.push_back({ gap.id, gap.unmeasured });
		} else if (gap.left_usec > 0) {
			told.too_early.push_back({ gap.id, seconds_of(gap.left_usec) });
		}
	}
	for (const diagnose::SkippedRule &skipped : diagnosis_->skipped_rules()) {
		(skipped.is_off ? told.off : told.not_here).push_back(skipped.id);
	}
	const godot::PackedStringArray problems = diagnosis_->get_problems();
	for (const godot::String &problem : problems) {
		told.problems.push_back(utf8_of(problem));
	}
	return told;
}

AgentPrompt LinkedFindings::prompt(const std::string &which, AgentPromptKind kind) {
	const std::string_view digits = std::string_view(which).substr(which.starts_with('#') ? 1 : 0);
	const bool is_number = !digits.empty() && digits.find_first_not_of("0123456789") == std::string_view::npos;
	const int64_t number = is_number ? string_of(digits).to_int() : 0;
	const godot::String rule = string_of(which);
	std::vector<godot::Ref<GubbinsFinding>> found;
	for (const godot::Ref<GubbinsFinding> &finding : known()) {
		if (is_number ? finding->get_number() == number : finding->get_rule_id() == rule) {
			found.push_back(finding);
			// At most one finding of a rule stands, and it is the one that the rule names.
			if (!finding->is_resolved()) {
				break;
			}
		}
	}
	AgentPrompt prompt;
	if (found.empty()) {
		prompt.problem = "No finding has this name. Use the action `findings` for those that there are.";
		return prompt;
	}
	if (found.size() > 1) {
		for (const godot::Ref<GubbinsFinding> &finding : found) {
			prompt.choices.push_back(finding->get_number());
		}
		return prompt;
	}
	const godot::Ref<GubbinsFinding> &finding = found.front();
	prompt.finding = described(finding, now_usec());
	if (kind == AgentPromptKind::VERDICT) {
		prompt.write = [form = utf8_of(guide::verdict_form(**finding, **diagnosis_))] {
			AgentPrompt::Text text;
			text.text = form;
			return text;
		};
		return prompt;
	}
	if (!prompts_.has_value()) {
		prompts_.emplace();
	}
	const GubbinsRewriteSource::Prepared prepared =
			kind == AgentPromptKind::TASK ? prompts_->task(finding) : prompts_->rewrite(finding, GubbinsRewriteSource::get_serving());
	std::optional<guide::PromptParts> parts =
			prepared.builder.is_valid() ? prepared.builder->parts_of(prepared.evidence) : std::nullopt;
	if (!parts.has_value()) {
		if (kind == AgentPromptKind::TASK) {
			prompt.problem = "The prompt could not be built: the project's prompt template was not found.";
		} else {
			prompt.problem = holds_ ? "No rewrite advice on this finding is ready."
									: "The rewrite advice ended with the time of the diagnosis. Use the action `findings` again, and then `rewrite`.";
		}
		return prompt;
	}
	prompt.write = [parts = std::make_shared<const guide::PromptParts>(std::move(*parts))] {
		guide::BuiltPrompt built = parts->build();
		AgentPrompt::Text text;
		text.text = std::move(built.text);
		for (const std::size_t count : built.redactions) {
			text.redacted += static_cast<std::int64_t>(count);
		}
		text.cut = std::move(built.cut_labels);
		text.is_cut_short = built.truncated;
		return text;
	};
	return prompt;
}

} // namespace gubbins
