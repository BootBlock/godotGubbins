// Pins what a script loses when it is loaded again. The regressions it catches: a lambda that dies on its signal, or a
// variable whose value is lost, and nobody was told before. Each case was seen in Godot 4.8.
#include <doctest/doctest.h>

#include <string>
#include <vector>

#include "core/logic/script_parts.h"

using namespace gubbins::logic;

namespace {

const std::string SCRIPT = R"(class_name Boat
extends Node2D

signal sank
@export_range(0, 10)
var speed := 1.0
var crew: Array[String] = []
var load_kg: int = 5  # var not_this := 1
var on_sink = func() -> void: print("sunk")
const TEXT = """
var not_that := 2
func nor_this():
"""

func _ready() -> void:
	var depth := 3
	sank.connect(func() -> void: print("func ", depth))

@rpc("any_peer") func sail(to: Vector2) -> void:
	position = to

class Mast:
	var height := 4
	func rise() -> void:
		height += 1
)";

std::string with(const std::string &from, const std::string &to) {
	std::string code = SCRIPT;
	const std::size_t at = code.find(from);
	REQUIRE(at != std::string::npos);
	return code.replace(at, from.size(), to);
}

using Names = std::vector<std::string>;

} // namespace

TEST_CASE("a script falls into its statements, and texts and comments are none") {
	Names names;
	Names lambdas;
	for (const ScriptPart &part : script_parts(SCRIPT)) {
		if (part.kind != ScriptPart::Kind::OTHER) {
			names.push_back(part.name);
		}
		if (part.has_lambda) {
			lambdas.push_back(part.name);
		}
	}
	CHECK(names == Names{ "speed", "crew", "load_kg", "on_sink", "_ready", "sail", "Mast" });
	CHECK(lambdas == Names{ "on_sink", "_ready" });
}

TEST_CASE("a change in a function without a lambda loses nothing") {
	CHECK(script_loss(SCRIPT, with("position = to", "position = to * speed")) == ScriptLoss{});
	CHECK(script_loss(SCRIPT, with("load_kg: int = 5", "load_kg: int = 9")) == ScriptLoss{});
}

TEST_CASE("a function with a lambda is named when any of its text changes, or when it is gone") {
	CHECK(script_loss(SCRIPT, with("var depth := 3", "var depth := 3\n\tvar more := 1")).lambdas == Names{ "_ready" });
	CHECK(script_loss(SCRIPT, with("func _ready()", "func _begin()")).lambdas == Names{ "_ready" });
	CHECK(script_loss(SCRIPT, with("print(\"sunk\")", "print(\"gone\")")).lambdas == Names{ "on_sink" });
	// A second one before it takes its number.
	CHECK(script_loss(SCRIPT, with("var on_sink", "var first = func() -> void: pass\nvar on_sink")).lambdas == Names{ "on_sink" });
}

TEST_CASE("a lambda is found in brackets, after a line that goes on, and in an inner class") {
	CHECK(script_parts("func a():\n\tcall(\n\t\tfunc(): pass)\n")[0].has_lambda);
	CHECK(script_parts("func a():\n\tvar b = \\\n\tfunc(): pass\n")[0].has_lambda);
	CHECK(script_parts("class Mast:\n\tstatic func b():\n\t\tc(func(): pass)\n")[0].has_lambda);
	CHECK_FALSE(script_parts("class Mast:\n\t@rpc(\"any_peer\") static func b():\n\t\tpass\n\tfunc c():\n\t\tpass\n")[0].has_lambda);
}

TEST_CASE("a variable that is new, gone or of another type is named") {
	CHECK(script_loss(SCRIPT, with("var crew", "var wind := 2\nvar crew")).new_variables == Names{ "wind" });
	CHECK(script_loss(SCRIPT, with("var crew: Array[String] = []\n", "")).lost_variables == Names{ "crew" });
	CHECK(script_loss(SCRIPT, with("load_kg: int = 5", "load_kg: float = 5")).lost_variables == Names{ "load_kg" });
	CHECK(script_loss(SCRIPT, with("speed := 1.0", "speed := 1")).lost_variables == Names{ "speed" });
}

TEST_CASE("only code that uses threads starts them") {
	CHECK(starts_threads("func a():\n\tWorkerThreadPool.add_task(b)\n"));
	CHECK(starts_threads("var t := Thread.new()\n"));
	CHECK_FALSE(starts_threads("# Thread\nvar ThreadCount = \"WorkerThreadPool\"\n"));
	CHECK(names_word("var boat: Boat\n", "Boat"));
	CHECK_FALSE(names_word("var boat: Boats # Boat\n", "Boat"));
}
