#include "modules/advisor/logic/verdict.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include "modules/diagnose/logic/trigger_compiler.h"

namespace gubbins::advisor {

namespace {

/// How a rule came out for one hot path.
struct Outcome {
	/// Whether its signals hold; `known` is false where one of them is not measured.
	bool held = false;
	bool known = false;
	/// The first blocker that holds, or null.
	const RewriteRules::Blocker *blocker = nullptr;
	double confidence = 0.0;
	/// Whether it may be advised: it holds with no blocker, and is confident enough.
	bool stands = false;
	const CalibrationEntry *calibration = nullptr;
};

double evaluate(RewriteRules::Expression &expression, std::span<const double> values) {
	return diagnose::evaluate(expression.program, expression.state, values, 0);
}

std::string percent_text(double share) {
	return std::to_string(std::lround(share * 100.0)) + " %";
}

} // namespace

Sentence gain_of(double hot_ms, std::string_view shape, const CalibrationEntry *calibration) {
	if (shape.empty()) {
		return { "Not yet measured: no calibration pair has this shape of work.", {} };
	}
	if (calibration == nullptr) {
		return { "Not yet measured: the calibration pairs are not timed on this platform.", {} };
	}
	if (std::isnan(hot_ms)) {
		return { "Not yet measured: the hot path's own time is not known.", {} };
	}
	const std::string_view ms = hot_figure_name(HotFigure::MS);
	return { "{low} to {high} a frame, by the calibration of {shape}.",
		{ { "low", metric_text(ms, hot_ms * (1.0 - 1.0 / calibration->low)) },
				{ "high", metric_text(ms, hot_ms * (1.0 - 1.0 / calibration->high)) },
				{ "shape", std::string(shape) } } };
}

void RewriteRules::load(std::span<const RewriteRuleSpec> specs, const diagnose::RuleOverrides &overrides) {
	metrics_.clear();
	rules_.clear();
	problems_.clear();
	skipped_.clear();
	for (const auto &[id, value] : overrides) {
		if (std::none_of(specs.begin(), specs.end(), [&id](const RewriteRuleSpec &spec) { return spec.id == id; })) {
			problems_.push_back({ id, "override", 0, "the override names no rewrite rule" });
		} else if (value.severity.has_value()) {
			problems_.push_back({ id, "override", 0, "a rewrite rule has no severity: use off or on" });
		}
	}
	for (std::size_t index = 0; index < specs.size(); ++index) {
		const RewriteRuleSpec &spec = specs[index];
		if (spec.id.empty()) {
			problems_.push_back({ spec.id, "id", 0, "a rule needs an id" });
			continue;
		}
		const auto same_id = [&spec](const RewriteRuleSpec &other) { return other.id == spec.id; };
		const auto here = specs.begin() + static_cast<std::ptrdiff_t>(index);
		if (std::any_of(specs.begin(), here, same_id)) {
			// The last of its id stood in this one's place already.
			continue;
		}
		const RewriteRuleSpec *last = &spec;
		for (const RewriteRuleSpec &later : specs.subspan(index + 1)) {
			if (later.id == spec.id) {
				last = &later;
			}
		}
		const diagnose::RuleOverride *changed = diagnose::override_of(overrides, spec.id);
		if (!(changed != nullptr && changed->enabled.has_value() ? *changed->enabled : last->enabled)) {
			skipped_.push_back(spec.id);
			continue;
		}
		Rule rule;
		if (compile_rule(*last, rule)) {
			rules_.push_back(std::move(rule));
		}
	}
}

bool RewriteRules::compile_rule(const RewriteRuleSpec &spec, Rule &rule) {
	if (!is_step_of(spec.step, spec.target)) {
		problems_.push_back({ spec.id, "step", 0,
				"'" + std::string(step_name(spec.step)) + "' is not a step of " + std::string(target_name(spec.target)) });
		return false;
	}
	rule.id = spec.id;
	rule.title = spec.title;
	rule.target = spec.target;
	rule.step = spec.step;
	rule.gain_shape = spec.gain_shape;
	rule.guidance_id = spec.guidance_id;
	if (!compile_expression(spec.id, "when", spec.when, rule.when) ||
			!compile_expression(spec.id, "confidence", spec.confidence, rule.confidence) ||
			!compile_text(spec.id, "why", spec.why, rule.why) ||
			!compile_text(spec.id, "not_held_reason", spec.not_held_reason, rule.not_held_reason)) {
		return false;
	}
	for (const BlockerSpec &blocker : spec.blockers) {
		Blocker compiled;
		compiled.engine_bound = blocker.engine_bound;
		if (blocker.reason.empty()) {
			problems_.push_back({ spec.id, "blockers", 0, "a blocker needs a reason" });
			return false;
		}
		if (!compile_expression(spec.id, "blockers, when", blocker.when, compiled.when) ||
				!compile_text(spec.id, "blockers, reason", blocker.reason, compiled.reason)) {
			return false;
		}
		rule.blockers.push_back(std::move(compiled));
	}
	return true;
}

bool RewriteRules::compile_expression(
		const std::string &id, const std::string &field, const std::string &text, Expression &out) {
	diagnose::CompileError error;
	if (!diagnose::compile(text, diagnose::ExpressionKind::SNAPSHOT, metrics_, out.program, error)) {
		problems_.push_back({ id, field, error.column, error.reason });
		return false;
	}
	out.state = diagnose::ProgramState(out.program, 1);
	return true;
}

bool RewriteRules::compile_text(const std::string &id, const std::string &field, const std::string &text, Text &out) {
	out.key = text;
	for (const std::string_view name : placeholders_of(text)) {
		const std::optional<std::uint32_t> slot = metrics_.resolve(name);
		if (!slot.has_value()) {
			problems_.push_back({ id, field, 0, "unknown metric '" + std::string(name) + "'" });
			return false;
		}
		out.slots.push_back(*slot);
	}
	return true;
}

Sentence RewriteRules::fill(const Text &text, std::span<const double> values) const {
	Sentence sentence;
	sentence.key = text.key;
	for (const std::uint32_t slot : text.slots) {
		const std::string_view name = metrics_.name_of(slot);
		std::string written = metric_text(name, values[slot]);
		const bool measured = !written.empty();
		sentence.values.push_back({ std::string(name), measured ? std::move(written) : "not measured", !measured });
	}
	return sentence;
}

Verdict RewriteRules::judge(std::vector<double> values, const VerdictContext &context) {
	values.resize(metrics_.slot_count(), std::numeric_limits<double>::quiet_NaN());
	const Thresholds &thresholds = context.thresholds;
	const double hot_ms = values[HotPathMetrics::slot_of(HotFigure::MS)];

	std::vector<Outcome> outcomes(rules_.size());
	// The rule whose port the engine's own time rules out, and that blocker.
	std::optional<std::size_t> engine_bound;
	const Blocker *engine_blocker = nullptr;
	// The calibration's slot is each rule's own: the least ratio measured, so a rule never rests on the best run.
	const auto calibrate = [&values](const Outcome &outcome) {
		values[HotPathMetrics::CALIBRATION_SLOT] = outcome.calibration != nullptr ?
				outcome.calibration->low :
				std::numeric_limits<double>::quiet_NaN();
	};
	const auto filled = [this, &values, &outcomes, &calibrate](std::size_t rule, const Text &text) {
		calibrate(outcomes[rule]);
		return fill(text, values);
	};
	for (std::size_t index = 0; index < rules_.size(); ++index) {
		Rule &rule = rules_[index];
		Outcome &outcome = outcomes[index];
		outcome.calibration = calibration_for(context.calibration, rule.gain_shape, rule.target, context.platform);
		calibrate(outcome);
		const double when = evaluate(rule.when, values);
		outcome.known = !std::isnan(when);
		outcome.held = diagnose::holds(when);
		if (!outcome.held) {
			continue;
		}
		for (Blocker &blocker : rule.blockers) {
			if (!diagnose::holds(evaluate(blocker.when, values))) {
				continue;
			}
			if (outcome.blocker == nullptr) {
				outcome.blocker = &blocker;
			}
			if (blocker.engine_bound && is_port(rule.target) && !engine_bound.has_value()) {
				engine_bound = index;
				engine_blocker = &blocker;
			}
		}
		const double confidence = evaluate(rule.confidence, values);
		outcome.confidence = std::isnan(confidence) ? 0.0 : std::clamp(confidence, 0.0, 1.0);
		outcome.stands = outcome.blocker == nullptr && outcome.confidence >= thresholds.maybe;
	}

	Verdict verdict;
	for (const Target target : { Target::DO_LESS_WORK, Target::SCRIPT_FIX }) {
		for (std::size_t index = 0; index < rules_.size(); ++index) {
			if (rules_[index].target == target && outcomes[index].stands) {
				verdict.steps.push_back({ index, outcomes[index].confidence, filled(index, rules_[index].why) });
			}
		}
	}

	// The rule of the most confidence that stands and is `wanted`, the first of a tie.
	const auto most_confident = [this, &outcomes](bool (*wanted)(Target)) {
		std::optional<std::size_t> best;
		for (std::size_t index = 0; index < rules_.size(); ++index) {
			if (outcomes[index].stands && wanted(rules_[index].target) &&
					(!best.has_value() || outcomes[index].confidence > outcomes[*best].confidence)) {
				best = index;
			}
		}
		return best;
	};
	verdict.recommended = most_confident([](Target target) { return is_gpu(target); });
	if (!verdict.recommended.has_value()) {
		verdict.recommended = most_confident([](Target target) { return target == Target::NATIVE_CPP; });
	}
	if (!verdict.recommended.has_value()) {
		verdict.recommended = most_confident([](Target target) { return !is_port(target); });
	}

	if (verdict.recommended.has_value()) {
		const std::size_t chosen = *verdict.recommended;
		const Rule &rule = rules_[chosen];
		verdict.confidence = outcomes[chosen].confidence;
		verdict.strength = verdict.confidence >= thresholds.strong ? Strength::STRONG : Strength::MAYBE;
		verdict.why = filled(chosen, rule.why);
		if (is_port(rule.target)) {
			verdict.calibration = outcomes[chosen].calibration;
			verdict.gain = gain_of(hot_ms, rule.gain_shape, verdict.calibration);
		} else {
			verdict.gain = { "Not estimated: measure the hot path before and after the change.", {} };
		}
	} else {
		verdict.why = engine_bound.has_value() ?
				filled(*engine_bound, engine_blocker->reason) :
				Sentence{ "No signal of this hot path calls for a rewrite.", {} };
		verdict.gain = { "None: no rewrite is advised.", {} };
	}

	for (std::size_t index = 0; index < rules_.size(); ++index) {
		const Rule &rule = rules_[index];
		const Outcome &outcome = outcomes[index];
		if (!is_port(rule.target) || verdict.recommended == index) {
			continue;
		}
		Sentence reason;
		if (!outcome.known) {
			reason = { "Not judged: a figure that it needs is not measured.", {} };
		} else if (!outcome.held) {
			reason = rule.not_held_reason.key.empty() ? Sentence{ "Its signals do not hold.", {} } :
														filled(index, rule.not_held_reason);
		} else if (outcome.blocker != nullptr) {
			reason = filled(index, outcome.blocker->reason);
		} else if (!outcome.stands) {
			reason = { "The evidence for it is weak (confidence {confidence}).",
				{ { "confidence", percent_text(outcome.confidence) } } };
		} else {
			// It stands, so a port was recommended.
			reason = { "It fits, but ranks after {chosen}.", { { "chosen", rules_[*verdict.recommended].title, true } } };
		}
		verdict.lost.push_back({ index, std::move(reason) });
	}
	return verdict;
}

} // namespace gubbins::advisor
