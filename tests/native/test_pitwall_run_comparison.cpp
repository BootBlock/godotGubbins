// Pins the comparison of two runs. The regressions each catches: a wrong first step, "nearly the same" that is told as "the
// same", a tolerance that hides another whole number, one value of several that is named as the first one, and runs with
// other inputs or steps that are compared without a word.
#include <doctest/doctest.h>

#include <cstdint>
#include <limits>
#include <string>
#include <utility>
#include <vector>

#include "pitwall/run_comparison.h"

using namespace gubbins::pitwall;
using namespace gubbins::remote;

namespace {

constexpr double NAN_NUMBER = std::numeric_limits<double>::quiet_NaN();
constexpr double INFINITE = std::numeric_limits<double>::infinity();
constexpr double TOLERANCE = 0.001;

Reading measured(double value) {
	return { ValueKind::NUMBER, { value } };
}

Reading whole(std::int64_t value) {
	return { ValueKind::NUMBER, { static_cast<double>(value) }, Precision::WHOLE, value };
}

NamedRun run_of(const std::string &id, const std::vector<std::vector<Reading>> &values, std::int64_t first = 1) {
	NamedRun named{ id, {} };
	named.run.rates = { { 1, 60 } };
	named.run.first = first;
	const std::size_t rows = values.front().size();
	named.run.steps = first - 1 + static_cast<std::int64_t>(rows);
	for (std::size_t value = 0; value < values.size(); ++value) {
		named.run.values.push_back({ "Boat", std::string(1, static_cast<char>('a' + value)), ValueKind::NUMBER });
	}
	for (std::size_t row = 0; row < rows; ++row) {
		for (const std::vector<Reading> &value : values) {
			named.run.readings.push_back(value[row]);
		}
	}
	return named;
}

std::vector<Reading> steps(const std::vector<double> &numbers) {
	std::vector<Reading> readings;
	for (const double number : numbers) {
		readings.push_back(measured(number));
	}
	return readings;
}

std::string text_of(const NamedRun &one, const NamedRun &other, double tolerance = TOLERANCE) {
	const RunComparison found = compare_runs(one, other, tolerance);
	return found.problem.empty() ? comparison_head(found, one, other, tolerance) + "\n" + comparison_body(found, one, other) : "refused: " + found.problem;
}

bool has(const std::string &text, const char *part) {
	return text.find(part) != std::string::npos;
}

} // namespace

TEST_CASE("each value has its own first step, and those of the first one stand together") {
	const NamedRun one = run_of("old", { steps({ 1, 2, 3, 4 }), steps({ 5, 5, 5, 5 }), steps({ 0, 0, 0, 0 }), steps({ 7, 7, 7, 7 }) });
	const NamedRun other = run_of("new", { steps({ 1, 2, 3, 9 }), steps({ 5, 5, 6.5, 5 }), steps({ 0, 0.0005, 1, 0 }), steps({ 7, 7.0002, 7, 7 }) });
	CHECK(text_of(one, other) ==
			"old and new: the first difference is at step 3, in 2 of 4 values, with the tolerance of 0.001. Pitwall does not compare what a user pressed. It proves nothing unless two runs of the unchanged game are the same up to this step.\n"
			"Differ first, all in the same step (step: old | new):\n"
			"  Boat b\n    2: 5 | 5\n    3: 5 | 6.5  (differs by 1.5)\n"
			"  Boat c\n    2: 0 | 0.0005\n    3: 0 | 1  (differs by 1)\n    before that inside the tolerance, by at most 0.0005 (step 2)\n"
			"Differ later:\n"
			"  Boat a\n    3: 3 | 3\n    4: 4 | 9  (differs by 5)\n"
			"The same in these steps:\n"
			"  Boat d: not exactly, the largest difference is 0.0002 (step 2)");
}

TEST_CASE("the same and nearly the same are two answers") {
	const NamedRun one = run_of("old", { steps({ 1, NAN_NUMBER, INFINITE }) });
	CHECK(text_of(one, one) == "old and old: exactly the same in all 3 steps that both have. Pitwall does not compare what a user pressed.\nThe same in these steps:\n  Boat a: exactly");
	CHECK(text_of(one, run_of("new", { steps({ 1.0005, NAN_NUMBER, INFINITE }) })).starts_with("old and new: the same within the tolerance of 0.001 in all 3 steps"));
	for (const double number : { 5.0, -INFINITE }) {
		CHECK(compare_runs(one, run_of("new", { steps({ 1, number, INFINITE }) }), 1e9).differs_at() == 2);
	}
	CHECK(compare_runs(one, run_of("new", { steps({ 1, NAN_NUMBER, 5 }) }), 1e9).differs_at() == 3);
}

TEST_CASE("no tolerance hides another whole number, or a value that is not there") {
	const std::int64_t large = 9007199254740992;
	const NamedRun one = run_of("old", { { whole(3), whole(large) } });
	CHECK(compare_runs(one, one, 0.0).differs_at() == 0);
	CHECK(compare_runs(one, run_of("new", { { whole(4), whole(large) } }), 10.0).differs_at() == 1);
	const std::string text = text_of(one, run_of("new", { { whole(3), whole(large + 1) } }), 10.0);
	CHECK(has(text, "2: 9007199254740992 | 9007199254740993"));
	CHECK(has(text_of(one, run_of("new", { { whole(3), Reading() } }), 10.0), "2: 9007199254740992 | no node"));
	// It has no value in both, but not for the same reason, and the type of one that is no number is not known.
	Reading other_type;
	other_type.why_none = NoValue::OTHER_TYPE;
	CHECK(has(text_of(run_of("old", { { Reading() } }), run_of("new", { { other_type } })), "1: no node | no such value"));
	const std::string unknown = text_of(run_of("old", { { whole(1), other_type } }), run_of("new", { { whole(1), other_type } }));
	CHECK(has(unknown, "no difference found in 2 steps"));
	CHECK(has(unknown, "Boat a: exactly. Not known for 1 step"));
	// A yes that became a no.
	const NamedRun yes = run_of("old", { { { ValueKind::NUMBER, { 1.0 }, Precision::EXACT } } });
	CHECK(compare_runs(yes, run_of("new", { { { ValueKind::NUMBER, { 0.0 }, Precision::EXACT } } }), 10.0).differs_at() == 1);
}

TEST_CASE("a difference that seven digits do not show is shown in full") {
	CHECK(has(text_of(run_of("old", { steps({ 123456.75 }) }), run_of("new", { steps({ 123456.7578125 }) })), "1: 123456.75 | 123456.7578125"));
}

TEST_CASE("the part of a vector that is farthest apart is named, and not its length") {
	const auto push = [](double x, double y, double length) { return Reading{ ValueKind::VECTOR2, { x, y, length } }; };
	NamedRun one = run_of("old", { { push(3, 4, 5) } });
	NamedRun other = run_of("new", { { push(6, 8.5, 10.4) } });
	one.run.values[0].kind = other.run.values[0].kind = ValueKind::VECTOR2;
	CHECK(has(text_of(one, other), "Boat a: x, y, length\n    1: 3, 4, 5 | 6, 8.5, 10.4  (y differs by 4.5)"));
}

TEST_CASE("only the steps that both have are compared, and the answer says so") {
	const NamedRun one = run_of("old", { steps({ 1, 1, 1, 1 }) });
	const std::string shorter = text_of(one, run_of("new", { steps({ 1, 1 }) }));
	CHECK(has(shorter, "exactly the same in all 2 steps that both have. old has 4 steps and new has 2. This compares the steps to 2."));
	const std::string dropped = text_of(one, run_of("new", { steps({ 2, 1 }) }, 3));
	CHECK(has(dropped, "first difference is at step 3"));
	CHECK(has(dropped, "leaves out the steps before 3"));
	CHECK(has(dropped, "may differ since an earlier step"));
	CHECK(has(text_of(run_of("old", { steps({ 1 }) }), run_of("new", { steps({ 1 }) }, 3)), "refused: The two records have no step in common: old has the steps 1 to 1, and new has the steps 3 to 3."));
	CHECK(has(text_of(one, run_of("new", { steps({ 2, 1 }) })), "Either the runs did not begin equal (start both games with `paused`), or the change works at once. It proves"));
	NamedRun later = run_of("new", { steps({ 2, 1 }) });
	later.run.first_frame = 9;
	CHECK(has(text_of(one, later), "Step 1 was physics frame 0 in old and 9 in new."));
}

TEST_CASE("records of other values or another speed are refused, and another order is none of that") {
	const NamedRun one = run_of("old", { steps({ 1 }), steps({ 2 }) });
	CHECK(has(text_of(one, run_of("new", { steps({ 1 }) })), "refused: The two records have other values. old: Boat a, Boat b. new: Boat a."));
	NamedRun turned = run_of("new", { steps({ 2 }), steps({ 1 }) });
	std::swap(turned.run.values[0], turned.run.values[1]);
	CHECK(compare_runs(one, turned, 0.0).differs_at() == 0);
	turned.run.rates = { { 1, 120 } };
	CHECK(has(text_of(one, turned), "refused: In step 1, old has 60 physics steps a second and new has 120"));
	NamedRun slower = run_of("new", { steps({ 1, 1, 1 }) });
	const NamedRun steady = run_of("old", { steps({ 1, 1, 1 }) });
	slower.run.rates.push_back({ 3, 30 });
	CHECK(has(text_of(steady, slower), "refused: In step 3, old has 60 physics steps a second and new has 30"));
	CHECK(compare_runs(slower, slower, 0.0).problem.empty());
	slower.run.rates.back().step = 4;
	CHECK(compare_runs(steady, slower, 0.0).problem.empty());
}

TEST_CASE("runs with other inputs are not called equal runs") {
	NamedRun one = run_of("old", { steps({ 1, 1, 1 }) });
	NamedRun other = run_of("new", { steps({ 1, 1, 1 }) });
	one.run.inputs = other.run.inputs = { { 1, 5 } };
	CHECK(compare_runs(one, other, 0.0).other_input_at == 0);
	other.run.inputs.push_back({ 2, 5 });
	CHECK(has(text_of(one, other), "From step 2, the runs got other inputs"));
	one.run.inputs.push_back({ 2, 6 });
	CHECK(compare_runs(one, other, 0.0).other_input_at == 2);
	// After the last step that both have, it changes nothing.
	one.run.inputs[1].step = other.run.inputs[1].step = 4;
	CHECK(compare_runs(one, other, 0.0).other_input_at == 0);
}
