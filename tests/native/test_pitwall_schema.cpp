// Pins the check of a tool's arguments by its definition. The regressions each catches: a wrong value that reaches a
// tool; a right one refused; a fault that does not say where it is.
#include <doctest/doctest.h>

#include <string>

#include "modules/remote/logic/json.h"
#include "pitwall/schema_check.h"

namespace {

std::string fault_of(const std::string &schema, const std::string &value) {
	const auto schema_document = gubbins::remote::read_json(schema);
	const auto value_document = gubbins::remote::read_json(value);
	REQUIRE(schema_document != nullptr);
	REQUIRE(value_document != nullptr);
	return gubbins::pitwall::schema_fault(
			yyjson_doc_get_root(schema_document.get()), yyjson_doc_get_root(value_document.get()));
}

const std::string TOOL = R"({"type":"object","additionalProperties":false,"required":["action"],"properties":{
	"action":{"enum":["start","stop"]},"frames":{"type":"integer","minimum":1,"maximum":600},"value":{"description":"any"},
	"strength":{"type":"number","minimum":-1},"steps":{"type":"array","minItems":1,"maxItems":2,"items":{"type":"object",
	"additionalProperties":false,"properties":{"key":{"type":"string"},"together":{"type":"boolean"}}}}}})";

} // namespace

TEST_CASE("arguments that fit the definition have no fault") {
	for (const char *value : { R"({"action":"start"})", R"({"action":"stop","frames":1,"strength":-0.5,"value":[1,{"a":null}]})",
				 R"({"action":"stop","frames":600.0,"steps":[{"key":"W","together":true},{}]})" }) {
		CAPTURE(value);
		CHECK(fault_of(TOOL, value).empty());
	}
}

TEST_CASE("arguments that do not fit are refused, with the place") {
	const auto check = [](const char *value, const char *fault) {
		CAPTURE(value);
		CHECK(fault_of(TOOL, value) == fault);
	};
	check("[]", "The value must be of the type object.");
	check("{}", "The value needs `action`.");
	check(R"({"action":"fly"})", "`action` must be one of: start, stop.");
	check(R"({"action":1})", "`action` must be one of: start, stop.");
	check(R"({"action":"stop","speed":1})", "`speed` is not a parameter. The parameters are: action, frames, value, strength, steps.");
	check(R"({"action":"stop","frames":"2"})", "`frames` must be of the type integer.");
	check(R"({"action":"stop","frames":1.5})", "`frames` must be of the type integer.");
	check(R"({"action":"stop","frames":2.0})", "");
	check(R"({"action":"stop","frames":-1e300})", "`frames` must be of the type integer.");
	check(R"({"action":"stop","frames":0})", "`frames` must be 1 or more.");
	check(R"({"action":"stop","frames":601})", "`frames` must be 600 or less.");
	check(R"({"action":"stop","strength":-1.5})", "`strength` must be -1 or more.");
	check(R"({"action":"stop","steps":{}})", "`steps` must be of the type array.");
	check(R"({"action":"stop","steps":[]})", "`steps` needs at least 1 entries.");
	check(R"({"action":"stop","steps":[{},{},{}]})", "`steps` takes at most 2 entries.");
	check(R"({"action":"stop","steps":[{},{"key":5}]})", "`steps[1].key` must be of the type string.");
	check(R"({"action":"stop","steps":[{"keys":""}]})", "`steps[0].keys` is not a parameter. The parameters are: key, together.");
}
