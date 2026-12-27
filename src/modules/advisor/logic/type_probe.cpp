#include "modules/advisor/logic/type_probe.h"

#include <algorithm>
#include <charconv>
#include <system_error>

namespace gubbins::advisor {

namespace {

/// The start of each variable's name. A script that has it already is not asked about.
constexpr std::string_view PREFIX = "__gubbins_";
/// The type of the variables: the engine converts no other type to it. An operand of this type gives no error.
constexpr std::string_view MISFIT = "AABB";
/// The value whose type is known.
constexpr std::string_view KNOWN_VALUE = "1";
/// An operand that two errors give two types. No type has this name.
constexpr std::string_view UNSURE = "?";

/// The words of the error, around the type, the variable and the variable's type.
constexpr std::string_view BEFORE_TYPE = "Cannot assign a value of type ";
constexpr std::string_view BEFORE_NAME = " to variable \"";
constexpr std::string_view AFTER_NAME = "\" with specified type ";

/// `var __gubbins_3: AABB = (operand)`
void add_variable(std::string &to, std::uint32_t number, std::string_view operand) {
	to.append("var ").append(PREFIX).append(std::to_string(number)).append(": ").append(MISFIT);
	to.append(" = (").append(operand).append(")");
}

} // namespace

TypeProbe::TypeProbe(std::string_view source, const ScriptText &text) : source_(source), text_(text), answers_(1) {}

std::size_t TypeProbe::place_of(const Token &token) const {
	return static_cast<std::size_t>(token.text.data() - source_.data());
}

bool TypeProbe::can_hold(std::uint32_t statement, std::uint32_t first, std::uint32_t end) const {
	if (!text_.complete || statement >= text_.statements.size()) {
		return false;
	}
	const Statement &in = text_.statements[statement];
	if (in.continuation || first < in.first || first >= end || end > in.end) {
		return false;
	}
	const auto head_of = [&](const Statement &of) { return statement_head(text_.tokens, of); };
	const std::uint32_t head = head_of(in);
	if (head >= in.end || first < head || text_.tokens[head].is("else")) {
		return false;
	}
	bool iterates = !text_.tokens[head].is("for");
	for (std::uint32_t at = head; at < end; ++at) {
		const Token &token = text_.tokens[at];
		if (token.kind != TokenKind::KEYWORD) {
			continue;
		}
		if (token.is("func") || (token.is("await") && at >= first)) {
			return false;
		}
		// Before the `in` is the loop's own variable, which a line before the loop does not have.
		iterates = iterates || (token.is("in") && at < first);
	}
	if (!iterates) {
		return false;
	}
	// Up to the function, each block must be one of a statement, not of a lambda, and no arm's pattern.
	bool direct = true;
	for (std::uint32_t above = in.parent; above != NO_STATEMENT; above = text_.statements[above].parent) {
		const Statement &block = text_.statements[above];
		std::uint32_t word = head_of(block);
		if (!block.opens_block || opens_lambda(text_.tokens, block) || word >= block.end) {
			return false;
		}
		if (text_.tokens[word].is("static") && word + 1 < block.end) {
			++word;
		}
		if (text_.tokens[word].is("func")) {
			return true;
		}
		if (direct && text_.tokens[word].is("match")) {
			return false;
		}
		direct = false;
	}
	return false;
}

std::uint32_t TypeProbe::line_for(std::uint32_t statement) const {
	const std::uint32_t indent = text_.statements[statement].indent;
	std::uint32_t at = statement;
	while (at > 0) {
		const Statement &here = text_.statements[at];
		const std::uint32_t head = statement_head(text_.tokens, here);
		if (here.indent == indent && !here.continuation && head < here.end && !text_.tokens[head].is("elif")) {
			break;
		}
		--at;
	}
	return at;
}

std::uint32_t TypeProbe::ask(std::uint32_t statement, std::uint32_t first, std::uint32_t end) {
	const auto key = std::make_tuple(statement, first, end);
	if (const auto known = known_.find(key); known != known_.end()) {
		return known->second;
	}
	if (!can_hold(statement, first, end) || source_.find(PREFIX) != std::string_view::npos) {
		return NOT_ASKED;
	}
	const std::size_t from = place_of(text_.tokens[first]);
	const Token &last = text_.tokens[end - 1];
	const auto number = static_cast<std::uint32_t>(answers_.size());
	questions_.push_back({ place_of(text_.tokens[text_.statements[line_for(statement)].first]),
			source_.substr(from, place_of(last) + last.text.size() - from), number });
	answers_.emplace_back();
	known_.emplace(key, number);
	return number;
}

std::string TypeProbe::copy() const {
	std::vector<Question> questions = questions_;
	std::stable_sort(questions.begin(), questions.end(),
			[](const Question &one, const Question &other) { return one.at < other.at; });
	std::string out;
	out.reserve(source_.size() + questions.size() * 64);
	std::size_t done = 0;
	for (std::size_t index = 0; index < questions.size(); ++index) {
		const Question &question = questions[index];
		out.append(source_.substr(done, question.at - done));
		done = question.at;
		// A line of its own, as deep as the statement; on the line of another statement, a part of that line.
		const std::size_t line_end = source_.substr(0, question.at).rfind('\n');
		const std::size_t line = line_end == std::string_view::npos ? 0 : line_end + 1;
		const std::string_view before = source_.substr(line, question.at - line);
		const bool own_line = before.find_first_not_of(" \t") == std::string_view::npos;
		const std::string parting = own_line ? "\n" + std::string(before) : std::string("; ");
		if (index == 0) {
			add_variable(out, 0, KNOWN_VALUE);
			out.append(parting);
		}
		add_variable(out, question.number, question.operand);
		out.append(parting);
	}
	if (!questions.empty()) {
		out.append(source_.substr(done));
	}
	return out;
}

void TypeProbe::hear(std::string_view message) {
	const std::size_t start = message.find(BEFORE_TYPE);
	if (start == std::string_view::npos) {
		return;
	}
	message.remove_prefix(start + BEFORE_TYPE.size());
	const std::size_t type_end = message.find(BEFORE_NAME);
	if (type_end == std::string_view::npos || type_end == 0) {
		return;
	}
	const std::string_view type = message.substr(0, type_end);
	message.remove_prefix(type_end + BEFORE_NAME.size());
	if (!message.starts_with(PREFIX)) {
		return;
	}
	message.remove_prefix(PREFIX.size());
	std::uint32_t number = 0;
	const auto [past, error] = std::from_chars(message.data(), message.data() + message.size(), number);
	if (error != std::errc() || number >= answers_.size()) {
		return;
	}
	message.remove_prefix(static_cast<std::size_t>(past - message.data()));
	if (!message.starts_with(AFTER_NAME) || !message.substr(AFTER_NAME.size()).starts_with(MISFIT)) {
		return;
	}
	std::string &answer = answers_[number];
	if (answer.empty()) {
		answer = type;
	} else if (answer != type) {
		answer = UNSURE;
	}
}

std::string_view TypeProbe::type_of(std::uint32_t asked) const {
	if (asked == NOT_ASKED || asked >= answers_.size() || !is_sure() || answers_[asked] == UNSURE) {
		return {};
	}
	return answers_[asked];
}

} // namespace gubbins::advisor
