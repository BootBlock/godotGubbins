#include "modules/diagnose/logic/idle_hook.h"

#include <algorithm>
#include <array>
#include <optional>

namespace gubbins::diagnose {

namespace {

/// The global functions that only write a message. Not `push_error`, `push_warning` and `printerr`: a game must report
/// those.
constexpr std::array<std::string_view, 7> PRINTS{ "print", "print_debug", "print_rich", "print_verbose", "printraw",
	"prints", "printt" };

template <std::size_t Size>
bool is_one_of(const std::array<std::string_view, Size> &words, std::string_view word) {
	return std::find(words.begin(), words.end(), word) != words.end();
}

/// The place of the name of the function that `statement` declares, or the statement's end where it declares none.
std::uint32_t function_name(const logic::ScriptText &text, const logic::Statement &statement) {
	const std::uint32_t head = logic::statement_head(text.tokens, statement);
	return head + 1 < statement.end && text.tokens[head].is("func") ? head + 1 : statement.end;
}

/// Reads one script's statements.
class HookReader {
public:
	explicit HookReader(const logic::ScriptText &text) : text_(text) {}

	std::optional<LogHook> read(std::uint32_t function) const {
		const logic::Statement &header = text_.statements[function];
		const std::uint32_t name = function_name(text_, header);
		if (name == header.end || !is_one_of(HOOKS, token(name).text) || !header.opens_block) {
			return std::nullopt;
		}
		const std::uint32_t first = function + 1;
		if (first >= header.block_end) {
			return std::nullopt;
		}
		LogHook hook{ token(name).text, header.line, {}, true };
		const logic::Statement &check = text_.statements[first];
		if (!read_check(check, hook) || names_after(header, name, hook.flag)) {
			return std::nullopt;
		}
		const std::uint32_t inside = first + 1;
		const bool leaves = check.block_end == inside + 1 && size(inside) == 1 &&
				token(text_.statements[inside].first).is("return");
		if (leaves) {
			// The rest prints where the check does not leave.
			hook.prints_when = !hook.prints_when;
			return only_prints(check.block_end, header.block_end) ? std::optional(hook) : std::nullopt;
		}
		const bool whole = check.block_end == header.block_end && only_prints(inside, check.block_end);
		return whole ? std::optional(hook) : std::nullopt;
	}

private:
	const logic::Token &token(std::uint32_t at) const { return text_.tokens[at]; }
	std::uint32_t size(std::uint32_t statement) const {
		return text_.statements[statement].end - text_.statements[statement].first;
	}

	/// Reads `if flag:` or `if not flag:`.
	bool read_check(const logic::Statement &check, LogHook &hook) const {
		std::uint32_t at = check.first;
		if (!check.opens_block || !token(at).is("if")) {
			return false;
		}
		++at;
		if (at < check.end && (token(at).is("not") || token(at).is("!"))) {
			hook.prints_when = false;
			++at;
		}
		if (at + 2 != check.end || token(at).kind != logic::TokenKind::NAME || !is_plain_variable(token(at).text)) {
			return false;
		}
		hook.flag = token(at).text;
		return true;
	}

	/// Whether `statement` has the name `name` after the place `at`: a parameter of that name hides the variable.
	bool names_after(const logic::Statement &statement, std::uint32_t at, std::string_view name) const {
		const auto begin = text_.tokens.begin();
		return std::any_of(begin + at + 1, begin + statement.end, [&](const logic::Token &token) { return token.is(name); });
	}

	/// Whether the script declares `name` as a variable of the object with no `set` and no `get`.
	bool is_plain_variable(std::string_view name) const {
		for (const logic::Statement &statement : text_.statements) {
			if (statement.parent != logic::NO_STATEMENT || statement.continuation) {
				continue;
			}
			const std::uint32_t head = logic::statement_head(text_.tokens, statement);
			if (head + 1 < statement.end && token(head).is("var") && token(head + 1).is(name)) {
				return !statement.opens_block && !names_accessor(statement);
			}
		}
		return false;
	}

	/// `var a = 1: set = _set_a`, on one line.
	bool names_accessor(const logic::Statement &statement) const {
		for (std::uint32_t at = statement.first; at + 1 < statement.end; ++at) {
			if ((token(at).is("set") || token(at).is("get")) && token(at + 1).is("=")) {
				return true;
			}
		}
		return false;
	}

	/// Whether the statements from `first` up to `end` are one or more, and each is one call that prints.
	bool only_prints(std::uint32_t first, std::uint32_t end) const {
		if (first >= end) {
			return false;
		}
		for (std::uint32_t at = first; at < end; ++at) {
			if (!is_print(text_.statements[at])) {
				return false;
			}
		}
		return true;
	}

	bool is_print(const logic::Statement &statement) const {
		if (statement.end - statement.first < 3 || statement.continuation ||
				!is_one_of(PRINTS, token(statement.first).text) || !token(statement.first + 1).is("(")) {
			return false;
		}
		std::uint32_t depth = 0;
		for (std::uint32_t at = statement.first + 1; at < statement.end; ++at) {
			if (logic::opens_bracket(token(at))) {
				++depth;
			} else if (logic::closes_bracket(token(at)) && --depth == 0) {
				return at + 1 == statement.end;
			}
		}
		return false;
	}

	const logic::ScriptText &text_;
};

} // namespace

std::vector<LogHook> log_hooks(const logic::ScriptText &text) {
	std::vector<LogHook> hooks;
	if (!text.complete) {
		return hooks;
	}
	const HookReader reader(text);
	for (std::uint32_t at = 0; at < text.statements.size(); ++at) {
		if (text.statements[at].parent != logic::NO_STATEMENT) {
			continue;
		}
		if (const std::optional<LogHook> hook = reader.read(at)) {
			hooks.push_back(*hook);
		}
	}
	return hooks;
}

bool may_declare(const logic::ScriptText &text, std::string_view name) {
	return !text.complete ||
			std::any_of(text.statements.begin(), text.statements.end(), [&](const logic::Statement &statement) {
				const std::uint32_t at = function_name(text, statement);
				return statement.parent == logic::NO_STATEMENT && at != statement.end && text.tokens[at].is(name);
			});
}

} // namespace gubbins::diagnose
