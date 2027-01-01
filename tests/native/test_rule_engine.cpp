// Pins the rules engine and what it is built from: the sustain window that raises and resolves a finding, the ranking
// by cost, the overrides by id, the filters by renderer, platform and engine version, and the faults it reports at
// load. The regressions each catches: a finding raised by one spike, or before its `for` clause has passed; one that
// resolves the moment its trigger lapses once; evidence captured at the wrong time; a ranking by severity or load order
// instead of cost, or with an unmeasured cost first; an override that does not turn a rule off or on or change its
// severity, or one naming no rule that passes in silence; a rule loaded on a renderer, platform or engine it does not
// target; a faulty rule that loads anyway, or whose fault does not name the rule, the field and the column; a second
// rule of the same id that does not replace the first, or that leaves the first's load fault reported; and a reload
// that raises again what already stands; and, for a rule whose guidance gives a verify clause, a finding verified before
// it resolved, or before the clause has held for its own `for` (or, without one, the rule's), or verified after the rule
// was raised again; a verify clause that is evaluated only while it is watched (so its slope has no window), a faulty
// clause that fails the rule or is not reported under its guidance's id and column, or is reported once a rule that
// shares it; and a reload that forgets a watch.
#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include "modules/diagnose/logic/judged_time.h"
#include "modules/diagnose/logic/rule_engine.h"
#include "scripted_metrics.h"

using gubbins::diagnose::EngineVersion;
using gubbins::diagnose::Environment;
using gubbins::trigger::FindingChange;
using gubbins::diagnose::JudgedTime;
using gubbins::diagnose::RuleEngine;
using gubbins::diagnose::RuleEvent;
using gubbins::diagnose::RuleNeeds;
using gubbins::diagnose::RuleOverride;
using gubbins::diagnose::RuleOverrides;
using gubbins::diagnose::RuleSpec;
using gubbins::diagnose::Severity;
using gubbins::diagnose::SkippedRule;
using gubbins::trigger::Sustain;
using gubbins::test::ScriptedMetrics;

namespace {

constexpr std::int64_t SECOND = 1'000'000;

Environment desktop() {
	Environment environment;
	environment.renderer = "forward_plus";
	environment.features = { "windows", "pc", "x86_64" };
	environment.engine = EngineVersion{ 4, 8, 0 };
	return environment;
}

ScriptedMetrics metrics() {
	return ScriptedMetrics{ "gpu", "process.mean", "budget.gpu_ms", "budget.process_ms", "draw_calls" };
}

RuleSpec spec(std::string id, std::string trigger, std::string cost = "") {
	RuleSpec made;
	made.id = std::move(id);
	made.trigger = std::move(trigger);
	made.cost = std::move(cost);
	return made;
}

/// Evaluates `engine` over the window that ends at `second` seconds and answers the changes as (rule id, change).
std::vector<std::pair<std::string, FindingChange>> at_second(RuleEngine &engine, ScriptedMetrics &scripted,
		std::int64_t second) {
	std::vector<std::pair<std::string, FindingChange>> changes;
	for (const RuleEvent &event : engine.evaluate(scripted.values(), (second - 1) * SECOND, second * SECOND)) {
		changes.emplace_back(engine.rule(event.rule).id, event.change);
	}
	return changes;
}

} // namespace

TEST_CASE("a sustain window raises after it has held that long and resolves after it has lapsed that long") {
	Sustain sustain;
	const std::int64_t two_seconds = 2 * SECOND;
	CHECK(sustain.update(true, 0, SECOND, two_seconds) == FindingChange::NONE);
	CHECK(sustain.update(true, SECOND, 2 * SECOND, two_seconds) == FindingChange::RAISED);
	CHECK(sustain.raised());
	CHECK(sustain.raised_at_usec() == 2 * SECOND);
	// One window that lapses does not resolve it, and the next that holds ends the lapse.
	CHECK(sustain.update(false, 2 * SECOND, 3 * SECOND, two_seconds) == FindingChange::NONE);
	CHECK(sustain.update(true, 3 * SECOND, 4 * SECOND, two_seconds) == FindingChange::NONE);
	CHECK(sustain.update(false, 4 * SECOND, 5 * SECOND, two_seconds) == FindingChange::NONE);
	CHECK(sustain.update(false, 5 * SECOND, 6 * SECOND, two_seconds) == FindingChange::RESOLVED);
	CHECK_FALSE(sustain.raised());
	// One spike does not raise it again.
	CHECK(sustain.update(true, 6 * SECOND, 7 * SECOND, two_seconds) == FindingChange::NONE);
	CHECK(sustain.update(false, 7 * SECOND, 8 * SECOND, two_seconds) == FindingChange::NONE);
	CHECK(sustain.update(true, 8 * SECOND, 9 * SECOND, two_seconds) == FindingChange::NONE);
	// No sustain: the first window that holds raises, the first that lapses resolves.
	Sustain at_once;
	CHECK(at_once.update(true, 0, SECOND, 0) == FindingChange::RAISED);
	CHECK(at_once.update(false, SECOND, 2 * SECOND, 0) == FindingChange::RESOLVED);
}

TEST_CASE("evidence can be an expression, and a slope in it has its history when the finding is raised") {
	ScriptedMetrics scripted = metrics();
	RuleSpec leak = spec("LEAK-001", "draw_calls > 100 for 1s", "0");
	leak.evidence = { "draw_calls", "slope(draw_calls, 2s)" };
	RuleEngine engine;
	engine.load(std::span(&leak, 1), {}, desktop(), scripted, SECOND);
	REQUIRE(engine.problems().empty());
	for (int second = 1; second <= 3; ++second) {
		scripted.set("draw_calls", 30.0 * second);
		CHECK(at_second(engine, scripted, second).empty());
	}
	scripted.set("draw_calls", 120.0);
	REQUIRE(at_second(engine, scripted, 4).size() == 1);
	REQUIRE(engine.rule(0).evidence_values.size() == 2);
	CHECK(engine.rule(0).evidence_values[0] == 120.0);
	CHECK(engine.rule(0).evidence_values[1] == doctest::Approx(30.0));
}

TEST_CASE("a rule raises, holds and resolves its finding through its for clause, capturing its evidence once") {
	ScriptedMetrics scripted = metrics();
	RuleSpec gpu = spec("GPU-001", "gpu > budget.gpu_ms for 2s", "gpu - budget.gpu_ms");
	gpu.evidence = { "gpu", "draw_calls" };
	RuleEngine engine;
	engine.load(std::span(&gpu, 1), {}, desktop(), scripted, SECOND);
	REQUIRE(engine.problems().empty());
	REQUIRE(engine.rule_count() == 1);
	scripted.set("budget.gpu_ms", 12.0);
	scripted.set("gpu", 15.0);
	scripted.set("draw_calls", 900.0);
	CHECK(at_second(engine, scripted, 1).empty());
	CHECK(engine.ranked().empty());
	scripted.set("draw_calls", 950.0);
	const auto raised = at_second(engine, scripted, 2);
	REQUIRE(raised.size() == 1);
	CHECK(raised[0].second == FindingChange::RAISED);
	CHECK(engine.ranked().size() == 1);
	CHECK(engine.rule(0).cost_ms == doctest::Approx(3.0));
	CHECK(engine.rule(0).evidence_values == std::vector<double>{ 15.0, 950.0 });
	// The cost follows the figures while it stands; the evidence is what it was when raised.
	scripted.set("gpu", 16.0);
	scripted.set("draw_calls", 1200.0);
	CHECK(at_second(engine, scripted, 3).empty());
	CHECK(engine.rule(0).cost_ms == doctest::Approx(4.0));
	CHECK(engine.rule(0).evidence_values == std::vector<double>{ 15.0, 950.0 });
	// Resolves only after two seconds under budget.
	scripted.set("gpu", 10.0);
	CHECK(at_second(engine, scripted, 4).empty());
	const auto resolved = at_second(engine, scripted, 5);
	REQUIRE(resolved.size() == 1);
	CHECK(resolved[0].second == FindingChange::RESOLVED);
	CHECK(engine.ranked().empty());
}

TEST_CASE("an unmeasured metric never raises a finding") {
	ScriptedMetrics scripted = metrics();
	RuleSpec gpu = spec("GPU-001", "not gpu < budget.gpu_ms");
	RuleEngine engine;
	engine.load(std::span(&gpu, 1), {}, desktop(), scripted, SECOND);
	scripted.set("budget.gpu_ms", 12.0);
	for (std::int64_t second = 1; second <= 5; ++second) {
		CHECK(at_second(engine, scripted, second).empty());
	}
}

TEST_CASE("findings rank by cost, an unmeasured cost last, a tie in load order") {
	ScriptedMetrics scripted = metrics();
	std::vector<RuleSpec> specs{
		spec("A-INFO", "1", "2"),
		spec("B-NO-COST", "1"),
		spec("C-BIG", "1", "process.mean - budget.process_ms"),
		spec("D-TIE", "1", "2"),
	};
	specs[2].severity = Severity::INFO;
	specs[0].severity = Severity::CRITICAL;
	RuleEngine engine;
	engine.load(specs, {}, desktop(), scripted, SECOND);
	scripted.set("process.mean", 9.0);
	scripted.set("budget.process_ms", 4.0);
	CHECK(at_second(engine, scripted, 1).size() == 4);
	std::vector<std::string> order;
	for (const std::size_t index : engine.ranked()) {
		order.push_back(engine.rule(index).id);
	}
	CHECK(order == std::vector<std::string>{ "C-BIG", "A-INFO", "D-TIE", "B-NO-COST" });
	// The ranking follows the cost as it changes.
	scripted.set("process.mean", 5.0);
	at_second(engine, scripted, 2);
	order.clear();
	for (const std::size_t index : engine.ranked()) {
		order.push_back(engine.rule(index).id);
	}
	CHECK(order == std::vector<std::string>{ "A-INFO", "D-TIE", "C-BIG", "B-NO-COST" });
}

TEST_CASE("overrides turn rules off and on and change their severity, and one naming no rule is reported") {
	ScriptedMetrics scripted = metrics();
	std::vector<RuleSpec> specs{ spec("ON-001", "1"), spec("OFF-001", "1"), spec("SEVERE-001", "1") };
	specs[1].enabled = false;
	const RuleOverrides overrides{
		{ "ON-001", *RuleOverride::parse("off") },
		{ "OFF-001", *RuleOverride::parse("on") },
		{ "SEVERE-001", *RuleOverride::parse("critical") },
		{ "GONE-001", *RuleOverride::parse("off") },
	};
	RuleEngine engine;
	engine.load(specs, overrides, desktop(), scripted, SECOND);
	CHECK_FALSE(engine.find("ON-001").has_value());
	REQUIRE(engine.find("OFF-001").has_value());
	REQUIRE(engine.find("SEVERE-001").has_value());
	CHECK(engine.rule(*engine.find("SEVERE-001")).severity == Severity::CRITICAL);
	CHECK(engine.rule(*engine.find("OFF-001")).severity == Severity::WARNING);
	REQUIRE(engine.skipped().size() == 1);
	CHECK(engine.skipped()[0].id == "ON-001");
	CHECK(engine.skipped()[0].is_off);
	REQUIRE(engine.problems().size() == 1);
	CHECK(engine.problems()[0].message() == "GONE-001: override: the override names no rule");
	CHECK_FALSE(RuleOverride::parse("loud").has_value());
	CHECK_FALSE(RuleOverride::parse("Off").has_value());
}

TEST_CASE("a rule loads only on the renderers, platforms and engine versions it targets") {
	ScriptedMetrics scripted = metrics();
	std::vector<RuleSpec> specs{ spec("ANY", "1"), spec("MOBILE", "1"), spec("WEB", "1"), spec("DESKTOP", "1"),
		spec("NEWER", "1"), spec("OLDER", "1"), spec("THIS-MINOR", "1"), spec("PATCHED", "1") };
	specs[1].targets.renderers = { "mobile", "gl_compatibility" };
	specs[2].targets.platforms = { "web" };
	specs[3].targets.platforms = { "linux", "windows" };
	specs[3].targets.renderers = { "forward_plus" };
	specs[4].targets.min_engine = "4.9";
	specs[5].targets.max_engine = "4.7";
	specs[6].targets.min_engine = "4.8";
	specs[6].targets.max_engine = "4.8";
	specs[7].targets.min_engine = "4.8.1";
	RuleEngine engine;
	engine.load(specs, {}, desktop(), scripted, SECOND);
	std::vector<std::string> loaded;
	for (std::size_t index = 0; index < engine.rule_count(); ++index) {
		loaded.push_back(engine.rule(index).id);
	}
	CHECK(loaded == std::vector<std::string>{ "ANY", "DESKTOP", "THIS-MINOR" });
	CHECK(engine.skipped().size() == 5);
	CHECK(std::none_of(engine.skipped().begin(), engine.skipped().end(), [](const SkippedRule &skipped) { return skipped.is_off; }));
	Environment patched = desktop();
	patched.engine = EngineVersion{ 4, 8, 2 };
	engine.load(specs, {}, patched, scripted, SECOND);
	CHECK(engine.find("PATCHED").has_value());
	CHECK(engine.find("THIS-MINOR").has_value()); // a bound with no patch spans every patch
}

TEST_CASE("an engine version reads as major.minor or major.minor.patch, and nothing else") {
	CHECK(EngineVersion::parse("4.8").has_value());
	CHECK(EngineVersion::parse("4.8")->patch == -1);
	CHECK(EngineVersion::parse("4.8.1")->patch == 1);
	CHECK(EngineVersion::parse("10.12.3")->major == 10);
	CHECK_FALSE(EngineVersion::parse("4").has_value());
	CHECK_FALSE(EngineVersion::parse("4.").has_value());
	CHECK_FALSE(EngineVersion::parse("4.8.").has_value());
	CHECK_FALSE(EngineVersion::parse("4.8.1.2").has_value());
	CHECK_FALSE(EngineVersion::parse("v4.8").has_value());
	CHECK_FALSE(EngineVersion::parse("4.x").has_value());
}

TEST_CASE("a faulty rule is left out and its fault names the rule, the field and the column") {
	ScriptedMetrics scripted = metrics();
	std::vector<RuleSpec> specs{ spec("BAD-TRIGGER", "gpu > nope"), spec("BAD-COST", "1", "gpu -"),
		spec("BAD-EVIDENCE", "1"), spec("BAD-VERSION", "1"), spec("", "1"), spec("GOOD", "gpu > 1") };
	specs[2].evidence = { "gpu", "missing" };
	specs[3].targets.min_engine = "four";
	RuleEngine engine;
	engine.load(specs, {}, desktop(), scripted, SECOND);
	REQUIRE(engine.rule_count() == 1);
	CHECK(engine.rule(0).id == "GOOD");
	std::vector<std::string> messages;
	for (const auto &problem : engine.problems()) {
		messages.push_back(problem.message());
	}
	CHECK(messages == std::vector<std::string>{
							  "BAD-TRIGGER: trigger, column 7: unknown metric 'nope'",
							  "BAD-COST: cost, column 6: the expression ends too soon",
							  "BAD-EVIDENCE: evidence, column 1: unknown metric 'missing'",
							  "BAD-VERSION: targets: 'four' is not an engine version (such as 4.8 or 4.8.1)",
							  "(a rule with no id): id: a rule needs an id",
					  });
}

TEST_CASE("a later rule of the same id replaces the earlier in its place") {
	ScriptedMetrics scripted = metrics();
	std::vector<RuleSpec> specs{ spec("FIRST", "1"), spec("SHARED", "gpu > 1"), spec("LAST", "1"),
		spec("SHARED", "gpu > 100") };
	specs[3].severity = Severity::INFO;
	RuleEngine engine;
	engine.load(specs, {}, desktop(), scripted, SECOND);
	REQUIRE(engine.rule_count() == 3);
	CHECK(engine.rule(1).id == "SHARED");
	CHECK(engine.rule(1).severity == Severity::INFO);
	scripted.set("gpu", 50.0);
	CHECK(at_second(engine, scripted, 1).size() == 2); // the replaced trigger (gpu > 1) is gone
}

TEST_CASE("a rule that replaces a faulty one of the same id drops the fault") {
	ScriptedMetrics scripted = metrics();
	std::vector<RuleSpec> specs{ spec("SHARED", "gpu >"), spec("OTHER", "nothing_known > 1"),
		spec("SHARED", "gpu > 1") };
	RuleEngine engine;
	engine.load(specs, {}, desktop(), scripted, SECOND);
	REQUIRE(engine.rule_count() == 1);
	CHECK(engine.rule(0).id == "SHARED");
	// The first SHARED's trigger fault went with it; the other rule's fault stands.
	REQUIRE(engine.problems().size() == 1);
	CHECK(engine.problems()[0].rule_id == "OTHER");
}

TEST_CASE("a reload carries each standing finding over by id") {
	ScriptedMetrics scripted = metrics();
	RuleSpec gpu = spec("GPU-001", "gpu > 12 for 2s");
	RuleEngine first;
	first.load(std::span(&gpu, 1), {}, desktop(), scripted, SECOND);
	scripted.set("gpu", 20.0);
	at_second(first, scripted, 1);
	REQUIRE(at_second(first, scripted, 2).size() == 1);
	RuleEngine second;
	second.load(std::span(&gpu, 1), {}, desktop(), scripted, SECOND);
	second.carry_from(first);
	CHECK(second.ranked().size() == 1);
	CHECK(at_second(second, scripted, 3).empty()); // already raised: not raised again
}

namespace {

RuleSpec verified(std::string id, std::string trigger, std::string verify) {
	RuleSpec made = spec(std::move(id), std::move(trigger));
	made.verify = std::move(verify);
	made.verify_owner = "guide.test";
	return made;
}

} // namespace

TEST_CASE("a resolved finding is verified once its verify clause has held for its own for clause") {
	ScriptedMetrics scripted = metrics();
	const RuleSpec gpu = verified("GPU-001", "gpu > budget.gpu_ms", "gpu <= budget.gpu_ms * 0.9 for 2s");
	RuleEngine engine;
	engine.load(std::span(&gpu, 1), {}, desktop(), scripted, SECOND);
	REQUIRE(engine.problems().empty());
	scripted.set("budget.gpu_ms", 10.0);
	scripted.set("gpu", 12.0);
	CHECK(at_second(engine, scripted, 1) == std::vector<std::pair<std::string, FindingChange>>{
			{ "GPU-001", FindingChange::RAISED } });
	// The clause holds while the finding stands: nothing is verified before it resolves.
	scripted.set("gpu", 8.0);
	CHECK(at_second(engine, scripted, 2) == std::vector<std::pair<std::string, FindingChange>>{
			{ "GPU-001", FindingChange::RESOLVED } });
	CHECK(engine.rule(0).verifying);
	// The watch starts with the next window and needs two in a row.
	CHECK(at_second(engine, scripted, 3).empty());
	CHECK(at_second(engine, scripted, 4) == std::vector<std::pair<std::string, FindingChange>>{
			{ "GPU-001", FindingChange::VERIFIED } });
	CHECK_FALSE(engine.rule(0).verifying);
	CHECK(at_second(engine, scripted, 5).empty());
}

TEST_CASE("a verify clause without a for clause holds for the rule's own sustain window, and a lapse restarts it") {
	ScriptedMetrics scripted = metrics();
	const RuleSpec gpu = verified("GPU-001", "gpu > budget.gpu_ms for 2s", "gpu < budget.gpu_ms * 0.9");
	RuleEngine engine;
	engine.load(std::span(&gpu, 1), {}, desktop(), scripted, SECOND);
	scripted.set("budget.gpu_ms", 10.0);
	scripted.set("gpu", 12.0);
	at_second(engine, scripted, 1);
	REQUIRE(at_second(engine, scripted, 2).size() == 1);
	scripted.set("gpu", 9.5); // under the budget, but not under the clause's 9
	at_second(engine, scripted, 3);
	REQUIRE(at_second(engine, scripted, 4).size() == 1); // resolved
	CHECK(at_second(engine, scripted, 5).empty());
	scripted.set("gpu", 8.0);
	CHECK(at_second(engine, scripted, 6).empty());
	scripted.set("gpu", 9.5);
	CHECK(at_second(engine, scripted, 7).empty()); // a lapse breaks the run
	scripted.set("gpu", 8.0);
	CHECK(at_second(engine, scripted, 8).empty());
	CHECK(at_second(engine, scripted, 9) == std::vector<std::pair<std::string, FindingChange>>{
			{ "GPU-001", FindingChange::VERIFIED } });
}

TEST_CASE("a finding raised again before its fix is verified ends the watch") {
	ScriptedMetrics scripted = metrics();
	const RuleSpec gpu = verified("GPU-001", "gpu > budget.gpu_ms", "gpu < budget.gpu_ms for 3s");
	RuleEngine engine;
	engine.load(std::span(&gpu, 1), {}, desktop(), scripted, SECOND);
	scripted.set("budget.gpu_ms", 10.0);
	scripted.set("gpu", 12.0);
	at_second(engine, scripted, 1);
	scripted.set("gpu", 8.0);
	at_second(engine, scripted, 2);
	CHECK(engine.rule(0).verifying);
	scripted.set("gpu", 12.0);
	CHECK(at_second(engine, scripted, 3) == std::vector<std::pair<std::string, FindingChange>>{
			{ "GPU-001", FindingChange::RAISED } });
	CHECK_FALSE(engine.rule(0).verifying);
	for (std::int64_t second = 4; second < 10; ++second) {
		for (const auto &[id, change] : at_second(engine, scripted, second)) {
			CHECK(change != FindingChange::VERIFIED);
		}
	}
}

TEST_CASE("a verify clause's slope has its window when the watch starts") {
	ScriptedMetrics scripted{ "orphan_nodes" };
	const RuleSpec leak = verified("LEAK-001", "slope(orphan_nodes, 3s) > 0.5", "slope(orphan_nodes, 3s) <= 0");
	RuleEngine engine;
	engine.load(std::span(&leak, 1), {}, desktop(), scripted, SECOND);
	for (std::int64_t second = 1; second <= 6; ++second) {
		scripted.set("orphan_nodes", static_cast<double>(10 * second));
		at_second(engine, scripted, second);
	}
	REQUIRE(engine.ranked().size() == 1);
	// The leak stops: the trigger's slope lapses as the window drains, and the clause, evaluated all along, holds as
	// soon as the watch starts.
	std::vector<FindingChange> changes;
	for (std::int64_t second = 7; second <= 12; ++second) {
		for (const auto &[id, change] : at_second(engine, scripted, second)) {
			changes.push_back(change);
		}
	}
	CHECK(changes == std::vector<FindingChange>{ FindingChange::RESOLVED, FindingChange::VERIFIED });
}

TEST_CASE("a faulty verify clause is reported once under its guidance's id, and its rules load without it") {
	ScriptedMetrics scripted = metrics();
	const std::vector<RuleSpec> specs{ verified("GPU-001", "gpu > 1", "gpus < 1"),
		verified("GPU-002", "gpu > 2", "gpus < 1") };
	RuleEngine engine;
	engine.load(specs, {}, desktop(), scripted, SECOND);
	CHECK(engine.rule_count() == 2);
	REQUIRE(engine.problems().size() == 1);
	CHECK(engine.problems()[0].message() == "guide.test: verify, column 1: unknown metric 'gpus'");
	CHECK(engine.rule(0).verify.ops.empty());
}

TEST_CASE("a rule says how long it must watch and which figures of its trigger have no value") {
	ScriptedMetrics scripted = metrics();
	const std::vector<RuleSpec> specs{ spec("SLOPE", "slope(gpu, 5s) > 0.5 or gpu > budget.gpu_ms for 20s"),
		spec("AT-ONCE", "process.mean > 1") };
	RuleEngine engine;
	engine.load(specs, {}, desktop(), scripted, SECOND);
	scripted.set("gpu", std::nan(""));
	scripted.set("budget.gpu_ms", 10.0);
	scripted.set("process.mean", 2.0);
	const RuleNeeds slope = engine.needs(0, scripted.values());
	CHECK(slope.slope_usec == 5 * SECOND);
	CHECK(slope.sustain_usec == 20 * SECOND);
	REQUIRE(slope.unmeasured.size() == 1);
	CHECK(slope.unmeasured[0] == *scripted.resolve("gpu"));
	const RuleNeeds at_once = engine.needs(1, scripted.values());
	CHECK(at_once.slope_usec == 0);
	CHECK(at_once.sustain_usec == 0);
	CHECK(at_once.unmeasured.empty());
}

TEST_CASE("time that is no measure of the game counts for no sustain window, and ends no finding") {
	ScriptedMetrics scripted = metrics();
	const RuleSpec slow = spec("SLOW-001", "gpu > 10 for 3s");
	RuleEngine engine;
	engine.load(std::span(&slow, 1), {}, desktop(), scripted, SECOND);
	scripted.set("gpu", 20.0);
	CHECK(at_second(engine, scripted, 1).empty());
	CHECK(at_second(engine, scripted, 2).empty());
	// Ten seconds of something else. With the run of before, the next window would raise it.
	engine.restart_sustains();
	CHECK(at_second(engine, scripted, 13).empty());
	CHECK(at_second(engine, scripted, 14).empty());
	CHECK(at_second(engine, scripted, 15).size() == 1);
	engine.restart_sustains();
	CHECK(engine.ranked().size() == 1);
}

TEST_CASE("only the time in which the rules judged counts, and a load of the rules empties the slopes") {
	const RuleNeeds held{ .slope_usec = 0, .sustain_usec = 3 * SECOND, .unmeasured = {} };
	const RuleNeeds slope{ .slope_usec = 30 * SECOND, .sustain_usec = 10 * SECOND, .unmeasured = {} };
	const RuleNeeds at_once;
	JudgedTime judged;
	judged.start();
	CHECK_FALSE(judged.has_figures());
	CHECK(judged.left_usec(at_once, SECOND) == SECOND);
	CHECK(judged.left_usec(held, SECOND) == 3 * SECOND);
	CHECK(judged.left_usec(slope, SECOND) == 41 * SECOND);
	for (int second = 0; second < 40; ++second) {
		judged.add(SECOND);
	}
	CHECK(judged.has_figures());
	CHECK(judged.left_usec(at_once, SECOND) == 0);
	CHECK(judged.left_usec(held, SECOND) == 0);
	CHECK(judged.left_usec(slope, SECOND) == SECOND);
	judged.add(SECOND);
	judged.restart_sustains();
	CHECK(judged.left_usec(held, SECOND) == 3 * SECOND);
	CHECK(judged.left_usec(slope, SECOND) == 10 * SECOND);
	for (int second = 0; second < 3; ++second) {
		judged.add(SECOND);
	}
	judged.load();
	CHECK_FALSE(judged.has_figures());
	CHECK(judged.left_usec(held, SECOND) == 0);
	CHECK(judged.left_usec(slope, SECOND) == 41 * SECOND);
}

TEST_CASE("a reload carries a watch of a verify clause over by id") {
	ScriptedMetrics scripted = metrics();
	const RuleSpec gpu = verified("GPU-001", "gpu > budget.gpu_ms", "gpu < budget.gpu_ms for 2s");
	RuleEngine first;
	first.load(std::span(&gpu, 1), {}, desktop(), scripted, SECOND);
	scripted.set("budget.gpu_ms", 10.0);
	scripted.set("gpu", 12.0);
	at_second(first, scripted, 1);
	scripted.set("gpu", 8.0);
	at_second(first, scripted, 2);
	at_second(first, scripted, 3);
	RuleEngine second;
	second.load(std::span(&gpu, 1), {}, desktop(), scripted, SECOND);
	second.carry_from(first);
	CHECK(second.rule(0).verifying);
	CHECK(at_second(second, scripted, 4) == std::vector<std::pair<std::string, FindingChange>>{
			{ "GPU-001", FindingChange::VERIFIED } });
}
