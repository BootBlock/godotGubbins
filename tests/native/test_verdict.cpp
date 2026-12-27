// Pins the rewrite rules' verdict, on the shipped core pack and the sample project's own advisor scenes. The
// regressions each catches: a core rule that does not compile, or a target with no rule; a scene's shape that is given
// another target, or other steps before it; a port that wins though a blocker of its own holds; an engine-bound path advised a rewrite; a gain that shows a number no calibration measured, or a range worked
// out wrongly; an unmeasured figure that makes a rule or a blocker hold; a lost target with no reason or another's; a
// rule's fault not reported, or one that takes the rest down with it; an override or a later rule of an id that is not
// applied; a path of unread code called engine-bound or not worth it; a note asked for that the script gives, or that no
// measurement could use; a text that states a figure nothing measured; a rewrite that ran no faster advised, or its loss
// written as a gain; a path called not worth it whose source was not read, or whose figures are not measured; a loop, or
// a function that calls itself, that notes no elements taken for one element; and a call that may be the engine's stated as one, or taken for none.
#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <limits>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "advisor_scene.h"
#include "core_rewrite_rules.h"
#include "modules/advisor/logic/hot_path_metrics.h"
#include "modules/advisor/logic/sentence.h"
#include "modules/advisor/logic/verdict.h"

using namespace gubbins::advisor;
using gubbins::diagnose::RuleOverride;
using gubbins::diagnose::RuleOverrides;
using gubbins::test::core_rewrite_rules;
using gubbins::test::scene;

namespace {

using Figures = std::initializer_list<std::pair<std::string_view, double>>;

/// The values of a hot path with these figures and marks, the rest not measured.
std::vector<double> values_of(const RewriteRules &rules, Figures figures, const Marks *marks = nullptr) {
	std::vector<double> values = rules.metrics().unmeasured();
	if (marks != nullptr) {
		HotPathMetrics::put(*marks, values);
	}
	for (const std::pair<std::string_view, double> &figure : figures) {
		const std::string id(figure.first);
		CAPTURE(id);
		const std::optional<std::uint32_t> slot = rules.metrics().find(id);
		REQUIRE(slot.has_value());
		values[*slot] = figure.second;
	}
	return values;
}

RewriteRules core_rules() {
	RewriteRules rules;
	rules.load(core_rewrite_rules(), {});
	return rules;
}

/// The context of a game with no calibration.
VerdictContext context_of() {
	return {};
}

/// The steps' names, in order, parted by spaces.
std::string steps_of(const RewriteRules &rules, const Verdict &verdict) {
	std::string names;
	for (const AdvisedStep &step : verdict.steps) {
		names += (names.empty() ? "" : " ") + std::string(step_name(rules.rules()[step.rule].step));
	}
	return names;
}

/// The recommended target's name, or "none".
std::string target_of(const RewriteRules &rules, const Verdict &verdict) {
	return verdict.recommended.has_value() ? std::string(target_name(rules.rules()[*verdict.recommended].target)) :
											 "none";
}

/// Why `target` was not chosen, in English, or empty where it is not among those lost.
std::string lost_reason(const RewriteRules &rules, const Verdict &verdict, Target target) {
	for (const LostPort &lost : verdict.lost) {
		if (rules.rules()[lost.rule].target == target) {
			return lost.reason.english();
		}
	}
	return {};
}

bool has_digit(std::string_view text) {
	return std::any_of(text.begin(), text.end(), [](char c) { return c >= '0' && c <= '9'; });
}

/// A rule that holds with this confidence, and one blocker where `blocked`.
RewriteRuleSpec rule_of(const std::string &id, Target target, const std::string &confidence, bool blocked = false) {
	RewriteRuleSpec spec;
	spec.id = id;
	spec.title = "The title of " + id;
	spec.target = target;
	spec.step = target == Target::DO_LESS_WORK ? Step::CACHE :
			target == Target::SCRIPT_FIX	   ? Step::TYPING :
												 Step::NONE;
	spec.when = "hot.ms > 0";
	spec.confidence = confidence;
	spec.why = id + " takes {hot.ms}";
	if (blocked) {
		spec.blockers.push_back({ "hot.calls > 1", "blocked at {hot.calls} calls", false });
	}
	return spec;
}

struct SceneCase {
	std::string name;
	std::string scope;
	std::vector<std::pair<std::string_view, double>> figures;
	std::string target;
	Strength strength;
	std::string steps;
};

} // namespace

TEST_CASE("the core pack compiles, and weighs every target") {
	const RewriteRules rules = core_rules();
	for (const gubbins::diagnose::LoadProblem &problem : rules.problems()) {
		CHECK_MESSAGE(false, problem.message());
	}
	CHECK(rules.rules().size() == 14);
	for (std::size_t index = 0; index < static_cast<std::size_t>(Target::COUNT); ++index) {
		const Target target = static_cast<Target>(index);
		CAPTURE(std::string(target_name(target)));
		CHECK(std::any_of(rules.rules().begin(), rules.rules().end(),
				[target](const RewriteRules::Rule &rule) { return rule.target == target; }));
	}
	for (const RewriteRules::Rule &rule : rules.rules()) {
		CAPTURE(rule.id);
		CHECK_FALSE(rule.title.empty());
		CHECK_FALSE(rule.why.key.empty());
		CHECK(rule.guidance_id == "guide.advisor." + std::string(target_name(rule.target)));
		CHECK(is_port(rule.target) != rule.not_held_reason.key.empty());
	}
}

TEST_CASE("each advisor scene is given the change that its shape needs") {
	RewriteRules rules = core_rules();
	// What the scopes read in each scene, its time fixed: the checks of the sample project measure the rest.
	const std::vector<SceneCase> cases{
		{ "do_less_work", "props.turn", { { "hot.calls", 400 }, { "hot.unseen", 90 }, { "hot.unchanged", 90 } },
				"do_less_work", Strength::STRONG, "visibility evaluate_when_drawn cache" },
		{ "script_fix", "units.nearest", { { "hot.calls", 1 }, { "hot.unchanged", 0 }, { "hot.elements", 40 } },
				"script_fix", Strength::STRONG, "algorithm caching typing" },
		{ "native_cpp", "foragers.live", { { "hot.calls", 1 }, { "hot.unchanged", 0 }, { "hot.elements", 2000 } },
				"native_cpp", Strength::STRONG, "" },
		{ "engine_bound", "bodies.sync", { { "hot.calls", 1 }, { "hot.elements", 256 } }, "none",
				Strength::NOT_WORTH_IT, "" },
	};
	for (const SceneCase &it : cases) {
		CAPTURE(it.name);
		const Marks marks = scene(it.name, it.scope).marks;
		std::vector<double> values = values_of(
				rules, { { "hot.ms", 6.0 }, { "hot.share_of_process", 80.0 }, { "budget.process_ms", 4.0 } }, &marks);
		for (const auto &[id, value] : it.figures) {
			values[*rules.metrics().find(id)] = value;
		}
		const Verdict verdict = rules.judge(values, context_of());
		CHECK(target_of(rules, verdict) == it.target);
		CHECK(verdict.strength == it.strength);
		CHECK(steps_of(rules, verdict) == it.steps);
		CHECK_FALSE(verdict.why.empty());
		CHECK_FALSE(verdict.gain.empty());
		// Each port that is not the one advised says why.
		const bool port = verdict.recommended.has_value() && is_port(rules.rules()[*verdict.recommended].target);
		CHECK(verdict.lost.size() == (port ? 4 : 5));
		for (const LostPort &lost : verdict.lost) {
			const std::string reason = lost.reason.english();
			CAPTURE(reason);
			CHECK_FALSE(reason.empty());
			CHECK(reason.find('{') == std::string::npos);
			CHECK(reason.find("not measured") == std::string::npos);
		}
	}
}

TEST_CASE("a port that rests on a proof is advised only with it, and before C++") {
	RewriteRules rules = core_rules();
	const auto judge = [&rules](Figures proofs, double elements, TypeGap types = TypeGap::NONE) {
		const Marks marks = scene("native_cpp", "foragers.live").marks;
		std::vector<double> values = values_of(rules, proofs, &marks);
		for (const auto &[id, value] : { std::pair("hot.ms", 6.0), std::pair("budget.process_ms", 4.0),
					 std::pair("hot.elements", elements), std::pair("hot.scaling", 1.0) }) {
			values[*rules.metrics().find(id)] = value;
		}
		VerdictContext context = context_of();
		context.types = types;
		return rules.judge(values, context);
	};
	const Figures vertex{ { "proof.worker", 1 }, { "proof.compute", 1 }, { "proof.vertex", 1 } };
	CHECK(target_of(rules, judge(vertex, 9000)) == "vertex_shader");
	CHECK(target_of(rules, judge({ { "proof.worker", 1 }, { "proof.compute", 1 } }, 9000)) == "compute_shader");
	CHECK(target_of(rules, judge({ { "proof.worker", 1 }, { "proof.compute", 1 } }, 2000)) == "worker_thread");
	CHECK(target_of(rules, judge({ { "proof.fragment", 1 } }, 9000)) == "fragment_shader");
	// Too few elements to pay, and no proof.
	CHECK(target_of(rules, judge(vertex, 10)) == "native_cpp");
	CHECK(target_of(rules, judge({}, 9000)) == "native_cpp");
	// No gain is measured, so none of them is strong.
	CHECK(judge(vertex, 9000).strength == Strength::MAYBE);
	CHECK(lost_reason(rules, judge(vertex, 9000), Target::NATIVE_CPP) == "It fits, but ranks after A vertex shader.");
	CHECK(lost_reason(rules, judge({}, 9000), Target::WORKER_THREAD).starts_with("Nothing proves that its turns"));
	CHECK(lost_reason(rules, judge({}, 9000, TypeGap::NOT_ASKED), Target::WORKER_THREAD).starts_with("Not proven: the types"));
}

TEST_CASE("a missing proof is no gap in the measurement, but missing types are one") {
	RewriteRules rules;
	RewriteRuleSpec spec = rule_of("PROOF", Target::WORKER_THREAD, "0.5");
	spec.when = "proof.worker >= 1";
	const std::vector<RewriteRuleSpec> specs{ spec };
	rules.load(specs, {});
	REQUIRE(rules.problems().empty());
	const std::vector<double> values = values_of(rules, { { "hot.ms", 6.0 }, { "static.unread_calls", 0 } });
	CHECK(rules.judge(values, context_of()).strength == Strength::NOT_WORTH_IT);
	VerdictContext context = context_of();
	for (const TypeGap gap : { TypeGap::NOT_ASKED, TypeGap::NOT_ANSWERED, TypeGap::NOT_TYPED }) {
		context.types = gap;
		const Verdict verdict = rules.judge(values, context);
		CHECK(verdict.strength == Strength::NOT_KNOWN);
		CHECK(verdict.why.english().find(type_gap_text(gap)) != std::string::npos);
	}
	CHECK(type_gap_text(TypeGap::NOT_ASKED).find("gubbins/advisor/read_types") != std::string_view::npos);
}

TEST_CASE("the core pack says what ruled C++ out") {
	RewriteRules rules = core_rules();
	const auto judge = [&rules](const std::string &name, std::string_view scope, Figures figures) {
		const Marks marks = scene(name, scope).marks;
		return rules.judge(values_of(rules, figures, &marks), context_of());
	};
	const Verdict less = judge("do_less_work", "props.turn", { { "hot.ms", 6 }, { "hot.unseen", 90 } });
	CHECK(lost_reason(rules, less, Target::NATIVE_CPP) ==
			"90.0 % of its calls that name an object are for one out of sight. Skip those calls first, then measure "
			"again.");
	const Verdict script = judge("script_fix", "units.nearest", { { "hot.ms", 6 }, { "hot.elements", 40 } });
	CHECK(lost_reason(rules, script, Target::NATIVE_CPP) ==
			"Nothing that was read calls for it, but the hot path calls code that was not read.");
	const Verdict engine = judge("engine_bound", "bodies.sync", { { "hot.ms", 6 }, { "hot.elements", 256 } });
	CHECK(engine.why.english() ==
			"75.0 % of its operations are engine calls, which take the same time from any language. "
			"Where the engine takes a whole array in one call, use that call instead: this was not checked.");
	CHECK(lost_reason(rules, engine, Target::NATIVE_CPP) == engine.why.english());

	// A path that costs a twentieth of its budget is not worth a port, whatever its shape. What the port is advised for
	// says how far its share can be trusted.
	const Verdict small = judge("native_cpp", "foragers.live",
			{ { "hot.ms", 0.2 }, { "hot.elements", 2000 }, { "budget.process_ms", 4 } });
	CHECK(target_of(rules, small) == "none");
	CHECK(lost_reason(rules, small, Target::NATIVE_CPP) == "It takes only 0.20 ms a frame, so a rewrite would not show.");
	const Verdict native = judge("native_cpp", "foragers.live", { { "hot.ms", 6 }, { "hot.elements", 2000 } });
	CHECK(target_of(rules, native) == "native_cpp");
	// The port that is advised lost to nothing; each of the other four says why it did.
	CHECK(lost_reason(rules, native, Target::NATIVE_CPP).empty());
	CHECK(native.lost.size() == 4);
}

TEST_CASE("with nothing measured no rule holds") {
	RewriteRules rules = core_rules();
	const Verdict verdict = rules.judge(rules.metrics().unmeasured(), context_of());
	CHECK_FALSE(verdict.recommended.has_value());
	CHECK(verdict.strength == Strength::NOT_KNOWN);
	CHECK(std::isnan(verdict.confidence));
	CHECK(verdict.steps.empty());
	CHECK(verdict.lost.size() == 5);
	CHECK(lost_reason(rules, verdict, Target::NATIVE_CPP) == "Not judged: a figure that it needs is not measured.");
}

TEST_CASE("nothing is called not worth it that was not read, or not measured") {
	RewriteRules rules = core_rules();
	VerdictContext context = context_of();
	context.hot_path = "ants.live";
	// Its figures alone, with no source.
	const Verdict no_source = rules.judge(
			values_of(rules, { { "hot.ms", 6 }, { "hot.calls", 1 }, { "hot.elements", 10 }, { "hot.unseen", 0 },
									 { "hot.unchanged", 0 }, { "hot.scaling", 1 }, { "budget.process_ms", 4 } }),
			context);
	CHECK_FALSE(no_source.recommended.has_value());
	CHECK(no_source.strength == Strength::NOT_KNOWN);
	CHECK(no_source.why.english() == "The source of ants.live was not read, so nothing shows what takes its time.");

	// A lean script: not worth it only once all that a rule needs is measured, and shows nothing.
	const Marks lean = StaticRead::of("func f(ant: float) -> void:\n\tstr(ant)\n").marks({ 1, 2 });
	const Verdict partly = rules.judge(values_of(rules, { { "hot.ms", 6 }, { "hot.calls", 1 } }, &lean), context);
	CHECK(partly.strength == Strength::NOT_KNOWN);
	// Each thing to note is named once, and what one call without a loop works on is no gap.
	CHECK(partly.why.english() ==
			"Nothing that was measured calls for a change, but not all of it is known. No call notes its result. Give it to "
			"GubbinsScope.end_with, to see whether it changes. No call names the object that it works for. Name it with "
			"GubbinsScope.begin_for, to see whether it is out of sight.");
	VerdictContext noted = context;
	noted.notes = { true, false, true };
	const Verdict unjudgeable = rules.judge(values_of(rules, { { "hot.ms", 6 }, { "hot.calls", 1 } }, &lean), noted);
	CHECK(unjudgeable.strength == Strength::NOT_WORTH_IT);
	CHECK(unjudgeable.why.english().find("None of the objects that its calls name could be judged") != std::string::npos);
	CHECK(unjudgeable.why.english().find("begin_for") == std::string::npos);
	const Verdict whole = rules.judge(
			values_of(rules, { { "hot.ms", 6 }, { "hot.calls", 1 }, { "hot.elements", 10 }, { "hot.unseen", 0 },
									 { "hot.unchanged", 0 }, { "hot.scaling", 1 } },
					&lean),
			context);
	CHECK_FALSE(whole.recommended.has_value());
	CHECK(whole.strength == Strength::NOT_WORTH_IT);
	CHECK(lost_reason(rules, whole, Target::NATIVE_CPP).starts_with("Too little of it"));
}

TEST_CASE("a lean path whose elements do not vary is not worth a change, and its growth is said to be not known") {
	RewriteRules rules = core_rules();
	const Marks loop = StaticRead::of("func f(ants: Array[int]) -> void:\n\tfor ant in ants:\n\t\tstr(ant)\n").marks({ 1, 3 });
	VerdictContext context = context_of();
	context.notes = { true, true, true };
	std::vector<double> values = values_of(
			rules, { { "hot.ms", 6 }, { "hot.calls", 1 }, { "hot.unseen", 0 }, { "hot.unchanged", 0 }, { "hot.elements", 400 } },
			&loop);
	const Verdict steady = rules.judge(values, context);
	CHECK(steady.strength == Strength::NOT_WORTH_IT);
	CHECK(steady.why.english().find("How its time grows with its elements is not known") != std::string::npos);
	CHECK(steady.why.english().find("GubbinsScope") == std::string::npos);
	// Without their number a loop is not known, and the text says whether the script gives it.
	values[HotPathMetrics::slot_of(HotFigure::ELEMENTS)] = std::numeric_limits<double>::quiet_NaN();
	const Verdict given = rules.judge(values, context);
	CHECK(given.strength == Strength::NOT_KNOWN);
	CHECK(given.why.english().find("no call that was measured did so") != std::string::npos);
	context.notes.elements = false;
	const Verdict missing = rules.judge(values, context);
	CHECK(missing.strength == Strength::NOT_KNOWN);
	CHECK(missing.why.english().find("Give their number to GubbinsScope.elements") != std::string::npos);
	// A function that calls itself is a loop too, and may work on any number.
	const Marks splits = StaticRead::of("func split(depth: int) -> void:\n\tstr(depth)\n\tsplit(depth - 1)\n").marks({ 1, 3 });
	REQUIRE(splits[Mark::LOOPS] == 0);
	const Verdict again = rules.judge(
			values_of(rules, { { "hot.ms", 6 }, { "hot.calls", 1 }, { "hot.unseen", 0 }, { "hot.unchanged", 0 } }, &splits),
			context);
	CHECK(again.strength == Strength::NOT_KNOWN);
	CHECK(again.why.english().find("GubbinsScope.elements") != std::string::npos);
	// A figure that no note gives is named.
	values = values_of(rules, { { "hot.ms", 6 }, { "hot.calls", 1 }, { "hot.elements", 400 } }, &loop);
	std::vector<RewriteRuleSpec> own{ rule_of("SHARE", Target::DO_LESS_WORK, "0.9") };
	own[0].when = "hot.share_of_process > 50";
	rules.load(own, {});
	const Verdict share = rules.judge(values, context);
	CHECK(share.strength == Strength::NOT_KNOWN);
	CHECK(share.why.english().find("Not measured: hot.share_of_process.") != std::string::npos);
}

TEST_CASE("calls that may be the engine's are neither stated as such nor taken for none") {
	RewriteRules rules = core_rules();
	const auto judge = [&rules](std::string_view type, std::string_view body) {
		const std::string source = "func f(ants: Array" + std::string(type) + ", sums: PackedFloat32Array) -> void:\n" +
				"\tfor ant in ants:\n" + std::string(body);
		const Marks marks = StaticRead::of(source).marks({ 1, 20 });
		return rules.judge(values_of(rules,
								   { { "hot.ms", 6 }, { "hot.calls", 1 }, { "hot.elements", 20000 },
										   { "budget.process_ms", 4 } },
								   &marks),
				context_of());
	};
	const std::string_view calls = "\t\tant.update(1)\n\t\tant.reset()\n\t\tsums[0] += 1.0 * 2.0\n";
	CHECK(steps_of(rules, judge("", calls)).find("fewer_engine_calls") == std::string::npos);
	const std::string_view nodes = "\t\tant.show()\n\t\tant.queue_redraw()\n\t\tsums[0] += 1.0 * 2.0\n";
	const Verdict known = judge("[Node2D]", nodes);
	CHECK(steps_of(rules, known).find("fewer_engine_calls") != std::string::npos);
	CHECK(std::any_of(known.steps.begin(), known.steps.end(), [](const AdvisedStep &step) {
		return step.why.english().starts_with("It calls the engine at 2 places in its loops.");
	}));
}

TEST_CASE("a path that calls code not read is not known, and says where to put a scope") {
	RewriteRules rules = core_rules();
	VerdictContext context = context_of();
	context.hot_path = "enemies.think";
	context.unread = "enemy.think (line 12)";
	const Marks marks = StaticRead::of("func f(enemies: Array[Node2D], delta):\n"
									   "\tfor enemy in enemies:\n"
									   "\t\tenemy.think(delta)\n"
									   "\t\tenemy.show()\n"
									   "\t\tenemy.queue_redraw()\n"
									   "\t\tenemy.hide()\n")
								.marks({ 1, 6 });
	CHECK(marks[Mark::ENGINE_CALL_SHARE] == doctest::Approx(75.0));
	std::vector<double> values = values_of(rules, { { "hot.ms", 6 }, { "hot.calls", 1 } }, &marks);
	// Nothing but the calls: the untyped loop and its engine calls have steps of their own.
	values[HotPathMetrics::slot_of(Mark::UNTYPED_IN_LOOP)] = 0;
	values[HotPathMetrics::slot_of(Mark::ENGINE_CALLS_IN_LOOP)] = 1;
	const Verdict unread = rules.judge(values, context);
	CHECK_FALSE(unread.recommended.has_value());
	CHECK(unread.strength == Strength::NOT_KNOWN);
	CHECK(unread.why.english() == "The time of enemies.think may be in code that was not read: enemy.think (line 12). "
								  "Put a cost scope in that code, then measure again.");
	CHECK(lost_reason(rules, unread, Target::NATIVE_CPP).find("engine calls") == std::string::npos);
	// What was not read may well be arithmetic.
	CHECK(lost_reason(rules, unread, Target::NATIVE_CPP) ==
			"Nothing that was read calls for it, but the hot path calls code that was not read.");

	// The same calls of the engine with nothing unread are the engine's own time.
	values[HotPathMetrics::slot_of(Mark::UNREAD_CALLS)] = 0;
	const Verdict read = rules.judge(values, context);
	CHECK(read.strength == Strength::NOT_WORTH_IT);
	CHECK(read.why.english().find("are engine calls") != std::string::npos);
}

TEST_CASE("a loop of methods that only share the engine's names is never the engine's own time") {
	RewriteRules rules = core_rules();
	VerdictContext context = context_of();
	const auto strength = [&rules, &context](std::string_view type) {
		const StaticRead read = StaticRead::of("func f(enemies" + std::string(type) +
				", delta):\n\tfor enemy in enemies:\n\t\tenemy.update(delta)\n");
		const LineRange lines{ 1, 3 };
		const std::string unread = unread_text(read.unread_calls(lines));
		context.unread = unread;
		const Marks marks = read.marks(lines);
		std::vector<double> values = values_of(rules, { { "hot.ms", 6 }, { "hot.calls", 1 } }, &marks);
		// The missing type has a step of its own.
		values[HotPathMetrics::slot_of(Mark::UNTYPED_IN_LOOP)] = 0;
		const Verdict verdict = rules.judge(values, context);
		CHECK_FALSE(verdict.recommended.has_value());
		CHECK((verdict.why.english().find("enemy.update (line 3)") != std::string::npos) ==
				(verdict.strength == Strength::NOT_KNOWN));
		return verdict.strength;
	};
	CHECK(strength("") == Strength::NOT_KNOWN);
	CHECK(strength(": Array[Enemy]") == Strength::NOT_KNOWN);
	CHECK(strength(": Array[ImageTexture]") == Strength::NOT_WORTH_IT);
}

TEST_CASE("no text that advises states a figure that nothing measured") {
	RewriteRules rules = core_rules();
	const std::vector<std::pair<std::string, std::string>> scenes{ { "do_less_work", "props.turn" },
		{ "script_fix", "units.nearest" }, { "native_cpp", "foragers.live" } };
	for (const std::pair<std::string, std::string> &it : scenes) {
		CAPTURE(it.first);
		const Marks marks = scene(it.first, it.second).marks;
		for (std::uint32_t missing = 0; missing <= HOT_FIGURE_COUNT; ++missing) {
			CAPTURE(missing);
			std::vector<double> values = values_of(rules,
					{ { "hot.ms", 6 }, { "hot.calls", 1 }, { "hot.elements", 65536 }, { "hot.unseen", 0 },
							{ "hot.unchanged", 30 }, { "hot.scaling", 2 }, { "hot.share_of_process", 80 } },
					&marks);
			if (missing < HOT_FIGURE_COUNT) {
				values[missing] = std::numeric_limits<double>::quiet_NaN();
			}
			const Verdict verdict = rules.judge(values, context_of());
			// Where nothing is advised, the text names what to measure.
			if (verdict.recommended.has_value()) {
				CHECK(verdict.why.english().find("not measured") == std::string::npos);
			}
			for (const AdvisedStep &step : verdict.steps) {
				CHECK(step.why.english().find("not measured") == std::string::npos);
			}
		}
	}
	// A pack's rule that would state one is not judged.
	RewriteRuleSpec native = rule_of("CPP", Target::NATIVE_CPP, "0.9");
	native.why = "It grows by {hot.scaling}";
	const std::vector<RewriteRuleSpec> specs{ native };
	rules.load(specs, {});
	const Verdict unstated = rules.judge(values_of(rules, { { "hot.ms", 6 } }), {});
	CHECK_FALSE(unstated.recommended.has_value());
	CHECK(lost_reason(rules, unstated, Target::NATIVE_CPP) == "Not judged: a figure that it needs is not measured.");
	const Verdict stated = rules.judge(values_of(rules, { { "hot.ms", 6 }, { "hot.scaling", 2 } }), {});
	CHECK(target_of(rules, stated) == "native_cpp");
}

TEST_CASE("no port of the core pack is advised where the calibration found it no faster") {
	RewriteRules rules = core_rules();
	std::vector<CalibrationEntry> entries{ { "arithmetic_loop", Target::NATIVE_CPP, "linux", 1.2, 3, "4.8", "2026-12-21",
			"how" } };
	VerdictContext context = context_of();
	context.platform = "linux";
	const auto judge = [&rules, &context]() {
		const Marks marks = scene("native_cpp", "foragers.live").marks;
		return rules.judge(
				values_of(rules, { { "hot.ms", 6 }, { "hot.calls", 1 }, { "hot.elements", 2000 } }, &marks), context);
	};
	CHECK(target_of(rules, judge()) == "native_cpp");
	context.calibration = entries;
	const Verdict slow = judge();
	CHECK_FALSE(slow.recommended.has_value());
	CHECK(lost_reason(rules, slow, Target::NATIVE_CPP).find("only 1.2 times as fast") != std::string::npos);
	// Nor is a loss written as a gain where a rule of a pack has no such blocker.
	entries[0].low = 0.5;
	CHECK(gain_of(6, "arithmetic_loop", &entries[0]).english() ==
			"It may be slower: the calibration of arithmetic_loop ran 0.5 to 3.0 times as fast.");
}

TEST_CASE("the port of the most confidence is advised, and a step only where none stands") {
	RewriteRules rules;
	const std::vector<RewriteRuleSpec> specs{ rule_of("LITTLE", Target::NATIVE_CPP, "0.5"),
		rule_of("CPP", Target::NATIVE_CPP, "0.6"), rule_of("TYPING", Target::SCRIPT_FIX, "0.95"),
		rule_of("CACHE", Target::DO_LESS_WORK, "0.45") };
	rules.load(specs, {});
	REQUIRE(rules.problems().empty());
	const std::vector<double> values = values_of(rules, { { "hot.ms", 2 } });
	const Verdict verdict = rules.judge(values, {});
	CHECK(target_of(rules, verdict) == "native_cpp");
	CHECK(verdict.confidence == doctest::Approx(0.6));
	CHECK(verdict.strength == Strength::MAYBE);
	CHECK(verdict.why.english() == "CPP takes 2.00 ms");
	// Do less work comes first, though its rule is the last.
	CHECK(steps_of(rules, verdict) == "cache typing");
	CHECK(lost_reason(rules, verdict, Target::NATIVE_CPP) == "It fits, but ranks after The title of CPP.");

	VerdictContext context;
	context.thresholds = { 0.6, 0.55 };
	const Verdict stricter = rules.judge(values, context);
	CHECK(stricter.strength == Strength::STRONG);
	CHECK(steps_of(rules, stricter) == "typing");
	CHECK(lost_reason(rules, stricter, Target::NATIVE_CPP) == "The evidence for it is weak (confidence 50 %).");
	context.thresholds = { 0.9, 0.7 };
	CHECK(target_of(rules, rules.judge(values, context)) == "script_fix");
}

TEST_CASE("a blocked port never wins, and says its first blocker's reason") {
	RewriteRules rules;
	RewriteRuleSpec blocked_one = rule_of("BLOCKED", Target::NATIVE_CPP, "0.9", true);
	blocked_one.blockers.push_back({ "hot.calls > 2", "the second blocker", false });
	const std::vector<RewriteRuleSpec> specs{ blocked_one, rule_of("CPP", Target::NATIVE_CPP, "0.5") };
	rules.load(specs, {});
	const Verdict blocked = rules.judge(values_of(rules, { { "hot.ms", 2 }, { "hot.calls", 3 } }), {});
	REQUIRE(blocked.recommended.has_value());
	CHECK(rules.rules()[*blocked.recommended].id == "CPP");
	CHECK(lost_reason(rules, blocked, Target::NATIVE_CPP) == "blocked at 3.0 calls");
	// A blocker over a figure that is not measured blocks nothing.
	const Verdict unmeasured = rules.judge(values_of(rules, { { "hot.ms", 2 } }), {});
	REQUIRE(unmeasured.recommended.has_value());
	CHECK(rules.rules()[*unmeasured.recommended].id == "BLOCKED");
}

TEST_CASE("a path that is the engine's own time is not worth a port, and says so") {
	RewriteRules rules;
	RewriteRuleSpec native = rule_of("CPP", Target::NATIVE_CPP, "0.9");
	native.blockers.push_back({ "static.engine_call_share >= 60", "the engine's own time", true });
	const std::vector<RewriteRuleSpec> specs{ native };
	rules.load(specs, {});
	const Verdict verdict = rules.judge(values_of(rules, { { "hot.ms", 2 }, { "static.engine_call_share", 75 } }), {});
	CHECK_FALSE(verdict.recommended.has_value());
	CHECK(verdict.strength == Strength::NOT_WORTH_IT);
	CHECK(verdict.why.english() == "the engine's own time");
	CHECK(verdict.gain.english() == "None: no rewrite is advised.");
}

TEST_CASE("a gain is a number only where a calibration fits") {
	RewriteRules rules;
	RewriteRuleSpec native = rule_of("CPP", Target::NATIVE_CPP, "0.9");
	native.gain_shape = "arithmetic_loop";
	native.blockers.push_back({ "calibration.ratio < 1.5", "only {calibration.ratio} times", false });
	const std::vector<RewriteRuleSpec> specs{ native };
	rules.load(specs, {});
	REQUIRE(rules.problems().empty());
	const std::vector<double> values = values_of(rules, { { "hot.ms", 10 } });

	// The calibration ships empty.
	const Verdict empty = rules.judge(values, {});
	CHECK(empty.gain.english() == "Not yet measured: the calibration pairs are not timed on this platform.");
	CHECK_FALSE(has_digit(empty.gain.english()));
	CHECK(empty.calibration == nullptr);
	CHECK(target_of(rules, empty) == "native_cpp");

	std::vector<CalibrationEntry> entries{ { "arithmetic_loop", Target::NATIVE_CPP, "linux", 5, 10, "4.8",
			"2026-12-21", "median of 9" } };
	VerdictContext context;
	context.calibration = entries;
	context.platform = "windows";
	CHECK(rules.judge(values, context).calibration == nullptr);
	context.platform = "linux";
	const Verdict fitted = rules.judge(values, context);
	CHECK(fitted.calibration == &entries[0]);
	CHECK(fitted.gain.english() == "8.00 ms to 9.00 ms a frame, by the calibration of arithmetic_loop.");
	CHECK(rules.judge(rules.metrics().unmeasured(), context).gain.english() == "None: no rewrite is advised.");

	// A small ratio is a blocker's to read, and its reason names it.
	entries[0].low = 1.2;
	const Verdict little = rules.judge(values, context);
	CHECK_FALSE(little.recommended.has_value());
	CHECK(lost_reason(rules, little, Target::NATIVE_CPP) == "only 1.2 times");

	CHECK_FALSE(has_digit(gain_of(10, "arithmetic_loop", nullptr).english()));
	CHECK_FALSE(has_digit(gain_of(10, "", nullptr).english()));
	CHECK_FALSE(has_digit(gain_of(std::numeric_limits<double>::quiet_NaN(), "arithmetic_loop", &entries[0]).english()));
}

TEST_CASE("a calibration entry that is not whole never fits") {
	const CalibrationEntry whole{ "arithmetic_loop", Target::NATIVE_CPP, "linux", 5, 10, "4.8", "2026-12-21", "how" };
	CHECK_FALSE(calibration_problem(whole).has_value());
	const auto refused = [&whole](void (*spoil)(CalibrationEntry &)) {
		CalibrationEntry entry = whole;
		spoil(entry);
		const std::vector<CalibrationEntry> entries{ entry };
		return calibration_problem(entry).has_value() &&
				calibration_for(entries, "arithmetic_loop", entry.target, "linux") == nullptr;
	};
	CHECK(refused([](CalibrationEntry &entry) { entry.shape.clear(); }));
	CHECK(refused([](CalibrationEntry &entry) { entry.target = Target::SCRIPT_FIX; }));
	CHECK(refused([](CalibrationEntry &entry) { entry.platform.clear(); }));
	CHECK(refused([](CalibrationEntry &entry) { entry.low = 0; }));
	CHECK(refused([](CalibrationEntry &entry) { entry.high = 4; }));
	CHECK(refused([](CalibrationEntry &entry) { entry.high = std::numeric_limits<double>::quiet_NaN(); }));
	CHECK(refused([](CalibrationEntry &entry) { entry.engine.clear(); }));
	CHECK(refused([](CalibrationEntry &entry) { entry.measured_on.clear(); }));
	CHECK(refused([](CalibrationEntry &entry) { entry.method.clear(); }));
}

TEST_CASE("a faulty rule is left out alone, its fault named by its field") {
	RewriteRules rules;
	RewriteRuleSpec metric = rule_of("METRIC", Target::NATIVE_CPP, "0.9");
	metric.when = "hot.ms > hot.nope";
	RewriteRuleSpec timed = rule_of("TIMED", Target::NATIVE_CPP, "0.9");
	timed.when = "hot.ms > 1 for 2s";
	RewriteRuleSpec text = rule_of("TEXT", Target::NATIVE_CPP, "0.9");
	text.why = "It takes {hot.nope}";
	RewriteRuleSpec step = rule_of("STEP", Target::NATIVE_CPP, "0.9");
	step.step = Step::TYPING;
	RewriteRuleSpec blocker = rule_of("BLOCKER", Target::NATIVE_CPP, "0.9");
	blocker.blockers.push_back({ "hot.ms > 1", "", false });
	const std::vector<RewriteRuleSpec> specs{ metric, timed, text, step, blocker,
		rule_of("GOOD", Target::NATIVE_CPP, "0.9") };
	rules.load(specs, {});
	REQUIRE(rules.problems().size() == 5);
	CHECK(rules.problems()[0].message() == "METRIC: when, column 10: unknown metric 'hot.nope'");
	CHECK(rules.problems()[1].field == "when");
	CHECK(rules.problems()[2].message() == "TEXT: why: unknown metric 'hot.nope'");
	CHECK(rules.problems()[3].message() == "STEP: step: 'typing' is not a step of native_cpp");
	CHECK(rules.problems()[4].message() == "BLOCKER: blockers: a blocker needs a reason");
	REQUIRE(rules.rules().size() == 1);
	CHECK(rules.rules()[0].id == "GOOD");
}

TEST_CASE("a later rule of an id takes its place, and an override turns a rule off or on") {
	RewriteRules rules;
	RewriteRuleSpec off = rule_of("OFF", Target::NATIVE_CPP, "0.9");
	off.enabled = false;
	const std::vector<RewriteRuleSpec> specs{ rule_of("FIRST", Target::NATIVE_CPP, "0.9"),
		rule_of("SECOND", Target::NATIVE_CPP, "0.9"), off, rule_of("FIRST", Target::SCRIPT_FIX, "0.8") };
	rules.load(specs, {});
	REQUIRE(rules.rules().size() == 2);
	CHECK(rules.rules()[0].id == "FIRST");
	CHECK(rules.rules()[0].target == Target::SCRIPT_FIX);
	CHECK(rules.skipped() == std::vector<std::string>{ "OFF" });

	const RuleOverrides overrides{ { "FIRST", *RuleOverride::parse("off") }, { "OFF", *RuleOverride::parse("on") },
		{ "SECOND", *RuleOverride::parse("critical") }, { "NONE", *RuleOverride::parse("off") } };
	rules.load(specs, overrides);
	REQUIRE(rules.rules().size() == 2);
	CHECK(rules.rules()[0].id == "SECOND");
	CHECK(rules.rules()[1].id == "OFF");
	CHECK(rules.skipped() == std::vector<std::string>{ "FIRST" });
	REQUIRE(rules.problems().size() == 2);
	CHECK(rules.problems()[0].message() == "SECOND: override: a rewrite rule has no severity: use off or on");
	CHECK(rules.problems()[1].message() == "NONE: override: the override names no rewrite rule");
}

TEST_CASE("the metrics are one vocabulary, a budget given its slot as a rule names it") {
	HotPathMetrics metrics;
	for (std::uint32_t slot = 0; slot < metrics.slot_count(); ++slot) {
		CHECK(metrics.resolve(metrics.name_of(slot)) == slot);
	}
	CHECK_FALSE(metrics.find("budget.process_ms").has_value());
	const std::optional<std::uint32_t> budget = metrics.resolve("budget.process_ms");
	REQUIRE(budget.has_value());
	CHECK(metrics.resolve("budget.process_ms") == budget);
	CHECK(metrics.find("budget.process_ms") == budget);
	CHECK(metrics.name_of(*budget) == "budget.process_ms");
	CHECK(metrics.unmeasured().size() == metrics.slot_count());
	for (const std::string_view unknown : { "hot.", "hot.nope", "static.nope", "budget.", "process.mean", "" }) {
		CHECK_FALSE(metrics.resolve(unknown).has_value());
	}
	CHECK(metric_text("hot.elements", 65536) == "65,536");
	CHECK(metric_text("static.engine_call_share", 75) == "75.0 %");
	CHECK(metric_text("hot.ms", std::numeric_limits<double>::quiet_NaN()).empty());
}

TEST_CASE("a sentence fills every mention of each placeholder that has a value") {
	const Sentence sentence{ "{b} after {a}, {b} and {c}", { { "a", "one" }, { "b", "two" } } };
	CHECK(sentence.english() == "two after one, two and {c}");
	CHECK(placeholders_of("{a} b {} {{c} {d") == std::vector<std::string_view>{ "a", "c" });
	CHECK(placeholders_of("none").empty());
}
