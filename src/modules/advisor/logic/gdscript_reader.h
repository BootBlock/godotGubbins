#pragma once

#include <concepts>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace gubbins::advisor {

/// What a token of a script is.
enum class TokenKind : std::uint8_t {
	KEYWORD, ///< A word of the language that is not a value (`for`, `if`, `and`), never one after a `.`.
	NAME, ///< Any other word, `self`, `super`, `true`, `false` and `null` included.
	NUMBER,
	STRING, ///< Its quotes and prefix included: `"a"`, `'a'`, `"""a"""`, `&"a"`, `^"a"`, `r"a"`.
	NODE_PATH, ///< `$Path/To`, `$"path"`, `%Name` or `%"name"`.
	ANNOTATION, ///< `@export`, without its arguments.
	OPERATOR, ///< Any other mark, brackets and punctuation included, the longest that matches.
};

/// One token: its text, a view into the source, and the line it starts on (from 1).
struct Token {
	TokenKind kind = TokenKind::OPERATOR;
	std::string_view text;
	std::uint32_t line = 1;

	bool is(std::string_view other) const { return text == other; }
};

/// One statement: a run of tokens, and its place among the blocks. Lines joined by an open bracket or a `\` are one
/// statement. A block's body on its header's line (`if a: return`) is a statement of its own, one deeper than the
/// header, and `;` parts statements. The body of a lambda over several lines inside brackets is statements deeper than
/// the one that holds the lambda; what follows the body in the brackets is a `continuation` at that one's depth.
struct Statement {
	/// Its tokens: from `first` up to but not `end`, never empty.
	std::uint32_t first = 0;
	std::uint32_t end = 0;
	/// The lines its first and last tokens start on.
	std::uint32_t line = 1;
	std::uint32_t last_line = 1;
	/// Its depth: a statement inside another's block always has a greater one. Not a count of tabs.
	std::uint32_t indent = 0;
	/// The first statement after it that is not deeper: the end of its block, the next statement where it has none.
	std::uint32_t block_end = 0;
	/// The nearest statement before it that is less deep, or `NO_STATEMENT`.
	std::uint32_t parent = 0;
	/// Whether its last token is the `:` that opens a block.
	bool opens_block = false;
	/// Whether it goes on with a statement that a lambda's body parted.
	bool continuation = false;
};

inline constexpr std::uint32_t NO_STATEMENT = static_cast<std::uint32_t>(-1);

/// A script read into tokens and statements. The tokens view the source, which must outlive them.
struct ScriptText {
	std::vector<Token> tokens;
	std::vector<Statement> statements;
	/// False where a string or a bracket never closes, or a bracket closes that never opened: the statements are then
	/// a best effort.
	bool complete = true;
};

/// Reads the GDScript `source`, comments left out. Any bytes are taken: malformed text gives a `ScriptText` that is
/// not `complete`, never an error. The work is linear in the size of the source.
ScriptText read_gdscript(std::string_view source);

/// A string that ends with the call would leave the tokens with a view of nothing: name the source first.
template <typename Text>
	requires std::same_as<Text, std::string>
ScriptText read_gdscript(Text &&source) = delete;

/// The place in `tokens` of the statement's first token past its annotations and their arguments, or its end.
std::uint32_t statement_head(const std::vector<Token> &tokens, const Statement &statement);

/// Whether the block that `statement` opens is the body of a lambda in it, and not its own: `var run := func(a):`, and
/// `if any(func(a):`, whose own `:` comes after that body.
bool opens_lambda(const std::vector<Token> &tokens, const Statement &statement);

/// The text between the quotes of the STRING `token`, its escapes left as written.
std::string_view string_content(const Token &token);

/// Whether an expression can end with `token`, so an operator after it takes two operands and a `[` after it is an
/// index rather than an array.
bool ends_operand(const Token &token);

/// Whether `token` opens (`(`, `[`, `{`) or closes a bracket.
bool opens_bracket(const Token &token);
bool closes_bracket(const Token &token);

} // namespace gubbins::advisor
