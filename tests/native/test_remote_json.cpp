// Pins the reading and writing of JSON. The regressions each catches: a number that a client writes as 5.0 and that is
// passed over in silence, and a message that a strict reader refuses for one byte of an old code page.
#include <doctest/doctest.h>

#include <cstdint>
#include <string>

#include "modules/remote/logic/json.h"
#include "modules/remote/logic/valid_text.h"

using namespace gubbins::remote;

TEST_CASE("a whole number is read however it is written, and no other one is") {
	const JsonDocument document = read_json(
			R"({"a":5.0,"b":-3,"c":1.5,"d":1e300,"e":9223372036854775807,"f":9223372036854775808,"g":9223372036854775808.0,"h":-9223372036854775808.0,"i":"5"})");
	const JsonObject values(yyjson_doc_get_root(document.get()));
	CHECK(values.number("a") == 5);
	CHECK(values.number("b") == -3);
	CHECK(values.number("e") == INT64_MAX);
	CHECK(values.number("h") == INT64_MIN);
	for (const char *name : { "c", "d", "f", "g", "i", "none" }) {
		CAPTURE(name);
		CHECK_FALSE(values.number(name).has_value());
	}
}

TEST_CASE("each byte outside a character is replaced, and every character stays") {
	const std::string whole = "a\u00e9\u20ac\U0001f600\u07ff\u0800\ue000\U0010ffff";
	CHECK(valid_text(whole) == whole);
	CHECK(valid_text("") == "");
	CHECK(valid_text("caf\x82!") == "caf\ufffd!");
	CHECK(valid_text("\xE2\x82") == "\ufffd\ufffd");
	CHECK(valid_text("\xE2\x82\"") == "\ufffd\ufffd\"");
	// A longer form than needed, a surrogate, and a number above the last.
	CHECK(valid_text("\xC0\xAF") == "\ufffd\ufffd");
	CHECK(valid_text("\xE0\x80\xAF") == "\ufffd\ufffd\ufffd");
	CHECK(valid_text("\xED\xA0\x80") == "\ufffd\ufffd\ufffd");
	CHECK(valid_text("\xF4\x90\x80\x80") == "\ufffd\ufffd\ufffd\ufffd");
	CHECK(valid_text("\xF0\x80\x80\x80\u00e9") == "\ufffd\ufffd\ufffd\ufffd\u00e9");
}

TEST_CASE("a message with a text that is not UTF-8 is whole JSON all the same") {
	JsonDraft draft;
	yyjson_mut_val *root = start_object(draft);
	add_text(draft, root, "bad", "caf\x82\"\xE2");
	add_text(draft, root, "good", "\u20ac\n");
	const JsonDocument document = read_json(written(draft));
	REQUIRE(document != nullptr);
	const JsonObject values(yyjson_doc_get_root(document.get()));
	CHECK(values.text("bad") == "caf\ufffd\"\ufffd");
	CHECK(values.text("good") == "\u20ac\n");
}
