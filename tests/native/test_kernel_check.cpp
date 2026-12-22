// Pins the proof that a hot path can leave the main thread. The regressions each catches: a proof given to a near copy
// of a kernel, where one turn hangs on another, the result has another reader, or a statement does more than it shows;
// a kernel refused for no reason; a proof that rests on a type nobody knows; and a question that comes only after the
// answers.
#include <doctest/doctest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <fstream>
#include <iterator>
#include <map>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "modules/advisor/logic/gdscript_reader.h"
#include "modules/advisor/logic/kernel_check.h"
#include "modules/advisor/logic/path_proof.h"
#include "modules/advisor/logic/static_read.h"
#include "modules/advisor/logic/type_probe.h"

using gubbins::advisor::check_kernel;
using gubbins::advisor::Kernel;
using gubbins::advisor::KernelProof;
using gubbins::advisor::LineRange;
using gubbins::advisor::PathProof;
using gubbins::advisor::read_gdscript;
using gubbins::advisor::ScriptText;
using gubbins::advisor::StaticRead;
using gubbins::advisor::TypeProbe;

namespace {

/// What the engine's analyser would say of each operand of the scripts below, by its text.
const std::map<std::string, std::string, std::less<>> &types() {
	static const std::map<std::string, std::string, std::less<>> all = [] {
		std::map<std::string, std::string, std::less<>> made;
		const auto put = [&made](std::string_view type, std::string_view names) {
			while (!names.empty()) {
				const std::size_t end = std::min(names.find(' '), names.size());
				made.emplace(names.substr(0, end), type);
				names.remove_prefix(std::min(end + 1, names.size()));
			}
		};
		put("int", "i j k x y count base wide high 4 5 8 image.get_width() image.get_height() points.size() out.size() count*2");
		put("float", "time speed sum height wave(time) grow(time) delta v.x out[i]");
		// Those of the sample project's scenes.
		put("int", "size row STRIDE i*STRIDE i%50 x-1 maxi(x-1,0) field.instance_count");
		put("float", "lean time+i*0.1 i/50.0 floorf(i/50.0) home.x home.y home.z point.x point.y velocity.y FLOOR left.r _leans[i]");
		put("Vector3", "home _homes[i] point velocity _points[i] _points[i-1] _speeds[i] velocity*delta");
		put("Color", "left image.get_pixel(maxi(x-1,0),y)");
		put("PackedVector3Array", "_homes _points _speeds");
		put("PackedFloat32Array", "_leans _places");
		put("MultiMesh", "field");
		put("Image", "image");
		put("bool", "on");
		put("Vector3", "v point points[i] places[i] speeds[i]");
		put("Color", "tint");
		put("PackedVector3Array", "points places speeds");
		put("PackedFloat32Array", "out other heights");
		put("MultiMesh", "multimesh view.multimesh");
		put("ImageTexture", "texture");
		put("Node3D", "node");
		return made;
	}();
	return all;
}

/// The errors of the analyser on this copy of a script, one for each operand that `types` knows.
std::vector<std::string> errors_of(const std::string &copy) {
	std::vector<std::string> errors;
	constexpr std::string_view START = "var __gubbins_";
	for (std::size_t at = copy.find(START); at != std::string::npos; at = copy.find(START, at + 1)) {
		const std::size_t number = at + START.size();
		const std::string_view line = std::string_view(copy).substr(number, copy.find('\n', number) - number);
		const std::string_view asks = line.substr(0, line.find(':'));
		// Questions can share a line, so the operand ends at the bracket that closes its own.
		std::string operand(line.substr(line.find('(') + 1));
		std::size_t end = 0;
		for (std::size_t depth = 1; end < operand.size(); ++end) {
			depth += operand[end] == '(' ? 1U : 0U;
			depth -= operand[end] == ')' ? 1U : 0U;
			if (depth == 0) {
				break;
			}
		}
		operand.resize(end);
		std::erase(operand, ' ');
		const auto type = types().find(operand);
		if (asks == "0" || type != types().end()) {
			errors.push_back("Cannot assign a value of type " + (asks == "0" ? "int" : type->second) +
					" to variable \"__gubbins_" + std::string(asks) + "\" with specified type AABB.");
		}
	}
	return errors;
}

/// The proof of the function `f` of the script, once the analyser has answered every question.
KernelProof proof_of(const std::string &source, bool answered = true) {
	const ScriptText text = read_gdscript(source);
	TypeProbe probe(source, text);
	const LineRange lines{ 1, static_cast<std::uint32_t>(std::count(source.begin(), source.end(), '\n')) };
	LineRange path = lines;
	for (const auto &statement : text.statements) {
		if (text.tokens[statement.first].is("func") && text.tokens[statement.first + 1].is("f")) {
			path = { statement.line, text.statements[statement.block_end - 1].last_line };
		}
	}
	const KernelProof asked = check_kernel(text, path, probe);
	for (const bool holds : asked.holds) {
		CHECK_FALSE(holds);
	}
	if (!answered) {
		return asked;
	}
	const std::string copy = probe.copy();
	for (const std::string &error : errors_of(copy)) {
		probe.hear(error);
	}
	const KernelProof proof = check_kernel(text, path, probe);
	CHECK(probe.copy() == copy);
	return proof;
}

/// The kernels proven, a letter each: worker, compute, vertex, fragment; "types" where only types are missing.
std::string letters(const KernelProof &proof) {
	std::string out;
	for (const auto &[kernel, letter] : { std::pair(Kernel::WORKER, 'w'), std::pair(Kernel::COMPUTE, 'c'),
				 std::pair(Kernel::VERTEX, 'v'), std::pair(Kernel::FRAGMENT, 'f') }) {
		if (proof[kernel]) {
			out += letter;
		}
	}
	return proof.lacks_types ? "types" : out;
}

std::string kernels(const std::string &source) {
	return letters(proof_of(source));
}

/// A script with members, whose `f` is these lines.
std::string script(std::string_view body, std::string_view more = {}) {
	std::string out = "extends Node3D\nconst STRIDE := 4\nvar points: PackedVector3Array\nvar places: PackedVector3Array\n"
					  "var speeds: PackedVector3Array\nvar heights: PackedFloat32Array\nvar speed := 1.0\n"
					  "var height: float: set = lift\nvar node: Node3D\n" +
			std::string(more) + "func f(delta: float, count: int):\n\t";
	for (const char letter : body) {
		out += letter;
		if (letter == '\n') {
			out += '\t';
		}
	}
	return out + "\n";
}

/// A loop over `count` with these lines in it.
std::string turns(std::string_view body, std::string_view more = {}) {
	std::string lines = "for i in count:\n\t";
	for (const char letter : body) {
		lines += letter;
		if (letter == '\n') {
			lines += '\t';
		}
	}
	return script(lines, more);
}

/// A buffer of a multimesh, made by these lines for each turn.
std::string drawn(std::string_view body, std::string_view last = "multimesh.buffer = out") {
	std::string lines = "var time := Time.get_ticks_msec() * 0.001\nvar out := PackedFloat32Array()\nout.resize(count * 4)\n"
						"for i in count:\n\t";
	for (const char letter : body) {
		lines += letter;
		if (letter == '\n') {
			lines += '\t';
		}
	}
	return script(lines + "\n" + std::string(last));
}

/// An image, filled by this line for each pixel.
std::string painted(std::string_view line, std::string_view before = "for y in high:\n\tfor x in wide:") {
	return script("var wide := 8\nvar high := 4\nvar time := Time.get_ticks_msec() * 0.001\n"
				  "var image := Image.create(wide, high, false, Image.FORMAT_RGBA8)\n" +
			std::string(before) + "\n\t\t" + std::string(line) + "\ntexture.update(image)");
}

} // namespace

TEST_CASE("turns that keep to their own elements can share threads") {
	CHECK(kernels(turns("points[i] = points[i] + speeds[i] * delta")) == "w");
	CHECK(kernels(turns("points[i] += speeds[i] * delta")) == "w");
	CHECK(kernels(turns("points[i].x += delta")) == "w");
	CHECK(kernels(turns("var v := points[i]\nif v.x > speed:\n\tv.x = 0.0\nelif v.x < delta:\n\tv = -v\nelse:\n\tcontinue\npoints[i] = v")) == "w");
	CHECK(kernels(turns("var sum := 0.0\nfor j in 4:\n\tsum += sin(speed * j)\n\tif sum > 2.0:\n\t\tbreak\nheights[i] = sum")) == "w");
	CHECK(kernels(turns("heights[i * STRIDE + 3] = 1.0\nheights[i * 4] = 2.0")) == "w");
	CHECK(kernels(turns("var base := i * 4\nfor k in 4:\n\theights[base + k] = delta")) == "w");
	CHECK(kernels(script("for i in range(1, count, 2):\n\tpoints[i] = Vector3.ZERO")) == "w");
	CHECK(kernels(script("for i in points.size():\n\tpoints[i] = Vector3(i, 0, 0).normalized()")) == "w");
	// An array of another type cannot be the one that is written.
	CHECK(kernels(turns("points[i] = Vector3(heights[i + 1], 0, 0)")) == "w");
	// The cost scope's own calls are no work.
	CHECK(kernels(script("GubbinsScope.begin(&\"move\")\nGubbinsScope.elements(points.size())\nfor i in count:\n\tpoints[i] = Vector3.UP\n"
						 "GubbinsScope.end()")) == "w");
}

TEST_CASE("a turn that hangs on another one is not proven") {
	for (const std::string_view body : { "points[i] = points[i - 1]", "points[i] = points[count - i]", "points[0] = Vector3.UP",
				 "points[count] = Vector3.UP", "heights[i * 4 + 4] = 1.0", "heights[i * 4] = 1.0\nheights[i * 3] = 2.0",
				 "heights[i * 4] = heights[i]", "for k in 5:\n\theights[i * 4 + k] = 1.0",
				 "for k in count:\n\theights[i * 4 + k] = 1.0", "var base := i\nbase += 1\nheights[base] = 1.0",
				 // Two names may be one array.
				 "points[i] = places[i + 1]", "points[i] = Vector3.UP\nif i > 4:\n\tbreak", "points[i] = Vector3.UP\nreturn",
				 "speed += 1.0\npoints[i] = Vector3.UP", "i += 1\npoints[i] = Vector3.UP" }) {
		CAPTURE(std::string(body));
		CHECK(kernels(turns(body)) == "");
	}
	CHECK(kernels(script("var sum := 0.0\nfor i in count:\n\tsum += delta\n\theights[i] = sum")) == "");
	CHECK(kernels(script("for i in range(-1, count):\n\tpoints[i] = Vector3.UP")) == "");
	CHECK(kernels(script("for i in range(count, 0, -1):\n\tpoints[i] = Vector3.UP")) == "");
}

TEST_CASE("work that does more than it shows is not proven") {
	for (const std::string_view body : { "points[i] = node.position", "node.position = points[i]", "print(i)\npoints[i] = Vector3.UP",
				 "points[i] = Vector3(randf(), 0, 0)", "heights[i] = height", "points[i] = position", "points[i] = lost(i)",
				 "points.append(Vector3.UP)", "await done\npoints[i] = Vector3.UP", "var run := func(): return 1\npoints[i] = Vector3.UP",
				 "match count:\n\t1:\n\t\tpoints[i] = Vector3.UP", "GubbinsScope.elements(lost(i))\npoints[i] = Vector3.UP" }) {
		CAPTURE(std::string(body));
		CHECK(kernels(turns(body)) == "");
	}
	CHECK(kernels(script("for i in count:\n\tpoints[i] = Vector3.UP\nfor i in count:\n\tpoints[i] = Vector3.UP")) == "");
	CHECK(kernels(script("lost()\nfor i in count:\n\tpoints[i] = Vector3.UP")) == "");
	CHECK(kernels(script("points[0] = Vector3.UP")) == "");
	CHECK(kernels("class Inner:\n\tvar points: PackedVector3Array\n\tfunc f(count: int):\n\t\tfor i in count:\n\t\t\tpoints[i] = Vector3.UP\n") == "");
}

TEST_CASE("a function of the script is followed") {
	const std::string call = "heights[i] = wave(time)";
	const std::string before = "var time := 1.0\n";
	const auto with = [&](std::string_view function) {
		return script(before + "for i in count:\n\t" + call, function);
	};
	CHECK(kernels(with("func wave(time: float) -> float:\n\tvar guess := time\n\tif guess > 1.0:\n\t\treturn 1.0\n\treturn sin(guess)\n")) == "types");
	CHECK(kernels(with("func wave(time: float) -> float:\n\tif time > 1.0:\n\t\treturn 1.0\n\treturn sin(time)\n")) == "w");
	CHECK(kernels(with("func wave(time: float) -> float:\n\tspeed = time\n\treturn time\n")) == "");
	CHECK(kernels(with("func wave(time: float) -> float:\n\treturn wave(time)\n")) == "");
	CHECK(kernels(with("func wave(time: float) -> float:\n\treturn heights[0] + time\n")) == "");
	CHECK(kernels(with("func wave(time: float) -> float:\n\treturn grow(time)\nfunc grow(time: float) -> float:\n\treturn wave(time)\n")) == "");
	// What a parameter is when the call leaves it out can be a call too.
	CHECK(kernels(with("func wave(time: float, high := 2.0) -> float:\n\treturn time\n")) == "w");
	CHECK(kernels(with("func wave(time: float, high := next()) -> float:\n\treturn time\n")) == "");
	CHECK(kernels(with("func wave(time: float, high: float = -speed) -> float:\n\treturn time\n")) == "");
	CHECK(proof_of(with("func wave(time: float) -> float:\n\treturn time\n")).calls_replaceable);
	CHECK_FALSE(proof_of(with("static func wave(time: float) -> float:\n\treturn time\n")).calls_replaceable);
}

TEST_CASE("what only the drawing gets can be made on the graphics card") {
	CHECK(kernels(drawn("out[i * 4] = heights[i]")) == "wc");
	CHECK(kernels(drawn("out[i * 4] = heights[i]", "RenderingServer.multimesh_set_buffer(rid, out)")) == "wc");
	CHECK(kernels(drawn("if i > 4:\n\tout[i * 4] = time")) == "wc");
	// An array that this function makes is no other one.
	CHECK(kernels(drawn("out[i * 4] = heights[i + 1]")) == "wc");
	for (const std::string_view last : { "heights = out", "multimesh.buffer = out\nreturn out", "multimesh.buffer = out\nview.multimesh.buffer = out",
				 "node.buffer = out", "pass",
				 // The script reads or changes what the loop makes.
				 "multimesh.buffer = out\nspeed = out[i]", "out[0] = 1.0\nmultimesh.buffer = out", "out.fill(0.0)\nmultimesh.buffer = out" }) {
		CAPTURE(std::string(last));
		const KernelProof proof = proof_of(drawn("out[i * 4] = heights[i]", last));
		CHECK_FALSE(proof[Kernel::COMPUTE]);
	}
	// Given to the drawing before it is made.
	CHECK(kernels(script("var out := PackedFloat32Array()\nout.resize(count)\nmultimesh.buffer = out\nfor i in count:\n\tout[i] = speed")) == "w");
}

TEST_CASE("values of an instance's number and of what all share can be made as it is drawn") {
	CHECK(kernels(drawn("out[i * 4] = sin(time + i)\nout[i * 4 + 3] = speed")) == "wcv");
	CHECK(kernels(drawn("for k in 4:\n\tout[i * 4 + k] = time * k")) == "wcv");
	CHECK(kernels(drawn("if i > 4:\n\tcontinue\nout[i * 4] = time")) == "wc");
	CHECK(kernels(drawn("out[i * 4] += delta")) == "wc");
	CHECK(kernels(drawn("out[i * 4] = time if i > 4 else speed")) == "wcv");
}

TEST_CASE("pixels of their place and of what all share can be made as they are drawn") {
	CHECK(kernels(painted("image.set_pixel(x, y, Color(sin(time + x), y, 0))")) == "f");
	CHECK(kernels(painted("image.set_pixel(x, y, Color.RED)", "for x in image.get_width():\n\tfor y in image.get_height():")) == "f");
	for (const std::string_view line : { "image.set_pixel(y, x, Color.RED)", "image.set_pixel(x, x, Color.RED)",
				 "image.set_pixel(x, y, image.get_pixel(x - 1, y))", "if x > y: image.set_pixel(x, y, Color.RED)",
				 "image.set_pixel(x, y, Color(heights[x], 0, 0))", "image.set_pixel(x, 4, Color.RED)" }) {
		CAPTURE(std::string(line));
		CHECK(kernels(painted(line)) == "");
	}
	// Not the whole image, or one that something else reads.
	CHECK(kernels(painted("image.set_pixel(x, y, Color.RED)", "for y in high:\n\tfor x in high:")) == "");
	CHECK(kernels(painted("image.set_pixel(x, y, Color.RED)", "wide = 4\nfor y in high:\n\tfor x in wide:")) == "");
	CHECK(kernels(painted("image.set_pixel(x, y, Color.RED)\nnode.keep(image)")) == "");
}

TEST_CASE("without the types nothing is proven, and it says whether they are all that is missing") {
	const std::string source = turns("points[i] = Vector3.UP");
	CHECK(proof_of(source, false).lacks_types);
	CHECK(proof_of(source, false).line > 0);
	CHECK(proof_of(source).line == 0);
	CHECK(proof_of(source).uses_members);
	// The line that stops the proof, not an earlier one whose type is only not known yet.
	const auto line_of = [](std::string_view text, std::string_view word) {
		return 1U + static_cast<std::uint32_t>(std::count(text.begin(), text.begin() + static_cast<std::ptrdiff_t>(text.find(word)), '\n'));
	};
	const std::string printed = turns("points[i] = Vector3.UP\nprint(i)");
	CHECK(proof_of(printed).line == line_of(printed, "print("));
	const std::string follows = turns("points[i] = Vector3.UP\npoints[i] = points[i - 1]");
	CHECK(proof_of(follows).line == line_of(follows, "points[i - 1]"));
	CHECK_FALSE(proof_of(turns("print(i)"), false).lacks_types);
	CHECK(kernels(turns("points[i] = guess", "var guess = 1\n")) == "types");
}

TEST_CASE("each scene of the sample project is proven for its target, and its near copy is not") {
	struct Case {
		std::string name;
		std::string_view scope;
		std::string_view scene;
		std::string_view near;
	};
	for (const Case &it : { Case{ "worker_thread", "balls.bounce", "w", "" }, Case{ "compute_shader", "sparks.fly", "wc", "w" },
				 Case{ "vertex_shader", "reeds.sway", "wcv", "w" }, Case{ "fragment_shader", "sign.paint", "f", "" } }) {
		for (const auto &[file, proven] : { std::pair(it.name, it.scene), std::pair(it.name + "_near", it.near) }) {
			CAPTURE(file);
			std::ifstream stream(std::string(GUBBINS_PROJECT_DIR) + "/advisor/" + it.name + "/" + file + ".gd", std::ios::binary);
			REQUIRE(stream.good());
			const std::string source{ std::istreambuf_iterator<char>(stream), std::istreambuf_iterator<char>() };
			const StaticRead read = StaticRead::of(source);
			REQUIRE(read.places_of(it.scope) == 1);
			PathProof path(source, read.scopes()[0].lines);
			CAPTURE(path.copy());
			CAPTURE(path.proof().line);
			// Without the types nothing holds, and a proof that they cannot save asks nothing.
			CHECK(letters(path.proof()) == (path.copy().empty() ? "" : "types"));
			CHECK_FALSE(path.knows_types());
			if (!path.copy().empty()) {
				path.hear(errors_of(path.copy()));
				CHECK(path.knows_types());
			}
			CHECK(letters(path.proof()) == proven);
		}
	}
}
