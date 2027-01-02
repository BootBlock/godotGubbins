// Pins what the agent is told of the tools. The regressions each catches: a description that grows past what every
// conversation pays for, a definition that is no JSON or that its own check cannot read, and a server that may only read
// but offers to act.
#include <doctest/doctest.h>

#include <cstddef>
#include <memory>
#include <string>
#include <utility>

#include "modules/remote/logic/json.h"
#include "pitwall/mcp_server.h"
#include "pitwall/schema_check.h"
#include "pitwall/tool_definitions.h"

using namespace gubbins::pitwall;
using gubbins::remote::JsonDocument;
using gubbins::remote::JsonObject;
using gubbins::remote::read_json;

namespace {

// With less, readers who have only the definitions miss how to drag, touch and use a gamepad.
// `performance` needs 1,028 of these: what the rules found is in no other tool.
// `figures` needs all 1,600: a live figure and a watch on an event are in no other tool, and its guide has the rest. What is left is room for a
// word or two.
constexpr std::size_t MOST_ALL = 9'950;
/// With the tool that changes a game, which a server has only where the user allowed it.
constexpr std::size_t MOST_WITH_CHANGES = 11'500;
constexpr std::size_t MOST_ONE = 1'600;
constexpr std::size_t MOST_DESCRIPTION = 400;
constexpr std::size_t MOST_INSTRUCTIONS = 600;

std::string size_checked_reply(bool read_only, const gubbins::remote::Rights &rights) {
	McpServer::Options options;
	std::string reply;
	options.tools = tool_definitions(read_only, rights);
	options.write = [&reply](const std::string &line) { reply = line; };
	McpServer server(std::move(options));
	server.take(R"({"jsonrpc":"2.0","id":1,"method":"tools/list"})");
	return reply;
}

/// What the definition of `tool` says is wrong with `arguments`, or empty.
std::string fault(bool read_only, const std::string &tool, const std::string &arguments, const gubbins::remote::Rights &rights = {}) {
	const JsonDocument tools = read_json(tool_definitions(read_only, rights));
	const JsonDocument given = read_json(arguments);
	std::size_t index = 0;
	std::size_t count = 0;
	yyjson_val *one = nullptr;
	yyjson_arr_foreach(yyjson_doc_get_root(tools.get()), index, count, one) {
		if (JsonObject(one).text("name") == tool) {
			return schema_fault(yyjson_obj_get(one, "inputSchema"), yyjson_doc_get_root(given.get()));
		}
	}
	return "no such tool";
}

} // namespace

TEST_CASE("the tools cost a conversation no more than their budget") {
	struct Server {
		bool read_only;
		gubbins::remote::Rights rights;
		std::size_t tools;
		std::size_t most;
	};
	for (const Server &one : { Server{ false, { true, false }, 8, MOST_ALL }, Server{ true, { true, false }, 7, MOST_ALL }, Server{ false, { true, true }, 9, MOST_WITH_CHANGES } }) {
		const JsonDocument reply = read_json(size_checked_reply(one.read_only, one.rights));
		REQUIRE(reply != nullptr);
		yyjson_val *tools = yyjson_obj_get(yyjson_obj_get(yyjson_doc_get_root(reply.get()), "result"), "tools");
		REQUIRE(yyjson_arr_size(tools) == one.tools);
		std::size_t all = 0;
		std::size_t index = 0;
		std::size_t count = 0;
		yyjson_val *tool = nullptr;
		yyjson_arr_foreach(tools, index, count, tool) {
			std::size_t size = 0;
			const std::unique_ptr<char, gubbins::remote::FreeJson> text(yyjson_val_write(tool, YYJSON_WRITE_NOFLAG, &size));
			CHECK(size <= MOST_ONE);
			CHECK(JsonObject(tool).text("description").value_or("").size() <= MOST_DESCRIPTION);
			CHECK_FALSE(JsonObject(tool).text("description").value_or("").empty());
			all += size;
		}
		CHECK(all <= one.most);
	}
	CHECK(std::string(INSTRUCTIONS).size() <= MOST_INSTRUCTIONS);
}

TEST_CASE("the definitions take the calls that an agent makes, and no other") {
	CHECK(fault(false, "session", R"({"action":"start","scene":"res://a.tscn","headless":true,"paused":true,"fixed_time":true,"seed":-7,"args":["--level=2"]})").empty());
	CHECK(fault(false, "session", R"({"action":"step","game":"a-1","frames":600})").empty());
	CHECK_FALSE(fault(false, "session", R"({"action":"step","frames":601})").empty());
	CHECK_FALSE(fault(false, "session", R"({})").empty());
	CHECK(fault(false, "logs", R"({"kinds":["output","error"],"match":"x","after":3,"wait_s":50,"max_chars":500})").empty());
	CHECK_FALSE(fault(false, "logs", R"({"kinds":["trace"]})").empty());
	CHECK(fault(true, "session", R"({"action":"status","wait_s":50})").empty());
	CHECK_FALSE(fault(true, "session", R"({"action":"status","wait_s":51})").empty());
	CHECK(fault(false, "session", R"({"action":"stop","wait_s":1})").empty());
	CHECK(fault(false, "inspect", R"({"view":"screenshot","max_side":2048})", { true, false }).empty());
	CHECK_FALSE(fault(false, "inspect", R"({"view":"screenshot"})").empty());
	CHECK(fault(false, "inspect", R"({"view":"tree"})").empty());
	CHECK_FALSE(fault(true, "session", R"({"action":"start"})").empty());
	CHECK_FALSE(fault(true, "session", R"({"action":"stop"})").empty());
	CHECK(fault(false, "input", R"({"do":[{"press":"jump","steps":600},{"click":"/root/Main/Start","button":"right","with":true},{"click":[3,4.5],"to":"Slot","button":"touch2"},{"move":[-10,0]},{"pad":"LT","move":0.5},{"wait":600}]})").empty());
	CHECK_FALSE(fault(false, "input", R"({"do":[{"wait":601}]})").empty());
	CHECK_FALSE(fault(false, "input", R"({"do":[{"tap":"jump"}]})").empty());
	CHECK(fault(true, "watch", R"({"action":"compare","game":"a-1","with":"b-2","tolerance":0})").empty());
	CHECK_FALSE(fault(true, "watch", R"({"action":"compare","with":"b-2","tolerance":-1})").empty());
	CHECK(fault(true, "performance", R"({"action":"findings","wait_s":0,"run_s":0})").empty());
	CHECK(fault(true, "figures", R"({"action":"before","game":"a-1","name":"look"})").empty());
	CHECK(fault(true, "figures", R"({"action":"watch","name":"look","on":"log","long_frames":true})").empty());
	CHECK(fault(true, "figures", R"({"action":"watch","name":"odd","on":"person","key":"Ctrl+Shift+F9"})").empty());
	CHECK(fault(true, "performance", R"({"action":"prompt","finding":"CPU-NODES-001","max_chars":40000})").empty());
	CHECK(fault(true, "performance", R"({"action":"verdict","finding":"3"})").empty());
	CHECK_FALSE(fault(true, "performance", R"({"action":"findings","run_s":3601})").empty());
	CHECK_FALSE(fault(true, "performance", R"({"finding":"3"})").empty());
	const gubbins::remote::Rights changes{ false, true };
	CHECK(fault(false, "experiment", R"({"action":"try","changes":[{"path":"Player","property":"speed","value":3.5},{"global":"wind","value":[0,1],"back":[1,0]}],"measure":false,"keep_s":1800})", changes).empty());
	CHECK_FALSE(fault(false, "experiment", R"({"action":"reload","files":["res://boat.gd"],"keep_s":61})", { false, true, 60 }).empty());
	CHECK_FALSE(fault(false, "experiment", R"({"action":"try","changes":[{"path":"Player","property":"speed"}]})", changes).empty());
	CHECK_FALSE(fault(false, "experiment", R"({"action":"try","changes":[],"keep_s":1801})", changes).empty());
	CHECK(fault(false, "experiment", R"({"action":"effects","effects":["ssao","compositor:Water"],"rows":[{"name":"Grass","path":"Grass","property":"visible","off":false}]})", changes).empty());
	CHECK_FALSE(fault(false, "experiment", R"({"action":"effects","effects":"ssao"})", changes).empty());
	CHECK(fault(false, "experiment", R"({"action":"reload","files":["res://boat.gd"],"accept":["awaits"],"measure":false})", changes).empty());
	CHECK(fault(false, "experiment", R"({"action":"undo"})") == "no such tool");
	CHECK(fault(true, "input", R"({"do":[{"press":"jump"}]})") == "no such tool");
	CHECK(fault(true, "figures", R"({"action":"figures","names":["fps","gpu*"],"last_s":10})").empty());
	CHECK(fault(true, "figures", R"({"action":"watch","name":"low","when":"value.hp < 9 for 2s","values":[{"name":"hp","path":"Player","property":"health"}],"run_s":60,"after_s":2})").empty());
	CHECK(fault(true, "figures", R"({"action":"watch","name":"budget","on":"budget","each_run":true})").empty());
	CHECK(fault(true, "figures", R"({"action":"limits","set":{"answer_chars":900}})").empty());
	CHECK_FALSE(fault(true, "figures", R"({"action":"watch","name":"low","on":"sound"})").empty());
	CHECK_FALSE(fault(true, "figures", R"({"action":"watch","values":[{"name":"hp"}]})").empty());
}
