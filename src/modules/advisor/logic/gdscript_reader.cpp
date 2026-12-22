#include "modules/advisor/logic/gdscript_reader.h"

#include <algorithm>
#include <array>
#include <utility>

namespace gubbins::advisor {

namespace {

/// The words that are not values. `match` is one only where it starts a statement, since elsewhere it may be a name.
constexpr std::array<std::string_view, 27> KEYWORDS{ "and", "as", "await", "break", "breakpoint", "class", "class_name",
	"const", "continue", "elif", "else", "enum", "extends", "for", "func", "if", "in", "is", "not", "or", "pass",
	"return", "signal", "static", "var", "while", "yield" };
static_assert(std::is_sorted(KEYWORDS.begin(), KEYWORDS.end()));

constexpr std::array<std::string_view, 4> LONG_OPERATORS{ "**=", "<<=", ">>=", "..." };
constexpr std::array<std::string_view, 20> PAIR_OPERATORS{ ":=", "->", "==", "!=", "<=", ">=", "&&", "||", "**", "<<",
	">>", "+=", "-=", "*=", "/=", "%=", "&=", "|=", "^=", ".." };

/// The columns a tab is worth where spaces are mixed with it, which the engine refuses.
constexpr std::uint32_t TAB_COLUMNS = 4;

constexpr std::uint32_t NO_DEPTH = static_cast<std::uint32_t>(-1);

constexpr bool is_digit(char character) {
	return character >= '0' && character <= '9';
}

/// Letters, `_` and every byte of a character past ASCII.
constexpr bool is_word_start(char character) {
	return (character >= 'a' && character <= 'z') || (character >= 'A' && character <= 'Z') || character == '_' ||
			(static_cast<unsigned char>(character) & 0x80U) != 0;
}

constexpr bool is_word_part(char character) {
	return is_word_start(character) || is_digit(character);
}

constexpr bool is_quote(char character) {
	return character == '"' || character == '\'';
}

constexpr bool is_space(char character) {
	return character == ' ' || character == '\t' || character == '\r';
}

/// A run of tokens between line ends, before its blocks on one line and its `;` are parted.
struct Run {
	std::uint32_t first = 0;
	std::uint32_t end = 0;
	std::uint32_t indent = 0;
	bool continuation = false;
};

/// Parts a source into tokens, and those into runs. Every step takes at least one byte, so it always ends.
class Lexer {
public:
	Lexer(std::string_view source, ScriptText &out) : source_(source), out_(out) {}

	std::vector<Run> read() {
		if (source_.starts_with("\xEF\xBB\xBF")) {
			at_ = 3;
		}
		while (at_ < source_.size()) {
			if (line_start_) {
				start_line();
			} else {
				step();
			}
		}
		flush();
		out_.complete = out_.complete && depth_ == 0 && lambdas_.empty();
		return std::move(runs_);
	}

private:
	/// A lambda inside brackets whose body is on lines of its own: what to go back to when the body ends.
	struct Lambda {
		std::uint32_t depth = 0;
		/// The columns of the line its `func` is on: a line no deeper ends the body.
		std::uint32_t columns = 0;
		/// The indent of the run that holds it.
		std::uint32_t indent = 0;
	};

	char peek(std::size_t offset) const {
		return at_ + offset < source_.size() ? source_[at_ + offset] : '\0';
	}

	std::uint32_t token_count() const { return static_cast<std::uint32_t>(out_.tokens.size()); }

	/// Measures a line's indentation, and starts a run where none is open. A line that is blank or only a comment
	/// changes nothing.
	void start_line() {
		std::uint32_t columns = 0;
		while (is_space(peek(0))) {
			columns += peek(0) == '\t' ? TAB_COLUMNS : (peek(0) == ' ' ? 1U : 0U);
			++at_;
		}
		skip_comment();
		if (at_ >= source_.size()) {
			return;
		}
		if (source_[at_] == '\n') {
			++at_;
			++line_;
			return;
		}
		line_start_ = false;
		columns_ = columns;
		if (!in_run_ && !lambdas_.empty() && columns <= lambdas_.back().columns) {
			resume();
		}
		if (!in_run_) {
			in_run_ = true;
			continuation_ = false;
			indent_ = lambdas_.empty() ? columns : std::max(columns, lambdas_.back().indent + 1);
		}
	}

	void skip_comment() {
		if (peek(0) == '#') {
			at_ = std::min(source_.find('\n', at_), source_.size());
		}
	}

	/// Goes back to the brackets that hold the innermost lambda.
	void resume() {
		const Lambda lambda = lambdas_.back();
		lambdas_.pop_back();
		depth_ = lambda.depth;
		indent_ = lambda.indent;
		lambda_depth_ = NO_DEPTH;
		in_run_ = true;
		continuation_ = true;
	}

	/// Ends the open run.
	void flush() {
		if (token_count() > first_) {
			runs_.push_back(Run{ first_, token_count(), indent_, continuation_ });
		}
		first_ = token_count();
		in_run_ = false;
	}

	void end_line() {
		++at_;
		++line_;
		line_start_ = true;
		if (depth_ == 0) {
			flush();
		} else if (header_end_ == token_count()) {
			lambdas_.push_back(Lambda{ depth_, lambda_columns_, indent_ });
			flush();
			depth_ = 0;
			header_end_ = 0;
		}
	}

	void push(TokenKind kind, std::size_t start, std::uint32_t line) {
		out_.tokens.push_back(Token{ kind, source_.substr(start, at_ - start), line });
	}

	/// Whether the run's last token ends an operand.
	bool after_operand() const { return token_count() > first_ && ends_operand(out_.tokens.back()); }

	void step() {
		const char character = source_[at_];
		if (character == '\n') {
			end_line();
		} else if (is_space(character)) {
			++at_;
		} else if (character == '#') {
			skip_comment();
		} else if (character == '\\') {
			join_line();
		} else if (is_quote(character)) {
			string(0);
		} else if ((character == '&' || character == '^' || character == 'r') && is_quote(peek(1))) {
			string(1);
		} else if (is_digit(character) || (character == '.' && is_digit(peek(1)))) {
			number();
		} else if (is_word_start(character)) {
			word();
		} else if (character == '@' && is_word_start(peek(1))) {
			const std::size_t start = at_++;
			skip_word();
			push(TokenKind::ANNOTATION, start, line_);
		} else if (character == '$' || (character == '%' && !after_operand() &&
											   (is_word_start(peek(1)) || is_quote(peek(1))))) {
			node_path();
		} else {
			mark();
		}
	}

	/// A `\` at a line's end joins the next line to it; anywhere else it is dropped.
	void join_line() {
		++at_;
		std::size_t end = at_;
		while (end < source_.size() && is_space(source_[end])) {
			++end;
		}
		if (end < source_.size() && source_[end] == '\n') {
			++line_;
			++end;
		}
		at_ = end;
	}

	void skip_word() {
		while (at_ < source_.size() && is_word_part(source_[at_])) {
			++at_;
		}
	}

	/// Goes past a string whose first quote is at `at_`. Any string may run over several lines, as in the engine.
	void skip_string() {
		const char quote = source_[at_];
		const bool triple = peek(1) == quote && peek(2) == quote;
		const std::size_t length = triple ? std::size_t{ 3 } : std::size_t{ 1 };
		at_ += length;
		while (at_ < source_.size()) {
			const char character = source_[at_];
			if (character == '\n') {
				++line_;
			} else if (character == '\\') {
				if (peek(1) == '\n') {
					++line_;
				}
				at_ = std::min(at_ + 2, source_.size());
				continue;
			} else if (character == quote && (!triple || (peek(1) == quote && peek(2) == quote))) {
				at_ += length;
				return;
			}
			++at_;
		}
		out_.complete = false;
	}

	void string(std::size_t prefix) {
		const std::size_t start = at_;
		const std::uint32_t line = line_;
		at_ += prefix;
		skip_string();
		push(TokenKind::STRING, start, line);
	}

	void number() {
		const std::size_t start = at_;
		const char base = source_[at_] == '0' ? peek(1) : '\0';
		const bool based = base == 'x' || base == 'X' || base == 'b' || base == 'B';
		bool fraction = false;
		while (at_ < source_.size()) {
			const char character = source_[at_];
			if (!based && (character == 'e' || character == 'E') && (peek(1) == '+' || peek(1) == '-')) {
				at_ += 2;
			} else if (is_word_part(character)) {
				++at_;
			} else if (character == '.' && !based && !fraction && peek(1) != '.' && !is_word_start(peek(1))) {
				fraction = true;
				++at_;
			} else {
				break;
			}
		}
		push(TokenKind::NUMBER, start, line_);
	}

	void word() {
		const std::size_t start = at_;
		skip_word();
		const std::string_view text = source_.substr(start, at_ - start);
		const bool starts_run = token_count() == first_;
		const bool member = !starts_run && out_.tokens.back().is(".");
		const bool keyword = !member &&
				(std::binary_search(KEYWORDS.begin(), KEYWORDS.end(), text) || (starts_run && text == "match"));
		push(keyword ? TokenKind::KEYWORD : TokenKind::NAME, start, line_);
		if (keyword && text == "func" && depth_ > 0) {
			lambda_depth_ = depth_;
			lambda_columns_ = columns_;
		}
	}

	void node_path() {
		const std::size_t start = at_;
		const std::uint32_t line = line_;
		++at_;
		if (peek(0) == '%') {
			++at_;
		}
		if (is_quote(peek(0))) {
			skip_string();
		} else {
			skip_word();
			while (peek(0) == '/' && (is_word_start(peek(1)) || peek(1) == '%')) {
				at_ += 2;
				skip_word();
			}
		}
		push(TokenKind::NODE_PATH, start, line);
	}

	void mark() {
		const std::string_view rest = source_.substr(at_, 3);
		std::size_t length = 1;
		if (std::find(LONG_OPERATORS.begin(), LONG_OPERATORS.end(), rest) != LONG_OPERATORS.end()) {
			length = 3;
		} else if (std::find(PAIR_OPERATORS.begin(), PAIR_OPERATORS.end(), rest.substr(0, 2)) != PAIR_OPERATORS.end()) {
			length = 2;
		}
		const Token token{ TokenKind::OPERATOR, source_.substr(at_, length), line_ };
		if (closes_bracket(token)) {
			if (depth_ == 0 && !lambdas_.empty()) {
				// The bracket that holds the lambda closes on the body's last line.
				flush();
				resume();
			}
			if (depth_ > 0) {
				--depth_;
			} else {
				out_.complete = false;
			}
		} else if (opens_bracket(token)) {
			++depth_;
		}
		out_.tokens.push_back(token);
		at_ += length;
		if (depth_ > 0 && depth_ == lambda_depth_ && token.is(":")) {
			header_end_ = token_count();
			lambda_depth_ = NO_DEPTH;
		}
	}

	std::string_view source_;
	ScriptText &out_;
	std::vector<Run> runs_;
	std::vector<Lambda> lambdas_;
	std::size_t at_ = 0;
	std::uint32_t line_ = 1;
	/// The columns of the last line that is not blank.
	std::uint32_t columns_ = 0;
	/// The open run: its first token, its indent and whether it goes on after a lambda.
	std::uint32_t first_ = 0;
	std::uint32_t indent_ = 0;
	/// The brackets open, those outside the innermost lambda's body left out.
	std::uint32_t depth_ = 0;
	/// The brackets open at the last `func` whose `:` is still to come, and the columns of its line.
	std::uint32_t lambda_depth_ = NO_DEPTH;
	std::uint32_t lambda_columns_ = 0;
	/// The token count just past the last lambda header's `:`.
	std::uint32_t header_end_ = 0;
	bool line_start_ = true;
	bool in_run_ = false;
	bool continuation_ = false;
};

/// The first token of a statement past its annotations and their arguments.
std::uint32_t after_annotations(const std::vector<Token> &tokens, std::uint32_t at, std::uint32_t end) {
	while (at < end && tokens[at].kind == TokenKind::ANNOTATION) {
		++at;
		if (at < end && tokens[at].is("(")) {
			std::uint32_t depth = 0;
			do {
				if (opens_bracket(tokens[at])) {
					++depth;
				} else if (closes_bracket(tokens[at])) {
					--depth;
				}
				++at;
			} while (at < end && depth > 0);
		}
	}
	return at;
}

void add_statement(ScriptText &text, std::uint32_t first, std::uint32_t end, std::uint32_t indent, bool continuation) {
	if (first == end) {
		return;
	}
	Statement statement;
	statement.first = first;
	statement.end = end;
	statement.line = text.tokens[first].line;
	statement.last_line = text.tokens[end - 1].line;
	statement.indent = indent;
	statement.opens_block = text.tokens[end - 1].is(":");
	statement.continuation = continuation;
	text.statements.push_back(statement);
}

/// Parts `run` into statements at each `;` and after each block header's `:`.
void add_statements(ScriptText &text, const Run &run) {
	const std::vector<Token> &tokens = text.tokens;
	std::uint32_t indent = run.indent;
	std::uint32_t first = run.first;
	bool continuation = run.continuation;
	while (first < run.end) {
		const std::uint32_t head = after_annotations(tokens, first, run.end);
		// A variable's `:` is before its type, a `for`'s may be until its `in`, and a lambda's opens no block here.
		bool may_open = !continuation && head < run.end && !tokens[head].is("var") && !tokens[head].is("const") &&
				!tokens[head].is("static");
		if (!continuation && head + 1 < run.end && tokens[head].is("static")) {
			may_open = tokens[head + 1].is("func");
		}
		bool wait_in = head < run.end && tokens[head].is("for");
		std::uint32_t declaration = head;
		if (head < run.end && tokens[head].is("static")) {
			++declaration;
		}
		std::uint32_t depth = 0;
		std::uint32_t at = first;
		bool opened = false;
		for (; at < run.end; ++at) {
			const Token &token = tokens[at];
			if (opens_bracket(token)) {
				++depth;
			} else if (closes_bracket(token)) {
				depth -= depth > 0 ? 1U : 0U;
			} else if (depth > 0 || at < head) {
				continue;
			} else if (token.kind == TokenKind::KEYWORD && token.is("in")) {
				wait_in = false;
			} else if (token.kind == TokenKind::KEYWORD && token.is("func") && at != declaration) {
				may_open = false;
			} else if (token.is(";")) {
				break;
			} else if (token.is(":") && may_open && !wait_in) {
				opened = true;
				++at;
				break;
			}
		}
		add_statement(text, first, at, indent, continuation);
		if (opened) {
			++indent;
			first = at;
		} else {
			first = at + 1;
		}
		continuation = false;
	}
}

/// Fills each statement's parent and block end.
void link_blocks(std::vector<Statement> &statements) {
	std::vector<std::uint32_t> open;
	const std::uint32_t count = static_cast<std::uint32_t>(statements.size());
	for (std::uint32_t index = 0; index < count; ++index) {
		while (!open.empty() && statements[open.back()].indent >= statements[index].indent) {
			statements[open.back()].block_end = index;
			open.pop_back();
		}
		statements[index].parent = open.empty() ? NO_STATEMENT : open.back();
		open.push_back(index);
	}
	for (const std::uint32_t index : open) {
		statements[index].block_end = count;
	}
}

} // namespace

ScriptText read_gdscript(std::string_view source) {
	ScriptText text;
	const std::vector<Run> runs = Lexer(source, text).read();
	text.statements.reserve(runs.size());
	for (const Run &run : runs) {
		add_statements(text, run);
	}
	link_blocks(text.statements);
	return text;
}

std::uint32_t statement_head(const std::vector<Token> &tokens, const Statement &statement) {
	return after_annotations(tokens, statement.first, statement.end);
}

bool opens_lambda(const std::vector<Token> &tokens, const Statement &statement) {
	if (!statement.opens_block) {
		return false;
	}
	std::uint32_t at = statement.first;
	if (!statement.continuation) {
		// The `func` that a function starts with is no lambda's. A lambda's has no name after it there.
		at = statement_head(tokens, statement);
		at += at < statement.end && tokens[at].is("static") ? 1U : 0U;
		at += at + 1 < statement.end && tokens[at].is("func") && tokens[at + 1].kind == TokenKind::NAME ? 1U : 0U;
	}
	// From the end, so that a `:` at the depth of the last one is found before the `func` it belongs to.
	std::uint32_t depth = 0;
	for (std::uint32_t before = statement.end - 1; before > at; --before) {
		const Token &token = tokens[before - 1];
		if (closes_bracket(token)) {
			++depth;
		} else if (depth > 0) {
			depth -= opens_bracket(token) ? 1U : 0U;
		} else if (opens_bracket(token) || token.is(":")) {
			return false;
		} else if (token.kind == TokenKind::KEYWORD && token.is("func")) {
			return true;
		}
	}
	return false;
}

std::string_view string_content(const Token &token) {
	std::string_view text = token.text;
	if (!text.empty() && !is_quote(text.front())) {
		text.remove_prefix(1);
	}
	if (text.empty()) {
		return text;
	}
	const char quote = text.front();
	const bool triple = text.size() >= 3 && text[1] == quote && text[2] == quote;
	const std::size_t length = triple ? std::size_t{ 3 } : std::size_t{ 1 };
	text.remove_prefix(length);
	if (text.size() >= length && text.back() == quote) {
		text.remove_suffix(length);
	}
	return text;
}

bool ends_operand(const Token &token) {
	return token.kind == TokenKind::NAME || token.kind == TokenKind::NUMBER || token.kind == TokenKind::STRING ||
			token.kind == TokenKind::NODE_PATH || closes_bracket(token);
}

bool opens_bracket(const Token &token) {
	return token.kind == TokenKind::OPERATOR && (token.is("(") || token.is("[") || token.is("{"));
}

bool closes_bracket(const Token &token) {
	return token.kind == TokenKind::OPERATOR && (token.is(")") || token.is("]") || token.is("}"));
}

} // namespace gubbins::advisor
