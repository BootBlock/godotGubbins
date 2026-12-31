#include "modules/advisor/rewrite_judge.h"

#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

#include <godot_cpp/classes/os.hpp>
#include <godot_cpp/core/error_macros.hpp>
#include <godot_cpp/variant/string.hpp>
#include <godot_cpp/variant/string_name.hpp>

#include "core/gubbins_host.h"
#include "core/text.h"
#include "modules/advisor/advisor_settings.h"
#include "modules/advisor/logic/hot_path_metrics.h"
#include "modules/diagnose/logic/rule_engine.h"
#include "modules/diagnose/rule_packs.h"

namespace gubbins {

namespace {

/// What no advice can rest on, stated in every one: the profiler that would name each function's own time.
constexpr const char *NO_PROFILER =
		"The editor's script profiler is not reachable from an editor plugin in Godot 4.8, so this advice does not use it.";

GubbinsAdvice::NamedRule named(const advisor::RewriteRules::Rule &rule, advisor::Sentence text) {
	return { rule.id, rule.title, rule.target, rule.step, rule.guidance_id, std::move(text) };
}

} // namespace

void RewriteJudge::set_rules(const godot::TypedArray<GubbinsRewriteRule> &rules) {
	own_rules_ = rules;
	loaded_ = false;
}

void RewriteJudge::set_calibration(const godot::Ref<GubbinsCalibration> &calibration) {
	own_calibration_ = calibration;
	loaded_ = false;
}

godot::PackedStringArray RewriteJudge::rule_ids() {
	ensure_loaded();
	godot::PackedStringArray ids;
	for (const advisor::RewriteRules::Rule &rule : rules_.rules()) {
		ids.push_back(string_of(rule.id));
	}
	return ids;
}

godot::PackedStringArray RewriteJudge::problems() {
	ensure_loaded();
	return problems_;
}

void RewriteJudge::load_ahead() {
	if (!loaded_ && own_rules_.is_empty()) {
		ahead_.add(configured_packs(CORE_REWRITE_PACK, ADVISOR_PACKS_SETTING));
	}
}

void RewriteJudge::ensure_loaded() {
	if (loaded_) {
		return;
	}
	loaded_ = true;
	std::vector<diagnose::LoadProblem> faults;
	std::vector<advisor::RewriteRuleSpec> specs;
	if (own_rules_.is_empty()) {
		const PackContents contents = collect_pack(configured_packs(CORE_REWRITE_PACK, ADVISOR_PACKS_SETTING),
				CORE_REWRITE_PACK, GubbinsRewriteRule::get_class_static());
		for (const godot::Ref<godot::Resource> &resource : contents.resources) {
			const godot::Ref<GubbinsRewriteRule> rule = resource;
			specs.push_back(rule->to_spec());
		}
		for (const PackProblem &problem : contents.problems) {
			faults.push_back(diagnose::LoadProblem{ utf8_of(problem.path), "pack", 0, problem.reason });
		}
		ahead_.clear();
	} else {
		for (int64_t index = 0; index < own_rules_.size(); ++index) {
			const godot::Ref<GubbinsRewriteRule> rule = own_rules_[index];
			if (rule.is_valid()) {
				specs.push_back(rule->to_spec());
			}
		}
	}
	const diagnose::RuleOverrides overrides = configured_overrides(ADVISOR_OVERRIDES_SETTING, faults);
	rules_.load(specs, overrides);
	faults.insert(faults.end(), rules_.problems().begin(), rules_.problems().end());

	problems_.clear();
	for (const diagnose::LoadProblem &problem : faults) {
		problems_.push_back(string_of(problem.message()));
	}
	const godot::Ref<GubbinsCalibration> held =
			own_calibration_.is_valid() ? own_calibration_ : GubbinsCalibration::shipped();
	calibration_.clear();
	if (held.is_valid()) {
		calibration_ = held->parsed();
		for (const godot::String &problem : held->get_problems()) {
			problems_.push_back("calibration: " + problem);
		}
	}
	for (const godot::String &problem : problems_) {
		ERR_PRINT("godotGubbins: a rewrite rule, an override or the calibration has a fault: " + problem);
	}
}

godot::Ref<GubbinsAdvice> RewriteJudge::judge(const HotPathReading &reading, const GubbinsHost &host) {
	ensure_loaded();
	const advisor::HotPathMetrics &metrics = rules_.metrics();
	std::vector<double> values = metrics.unmeasured();
	if (reading.marks.has_value()) {
		advisor::HotPathMetrics::put(*reading.marks, values);
	}
	if (reading.proof != nullptr) {
		advisor::HotPathMetrics::put(reading.proof->proof(), values);
	}
	const godot::StringName tier = host.tier_name();
	for (std::size_t index = 0; index < metrics.budgets().size(); ++index) {
		const std::string_view budget =
				std::string_view(metrics.budgets()[index]).substr(advisor::BUDGET_PREFIX.size());
		values[advisor::HotPathMetrics::first_budget_slot() + index] =
				host.budget(godot::StringName(string_of(budget)), tier);
	}
	for (const auto &[id, value] : reading.figures) {
		if (const std::optional<std::uint32_t> slot = metrics.find(id)) {
			values[*slot] = value;
		} else if (!id.starts_with(advisor::BUDGET_PREFIX)) {
			// A budget that no rule reads is no fault; any other unknown figure is.
			ERR_PRINT("godotGubbins: a hot path has no figure named '" + string_of(id) + "'.");
		}
	}

	const std::string platform = utf8_of(godot::OS::get_singleton()->get_name().to_lower());
	advisor::VerdictContext context;
	context.calibration = calibration_;
	context.platform = platform;
	context.hot_path = reading.name;
	context.unread = reading.unread;
	context.notes = reading.notes;
	context.types = reading.types;
	context.thresholds = configured_thresholds();
	const advisor::Verdict verdict = rules_.judge(values, context);

	GubbinsAdvice::Content content;
	content.hot_path = reading.name;
	content.script_path = reading.script_path;
	content.lines = reading.lines;
	content.source_lines = reading.source_lines;
	for (std::uint32_t slot = 0; slot < advisor::HotPathMetrics::CALIBRATION_SLOT; ++slot) {
		content.figures.emplace_back(metrics.name_of(slot), verdict.values[slot]);
	}
	const std::span<const advisor::RewriteRules::Rule> loaded = rules_.rules();
	if (verdict.recommended.has_value()) {
		content.recommended = named(loaded[*verdict.recommended], verdict.why);
	}
	content.why = verdict.why;
	content.strength = verdict.strength;
	content.confidence = verdict.confidence;
	for (const advisor::AdvisedStep &step : verdict.steps) {
		content.steps.push_back(named(loaded[step.rule], step.why));
	}
	for (const advisor::LostPort &lost : verdict.lost) {
		content.lost.push_back(named(loaded[lost.rule], lost.reason));
	}
	content.gain = verdict.gain;
	content.sources = reading.sources;
	if (!reading.unread.empty()) {
		content.sources.push_back({ "Not read: {calls}. This script does not show the code that these run. Put a cost "
									"scope there to see its time.",
				{ { "calls", reading.unread } } });
	}
	if (verdict.calibration != nullptr) {
		const advisor::CalibrationEntry &entry = *verdict.calibration;
		content.sources.push_back({ "The gain: the calibration of {shape} on {platform}, measured on {date} with Godot "
									"{engine} ({method}).",
				{ { "shape", entry.shape }, { "platform", entry.platform }, { "date", entry.measured_on },
						{ "engine", entry.engine }, { "method", entry.method } } });
	}
	content.sources.push_back({ NO_PROFILER, {} });
	return GubbinsAdvice::of(std::move(content));
}

} // namespace gubbins
