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

/// `body` with each of its lines indented once more.
std::string indented(std::string_view body) {
	std::string text = "\t";
	for (const char character : body) {
		text += character;
		if (character == '\n') {
			text += '\t';
		}
	}
	return text + "\n";
}

/// The mark over the body of a function of a Node2D with these parameters, after the lines `members`.
double in_function(std::string_view parameters, std::string_view body, Mark mark, std::string_view members = "") {
	return whole("extends Node2D\n" + std::string(members) + "func f(" + std::string(parameters) + "):\n" + indented(body),
			mark);
}

/// The steps by the time in the body of a Node2D's `_process(delta)`, after the lines `members`.
double stepped(std::string_view members, std::string_view body, std::string_view after = "") {
	const std::string source = "extends Node2D\n" + std::string(members) + "func _process(delta: float) -> void:\n" +
			indented(body) + std::string(after);
	CAPTURE(source);
	return whole(source, Mark::TIME_STEPPED);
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
	// A conditional's may be given a type, wherever it stands, and a constant's is made once.
	CHECK(in_function("ant", "var bee: Array[int] = [1] if ant else [2]", mark) == 0);
	CHECK(in_function("", "const BEE = [1, [2]]", mark) == 0);
	CHECK(in_function("", "self.bee = [1]\ncat = {}", mark, "var bee: Array[int]\nvar cat: Dictionary\n") == 1);
	CHECK(in_function("", "bee = [1]", mark) == 0); // of what it extends
	// Untyped, it is a container only where nothing may give it another value.
	CHECK(in_function("", "var bee = []\nbee = ant()\nbee.append(1)", mark) == 1);
	CHECK(in_function("bee = []", "bee.append(1)", mark) == 0);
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
	// Nor is a method that is no value's own, though it is called on one.
	CHECK(in_function("ant: Button, c", "for i in 3:\n\tant.pressed.connect(c)", possible) == 2);
	CHECK(in_function("ant: Signal, c", "for i in 3:\n\tant.connect(c)", possible) == 1);
	CHECK(in_function("ant: Vector2", "for i in 3:\n\tant.length()", possible) == 0);
	// A name with a capital that nothing declares may be a variable of what the script extends, or another script's; an
	// enumeration of its own is none.
	CHECK(in_function("ant: int", "for i in 3:\n\tant = SPEED", possible) == 1);
	CHECK(in_function("ant: int", "for i in 3:\n\tant = Settings.SPEED", possible) == 1);
	CHECK(in_function("ant: int", "for i in 3:\n\tant = State.REST + FAST + MultiMesh.TRANSFORM_3D", possible,
				  "enum State { REST, LIVE }\nenum { SLOW, FAST = 3 }\n") == 0);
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
	CHECK(in_function("ant, bee", "var cat := ant + bee\ncat.find(1)", mark) == 1);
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
	// A variable that runs code of its own as it is written, one that the class inherits too.
	CHECK(whole(source + "\tpass\nclass Queen extends Ant:\n\tfunc g():\n\t\tage = 2\n", Mark::UNREAD_CALLS) == 1);
	CHECK(whole(source + "\tpass\nclass Queen extends Ant:\n\tpass\nfunc g(queen: Queen):\n\tqueen.age = 2\n",
				  Mark::UNREAD_CALLS) == 1);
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

TEST_CASE("an operator is arithmetic where it can join no texts and no lists") {
	const auto arithmetic = [](std::string_view expression) {
		CAPTURE(std::string(expression));
		return in_function("a, b, i: int, v: Vector2, s: String, l: Array[int]", "c = " + std::string(expression),
				Mark::ARITHMETIC_SHARE);
	};
	for (const std::string_view numbers : { "a * b", "a - b", "a / b", "i + a", "a + i", "a + 1", "a * 2 + b", "a + b * 2",
				 "a + -b", "v.x + a", "l[0] + a", "(a * b) + a", "i % a", "a + v.length()", "sqrt(a)" }) {
		CHECK(arithmetic(numbers) > 0);
	}
	for (const std::string_view either : { "a + b", "s + s", "a % b", "s % i", "l + l", "a + str(b)", "a + s.to_upper()",
				 "\"a\" + \"b\"", "(\"%d\" % -i) + b" }) {
		CHECK_FALSE(arithmetic(either) > 0);
	}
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
	// Each call may give another list.
	CHECK(in_function("", "for b in get_children():\n\tfor c in get_children():\n\t\tpass", mark) == 0);
	// A grid's side may be a variable, and what has no type may be one.
	CHECK(in_function("side: int", "for b in side:\n\tfor c in side:\n\t\tpass", mark) == 0);
	CHECK(in_function("side", "for b in range(side):\n\tfor c in range(side):\n\t\tpass", mark) == 0);
	CHECK(in_function("ant", "for b in 8:\n\tfor c in 8:\n\t\tpass", mark) == 0);
	CHECK(whole("const MOST := 8\nfunc f():\n\tfor b in MOST:\n\t\tfor c in MOST:\n\t\t\tpass\n", mark) == 0);

	// A loop in a function that a loop calls does not count: the two may run over two lists of one name.
	CHECK(whole("var ant: Array[Node]\nfunc f():\n\tfor b in ant:\n\t\tg()\nfunc g():\n\tfor c in ant:\n\t\tpass\n", mark) ==
			0);
	CHECK(whole("func f(ant: Array, dog: Array):\n\tfor b in ant:\n\t\tg(dog)\nfunc g(ant: Array):\n\tfor c in ant:\n"
				"\t\tpass\n",
				  mark) == 0);
}

TEST_CASE("nested_same needs one list, and an inner loop that runs whole") {
	const auto nested = [](std::string_view parameters, std::string_view body, std::string_view members = "") {
		CAPTURE(std::string(body));
		return in_function(parameters, body, Mark::NESTED_SAME, members);
	};
	// A sum of what has no type may be a number.
	CHECK(nested("w, h", "for x in range(w + h):\n\tfor y in range(w + h):\n\t\tpass") == 0);
	CHECK(nested("", "for x in _w + _high:\n\tfor y in _w + _high:\n\t\tpass", "var _w\nvar _high\n") == 0);
	// Untyped, it is a list only where nothing may give it another value.
	const std::string_view twice = "for b in _all:\n\tfor c in _all:\n\t\tpass";
	CHECK(nested("", twice, "var _all = []\n") == 1);
	CHECK(nested("", twice, "var _all = []\nfunc g():\n\t_all = 8\n") == 0);
	CHECK(nested("all = []", "for b in all:\n\tfor c in all:\n\t\tpass") == 0);
	CHECK(nested("", "for b in all:\n\tfor c in all:\n\t\tpass", "var all = []\n") == 0);
	// Given anew between the two, by the loop itself or by what it may call.
	CHECK(nested("ant: Array", "for b in ant:\n\tant = b.near\n\tfor c in ant:\n\t\tpass") == 0);
	const std::string_view calls = "for b in _all:\n\tg()\n\tfor c in _all:\n\t\tpass";
	CHECK(nested("", calls, "var _all: Array = []\nfunc g():\n\tpass\n") == 1);
	CHECK(nested("", calls, "var _all: Array = []\nfunc g():\n\t_all = []\n") == 0);
	CHECK(nested("", twice, "var _all: Array = []\nfunc g():\n\t_all = []\n") == 1);
	CHECK(nested("", twice, "var _all: Array:\n\tget: return []\n") == 0);
	// One that is left early, skipped, or starts anywhere.
	CHECK(nested("ant: Array", "for b in ant:\n\tfor c in ant:\n\t\tif c: continue") == 1);
	for (const std::string_view body : { "for b in ant:\n\tfor c in ant:\n\t\tif c: break",
				 "for b in ant:\n\tfor c in ant:\n\t\tif c: return", "for b in ant:\n\tif b: continue\n\tfor c in ant:\n\t\tpass",
				 "for b in ant:\n\tif bee:\n\t\tfor c in ant:\n\t\t\tpass", "for b in ant:\n\tfor c in ant:\n\t\tpass\n\tbreak",
				 "for b in ant:\n\tfor c in range(ant.size() - 1, ant.size()):\n\t\tpass",
				 "for b in ant:\n\tfor c in range(0, ant.size(), 100):\n\t\tpass",
				 "for b in ant:\n\tvar f := func():\n\t\tfor c in ant:\n\t\t\tpass" }) {
		CHECK(nested("ant: Array", body) == 0);
	}
}

TEST_CASE("time_stepped counts the steps of a variable that is a function of time") {
	const std::string members = "const RATE := 3.0\nvar _a := 0.0\nvar _b := 2.0\nvar _at := Vector3.ZERO\n"
								"var _way := PackedVector3Array()\nvar _turns := PackedFloat32Array()\nvar _index := 1\n";
	for (const std::string_view body : {
				 "_a += delta",
				 "_a += _b * delta",
				 "self._a -= delta * RATE",
				 "_a = _a - _b * delta",
				 "_a = fmod(_a + delta, 1.0)",
				 "self._a = wrapf(_a + delta, 0.0, TAU)",
				 "_a += get_process_delta_time()",
				 "_a += -_b * sin(RATE) * (delta / 2.0)",
				 "_at.y += delta",
				 "_turns[2] += delta",
				 "_turns[_index] += delta",
				 "for i in 3:\n\t_way[i].x -= delta",
				 "for i in _turns.size():\n\t_turns[i] += _way[i].x * delta",
				 "var pace := _b * 2.0\nvar step := pace * delta\n_a += step",
				 "for i in 3:\n\tif busy: break\n_a += delta",
				 "_a += delta\nif busy: return",
				 "_a += \\\n\t\tdelta * (_b +\n\t\tRATE)",
				 "_a += delta # _a = 0",
				 "print(\"\"\"\n_a = 0\nreturn\n\"\"\")\n_a += delta",
		 }) {
		CAPTURE(std::string(body));
		CHECK(stepped(members, body) == 1);
	}
	CHECK(whole("extends Node\nvar _a := 0.0\nfunc _physics_process(step):\n\t_a += step\n", Mark::TIME_STEPPED) == 1);
	// The setup writes it before the first frame.
	CHECK(stepped(members, "_a += _b * delta", "func _ready():\n\t_a = 1\n\t_b = 3\n") == 1);
	CHECK(stepped(members, "_turns[0] += delta", "func _ready():\n\t_turns.append(1.0)\n\t_turns = [1.0]\n") == 1);
}

TEST_CASE("a step by what is not the time alone is no function of time") {
	const std::string members = "var _a := 0.0\nvar _b := 2.0\nvar _at := Vector3.ZERO\nvar _unit: Node2D\n"
								"var _untyped = pace()\nvar _way := PackedFloat32Array()\nvar _list: Array[float] = []\n";
	for (const std::string_view body : {
				 // No delta, more than one, one in a function or a divisor, or a sum with anything.
				 "_a += _b", "_a += delta * delta", "_a += sin(delta)", "_a += _b / delta", "_a += delta + _b",
				 "_a = _b * delta", "_a *= delta", "_a += delta if busy else 0.0", "_a += (delta if busy else 0.0)",
				 // A step towards a target rests on where the value was.
				 "_a = lerp(_a, _b, delta)", "_a = lerpf(_a, _b, 1.0 - exp(-delta))", "_a = move_toward(_a, _b, delta)",
				 "_a = _a + (_b - _a) * delta", "_a = _a * 0.9 + delta", "_a = _b + _a * delta", "_a += _a * delta",
				 "_a = clampf(_a + delta, 0.0, 1.0)", "_a = fmod(_a + delta, _a)", "_a = fmod(_a + delta, 1.0) * 2.0",
				 "var gap := _b - _a\n_a += gap * delta", "for gap in [_b - _a]:\n\t_a += gap * delta",
				 "_way[0] = _way[1] + delta",
				 // What a call, a node, a caller, another script or an untyped value gives.
				 "_a += pace() * delta", "_a += randf() * delta", "_a += $Slider.value * delta",
				 "_a += _unit.rotation * delta", "_a += velocity * delta", "_a += rotation * delta",
				 "_a += Settings.pace * delta", "_a += PACE * delta", "_a += Pace.of(1) * delta", "_a += _untyped * delta",
				 "_a += _list.pick_random() * delta", "_a += _list.pop_back() * delta",
				 "_a += await soon() * delta",
				 // A delta or a rate that the function changes.
				 "delta *= 0.5\n_a += delta", "delta = minf(delta, 0.1)\n_a += delta", "_b *= 0.9\n_a += _b * delta",
				 "var pace := 1.0\nif busy:\n\tpace = 2.0\n_a += pace * delta",
				 "var step := delta\nstep = 0.0\n_a += step",
				 "var pace := [1.0]\npace.append(2.0)\n_a += pace[0] * delta" }) {
		CAPTURE(std::string(body));
		CHECK(stepped(members, body) == 0);
	}
	// Another function's delta, and a parameter that only has its name.
	CHECK(whole("var _a := 0.0\nfunc f(delta):\n\t_a += delta\n", Mark::TIME_STEPPED) == 0);
	CHECK(whole("extends Node\nvar _a := 0.0\nfunc _process(_step):\n\t_a += delta\n", Mark::TIME_STEPPED) == 0);
}

TEST_CASE("only a variable that is the script's own alone is a function of time") {
	// A place or an angle of a node: the engine, a parent or an animation may move it.
	for (const std::string_view body : { "rotation += delta", "self.rotation += delta", "position.x += delta",
				 "_unit.rotation += delta", "_unit.rotate(delta)", "rotate(delta)", "$A.rotation += delta",
				 "_units[0].position.x += delta" }) {
		CHECK(stepped("var _unit: Node2D\nvar _units: Array[Node2D] = []\n", body) == 0);
	}
	CHECK(stepped("var a := 0.0\n", "a += delta") == 0); // Other scripts may write it.
	CHECK(stepped("static var _a := 0.0\n", "_a += delta") == 0); // Each instance steps it.
	CHECK(stepped("", "_a += delta") == 0);
	CHECK(stepped("", "var _a := 0.0\n_a += delta") == 0); // Starts afresh.
	CHECK(stepped("var _a := 0.0\n", "var _a := 0.0\n_a += delta") == 0);
	// A `set` or a `get`, in the block of its own or on its line, or of the class that it is inherited from.
	CHECK(stepped("var _a := 0.0:\n\tset(value):\n\t\t_a = minf(value, 1.0)\n", "_a += delta") == 0);
	CHECK(stepped("var _a := 0.0: set = _store\n", "_a += delta") == 0);
	CHECK(stepped("var _a := 0.0: get = _load\n", "_a += delta") == 0);
	CHECK(stepped("var _b := 1.0: get = _load\nvar _a := 0.0\n", "_a += _b * delta") == 0);
	const std::string inner = "class Bug extends Node:\n\tvar _a := 0.0";
	const std::string ant = "class Ant extends Bug:\n\tfunc _process(delta):\n\t\t_a += delta\n";
	CHECK(whole(inner + ": set = _store\n" + ant, Mark::TIME_STEPPED) == 0);
	CHECK(whole(inner + "\n" + ant, Mark::TIME_STEPPED) == 1);
	// A container that has another holder, an element that is not the same one each time, and one of an unknown part.
	const std::string way = "var _way := PackedFloat32Array()\nvar _next := 0\nvar _other: PackedFloat32Array\n";
	CHECK(stepped(way, "_way[_next] += delta") == 1);
	CHECK(stepped(way, "_way[_next] += delta\n_next += 1") == 0);
	CHECK(stepped(way, "_way[randi() % 3] += delta") == 0);
	CHECK(stepped(way, "_way[0] += delta", "func f():\n\treset(_way)\n") == 0);
	// Its writes leave the size of an array, but may add to a dictionary.
	CHECK(stepped(way, "for i in _way.size():\n\t_way[i] += delta") == 1);
	CHECK(stepped("var _way: Dictionary[int, float] = {}\n", "for i in _way.size():\n\t_way[i] += delta") == 0);
	CHECK(stepped(way, "for i in _way.size():\n\t_way[i] += delta", "func f():\n\t_way.append(1.0)\n") == 0);
	CHECK(stepped(way, "_way[0] += delta", "func f():\n\tvar way := _way\n\tway[0] = 1.0\n") == 0);
	CHECK(stepped(way, "_way[0] += delta", "func f():\n\t_way.fill(0.0)\n") == 0);
	CHECK(stepped(way, "_way[0] += delta", "func _ready():\n\t_way = _other\n") == 0);
	CHECK(stepped("var _way: Array = []\n", "_way[0].x += delta") == 0);
}

TEST_CASE("a step that does not run once a frame is no function of time") {
	const std::string members = "var _a := 0.0\nvar _b := 2.0\nvar _many: Array[int] = []\n";
	for (const std::string_view body : { "if busy:\n\t_a += delta", "if _b: return\n_a += delta",
				 "if busy: pass\nelse: _a += delta", "while busy:\n\t_a += delta", "match _b + 1.0:\n\t1:\n\t\t_a += delta",
				 "await soon()\n_a += delta", "for i in 3:\n\tif _b: continue\n\t_a += delta",
				 "for i in 3:\n\t_a += delta\n\tif _b: break", "for i in 3:\n\t_a += delta\n\tif _b > 0:\n\t\treturn",
				 "for i in 3:\n\t_a += delta\n\tfor j in 3:\n\t\tif _b: return", "for i in many():\n\t_a += delta",
				 "var f := func(): _a += delta\nf.call()", "var f := func():\n\t_a += delta\nf.call()",
				 "run(func():\n\t_a += delta\n)" }) {
		CAPTURE(std::string(body));
		CHECK(stepped(members, body) == 0);
	}
	// A lambda leaves only itself.
	CHECK(stepped(members, "var f := func(): return 1\n_a += delta") == 1);
	CHECK(stepped(members, "run(func():\n\treturn 1\n)\n_a += delta") == 1);
	CHECK(stepped(members, "for i in _many:\n\t_a += delta") == 1);
	CHECK(stepped(members, "for i in _many:\n\t_a += delta", "func f():\n\t_many.append(1)\n") == 0);
	// What calls the function too, or stops the engine's own calls.
	CHECK(stepped(members, "_a += delta", "func f():\n\t_process(0.5)\n") == 0);
	CHECK(stepped(members, "_a += delta", "func f():\n\tcall(&\"_process\", 0.5)\n") == 0);
	CHECK(stepped(members, "_a += delta", "func f():\n\tset_process(false)\n") == 0);
	CHECK(stepped(members, "_a += delta", "func f():\n\tprocess_mode = PROCESS_MODE_DISABLED\n") == 0);
	CHECK(whole("extends RefCounted\nvar _a := 0.0\nfunc _process(delta):\n\t_a += delta\n", Mark::TIME_STEPPED) == 0);
}

TEST_CASE("a step of a variable that something else may write is no function of time") {
	const std::string members = "var _a := 0.0\nvar _b := 2.0\nvar _at := Vector2.ZERO\n";
	const std::string_view step = "_a += _b * delta";
	for (const std::string_view after : { "func f():\n\t_a = 0\n", "func f():\n\t_b = 3\n",
				 "func f(other):\n\tother._a = 1\n", "func f():\n\tif busy: _b *= 2\n",
				 "func f():\n\tset(\"_a\", 1)\n", "func f():\n\tset_deferred(&\"_b\", 1)\n",
				 "func f(name):\n\tset(name, 1)\n", "func f():\n\tcreate_tween().tween_property(self, \"_a\", 1.0, 1.0)\n",
				 "func f():\n\tcreate_tween().tween_property(self, ^\"_at:x\", 1.0, 1.0)\n\t_b = 1\n",
				 "var speed: float:\n\tset(value):\n\t\t_b = value\n", "var c := func(): _a = 0\n",
				 "func _ready():\n\tpressed.connect(func(): _a = 0)\n",
				 "func _ready():\n\tpressed.connect(func():\n\t\t_a = 0\n\t)\n",
				 "func _ready():\n\tawait soon()\n\t_a = 0\n", "func _ready():\n\t_a = 1\nfunc f():\n\t_ready()\n",
				 "func _ready():\n\t_a = 1\nfunc f():\n\trequest_ready()\n",
				 "func _enter_tree():\n\t_a = 0\n", "class Other:\n\tfunc f(it):\n\t\tit._a = 0\n" }) {
		CHECK(stepped(members, step, after) == 0);
	}
	CHECK(stepped(members, "_at.x += delta", "func f():\n\tcreate_tween().tween_property(self, ^\"_at:x\", 1.0, 1.0)\n") ==
			0);
	CHECK(stepped(members, "_a += delta", "func f(name):\n\tset(name, 1)\n") == 0);
	CHECK(stepped(members, "_a += delta\n_a -= delta") == 0);
	CHECK(stepped(members, "_a += delta\nif _a > 1.0:\n\t_a = 0.0") == 0);
	CHECK(stepped(members, "_at.x += delta\n_at = Vector2.ZERO") == 0);
	// A name that stands elsewhere for no write, and a text that is no name.
	CHECK(stepped(members, step, "func f():\n\tprint(_a, \"_a = 0\", other._b)\n\tset(\"other\", _a)\n") == 1);
}

TEST_CASE("time_placed counts the writes of a place that comes from the time alone") {
	const std::string members = "extends Node2D\nvar _time := 0.0\nvar _state := PackedFloat32Array()\n"
								"var _roots := PackedVector2Array()\nvar _grass: MultiMesh\nvar _units: Array[Node2D] = []\n"
								"func _process(delta: float) -> void:\n\t_time += delta\n";
	const auto placed = [&members](std::string_view body, std::string_view after = "") {
		const std::string source = members + indented(body) + std::string(after);
		CAPTURE(source);
		return whole(source, Mark::TIME_PLACED);
	};
	CHECK(placed("for i in 3:\n\tvar lean := sin(_time + _roots[i].x)\n\t_grass.set_instance_transform_2d(i, "
				 "Transform2D(lean, _roots[i]))") == 1);
	CHECK(placed("_grass.buffer = PackedFloat32Array([_time, _time * 2.0])") == 1);
	CHECK(placed("for i in 3:\n\t_units[i].position = _roots[i] * _time") == 1);
	CHECK(placed("for unit in _units:\n\tunit.set_rotation(_time)") == 1);
	CHECK(placed("f()", "func f():\n\tfor unit in _units:\n\t\tunit.rotation = _time\n") == 1);
	// Not from the time, or not from it alone.
	CHECK(placed("for unit in _units:\n\tunit.rotation = 1.0") == 0);
	CHECK(placed("for unit in _units:\n\tunit.rotation += _time") == 0);
	CHECK(placed("for unit in _units:\n\tunit.rotate(_time)") == 0);
	CHECK(placed("for unit in _units:\n\tunit.rotation = _time\n\tunit.position = unit.position * 2.0") == 0);
	CHECK(placed("for unit in _units:\n\tunit.rotation = _time + randf()") == 0);
	CHECK(placed("for i in 3:\n\t_state[i] *= 0.9\n\t_grass.set_instance_color(i, Color(_state[i], _time, 0.0))") == 0);
	CHECK(placed("_grass.buffer = _state") == 0);
	CHECK(placed("for unit in _units:\n\tunit.rotation = _time", "func f():\n\t_time = 0.0\n") == 0);
}

TEST_CASE("pixel_loop and instance_writes count the calls that work on another element each time") {
	const std::string_view pixels = "a.get_pixel(0, 0)\nfor x in 3:\n\tfor y in range(4):\n\t\tvar at := Vector2i(x, y)\n"
									"\t\ta.set_pixelv(at, a.get_pixel(x, y))";
	CHECK(in_function("a: Image", pixels, Mark::PIXEL_LOOP) == 2);
	CHECK(in_function("a", pixels, Mark::PIXEL_LOOP) == 0);
	// One pixel again and again, one of each object, and one that a caller names.
	CHECK(in_function("a: Image", "for i in 3:\n\ta.get_pixel(0, 0)", Mark::PIXEL_LOOP) == 0);
	CHECK(in_function("a: Image, all: Array[Vector2i]", "for at in all:\n\ta.get_pixelv(at)", Mark::PIXEL_LOOP) == 0);
	CHECK(whole("func f(a: Image):\n\tfor x in 3:\n\t\tg(a, x)\nfunc g(a: Image, x: int):\n\ta.get_pixel(x, 0)\n",
				  Mark::PIXEL_LOOP) == 0);
	CHECK(in_function("a: MultiMeshInstance3D",
				  "a.multimesh.set_instance_color(0, b)\nfor i in 3:\n\ta.multimesh.set_instance_transform(i, b)\n"
				  "\ta.multimesh.set_instance_transform(0, b)\n"
				  "\tRenderingServer.multimesh_instance_set_color(d, i, b)\n"
				  "a.multimesh.buffer = c\nRenderingServer.multimesh_set_buffer(d, c)",
				  Mark::INSTANCE_WRITES) == 4);
	CHECK(in_function("a",
				  "a.set_instance_color(0, b)\nfor i in 3:\n\ta.set_instance_transform(i, b)\na.multimesh.buffer = c\n"
				  "RenderingServer.multimesh_set_buffer(d, c)",
				  Mark::INSTANCE_WRITES) == 1); // the server's alone is known
}

TEST_CASE("allocations_in_loop counts what is shown to make an object") {
	const Mark mark = Mark::ALLOCATIONS_IN_LOOP;
	const std::string_view made = "a.instantiate()\nfor i in 3:\n\tTimer.new()\n\ta.instantiate()\n\ta.duplicate()";
	CHECK(in_function("a: PackedScene", made, mark) == 3);
	CHECK(in_function("a", made, mark) == 1);
	CHECK(in_function("a: Array", "for i in 3:\n\ta.duplicate()", mark) == 0);
	CHECK(in_function("", "for i in 3:\n\tAnt.new()", mark, "class Ant:\n\tpass\n") == 1);
	CHECK(in_function("", "for i in 3:\n\tAnt.new()", mark, "const Ant := preload(\"ant.gd\")\n") == 1);
	// A name that this script does not declare says nothing.
	CHECK(in_function("", "for i in 3:\n\tAnt.new()", mark) == 0);
	CHECK(in_function("", "for i in 3:\n\tpressed.connect(func(): Timer.new())", mark) == 0);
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
	// So do a property's `set` or `get`, a member's lambda, a function that only they call, and a variable's name.
	const auto elsewhere = [](const std::string &after) {
		CAPTURE(after);
		return StaticRead::of("var ant := 0\nfunc f():\n\tant += 1\n" + after).marks(LineRange{ 2, 3 })[Mark::CPU_READS_RESULT];
	};
	CHECK(elsewhere("") == 0);
	CHECK(elsewhere("var bee: int:\n\tget:\n\t\treturn ant\n") == 1);
	CHECK(elsewhere("var bee: int: get = load_it\nfunc load_it():\n\treturn ant\n") == 1);
	CHECK(elsewhere("var bee := func(): return ant\n") == 1);
	CHECK(elsewhere("func g():\n\treturn get(\"ant\")\n") == 1);
	CHECK(elsewhere("func g():\n\tprint(\"an ant\")\n") == 0);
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
	// The last property is what is written, on whatever the ones before it give.
	const std::string nodes = "extends Node\nvar enemy: Node3D\nfunc f(node: Node, label: Label):\n";
	CHECK(whole(nodes + "\tenemy.health = 1\n", mark) == 1);
	CHECK(whole(nodes + "\tnode.owner.health = 1\n", mark) == 1);
	CHECK(whole(nodes + "\tnode.owner.stats[0].x = 1\n", mark) == 1);
	CHECK(whole(nodes + "\tenemy.position.x = 1\n\tlabel.text = \"x\"\n\tnode.owner.name = &\"x\"\n", mark) == 0);
	CHECK(whole("func f(out: Array):\n\tout[0] = 1\n\tout.append(2)\n", mark) == 1);
	CHECK(whole("func f(out: Label, place: Vector2):\n\tout.text = \"x\"\n\tplace.x = 1\n", mark) == 0);
}

TEST_CASE("node_per_element counts the loops that place nodes one by one") {
	const Mark mark = Mark::NODE_PER_ELEMENT;
	const auto placed = [](std::string_view parameters, std::string_view body, std::string_view members = "") {
		CAPTURE(std::string(body));
		return in_function(parameters, body, Mark::NODE_PER_ELEMENT, members);
	};
	const std::string_view nodes = "ant: Array[Node3D]";
	CHECK(placed(nodes, "for b in ant:\n\tb.position = c\n\tb.rotate_y(1)") == 1);
	CHECK(placed(nodes, "for i in 3:\n\tant[i].position.x = c") == 1);
	CHECK(placed(nodes, "for i in 3:\n\tvar b := ant[i]\n\tb.set_position(c)") == 1);
	CHECK(placed("ant: Array", "for i in 3:\n\tvar b := ant[i] as Node3D\n\tb.position = c") == 1);
	CHECK(placed("", "for i in 3:\n\tself._ants[i].look_at(c)", "var _ants: Array[Node3D] = []\n") == 1);
	// One node that a loop moves again and again, a node outside any loop, and what is not known for a node.
	CHECK(placed("ant: Node3D", "for i in 3:\n\tant.position = c") == 0);
	CHECK(placed("ant: Node3D", "for i in 3:\n\tvar b := ant\n\tb.position = c") == 0);
	CHECK(placed("ant: Node3D", "ant.position = c") == 0);
	CHECK(placed(nodes, "for i in 3:\n\tant[0].position = c") == 0);
	CHECK(placed(nodes, "for i in 3:\n\tant[i % 2].position = c") == 0);
	CHECK(placed(nodes, "for b in ant:\n\tb.get_parent_node_3d().position = c") == 0);
	CHECK(placed(nodes, "for b in ant:\n\tb = ant[0]\n\tb.position = c") == 0);
	CHECK(placed(nodes, "for i in 3:\n\tvar b := ant[i]\n\tif c: b = ant[0]\n\tb.position = c") == 0);
	CHECK(placed(nodes, "var i := 0\nwhile i < 3:\n\tant[i].position = c") == 0);
	CHECK(placed("ant", "for b in ant:\n\tb.position = c\n\tb.rotate_y(1)") == 0);
	CHECK(placed("ant: Array[Enemy]", "for b in ant:\n\tb.position = c") == 0);
	CHECK(placed("ant: Array[InputEventMouse]", "for b in ant:\n\tb.position = c") == 0);
	CHECK(placed(nodes, "for i in 3:\n\ti = 0\n\tant[i].position = c") == 0);
	CHECK(placed(nodes, "for b in ant:\n\tvar f := func(): b.position = c") == 0);
	// A function that a loop calls: each call may give it the same node.
	CHECK(whole("func f(ant: Array[Node3D]):\n\tfor b in ant:\n\t\tg(b)\nfunc g(b: Node3D):\n\tb.position = c\n", mark) == 0);
}

TEST_CASE("a name stands for a local only in the block that declares it") {
	// A parameter of a lambda, a local of a block and a loop's variable each hide the member until they end.
	const std::string_view member = "var ant: int\n";
	const Mark untyped = Mark::UNTYPED_IN_LOOP;
	CHECK(in_function("", "for i in 3:\n\tif i > 0:\n\t\tvar ant\n\tant += 1", untyped, member) == 1);
	CHECK(in_function("", "for ant in _all:\n\tpass\nfor i in 3:\n\tant += 1", untyped, "var ant: int\nvar _all\n") == 0);
	CHECK(in_function("", "for i in 3:\n\trun(func(ant): pass, ant)", untyped, member) == 0);
	CHECK(in_function("", "for i in 3:\n\trun(func(ant):\n\t\tpass\n\t)\n\tant += 1", untyped, member) == 0);
	const std::string_view node = "var ant: Node2D\n";
	CHECK(in_function("", "if bee:\n\tvar ant: Enemy\nant.show()", Mark::UNREAD_CALLS, node) == 0);
	// What the pattern of a `match` binds stands for its arm.
	CHECK(in_function("", "match bee:\n\tvar ant:\n\t\tant.show()\nant.show()", Mark::UNREAD_CALLS, node) == 1);
	CHECK(in_function("", "match bee:\n\t[1, var ant]:\n\t\tant.show()\nant.show()", Mark::UNREAD_CALLS, node) == 1);
	CHECK(in_function("", "if bee:\n\tvar ant: Enemy\n\tant.show()", Mark::UNREAD_CALLS, node) == 1);
}

TEST_CASE("the code of a lambda is counted only for what may be") {
	const std::string_view body = "for i in ants:\n\trun(func(b):\n\t\t$A.queue_free()\n\t\tif b: total += [1].size() * 2\n\t\tthink()\n\t)";
	const auto marks = StaticRead::of("extends Node\nvar total\nfunc think():\n\tadd_child(null)\nfunc f(ants: Array[int]):\n" +
			indented(body))
							   .marks(LineRange{ 5, 20 });
	for (const Mark mark : { Mark::ENGINE_CALLS_IN_LOOP, Mark::ENGINE_CALL_SHARE, Mark::NODE_LOOKUPS, Mark::BRANCH_SHARE,
				 Mark::ARITHMETIC_SHARE, Mark::UNTYPED_IN_LOOP, Mark::VARIANT_CONTAINERS }) {
		CAPTURE(std::string(mark_name(mark)));
		CHECK(marks[mark] == 0);
	}
	const auto in_lambda = [](std::string_view parameters, std::string_view line, Mark mark) {
		CAPTURE(std::string(line));
		return in_function(parameters, "for i in 3:\n\trun(func():\n\t\t" + std::string(line) + "\n\t)", mark);
	};
	CHECK(in_lambda("", "var ant = []", Mark::VARIANT_CONTAINERS) == 0);
	CHECK(in_lambda("ant", "var bee := \"%d\" % ant", Mark::STRING_BUILDING) == 0);
	CHECK(in_lambda("ant: Image", "ant.get_pixel(i, i)", Mark::PIXEL_LOOP) == 0);
	CHECK(in_lambda("ant: MultiMesh", "ant.set_instance_color(i, Color.RED)", Mark::INSTANCE_WRITES) == 0);
	CHECK(in_lambda("ant: MultiMesh, bee", "ant.buffer = bee", Mark::INSTANCE_WRITES) == 0);
	CHECK(in_lambda("ant: Array[Node2D]", "ant[i].rotation = 1.0", Mark::NODE_PER_ELEMENT) == 0);
	CHECK(in_lambda("ant: Array", "for b in ant:\n\t\t\tfor c in ant: pass", Mark::NESTED_SAME) == 0);
	CHECK(marks[Mark::POSSIBLE_ENGINE_CALLS_IN_LOOP] > 0);
	CHECK(marks[Mark::UNREAD_CALLS] == 2); // `run`, and what `think` runs
	CHECK(marks[Mark::PUBLIC_RESULTS] == 1);
}

TEST_CASE("a function that may call itself is said to") {
	const Mark mark = Mark::RECURSIVE_FUNCTIONS;
	const StaticRead read = StaticRead::of("extends Node\n"
										   "func split(depth):\n"
										   "\tsplit(depth - 1)\n"
										   "\tqueue_free()\n"
										   "func there():\n"
										   "\tback()\n"
										   "func back():\n"
										   "\tif busy: there()\n"
										   "\tleaf()\n"
										   "func leaf():\n"
										   "\tpass\n"
										   "func calls():\n"
										   "\tsplit(1)\n"
										   "\tleaf()\n");
	CHECK(read.marks(LineRange{ 2, 4 })[mark] == 1);
	CHECK(read.marks(LineRange{ 5, 6 })[mark] == 2);
	CHECK(read.marks(LineRange{ 12, 14 })[mark] == 1);
	CHECK(read.marks(LineRange{ 14, 14 })[mark] == 0);
	// What it does may run any number of times, though no loop shows it.
	CHECK(read.marks(LineRange{ 12, 14 })[Mark::LOOPS] == 0);
	CHECK(read.marks(LineRange{ 12, 14 })[Mark::ENGINE_CALLS_IN_LOOP] == 0);
	CHECK(read.marks(LineRange{ 12, 14 })[Mark::POSSIBLE_ENGINE_CALLS_IN_LOOP] == 1);
	CHECK(whole("func f(ant):\n\tant.age = 1\n\tf(ant)\n", Mark::POSSIBLE_ENGINE_CALLS_IN_LOOP) == 1);
	CHECK(whole("class Bug:\n\tvar left: Bug\n\tfunc grow():\n\t\tleft.grow()\n", mark) == 1);
}

TEST_CASE("two ways to begin a scope with one end are one place, and what the scope notes is known") {
	const StaticRead read = StaticRead::of("func f():\n"
										   "\tif ant:\n"
										   "\t\tGubbinsScope.begin_for(&\"one\", ant)\n"
										   "\telse:\n"
										   "\t\tGubbinsScope.begin(&\"one\")\n"
										   "\tGubbinsScope.elements(3)\n"
										   "\tthink()\n"
										   "\tGubbinsScope.end_with(ant)\n"
										   "\tGubbinsScope.begin(&\"two\")\n"
										   "\tGubbinsScope.begin(&\"two\"); fly(); GubbinsScope.end(); GubbinsScope.end()\n"
										   "func g():\n"
										   "\tGubbinsScope.begin(&\"open\")\n");
	REQUIRE(read.scopes().size() == 5);
	CHECK(read.places_of("one") == 1);
	CHECK(read.places_of("two") == 2);
	CHECK(read.places_of("open") == 1);
	CHECK(read.places_of("none") == 0);
	CHECK(read.scopes()[0].end == read.scopes()[1].end);
	CHECK(read.scopes()[0].notes_elements);
	CHECK(read.scopes()[1].notes_elements);
	CHECK(read.scopes()[0].notes_result);
	CHECK_FALSE(read.scopes()[2].notes_elements);
	CHECK_FALSE(read.scopes()[2].notes_result);
	// Neither way is inside the other, and a scope that ends on its line is.
	CHECK(read.marks_of_scope(0)[Mark::UNREAD_CALLS] == 1);
	CHECK(read.marks_of_scope(1)[Mark::UNREAD_CALLS] == 1);
	CHECK(read.marks_of_scope(2)[Mark::UNREAD_CALLS] == 0);
	CHECK(read.marks_of_scope(3)[Mark::UNREAD_CALLS] == 1);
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
	// A call that goes over a container is a loop that no line shows.
	CHECK(in_function("a: Array[int], b: Dictionary", "a.sort()\na.fill(0)\nb.keys()\na.size()\na.append(1)", Mark::LOOPS) ==
			3);
	CHECK(in_function("", "$A.queue_free()\nVector2(1, 2).length()", Mark::LOOPS) == 0);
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

TEST_CASE("a deeply nested script is read to its end") {
	// Each call, literal, loop and lambda in the last one: a cost past the source's size would never end here.
	std::string calls = "extends Node\nvar _a := 0.0\nfunc _process(delta):\n\t_a += delta\n\t";
	std::string lambdas = "extends Node\nfunc f():\n\trun(";
	constexpr std::size_t DEEP = 20000;
	for (std::size_t depth = 0; depth < DEEP; ++depth) {
		calls += depth % 2 == 0 ? "add_child(" : "tween_property([";
		lambdas += "func(): run(";
	}
	CHECK_NOTHROW(StaticRead::of(calls).marks(WHOLE));
	CHECK_NOTHROW(StaticRead::of(lambdas).marks(WHOLE));
	std::string loops = "extends Node\nvar _a := 0.0\nvar _all: Array[int] = []\nfunc _process(delta):\n";
	for (std::size_t depth = 1; depth < 1000; ++depth) {
		loops += std::string(depth, '\t') + "for i in _all:\n" + std::string(depth + 1, '\t') + "_a += delta\n";
	}
	const gubbins::advisor::Marks marks = StaticRead::of(loops).marks(WHOLE);
	CHECK(marks[Mark::LOOPS] == 999);
	CHECK(marks[Mark::TIME_STEPPED] == 0);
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
	CHECK(it.marks[Mark::TIME_PLACED] == 1);
	CHECK(it.marks[Mark::RECURSIVE_FUNCTIONS] == 0);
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
	CHECK(it.marks[Mark::TIME_PLACED] == 1);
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
