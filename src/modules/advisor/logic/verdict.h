#pragma once

#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "modules/advisor/logic/calibration.h"
#include "modules/advisor/logic/hot_path_metrics.h"
#include "modules/advisor/logic/rewrite_target.h"
#include "modules/advisor/logic/sentence.h"
#include "modules/diagnose/logic/rule_engine.h"
#include "modules/diagnose/logic/rule_filter.h"
#include "modules/diagnose/logic/trigger_evaluator.h"
#include "modules/diagnose/logic/trigger_program.h"

namespace gubbins::advisor {

/// What rules a rewrite out though its signals hold: when, and why, as the player reads it.
struct BlockerSpec {
	std::string when;
	std::string reason;
	/// Whether it says that the path's time is the engine's own, which no language takes away: where no port and no
	/// step is left, that is why a rewrite is not worth it.
	bool engine_bound = false;
};

/// A rewrite rule as its resource gives it, before it is compiled. `when`, `confidence` and each blocker's `when` are
/// snapshots over `HotPathMetrics`; every text may name its metrics as `{hot.unseen}`.
struct RewriteRuleSpec {
	std::string id;
	std::string title;
	Target target = Target::DO_LESS_WORK;
	Step step = Step::NONE;
	bool enabled = true;
	std::string when;
	std::string confidence;
	std::vector<BlockerSpec> blockers;
	/// Why the target is not advised where `when` does not hold.
	std::string not_held_reason;
	/// Why it is advised. Where a metric that it names is not measured, the rule is not judged.
	std::string why;
	/// The calibration shape that its gain is taken from, or empty for none.
	std::string gain_shape;
	std::string guidance_id;
};

/// How strongly a rewrite is advised.
enum class Strength : std::uint8_t {
	NOT_WORTH_IT,
	MAYBE,
	STRONG,
	/// Nothing is advised, but nothing says that no change is worth it either: the path's source was not read, or it
	/// calls code that was not, or a rule needs a figure that is not measured.
	NOT_KNOWN,
};

/// The confidence from which advice is strong, and from which it is given at all.
struct Thresholds {
	double strong = 0.7;
	double maybe = 0.4;
};

/// A step to take before the rewrite, or in its place.
struct AdvisedStep {
	/// The rule's place in `RewriteRules::rules`.
	std::size_t rule = 0;
	double confidence = 0.0;
	Sentence why;
};

/// A port that was not chosen, and why.
struct LostPort {
	std::size_t rule = 0;
	Sentence reason;
};

/// What the rules say of one hot path.
struct Verdict {
	/// The rule advised, or nothing where no rewrite and no step is worth making.
	std::optional<std::size_t> recommended;
	Strength strength = Strength::NOT_WORTH_IT;
	/// The recommended rule's confidence, from 0 to 1; NAN for none.
	double confidence = std::numeric_limits<double>::quiet_NaN();
	/// Why it is advised, or why nothing is.
	Sentence why;
	/// Every step whose rule holds, do less work first, each target's in the rules' order. The recommended rule is
	/// among them where it is a step itself.
	std::vector<AdvisedStep> steps;
	/// Every port that is not recommended, in the rules' order.
	std::vector<LostPort> lost;
	/// What the recommended rewrite saves a frame. It holds a number only where a calibration fits.
	Sentence gain;
	/// The calibration entry the gain rests on, or null.
	const CalibrationEntry *calibration = nullptr;
	/// The values it was judged over, with what was worked out from those given.
	std::vector<double> values;
};

/// What the script gives the hot path's cost scope beside its name: the object that it works for (`begin_for`), its
/// elements and its result.
struct ScopeNotes {
	bool subject = false;
	bool elements = false;
	bool result = false;
};

/// Why the types that alone keep the hot path from a proof (`KernelProof::lacks_types`) are not known.
enum class TypeGap : std::uint8_t {
	NONE, ///< No type is all that is missing.
	NOT_ASKED, ///< The project does not let the advisor ask the engine.
	NOT_ANSWERED, ///< The engine could not be asked, or gave no sure answer.
	NOT_TYPED, ///< The engine answered, and has no type for a value either.
};

/// What to tell the player of `gap`: an English source string, empty for none.
std::string_view type_gap_text(TypeGap gap);

/// What a verdict is given besides the hot path's values: its name, the calls in it that were not read
/// (`unread_text`), what its scope notes, the types it lacks for a proof, the calibration entries and the platform, where the game runs, and the
/// thresholds.
struct VerdictContext {
	std::string_view hot_path;
	std::string_view unread;
	ScopeNotes notes;
	TypeGap types = TypeGap::NONE;
	std::span<const CalibrationEntry> calibration;
	std::string_view platform;
	Thresholds thresholds;
};

/// The gain of a rewrite of work of the shape `shape` that takes `hot_ms` a frame, with `calibration` the entry that
/// fits it (null for none): a range, `hot_ms * (1 - 1 / ratio)`, or that it is not yet measured, or, where the least
/// ratio is below 1, that it may be slower. Never a guess, and never a loss written as a gain.
Sentence gain_of(double hot_ms, std::string_view shape, const CalibrationEntry *calibration);

/// The rewrite rules loaded, and the judgement of a hot path by them, in this order: do less work, a cheaper script
/// fix, then the ports. The first two give the steps. The rewrite advised is the port of the most confidence whose rule
/// holds with no blocker, one that rests on a proof before one that rests on counts, else the step of the most
/// confidence.
///
/// An expression over a figure that is not measured is unknown, so it never holds: neither a rule nor a blocker rests
/// on what nothing measured. A missing proof is no gap in what was measured: a rule that needs it does not hold.
class RewriteRules {
public:
	/// A rule's text with the metrics it names.
	struct Text {
		std::string key;
		std::vector<std::uint32_t> slots;
	};
	/// An expression compiled, with its state.
	struct Expression {
		diagnose::Program program;
		diagnose::ProgramState state;
	};
	struct Blocker {
		Expression when;
		Text reason;
		bool engine_bound = false;
	};
	struct Rule {
		std::string id;
		std::string title;
		Target target = Target::DO_LESS_WORK;
		Step step = Step::NONE;
		Expression when;
		Expression confidence;
		std::vector<Blocker> blockers;
		Text not_held_reason;
		Text why;
		std::string gain_shape;
		std::string guidance_id;
	};

	/// Compiles `specs` in order: a later one of an id already loaded takes its place, and `overrides` turn one off or
	/// on. A rule with a fault is left out, and the fault listed in `problems`.
	void load(std::span<const RewriteRuleSpec> specs, const diagnose::RuleOverrides &overrides);

	std::span<const Rule> rules() const { return rules_; }
	const std::vector<diagnose::LoadProblem> &problems() const { return problems_; }
	/// The rules left out because they are off.
	const std::vector<std::string> &skipped() const { return skipped_; }
	/// The metrics the rules read, whose slots `judge`'s values take.
	const HotPathMetrics &metrics() const { return metrics_; }

	/// Judges the hot path of `values`, one a slot of `metrics` (`HotPathMetrics::unmeasured` makes them). The
	/// calibration's slot is the judgement's own to fill, for each rule. The verdict points into `context.calibration`.
	Verdict judge(std::vector<double> values, const VerdictContext &context);

private:
	/// Compiles `spec` into `rule`, listing its first fault and answering false.
	bool compile_rule(const RewriteRuleSpec &spec, Rule &rule);
	bool compile_expression(const std::string &id, const std::string &field, const std::string &text, Expression &out);
	bool compile_text(const std::string &id, const std::string &field, const std::string &text, Text &out);
	/// The metrics that `rule` needs to be judged, for its `when` and its `why`, and that `values` has not measured.
	std::vector<std::uint32_t> missing(const Rule &rule, std::span<const double> values) const;
	/// Why nothing is advised, with how strongly that is said (`Verdict::strength`), where no path of the engine's own
	/// time explains it; `unjudged` are the slots whose absence left a rule not judged. For each it says what to note in
	/// the script, or, where that is noted and still not measured, what stays unknown.
	std::pair<Strength, Sentence> no_advice(std::span<const double> values, const VerdictContext &context,
			std::span<const std::uint32_t> unjudged) const;
	/// `text` with the values of the metrics it names.
	Sentence fill(const Text &text, std::span<const double> values) const;

	HotPathMetrics metrics_;
	std::vector<Rule> rules_;
	std::vector<diagnose::LoadProblem> problems_;
	std::vector<std::string> skipped_;
};

} // namespace gubbins::advisor
