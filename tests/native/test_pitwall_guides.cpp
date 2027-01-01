// Pins the help for agents inside the pitwall program. The regressions each catches: a topic of the tool that has no guide,
// or a guide that no topic reaches; an error whose last line names a topic that is not there; and the header of the skill,
// which is for its client only, in an answer.
#include <doctest/doctest.h>

#include <string>

#include "modules/remote/logic/json.h"
#include "modules/remote/logic/message.h"
#include "pitwall/guides.h"
#include "pitwall/schema_check.h"
#include "pitwall/tool_definitions.h"

using namespace gubbins::pitwall;
using gubbins::remote::read_json;

TEST_CASE("each guide is a topic of the tool, and each topic a guide") {
	const auto definition = read_json(GUIDE_TOOL);
	REQUIRE(definition != nullptr);
	yyjson_val *schema = yyjson_obj_get(yyjson_doc_get_root(definition.get()), "inputSchema");
	yyjson_val *topics = yyjson_obj_get(yyjson_obj_get(yyjson_obj_get(schema, "properties"), "topic"), "enum");
	CHECK(yyjson_arr_size(topics) == GUIDES.size());
	for (const Guide &guide : GUIDES) {
		const auto call = read_json("{\"topic\":\"" + std::string(guide.topic) + "\"}");
		CHECK_MESSAGE(schema_fault(schema, yyjson_doc_get_root(call.get())).empty(), guide.topic);
		CHECK_MESSAGE(guide_text(guide.topic).starts_with("# "), guide.topic);
	}
	CHECK(guide_text("nothing").empty());
}

TEST_CASE("an error names a guide that is there, and an answer names none") {
	for (const char *code : { code::NO_GAME, code::SEVERAL_GAMES, code::GAME_ENDED, code::CURSOR_EXPIRED, code::START_FAILED,
				 gubbins::remote::code::NOT_ALLOWED, gubbins::remote::code::NOT_FOUND, gubbins::remote::code::BAD_VALUE, gubbins::remote::code::BUSY,
				 gubbins::remote::code::NOT_ANSWERING, gubbins::remote::code::TOO_LONG, gubbins::remote::code::NO_PICTURE,
				 gubbins::remote::code::VERSION_DIFFERS, "a new one" }) {
		for (const char *tool : { "session", "inspect", "logs", "watch", "performance", "figures", "experiment", "input", "guide" }) {
			const HelpPlace place = help_after(code, tool, "");
			CHECK_MESSAGE(!guide_answer(place.topic, place.section).is_error, code, " of ", tool);
		}
	}
	const ToolAnswer refused = with_topic(refusal("not_found", "No node is there."), "inspect", "node");
	CHECK(refused.text == "not_found: No node is there.\nMore help: `guide` with the topic inspect.");
	CHECK(with_topic(refusal("not_found", "No."), "inspect", "screenshot").text.ends_with(" picture."));
	CHECK(with_topic(refusal("bad_value", "No."), "watch", "").text.ends_with("the topic reference and the section \"watch\"."));
	CHECK(with_topic({ "not_found: a line of the game" }, "logs", "").text == "not_found: a line of the game");
}

TEST_CASE("a guide gives one section, and a long one its list of sections first") {
	const std::string start = guide_answer("reference", "").text;
	CHECK(start.starts_with("# Pitwall"));
	CHECK(start.find("[session](#session)") != std::string::npos);
	CHECK(start.find("\n## ") == std::string::npos);
	CHECK(guide_answer("connect", "").text == guide_text("connect"));

	const std::string errors = guide_answer("reference", "errors").text;
	CHECK(errors.starts_with("## Errors\n"));
	CHECK(errors.find("\n## ") == std::string::npos);
	// The heading has backticks, and the section before it has an example.
	CHECK(guide_answer("reference", "Session").text.starts_with("## `session`\n"));

	const ToolAnswer none = guide_answer("reference", "nothing");
	CHECK(none.is_error);
	CHECK(none.text.find("Errors, Sizes") != std::string::npos);
}
