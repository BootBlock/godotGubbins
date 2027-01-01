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
	// A comment after the value is no other type.
	CHECK(script_loss("var speed := 1\n", "var speed := 1 # knots\n# more\n") == ScriptLoss{});
}

TEST_CASE("only code that uses threads starts them") {
	CHECK(starts_threads("func a():\n\tWorkerThreadPool.add_task(b)\n"));
	CHECK(starts_threads("var t := Thread.new()\n"));
	CHECK_FALSE(starts_threads("# Thread\nvar ThreadCount = \"WorkerThreadPool\"\n"));
	CHECK(names_word("var boat: Boat\n", "Boat"));
	CHECK_FALSE(names_word("var boat: Boats # Boat\n", "Boat"));
}

TEST_CASE("what an inner class loses is named with the class") {
	const std::string before = "extends Node\nclass Mast extends Node:\n\tvar height := 2\n\tfunc hoist() -> void:\n\t\tcall(func(): pass)\n\tfunc lower():\n\t\tawait done\n";
	const auto changed = [&before](const std::string &from, const std::string &to) {
		std::string code = before;
		return script_loss(before, code.replace(code.find(from), from.size(), to));
	};
	CHECK(changed("var height := 2", "var height := 2.5\n\tvar width := 1").lost_variables == Names{ "Mast.height" });
	CHECK(changed("var height := 2", "var height := 2\n\tvar width := 1").new_variables == Names{ "Mast.width" });
	CHECK(changed("pass)", "print())").lambdas == Names{ "Mast.hoist" });
	CHECK(changed("func lower()", "func sink()").lost_functions == Names{ "Mast.lower" });
	// A change beside the lambda in the same class is none of its.
	CHECK(changed("await done", "await gone") == ScriptLoss{});
	CHECK(script_loss(before, "extends Node\n").lost_variables == Names{ "Mast.height" });
	CHECK(waiting_functions(before) == Names{ "Mast.lower" });
}

TEST_CASE("another base is seen, of the script and of an inner class, and a comment or a new class is none") {
	const std::string before = "class_name Boat extends Node\nclass Mast extends Node:\n\tvar height := 2\n";
	CHECK(script_loss(before, "class_name Boat extends Node2D\nclass Mast extends Node:\n\tvar height := 2\n").changes_base);
	CHECK(script_loss(before, "class_name Boat extends Node\nclass Mast extends Node2D:\n\tvar height := 2\n").changes_base);
	CHECK(script_loss("extends \"res://a.gd\"\n", "extends \"res://b.gd\"\n").changes_base);
	CHECK(script_loss(before, "class_name Boat\nextends Node # afloat\nclass Mast extends Node:\n\tvar height := 2\nclass Sail:\n\tvar area := 1\n") == ScriptLoss{});
}

TEST_CASE("a static variable is found, also in an inner class") {
	CHECK(has_static_variable("static var fleet := 1\n"));
	CHECK(has_static_variable("class Mast:\n\tstatic var all := 1\n"));
	CHECK_FALSE(has_static_variable("static func all():\n\tvar fleet := 1\n"));
}

TEST_CASE("a text of several lines hides nothing of the function around it") {
	const std::string code = "func f():\n\tvar t = \"\"\"\nabc\n\"\"\"\n\tawait done\nfunc g():\n\tpass\n";
	CHECK(waiting_functions(code) == Names{ "f" });
	CHECK(script_parts(code).size() == 2);
	// Its lines are no code of the class, so they keep their left edge.
	CHECK(script_parts("class Mast:\n\tvar t = \"\"\"\n\tabc\n\"\"\"\n\tvar u := 1\n").front().body == "var t = \"\"\"\n\tabc\n\"\"\"\nvar u := 1\n");
}

TEST_CASE("the base of an inner class is seen by its text, in its first line and below it") {
	CHECK(script_loss("class Mast extends \"res://a.gd\":\n\tpass\n", "class Mast extends \"res://b.gd\":\n\tpass\n").changes_base);
	CHECK(script_loss("class Mast:\n\textends Node\n", "class Mast:\n\textends Node2D\n").changes_base);
	CHECK_FALSE(script_loss("class Mast:\n\textends Node\n", "class Mast extends Node: # afloat\n\tpass\n").changes_base);
	CHECK_FALSE(script_loss("class Mast extends Node:\n\tpass\n", "").changes_base);
}

TEST_CASE("another value of the same type keeps the variable") {
	const auto is_lost = [](const std::string &before, const std::string &after) {
		return !script_loss("var a := " + before + "\n", "var a := " + after + "\n").lost_variables.empty();
	};
	CHECK_FALSE(is_lost("200.0", "-3e-2"));
	CHECK_FALSE(is_lost("1", "0xff"));
	CHECK_FALSE(is_lost("true", "false"));
	CHECK_FALSE(is_lost("\"one\"", "'two: three'"));
	CHECK_FALSE(is_lost("\"\"", "\"a\""));
	CHECK_FALSE(is_lost("[1]", "[2, 3]"));
	CHECK_FALSE(is_lost("{}", "{1: 2}"));
	CHECK_FALSE(is_lost("Vector2(1, 2)", "Vector2(3, max(4, 5))"));
	CHECK_FALSE(is_lost("Boat.new(1)", "Boat.new(2)"));
	CHECK_FALSE(is_lost("2:\n\tset(value):\n\t\ta = value", "3:\n\tset(value):\n\t\ta = value + 1"));
	CHECK(is_lost("1", "1.0"));
	CHECK(is_lost("\"a\"", "&\"a\""));
	CHECK(is_lost("Vector2(1, 2)", "Vector3(1, 2, 3)"));
	// Here only the engine knows the type.
	CHECK(is_lost("max(1, 2)", "max(1.0, 2)"));
	CHECK(is_lost("Boat.make(1)", "Boat.make(2)"));
	CHECK(is_lost("\"a\" + b", "\"c\" + d"));
	CHECK(is_lost("Vector2(1, 2).x", "Vector2(1, 2).floor()"));
	CHECK_FALSE(script_loss("var a := 1\n", "var a: int = 2\n").lost_variables == Names{ "a" });
}
