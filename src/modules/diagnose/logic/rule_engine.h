#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "core/logic/sustain.h"
#include "core/logic/trigger_evaluator.h"
#include "core/logic/trigger_program.h"
#include "modules/diagnose/logic/rule_filter.h"

namespace gubbins::diagnose {

using trigger::CompileError;
using trigger::FindingChange;
using trigger::holds;
using trigger::MetricResolver;
using trigger::Op;
using trigger::OpCode;
using trigger::Program;
using trigger::ProgramState;
using trigger::Sustain;

/// How much a finding matters, least first (the order of `GubbinsRule.Severity`).
enum class Severity : std::uint8_t {
	INFO,
	WARNING,
	CRITICAL,
};

/// A rule as its resource gives it, before it is compiled.
struct RuleSpec {
	std::string id;
	Severity severity = Severity::WARNING;
	bool enabled = true;
	std::string trigger;
	/// What the finding costs, in milliseconds (its excess over the budget), or empty for none.
	std::string cost;
	/// The metrics captured when it is raised.
	std::vector<std::string> evidence;
	RuleTargets targets;
	/// What holds once the finding's cause is fixed (its guidance's verify clause, a trigger with an optional `for`),
	/// or empty for none. Without a `for` it must hold for the trigger's own sustain window.
	std::string verify;
	/// The id of what the verify clause comes from (its guidance), which a fault in it is reported under.
	std::string verify_owner;
};

/// A project's override of one rule, by its id: on or off, and a severity of its own.
struct RuleOverride {
	std::optional<bool> enabled;
	std::optional<Severity> severity;

	/// The override `text` says: `off`, `on`, or a severity (`info`, `warning`, `critical`, which also turns the rule
	/// on); nothing for anything else.
	static std::optional<RuleOverride> parse(std::string_view text);
};

/// The overrides of a project, each with the id it names.
using RuleOverrides = std::vector<std::pair<std::string, RuleOverride>>;

/// The last override of `id` in `overrides`, or null.
const RuleOverride *override_of(const RuleOverrides &overrides, const std::string &id);

/// Why a rule, or an override, did not load, or a rule's verify clause did not compile: its id (the guidance's, for a
/// verify clause), the field at fault (`id`, `trigger`, `cost`, `evidence`, `targets`, `override`, `verify` or
/// `guidance_id`), the column of a fault in an expression (from 1; 0 for none) and the reason.
struct LoadProblem {
	std::string rule_id;
	std::string field;
	std::size_t column = 0;
	std::string reason;

	/// One line that says all of it: `<id>: <field>, column <n>: <reason>`.
	std::string message() const;
};

/// One piece of a rule's evidence: a metric's slot, or an expression, which is evaluated in each window because a `slope`
/// needs its history.
struct EvidenceValue {
	std::uint32_t slot = 0;
	/// Empty (no ops) for a metric.
	Program expression;
	ProgramState state;
	/// What an expression answered at the last evaluation.
	double latest = 0.0;
};

/// A rule loaded: its expressions compiled with their state, its evidence and what its finding holds now.
struct CompiledRule {
	std::string id;
	Severity severity = Severity::WARNING;
	Program trigger;
	ProgramState trigger_state;
	/// Empty (no ops) for a rule with no cost.
	Program cost;
	ProgramState cost_state;
	std::vector<EvidenceValue> evidence;
	/// The evidence's values when the finding was last raised, one for each of `evidence`.
	std::vector<double> evidence_values;
	Sustain sustain;
	/// Empty (no ops) for a rule with no verify clause.
	Program verify;
	ProgramState verify_state;
	/// How long the verify clause must hold: its own `for`, else the trigger's.
	std::int64_t verify_sustain_usec = 0;
	/// The run of the verify clause since the finding resolved: "raised" once it has held for its sustain window.
	Sustain verification;
	/// Whether the finding resolved and its verify clause is watched, until it holds (VERIFIED) or the rule is raised
	/// again.
	bool verifying = false;
	/// What its trigger answered at the last evaluation.
	bool held = false;
	/// The cost at the last evaluation, in milliseconds (NAN with none, or unmeasured).
	double cost_ms = 0.0;
};

/// A rule left out of a load, and why: it is off, or it does not apply in this environment.
struct SkippedRule {
	std::string id;
	bool is_off = false;
};

/// What keeps a loaded rule from an answer: the longest window of its slopes (0 without one), how long its trigger must
/// hold after that, and the slots that its trigger reads and that had no value at the last evaluation.
struct RuleNeeds {
	std::int64_t slope_usec = 0;
	std::int64_t sustain_usec = 0;
	std::vector<std::uint32_t> unmeasured;
};

/// A rule's finding raised, resolved or verified by an evaluation.
struct RuleEvent {
	std::size_t rule = 0;
	FindingChange change = FindingChange::NONE;
};

/// The rules engine, with no engine: compiles the rules that apply once, then at each evaluation runs every trigger
/// and cost over the metrics' values, applies each rule's sustain window, and raises and resolves findings, ranked by
/// their cost. A rule with a verify clause runs it too at every evaluation (so a `slope` in it has its window); once
/// its finding resolves, the clause holding for its sustain window verifies it, and the rule raised again first ends
/// the watch. An evaluation allocates nothing: every program's state, the evidence, the events and the ranking are
/// sized at load.
class RuleEngine {
public:
	/// Loads `specs` in order (a later spec with an id already loaded replaces it, in its place), with `overrides`
	/// applied, keeping the rules that are on and apply in `environment`, compiled over `metrics`. Each rule evaluated
	/// once each `interval_usec`. Forgets every finding. A rule with a fault is left out and its fault listed in
	/// `problems`, as is an override that names no rule.
	void load(std::span<const RuleSpec> specs, const RuleOverrides &overrides, const Environment &environment,
			MetricResolver &metrics, std::int64_t interval_usec);

	const std::vector<LoadProblem> &problems() const { return problems_; }
	/// The rules left out because they are off, or do not apply here.
	const std::vector<SkippedRule> &skipped() const { return skipped_; }

	std::size_t rule_count() const { return rules_.size(); }
	const CompiledRule &rule(std::size_t index) const { return rules_[index]; }
	/// The index of the rule `id` names, or nothing.
	std::optional<std::size_t> find(std::string_view id) const;

	/// What the rule `index` needs, with `metrics` as the last evaluation got them.
	RuleNeeds needs(std::size_t index, std::span<const double> metrics) const;

	/// Evaluates every rule once over `metrics` (one value a slot the rules were compiled over) for the window from
	/// `window_start_usec` to `now_usec`, and answers the findings it raised, resolved and verified, in the rules'
	/// order (at most one event a rule).
	std::span<const RuleEvent> evaluate(std::span<const double> metrics, std::int64_t window_start_usec,
			std::int64_t now_usec);

	/// Begins every sustain window again, and keeps what stands and what is watched: what the game did since the last
	/// evaluation is no measure of it. A slope keeps its values, which are all from before, each with its time.
	void restart_sustains();

	/// The rules whose findings stand, costliest first (an unmeasured cost last; a tie in the rules' order).
	std::span<const std::size_t> ranked() const { return ranked_; }

	/// Takes over each finding (its sustain, evidence, cost and any watch of its verify clause) of a rule with the
	/// same id in `earlier`, for a reload that should not raise again what already stands.
	void carry_from(const RuleEngine &earlier);

private:
	void rank();

	std::vector<CompiledRule> rules_;
	std::vector<LoadProblem> problems_;
	std::vector<SkippedRule> skipped_;
	std::vector<RuleEvent> events_;
	std::vector<std::size_t> ranked_;
};

/// The name of `severity` (`info`, `warning`, `critical`), and the severity a name gives.
std::string_view severity_name(Severity severity);
std::optional<Severity> severity_named(std::string_view name);

} // namespace gubbins::diagnose
