// Pins what a benchmark's limits and changes come to. The regressions each catches: a figure that is unknown, too few
// runs, or an interval across the limit read as a pass or a failure; many figures of an unchanged game giving a false
// change; a change too few runs could ever show called "no change"; a run's samples that lack a frame, or hold an
// unknown one, judged all the same; and a scope that did not run in a frame left out of that frame's cost.
#include <doctest/doctest.h>

#include <cmath>
#include <limits>
#include <random>
#include <vector>

#include "modules/benchmark/logic/figure_samples.h"
#include "modules/benchmark/logic/judgement.h"

using namespace gubbins::benchmark;
using namespace gubbins::logic;

namespace {

RunValues runs(std::vector<double> values) {
	return { std::move(values), {} };
}

const std::vector<double> STEADY{ 5.0, 5.1, 4.9, 5.05, 4.95, 5.02, 4.98, 5.03, 4.97 };

std::vector<double> moved(double by) {
	std::vector<double> values = STEADY;
	for (double &value : values) {
		value += by;
	}
	return values;
}

} // namespace

TEST_CASE("a limit passes or fails only where the whole interval lies on one side of it") {
	CHECK(judge_limit(runs(STEADY), 5.2).verdict == Verdict::PASS);
	CHECK(judge_limit(runs(STEADY), 4.8).verdict == Verdict::FAIL);
	const LimitJudgement across = judge_limit(runs(STEADY), 5.0);
	CHECK(across.verdict == Verdict::NO_RESULT);
	CHECK(across.reason == REASON_SPANS_LIMIT);
	CHECK(across.interval->estimate == doctest::Approx(5.0).epsilon(0.01));
	// A count that is the same in every run is at its limit, not across it.
	CHECK(judge_limit(runs(std::vector<double>(9, 100.0)), 100.0).verdict == Verdict::PASS);
}

TEST_CASE("a limit with nothing to judge has no result, with the reason") {
	CHECK(judge_limit(runs({ 1, 1, 1, 1, 1 }), 100.0).reason == REASON_TOO_FEW_RUNS);
	CHECK(judge_limit(runs({ 1, 1, 1, 1, 1 }), 100.0).verdict == Verdict::NO_RESULT);
	CHECK(judge_limit({}, 100.0).reason == REASON_NOT_MEASURED);
	const LimitJudgement off = judge_limit({ STEADY, "module_off" }, 100.0);
	CHECK(off.verdict == Verdict::NO_RESULT);
	CHECK(off.reason == "module_off");
}

TEST_CASE("a failure beats a missing result, which beats a pass") {
	using enum Verdict;
	CHECK(worst_of(std::vector<Verdict>{ PASS, NO_RESULT, FAIL }) == FAIL);
	CHECK(worst_of(std::vector<Verdict>{ PASS, NO_RESULT, PASS }) == NO_RESULT);
	CHECK(worst_of(std::vector<Verdict>{ PASS }) == PASS);
	CHECK(worst_of({}) == PASS);
}

TEST_CASE("a change is told by its side, paired or not") {
	for (const bool paired : { true, false }) {
		const std::vector<Change> changes{ { runs(STEADY), runs(moved(-1.0)) }, { runs(STEADY), runs(moved(1.0)) },
			{ runs(STEADY), runs(STEADY) } };
		const std::vector<ChangeJudgement> judged = judge_changes(changes, paired);
		CHECK(judged[0].verdict == ChangeVerdict::LOWER);
		CHECK(*judged[0].percent == doctest::Approx(-20.0));
		CHECK(judged[1].verdict == ChangeVerdict::HIGHER);
		CHECK(judged[1].interval->estimate == doctest::Approx(1.0));
		CHECK(judged[2].verdict == ChangeVerdict::NO_CHANGE);
	}
}

TEST_CASE("a change that is certain but tiny is not told") {
	const std::vector<Change> changes{ { runs(STEADY), runs(moved(0.004)) }, { runs(STEADY), runs(moved(0.006)) },
		{ runs(STEADY), runs(moved(-0.004)) } };
	const std::vector<ChangeJudgement> judged = judge_changes(changes, true);
	CHECK(judged[0].verdict == ChangeVerdict::NO_CHANGE);
	CHECK(*judged[0].p <= SIGNIFICANCE);
	CHECK(judged[1].verdict == ChangeVerdict::HIGHER);
	CHECK(judged[2].verdict == ChangeVerdict::NO_CHANGE);
}

TEST_CASE("pairs show a change that the drift between the rounds hides from two sets") {
	std::vector<double> before;
	std::vector<double> after;
	for (int round = 0; round < 9; ++round) {
		before.push_back(5.0 + round);
		after.push_back(5.1 + round + 0.001 * round);
	}
	const std::vector<Change> change{ { runs(before), runs(after) } };
	CHECK(judge_changes(change, true)[0].verdict == ChangeVerdict::HIGHER);
	CHECK(judge_changes(change, false)[0].verdict == ChangeVerdict::NO_CHANGE);
}

TEST_CASE("many figures of an unchanged game show no change") {
	std::mt19937 random(20261222);
	std::normal_distribution<double> noise(5.0, 0.2);
	int false_sets = 0;
	for (int set = 0; set < 200; ++set) {
		std::vector<Change> changes(20);
		for (Change &change : changes) {
			for (int run = 0; run < 9; ++run) {
				change.before.values.push_back(noise(random));
				change.after.values.push_back(noise(random));
			}
		}
		int changed = 0;
		for (const ChangeJudgement &judgement : judge_changes(changes, false)) {
			changed += judgement.verdict == ChangeVerdict::NO_CHANGE ? 0 : 1;
		}
		false_sets += changed > 0 ? 1 : 0;
	}
	// One in twenty at most is 10 of 200; uncorrected, about 120 are.
	CHECK(false_sets <= 20);
}

TEST_CASE("too few rounds for so many figures is no result, not no change") {
	std::vector<Change> changes(20, Change{ runs(STEADY), runs(STEADY) });
	changes[7].after = runs(moved(1.0));
	// 9 rounds give 2 / 512 at least, and 20 figures ask for 0.05 / 20.
	const std::vector<ChangeJudgement> paired = judge_changes(changes, true);
	CHECK(paired[7].verdict == ChangeVerdict::NO_RESULT);
	CHECK(paired[7].reason == REASON_TOO_FEW_RUNS);
	CHECK(paired[0].verdict == ChangeVerdict::NO_CHANGE);
	CHECK(judge_changes(changes, false)[7].verdict == ChangeVerdict::HIGHER);
}

TEST_CASE("a side that is unknown or short gives no result and does not count among the figures") {
	const std::vector<Change> changes{ { { STEADY, "no_rendering_device" }, runs(STEADY) }, { runs(STEADY), {} },
		{ runs({ 1, 2 }), runs({ 3, 4 }) }, { runs(STEADY), runs(moved(1.0)) } };
	const std::vector<ChangeJudgement> judged = judge_changes(changes, false);
	CHECK(judged[0].reason == "no_rendering_device");
	CHECK(judged[1].reason == REASON_NOT_MEASURED);
	CHECK(judged[2].reason == REASON_TOO_FEW_RUNS);
	CHECK(judged[2].verdict == ChangeVerdict::NO_RESULT);
	CHECK(*judged[3].p == doctest::Approx(least_rank_sum_p(9, 9)));
}

TEST_CASE("a run's statistics are of every sample") {
	std::vector<float> samples;
	for (int ms = 1000; ms > 0; --ms) {
		samples.push_back(static_cast<float>(ms));
	}
	const auto of = [&](RunStatistic statistic) { return statistics_of(samples)[static_cast<std::size_t>(statistic)]; };
	CHECK(of(RunStatistic::MEAN) == doctest::Approx(500.5));
	CHECK(of(RunStatistic::MEDIAN) == 501.0);
	CHECK(of(RunStatistic::P95) == 951.0);
	CHECK(of(RunStatistic::P99) == 991.0);
	CHECK(of(RunStatistic::WORST) == 1000.0);
	CHECK(of(RunStatistic::LOW_1) == doctest::Approx(995.5)); // the mean of 991 to 1000
	CHECK(of(RunStatistic::LOW_01) == 1000.0);
	CHECK(statistics_of({})[0] == 0.0);
}

TEST_CASE("a figure that a frame does not have costs that frame nothing") {
	SampleTable table(3);
	FigureSamples &frame = table.figure("frame", "ms");
	table.write(frame, 5.0f);
	table.close_frame();
	table.write(frame, 6.0f);
	table.write(table.figure("scope.late", "ms"), 2.0f);
	table.close_frame();
	table.write(frame, 7.0f);
	table.close_frame();
	CHECK(table.full());
	table.write(frame, 99.0f); // a full run takes no more
	table.finish();
	CHECK(table.figures().at("frame").samples == std::vector<float>{ 5.0f, 6.0f, 7.0f });
	CHECK(table.figures().at("scope.late").samples == std::vector<float>{ 0.0f, 2.0f, 0.0f });
	CHECK(table.figures().at("scope.late").reason.empty());
}

TEST_CASE("a run that lacks frames, or a figure with an unknown sample, says so") {
	SampleTable table(2);
	table.write(table.figure("frame", "ms"), 5.0f);
	table.close_frame();
	table.figure("host.count", "count").per_frame = false;
	table.finish();
	CHECK(table.figures().at("frame").reason == REASON_FRAMES_MISSING);
	CHECK(table.figures().at("host.count").reason == REASON_NOT_MEASURED);

	SampleTable unknown(1);
	unknown.write(unknown.figure("gpu_pass.blur", "ms"), std::numeric_limits<float>::quiet_NaN());
	unknown.figure("gpu_frame", "ms").reason = "no_renderer_marks";
	unknown.close_frame();
	unknown.finish();
	CHECK(unknown.figures().at("gpu_pass.blur").reason == REASON_SAMPLES_UNKNOWN);
	CHECK(unknown.figures().at("gpu_frame").reason == "no_renderer_marks");
}
