// Pins the questions to the engine's analyser and the reading of its answers. The regressions each catches: a question
// placed where the operand means another thing (a loop's own variable, a lambda's parameter) or where it breaks the
// script (between an `if` and its `elif`, among the arms of a `match`); a copy that could compile and run; a type taken
// from an analysis that went wrong; and one operand's type given to another.
#include <doctest/doctest.h>

#include <string>
#include <string_view>
#include <utility>

#include "modules/advisor/logic/gdscript_reader.h"
#include "modules/advisor/logic/type_probe.h"

using gubbins::advisor::read_gdscript;
using gubbins::advisor::ScriptText;
using gubbins::advisor::TypeProbe;

namespace {

/// A script, its reading and its questions.
struct Asked {
	std::string source;
	ScriptText text;
	TypeProbe probe;

	explicit Asked(std::string script) : source(std::move(script)), text(read_gdscript(source)), probe(source, text) {}
	Asked(const Asked &) = delete;
	Asked &operator=(const Asked &) = delete;

	/// Asks for the `nth` token that is `word`, and `more` tokens after it.
	std::uint32_t ask(std::string_view word, std::size_t nth = 0, std::uint32_t more = 0) {
		for (std::uint32_t at = 0; at < text.statements.size(); ++at) {
			for (std::uint32_t token = text.statements[at].first; token < text.statements[at].end; ++token) {
				if (text.tokens[token].is(word) && nth-- == 0) {
					return probe.ask(at, token, token + 1 + more);
				}
			}
		}
		FAIL("the script has no such token");
		return TypeProbe::NOT_ASKED;
	}
};

std::string error_of(std::string_view number, std::string_view type) {
	return "Parse Error: Cannot assign a value of type " + std::string(type) + " to variable \"__gubbins_" +
			std::string(number) + "\" with specified type AABB.";
}

} // namespace

TEST_CASE("a question goes before its statement, as deep as it is, and the first one brings the known value") {
	Asked asked("func f():\n\tfor i in count:\n\t\tout[i] = a + b\n\treturn a\n");
	CHECK(asked.probe.copy().empty());
	// Asked out of order: each still goes to its own statement.
	CHECK(asked.ask("a", 1) == 1);
	CHECK(asked.ask("out", 0, 3) == 2);
	CHECK(asked.ask("count") == 3);
	CHECK(asked.ask("a", 1) == 1);
	CHECK(asked.probe.copy() ==
			"func f():\n"
			"\tvar __gubbins_0: AABB = (1)\n"
			"\tvar __gubbins_3: AABB = (count)\n"
			"\tfor i in count:\n"
			"\t\tvar __gubbins_2: AABB = (out[i])\n"
			"\t\tout[i] = a + b\n"
			"\tvar __gubbins_1: AABB = (a)\n"
			"\treturn a\n");
}

TEST_CASE("a statement on the line of another has its question on that line") {
	Asked asked("static func f():\n\tif ant: bee(); return cow\n");
	CHECK(asked.ask("cow") == 1);
	CHECK(asked.probe.copy() ==
			"static func f():\n\tif ant: bee(); var __gubbins_0: AABB = (1); var __gubbins_1: AABB = (cow); return cow\n");
}

TEST_CASE("the operands of an elif are asked for before its if") {
	Asked asked("func f():\n\tcow()\n\tif ant:\n\t\tcow()\n\telif bee:\n\t\tcow()\n\telif dog:\n\t\tcow()\n");
	CHECK(asked.ask("dog") == 1);
	CHECK(asked.ask("bee") == 2);
	CHECK(asked.probe.copy() ==
			"func f():\n\tcow()\n\tvar __gubbins_0: AABB = (1)\n\tvar __gubbins_1: AABB = (dog)\n"
			"\tvar __gubbins_2: AABB = (bee)\n\tif ant:\n\t\tcow()\n\telif bee:\n\t\tcow()\n\telif dog:\n\t\tcow()\n");
}

TEST_CASE("an operand that a line before its statement cannot hold is not asked for") {
	const auto takes = [](const char *body, std::string_view word, std::size_t nth = 0) {
		CAPTURE(body);
		Asked asked(std::string("func f(x):\n") + body);
		return asked.ask(word, nth) != TypeProbe::NOT_ASKED;
	};
	// The same words where they can be asked for: the rest is not refused for another reason.
	CHECK(takes("\tif ant:\n\t\tpass\n", "ant"));
	CHECK(takes("\tfor bee in bee:\n\t\tpass\n", "bee", 1));
	CHECK(takes("\tmatch ant:\n\t\t1:\n\t\t\tcow()\n", "cow"));
	CHECK_FALSE(takes("\tfor bee in bee:\n\t\tpass\n", "bee", 0));
	CHECK_FALSE(takes("\tmatch ant:\n\t\tcow:\n\t\t\tpass\n", "cow"));
	CHECK_FALSE(takes("\tvar run := func(x):\n\t\treturn x\n", "x", 2));
	CHECK_FALSE(takes("\tif any(func(x):\n\t\treturn x\n\t):\n\t\tpass\n", "x", 2));
	CHECK_FALSE(takes("\tvar run := func(x): return x\n", "x", 2));
	CHECK_FALSE(takes("\trun(func(x):\n\t\treturn x\n\t, ant)\n", "ant"));
	CHECK_FALSE(takes("\treturn await ant\n", "await"));
	CHECK_FALSE(takes("\treturn (ant\n", "ant"));
	CHECK_FALSE(takes("\tvar __gubbins_1 := ant\n", "ant"));
	Asked member("var bee := ant\nvar cow:\n\tget:\n\t\treturn dog\n");
	CHECK(member.ask("ant") == TypeProbe::NOT_ASKED);
	CHECK(member.ask("dog") == TypeProbe::NOT_ASKED);
}

TEST_CASE("an answer goes to its own operand, and none counts without the known value's") {
	Asked asked("func f():\n\treturn ant + bee + cow + dog\n");
	const std::uint32_t ant = asked.ask("ant");
	const std::uint32_t bee = asked.ask("bee");
	const std::uint32_t cow = asked.ask("cow");
	const std::uint32_t dog = asked.ask("dog");
	asked.probe.hear(error_of("2", "Array[StringName]"));
	asked.probe.hear(error_of("1", "float"));
	asked.probe.hear(error_of("4", "int"));
	asked.probe.hear(error_of("4", "String"));
	CHECK_FALSE(asked.probe.is_sure());
	CHECK(asked.probe.type_of(ant).empty());
	SUBCASE("the right one") {
		// The analyser says this of a constant first, in other words.
		asked.probe.hear("Parse Error: Cannot assign a value of type \"int\" as \"AABB\".");
		CHECK_FALSE(asked.probe.is_sure());
		asked.probe.hear(error_of("0", "int"));
		CHECK(asked.probe.is_sure());
		CHECK(asked.probe.type_of(ant) == "float");
		CHECK(asked.probe.type_of(bee) == "Array[StringName]");
		CHECK(asked.probe.type_of(cow).empty());
		CHECK(asked.probe.type_of(dog).empty());
		CHECK(asked.probe.type_of(TypeProbe::NOT_ASKED).empty());
		CHECK(asked.probe.type_of(99).empty());
	}
	SUBCASE("a wrong one") {
		asked.probe.hear(error_of("0", "float"));
		CHECK_FALSE(asked.probe.is_sure());
		CHECK(asked.probe.type_of(ant).empty());
	}
}

TEST_CASE("an error about anything else is no answer") {
	Asked asked("func f():\n\treturn ant\n");
	const std::uint32_t ant = asked.ask("ant");
	asked.probe.hear(error_of("0", "int"));
	for (const std::string &other : { std::string(), std::string("Parse Error: Expected expression."), error_of("7", "int"),
				 error_of("99999999999999999999", "int"), error_of("", "int"),
				 std::string("Cannot assign a value of type int to variable \"mine\" with specified type AABB."),
				 std::string("Cannot assign a value of type int to variable \"__gubbins_1\" with specified type String."),
				 std::string("Cannot assign a value of type int to variable \"__gubbins_1") }) {
		CAPTURE(other);
		asked.probe.hear(other);
		CHECK(asked.probe.type_of(ant).empty());
	}
	asked.probe.hear(error_of("1", "Vector3"));
	CHECK(asked.probe.type_of(ant) == "Vector3");
}
