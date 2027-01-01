// Pins the trigger language: its compiler and its evaluator. The regressions each catches: an operator bound at the
// wrong precedence or associated the wrong way (`2 - 3 - 4`, `not a > b`, `a or b and c`); a unit scaled wrongly, or an
// ambiguous one (MB) accepted; a fault reported at the wrong column, or not at all; a `for` clause read anywhere but at
// a trigger's end; a comparison with an unmeasured (NAN) figure that comes out true, directly or through `not`; a
// stack sized too small for a nested expression; a slope that answers before its window is full, at the wrong scale,
// or through an unmeasured value; a snapshot that takes a `for` clause or a slope, which one reading can never answer,
// or that refuses the rest of the language; a metric looked up at evaluation rather than once at compile;
// and a quoted id cut at a space, read as a keyword or a function, or left without its closing quote in silence.
#include <doctest/doctest.h>

#include <cmath>
#include <cstdint>
#include <limits>
#include <string>
#include <string_view>

#include "core/logic/trigger_compiler.h"
#include "core/logic/trigger_evaluator.h"
#include "scripted_metrics.h"

using gubbins::trigger::compile;
using gubbins::trigger::CompileError;
using gubbins::trigger::evaluate;
using gubbins::trigger::ExpressionKind;
using gubbins::trigger::holds;
using gubbins::trigger::Program;
using gubbins::trigger::ProgramState;
using gubbins::test::ScriptedMetrics;

namespace {

constexpr double NOT_MEASURED = std::numeric_limits<double>::quiet_NaN();
constexpr std::int64_t SECOND = 1'000'000;

ScriptedMetrics metrics() {
	return ScriptedMetrics{ "gpu", "frame.mean", "budget.frame_ms", "orphan_nodes", "game/enemies" };
}

/// The value of `text` over `scripted`, compiled as a trigger.
double value_of(std::string_view text, ScriptedMetrics &scripted) {
	Program program;
	CompileError error;
	const bool compiled = compile(text, ExpressionKind::TRIGGER, scripted, program, error);
	INFO(text, " at column ", error.column, ": ", error.reason);
	REQUIRE(compiled);
	ProgramState state(program, SECOND);
	return evaluate(program, state, scripted.values(), 0);
}

double value_of(std::string_view text) {
	ScriptedMetrics scripted = metrics();
	return value_of(text, scripted);
}

/// The fault `text` does not compile for, as `kind`.
CompileError fault_of(std::string_view text, ExpressionKind kind = ExpressionKind::TRIGGER) {
	ScriptedMetrics scripted = metrics();
	Program program;
	CompileError error;
	const bool compiled = compile(text, kind, scripted, program, error);
	INFO(text);
	CHECK_FALSE(compiled);
	return error;
}

void check_fault(std::string_view text, std::size_t column, std::string_view reason_part,
		ExpressionKind kind = ExpressionKind::TRIGGER) {
	const CompileError error = fault_of(text, kind);
	INFO(text, ": ", error.reason);
	CHECK(error.column == column);
	CHECK(error.reason.find(reason_part) != std::string::npos);
}

} // namespace

TEST_CASE("arithmetic binds tighter than comparison, products tighter than sums, and both associate left") {
	CHECK(value_of("1 + 2 * 3") == 7.0);
	CHECK(value_of("(1 + 2) * 3") == 9.0);
	CHECK(value_of("2 - 3 - 4") == -5.0);
	CHECK(value_of("24 / 4 / 2") == 3.0);
	CHECK(value_of("-2 * 3") == -6.0);
	CHECK(value_of("- 2 - 3") == -5.0);
	CHECK(value_of("--3") == 3.0);
	CHECK(value_of("2 * -3") == -6.0);
	CHECK(value_of("1 + 2 > 2") == 1.0);
}

TEST_CASE("not binds looser than a comparison and tighter than and; and binds tighter than or") {
	CHECK(value_of("not 1 > 2") == 1.0); // not (1 > 2)
	CHECK(value_of("not 0 and 0") == 0.0); // (not 0) and 0
	CHECK(value_of("1 or 0 and 0") == 1.0); // 1 or (0 and 0)
	CHECK(value_of("(1 or 0) and 0") == 0.0);
	CHECK(value_of("not not 3") == 1.0);
	CHECK(value_of("1 + 2 > 2 and 0 or 1") == 1.0);
	CHECK(value_of("3 == 3") == 1.0);
	CHECK(value_of("3 != 3") == 0.0);
	CHECK(value_of("2 <= 2 and 2 >= 2 and 1 < 2") == 1.0);
}

TEST_CASE("a number's unit scales it: times to milliseconds, sizes to bytes") {
	CHECK(value_of("2s") == 2000.0);
	CHECK(value_of("16ms") == 16.0);
	CHECK(value_of("1.5s") == 1500.0);
	CHECK(value_of("2KiB") == 2048.0);
	CHECK(value_of("1MiB") == 1024.0 * 1024.0);
	CHECK(value_of("1.5GiB") == 1.5 * 1024.0 * 1024.0 * 1024.0);
	CHECK(value_of("0.25") == 0.25);
}

TEST_CASE("a metric is resolved once at compile and read from its slot at each evaluation") {
	ScriptedMetrics scripted = metrics();
	Program program;
	CompileError error;
	REQUIRE(compile("gpu > budget.frame_ms * 0.8 and game/enemies >= 4", ExpressionKind::TRIGGER, scripted, program,
			error));
	CHECK(scripted.resolved() == 3);
	ProgramState state(program, SECOND);
	scripted.set("gpu", 14.0);
	scripted.set("budget.frame_ms", 16.67);
	scripted.set("game/enemies", 4.0);
	CHECK(holds(evaluate(program, state, scripted.values(), 0)));
	scripted.set("gpu", 13.0);
	CHECK_FALSE(holds(evaluate(program, state, scripted.values(), SECOND)));
	CHECK(scripted.resolved() == 3);
}

TEST_CASE("a metric id in quotes holds any character but its own quote") {
	ScriptedMetrics scripted{ "pass.Render Shadows/SpotLight (Parallel).p95", "water-blur", "max", "for", "the game's" };
	scripted.set("pass.Render Shadows/SpotLight (Parallel).p95", 4.0);
	scripted.set("water-blur", 3.0);
	scripted.set("max", 2.0);
	scripted.set("for", 5.0);
	scripted.set("the game's", 6.0);
	CHECK(value_of("'pass.Render Shadows/SpotLight (Parallel).p95' > 3 for 2s", scripted) == 1.0);
	CHECK(value_of("'water-blur'*2", scripted) == 6.0);
	CHECK(value_of("max('max', 1) + 'for'", scripted) == 7.0);
	CHECK(value_of("\"the game's\" - 1", scripted) == 5.0);
	check_fault("gpu > 'gpu", 7, "no closing quote");
	check_fault("gpu > ''", 7, "is empty");
	check_fault("'gpu'(1, 2)", 6, "expected an operator or the end");
	check_fault("'no such' > 1", 1, "unknown metric 'no such'");
}

TEST_CASE("an unmeasured figure is unknown, and unknown is never true") {
	ScriptedMetrics scripted = metrics(); // every metric unmeasured
	CHECK(std::isnan(value_of("gpu > 1", scripted)));
	CHECK(std::isnan(value_of("gpu <= 1", scripted)));
	CHECK(std::isnan(value_of("gpu == gpu", scripted)));
	CHECK(std::isnan(value_of("gpu != 1", scripted)));
	CHECK_FALSE(holds(value_of("not gpu > 1", scripted)));
	CHECK_FALSE(holds(value_of("not (gpu > 1 and 1)", scripted)));
	CHECK(std::isnan(value_of("gpu + 1", scripted)));
	CHECK(std::isnan(value_of("max(gpu, 1)", scripted)));
	// Known sides still decide: false and unknown is false, true or unknown is true.
	CHECK(value_of("gpu > 1 and 0", scripted) == 0.0);
	CHECK(value_of("gpu > 1 or 1", scripted) == 1.0);
	CHECK(std::isnan(value_of("gpu > 1 and 1", scripted)));
	CHECK(std::isnan(value_of("gpu > 1 or 0", scripted)));
	CHECK_FALSE(holds(NOT_MEASURED));
	CHECK_FALSE(holds(0.0));
	CHECK(holds(-2.0));
}

TEST_CASE("min and max take two arguments") {
	CHECK(value_of("max(0, 3 - 5)") == 0.0);
	CHECK(value_of("min(2, 7) + max(2, 7)") == 9.0);
}

TEST_CASE("the stack holds the deepest nesting") {
	ScriptedMetrics scripted = metrics();
	Program program;
	CompileError error;
	REQUIRE(compile("1 + (2 + (3 + (4 + 5)))", ExpressionKind::TRIGGER, scripted, program, error));
	CHECK(program.stack_depth == 5);
	ProgramState state(program, SECOND);
	CHECK(evaluate(program, state, scripted.values(), 0) == 15.0);
}

TEST_CASE("a trigger's for clause is its sustain window") {
	ScriptedMetrics scripted = metrics();
	Program program;
	CompileError error;
	REQUIRE(compile("gpu > 12 for 2s", ExpressionKind::TRIGGER, scripted, program, error));
	CHECK(program.sustain_usec == 2 * SECOND);
	REQUIRE(compile("gpu > 12 for 250ms", ExpressionKind::TRIGGER, scripted, program, error));
	CHECK(program.sustain_usec == 250'000);
	REQUIRE(compile("gpu > 12", ExpressionKind::TRIGGER, scripted, program, error));
	CHECK(program.sustain_usec == 0);
}

TEST_CASE("a slope is the change a second over a full window, fitted by least squares") {
	ScriptedMetrics scripted = metrics();
	Program program;
	CompileError error;
	REQUIRE(compile("slope(orphan_nodes, 3s)", ExpressionKind::TRIGGER, scripted, program, error));
	ProgramState state(program, SECOND);
	// Four values a second apart span three seconds: no answer until the fourth.
	const double counts[] = { 100.0, 110.0, 120.0, 130.0, 150.0 };
	for (int index = 0; index < 3; ++index) {
		scripted.set("orphan_nodes", counts[index]);
		CHECK(std::isnan(evaluate(program, state, scripted.values(), index * SECOND)));
	}
	scripted.set("orphan_nodes", counts[3]);
	CHECK(evaluate(program, state, scripted.values(), 3 * SECOND) == doctest::Approx(10.0));
	// The window moves on: 110, 120, 130, 150 at one-second steps fit 13 a second.
	scripted.set("orphan_nodes", counts[4]);
	CHECK(evaluate(program, state, scripted.values(), 4 * SECOND) == doctest::Approx(13.0));
	// An unmeasured value in the window leaves the slope unmeasured until it has passed out of it.
	scripted.set("orphan_nodes", NOT_MEASURED);
	CHECK(std::isnan(evaluate(program, state, scripted.values(), 5 * SECOND)));
	for (std::int64_t second = 6; second <= 8; ++second) {
		scripted.set("orphan_nodes", 200.0);
		CHECK(std::isnan(evaluate(program, state, scripted.values(), second * SECOND)));
	}
	scripted.set("orphan_nodes", 200.0);
	CHECK(evaluate(program, state, scripted.values(), 9 * SECOND) == doctest::Approx(0.0));
	// Cleared state starts the window again.
	state.clear();
	CHECK(std::isnan(evaluate(program, state, scripted.values(), 10 * SECOND)));
}

TEST_CASE("a slope scales to a second whatever the evaluation interval") {
	ScriptedMetrics scripted = metrics();
	Program program;
	CompileError error;
	REQUIRE(compile("slope(orphan_nodes, 1s) > 5", ExpressionKind::TRIGGER, scripted, program, error));
	ProgramState state(program, SECOND / 2);
	double answer = 0.0;
	for (int index = 0; index < 3; ++index) {
		scripted.set("orphan_nodes", 3.0 * index); // 3 a half second: 6 a second
		answer = evaluate(program, state, scripted.values(), index * SECOND / 2);
	}
	CHECK(answer == 1.0);
}

TEST_CASE("each fault is reported at its column with its reason") {
	check_fault("", 1, "empty");
	check_fault("   ", 4, "empty");
	check_fault("frame.mean > ", 14, "ends too soon");
	check_fault("gpu > 16 =", 10, "'=='");
	check_fault("!gpu", 1, "'not'");
	check_fault("nope > 1", 1, "unknown metric 'nope'");
	check_fault("gpu > nope.mean", 7, "unknown metric 'nope.mean'");
	check_fault("gpu > 1 < 2", 9, "do not chain");
	check_fault("gpu > 2MB", 8, "ambiguous");
	check_fault("gpu > 2GB", 8, "'GiB'");
	check_fault("gpu > 2pc", 8, "unknown unit 'pc'");
	check_fault("gpu > 1 for 2", 13, "duration");
	check_fault("gpu > 1 for 2MiB", 13, "duration");
	check_fault("gpu > 1 for 2s and gpu", 16, "ends a trigger");
	check_fault("gpu for 2s", 5, "only a trigger", ExpressionKind::VALUE);
	check_fault("wobble(gpu, 2s)", 1, "unknown function 'wobble'");
	check_fault("slope(gpu)", 10, "','");
	check_fault("slope(gpu, 2)", 12, "duration");
	check_fault("slope(gpu, 0s)", 12, "longer than 0");
	check_fault("max(gpu)", 8, "','");
	check_fault("max(gpu, 1", 11, "')'");
	check_fault("(gpu > 1", 9, "')'");
	check_fault("gpu > 1 )", 9, "expected an operator or the end");
	check_fault("gpu # 1", 5, "unexpected character '#'");
	check_fault("1 gpu", 3, "expected an operator or the end");
	check_fault("gpu > * 2", 7, "expected a number, a metric or '('");
	check_fault(".5", 1, "unexpected character '.'");
}

TEST_CASE("a snapshot takes the whole language but its for clause and its slope") {
	check_fault("gpu > 1 for 2s", 9, "only a trigger", ExpressionKind::SNAPSHOT);
	check_fault("slope(orphan_nodes, 3s) > 5", 1, "no slope", ExpressionKind::SNAPSHOT);
	check_fault("gpu > 1 and max(1, slope(gpu, 3s)) > 2", 20, "no slope", ExpressionKind::SNAPSHOT); // however deep

	ScriptedMetrics scripted = metrics();
	Program program;
	CompileError error;
	REQUIRE(compile("max(gpu, 2) * 3ms >= 12 and not frame.mean > 5", ExpressionKind::SNAPSHOT, scripted, program,
			error));
	CHECK(program.slope_windows_usec.empty());
	ProgramState state(program, SECOND);
	scripted.set("gpu", 4.0);
	scripted.set("frame.mean", 1.0);
	CHECK(holds(evaluate(program, state, scripted.values(), 0)));
	scripted.set("frame.mean", NOT_MEASURED);
	CHECK_FALSE(holds(evaluate(program, state, scripted.values(), 0))); // unknown is never true
}

TEST_CASE("changed is true only in the evaluation that finds another value than the last known one") {
	ScriptedMetrics scripted = metrics();
	Program program;
	CompileError error;
	REQUIRE(compile("changed(gpu)", ExpressionKind::TRIGGER, scripted, program, error));
	ProgramState state(program, SECOND);
	std::int64_t now = 0;
	const auto holds_at = [&](double gpu) {
		scripted.set("gpu", gpu);
		return holds(evaluate(program, state, scripted.values(), now += SECOND));
	};
	CHECK_FALSE(holds_at(4.0)); // nothing before it
	CHECK_FALSE(holds_at(4.0));
	CHECK(holds_at(5.0));
	CHECK_FALSE(holds_at(5.0));
	CHECK_FALSE(holds_at(NOT_MEASURED)); // a gap is no change, also not where the value comes back
	CHECK_FALSE(holds_at(5.0));
	CHECK_FALSE(holds_at(NOT_MEASURED));
	CHECK(holds_at(6.0));
	state.clear();
	CHECK_FALSE(holds_at(7.0));

	// Each call keeps its own memory.
	REQUIRE(compile("changed(gpu) and not changed(frame.mean)", ExpressionKind::TRIGGER, scripted, program, error));
	CHECK(program.changes == 2);
	check_fault("changed(gpu, 2)", 12, "')'");
	check_fault("changed(gpu)", 1, "nothing has changed", ExpressionKind::SNAPSHOT);
}
