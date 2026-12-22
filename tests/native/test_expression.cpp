// Pins the reading of expressions to the engine's parser. The regressions each catches: an operator that binds more or
// less tightly than the engine has it, or to the wrong side; what a kernel may not hold read as if it were not there;
// and half an expression that passes for a whole one.
#include <doctest/doctest.h>

#include <string>
#include <string_view>

#include "modules/advisor/logic/expression.h"
#include "modules/advisor/logic/gdscript_reader.h"

using gubbins::advisor::Expression;
using gubbins::advisor::ExpressionKind;
using gubbins::advisor::ExpressionTree;
using gubbins::advisor::read_gdscript;
using gubbins::advisor::ScriptText;

namespace {

std::string shown(const ScriptText &text, const ExpressionTree &tree, const Expression &of) {
	const std::string mark(text.tokens[of.mark].text);
	std::string out;
	switch (of.kind) {
		case ExpressionKind::VALUE:
		case ExpressionKind::NAME:
			return mark;
		case ExpressionKind::MEMBER:
			return shown(text, tree, tree.part(of, 0)) + "." + mark;
		case ExpressionKind::CHOICE:
			out = "?";
			break;
		default:
			out = mark;
			break;
	}
	for (std::size_t part = 0; part < of.parts.size(); ++part) {
		out += " " + shown(text, tree, tree.part(of, part));
	}
	return "{" + out + "}";
}

/// The expression with each operation in braces, its operator first; "nothing" where it is not read.
std::string read(std::string_view expression) {
	const std::string source = "return " + std::string(expression);
	const ScriptText text = read_gdscript(source);
	const ExpressionTree tree = ExpressionTree::of(text.tokens, 1, static_cast<std::uint32_t>(text.tokens.size()));
	return tree.is_empty() ? "nothing" : shown(text, tree, tree.whole());
}

} // namespace

TEST_CASE("operators bind as the engine's parser has them") {
	CHECK(read("a + b * c") == "{+ a {* b c}}");
	CHECK(read("a - b - c") == "{- {- a b} c}");
	CHECK(read("a ** b ** c") == "{** {** a b} c}");
	CHECK(read("-a ** b") == "{- {** a b}}");
	CHECK(read("a ** -b * c") == "{* {** a {- b}} c}");
	CHECK(read("-a * b") == "{* {- a} b}");
	CHECK(read("~a ** b & c") == "{& {~ {** a b}} c}");
	CHECK(read("a | b ^ c & d << e + f") == "{| a {^ b {& c {<< d {+ e f}}}}}");
	CHECK(read("a & b == c") == "{== {& a b} c}");
	CHECK(read("not a == b and c or d") == "{or {and {not {== a b}} c} d}");
	CHECK(read("!a && b || c") == "{|| {&& {! a} b} c}");
	CHECK(read("a if b else c if d else e") == "{? a b {? c d e}}");
	CHECK(read("a + b if c > d else -e") == "{? {+ a b} {> c d} {- e}}");
	CHECK(read("(a + b) * c") == "{* {+ a b} c}");
}

TEST_CASE("members, indices and calls follow each other") {
	CHECK(read("a.b.c") == "a.b.c");
	CHECK(read("a[b + 1].c") == "{[ a {+ b 1}}.c");
	CHECK(read("a.b(c, -d).e") == "{( a.b c {- d}}.e");
	CHECK(read("f()") == "{( f}");
	CHECK(read("f(a, b,)") == "{( f a b}");
	CHECK(read("-a.b") == "{- a.b}");
	CHECK(read("(a - b).length()") == "{( {- a b}.length}");
	CHECK(read("true") == "true");
}

TEST_CASE("an expression in brackets has their tokens, so that it is one by itself") {
	const ScriptText text = read_gdscript("return (a + b).c");
	const ExpressionTree tree = ExpressionTree::of(text.tokens, 1, static_cast<std::uint32_t>(text.tokens.size()));
	REQUIRE_FALSE(tree.is_empty());
	const Expression &sum = tree.part(tree.whole(), 0);
	CHECK(sum.first == 1);
	CHECK(sum.end == 6);
	CHECK(tree.whole().first == 1);
	CHECK(tree.whole().end == 8);
}

TEST_CASE("what a kernel may not hold leaves nothing read") {
	for (const std::string_view line : { "\"a\"", "a + \"b\"", "[a]", "{a = 1}", "$A.b", "a as int", "a is Node", "a in b",
				 "a not in b", "await a", "func(): return a", "f(func(): return a)", "a +", "a b", "(a", "a.", "a[b", "a[]",
				 "f(a b)", "f(,)", "a if b", "a if b else", "a = b", "(a)(b)", "a[0](b)", "f()(a)", "1(a)", "" }) {
		CAPTURE(std::string(line));
		CHECK(read(line) == "nothing");
	}
	CHECK(read(std::string(40, '(') + "a" + std::string(40, ')')) == "a");
	CHECK(read(std::string(5000, '(') + "a" + std::string(5000, ')')) == "nothing");
	CHECK(read(std::string(5000, '-') + "a") == "nothing");
}
