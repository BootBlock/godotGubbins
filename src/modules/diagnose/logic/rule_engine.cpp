#include "modules/diagnose/logic/rule_engine.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>

#include "core/logic/trigger_compiler.h"

namespace gubbins::diagnose {

using trigger::compile;
using trigger::ExpressionKind;

namespace {

constexpr std::array<std::string_view, 3> SEVERITY_NAMES{ "info", "warning", "critical" };

constexpr double UNMEASURED = std::numeric_limits<double>::quiet_NaN();

} // namespace

std::string_view severity_name(Severity severity) {
	return SEVERITY_NAMES[static_cast<std::size_t>(severity)];
}

std::optional<Severity> severity_named(std::string_view name) {
	for (std::size_t index = 0; index < SEVERITY_NAMES.size(); ++index) {
		if (SEVERITY_NAMES[index] == name) {
			return static_cast<Severity>(index);
		}
	}
	return std::nullopt;
}

std::optional<RuleOverride> RuleOverride::parse(std::string_view text) {
	RuleOverride parsed;
	if (text == "off" || text == "on") {
		parsed.enabled = text == "on";
		return parsed;
	}
	if (const std::optional<Severity> severity = severity_named(text)) {
		parsed.enabled = true;
		parsed.severity = severity;
		return parsed;
	}
	return std::nullopt;
}

const RuleOverride *override_of(const RuleOverrides &overrides, const std::string &id) {
	const RuleOverride *found = nullptr;
	for (const auto &[named, value] : overrides) {
		if (named == id) {
			found = &value;
		}
	}
	return found;
}

std::string LoadProblem::message() const {
	std::string text = rule_id.empty() ? std::string("(a rule with no id)") : rule_id;
	text += ": " + field;
	if (column > 0) {
		text += ", column " + std::to_string(column);
	}
	return text + ": " + reason;
}

void RuleEngine::load(std::span<const RuleSpec> specs, const RuleOverrides &overrides,
		const Environment &environment, MetricResolver &metrics, std::int64_t interval_usec) {
	rules_.clear();
	problems_.clear();
	skipped_.clear();
	for (const auto &[id, value] : overrides) {
		if (std::none_of(specs.begin(), specs.end(), [&id](const RuleSpec &spec) { return spec.id == id; })) {
			problems_.push_back(LoadProblem{ id, "override", 0, "the override names no rule" });
		}
	}
	for (const RuleSpec &spec : specs) {
		if (spec.id.empty()) {
			problems_.push_back(LoadProblem{ spec.id, "id", 0, "a rule needs an id" });
			continue;
		}
		// A later spec of the same id replaces the earlier, whether or not it loads: its rule, its skip and its load
		// problems all go.
		const std::optional<std::size_t> earlier = find(spec.id);
		if (earlier.has_value()) {
			rules_.erase(rules_.begin() + static_cast<std::ptrdiff_t>(*earlier));
		}
		std::erase_if(skipped_, [&spec](const SkippedRule &skipped) { return skipped.id == spec.id; });
		std::erase_if(problems_, [&spec](const LoadProblem &problem) { return problem.rule_id == spec.id; });
		const RuleOverride *override_found = override_of(overrides, spec.id);
		const bool enabled = override_found != nullptr && override_found->enabled.has_value() ?
				*override_found->enabled :
				spec.enabled;
		if (const std::optional<std::string> problem = targets_problem(spec.targets)) {
			problems_.push_back(LoadProblem{ spec.id, "targets", 0, *problem });
			continue;
		}
		if (!enabled || !applies(spec.targets, environment)) {
			skipped_.push_back(SkippedRule{ spec.id, !enabled });
			continue;
		}
		CompiledRule rule;
		rule.id = spec.id;
		rule.severity = override_found != nullptr && override_found->severity.has_value() ? *override_found->severity :
																							spec.severity;
		CompileError error;
		if (!compile(spec.trigger, ExpressionKind::TRIGGER, metrics, rule.trigger, error)) {
			problems_.push_back(LoadProblem{ spec.id, "trigger", error.column, error.reason });
			continue;
		}
		if (!spec.cost.empty() && !compile(spec.cost, ExpressionKind::VALUE, metrics, rule.cost, error)) {
			problems_.push_back(LoadProblem{ spec.id, "cost", error.column, error.reason });
			continue;
		}
		bool evidence_known = true;
		for (const std::string &evidence : spec.evidence) {
			EvidenceValue value;
			if (const std::optional<std::uint32_t> slot = metrics.resolve(evidence)) {
				value.slot = *slot;
			} else if (compile(evidence, ExpressionKind::VALUE, metrics, value.expression, error)) {
				value.state = ProgramState(value.expression, interval_usec);
			} else {
				problems_.push_back(LoadProblem{ spec.id, "evidence", error.column, error.reason });
				evidence_known = false;
				break;
			}
			rule.evidence.push_back(std::move(value));
		}
		if (!evidence_known) {
			continue;
		}
		if (!spec.verify.empty()) {
			Program verify;
			if (compile(spec.verify, ExpressionKind::TRIGGER, metrics, verify, error)) {
				rule.verify_sustain_usec = verify.sustain_usec > 0 ? verify.sustain_usec : rule.trigger.sustain_usec;
				rule.verify = std::move(verify);
				rule.verify_state = ProgramState(rule.verify, interval_usec);
			} else {
				// The rule loads without it: the fault is its guidance's, reported once however many rules share it.
				LoadProblem problem{ spec.verify_owner, "verify", error.column, error.reason };
				if (std::none_of(problems_.begin(), problems_.end(), [&problem](const LoadProblem &known) {
						return known.rule_id == problem.rule_id && known.field == problem.field;
					})) {
					problems_.push_back(std::move(problem));
				}
			}
		}
		rule.evidence_values.assign(rule.evidence.size(), UNMEASURED);
		rule.trigger_state = ProgramState(rule.trigger, interval_usec);
		rule.cost_state = ProgramState(rule.cost, interval_usec);
		rule.cost_ms = UNMEASURED;
		if (earlier.has_value()) {
			rules_.insert(rules_.begin() + static_cast<std::ptrdiff_t>(*earlier), std::move(rule));
		} else {
			rules_.push_back(std::move(rule));
		}
	}
	events_.clear();
	events_.reserve(rules_.size());
	ranked_.clear();
	ranked_.reserve(rules_.size());
}

std::optional<std::size_t> RuleEngine::find(std::string_view id) const {
	for (std::size_t index = 0; index < rules_.size(); ++index) {
		if (rules_[index].id == id) {
			return index;
		}
	}
	return std::nullopt;
}

RuleNeeds RuleEngine::needs(std::size_t index, std::span<const double> metrics) const {
	const Program &trigger = rules_[index].trigger;
	RuleNeeds needs;
	for (const std::int64_t window : trigger.slope_windows_usec) {
		needs.slope_usec = std::max(needs.slope_usec, window);
	}
	needs.sustain_usec = trigger.sustain_usec;
	for (const Op &op : trigger.ops) {
		if (op.code == OpCode::METRIC && op.operand < metrics.size() && std::isnan(metrics[op.operand]) &&
				std::find(needs.unmeasured.begin(), needs.unmeasured.end(), op.operand) == needs.unmeasured.end()) {
			needs.unmeasured.push_back(op.operand);
		}
	}
	return needs;
}

std::span<const RuleEvent> RuleEngine::evaluate(std::span<const double> metrics, std::int64_t window_start_usec,
		std::int64_t now_usec) {
	events_.clear();
	for (std::size_t index = 0; index < rules_.size(); ++index) {
		CompiledRule &rule = rules_[index];
		rule.held = holds(trigger::evaluate(rule.trigger, rule.trigger_state, metrics, now_usec));
		rule.cost_ms = rule.cost.ops.empty() ? UNMEASURED :
											  trigger::evaluate(rule.cost, rule.cost_state, metrics, now_usec);
		for (EvidenceValue &evidence : rule.evidence) {
			if (!evidence.expression.ops.empty()) {
				evidence.latest = trigger::evaluate(evidence.expression, evidence.state, metrics, now_usec);
			}
		}
		const FindingChange change =
				rule.sustain.update(rule.held, window_start_usec, now_usec, rule.trigger.sustain_usec);
		if (change == FindingChange::RAISED) {
			for (std::size_t at = 0; at < rule.evidence.size(); ++at) {
				const EvidenceValue &evidence = rule.evidence[at];
				rule.evidence_values[at] = !evidence.expression.ops.empty() ? evidence.latest :
						evidence.slot < metrics.size() ? metrics[evidence.slot] :
														 UNMEASURED;
			}
		}
		if (change != FindingChange::NONE) {
			events_.push_back(RuleEvent{ index, change });
		}
		if (!rule.verify.ops.empty()) {
			const bool fixed = holds(trigger::evaluate(rule.verify, rule.verify_state, metrics, now_usec));
			if (change == FindingChange::RAISED) {
				rule.verifying = false;
			} else if (change == FindingChange::RESOLVED) {
				// The watch starts with the next window: the one that resolved it is the trigger's.
				rule.verifying = true;
				rule.verification.clear();
			} else if (rule.verifying &&
					rule.verification.update(fixed, window_start_usec, now_usec, rule.verify_sustain_usec) ==
							FindingChange::RAISED) {
				rule.verifying = false;
				events_.push_back(RuleEvent{ index, FindingChange::VERIFIED });
			}
		}
	}
	rank();
	return events_;
}

void RuleEngine::restart_sustains() {
	for (CompiledRule &rule : rules_) {
		rule.sustain.break_run();
		rule.verification.break_run();
	}
}

void RuleEngine::rank() {
	ranked_.clear();
	for (std::size_t index = 0; index < rules_.size(); ++index) {
		if (rules_[index].sustain.raised()) {
			ranked_.push_back(index);
		}
	}
	// std::sort allocates nothing; the index breaks every tie, so the order is total and the same on every platform.
	std::sort(ranked_.begin(), ranked_.end(), [this](std::size_t left, std::size_t right) {
		const double left_cost = rules_[left].cost_ms;
		const double right_cost = rules_[right].cost_ms;
		const bool left_known = !std::isnan(left_cost);
		const bool right_known = !std::isnan(right_cost);
		if (left_known != right_known) {
			return left_known;
		}
		if (left_known && left_cost != right_cost) {
			return left_cost > right_cost;
		}
		return left < right;
	});
}

void RuleEngine::carry_from(const RuleEngine &earlier) {
	for (CompiledRule &rule : rules_) {
		const std::optional<std::size_t> index = earlier.find(rule.id);
		if (!index.has_value()) {
			continue;
		}
		const CompiledRule &before = earlier.rule(*index);
		rule.sustain = before.sustain;
		rule.held = before.held;
		rule.cost_ms = before.cost_ms;
		if (!rule.verify.ops.empty()) {
			rule.verifying = before.verifying;
			rule.verification = before.verification;
		}
		if (before.evidence_values.size() == rule.evidence_values.size()) {
			rule.evidence_values = before.evidence_values;
		}
	}
	rank();
}

} // namespace gubbins::diagnose
