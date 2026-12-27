#include "modules/advisor/logic/verdict.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <tuple>
#include <utility>

#include "modules/diagnose/logic/trigger_compiler.h"

namespace gubbins::advisor {

namespace {

/// How a rule came out for one hot path.
struct Outcome {
	/// Whether its signals hold; `known` is false where one of them, or a figure that its `why` states, is not
	/// measured.
	bool held = false;
	bool known = false;
	/// Whether a proof that it needs is missing.
	bool unproven = false;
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

/// Whether `rule`'s signals name a proof, and whether one that they name is missing.
bool reads_proof(const RewriteRules::Rule &rule) {
	const std::vector<diagnose::Op> &ops = rule.when.program.ops;
	return std::any_of(ops.begin(), ops.end(), [](const diagnose::Op &op) {
		return op.code == diagnose::OpCode::METRIC && HotPathMetrics::is_proof(op.operand);
	});
}

bool lacks_proof(const RewriteRules::Rule &rule, std::span<const double> values) {
	const std::vector<diagnose::Op> &ops = rule.when.program.ops;
	return std::any_of(ops.begin(), ops.end(), [&values](const diagnose::Op &op) {
		return op.code == diagnose::OpCode::METRIC && HotPathMetrics::is_proof(op.operand) &&
				std::isnan(values[op.operand]);
	});
}

std::string percent_text(double share) {
	return std::to_string(std::lround(share * 100.0)) + " %";
}

} // namespace

std::string_view type_gap_text(TypeGap gap) {
	switch (gap) {
		case TypeGap::NOT_ASKED:
			return "Some types in the script are not known, so nothing proves that the work can leave the main thread. Turn "
				   "on the Project Setting gubbins/advisor/read_types to let the advisor ask the engine for them.";
		case TypeGap::NOT_ANSWERED:
			return "Some types in the script are not known, so nothing proves that the work can leave the main thread. The "
				   "engine gave no answer about them.";
		case TypeGap::NOT_TYPED:
			return "Some values in the script have no type, so nothing proves that the work can leave the main thread. Give "
				   "each variable, parameter and array a type.";
		case TypeGap::NONE:
			break;
	}
	return {};
}

namespace {

/// Why nothing can be said of a path whose time may be in code that was not read.
Sentence unread_reason(const VerdictContext &context) {
	if (context.unread.empty()) {
		return { "Its time may be in code that was not read. Put a cost scope there, then measure again.",
			{} };
	}
	return { "The time of {path} may be in code that was not read: {calls}. Put a cost scope in that code, then "
			 "measure again.",
		{ { "path", std::string(context.hot_path) }, { "calls", std::string(context.unread) } } };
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
	if (calibration->low < 1.0) {
		return { "It may be slower: the calibration of {shape} ran {low} to {high} times as fast.",
			{ { "shape", std::string(shape) }, { "low", metric_text(CALIBRATION_RATIO, calibration->low) },
					{ "high", metric_text(CALIBRATION_RATIO, calibration->high) } } };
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

std::vector<std::uint32_t> RewriteRules::missing(const Rule &rule, std::span<const double> values) const {
	std::vector<std::uint32_t> slots;
	const auto need = [&slots, &values](std::uint32_t slot) {
		if (std::isnan(values[slot]) && std::find(slots.begin(), slots.end(), slot) == slots.end()) {
			slots.push_back(slot);
		}
	};
	for (const diagnose::Op &op : rule.when.program.ops) {
		if (op.code == diagnose::OpCode::METRIC) {
			need(op.operand);
		}
	}
	for (const std::uint32_t slot : rule.why.slots) {
		need(slot);
	}
	return slots;
}

std::pair<Strength, Sentence> RewriteRules::no_advice(std::span<const double> values, const VerdictContext &context,
		std::span<const std::uint32_t> unjudged) const {
	const double unread = values[HotPathMetrics::slot_of(Mark::UNREAD_CALLS)];
	if (std::isnan(unread)) {
		return { Strength::NOT_KNOWN,
			Sentence{ "The source of {path} was not read, so nothing shows what takes its time.",
					{ { "path", std::string(context.hot_path) } } } };
	}
	if (unread > 0.0) {
		return { Strength::NOT_KNOWN, unread_reason(context) };
	}
	// What the player can still find out, and what stays unknown though all was done for it.
	std::vector<std::string> gaps;
	std::vector<std::string> limits;
	std::string others;
	const auto add_once = [](std::vector<std::string> &to, std::string_view text) {
		if (std::find(to.begin(), to.end(), text) == to.end()) {
			to.emplace_back(text);
		}
	};
	const auto value = [&values](auto of) { return values[HotPathMetrics::slot_of(of)]; };
	// Each call is then one element: neither their number nor how the time grows with it is missing.
	const bool one_element = value(Mark::LOOPS) == 0.0 && value(Mark::RECURSIVE_FUNCTIONS) == 0.0;
	const bool elements_known = !std::isnan(value(HotFigure::ELEMENTS));
	for (const std::uint32_t slot : unjudged) {
		if (slot == HotPathMetrics::slot_of(HotFigure::UNSEEN)) {
			const bool noted = context.notes.subject;
			add_once(noted ? limits : gaps,
					noted ? "None of the objects that its calls name could be judged for sight." :
							"No call names the object that it works for. Name it with GubbinsScope.begin_for, to see whether it "
							"is out of sight.");
		} else if (slot == HotPathMetrics::slot_of(HotFigure::UNCHANGED)) {
			const bool noted = context.notes.result;
			add_once(noted ? limits : gaps,
					noted ? "None of the results that its calls note could be compared." :
							"No call notes its result. Give it to GubbinsScope.end_with, to see whether it changes.");
		} else if (slot == HotPathMetrics::slot_of(HotFigure::SCALING) && elements_known) {
			add_once(limits, "How its time grows with its elements is not known: too few of its calls were measured, or "
							 "their elements were too alike.");
		} else if (slot == HotPathMetrics::slot_of(HotFigure::ELEMENTS) ||
				slot == HotPathMetrics::slot_of(HotFigure::SCALING)) {
			if (!one_element) {
				add_once(gaps, context.notes.elements ?
								"The script gives its elements to GubbinsScope.elements, but no call that was measured did so." :
								"No call notes how many elements it works on. Give their number to GubbinsScope.elements.");
			}
		} else if (slot < HotPathMetrics::slot_of(Mark{}) || slot >= HotPathMetrics::CALIBRATION_SLOT) {
			// A share of no operations is a mark that the source has nothing for.
			others += (others.empty() ? "" : ", ") + std::string(metrics_.name_of(slot));
		}
	}

	if (context.types != TypeGap::NONE &&
			std::any_of(rules_.begin(), rules_.end(), [](const Rule &rule) { return reads_proof(rule); })) {
		add_once(gaps, type_gap_text(context.types));
	}

	const bool known = gaps.empty() && others.empty();
	Sentence sentence{ known ? "No signal of this hot path is strong enough to call for a rewrite." :
							   "Nothing that was measured calls for a change, but not all of it is known.",
		{} };
	const auto add_texts = [&sentence](const std::vector<std::string> &texts, const std::string &name) {
		for (std::size_t index = 0; index < texts.size(); ++index) {
			const std::string placeholder = name + std::to_string(index + 1);
			sentence.key += " {" + placeholder + "}";
			sentence.values.push_back({ placeholder, texts[index], true });
		}
	};
	add_texts(gaps, "gap_");
	if (!others.empty()) {
		sentence.key += " Not measured: {figures}.";
		sentence.values.push_back({ "figures", others });
	}
	add_texts(limits, "limit_");
	return { known ? Strength::NOT_WORTH_IT : Strength::NOT_KNOWN, std::move(sentence) };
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
		outcome.held = diagnose::holds(when);
		outcome.unproven = !outcome.held && lacks_proof(rule, values);
		outcome.known = outcome.unproven || !std::isnan(when);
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
		// A `why` never states a figure that nothing measured, so a rule that would do so is not judged.
		outcome.known = std::none_of(rule.why.slots.begin(), rule.why.slots.end(),
				[&values](std::uint32_t slot) { return std::isnan(values[slot]); });
		outcome.stands = outcome.known && outcome.blocker == nullptr && outcome.confidence >= thresholds.maybe;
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
	const auto most_confident = [this, &outcomes](bool (*wanted)(const Rule &)) {
		std::optional<std::size_t> best;
		for (std::size_t index = 0; index < rules_.size(); ++index) {
			if (outcomes[index].stands && wanted(rules_[index]) &&
					(!best.has_value() || outcomes[index].confidence > outcomes[*best].confidence)) {
				best = index;
			}
		}
		return best;
	};
	// What is proven goes before what the counts only suggest.
	verdict.recommended = most_confident([](const Rule &rule) { return is_port(rule.target) && reads_proof(rule); });
	if (!verdict.recommended.has_value()) {
		verdict.recommended = most_confident([](const Rule &rule) { return is_port(rule.target); });
	}
	if (!verdict.recommended.has_value()) {
		verdict.recommended = most_confident([](const Rule &rule) { return !is_port(rule.target); });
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
		if (engine_bound.has_value()) {
			verdict.why = filled(*engine_bound, engine_blocker->reason);
		} else {
			std::vector<std::uint32_t> unjudged;
			for (std::size_t index = 0; index < rules_.size(); ++index) {
				if (outcomes[index].known) {
					continue;
				}
				for (const std::uint32_t slot : missing(rules_[index], values)) {
					if (std::find(unjudged.begin(), unjudged.end(), slot) == unjudged.end()) {
						unjudged.push_back(slot);
					}
				}
			}
			std::tie(verdict.strength, verdict.why) = no_advice(values, context, unjudged);
		}
		verdict.gain = { "None: no rewrite is advised.", {} };
	}

	for (std::size_t index = 0; index < rules_.size(); ++index) {
		const Rule &rule = rules_[index];
		const Outcome &outcome = outcomes[index];
		if (!is_port(rule.target) || verdict.recommended == index) {
			continue;
		}
		Sentence reason;
		if (outcome.blocker != nullptr) {
			reason = filled(index, outcome.blocker->reason);
		} else if (outcome.unproven && context.types != TypeGap::NONE) {
			reason = { "Not proven: the types of some values are not known.", {} };
		} else if (!outcome.known) {
			reason = { "Not judged: a figure that it needs is not measured.", {} };
		} else if (!outcome.held && values[HotPathMetrics::slot_of(Mark::UNREAD_CALLS)] > 0.0) {
			// Its shape may be in what was not read.
			reason = { "Nothing that was read calls for it, but the hot path calls code that was not read.", {} };
		} else if (!outcome.held) {
			reason = rule.not_held_reason.key.empty() ? Sentence{ "Its signals do not hold.", {} } :
														filled(index, rule.not_held_reason);
		} else if (!outcome.stands) {
			reason = { "The evidence for it is weak (confidence {confidence}).",
				{ { "confidence", percent_text(outcome.confidence) } } };
		} else {
			// It stands, so a port was recommended.
			reason = { "It fits, but ranks after {chosen}.", { { "chosen", rules_[*verdict.recommended].title, true } } };
		}
		verdict.lost.push_back({ index, std::move(reason) });
	}
	// The slot was each rule's own in turn.
	values[HotPathMetrics::CALIBRATION_SLOT] = std::numeric_limits<double>::quiet_NaN();
	verdict.values = std::move(values);
	return verdict;
}

} // namespace gubbins::advisor
