// Pins who decides how long a change of a running game stays. The regressions each catches: an agent that gets more time than
// the person gave, a change without an end, and an agent that says nothing and gets less than the person gave.
#include <doctest/doctest.h>

#include <string>

#include "modules/remote/logic/change_time.h"
#include "modules/remote/logic/json.h"

using namespace gubbins::remote;

namespace {

/// What is wrong with the arguments `json`, or empty.
std::string fault(const std::string &json, ChangeTime &time) {
	const JsonDocument document = read_json(json);
	return read_change_time(JsonObject(yyjson_doc_get_root(document.get())), time);
}

} // namespace

TEST_CASE("an agent gets the time of the person, or less where it asks for less") {
	ChangeTime time;
	CHECK(fault(R"({"most_s":600})", time).empty());
	CHECK(time.keep_s == 600);
	CHECK(fault(R"({"most_s":600,"keep_s":5})", time).empty());
	CHECK(time.keep_s == 5);
	CHECK(time.most_s == 600);
	CHECK(fault(R"({"most_s":600,"keep_s":601})", time).find("from 1 to 600") != std::string::npos);
	CHECK_FALSE(fault(R"({"most_s":600,"keep_s":0})", time).empty());
}

TEST_CASE("a change always ends") {
	ChangeTime time;
	CHECK(fault("{}", time).empty());
	CHECK(time.keep_s == 1800);
	CHECK_FALSE(fault(R"({"most_s":0})", time).empty());
	CHECK_FALSE(fault(R"({"most_s":86401})", time).empty());
}
