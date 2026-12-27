// Pins the hooks that only print while a flag is on. The regressions each catches: a function that also does something
// else taken for one that only prints, in any of the places where the rest can hide; the flag read the wrong way
// round; a flag whose reading runs code, or that is no variable of the script; an error report taken for a log; and a
// script that overrides a function taken for one that leaves it to its base script.
#include <doctest/doctest.h>

#include <string>
#include <vector>

#include "core/logic/gdscript_reader.h"
#include "modules/diagnose/logic/idle_hook.h"

using gubbins::diagnose::log_hooks;
using gubbins::diagnose::LogHook;
using gubbins::diagnose::may_declare;
using gubbins::logic::read_gdscript;

namespace {

constexpr const char *FLAG = "extends Node\n@export var trace: bool = false\nvar speed := 1.0\n";

/// How many hooks a script with the flag `trace` and the function `_process` of `body` has.
std::size_t hooks_of(const std::string &body, const std::string &before = FLAG) {
	CAPTURE(body);
	const std::string source = before + "func _process(delta: float) -> void:\n" + body;
	return log_hooks(read_gdscript(source)).size();
}

} // namespace

TEST_CASE("a hook that only prints while its flag is on is found, with the flag's value") {
	const std::string source = std::string(FLAG) +
			"func _process(delta: float) -> void:\n"
			"\tif trace:\n"
			"\t\tprint(\"speed \", get_speed(delta))\n"
			"\t\tprints(speed, delta)\n"
			"func _physics_process(_delta):\n"
			"\tif not trace:\n"
			"\t\treturn\n"
			"\tprint_rich(\"[b]step[/b]\")\n";
	const auto text = read_gdscript(source);
	const std::vector<LogHook> hooks = log_hooks(text);
	REQUIRE(hooks.size() == 2);
	CHECK(hooks[0].function == "_process");
	CHECK(hooks[0].line == 4);
	CHECK(hooks[0].flag == "trace");
	CHECK(hooks[0].prints_when);
	CHECK(hooks[1].function == "_physics_process");
	CHECK(hooks[1].line == 8);
	CHECK(hooks[1].prints_when);
	CHECK(hooks_of("\tif trace: print(delta)\n") == 1);
	CHECK(hooks_of("\tif not trace: return\n\tprint(delta)\n") == 1);
}

TEST_CASE("the flag's value says when it prints, whichever way it is asked") {
	const auto prints_when = [](const std::string &body) {
		const std::string source = std::string(FLAG) + "func _process(delta):\n" + body;
		const auto text = read_gdscript(source);
		const std::vector<LogHook> hooks = log_hooks(text);
		REQUIRE(hooks.size() == 1);
		return hooks[0].prints_when;
	};
	CHECK_FALSE(prints_when("\tif not trace:\n\t\tprint(delta)\n"));
	CHECK_FALSE(prints_when("\tif trace:\n\t\treturn\n\tprint(delta)\n"));
	CHECK(prints_when("\tif !trace:\n\t\treturn\n\tprint(delta)\n"));
}

TEST_CASE("a hook that does anything else is left out") {
	for (const char *body : { "\tspeed += delta\n\tif trace:\n\t\tprint(speed)\n", "\tif trace:\n\t\tprint(speed)\n\tmove()\n",
				 "\tif trace:\n\t\tprint(speed)\n\t\tspeed = 0.0\n", "\tif trace:\n\t\tprint(speed)\n\telse:\n\t\tmove()\n",
				 "\tif trace:\n\t\tprint(speed)\n\telif speed:\n\t\tmove()\n", "\tif not trace:\n\t\treturn\n\tmove()\n",
				 "\tif not trace:\n\t\treturn\n", "\tif not trace:\n\t\tmove()\n\t\treturn\n\tprint(speed)\n",
				 "\tif trace and move():\n\t\tprint(speed)\n", "\tif trace:\n\t\tprint(speed); move()\n",
				 "\tif trace:\n\t\tprint(speed) if move() else move()\n", "\tif trace:\n\t\tfor i in 3:\n\t\t\tprint(i)\n",
				 "\tif trace:\n\t\tpush_warning(speed)\n", "\tif trace:\n\t\tprinterr(speed)\n", "\tif trace:\n\t\tpass\n",
				 "\twhile trace:\n\t\tprint(speed)\n", "\tprint(speed)\n", "\tpass\n", "\tif trace:\n\t\tprint(speed\n" }) {
		CHECK(hooks_of(body) == 0);
	}
}

TEST_CASE("the flag must be a plain variable of the script") {
	const std::string body = "\tif trace:\n\t\tprint(1)\n";
	CHECK(hooks_of(body, "static var trace := false\n") == 0);
	CHECK(hooks_of(body, "var trace := false\n") == 1);
	CHECK(hooks_of(body, "extends Node\n") == 0);
	CHECK(hooks_of(body, "const trace := false\n") == 0);
	CHECK(hooks_of(body, "var trace: bool:\n\tget:\n\t\treturn count()\n") == 0);
	CHECK(hooks_of(body, "var trace := false: set = set_trace\n") == 0);
	CHECK(hooks_of(body, "func other():\n\tvar trace := false\n") == 0);
	// Only the engine's own calls are hooks, and one of another class in the file is not the script's.
	const std::string other = "var trace := false\nfunc step(delta):\n\tif trace:\n\t\tprint(1)\nclass Inner:\n\tvar trace := "
							  "false\n\tfunc _process(delta):\n\t\tif trace:\n\t\t\tprint(1)\n";
	CHECK(log_hooks(read_gdscript(other)).empty());
}

TEST_CASE("a parameter with the name of a variable is not the switch") {
	const auto count = [](const std::string &header) {
		const std::string source = std::string(FLAG) + header + "\tif trace:\n\t\tprint(1)\n";
		return log_hooks(read_gdscript(source)).size();
	};
	CHECK(count("func _process(trace):\n") == 0);
	CHECK(count("func _process(trace: float) -> void:\n") == 0);
	CHECK(count("func _process(trace_step):\n") == 1);
}

TEST_CASE("an annotation before the function does not hide it") {
	const std::string source = std::string(FLAG) + "@warning_ignore(\"unused_parameter\") func _process(delta):\n\tif trace:\n\t\tprint(1)\n";
	const auto text = read_gdscript(source);
	CHECK(log_hooks(text).size() == 1);
	CHECK(may_declare(text, "_process"));
}

TEST_CASE("a script declares a function only by itself, and perhaps where its text is broken") {
	const auto declares = [](const std::string &source) { return may_declare(read_gdscript(source), "_process"); };
	CHECK(declares("func _process(delta):\n\tmove(delta)\n"));
	CHECK_FALSE(declares("func _physics_process(delta):\n\tmove(delta)\n"));
	CHECK_FALSE(declares("func step():\n\t_process(0.0)\n"));
	CHECK_FALSE(declares("var step := func _process(delta): move(delta)\n"));
	CHECK_FALSE(declares("class Inner:\n\tfunc _process(delta):\n\t\tmove(delta)\n"));
	CHECK_FALSE(declares(""));
	CHECK(declares("var broken := (1\nfunc step():\n\tpass\n"));
}
