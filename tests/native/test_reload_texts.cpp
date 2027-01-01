// Pins what an agent is told before code loads again in a running game. The regressions each catches: a loss that nobody
// names, one that stays in the way after the agent accepted it, a measurement that would lose the same thing in each turn,
// and a file that only follows its base and is told as changed.
#include <doctest/doctest.h>

#include "modules/remote/logic/reload_texts.h"

using namespace gubbins::remote;

namespace {

const std::string BEFORE = "extends Node\nvar speed := 1\nfunc sail() -> void:\n\tawait done\nfunc sink() -> void:\n\tpass\n";

std::string with(const std::string &from, const std::string &to) {
	std::string code = BEFORE;
	return code.replace(code.find(from), from.size(), to);
}

bool has(const std::string &text, const std::string &part) {
	return text.find(part) != std::string::npos;
}

} // namespace

TEST_CASE("each loss is named until the agent accepts it, and then nothing is measured") {
	const ReloadReading reading({ { "res://boat.gd", BEFORE, with("var speed := 1", "var speed := 1\nvar depth := 2"), true } }, true);
	const std::string both = reading.refusal({}, true);
	CHECK(has(both, "- awaits: "));
	CHECK(has(both, "res://boat.gd: sail."));
	CHECK(has(both, "res://boat.gd: depth (new)."));
	CHECK(has(both, "\"accept\": [\"awaits\", \"variables\"]"));
	const std::string one = reading.refusal({ "variables" }, false);
	CHECK(has(one, "\"accept\": [\"awaits\"]"));
	CHECK_FALSE(has(one, "depth"));
	CHECK(reading.refusal({ "variables", "awaits" }, false).empty());
	CHECK(has(reading.refusal({ "variables", "awaits" }, true), "only `\"measure\": false`"));
}

TEST_CASE("code without a loss can be measured, and a function that is gone is told") {
	const ReloadReading reading({ { "res://a.gd", "func a():\n\tpass\n", "func b():\n\tpass\n", true }, { "res://b.gd", "extends A\n", "extends A\n", true } }, true);
	CHECK(reading.refusal({}, true).empty());
	CHECK(reading.problem().empty());
	CHECK(reading.changes_line() == "New code: res://a.gd. Loaded again, because they extend it: res://b.gd.");
	CHECK(has(reading.notes().front(), "res://a.gd: a."));
}

TEST_CASE("another base is no risk but the end, and an export loses its static values") {
	CHECK(has(ReloadReading({ { "res://a.gd", BEFORE, with("extends Node", "extends Node2D"), true } }, true).problem(), "Start the game again"));
	const std::string code = "static var fleet := 1\n";
	CHECK(ReloadReading({ { "res://a.gd", code, code + "# more\n", true } }, true).refusal({}, true).empty());
	CHECK(has(ReloadReading({ { "res://a.gd", code, code + "# more\n", true } }, false).refusal({}, true), "the static variables"));
}

TEST_CASE("only scripts and shaders of the project can load again") {
	for (const char *path : { "res://a.gd", "res://b.gdshader", "res://c.gdshaderinc" }) {
		CHECK(no_code_reason(path).empty());
	}
	for (const char *path : { "a.gd", "user://a.gd", "res://a.tscn::GDScript_1", "res://a.glsl", "res://a.cs", "res://a.tres" }) {
		CHECK_FALSE(no_code_reason(path).empty());
	}
}

TEST_CASE("what only the new code can lose is named, because the undo loads over it") {
	const std::string plain = "func a():\n\tpass\n";
	CHECK(has(ReloadReading({ { "res://a.gd", plain, "func a():\n\tawait done\n", true } }, true).refusal({}, true), "- awaits: "));
	CHECK(has(ReloadReading({ { "res://a.gd", plain, "func a():\n\tdone.connect(func(): pass)\n", true } }, true).refusal({}, true), "- lambdas: "));
}
