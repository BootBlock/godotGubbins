#include "modules/advisor/logic/script_facts.h"

#include <algorithm>
#include <array>

#include "modules/advisor/logic/gdscript_names.h"

namespace gubbins::advisor {

namespace {

constexpr std::array<std::string_view, 12> ASSIGNMENTS{ "=", "+=", "-=", "*=", "/=", "%=", "**=", "&=", "|=", "^=",
	"<<=", ">>=" };

/// The calls by which a script's setup fills a container of its own, with what stays its own.
constexpr std::array<std::string_view, 6> FILLING_CALLS{ "append", "append_array", "clear", "fill", "push_back",
	"resize" };

/// The calls that only say how much a container holds.
constexpr std::array<std::string_view, 2> SIZE_CALLS{ "is_empty", "size" };

/// The calls that write a property by its name, their first argument.
constexpr std::array<std::string_view, 5> NAMED_SETTERS{ "set", "set_deferred", "set_deferred_thread_group",
	"set_indexed", "set_thread_safe" };
/// The one that does so by its second.
constexpr std::string_view TWEEN = "tween_property";

/// The functions that the engine runs once, before a node's frames, and what makes it run the second again.
constexpr std::string_view INIT = "_init";
constexpr std::string_view READY = "_ready";
constexpr std::string_view READY_AGAIN = "request_ready";

template <std::size_t Count>
bool is_one_of(const std::array<std::string_view, Count> &names, std::string_view name) {
	return std::find(names.begin(), names.end(), name) != names.end();
}

/// Calls `take` with each part of `content` between a `:` or a `/`, as a path to a property is written.
template <typename Take>
void each_part(std::string_view content, Take take) {
	while (true) {
		const std::size_t end = content.find_first_of(":/");
		take(content.substr(0, end));
		if (end == std::string_view::npos) {
			return;
		}
		content.remove_prefix(end + 1);
	}
}

} // namespace

void ScriptFacts::read(const ScriptText &text, std::span<const std::uint32_t> ids, std::size_t names,
		std::span<const std::uint32_t> matches, std::span<const std::uint32_t> inside,
		std::span<const FunctionPlace> functions) {
	text_ = &text;
	ids_ = ids;
	matches_ = matches;
	inside_ = inside;
	names_.assign(names, NameFacts());
	first_exit_.assign(functions.size(), NOWHERE);
	mark_lambdas();
	mark_mentions();

	const std::uint32_t count = static_cast<std::uint32_t>(text.statements.size());
	std::size_t next = 0;
	std::uint32_t function_end = 0;
	Place place;
	for (std::uint32_t index = 0; index < count; ++index) {
		const Statement &statement = text.statements[index];
		close_loops(index);
		if (index >= function_end) {
			place.function = NOWHERE;
			place.setup = false;
		}
		if (next < functions.size() && functions[next].statement == index) {
			place.function = static_cast<std::uint32_t>(next);
			function_end = statement.block_end;
			++next;
			const std::uint32_t head = statement_head(text.tokens, statement);
			const bool init = is_at(head + 1, statement.end, INIT);
			const bool ready = is_at(head + 1, statement.end, READY);
			place.setup = ((init && !mentions(INIT)) || (ready && !mentions(READY) && !mentions(READY_AGAIN))) &&
					!waits(statement.first, text.statements[function_end - 1].end);
		}
		place.statement = index;
		place.first = statement.first;
		place.end = statement.end;
		read_statement(place);
	}
	close_loops(NOWHERE);
}

void ScriptFacts::close_loops(std::uint32_t statement) {
	while (!open_loops_.empty() && open_loops_.back().end <= statement) {
		const bool leaves = exits_[open_loops_.back().statement].leaves;
		open_loops_.pop_back();
		if (leaves && !open_loops_.empty()) {
			exits_[open_loops_.back().statement].leaves = true;
		}
	}
}

bool ScriptFacts::waits(std::uint32_t first, std::uint32_t end) const {
	for (std::uint32_t at = first; at < end; ++at) {
		if (lambda_[at] == 0 && (is_keyword(at, end, "await") || is_keyword(at, end, "yield"))) {
			return true;
		}
	}
	return false;
}

std::uint32_t ScriptFacts::whole_end(std::uint32_t statement) const {
	const std::vector<Statement> &statements = text_->statements;
	std::uint32_t end = statements[statement].block_end;
	while (end < statements.size() && statements[end].continuation &&
			statements[end].indent == statements[statement].indent) {
		end = statements[end].block_end;
	}
	return end;
}

bool ScriptFacts::is_reassigned_between(std::uint32_t id, std::uint32_t first, std::uint32_t end) const {
	const auto found = reassigned_at_.find(id);
	if (found == reassigned_at_.end()) {
		return false;
	}
	const auto at = std::lower_bound(found->second.begin(), found->second.end(), first);
	return at != found->second.end() && *at < end;
}

LoopExits ScriptFacts::exits_of(std::uint32_t statement) const {
	const auto found = exits_.find(statement);
	return found == exits_.end() ? LoopExits() : found->second;
}

std::uint32_t ScriptFacts::own_start(std::uint32_t at, std::uint32_t first) const {
	if (!is_before(at, 1, first, ".")) {
		return at;
	}
	return is_before(at, 2, first, "self") && !is_before(at, 3, first, ".") ? at - 2 : NOWHERE;
}

void ScriptFacts::mark_lambdas() {
	const std::vector<Token> &tokens = text_->tokens;
	const std::vector<Statement> &statements = text_->statements;
	lambda_.assign(tokens.size(), 0);
	// The statement past the body of the lambda being read.
	std::uint32_t body_end = 0;
	const std::uint32_t count = static_cast<std::uint32_t>(statements.size());
	for (std::uint32_t index = 0; index < count; ++index) {
		const Statement &statement = statements[index];
		if (index < body_end) {
			std::fill(lambda_.begin() + statement.first, lambda_.begin() + statement.end, std::uint8_t{ 1 });
			continue;
		}
		const std::uint32_t head = statement_head(tokens, statement);
		const std::uint32_t declared = is_at(head, statement.end, "static") ? head + 1 : head;
		for (std::uint32_t at = head; at < statement.end; ++at) {
			if (!is_keyword(at, statement.end, "func") || (at == declared && !statement.continuation)) {
				continue;
			}
			std::uint32_t end = at;
			// The bracket that closes what holds the lambda is inside that too.
			while (end < statement.end &&
					!(inside_[end] == inside_[at] && (closes_bracket(token(end)) || token(end).is(",")))) {
				lambda_[end] = 1;
				++end;
			}
			if (end == statement.end && index + 1 < count) {
				// Its body is on lines of its own, or goes on past a `;` on this one.
				body_end = std::max(body_end, statement.block_end);
				if (!statement.opens_block && inside_[at] == NOWHERE) {
					std::uint32_t more = statement.block_end;
					while (more < count && statements[more].line == statement.last_line &&
							statements[more].indent == statement.indent) {
						more = statements[more].block_end;
					}
					body_end = std::max(body_end, more);
				}
			}
			at = end;
		}
	}
}

void ScriptFacts::mark_mentions() {
	const std::uint32_t count = static_cast<std::uint32_t>(text_->tokens.size());
	std::unordered_map<std::string_view, std::uint32_t> by_name;
	for (std::uint32_t at = 0; at < count; ++at) {
		if (ids_[at] != NOWHERE) {
			by_name.try_emplace(token(at).text, ids_[at]);
			if (!is_before(at, 1, 0, "func")) {
				mentioned_.insert(token(at).text);
			}
		}
	}
	for (std::uint32_t at = 0; at < count; ++at) {
		if (token(at).kind != TokenKind::STRING && token(at).kind != TokenKind::NODE_PATH) {
			continue;
		}
		each_part(token(at).kind == TokenKind::STRING ? string_content(token(at)) : token(at).text,
				[this, &by_name](std::string_view part) {
					mentioned_.insert(part);
					const auto named = by_name.find(part);
					if (named != by_name.end()) {
						names_[named->second].in_text = true;
					}
				});
	}
}

void ScriptFacts::read_statement(const Place &place) {
	const std::uint32_t head = statement_head(text_->tokens, text_->statements[place.statement]);
	if (is_keyword(head, place.end, "for") || is_keyword(head, place.end, "while")) {
		if (lambda_[head] == 0) {
			open_loops_.push_back(OpenLoop{ place.statement, whole_end(place.statement) });
		}
	}
	for (std::uint32_t at = place.first; at < place.end; ++at) {
		const Token &here = token(at);
		if (here.kind == TokenKind::KEYWORD) {
			read_exit(place, at);
		} else if (here.kind == TokenKind::OPERATOR && is_one_of(ASSIGNMENTS, here.text)) {
			read_write(place, at);
		} else if (here.kind == TokenKind::NAME) {
			if (!keeps_to_itself(place, at)) {
				names_[ids_[at]].shared = true;
			}
			// A property's own `set` is no call.
			const bool accessor = place.function == NOWHERE && inside_[at] == NOWHERE &&
					(at == head || token(at - 1).is(":") || token(at - 1).is(","));
			writes_unknown_names_ = writes_unknown_names_ || (!accessor && writes_unknown_name(at, place.end));
		}
	}
}

void ScriptFacts::read_exit(const Place &place, std::uint32_t at) {
	if (lambda_[at] != 0 || place.function == NOWHERE) {
		return;
	}
	const Token &here = token(at);
	if (here.is("return") || here.is("await") || here.is("yield")) {
		first_exit_[place.function] = std::min(first_exit_[place.function], place.statement);
		if (!open_loops_.empty()) {
			exits_[open_loops_.back().statement].leaves = true;
		}
	} else if (!open_loops_.empty() && here.is("break")) {
		exits_[open_loops_.back().statement].breaks = true;
	} else if (!open_loops_.empty() && here.is("continue")) {
		exits_[open_loops_.back().statement].continues = true;
	}
}

void ScriptFacts::read_write(const Place &place, std::uint32_t op) {
	bool last = true;
	for (std::uint32_t at = op; at > place.first;) {
		--at;
		if (token(at).is("]") && matches_[at] != NOWHERE && matches_[at] >= place.first) {
			at = matches_[at];
			last = false;
			continue;
		}
		if (ids_[at] == NOWHERE) {
			return;
		}
		const std::uint32_t id = ids_[at];
		if (is_before(at, 1, place.first, "var") || is_before(at, 1, place.first, "const")) {
			return;
		}
		const bool setup = place.setup && lambda_[at] == 0 && own_start(at, place.first) != NOWHERE;
		NameFacts &facts = names_[id];
		facts.later_writes += setup ? 0U : 1U;
		written_in_.insert(pair_key(place.function, id));
		if (last) {
			facts.reassigned_later = facts.reassigned_later || !setup;
			reassigned_in_.insert(pair_key(place.function, id));
			reassigned_at_[id].push_back(at);
		}
		last = false;
		if (!is_before(at, 1, place.first, ".")) {
			return;
		}
		--at;
	}
}

bool ScriptFacts::makes_container(std::uint32_t first, std::uint32_t end) const {
	if (first >= end) {
		return false;
	}
	std::uint32_t open = first;
	if (token(first).text.starts_with("Packed") && is_value_type(token(first).text)) {
		++open; // It copies what it is given.
	} else if (!token(first).is("[") && !token(first).is("{")) {
		return false;
	}
	return open < end && opens_bracket(token(open)) && matches_[open] == end - 1;
}

bool ScriptFacts::keeps_to_itself(const Place &place, std::uint32_t at) const {
	const std::uint32_t end = place.end;
	if (is_before(at, 1, place.first, "var")) {
		// Its declaration: with no value, or with a new one.
		std::uint32_t value = at + 1;
		while (value < end && !token(value).is("=") && !token(value).is(":=")) {
			++value;
		}
		return value == end || makes_container(value + 1, end);
	}
	const std::uint32_t start = own_start(at, place.first);
	if (is_at(at + 1, end, "[")) {
		return true;
	}
	if (is_at(at + 1, end, ".") && at + 2 < end && is_at(at + 3, end, "(")) {
		const std::string_view method = token(at + 2).text;
		return is_one_of(SIZE_CALLS, method) ||
				(start != NOWHERE && place.setup && lambda_[at] == 0 && is_one_of(FILLING_CALLS, method));
	}
	if (start == NOWHERE) {
		return false;
	}
	if (is_at(at + 1, end, "=")) {
		return start == statement_head(text_->tokens, text_->statements[place.statement]) && place.setup &&
				lambda_[at] == 0 && makes_container(at + 2, end);
	}
	if (start >= place.first + 2 && token(start - 1).is("(") && token(start - 2).is("len") && is_at(at + 1, end, ")")) {
		return true;
	}
	return start > place.first && is_keyword(start - 1, end, "in") && (at + 1 == end || is_at(at + 1, end, ":"));
}

bool ScriptFacts::writes_unknown_name(std::uint32_t at, std::uint32_t end) const {
	const bool tween = token(at).is(TWEEN);
	if (!is_at(at + 1, end, "(") || !(tween || is_one_of(NAMED_SETTERS, token(at).text)) || is_before(at, 1, 0, "func")) {
		return false;
	}
	std::uint32_t name = at + 2;
	if (tween) {
		while (name < end && !token(name).is(",") && !closes_bracket(token(name))) {
			name = opens_bracket(token(name)) && matches_[name] < end ? matches_[name] + 1 : name + 1;
		}
		++name;
	}
	return !(name < end && token(name).kind == TokenKind::STRING && is_at(name + 1, end, ","));
}

} // namespace gubbins::advisor
