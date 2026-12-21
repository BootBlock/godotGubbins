// Pins the static read: its functions, loops and cost scopes, what runs every frame, and each mark's count, by the
// definitions beside `Mark`. The regressions each catches: a mark that counts what its definition leaves out, or misses
// what it names; a mark that needs a loop counted outside one, or lost where the loop is in the caller; a hot path's
// lines that lose the functions they call, or count a line twice; a scope that ends at an early exit's end, or at
// another scope's; a mark whose name and place part company; a recursion that never ends; and each advisor scene of the
// sample project no longer showing the marks that its verdict needs; another script's method taken for the engine's, or
// not named; an object's class not known where the script says it, or a call that only shares an engine method's name
// counted in the engine's share; a hot path that takes in the work of a scope inside it; a step towards a target taken
// for a function of the time, in one statement or in several; a result that other scripts may read not counted; and a
// name taken for what it stands for where the script does not say it: an engine's call in a script that extends another,
// a value's method on what may be an object, a call that runs any code, and a grid's side for a list.
#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "advisor_scene.h"
#include "modules/advisor/logic/engine_api.h"
#include "modules/advisor/logic/static_read.h"

using gubbins::advisor::LineRange;
using gubbins::advisor::Mark;
using gubbins::advisor::MARK_COUNT;
using gubbins::advisor::mark_name;
using gubbins::advisor::mark_named;
using gubbins::advisor::NOT_FOUND;
using gubbins::advisor::StaticRead;
using gubbins::advisor::unread_text;
using gubbins::advisor::UnreadCall;
using gubbins::test::Scene;
using gubbins::test::scene;

namespace {

constexpr LineRange WHOLE{ 1, 100000 };

/// The mark over all of `source`.
double whole(std::string_view source, Mark mark) {
	return StaticRead::of(source).marks(WHOLE)[mark];
}

/// The mark over the body of a function of a Node2D with these parameters, each line of it indented once more, after
/// the lines `members`.
double in_function(std::string_view parameters, std::string_view body, Mark mark, std::string_view members = "") {
	std::string source =
			"extends Node2D\n" + std::string(members) + "func f(" + std::string(parameters) + "):\n\t";
	for (const char character : body) {
		source += character;
		if (character == '\n') {
			source += '\t';
		}
	}
	return whole(source, mark);
}

} // namespace

TEST_CASE("each mark has one name of its own, which finds it again") {
	std::set<std::string_view> names;
	for (std::size_t index = 0; index < MARK_COUNT; ++index) {
		const Mark mark = static_cast<Mark>(index);
		CHECK(mark_name(mark).starts_with("static."));
		CHECK(mark_named(mark_name(mark)) == mark);
		names.insert(mark_name(mark));
	}
	CHECK(names.size() == MARK_COUNT);
	CHECK(mark_name(Mark::UNTYPED_IN_LOOP) == "static.untyped_in_loop");
	CHECK(mark_name(Mark::TIME_STEPPED) == "static.time_stepped");
	CHECK(mark_name(Mark::NODE_PER_ELEMENT) == "static.node_per_element");
	CHECK_FALSE(mark_named("static.nothing").has_value());
	CHECK_FALSE(mark_named("untyped_in_loop").has_value());
}

TEST_CASE("functions have their lines, their class and whether they run every frame") {
	const StaticRead read = StaticRead::of("extends Node; var other: Inner\n"
										   "func _ready():\n"
										   "\tnever()\n"
										   "func _process(delta):\n"
										   "\tone()\n"
										   "\tself.two()\n"
										   "class Inner:\n"
										   "\tfunc live():\n"
										   "\t\tpass\n"
										   "func one():\n"
										   "\tother.live()\n"
										   "\n"
										   "func two():\n"
										   "\tother.never()\n"
										   "func never():\n"
										   "\tpass\n");
	REQUIRE(read.functions().size() == 6);
	CHECK(read.functions()[1].per_frame_root);
	CHECK(read.functions()[1].lines.first == 4);
	CHECK(read.functions()[1].lines.last == 6);
	CHECK(read.functions()[2].name == "live");
	CHECK(read.functions()[2].owner == "Inner");
	// `other` is an `Inner`, which has a `live` and no `never`.
	CHECK(read.functions()[2].per_frame);
	CHECK(read.functions()[3].per_frame);
	CHECK_FALSE(read.functions()[3].per_frame_root);
	CHECK(read.functions()[4].per_frame);
	CHECK_FALSE(read.functions()[0].per_frame);
	CHECK_FALSE(read.functions()[5].per_frame);
	CHECK(read.function_at(11) == 3);
	CHECK(read.function_at(12) == NOT_FOUND);
	CHECK(read.function_at(1) == NOT_FOUND);
}

TEST_CASE("a function says which step of the frame runs it, and one that both call says both") {
	const StaticRead read = StaticRead::of("func _process(delta):\n"
										   "\tone()\n"
										   "\tshared()\n"
										   "func _physics_process(delta):\n"
										   "\tshared()\n"
										   "func one():\n"
										   "\tpass\n"
										   "func shared():\n"
										   "\tpass\n"
										   "func never():\n"
										   "\tpass\n");
	REQUIRE(read.functions().size() == 5);
	const std::array<bool, 5> process{ true, false, true, true, false };
	const std::array<bool, 5> physics{ false, true, false, true, false };
	for (std::size_t index = 0; index < 5; ++index) {
		CAPTURE(index);
		CHECK(read.functions()[index].in_process_step == process[index]);
		CHECK(read.functions()[index].in_physics_step == physics[index]);
		CHECK(read.functions()[index].per_frame == (process[index] || physics[index]));
	}
}

TEST_CASE("loops have their lines, their depth and what they run over") {
	const StaticRead read = StaticRead::of("func f():\n"
										   "\tfor a: int in range(1, n):\n"
										   "\t\twhile b < a and cat:\n"
										   "\t\t\td()\n"
										   "\t\te()\n"
										   "\tfor g in h: i()\n");
	REQUIRE(read.loops().size() == 3);
	CHECK(read.loops()[0].iterated == "range(1, n)");
	CHECK(read.loops()[0].depth == 1);
	CHECK(read.loops()[0].lines.last == 5);
	CHECK(read.loops()[1].iterated == "b < a and cat");
	CHECK(read.loops()[1].depth == 2);
	CHECK(read.loops()[1].lines.last == 4);
	CHECK(read.loops()[2].iterated == "h");
	CHECK(read.loops()[2].depth == 1);
	CHECK(read.loops()[2].lines.last == 6);
}

TEST_CASE("a scope runs from its begin to its own end") {
	SUBCASE("an early exit's end is not the scope's") {
		const StaticRead read = StaticRead::of("func f():\n"
											   "\tGubbinsScope.begin(&\"ant\")\n"
											   "\tif bee:\n"
											   "\t\tGubbinsScope.end()\n"
											   "\t\treturn\n"
											   "\tc()\n"
											   "\tGubbinsScope.end_with(d)\n");
		REQUIRE(read.scopes().size() == 1);
		CHECK(read.scopes()[0].name == "ant");
		CHECK(read.scopes()[0].lines.first == 2);
		CHECK(read.scopes()[0].lines.last == 7);
		CHECK(read.scopes()[0].closed);
	}
	SUBCASE("scopes nest, and a constant names one") {
		const StaticRead read = StaticRead::of("const INNER: StringName = &\"in\"\n"
											   "func f(who):\n"
											   "\tGubbinsScope.begin(\"out\")\n"
											   "\tfor ant in bee:\n"
											   "\t\tGubbinsScope.begin_for(INNER, who.at(1, 2))\n"
											   "\t\tGubbinsScope.end()\n"
											   "\tGubbinsScope.end()\n"
											   "\tGubbinsScope.begin(\"x\" + y)\n");
		REQUIRE(read.scopes().size() == 3);
		CHECK(read.scopes()[0].name == "out");
		CHECK(read.scopes()[0].lines.last == 7);
		CHECK_FALSE(read.scopes()[0].in_loop);
		CHECK(read.scopes()[0].subject.empty());
		CHECK(read.scopes()[1].name == "in");
		CHECK(read.scopes()[1].name_text == "INNER");
		CHECK(read.scopes()[1].subject == "who.at(1, 2)");
		CHECK(read.scopes()[1].lines.last == 6);
		CHECK(read.scopes()[1].in_loop);
		CHECK(read.scopes()[2].name.empty());
		CHECK(read.scopes()[2].name_text == "\"x\" + y");
		CHECK_FALSE(read.scopes()[2].closed);
	}
	SUBCASE("two alternative begins share one end, and a scope that only exits early ends there") {
		const StaticRead read = StaticRead::of("func f():\n"
											   "\tif ant:\n"
											   "\t\tGubbinsScope.begin(&\"ant\")\n"
											   "\telse:\n"
											   "\t\tGubbinsScope.begin(&\"bee\")\n"
											   "\tGubbinsScope.end()\n"
											   "\tGubbinsScope.begin(&\"c\")\n"
											   "\tif ant:\n"
											   "\t\tGubbinsScope.end()\n"
											   "\tbee()\n");
		REQUIRE(read.scopes().size() == 3);
		CHECK(read.scopes()[0].lines.last == 6);
		CHECK(read.scopes()[1].lines.last == 6);
		CHECK(read.scopes()[2].lines.last == 9);
		CHECK(read.scopes()[2].closed);
	}
}

TEST_CASE("untyped_in_loop counts each mention of an untyped variable in a loop") {
	const Mark mark = Mark::UNTYPED_IN_LOOP;
	CHECK(in_function("", "for i in 3:\n\tvar ant = i\n\tant += 1", mark) == 2);
	CHECK(in_function("", "for i in 3:\n\tvar ant := i\n\tvar b: int = ant\n\tb += 1", mark) == 0);
	// Outside the loop, and in a `for`'s own line, nothing counts; a `while`'s condition does.
	CHECK(in_function("ant", "ant += 1\nfor i in ant.b():\n\tpass", mark) == 0);
	CHECK(in_function("ant", "while ant:\n\tpass", mark) == 1);
	// A loop over an untyped variable or a plain container gives an untyped element.
	CHECK(in_function("ant: Array", "for b in ant:\n\tb.c()", mark) == 1);
	CHECK(in_function("ant: Array[int]", "for b in ant:\n\tb.c()", mark) == 0);
	CHECK(in_function("ant: Array", "for b: Node in ant:\n\tb.c()", mark) == 0);
	// `Variant` is no type, a member's name after a dot is not the variable, and a local hides a member.
	CHECK(in_function("ant: Variant, b: Node", "for i in 3:\n\tb.ant = ant", mark) == 1);
	CHECK(whole("var ant\nconst B = 1\nfunc f():\n\tfor i in 3:\n\t\tself.ant = B\n", mark) == 1);
	CHECK(whole("var ant\nfunc f(ant: int):\n\tfor i in 3:\n\t\tant = 1\n", mark) == 0);
}

TEST_CASE("variant_containers counts plain containers built and grown, in a loop or not") {
	const Mark mark = Mark::VARIANT_CONTAINERS;
	CHECK(in_function("", "var ant = [1, [2]]\nant[0] = {}", mark) == 3);
	CHECK(in_function("", "var ant: Array[int] = []\nant = []\nant.append(1)", mark) == 0);
	CHECK(in_function("", "var ant := []\nant.append(1)\nant.size()", mark) == 2);
	CHECK(in_function("b: Dictionary", "b.merge(Dictionary())", mark) == 2);
	CHECK(in_function("ant", "match ant:\n\t[1, 2]:\n\t\tpass", mark) == 0);
	CHECK(in_function("ant", "ant.b[0](c[1])", mark) == 0);
	// What takes the literal may give it a type; a constructor or a print does not.
	CHECK(whole("func f() -> Array[int]:\n\treturn [1]\n", mark) == 0);
	CHECK(whole("func f():\n\treturn [1]\n", mark) == 1);
	CHECK(in_function("ant", "ant.points = [1]\nant.bee(1, [2])\ncat([3])", mark) == 0);
	CHECK(in_function("ant", "print([1])", mark) == 1);
}

TEST_CASE("string_building counts formats, joins and conversions, and no arithmetic") {
	const Mark mark = Mark::STRING_BUILDING;
	CHECK(in_function("a", "b = \"%d\" % a", mark) == 1);
	CHECK(in_function("a", "b = a % 3 + a", mark) == 0);
	CHECK(in_function("a", "b = \"x\" + a + \"y\"", mark) == 2);
	CHECK(in_function("a: String", "a += b\na += \"c\"", mark) == 2);
	CHECK(in_function("a: int", "a += b", mark) == 0);
	CHECK(in_function("a", "b(str(a), \", \".join(a), \"{0}\".format(a), String.num(a))", mark) == 4);
	CHECK(in_function("a: String", "a.repeat(2)", mark) == 1);
	// A script or the engine has methods of those names too.
	CHECK(in_function("a", "a.join(b)\na.repeat(2)", mark) == 0);
	CHECK(in_function("a: Array[Enemy]", "a[0].format(b)", mark) == 0);
}

TEST_CASE("engine_calls_in_loop counts the calls that the script shows to be the engine's") {
	const Mark mark = Mark::ENGINE_CALLS_IN_LOOP;
	CHECK(in_function("a: Node2D", "for i in 3:\n\ta.show()\n\tadd_child(a)\n\t$Ant/B.queue_free()", mark) == 4);
	// Values, constructors, global functions, the script's own functions and the scopes are not the engine's.
	CHECK(in_function("a: Vector3", "for i in 3:\n\ta.length()\n\tb = Vector3(sqrt(i), int(i), 0)\n\tf(range(3))\n"
									"\tsuper.g()\n\tGubbinsScope.elements(a.show())",
				  mark) == 0);
	CHECK(in_function("a: Node2D", "a.show()", mark) == 0);
	// A node's transform property is a call into the engine, unless the script has a variable of that name.
	CHECK(in_function("a: Node2D", "for i in 3:\n\ta.position.x = 1\n\ta.speed = 1", mark) == 1);
	CHECK(whole("class Ant:\n\tvar position: int\nfunc f(a: Ant):\n\tfor i in 3:\n\t\ta.position = 1\n", mark) == 0);
	// A rectangle has a position, and no part in the engine.
	CHECK(in_function("a: Rect2", "for i in 3:\n\ta.position = b", mark) == 0);
}

TEST_CASE("the engine's methods are in order, each once, so that each is found") {
	const auto names = gubbins::advisor::engine_methods();
	const auto unordered = std::adjacent_find(names.begin(), names.end(),
			[](std::string_view left, std::string_view right) { return left >= right; });
	CHECK(unordered == names.end());
	for (const std::string_view name : { "accept_event", "add_child", "body_get_state", "free", "set_position" }) {
		CAPTURE(std::string(name));
		CHECK(gubbins::advisor::is_engine_method(name));
	}
	for (const std::string_view name : { "", "_process", "think", "zzz" }) {
		CAPTURE(std::string(name));
		CHECK_FALSE(gubbins::advisor::is_engine_method(name));
	}
}

TEST_CASE("a call of another script's code is an unread call, and no engine call") {
	const std::string_view body = "for enemy in ant:\n\tenemy.think(1)\n\tant[0].think(2)\n\tenemy.show()";
	const std::string_view nodes = "ant: Array[Node2D]";
	CHECK(in_function(nodes, body, Mark::UNREAD_CALLS) == 2);
	CHECK(in_function(nodes, body, Mark::ENGINE_CALLS_IN_LOOP) == 1);
	CHECK(in_function(nodes, body, Mark::ENGINE_CALL_SHARE) == doctest::Approx(100.0 / 3.0));
	// A function of the script it extends, and `super`; but not an engine's, a value's or the script's own.
	CHECK(in_function("ant", "forage(ant)\nsuper()\nsuper.forage()\nsuper.queue_free()", Mark::UNREAD_CALLS) == 3);
	CHECK(in_function("ant: Array", "f(ant)\nant.append(sqrt(2))\nadd_child(ant)\nTimer.new()", Mark::UNREAD_CALLS) ==
			0);
	// The script has a `think` of its own, but the call is another object's.
	CHECK(whole("func f(ant):\n\tant.think()\nfunc think():\n\tpass\n", Mark::UNREAD_CALLS) == 1);
	CHECK(whole("func f(ant):\n\tself.think()\nfunc think():\n\tpass\n", Mark::UNREAD_CALLS) == 0);
}

TEST_CASE("the engine's API gives a class its methods, its bases' and what they give") {
	using gubbins::advisor::engine_class;
	using gubbins::advisor::engine_class_has;
	using gubbins::advisor::engine_result;
	const auto instance = engine_class("MultiMeshInstance3D");
	REQUIRE(instance.has_value());
	CHECK(engine_class_has(*instance, "set_multimesh"));
	CHECK(engine_class_has(*instance, "look_at")); // Node3D's
	CHECK(engine_class_has(*instance, "free")); // Object's
	CHECK_FALSE(engine_class_has(*instance, "body_get_state"));
	CHECK_FALSE(engine_class_has(*instance, "think"));
	const auto mesh = engine_result(*instance, "multimesh");
	REQUIRE(mesh.has_value());
	CHECK(mesh->type == engine_class("MultiMesh"));
	CHECK_FALSE(mesh->elements);
	const auto children = engine_result(*instance, "get_children");
	REQUIRE(children.has_value());
	CHECK(children->type == engine_class("Node"));
	CHECK(children->elements);
	const auto position = engine_result(*instance, "position");
	REQUIRE(position.has_value());
	CHECK(position->gives == gubbins::advisor::EngineGives::VALUE);
	CHECK_FALSE(position->elements);
	const auto groups = engine_result(*instance, "get_groups");
	REQUIRE(groups.has_value());
	CHECK(groups->gives == gubbins::advisor::EngineGives::VALUE);
	CHECK(groups->elements);
	CHECK_FALSE(engine_result(*instance, "get_meta").has_value()); // a Variant
	CHECK_FALSE(engine_result(*instance, "queue_free").has_value()); // nothing
	CHECK(engine_class("PhysicsServer3D").has_value());
	CHECK_FALSE(engine_class("Enemy").has_value());
	CHECK_FALSE(engine_class("").has_value());
}

TEST_CASE("a call is the engine's where the script says that the engine has it") {
	const auto of_engine = [](const std::string &before, const std::string &call) {
		const std::string source = before + "func f():\n\t" + call + "\n";
		CAPTURE(source);
		const gubbins::advisor::Marks marks = StaticRead::of(source).marks(WHOLE);
		const bool engine = marks[Mark::ENGINE_CALL_SHARE] > 0;
		CHECK(engine != (marks[Mark::UNREAD_CALLS] > 0));
		return engine;
	};
	// By the script itself, by a class of the engine, and by a declared, an inferred and a given type.
	CHECK(of_engine("extends Node2D\n", "queue_redraw()"));
	CHECK(of_engine("extends Node2D\n", "self.queue_redraw()"));
	CHECK(of_engine("extends Node2D\n", "super.queue_redraw()"));
	CHECK(of_engine("class_name A extends Node2D\n", "queue_redraw()"));
	CHECK(of_engine("", "RenderingServer.free_rid(a)"));
	CHECK(of_engine("var a: ImageTexture\n", "a.update(b)"));
	CHECK(of_engine("var a: ImageTexture\n", "self.a.update(b)"));
	CHECK(of_engine("@onready var a := $B as Sprite2D\n", "a.set_frame(1)"));
	CHECK(of_engine("var a := Timer.new()\n", "a.start()"));
	CHECK(of_engine("var a := b()\nfunc b() -> Timer:\n\tpass\n", "a.start()"));
	CHECK(of_engine("var a: Array[Timer] = []\n", "a[0].start()"));
	CHECK(of_engine("var a: Array[Timer] = []\n", "for b in a: b.start()"));
	CHECK(of_engine("var a: Array[Timer] = []\n", "a.back().start()"));
	CHECK(of_engine("var a: Dictionary[int, Timer] = {}\n", "a[1].start()"));
	CHECK(of_engine("var a: MultiMeshInstance3D\n", "a.multimesh.set_instance_color(1, b)"));
	CHECK(of_engine("extends Node\n", "for b in get_children(): b.queue_free()"));
	CHECK(of_engine("extends MultiMeshInstance3D\n", "multimesh.set_instance_color(1, b)"));
	CHECK(of_engine("class_name A extends Node\n", "(get_node(b) as Sprite2D).set_frame(1)"));
	CHECK(of_engine("", "var a := $B as Timer; a.start()"));
	// By a type that is not the engine's, one whose class has no such method, or none known.
	CHECK_FALSE(of_engine("var a: Enemy\n", "a.update(b)"));
	CHECK_FALSE(of_engine("var a: Enemy\n", "a.queue_free()"));
	CHECK_FALSE(of_engine("var a := Enemy.new()\n", "a.update(b)"));
	CHECK_FALSE(of_engine("", "Autoload.update(b)"));
	CHECK_FALSE(of_engine("var a: Timer\n", "a.update(b)"));
	CHECK_FALSE(of_engine("var a\n", "a.update(b)"));
	CHECK_FALSE(of_engine("var a = Timer.new()\n", "a.start()"));
	CHECK_FALSE(of_engine("var a: Array = []\n", "a[0].step()"));
	CHECK_FALSE(of_engine("var a: Timer\n", "a.owner.b.step()"));
	// By the script itself where it extends another script, or a class that has no such method: that one may have its
	// own.
	CHECK_FALSE(of_engine("extends Enemy\n", "queue_redraw()"));
	CHECK_FALSE(of_engine("extends Enemy\n", "self.queue_redraw()"));
	CHECK_FALSE(of_engine("extends Enemy\n", "super.queue_redraw()"));
	CHECK_FALSE(of_engine("extends \"res://enemy.gd\"\n", "queue_redraw()"));
	CHECK_FALSE(of_engine("extends Node\n", "queue_redraw()"));
	CHECK_FALSE(of_engine("", "queue_redraw()"));
}

TEST_CASE("a call that may be the engine's is no engine call, but says that there may be one") {
	const std::string_view body = "for b in ant:\n\tb.update(1)\n\tb.position = c\n\tb.set_position(c)";
	CHECK(in_function("ant, c", body, Mark::ENGINE_CALLS_IN_LOOP) == 0);
	CHECK(in_function("ant, c", body, Mark::POSSIBLE_ENGINE_CALLS_IN_LOOP) == 3);
	CHECK(in_function("ant, c", body, Mark::ENGINE_CALL_SHARE) == 0);
	CHECK(in_function("ant, c", body, Mark::NODE_PER_ELEMENT) == 0);
	CHECK(in_function("ant, c", body, Mark::UNREAD_CALLS) == 2);
	CHECK(in_function("ant: Array[Enemy]", "for b in ant:\n\tb.update(1)", Mark::ENGINE_CALLS_IN_LOOP) == 0);
	CHECK(in_function("ant: Array[Node3D]", "for b in ant:\n\tb.position = c", Mark::ENGINE_CALL_SHARE) ==
			doctest::Approx(100.0));
	// Known or not, a property of an object may be the engine's; a part of a value and an inner class's variable are not.
	const Mark possible = Mark::POSSIBLE_ENGINE_CALLS_IN_LOOP;
	CHECK(in_function("ant: Label, c", "for i in 3:\n\tant.text = c", possible) == 1);
	CHECK(in_function("ant, c", "for i in 3:\n\tc = ant.health", possible) == 1);
	CHECK(in_function("", "for i in 3:\n\tposition.x += 1.0", possible) == 1);
	CHECK(in_function("ant: PackedVector3Array, c: Color", "for b in ant:\n\tc.r = b.x + Vector3.UP.y", possible) == 0);
	CHECK(whole("class Ant:\n\tvar age := 0\nfunc f(ants: Array[Ant]):\n\tfor ant in ants:\n\t\tant.age += 1\n",
				  possible) == 0);
	CHECK(in_function("ant", "ant.health = 1", possible) == 0);
}

TEST_CASE("a call that runs what its name does not say is not read, whatever it is made on") {
	const auto unread = [](std::string_view parameters, std::string_view body) {
		CAPTURE(std::string(body));
		CHECK(in_function(parameters, body, Mark::ENGINE_CALL_SHARE) == 0);
		return in_function(parameters, body, Mark::UNREAD_CALLS);
	};
	for (const std::string_view body : { "call(&\"live\")", "self.callv(&\"live\", b)", "call_deferred(&\"live\")",
				 "emit_signal(&\"died\")", "propagate_call(&\"live\")" }) {
		CHECK(unread("", body) == 1);
	}
	CHECK(unread("ant: Node2D", "ant.call(&\"live\")") == 1);
	CHECK(unread("ant: Node2D", "ant.propagate_call(&\"live\")") == 1);
	CHECK(unread("ant: SceneTree", "ant.call_group(&\"ants\", &\"live\")") == 1);
	CHECK(unread("ant: Callable", "ant.call()") == 1);
	CHECK(unread("ant: Callable", "ant.call_deferred()") == 1);
	CHECK(unread("ant: Signal", "ant.emit()") == 1);
	CHECK(unread("ant: Button", "ant.pressed.emit()") == 1);
	CHECK(unread("ant", "ant.call()") == 1);
	// A container that runs a callable for its elements; its other methods run nothing.
	CHECK(unread("ant: Array[int]", "ant.sort_custom(b)\nant.map(b)\nant.sort()") == 2);
	// The script's own function of such a name is read.
	CHECK(whole("func f():\n\temit()\nfunc emit():\n\tpass\n", Mark::UNREAD_CALLS) == 0);
	// A signal is a result only where it is given one.
	CHECK(in_function("ant: Signal", "ant.emit()", Mark::CPU_READS_RESULT) == 0);
	CHECK(in_function("ant: Signal", "ant.emit(1)", Mark::CPU_READS_RESULT) == 1);
	CHECK(in_function("", "emit_signal(&\"died\")", Mark::CPU_READS_RESULT) == 0);
	CHECK(in_function("", "emit_signal(&\"died\", max(1, 2))", Mark::CPU_READS_RESULT) == 1);
}

TEST_CASE("a method of a value's name is a value's only where the script says so") {
	const Mark mark = Mark::UNREAD_CALLS;
	CHECK(in_function("ant", "ant.find(1)\nant.move_toward(b, 1)\nant.clear()", mark) == 3);
	CHECK(in_function("ant: Enemy", "ant.move_toward(b, 1)", mark) == 1);
	CHECK(in_function("ant: Array", "ant.find(1)\nant[0].normalized()", mark) == 1);
	// Known by its type, by what gives it, and by an operator.
	for (const std::string_view body : { "var b := Vector3(1, 2, 3)\nb.normalized()", "(ant - Vector2.ONE).length()",
				 "position.distance_to(ant)", "global_position.direction_to(ant).angle()", "lerp(ant, ant, 0.5).length()",
				 "var b := ant * 2.0\nb.length()", "var b := ant + ant\nb.length()", "for b in 3:\n\tstr(b).pad_zeros(2)",
				 "get_viewport_rect().size.length()", "PackedVector2Array([ant])[0].length()", "[ant].size()",
				 "for b in PackedVector2Array([ant]):\n\tb.length()", "var b = []\nb.size()" }) {
		CAPTURE(std::string(body));
		CHECK(in_function("ant: Vector2", body, mark) == 0);
	}
}

TEST_CASE("a call on an object of an inner class is read there, and in what that extends") {
	const std::string source = "class Bug extends Node2D:\n"
							   "\tfunc _init():\n"
							   "\t\tpass\n"
							   "\tfunc live():\n"
							   "\t\tif old:\n"
							   "\t\t\tpass\n"
							   "class Ant extends Bug:\n"
							   "\tvar age := 0: set = grow\n"
							   "\tvar size := Vector2.ZERO\n"
							   "class Stray extends Enemy:\n"
							   "\tpass\n"
							   "func f(ant: Ant, stray: Stray, any):\n\t";
	const auto marks = [&source](std::string_view body) {
		return StaticRead::of(source + std::string(body) + "\n").marks(LineRange{ 12, 20 });
	};
	CHECK(marks("ant.live()")[Mark::BRANCH_SHARE] == doctest::Approx(50.0));
	CHECK(marks("ant.live()")[Mark::UNREAD_CALLS] == 0);
	CHECK(marks("ant.queue_redraw()")[Mark::ENGINE_CALL_SHARE] == doctest::Approx(100.0));
	CHECK(marks("ant.size.length()")[Mark::UNREAD_CALLS] == 0);
	CHECK(marks("Ant.new()")[Mark::UNREAD_CALLS] == 0);
	// Another object's `live` is not known for this one.
	CHECK(marks("any.live()")[Mark::BRANCH_SHARE] == 0);
	CHECK(marks("any.live()")[Mark::UNREAD_CALLS] == 1);
	CHECK(marks("stray.queue_redraw()")[Mark::UNREAD_CALLS] == 1);
	CHECK(marks("Stray.new()")[Mark::UNREAD_CALLS] == 1);
	CHECK(marks("Enemy.new()")[Mark::UNREAD_CALLS] == 1);
	// A variable that runs code of its own as it is written.
	CHECK(marks("ant.age = 1")[Mark::UNREAD_CALLS] == 1);
	CHECK(whole("var ant := 0:\n\tset(value):\n\t\tant = value\nfunc f():\n\tant = 1\n", Mark::UNREAD_CALLS) == 1);
}

TEST_CASE("a cost scope's marks leave out the scopes inside it, with what only they call") {
	const StaticRead read = StaticRead::of("extends Node; var state := 0\n"
										   "func _process(delta):\n"
										   "\tGubbinsScope.begin(&\"outer\")\n"
										   "\tfor a in 3:\n"
										   "\t\tstate = a\n"
										   "\t\tGubbinsScope.begin(&\"inner\")\n"
										   "\t\tonly_inner()\n"
										   "\t\tshared()\n"
										   "\t\tuse(state)\n"
										   "\t\tGubbinsScope.end()\n"
										   "\t\tshared()\n"
										   "\tGubbinsScope.end()\n"
										   "func only_inner():\n"
										   "\tenemy.think()\n"
										   "func shared():\n"
										   "\tadd_child(b)\n"
										   "\tGubbinsScope.begin(&\"called\")\n"
										   "\tenemy.fly()\n"
										   "\tGubbinsScope.end()\n");
	REQUIRE(read.scopes().size() == 3);
	// The whole of its lines has the three calls, and the engine's once.
	CHECK(unread_text(read.unread_calls(read.scopes()[0].lines)) ==
			"use (line 9), enemy.think (line 14), enemy.fly (line 18)");
	const gubbins::advisor::Marks outer = read.marks_of_scope(0);
	CHECK(read.unread_calls_of_scope(0).empty());
	CHECK(outer[Mark::UNREAD_CALLS] == 0);
	CHECK(outer[Mark::ENGINE_CALLS_IN_LOOP] == 1);
	// What the scope inside it reads is read outside its own work.
	CHECK(outer[Mark::CPU_READS_RESULT] == 1);
	CHECK(unread_text(read.unread_calls_of_scope(1)) == "use (line 9), enemy.think (line 14)");
	CHECK(unread_text(read.unread_calls_of_scope(2)) == "enemy.fly (line 18)");

	// Two ways to begin the same work are not one inside the other.
	const StaticRead either = StaticRead::of("func f():\n"
											 "\tif ant:\n"
											 "\t\tGubbinsScope.begin(&\"ant\")\n"
											 "\telse:\n"
											 "\t\tGubbinsScope.begin(&\"bee\")\n"
											 "\tenemy.think()\n"
											 "\tGubbinsScope.end()\n");
	REQUIRE(either.scopes().size() == 2);
	CHECK(either.marks_of_scope(0)[Mark::UNREAD_CALLS] == 1);
	CHECK(either.marks_of_scope(1)[Mark::UNREAD_CALLS] == 1);
}

TEST_CASE("each advisor scene but the script to fix reads whole, its engine calls known for what they are") {
	using Case = std::pair<std::string, std::string>;
	for (const Case &it : { Case{ "do_less_work", "props.turn" }, Case{ "gpu_compute", "particles.step" },
				 Case{ "gpu_vertex", "grass.sway" }, Case{ "gpu_fragment", "picture.ripple" },
				 Case{ "native_cpp", "foragers.live" }, Case{ "engine_bound", "bodies.sync" } }) {
		CAPTURE(it.first);
		CHECK(scene(it.first, it.second).marks[Mark::UNREAD_CALLS] == 0);
	}
}

TEST_CASE("the unread calls of a hot path are named with those of what it calls, each name once") {
	const StaticRead read = StaticRead::of("func f(ant):\n"
										   "\tant.think()\n"
										   "\tg(ant)\n"
										   "func g(ant):\n"
										   "\tant.think()\n"
										   "\tant.home().rest()\n"
										   "func h(ant):\n"
										   "\tant.fly()\n");
	CHECK(unread_text(read.unread_calls(LineRange{ 1, 3 })) == "ant.think (line 2), ant.home (line 6), rest (line 6)");
	CHECK(unread_text(read.unread_calls(LineRange{ 2, 2 })) == "ant.think (line 2)");
	CHECK(unread_text({}).empty());
	const std::vector<UnreadCall> many(9, UnreadCall{ "ant", 1 });
	const std::string text = unread_text(many);
	CHECK(text.ends_with(", ..."));
	CHECK(std::count(text.begin(), text.end(), '(') == 8);
}

TEST_CASE("the lines of a source are cut by the numbers that its reading gives") {
	using gubbins::advisor::source_lines;
	CHECK(source_lines("a\nb\nc\nd", LineRange{ 2, 3 }, 10) == "b\nc\n");
	CHECK(source_lines("a\nb\nc\nd", LineRange{ 2, 9 }, 10) == "b\nc\nd\n");
	CHECK(source_lines("a\nb\nc\nd", LineRange{ 1, 4 }, 2) == "a\nb\n");
	CHECK(source_lines("a\n\nc", LineRange{ 2, 3 }, 10) == "\nc\n");
	CHECK(source_lines("a", LineRange{ 5, 6 }, 10).empty());
}

TEST_CASE("the shares are of the operations in the loops, or of all where there is no loop") {
	// In the loop: one engine call, one other call, two arithmetic operators (the unary minus is none), one branch.
	const std::string_view body =
			"ant.show()\nant.show()\nfor idx in 3:\n\tif idx:\n\t\tant.show(Vector2(-idx, idx * 2 + 1))";
	CHECK(in_function("ant: Node2D", body, Mark::ENGINE_CALL_SHARE) == doctest::Approx(20.0));
	CHECK(in_function("ant", body, Mark::ARITHMETIC_SHARE) == doctest::Approx(40.0));
	CHECK(in_function("ant", body, Mark::BRANCH_SHARE) == doctest::Approx(20.0));
	CHECK(in_function("ant", "ant.show()\nb = 1 if ant else 2", Mark::BRANCH_SHARE) == doctest::Approx(50.0));
	CHECK(in_function("ant", "match ant:\n\t1:\n\t\tpass\n\t_:\n\t\tant.show()", Mark::BRANCH_SHARE) ==
			doctest::Approx(200.0 / 3.0));
	CHECK(std::isnan(in_function("ant", "pass", Mark::ENGINE_CALL_SHARE)));
}

TEST_CASE("node_lookups counts paths, unique names and searches of the tree") {
	const std::string_view body = "get_node(a).b()\n%Name.c()\n$\"d e\".f()\na.find_child(\"g\")\nb = a % c";
	CHECK(in_function("a: Node", body, Mark::NODE_LOOKUPS) == 4);
	// A graph of the game may have a `get_node` too, and so may the script that this one extends.
	CHECK(in_function("a", "a.get_node(1)", Mark::NODE_LOOKUPS) == 0);
	CHECK(whole("extends Graph\nfunc f():\n\tget_node(1)\n", Mark::NODE_LOOKUPS) == 0);
}

TEST_CASE("nested_same counts a loop over what an enclosing loop runs over") {
	const Mark mark = Mark::NESTED_SAME;
	CHECK(in_function("ant: Array", "for b in ant:\n\tfor c in ant:\n\t\tpass", mark) == 1);
	CHECK(in_function("ant: Array", "for b in ant.size() - 1:\n\tfor c in range(b + 1, len(ant)):\n\t\tpass", mark) ==
			1);
	CHECK(in_function("ant: Array", "for b in ant:\n\tpass\nfor c in ant:\n\tpass", mark) == 0);
	CHECK(in_function("ant: Array, dog: Array", "for b in ant:\n\tfor c in dog:\n\t\tpass", mark) == 0);
	CHECK(in_function("", "for b in get_children():\n\tfor c in get_children():\n\t\tpass", mark) == 1);
	// A grid's side may be a variable, and what has no type may be one.
	CHECK(in_function("side: int", "for b in side:\n\tfor c in side:\n\t\tpass", mark) == 0);
	CHECK(in_function("side", "for b in range(side):\n\tfor c in range(side):\n\t\tpass", mark) == 0);
	CHECK(in_function("ant", "for b in 8:\n\tfor c in 8:\n\t\tpass", mark) == 0);
	CHECK(whole("const MOST := 8\nfunc f():\n\tfor b in MOST:\n\t\tfor c in MOST:\n\t\t\tpass\n", mark) == 0);

	// The loop around a call counts where the hot path holds that loop.
	const StaticRead read = StaticRead::of("var ant: Array[Node]\n"
										   "func f():\n"
										   "\tfor b in ant:\n"
										   "\t\tnearest(b)\n"
										   "func nearest(b):\n"
										   "\tfor c in ant:\n"
										   "\t\tpass\n");
	CHECK(read.marks(LineRange{ 3, 4 })[mark] == 1);
	CHECK(read.marks_of_lines(LineRange{ 3, 4 })[mark] == 0);
	CHECK(read.marks(LineRange{ 6, 7 })[mark] == 0);
	// Two lists of one name, the caller's and the callee's.
	CHECK(whole("func f(ant: Array, dog: Array):\n\tfor b in ant:\n\t\tg(dog)\nfunc g(ant: Array):\n\tfor c in ant:\n"
				"\t\tpass\n",
				  mark) == 0);
}

TEST_CASE("time_stepped counts the steps of a value that is a function of time") {
	const Mark mark = Mark::TIME_STEPPED;
	const auto stepped = [](std::string_view parameters, std::string_view body) {
		CAPTURE(std::string(body));
		return in_function(parameters, body, Mark::TIME_STEPPED, "var a := 0.0\nvar b := 2.0\nvar way := []\n");
	};
	CHECK(stepped("delta", "a += b * delta") == 1);
	CHECK(stepped("delta", "for i in 3:\n\tway[i].x -= delta") == 1);
	CHECK(stepped("delta", "a = fmod(a + delta, 1.0)") == 1);
	CHECK(stepped("delta, node: Node3D", "node.rotate_y(b * delta)") == 1);
	CHECK(stepped("delta", "rotate(b * delta)") == 1);
	CHECK(stepped("", "$A.rotation.y += get_process_delta_time()") == 1);
	CHECK(whole("var a := 0.0\nfunc _process(step):\n\ta += step\n", mark) == 1);
	// No delta; a rate that the function changes; a value it also sets; an amount that names the value.
	CHECK(stepped("step", "a += step") == 0);
	CHECK(stepped("delta", "b *= 0.9\na += b * delta") == 0);
	CHECK(stepped("delta", "a -= delta\nif a < 0:\n\ta = 1") == 0);
	CHECK(stepped("delta", "a += a * delta") == 0);
	CHECK(stepped("delta", "a = b * delta") == 0);
	CHECK(stepped("delta", "a = a - b * delta") == 1);
	CHECK(stepped("delta", "self.a = wrapf(a + delta, 0.0, TAU)") == 1);
	CHECK(stepped("delta", "for i in 3:\n\tway[i].x = way[i].x + delta") == 1);
	// A step towards a target rests on where the value was, not on the time alone.
	for (const std::string_view towards :
			{ "a = a.lerp(b, 5 * delta)", "a = lerp(a, b, delta)", "a = lerpf(a, b, 1.0 - exp(-delta))",
					"a = move_toward(a, b, delta)", "a = a.move_toward(b, delta)", "a = a + (b - a) * delta",
					"a = a * 0.9 + delta", "a = b + a * delta", "a = clampf(a + delta, 0.0, 1.0)",
					"a = fmod(a + delta, a)", "a = fmod(a + delta, 1.0) * 2.0", "a = a + delta if b else a",
					"a += delta if b else 0.0", "way[i] = way[j] + delta" }) {
		CHECK(stepped("delta", towards) == 0);
	}
}

TEST_CASE("a step whose amount comes from the value through other variables is no function of time") {
	const Mark mark = Mark::TIME_STEPPED;
	const std::string members = "var a := 0.0\nvar b := 2.0\nvar unit: Node2D\nvar target := Vector2.ZERO\n";
	const auto stepped = [&members](std::string_view body) {
		CAPTURE(std::string(body));
		return in_function("delta", body, Mark::TIME_STEPPED, members);
	};
	CHECK(stepped("var dir := (target - unit.position).normalized()\nunit.position += dir * b * delta") == 0);
	CHECK(stepped("var gap := target - unit.position\nvar dir := gap.normalized()\nunit.position += dir * delta") == 0);
	CHECK(stepped("var gap := b - a\na += gap * delta") == 0);
	CHECK(stepped("var gap\ngap = b - a\na += gap * delta") == 0);
	CHECK(stepped("var dir := target - global_position\nposition += dir * delta") == 0);
	CHECK(stepped("unit.translate((target - unit.position) * delta)") == 0);
	CHECK(stepped("for gap in [b - a]:\n\ta += gap * delta") == 0);
	// Nor is one by what a call, a node or a caller gives, which may come from it or change.
	CHECK(stepped("a += pace() * delta") == 0);
	CHECK(stepped("a += randf() * delta") == 0);
	CHECK(stepped("a += $Slider.value * delta") == 0);
	CHECK(stepped("a += unit.rotation * delta") == 0);
	CHECK(stepped("unit.position += velocity * delta") == 0);
	CHECK(in_function("delta, pace", "a += pace * delta", mark, members) == 0);
	// Locals that rest on the time alone do not take it away.
	CHECK(stepped("var pace := b * 2.0\nvar step := pace * delta\na += step") == 1);
	CHECK(stepped("var dir := target.normalized()\nunit.position += dir * delta") == 1);
}

TEST_CASE("a step that does not always run, or that something else steers, is no function of time") {
	const Mark mark = Mark::TIME_STEPPED;
	const std::string members = "var a := 0.0\nvar b := 2.0\n";
	const auto stepped = [&members](std::string_view body) {
		CAPTURE(std::string(body));
		return in_function("delta", body, Mark::TIME_STEPPED, members);
	};
	CHECK(stepped("if busy:\n\ta += delta") == 0);
	CHECK(stepped("if b: return\na += delta") == 0);
	CHECK(stepped("while busy:\n\ta += delta") == 0);
	CHECK(stepped("for i in 3:\n\tif b: continue\n\ta += delta") == 0);
	CHECK(stepped("for i in 3:\n\tif b: break\na += delta") == 1);
	CHECK(stepped("var c := 0.0\nc += delta") == 0); // starts afresh
	// A member that only the setup writes is steady; one that another function writes is not.
	const std::string step = members + "func f(delta):\n\ta += b * delta\n";
	CHECK(whole(step + "func _ready():\n\ta = 1\n\tb = 3\n", mark) == 1);
	CHECK(whole(step + "func turn():\n\tb = 3\n", mark) == 0);
	CHECK(whole(step + "func reset():\n\ta = 0\n", mark) == 0);
	// What the script extends may write a variable of its own.
	CHECK(whole("extends Enemy\nfunc f(delta):\n\tangle += delta\n", mark) == 0);
	CHECK(whole("extends Node2D\nfunc f(delta):\n\trotation += delta\n", mark) == 1);
}

TEST_CASE("pixel_loop, instance_writes and allocations_in_loop count their calls") {
	const std::string_view pixels = "a.get_pixel(0, 0)\nfor i in 3:\n\ta.set_pixelv(b, a.get_pixel(i, 0))";
	CHECK(in_function("a: Image", pixels, Mark::PIXEL_LOOP) == 2);
	CHECK(in_function("a", pixels, Mark::PIXEL_LOOP) == 0);
	CHECK(in_function("a: MultiMeshInstance3D",
				  "a.multimesh.set_instance_color(0, b)\nfor i in 3:\n\ta.multimesh.set_instance_transform(i, b)\n"
				  "a.multimesh.buffer = c\nRenderingServer.multimesh_set_buffer(d, c)",
				  Mark::INSTANCE_WRITES) == 3);
	CHECK(in_function("a",
				  "a.set_instance_color(0, b)\nfor i in 3:\n\ta.set_instance_transform(i, b)\na.multimesh.buffer = c\n"
				  "RenderingServer.multimesh_set_buffer(d, c)",
				  Mark::INSTANCE_WRITES) == 1); // the server's alone is known
	const std::string_view made = "a.new()\nfor i in 3:\n\ta.new()\n\ta.instantiate()\n\ta.duplicate()";
	CHECK(in_function("a: PackedScene", made, Mark::ALLOCATIONS_IN_LOOP) == 3);
	CHECK(in_function("a: Array", "for i in 3:\n\ta.duplicate()", Mark::ALLOCATIONS_IN_LOOP) == 0);
}

TEST_CASE("cpu_reads_result counts the results that the script's logic reads outside the hot path") {
	const Mark mark = Mark::CPU_READS_RESULT;
	const StaticRead read = StaticRead::of("var ant := 0\n"
										   "var b := 0\n"
										   "var c := 0\n"
										   "var mesh: MultiMesh\n"
										   "var label: Label\n"
										   "func f():\n"
										   "\tvar d := 0\n"
										   "\tant += 1\n"
										   "\tb = ant\n"
										   "\tc = 1\n"
										   "\td = 2\n"
										   "\tlabel.text = \"x\"\n"
										   "\tg(d)\n"
										   "\tmesh.set_buffer(c)\n"
										   "func g(e):\n"
										   "\tant = b\n"
										   "\tant = b\n"
										   "\tlabel.show()\n"
										   "func _draw():\n"
										   "\tdraw(c)\n");
	// `b` (read twice, one result) and `d`; `ant` is only written outside, `c` only drawn, and `label` never changes.
	CHECK(read.marks(LineRange{ 8, 12 })[mark] == 2);
	// With the call on line 13 in the hot path, what `g` reads is inside it.
	CHECK(read.marks(LineRange{ 8, 13 })[mark] == 0);
	CHECK(read.marks_of_lines(LineRange{ 8, 13 })[mark] == 1);

	CHECK(in_function("ant", "if ant:\n\treturn 1\nchanged.emit(ant)\nreturn", mark) == 2);
	// A called function's return gives its value to the hot path itself.
	CHECK(StaticRead::of("func f():\n\tg()\nfunc g():\n\treturn 1\n").marks(LineRange{ 1, 2 })[mark] == 0);
}

TEST_CASE("public_results counts the members written that other scripts may read") {
	const Mark mark = Mark::PUBLIC_RESULTS;
	const std::string members = "var ant := 0\nvar _bee := 0\nvar cat: Image\nfunc f():\n";
	CHECK(whole(members + "\tant += 1\n\tant = 2\n\t_bee = 1\n", mark) == 1);
	CHECK(whole(members + "\tvar dog := ant\n\tdog = 1\n", mark) == 0);
	// A picture is a result, though no assignment changes it.
	CHECK(whole(members + "\tcat.set_pixel(0, 0, ant)\n", mark) == 1);
	CHECK(whole(members + "\tcat.get_pixel(0, 0)\n", mark) == 0);
	// What the script's own logic reads is still counted by the writes alone.
	CHECK(whole(members + "\tcat.set_pixel(0, 0, 1)\n", Mark::CPU_READS_RESULT) == 0);
	// Nor does this script show who reads a variable of what it extends, another object's, or its caller's list.
	CHECK(whole(members + "\tscore += 1\n", mark) == 1);
	CHECK(whole(members + "\tenemy.health = 1\n", mark) == 1);
	CHECK(whole("func f(out: Array):\n\tout[0] = 1\n\tout.append(2)\n", mark) == 1);
	CHECK(whole("func f(out: Label, place: Vector2):\n\tout.text = \"x\"\n\tplace.x = 1\n", mark) == 0);
}

TEST_CASE("node_per_element counts the loops that place a node for each element") {
	const Mark mark = Mark::NODE_PER_ELEMENT;
	const std::string_view nodes = "ant: Array[Node3D]";
	CHECK(in_function(nodes, "for b in ant:\n\tb.position = c\n\tb.rotate_y(1)", mark) == 1);
	CHECK(in_function(nodes, "for i in 3:\n\tant[i].position.x = c", mark) == 1);
	CHECK(in_function(nodes, "for i in 3:\n\tvar b := ant[i]\n\tb.set_position(c)", mark) == 1);
	// One node that a loop moves again and again, a node outside any loop, and what is not known for a node.
	CHECK(in_function("ant: Node3D", "for i in 3:\n\tant.position = c", mark) == 0);
	CHECK(in_function("ant: Node3D", "ant.position = c", mark) == 0);
	CHECK(in_function("ant", "for b in ant:\n\tb.position = c\n\tb.rotate_y(1)", mark) == 0);
	CHECK(in_function("ant: Array[Enemy]", "for b in ant:\n\tb.position = c", mark) == 0);
	// A function that a loop calls for each element.
	const StaticRead read =
			StaticRead::of("func f(ant):\n\tfor b in ant:\n\t\tg(b)\nfunc g(b: Node3D):\n\tb.position = c\n");
	CHECK(read.marks(LineRange{ 2, 3 })[mark] == 1);
	CHECK(read.marks(LineRange{ 5, 5 })[mark] == 0);
}

TEST_CASE("loops counts the loops that a hot path runs, not the one it is in") {
	const StaticRead read = StaticRead::of("func f():\n"
										   "\tfor a in 3:\n"
										   "\t\tGubbinsScope.begin(&\"one\")\n"
										   "\t\tg()\n"
										   "\t\tGubbinsScope.end()\n"
										   "func g():\n"
										   "\tvar b := 1\n"
										   "func h():\n"
										   "\tGubbinsScope.begin(&\"two\")\n"
										   "\tf()\n"
										   "\twhile busy:\n"
										   "\t\tpass\n"
										   "\tGubbinsScope.end()\n");
	REQUIRE(read.scopes().size() == 2);
	CHECK(read.marks_of_scope(0)[Mark::LOOPS] == 0);
	CHECK(read.marks_of_scope(1)[Mark::LOOPS] == 2);
}

TEST_CASE("a hot path takes in what it calls, each line once") {
	const StaticRead read = StaticRead::of("func f(ant):\n"
										   "\tfor b in 3:\n"
										   "\t\tg(ant)\n"
										   "\tg(ant)\n"
										   "func g(ant: Node2D):\n"
										   "\tant.show()\n"
										   "\tif ant:\n"
										   "\t\tg(ant)\n"
										   "\t\tf(ant)\n");
	// `g` runs in a loop, though it is also called outside one, and the two that call each other end.
	CHECK(read.marks(LineRange{ 1, 4 })[Mark::ENGINE_CALLS_IN_LOOP] == 1);
	CHECK(read.marks(LineRange{ 4, 4 })[Mark::ENGINE_CALLS_IN_LOOP] == 1);
	CHECK(read.marks_of_lines(LineRange{ 1, 4 })[Mark::ENGINE_CALLS_IN_LOOP] == 0);
	CHECK(read.marks_of_lines(LineRange{ 6, 6 })[Mark::ENGINE_CALL_SHARE] == doctest::Approx(100.0));
	CHECK(std::isnan(read.marks(LineRange{ 50, 60 })[Mark::ENGINE_CALL_SHARE]));
}

TEST_CASE("a malformed script gives what can be read") {
	const StaticRead read = StaticRead::of("func f(a\n\tfor");
	CHECK_FALSE(read.is_complete());
	for (const std::string_view source :
			{ "func", "func f(", "for", "\tfor in :", "func f():\n\tfor", "func f():\n\tfor x in", "func f():\n\tvar",
					"func f():\n\tself.", "func f():\n\t.x = 1", "func f():\n\tGubbinsScope.begin(", "class",
					"class A:", "func f():\n\tfor i in range(", "func f():\n\tfor i in range():\n\t\tpass",
					"func f():\n\t= 1", "func f():\n\tGubbinsScope.end()", "func f():\n\tx.(1)", "static", "@a(",
					"func f():\n\t+" }) {
		CAPTURE(source);
		CHECK_NOTHROW(StaticRead::of(source).marks(WHOLE));
	}
}

TEST_CASE("the do_less_work scene steps few nodes by the time, with nothing for a port") {
	const Scene it = scene("do_less_work", "props.turn");
	CHECK(it.scope.subject == "prop");
	CHECK(it.scope.in_loop);
	CHECK(it.marks[Mark::TIME_STEPPED] == 1);
	CHECK(it.marks[Mark::NODE_PER_ELEMENT] == 1);
	CHECK(it.marks[Mark::ENGINE_CALLS_IN_LOOP] == 1);
	CHECK(it.marks[Mark::ENGINE_CALL_SHARE] == doctest::Approx(100.0 / 3.0));
	CHECK(it.marks[Mark::LOOPS] == 0); // a call a prop
	CHECK(it.marks[Mark::INSTANCE_WRITES] == 0);
	CHECK(it.marks[Mark::PIXEL_LOOP] == 0);
	CHECK(it.marks[Mark::UNTYPED_IN_LOOP] == 0);
}

TEST_CASE("the script_fix scene is an untyped search of all by all that looks nodes up as it goes") {
	const Scene it = scene("script_fix", "units.nearest");
	CHECK(it.marks[Mark::NESTED_SAME] == 1);
	CHECK(it.marks[Mark::NODE_LOOKUPS] == 2);
	CHECK(it.marks[Mark::ENGINE_CALLS_IN_LOOP] == 2);
	CHECK(it.marks[Mark::UNTYPED_IN_LOOP] == 19);
	CHECK(it.marks[Mark::CPU_READS_RESULT] == 1);
	CHECK(it.marks[Mark::TIME_STEPPED] == 0);
	CHECK(it.marks[Mark::INSTANCE_WRITES] == 0);
}

TEST_CASE("the gpu_compute scene is arithmetic from its own last state, read by the drawing alone") {
	const Scene it = scene("gpu_compute", "particles.step");
	CHECK(it.marks[Mark::INSTANCE_WRITES] == 1);
	CHECK(it.marks[Mark::CPU_READS_RESULT] == 0);
	CHECK(it.marks[Mark::TIME_STEPPED] == 0);
	CHECK(it.marks[Mark::ENGINE_CALLS_IN_LOOP] == 0);
	CHECK(it.marks[Mark::POSSIBLE_ENGINE_CALLS_IN_LOOP] == 0);
	CHECK(it.marks[Mark::PUBLIC_RESULTS] == 0);
	CHECK(it.marks[Mark::LOOPS] == 1);
	CHECK(it.marks[Mark::ARITHMETIC_SHARE] == doctest::Approx(1000.0 / 11.0));
	CHECK(it.marks[Mark::BRANCH_SHARE] == doctest::Approx(100.0 / 11.0));
	CHECK(it.marks[Mark::UNTYPED_IN_LOOP] == 0);
	CHECK(it.marks[Mark::NODE_PER_ELEMENT] == 0);
}

TEST_CASE("the gpu_vertex scene sets each instance's transform from the time, read by the drawing alone") {
	const Scene it = scene("gpu_vertex", "grass.sway");
	CHECK(it.marks[Mark::INSTANCE_WRITES] == 1);
	CHECK(it.marks[Mark::TIME_STEPPED] == 1);
	CHECK(it.marks[Mark::CPU_READS_RESULT] == 0);
	CHECK(it.marks[Mark::PUBLIC_RESULTS] == 0);
	CHECK(it.marks[Mark::BRANCH_SHARE] == 0);
	CHECK(it.marks[Mark::ARITHMETIC_SHARE] == doctest::Approx(600.0 / 9.0));
	CHECK(it.marks[Mark::PIXEL_LOOP] == 0);
	CHECK(it.marks[Mark::NODE_PER_ELEMENT] == 0);
}

TEST_CASE("the gpu_fragment scene reads and writes each pixel, and its grid is no search") {
	const Scene it = scene("gpu_fragment", "picture.ripple");
	CHECK(it.marks[Mark::PIXEL_LOOP] == 2);
	CHECK(it.marks[Mark::CPU_READS_RESULT] == 0);
	CHECK(it.marks[Mark::PUBLIC_RESULTS] == 0);
	CHECK(it.marks[Mark::TIME_STEPPED] == 1);
	CHECK(it.marks[Mark::NESTED_SAME] == 0);
	CHECK(it.marks[Mark::INSTANCE_WRITES] == 0);
	CHECK(it.marks[Mark::ARITHMETIC_SHARE] == doctest::Approx(1200.0 / 14.0));
}

TEST_CASE("the native_cpp scene branches over its own state, with a result read on the same frame") {
	const Scene it = scene("native_cpp", "foragers.live");
	// The work is in the inner class's function, which the scope's loop calls.
	CHECK(it.marks[Mark::BRANCH_SHARE] == doctest::Approx(800.0 / 26.0));
	CHECK(it.marks[Mark::ARITHMETIC_SHARE] == doctest::Approx(1600.0 / 26.0));
	CHECK(it.marks[Mark::ENGINE_CALL_SHARE] == 0);
	CHECK(it.marks[Mark::CPU_READS_RESULT] == 1);
	CHECK(it.marks[Mark::TIME_STEPPED] == 0);
	CHECK(it.marks[Mark::UNTYPED_IN_LOOP] == 0);
	CHECK(it.marks[Mark::NODE_LOOKUPS] == 0);
	CHECK(it.marks[Mark::INSTANCE_WRITES] == 0);
	CHECK(it.marks[Mark::ALLOCATIONS_IN_LOOP] == 0);
}

TEST_CASE("the engine_bound scene is almost all engine calls, with no step to take first") {
	const Scene it = scene("engine_bound", "bodies.sync");
	CHECK(it.marks[Mark::ENGINE_CALL_SHARE] == doctest::Approx(75.0));
	CHECK(it.marks[Mark::ENGINE_CALLS_IN_LOOP] == 3);
	CHECK(it.marks[Mark::UNTYPED_IN_LOOP] == 0);
	CHECK(it.marks[Mark::VARIANT_CONTAINERS] == 0);
	CHECK(it.marks[Mark::STRING_BUILDING] == 0);
	CHECK(it.marks[Mark::NODE_LOOKUPS] == 0);
	CHECK(it.marks[Mark::NESTED_SAME] == 0);
	CHECK(it.marks[Mark::TIME_STEPPED] == 0);
	CHECK(it.marks[Mark::NODE_PER_ELEMENT] == 0);
	CHECK(it.marks[Mark::INSTANCE_WRITES] == 0);
}
