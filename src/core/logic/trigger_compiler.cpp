#include "core/logic/trigger_compiler.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>

namespace gubbins::trigger {

namespace {

enum class TokenKind : std::uint8_t {
	END,
	NUMBER,
	IDENTIFIER,
	OPEN,
	CLOSE,
	COMMA,
	PLUS,
	MINUS,
	STAR,
	SLASH,
	LESS,
	LESS_EQUAL,
	GREATER,
	GREATER_EQUAL,
	EQUAL,
	NOT_EQUAL,
	AND,
	OR,
	NOT,
	FOR,
};

/// What a number's unit makes it.
enum class Measure : std::uint8_t {
	PLAIN,
	TIME, ///< In milliseconds.
	BYTES,
};

struct Token {
	TokenKind kind = TokenKind::END;
	/// Its first character's column, from 1.
	std::size_t column = 1;
	std::string_view text;
	/// A number's value, its unit applied.
	double value = 0.0;
	Measure measure = Measure::PLAIN;
	/// Whether an identifier was written in quotes, so it names a metric and never a function.
	bool quoted = false;
};

struct Unit {
	std::string_view suffix;
	double scale;
	Measure measure;
};

constexpr std::array<Unit, 5> UNITS{ {
		{ "ms", 1.0, Measure::TIME },
		{ "s", 1000.0, Measure::TIME },
		{ "KiB", 1024.0, Measure::BYTES },
		{ "MiB", 1024.0 * 1024.0, Measure::BYTES },
		{ "GiB", 1024.0 * 1024.0 * 1024.0, Measure::BYTES },
} };

/// Units refused because each means 1000 to some and 1024 to others.
constexpr std::array<std::pair<std::string_view, std::string_view>, 4> AMBIGUOUS_UNITS{ {
		{ "KB", "KiB" },
		{ "kB", "KiB" },
		{ "MB", "MiB" },
		{ "GB", "GiB" },
} };

constexpr std::array<std::pair<std::string_view, TokenKind>, 4> KEYWORDS{ {
		{ "and", TokenKind::AND },
		{ "or", TokenKind::OR },
		{ "not", TokenKind::NOT },
		{ "for", TokenKind::FOR },
} };

constexpr bool is_letter(char character) {
	return (character >= 'a' && character <= 'z') || (character >= 'A' && character <= 'Z');
}

constexpr bool is_digit(char character) {
	return character >= '0' && character <= '9';
}

constexpr bool is_identifier_start(char character) {
	return is_letter(character) || character == '_';
}

constexpr bool is_identifier_part(char character) {
	return is_identifier_start(character) || is_digit(character) || character == '.' || character == '/';
}

/// Reads tokens from an expression, one at a time.
class Lexer {
public:
	explicit Lexer(std::string_view text) : text_(text) {}

	/// Reads the next token into `token`; false (and `error` filled) on a character or unit the language does not have.
	bool next(Token &token, CompileError &error) {
		while (at_ < text_.size() && (text_[at_] == ' ' || text_[at_] == '\t' || text_[at_] == '\n' ||
											 text_[at_] == '\r')) {
			++at_;
		}
		token = Token{};
		token.column = at_ + 1;
		if (at_ >= text_.size()) {
			return true;
		}
		const std::size_t start = at_;
		const char character = text_[at_];
		if (is_digit(character)) {
			return number(token, error);
		}
		if (character == '\'' || character == '"') {
			return quoted(token, error);
		}
		if (is_identifier_start(character)) {
			while (at_ < text_.size() && is_identifier_part(text_[at_])) {
				++at_;
			}
			token.text = text_.substr(start, at_ - start);
			token.kind = TokenKind::IDENTIFIER;
			for (const auto &[word, kind] : KEYWORDS) {
				if (word == token.text) {
					token.kind = kind;
				}
			}
			return true;
		}
		++at_;
		const bool equals_next = at_ < text_.size() && text_[at_] == '=';
		switch (character) {
			case '(':
				token.kind = TokenKind::OPEN;
				break;
			case ')':
				token.kind = TokenKind::CLOSE;
				break;
			case ',':
				token.kind = TokenKind::COMMA;
				break;
			case '+':
				token.kind = TokenKind::PLUS;
				break;
			case '-':
				token.kind = TokenKind::MINUS;
				break;
			case '*':
				token.kind = TokenKind::STAR;
				break;
			case '/':
				token.kind = TokenKind::SLASH;
				break;
			case '<':
				token.kind = equals_next ? TokenKind::LESS_EQUAL : TokenKind::LESS;
				break;
			case '>':
				token.kind = equals_next ? TokenKind::GREATER_EQUAL : TokenKind::GREATER;
				break;
			case '=':
				if (!equals_next) {
					return fail(error, token.column, "'=' does not compare; write '=='");
				}
				token.kind = TokenKind::EQUAL;
				break;
			case '!':
				if (!equals_next) {
					return fail(error, token.column, "'!' is not an operator; write 'not' to negate, or '!='");
				}
				token.kind = TokenKind::NOT_EQUAL;
				break;
			default:
				return fail(error, token.column, std::string("unexpected character '") + character + "'");
		}
		if (equals_next && (token.kind == TokenKind::LESS_EQUAL || token.kind == TokenKind::GREATER_EQUAL ||
								   token.kind == TokenKind::EQUAL || token.kind == TokenKind::NOT_EQUAL)) {
			++at_;
		}
		token.text = text_.substr(start, at_ - start);
		return true;
	}

private:
	static bool fail(CompileError &error, std::size_t column, std::string reason) {
		error.column = column;
		error.reason = std::move(reason);
		return false;
	}

	/// Reads a metric id written in quotes, which may hold any character but its own quote.
	bool quoted(Token &token, CompileError &error) {
		const std::size_t start = at_ + 1;
		const std::size_t end = text_.find(text_[at_], start);
		if (end == std::string_view::npos) {
			return fail(error, token.column, "the quoted metric id has no closing quote");
		}
		if (end == start) {
			return fail(error, token.column, "the quoted metric id is empty");
		}
		token.kind = TokenKind::IDENTIFIER;
		token.quoted = true;
		token.text = text_.substr(start, end - start);
		at_ = end + 1;
		return true;
	}

	bool number(Token &token, CompileError &error) {
		const std::size_t start = at_;
		while (at_ < text_.size() && is_digit(text_[at_])) {
			++at_;
		}
		if (at_ + 1 < text_.size() && text_[at_] == '.' && is_digit(text_[at_ + 1])) {
			++at_;
			while (at_ < text_.size() && is_digit(text_[at_])) {
				++at_;
			}
		}
		const std::string_view digits = text_.substr(start, at_ - start);
		double value = 0.0;
		const auto parsed = std::from_chars(digits.data(), digits.data() + digits.size(), value);
		if (parsed.ec != std::errc() || !std::isfinite(value)) {
			return fail(error, token.column, "'" + std::string(digits) + "' is not a number this language can hold");
		}
		const std::size_t suffix_start = at_;
		while (at_ < text_.size() && is_letter(text_[at_])) {
			++at_;
		}
		const std::string_view suffix = text_.substr(suffix_start, at_ - suffix_start);
		token.kind = TokenKind::NUMBER;
		token.text = text_.substr(start, at_ - start);
		token.value = value;
		if (suffix.empty()) {
			return true;
		}
		for (const Unit &unit : UNITS) {
			if (unit.suffix == suffix) {
				token.value = value * unit.scale;
				token.measure = unit.measure;
				return true;
			}
		}
		for (const auto &[refused, meant] : AMBIGUOUS_UNITS) {
			if (refused == suffix) {
				return fail(error, suffix_start + 1,
						"'" + std::string(refused) + "' is ambiguous (1000 or 1024?); write '" + std::string(meant) + "'");
			}
		}
		return fail(error, suffix_start + 1,
				"unknown unit '" + std::string(suffix) + "'; the units are ms, s, KiB, MiB and GiB");
	}

	std::string_view text_;
	std::size_t at_ = 0;
};

/// The functions, by name, with the op each compiles to and the arguments it takes.
struct Function {
	std::string_view name;
	OpCode code;
};

constexpr std::array<Function, 4> FUNCTIONS{ {
		{ "slope", OpCode::SLOPE },
		{ "min", OpCode::MIN },
		{ "max", OpCode::MAX },
		{ "changed", OpCode::CHANGED },
} };

/// A recursive-descent parser that writes postfix as it reads, one level a precedence.
class Parser {
public:
	Parser(std::string_view text, MetricResolver &metrics, Program &program, CompileError &error) :
			lexer_(text), metrics_(metrics), program_(program), error_(error) {}

	bool parse(ExpressionKind kind) {
		kind_ = kind;
		program_ = Program{};
		if (!advance()) {
			return false;
		}
		if (current_.kind == TokenKind::END) {
			return fail(current_.column, "the expression is empty");
		}
		if (!disjunction()) {
			return false;
		}
		if (current_.kind == TokenKind::FOR) {
			if (kind_ != ExpressionKind::TRIGGER) {
				return fail(current_.column, "only a trigger has a 'for' clause");
			}
			if (!advance()) {
				return false;
			}
			if (!duration(program_.sustain_usec)) {
				return false;
			}
			if (current_.kind != TokenKind::END) {
				return fail(current_.column, "the 'for' clause ends a trigger");
			}
		}
		if (current_.kind != TokenKind::END) {
			return fail(current_.column, "expected an operator or the end, found '" + std::string(current_.text) + "'");
		}
		return true;
	}

private:
	bool fail(std::size_t column, std::string reason) {
		error_.column = column;
		error_.reason = std::move(reason);
		return false;
	}

	bool advance() { return lexer_.next(current_, error_); }

	/// Writes `code` with `operand`, which takes `pops` numbers off the stack and puts one back (none for a push).
	void emit(OpCode code, std::uint32_t operand, std::size_t pops) {
		program_.ops.push_back(Op{ code, operand });
		depth_ = depth_ - pops + 1;
		program_.stack_depth = std::max(program_.stack_depth, depth_);
	}

	bool disjunction() {
		if (!conjunction()) {
			return false;
		}
		while (current_.kind == TokenKind::OR) {
			if (!advance() || !conjunction()) {
				return false;
			}
			emit(OpCode::OR, 0, 2);
		}
		return true;
	}

	bool conjunction() {
		if (!negation()) {
			return false;
		}
		while (current_.kind == TokenKind::AND) {
			if (!advance() || !negation()) {
				return false;
			}
			emit(OpCode::AND, 0, 2);
		}
		return true;
	}

	bool negation() {
		if (current_.kind != TokenKind::NOT) {
			return comparison();
		}
		if (!advance() || !negation()) {
			return false;
		}
		emit(OpCode::NOT, 0, 1);
		return true;
	}

	static std::optional<OpCode> comparison_of(TokenKind kind) {
		switch (kind) {
			case TokenKind::LESS:
				return OpCode::LESS;
			case TokenKind::LESS_EQUAL:
				return OpCode::LESS_EQUAL;
			case TokenKind::GREATER:
				return OpCode::GREATER;
			case TokenKind::GREATER_EQUAL:
				return OpCode::GREATER_EQUAL;
			case TokenKind::EQUAL:
				return OpCode::EQUAL;
			case TokenKind::NOT_EQUAL:
				return OpCode::NOT_EQUAL;
			default:
				return std::nullopt;
		}
	}

	bool comparison() {
		if (!sum()) {
			return false;
		}
		const std::optional<OpCode> code = comparison_of(current_.kind);
		if (!code.has_value()) {
			return true;
		}
		if (!advance() || !sum()) {
			return false;
		}
		emit(*code, 0, 2);
		if (comparison_of(current_.kind).has_value()) {
			return fail(current_.column, "comparisons do not chain; join them with 'and'");
		}
		return true;
	}

	bool sum() {
		if (!product()) {
			return false;
		}
		while (current_.kind == TokenKind::PLUS || current_.kind == TokenKind::MINUS) {
			const OpCode code = current_.kind == TokenKind::PLUS ? OpCode::ADD : OpCode::SUBTRACT;
			if (!advance() || !product()) {
				return false;
			}
			emit(code, 0, 2);
		}
		return true;
	}

	bool product() {
		if (!unary()) {
			return false;
		}
		while (current_.kind == TokenKind::STAR || current_.kind == TokenKind::SLASH) {
			const OpCode code = current_.kind == TokenKind::STAR ? OpCode::MULTIPLY : OpCode::DIVIDE;
			if (!advance() || !unary()) {
				return false;
			}
			emit(code, 0, 2);
		}
		return true;
	}

	bool unary() {
		if (current_.kind != TokenKind::MINUS) {
			return primary();
		}
		if (!advance() || !unary()) {
			return false;
		}
		emit(OpCode::NEGATE, 0, 1);
		return true;
	}

	bool primary() {
		const Token token = current_;
		switch (token.kind) {
			case TokenKind::NUMBER:
				program_.constants.push_back(token.value);
				emit(OpCode::CONSTANT, static_cast<std::uint32_t>(program_.constants.size() - 1), 0);
				return advance();
			case TokenKind::OPEN:
				if (!advance() || !disjunction()) {
					return false;
				}
				return expect(TokenKind::CLOSE, "expected ')'");
			case TokenKind::IDENTIFIER:
				if (!advance()) {
					return false;
				}
				if (current_.kind == TokenKind::OPEN && !token.quoted) {
					return call(token);
				}
				return metric(token);
			case TokenKind::END:
				return fail(token.column, "the expression ends too soon");
			default:
				return fail(token.column,
						"expected a number, a metric or '(', found '" + std::string(token.text) + "'");
		}
	}

	bool expect(TokenKind kind, const char *reason) {
		if (current_.kind != kind) {
			return fail(current_.column, reason);
		}
		return advance();
	}

	bool metric(const Token &token) {
		const std::optional<std::uint32_t> slot = metrics_.resolve(token.text);
		if (!slot.has_value()) {
			return fail(token.column, "unknown metric '" + std::string(token.text) + "'");
		}
		emit(OpCode::METRIC, *slot, 0);
		return true;
	}

	bool call(const Token &name) {
		const Function *function = nullptr;
		for (const Function &known : FUNCTIONS) {
			if (known.name == name.text) {
				function = &known;
			}
		}
		if (function == nullptr) {
			return fail(name.column, "unknown function '" + std::string(name.text) + "'; the functions are slope, "
																					 "min, max and changed");
		}
		if (function->code == OpCode::SLOPE && kind_ == ExpressionKind::SNAPSHOT) {
			return fail(name.column, "a snapshot is one reading, so it has no slope");
		}
		if (function->code == OpCode::CHANGED && kind_ == ExpressionKind::SNAPSHOT) {
			return fail(name.column, "a snapshot is one reading, so nothing has changed in it");
		}
		if (!advance() || !disjunction()) {
			return false;
		}
		if (function->code == OpCode::CHANGED) {
			emit(OpCode::CHANGED, static_cast<std::uint32_t>(program_.changes++), 1);
			return expect(TokenKind::CLOSE, "expected ')' after the argument");
		}
		if (!expect(TokenKind::COMMA, "expected ',' and a second argument")) {
			return false;
		}
		if (function->code == OpCode::SLOPE) {
			std::int64_t window_usec = 0;
			const std::size_t column = current_.column;
			if (!duration(window_usec)) {
				return false;
			}
			if (window_usec <= 0) {
				return fail(column, "a slope's window must be longer than 0");
			}
			program_.slope_windows_usec.push_back(window_usec);
			emit(OpCode::SLOPE, static_cast<std::uint32_t>(program_.slope_windows_usec.size() - 1), 1);
		} else {
			if (!disjunction()) {
				return false;
			}
			emit(function->code, 0, 2);
		}
		return expect(TokenKind::CLOSE, "expected ')' after the second argument");
	}

	/// Reads a duration (a number with `ms` or `s`) into `usec`.
	bool duration(std::int64_t &usec) {
		if (current_.kind != TokenKind::NUMBER || current_.measure != Measure::TIME) {
			return fail(current_.column, "expected a duration, a number with ms or s (such as 2s)");
		}
		usec = std::llround(current_.value * 1000.0);
		return advance();
	}

	Lexer lexer_;
	MetricResolver &metrics_;
	Program &program_;
	CompileError &error_;
	ExpressionKind kind_ = ExpressionKind::TRIGGER;
	Token current_;
	std::size_t depth_ = 0;
};

} // namespace

bool compile(std::string_view text, ExpressionKind kind, MetricResolver &metrics, Program &program,
		CompileError &error) {
	Parser parser(text, metrics, program, error);
	return parser.parse(kind);
}

} // namespace gubbins::trigger
