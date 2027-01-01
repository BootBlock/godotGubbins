#include "modules/benchmark/logic/judgement.h"

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace gubbins::benchmark {

namespace {

/// The reason a side has no runs to judge, or empty.
std::string reason_of(const RunValues &runs) {
	if (!runs.reason.empty()) {
		return runs.reason;
	}
	return runs.values.empty() ? std::string(REASON_NOT_MEASURED) : std::string();
}

/// Each round's value after less its value before.
std::vector<double> differences_of(const Change &change) {
	std::vector<double> differences(change.before.values.size());
	std::transform(change.after.values.begin(), change.after.values.end(), change.before.values.begin(),
			differences.begin(), [](double after, double before) { return after - before; });
	return differences;
}

/// One change's own test, before the correction for the count.
struct Test {
	std::size_t change = 0;
	double p = 1.0;
	/// The least p value its runs could give.
	double least = 1.0;
};

/// Fills what `change` shows by itself into `judgement`, and answers its test, or nothing where it has none.
std::optional<Test> test_of(const Change &change, bool paired, ChangeJudgement &judgement) {
	judgement.reason = reason_of(change.before);
	if (judgement.reason.empty()) {
		judgement.reason = reason_of(change.after);
	}
	if (!judgement.reason.empty()) {
		return std::nullopt;
	}
	const std::vector<double> &before = change.before.values;
	const std::vector<double> &after = change.after.values;
	judgement.before = logic::median_of(before);
	judgement.after = logic::median_of(after);
	if (paired && before.size() != after.size()) {
		judgement.reason = REASON_NOT_MEASURED;
		return std::nullopt;
	}
	Test test;
	if (paired) {
		const std::vector<double> differences = differences_of(change);
		judgement.interval = logic::centre_of(differences);
		test.p = logic::signed_rank_p(differences);
		test.least = logic::least_signed_rank_p(differences.size());
	} else {
		judgement.interval = logic::shift_between(before, after);
		test.p = logic::rank_sum_p(before, after);
		test.least = logic::least_rank_sum_p(before.size(), after.size());
	}
	if (!judgement.interval.has_value()) {
		judgement.reason = REASON_TOO_FEW_RUNS;
		return std::nullopt;
	}
	if (*judgement.before > 0.0) {
		judgement.percent = 100.0 * judgement.interval->estimate / *judgement.before;
	}
	return test;
}

} // namespace

LimitJudgement judge_limit(const RunValues &runs, double maximum) {
	LimitJudgement judgement;
	judgement.reason = reason_of(runs);
	if (!judgement.reason.empty()) {
		return judgement;
	}
	judgement.interval = logic::centre_of(runs.values);
	if (!judgement.interval.has_value()) {
		judgement.reason = REASON_TOO_FEW_RUNS;
	} else if (judgement.interval->high <= maximum) {
		judgement.verdict = Verdict::PASS;
	} else if (judgement.interval->low > maximum) {
		judgement.verdict = Verdict::FAIL;
	} else {
		judgement.reason = REASON_SPANS_LIMIT;
	}
	return judgement;
}

Verdict worst_of(std::span<const Verdict> verdicts) {
	Verdict worst = Verdict::PASS;
	for (const Verdict verdict : verdicts) {
		if (verdict == Verdict::FAIL) {
			return Verdict::FAIL;
		}
		if (verdict == Verdict::NO_RESULT) {
			worst = Verdict::NO_RESULT;
		}
	}
	return worst;
}

std::vector<ChangeJudgement> judge_changes(std::span<const Change> changes, bool paired) {
	std::vector<ChangeJudgement> judgements(changes.size());
	std::vector<Test> tests;
	std::vector<double> p_values;
	for (std::size_t index = 0; index < changes.size(); ++index) {
		if (std::optional<Test> test = test_of(changes[index], paired, judgements[index])) {
			test->change = index;
			tests.push_back(*test);
			p_values.push_back(test->p);
		}
	}
	const std::vector<double> corrected = logic::holm(p_values);
	for (std::size_t index = 0; index < tests.size(); ++index) {
		const Test &test = tests[index];
		ChangeJudgement &judgement = judgements[test.change];
		const double estimate = judgement.interval->estimate;
		judgement.p = corrected[index];
		const bool matters = !judgement.percent.has_value() || std::abs(*judgement.percent) >= LEAST_PERCENT;
		if (!matters || estimate == 0.0) {
			judgement.verdict = ChangeVerdict::NO_CHANGE;
		} else if (corrected[index] <= logic::SIGNIFICANCE) {
			judgement.verdict = estimate < 0.0 ? ChangeVerdict::LOWER : ChangeVerdict::HIGHER;
		} else if (test.p <= logic::SIGNIFICANCE && test.least * static_cast<double>(tests.size()) > logic::SIGNIFICANCE) {
			// It stands out by itself, but so few runs could not show a change among so many figures.
			judgement.reason = REASON_TOO_FEW_RUNS;
		} else {
			judgement.verdict = ChangeVerdict::NO_CHANGE;
		}
	}
	return judgements;
}

} // namespace gubbins::benchmark
