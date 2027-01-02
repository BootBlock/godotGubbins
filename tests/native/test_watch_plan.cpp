#include <doctest/doctest.h>

#include <optional>
#include <string>
#include <vector>

#include "modules/remote/logic/watch_plan.h"

using namespace gubbins::remote;

namespace {

std::optional<WatchPlan> plan_of(const std::string &json, std::string &problem) {
	problem.clear();
	const JsonDocument document = read_json(json);
	return watch_plan(JsonObject(yyjson_doc_get_root(document.get())), problem);
}

} // namespace

TEST_CASE("the worst value follows a minus and a not") {
	const auto higher_is_worse = [](const std::string &when) {
		std::string problem;
		const std::optional<WatchPlan> plan = plan_of(R"({"name":"w","when":")" + when + "\"}", problem);
		REQUIRE_MESSAGE(plan.has_value(), problem);
		return plan->higher_is_worse;
	};
	CHECK(higher_is_worse("fps < 30") == false);
	CHECK(higher_is_worse("not fps > 30") == false);
	CHECK(higher_is_worse("-fps < -30") == true);
	CHECK(higher_is_worse("30 > fps") == false);
	CHECK(higher_is_worse("60 - fps > 30") == false);
}

TEST_CASE("a watch reads the figures and the node values of its condition") {
	std::string problem;
	const std::optional<WatchPlan> plan = plan_of(
			R"({"name":"low","when":"value.hp < 10 and fps > 20 for 2s","names":["gpu","fps"],"values":[{"name":"hp","path":"Player","property":"health"}]})", problem);
	REQUIRE_MESSAGE(plan.has_value(), problem);
	REQUIRE(plan->columns.size() == 3);
	CHECK(plan->columns[0] == "value.hp");
	CHECK(plan->columns[1] == "fps");
	CHECK(plan->columns[2] == "gpu");
	CHECK(plan->worst_column == 0);
	CHECK(plan->higher_is_worse == false);
	CHECK(plan->program.sustain_usec == 2'000'000);
	CHECK(plan->reads_each_frame());
	CHECK(plan->run_s == WatchPlan::DEFAULT_RUN_S);
}

TEST_CASE("the worst value is that of the side which the first comparison judges") {
	std::string problem;
	const auto worst = [&problem](const char *when) { return plan_of(std::string(R"({"name":"a","when":")") + when + "\"}", problem); };
	CHECK(worst("frame.mean > 20")->higher_is_worse == true);
	CHECK(worst("20 < frame.mean")->higher_is_worse == true);
	CHECK(worst("2 * fps < 60")->higher_is_worse == false);
	CHECK_FALSE(worst("changed(draw_calls)")->higher_is_worse.has_value());
	const std::optional<WatchPlan> second = worst("not changed(fps) and gpu > 4");
	CHECK(second->columns[second->worst_column] == "gpu");
}

TEST_CASE("a watch that cannot work is refused with its reason") {
	std::string problem;
	const auto refused = [&problem](const char *json, const char *reason) {
		const bool is_refused = !plan_of(json, problem).has_value();
		CAPTURE(problem);
		CHECK(is_refused);
		CHECK(problem.find(reason) != std::string::npos);
	};
	refused(R"({"when":"fps < 30"})", "`name`");
	refused(R"({"name":"two words","when":"fps < 30"})", "`name`");
	refused(R"({"name":"a"})", "`when`");
	refused(R"({"name":"a","when":"1 < 2"})", "no figure");
	refused(R"({"name":"a","when":"value.hp < 2"})", "fault at character 1");
	refused(R"({"name":"a","on":"sound"})", "`on`");
	refused(R"({"name":"a","on":"log","when":"fps < 30"})", "`when`");
	refused(R"({"name":"a","when":"fps < 30","over_ms":20})", "`over_ms`");
	refused(R"({"name":"a","on":"log","run_s":4000})", "`run_s`");
	refused(R"({"name":"a","on":"log","run_s":10,"after_s":10})", "`after_s`");
	refused(R"({"name":"a","on":"log","severity":"loud"})", "`severity`");
}

TEST_CASE("a log watch takes errors unless it is told, and a finding watch takes each finding") {
	std::string problem;
	CHECK(plan_of(R"({"name":"a","on":"log"})", problem)->least == WatchSeverity::MOST);
	CHECK(plan_of(R"({"name":"a","on":"log","severity":"info"})", problem)->least == WatchSeverity::LEAST);
	CHECK(plan_of(R"({"name":"a","on":"finding"})", problem)->least == WatchSeverity::LEAST);
	CHECK(plan_of(R"({"name":"a","on":"finding","severity":"critical"})", problem)->least == WatchSeverity::MOST);
}

TEST_CASE("a watch on the person records long frames unless the agent wants none, and takes no filter") {
	std::string problem;
	std::optional<WatchPlan> plan = plan_of(R"({"name":"odd","on":"person","key":"Ctrl+F9"})", problem);
	REQUIRE_MESSAGE(plan.has_value(), problem);
	CHECK(plan->key == "Ctrl+F9");
	CHECK(plan->records_long_frames());
	// Without the recorder there is a watch all the same, unless the agent asked for it.
	CHECK_FALSE(plan->needs_long_frames());
	CHECK_FALSE(plan_of(R"({"name":"odd","on":"person","long_frames":false})", problem)->records_long_frames());
	CHECK(plan_of(R"({"name":"odd","on":"person","long_frames":true})", problem)->needs_long_frames());
	CHECK_FALSE(plan_of(R"({"name":"odd","on":"person","match":"x"})", problem).has_value());
	CHECK_FALSE(plan_of(R"({"name":"odd","on":"person","after_s":5})", problem).has_value());
	CHECK_FALSE(plan_of(R"({"name":"odd","on":"log","key":"F9"})", problem).has_value());
}

TEST_CASE("a watch on the budgets takes only names, and lets a game start first") {
	std::string problem;
	const std::optional<WatchPlan> plan = plan_of(R"({"name":"b","on":"budget","names":["gpu"]})", problem);
	REQUIRE_MESSAGE(plan.has_value(), problem);
	CHECK(plan->after_s == WatchPlan::BUDGET_AFTER_S);
	CHECK(plan->columns == std::vector<std::string>{ "gpu" });
	CHECK(plan_of(R"({"name":"b","on":"budget","run_s":3})", problem)->after_s == 2);
	// The time of the default would be over before this begins to judge.
	const auto whole = plan_of(R"({"name":"b","on":"budget","whole_run":true,"after_s":300})", problem);
	REQUIRE(whole.has_value());
	CHECK(whole->is_whole_run);
	CHECK_FALSE(plan_of(R"({"name":"b","on":"budget","when":"fps < 30"})", problem).has_value());
	const auto with_names = [&problem](std::size_t count) {
		std::string names;
		for (std::size_t index = 0; index < count; ++index) {
			names += (index == 0 ? "\"f" : ",\"f") + std::to_string(index) + "\"";
		}
		return plan_of(R"({"name":"b","on":"budget","names":[)" + names + "]}", problem).has_value();
	};
	CHECK(with_names(WatchPlan::MOST_BUDGETS));
	CHECK_FALSE(with_names(WatchPlan::MOST_BUDGETS + 1));
	CHECK_FALSE(plan_of(R"({"name":"b","on":"budget","match":"x"})", problem).has_value());
	CHECK_FALSE(plan_of(R"({"name":"b","on":"budget","values":[{"name":"a","path":"/root","property":"x"}]})", problem).has_value());
}
