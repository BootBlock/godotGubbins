#pragma once

#include <cstddef>
#include <cstdint>
#include <string_view>
#include <vector>

#include "modules/advisor/logic/gdscript_reader.h"

namespace gubbins::advisor {

/// What an expression of a hot path is.
enum class ExpressionKind : std::uint8_t {
	VALUE, ///< A number, `true` or `false`.
	NAME, ///< One word.
	MEMBER, ///< `object.name`: the object, and `mark` is the name.
	INDEX, ///< `object[index]`: the object, then the index.
	CALL, ///< `callee(...)`: the callee, a `NAME` or a `MEMBER`, then each argument.
	UNARY, ///< An operator and what it is of; `mark` is the operator.
	BINARY, ///< An operator between two; `mark` is the operator.
	CHOICE, ///< `one if condition else other`: in that order.
};

/// One expression, and those it is made of.
struct Expression {
	ExpressionKind kind = ExpressionKind::VALUE;
	/// The token that says which one it is: the value, the word, the member's name, the operator or the bracket.
	std::uint32_t mark = 0;
	/// Its tokens: from `first` up to but not `end`.
	std::uint32_t first = 0;
	std::uint32_t end = 0;
	/// Its parts, by their places in the tree, each before it.
	std::vector<std::uint32_t> parts;
};

/// An expression read into its parts, by the precedence of the engine's own parser. It reads only what a kernel may
/// hold: numbers, names, members, indices, calls, operators and `if`/`else`. Anything else leaves the tree empty, so
/// that nothing is proven from half an expression: a text, a list, a dictionary, a lambda, a path, `as`, `is`, `in` and
/// `await`.
class ExpressionTree {
public:
	/// Reads the tokens from `first` up to `end`, all of them.
	static ExpressionTree of(const std::vector<Token> &tokens, std::uint32_t first, std::uint32_t end);

	bool is_empty() const { return all_.empty(); }
	/// The whole expression, of a tree that is not empty.
	const Expression &whole() const { return all_.back(); }
	const Expression &at(std::uint32_t place) const { return all_[place]; }
	/// The part of `of` at `index`.
	const Expression &part(const Expression &of, std::size_t index) const { return all_[of.parts[index]]; }
	/// Every expression, each after its parts.
	const std::vector<Expression> &all() const { return all_; }

private:
	std::vector<Expression> all_;
};

} // namespace gubbins::advisor
