#include "modules/advisor/logic/expression.h"

#include <optional>
#include <utility>

namespace gubbins::advisor {

namespace {

/// How deep expressions are followed into each other. A deeper one is not read.
constexpr std::uint32_t MOST_DEEP = 64;

/// How tightly an operator binds, as the engine's parser has it (`GDScriptParser::Precedence`).
enum class Binding : std::uint8_t {
	ANY,
	CHOICE,
	EITHER,
	BOTH,
	NOT,
	/// `in`, which is not read, has its place here.
	COMPARISON,
	BIT_OR,
	BIT_XOR,
	BIT_AND,
	BIT_SHIFT,
	SUM,
	FACTOR,
	SIGN,
	BIT_NOT,
	POWER,
	PART,
};

constexpr Binding tighter(Binding binding) {
	return static_cast<Binding>(static_cast<std::uint8_t>(binding) + 1);
}

struct Operator {
	std::string_view text;
	Binding binding;
};

constexpr Operator BINARY_OPERATORS[] = {
	{ "or", Binding::EITHER },
	{ "||", Binding::EITHER },
	{ "and", Binding::BOTH },
	{ "&&", Binding::BOTH },
	{ "<", Binding::COMPARISON },
	{ "<=", Binding::COMPARISON },
	{ ">", Binding::COMPARISON },
	{ ">=", Binding::COMPARISON },
	{ "==", Binding::COMPARISON },
	{ "!=", Binding::COMPARISON },
	{ "|", Binding::BIT_OR },
	{ "^", Binding::BIT_XOR },
	{ "&", Binding::BIT_AND },
	{ "<<", Binding::BIT_SHIFT },
	{ ">>", Binding::BIT_SHIFT },
	{ "+", Binding::SUM },
	{ "-", Binding::SUM },
	{ "*", Binding::FACTOR },
	{ "/", Binding::FACTOR },
	{ "%", Binding::FACTOR },
	{ "**", Binding::POWER },
};

/// What each operator before an operand takes: an operand that binds at least this tightly.
constexpr Operator UNARY_OPERATORS[] = {
	{ "-", Binding::SIGN },
	{ "+", Binding::SIGN },
	{ "~", Binding::BIT_NOT },
	{ "not", Binding::NOT },
	{ "!", Binding::NOT },
};

template <std::size_t Count>
std::optional<Binding> binding_of(const Operator (&operators)[Count], const Token &token) {
	if (token.kind == TokenKind::OPERATOR || token.kind == TokenKind::KEYWORD) {
		for (const Operator &known : operators) {
			if (token.is(known.text)) {
				return known.binding;
			}
		}
	}
	return std::nullopt;
}

/// Reads one expression. A function that gives nothing has met what is not read, and the whole reading ends.
class ExpressionReader {
public:
	using Place = std::optional<std::uint32_t>;

	ExpressionReader(const std::vector<Token> &tokens, std::uint32_t at, std::uint32_t end) :
			tokens_(tokens), at_(at), end_(end) {}

	std::vector<Expression> read() {
		const Place whole = expression(Binding::ANY);
		if (!whole.has_value() || at_ != end_) {
			all_.clear();
		}
		return std::move(all_);
	}

private:
	bool is_next(std::string_view text) const {
		return at_ < end_ && tokens_[at_].kind != TokenKind::STRING && tokens_[at_].is(text);
	}
	bool take(std::string_view text) {
		if (!is_next(text)) {
			return false;
		}
		++at_;
		return true;
	}

	std::uint32_t add(ExpressionKind kind, std::uint32_t mark, std::uint32_t first, std::vector<std::uint32_t> parts = {}) {
		all_.push_back(Expression{ kind, mark, first, at_, std::move(parts) });
		return static_cast<std::uint32_t>(all_.size() - 1);
	}

	/// An expression of operators that bind at least as tightly as `least`.
	Place expression(Binding least) {
		if (at_ >= end_ || deep_ == MOST_DEEP) {
			return std::nullopt;
		}
		++deep_;
		const std::uint32_t first = at_;
		Place left = operand();
		while (left.has_value() && at_ < end_) {
			const std::uint32_t mark = at_;
			if (is_next("if")) {
				if (least > Binding::CHOICE) {
					break;
				}
				++at_;
				left = choice(first, mark, *left);
				continue;
			}
			const std::optional<Binding> binding = binding_of(BINARY_OPERATORS, tokens_[at_]);
			if (!binding.has_value() || *binding < least) {
				break;
			}
			++at_;
			const Place right = expression(tighter(*binding));
			left = right.has_value() ? Place(add(ExpressionKind::BINARY, mark, first, { *left, *right })) : std::nullopt;
		}
		--deep_;
		return left;
	}

	Place choice(std::uint32_t first, std::uint32_t mark, std::uint32_t one) {
		const Place condition = expression(Binding::CHOICE);
		if (!condition.has_value() || !take("else")) {
			return std::nullopt;
		}
		const Place other = expression(Binding::CHOICE);
		return other.has_value() ? Place(add(ExpressionKind::CHOICE, mark, first, { one, *condition, *other })) :
								   std::nullopt;
	}

	/// A value, a name, what is in brackets or what an operator is before, with what follows it.
	Place operand() {
		const std::uint32_t first = at_;
		const Token &token = tokens_[at_];
		if (const std::optional<Binding> binding = binding_of(UNARY_OPERATORS, token)) {
			++at_;
			const Place of = expression(*binding);
			return of.has_value() ? Place(add(ExpressionKind::UNARY, first, first, { *of })) : std::nullopt;
		}
		if (take("(")) {
			const Place inside = expression(Binding::ANY);
			if (!inside.has_value() || !take(")")) {
				return std::nullopt;
			}
			// The brackets are its own from here, so that its tokens are an expression by themselves.
			all_[*inside].first = first;
			all_[*inside].end = at_;
			return followed(first, *inside, false);
		}
		if (token.kind == TokenKind::NUMBER || (token.kind == TokenKind::NAME && (token.is("true") || token.is("false")))) {
			++at_;
			return followed(first, add(ExpressionKind::VALUE, first, first), false);
		}
		if (token.kind == TokenKind::NAME) {
			++at_;
			return followed(first, add(ExpressionKind::NAME, first, first), true);
		}
		return std::nullopt;
	}

	/// The members, the indices and the calls after the expression `of`, which can be called where `callable`.
	Place followed(std::uint32_t first, std::uint32_t of, bool callable) {
		while (at_ < end_) {
			const std::uint32_t mark = at_;
			if (take(".")) {
				if (at_ >= end_ || tokens_[at_].kind != TokenKind::NAME) {
					return std::nullopt;
				}
				++at_;
				of = add(ExpressionKind::MEMBER, mark + 1, first, { of });
				callable = true;
			} else if (take("[")) {
				const Place index = expression(Binding::ANY);
				if (!index.has_value() || !take("]")) {
					return std::nullopt;
				}
				of = add(ExpressionKind::INDEX, mark, first, { of, *index });
				callable = false;
			} else if (is_next("(")) {
				if (!callable) {
					return std::nullopt;
				}
				++at_;
				std::vector<std::uint32_t> parts{ of };
				while (!take(")")) {
					const Place argument = expression(Binding::ANY);
					if (!argument.has_value() || (!take(",") && !is_next(")"))) {
						return std::nullopt;
					}
					parts.push_back(*argument);
				}
				of = add(ExpressionKind::CALL, mark, first, std::move(parts));
				callable = false;
			} else {
				break;
			}
		}
		return of;
	}

	const std::vector<Token> &tokens_;
	std::uint32_t at_;
	std::uint32_t end_;
	std::uint32_t deep_ = 0;
	std::vector<Expression> all_;
};

} // namespace

ExpressionTree ExpressionTree::of(const std::vector<Token> &tokens, std::uint32_t first, std::uint32_t end) {
	ExpressionTree tree;
	tree.all_ = ExpressionReader(tokens, first, end).read();
	return tree;
}

} // namespace gubbins::advisor
