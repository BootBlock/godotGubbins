#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "core/logic/rank_statistics.h"

namespace gubbins::benchmark {

/// Why a figure, a limit or a change has no result, by the code a report writes. A figure may have a reason of its own
/// (that its module is off, say), which a judgement passes on.
inline constexpr std::string_view REASON_NOT_MEASURED = "not_measured";
inline constexpr std::string_view REASON_FRAMES_MISSING = "frames_missing";
inline constexpr std::string_view REASON_HEADSET_UNUSED = "headset_unused";
inline constexpr std::string_view REASON_SAMPLES_UNKNOWN = "samples_unknown";
inline constexpr std::string_view REASON_WORK_FAILED = "work_failed";
inline constexpr std::string_view REASON_PACED = "paced";
inline constexpr std::string_view REASON_TOO_FEW_RUNS = "too_few_runs";
inline constexpr std::string_view REASON_SPANS_LIMIT = "interval_spans_limit";

/// One statistic of a figure over the runs of a condition: a value a run, in the order of the rounds, or why there are
/// none.
struct RunValues {
	std::vector<double> values;
	std::string reason;
};

/// What a limit, or a whole report, came to.
enum class Verdict : std::uint8_t {
	PASS,
	FAIL,
	NO_RESULT, ///< Never a pass.
};

struct LimitJudgement {
	Verdict verdict = Verdict::NO_RESULT;
	std::string reason;
	/// The middle of the runs, where there are enough of them.
	std::optional<logic::Interval> interval;
};

/// Judges `runs` by `maximum`: a pass where the whole 95 % interval is at or under it, a failure where the whole
/// interval is over it, else no result with its reason.
LimitJudgement judge_limit(const RunValues &runs, double maximum);

/// What a set of verdicts comes to: a failure beats a missing result, which beats a pass; none is a pass.
Verdict worst_of(std::span<const Verdict> verdicts);

/// A figure's statistic before and after a change.
struct Change {
	RunValues before;
	RunValues after;
};

enum class ChangeVerdict : std::uint8_t {
	LOWER,
	HIGHER,
	NO_CHANGE, ///< No significant change, or one of less than `LEAST_PERCENT`.
	NO_RESULT,
};

struct ChangeJudgement {
	ChangeVerdict verdict = ChangeVerdict::NO_RESULT;
	std::string reason;
	/// The middle run of each side, where it has runs.
	std::optional<double> before;
	std::optional<double> after;
	/// The change and its 95 % interval, for this figure alone.
	std::optional<logic::Interval> interval;
	/// The change in percent of the middle run before, where that is above 0.
	std::optional<double> percent;
	/// The p value corrected for the count of the changes judged together.
	std::optional<double> p;
};

/// The smallest change that is told, in percent of the value before. A steady figure such as the memory shows a smaller
/// one as significant, and nobody gains by it.
inline constexpr double LEAST_PERCENT = 0.1;

/// Judges `changes` together, each corrected for their count (Holm), so that twenty figures of one unchanged game do
/// not show one false change. `paired` where the n-th runs of both sides ran in one round, as two conditions of one
/// report do; else the sides are two sets of runs, as a baseline and a later report are.
std::vector<ChangeJudgement> judge_changes(std::span<const Change> changes, bool paired);

} // namespace gubbins::benchmark
