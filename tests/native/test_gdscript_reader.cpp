// Pins the GDScript reader: tokens, statements and blocks. The regressions each catches: a `#` in a string taken for a
// comment, or a quote in a comment for a string; `%` read as a modulo where it names a node, or the other way round; a
// statement parted inside brackets or after a `\`; a block's body on its header's line, or after a `;`, that is not a
// statement of its own; a typed variable's or a dictionary's `:` that opens a block; a lambda's body inside brackets
// that is swallowed by the call that holds it, or that swallows what follows; a wrong line number after a long string;
// malformed text that throws, never ends or passes as complete; and a source that ends before its tokens are read.
#include <doctest/doctest.h>

#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "modules/advisor/logic/gdscript_reader.h"

using gubbins::advisor::NO_STATEMENT;
using gubbins::advisor::opens_lambda;
using gubbins::advisor::read_gdscript;
using gubbins::advisor::ScriptText;
using gubbins::advisor::Statement;
using gubbins::advisor::string_content;
using gubbins::advisor::Token;
using gubbins::advisor::TokenKind;

namespace {

/// The statement's tokens, a space between each.
std::string words(const ScriptText &text, std::size_t index) {
	const Statement &statement = text.statements.at(index);
	std::string out;
	for (std::size_t at = statement.first; at < statement.end; ++at) {
		if (!out.empty()) {
			out += ' ';
		}
		out += text.tokens[at].text;
	}
	return out;
}

std::vector<TokenKind> kinds(const ScriptText &text) {
	std::vector<TokenKind> out;
	for (const Token &token : text.tokens) {
		out.push_back(token.kind);
	}
	return out;
}

template <typename Text>
concept Readable = requires(Text &&text) { read_gdscript(std::forward<Text>(text)); };

// The tokens view the source, so one that ends with the call is refused.
static_assert(Readable<const char *> && Readable<std::string_view> && Readable<const std::string &>);
static_assert(!Readable<std::string>);

} // namespace

TEST_CASE("strings, comments and names part into their own tokens") {
	const ScriptText text = read_gdscript("var a := \"# not \\\" one\" # a \"comment\"\nb = &'c' + r\"\\\"");
	REQUIRE(text.statements.size() == 2);
	CHECK(words(text, 0) == "var a := \"# not \\\" one\"");
	// The raw string's `\"` does not close it, as in the engine, so it is never closed.
	CHECK(words(text, 1) == "b = &'c' + r\"\\\"");
	CHECK_FALSE(text.complete);
	CHECK(string_content(text.tokens[3]) == "# not \\\" one");
	CHECK(string_content(text.tokens[6]) == "c");
}

TEST_CASE("a string's content leaves out its prefix and its quotes, one or three") {
	const ScriptText text = read_gdscript("[\"\", \"\"\"a\"b\"\"\", ^\"p/q\", 'z']");
	REQUIRE(text.tokens.size() == 9);
	CHECK(string_content(text.tokens[1]).empty());
	CHECK(string_content(text.tokens[3]) == "a\"b");
	CHECK(string_content(text.tokens[5]) == "p/q");
	CHECK(string_content(text.tokens[7]) == "z");
	CHECK(text.complete);
}

TEST_CASE("a percent sign names a node only where no operand comes before it") {
	const ScriptText text = read_gdscript("%Coins.x = a % b\nreturn %\"My Node\"\n$A/B.c(d[0] %e)");
	REQUIRE(text.statements.size() == 3);
	CHECK(words(text, 0) == "%Coins . x = a % b");
	CHECK(text.tokens[0].kind == TokenKind::NODE_PATH);
	CHECK(text.tokens[5].kind == TokenKind::OPERATOR);
	CHECK(words(text, 1) == "return %\"My Node\"");
	CHECK(words(text, 2) == "$A/B . c ( d [ 0 ] % e )");
}

TEST_CASE("a keyword after a dot is a name, and match is a keyword only at a statement's start") {
	const ScriptText text = read_gdscript("match a.match(b)");
	CHECK(kinds(text) ==
			std::vector<TokenKind>{ TokenKind::KEYWORD, TokenKind::NAME, TokenKind::OPERATOR, TokenKind::NAME,
					TokenKind::OPERATOR, TokenKind::NAME, TokenKind::OPERATOR });
}

TEST_CASE("numbers keep their fraction, exponent and base, and operators are the longest that match") {
	const ScriptText text = read_gdscript("a **= 1.5e-3 - 0xfe+1_000 << .5");
	CHECK(words(text, 0) == "a **= 1.5e-3 - 0xfe + 1_000 << .5");
}

TEST_CASE("brackets and a backslash join lines into one statement, which knows its first and last line") {
	const ScriptText text = read_gdscript("a = [\n1, # one\n\n2,\n]\nb = c + \\\n\t\td\ne()");
	REQUIRE(text.statements.size() == 3);
	CHECK(words(text, 0) == "a = [ 1 , 2 , ]");
	CHECK(text.statements[0].line == 1);
	CHECK(text.statements[0].last_line == 5);
	CHECK(words(text, 1) == "b = c + d");
	CHECK(text.statements[1].last_line == 7);
	CHECK(text.statements[2].line == 8);
}

TEST_CASE("blocks nest by indentation, whatever blank lines and comments stand between") {
	const ScriptText text = read_gdscript("func f():\n\tfor x in yak:\n\n# far left\n\t\ta()\n\tb()\nvar c\n");
	REQUIRE(text.statements.size() == 5);
	CHECK(text.statements[0].opens_block);
	CHECK(text.statements[0].block_end == 4);
	CHECK(text.statements[1].block_end == 3);
	CHECK(text.statements[2].parent == 1);
	CHECK(text.statements[2].line == 5);
	CHECK(text.statements[3].parent == 0);
	CHECK(text.statements[4].parent == NO_STATEMENT);
	CHECK(text.statements[4].block_end == 5);
}

TEST_CASE("a body on its header's line and what a semicolon parts are statements of their own") {
	const ScriptText text = read_gdscript("for i: int in x: if i: a(); b()\nc(); d()");
	REQUIRE(text.statements.size() == 6);
	CHECK(words(text, 0) == "for i : int in x :");
	CHECK(words(text, 1) == "if i :");
	CHECK(words(text, 2) == "a ( )");
	CHECK(words(text, 3) == "b ( )");
	CHECK(text.statements[2].parent == 1);
	CHECK(text.statements[3].parent == 1);
	CHECK(text.statements[0].block_end == 4);
	CHECK(text.statements[4].parent == NO_STATEMENT);
	CHECK(text.statements[5].parent == NO_STATEMENT);
}

TEST_CASE("a type's, a dictionary's and a lambda's colon open no block on their line") {
	const ScriptText text = read_gdscript(
			"@export_range(0, 1) var a: int = 1\nstatic var b: int = 2\nc = {d: 1}\n"
			"e = func(): return 1\nstatic func f(): g()");
	REQUIRE(text.statements.size() == 6);
	CHECK_FALSE(text.statements[0].opens_block);
	CHECK(words(text, 1) == "static var b : int = 2");
	CHECK(words(text, 3) == "e = func ( ) : return 1");
	CHECK(words(text, 4) == "static func f ( ) :");
	CHECK(text.statements[5].parent == 4);
}

TEST_CASE("a block is a lambda's body where the last colon is the lambda's") {
	const auto lambda = [](std::string_view line) {
		const std::string source = std::string(line) + "\n\tpass\n";
		const ScriptText text = read_gdscript(source);
		return opens_lambda(text.tokens, text.statements.at(0));
	};
	for (const std::string_view line : { "var run := func(ant: int) -> int:", "if any(func(ant):", "func():", "a = [1, func():",
				 "static var run = func():" }) {
		CAPTURE(std::string(line));
		CHECK(lambda(line));
	}
	for (const std::string_view line : { "func f(ant: int) -> int:", "static func f():", "if any(func(ant): return ant):",
				 "if ant:", "@rpc(\"any_peer\") func f():", "var ant = {bee = func(): return 1}:" }) {
		CAPTURE(std::string(line));
		CHECK_FALSE(lambda(line));
	}
}

TEST_CASE("a match's arm is parted from a body on its line") {
	const ScriptText text = read_gdscript("match ant:\n\t1, 2: b()\n\t_:\n\t\tc()");
	REQUIRE(text.statements.size() == 5);
	CHECK(words(text, 1) == "1 , 2 :");
	CHECK(text.statements[1].parent == 0);
	CHECK(text.statements[2].parent == 1);
	CHECK(text.statements[4].parent == 3);
}

TEST_CASE("a lambda's body inside brackets is statements of its own, and what follows it goes on") {
	SUBCASE("the bracket closes on a line of its own") {
		const ScriptText text =
				read_gdscript("a.connect(func(box: int) -> void:\n\tb(box)\n\tif box:\n\t\tc()\n)\nd()");
		REQUIRE(text.statements.size() == 6);
		CHECK(words(text, 0) == "a . connect ( func ( box : int ) -> void :");
		CHECK(text.statements[1].parent == 0);
		CHECK(text.statements[3].parent == 2);
		CHECK(words(text, 4) == ")");
		CHECK(text.statements[4].continuation);
		CHECK(text.statements[0].block_end == 4);
		CHECK_FALSE(text.statements[5].continuation);
		CHECK(text.complete);
	}
	SUBCASE("the bracket closes on the body's last line") {
		const ScriptText text = read_gdscript("a(1, func():\n\tb())\nd()");
		REQUIRE(text.statements.size() == 4);
		CHECK(words(text, 1) == "b ( )");
		CHECK(words(text, 2) == ")");
		CHECK(text.statements[2].continuation);
		CHECK(words(text, 3) == "d ( )");
		CHECK(text.complete);
	}
	SUBCASE("a dictionary's value on the next line is no lambda") {
		const ScriptText text = read_gdscript("a = {\n\t\"k\":\n\t\t1,\n}\nb()");
		REQUIRE(text.statements.size() == 2);
		CHECK(text.complete);
	}
}

TEST_CASE("a string over several lines keeps the line numbers after it") {
	const ScriptText text = read_gdscript("a = \"\"\"x\ny\\\nz\"\"\"\nb()");
	REQUIRE(text.statements.size() == 2);
	CHECK(text.statements[0].line == 1);
	CHECK(text.statements[1].line == 4);
}

TEST_CASE("Windows line ends and a byte order mark change nothing") {
	const ScriptText text = read_gdscript("\xEF\xBB\xBF" "if ant:\r\n\tb()\r\nc()\r\n");
	REQUIRE(text.statements.size() == 3);
	CHECK(words(text, 0) == "if ant :");
	CHECK(text.statements[1].parent == 0);
	CHECK(text.statements[2].parent == NO_STATEMENT);
}

TEST_CASE("malformed text is read to its end and is not complete") {
	for (const std::string_view source :
			{ "a = (1", "a = \"b\nc()", ")", "a(func():\n\tb()", "a = '''x'", "a]\nb()" }) {
		CAPTURE(source);
		CHECK_FALSE(read_gdscript(source).complete);
	}
	CHECK(read_gdscript("").statements.empty());
	CHECK(read_gdscript("\n \t\n# only a comment").statements.empty());
	CHECK(read_gdscript(";;").statements.empty());
	// Every byte there is, each beside every kind of neighbour the reader looks at.
	std::string bytes;
	for (int value = 0; value < 256; ++value) {
		bytes += static_cast<char>(value);
		bytes += "$%&^@\\.r";
	}
	CHECK_FALSE(read_gdscript(bytes).tokens.empty());
	// Deep nesting takes no stack.
	const std::string nested(100000, '(');
	CHECK_FALSE(read_gdscript(nested).complete);
}
