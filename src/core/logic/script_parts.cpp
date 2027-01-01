#include "core/logic/script_parts.h"

#include <algorithm>
#include <array>
#include <cstddef>

namespace gubbins::logic {

namespace {

bool is_word_char(char one) {
	// Above ASCII: a part of a letter in UTF-8.
	return (one >= 'a' && one <= 'z') || (one >= 'A' && one <= 'Z') || (one >= '0' && one <= '9') || one == '_' || static_cast<unsigned char>(one) >= 0x80;
}

bool is_space(char one) {
	return one == ' ' || one == '\t' || one == '\r' || one == '\n';
}

std::string_view trimmed(std::string_view text) {
	while (!text.empty() && is_space(text.front())) {
		text.remove_prefix(1);
	}
	while (!text.empty() && is_space(text.back())) {
		text.remove_suffix(1);
	}
	return text;
}

/// `code` with a space for each character of a comment or inside a text. The places stay. A text of several lines is in one
/// line of the mask, so that none of its lines looks like a line of code.
std::string masked(std::string_view code) {
	std::string mask(code);
	const auto blank = [&mask](std::size_t at) { mask[at] = ' '; };
	for (std::size_t at = 0; at < code.size();) {
		if (code[at] == '#') {
			for (; at < code.size() && code[at] != '\n'; ++at) {
				blank(at);
			}
			continue;
		}
		if (code[at] != '"' && code[at] != '\'') {
			++at;
			continue;
		}
		const std::string_view one = code.substr(at, 1);
		const std::string three(3, code[at]);
		const std::string_view mark = code.substr(at, 3) == three ? std::string_view(three) : one;
		at += mark.size();
		while (at < code.size() && code.substr(at, mark.size()) != mark) {
			// Also in a raw text, a backslash keeps a quote from ending it.
			const std::size_t many = code[at] == '\\' && at + 1 < code.size() ? 2 : 1;
			for (std::size_t skipped = 0; skipped < many; ++skipped) {
				blank(at++);
			}
		}
		at = std::min(at + mark.size(), code.size());
	}
	return mask;
}

/// The next place of `word` as a whole word in `mask`, from `from` on.
std::size_t find_word(std::string_view mask, std::string_view word, std::size_t from = 0) {
	for (std::size_t at = mask.find(word, from); at != std::string_view::npos; at = mask.find(word, at + 1)) {
		const std::size_t end = at + word.size();
		if ((at == 0 || !is_word_char(mask[at - 1])) && (end == mask.size() || !is_word_char(mask[end]))) {
			return at;
		}
	}
	return std::string_view::npos;
}

/// Takes the word at the begin of `rest` away and gives it. Empty where there is none.
std::string_view take_word(std::string_view &rest) {
	rest = trimmed(rest);
	const auto end = std::find_if_not(rest.begin(), rest.end(), is_word_char);
	const std::string_view word = rest.substr(0, static_cast<std::size_t>(end - rest.begin()));
	rest.remove_prefix(word.size());
	return word;
}

int depth_change(char one) {
	return one == '(' || one == '[' || one == '{' ? 1 : one == ')' || one == ']' || one == '}' ? -1
																								 : 0;
}

/// Takes the annotations at the begin of `rest` away, with what stands in their brackets.
void skip_annotations(std::string_view &rest) {
	for (rest = trimmed(rest); rest.starts_with('@'); rest = trimmed(rest)) {
		rest.remove_prefix(1);
		take_word(rest);
		if (!rest.starts_with('(')) {
			continue;
		}
		int depth = 0;
		do {
			depth += depth_change(rest.front());
			rest.remove_prefix(1);
		} while (depth > 0 && !rest.empty());
	}
}

/// Whether a `func` after `before`, which is the rest of its line, begins a method and no lambda.
bool begins_method(std::string_view before) {
	skip_annotations(before);
	return before.empty() || before == "static";
}

bool has_lambda(std::string_view mask) {
	int depth = 0;
	std::size_t line = 0;
	bool goes_on = false;
	for (std::size_t at = 0; at < mask.size(); ++at) {
		depth += depth_change(mask[at]);
		if (mask[at] == '\n') {
			goes_on = trimmed(mask.substr(line, at - line)).ends_with('\\');
			line = at + 1;
		} else if (mask[at] == 'f' && find_word(mask.substr(0, std::min(at + 5, mask.size())), "func", at) == at &&
				(depth > 0 || goes_on || !begins_method(mask.substr(line, at - line)))) {
			return true;
		}
	}
	return false;
}

bool is_digit(char one) {
	return one >= '0' && one <= '9';
}

/// The type of a number, or empty where `value` is none.
std::string_view number_type(std::string_view value) {
	if (value.starts_with('-') || value.starts_with('+')) {
		value = trimmed(value.substr(1));
	}
	if (value.empty() || !(is_digit(value.front()) || (value.front() == '.' && value.size() > 1))) {
		return {};
	}
	if (value.starts_with("0x") || value.starts_with("0b")) {
		return std::all_of(value.begin(), value.end(), is_word_char) ? "int" : std::string_view();
	}
	bool is_float = false;
	for (std::size_t at = 0; at < value.size(); ++at) {
		const char one = value[at];
		const bool is_exponent = one == 'e' || one == 'E';
		const bool is_its_sign = at > 0 && (one == '-' || one == '+') && (value[at - 1] == 'e' || value[at - 1] == 'E');
		if (!is_digit(one) && one != '_' && one != '.' && !is_exponent && !is_its_sign) {
			return {};
		}
		is_float = is_float || one == '.' || is_exponent;
	}
	return is_float ? "float" : "int";
}

/// Whether the bracket at the begin of `mask` closes at its end.
bool is_one_bracket(std::string_view mask) {
	int depth = 0;
	for (std::size_t at = 0; at < mask.size(); ++at) {
		depth += depth_change(mask[at]);
		if (depth == 0) {
			return at > 0 && at + 1 == mask.size();
		}
	}
	return false;
}

/// The type of a text, or empty where `mask`, which has a space for each character in a text, is none.
std::string_view text_type(std::string_view mask) {
	const std::string_view type = mask.starts_with('&') ? "StringName" : mask.starts_with('^') ? "NodePath"
																							  : "String";
	if (mask.starts_with('&') || mask.starts_with('^') || mask.starts_with("r\"") || mask.starts_with("r'")) {
		mask.remove_prefix(1);
	}
	const char mark = mask.empty() ? ' ' : mask.front();
	const std::size_t inner = mask.find_first_not_of(mark);
	const std::size_t rest = inner == std::string_view::npos ? inner : mask.find_first_not_of(' ', inner);
	const bool is_text = (mark == '"' || mark == '\'') && (rest == std::string_view::npos || mask.find_first_not_of(mark, rest) == std::string_view::npos);
	return is_text ? type : std::string_view();
}

/// The type that a value gives its variable, where its text alone tells it. Else empty.
std::string_view value_type(std::string_view mask) {
	if (mask == "true" || mask == "false") {
		return "bool";
	}
	if (const std::string_view number = number_type(mask); !number.empty()) {
		return number;
	}
	if (const std::string_view text = text_type(mask); !text.empty()) {
		return text;
	}
	const std::size_t open = mask.find_first_of("([{");
	if (open == std::string_view::npos || !is_one_bracket(mask.substr(open))) {
		return {};
	}
	if (open == 0) {
		return mask.front() == '[' ? "Array" : mask.front() == '{' ? "Dictionary"
																   : std::string_view();
	}
	// Vector2(1, 2) or Boat.new(1): the name of a class, which a capital begins.
	std::string_view name = mask.substr(0, open);
	if (mask[open] != '(' || name.front() < 'A' || name.front() > 'Z') {
		return {};
	}
	if (name.ends_with(".new")) {
		name.remove_suffix(4);
	} else if (name.find('.') != std::string_view::npos) {
		return {};
	}
	return std::all_of(name.begin(), name.end(), [](char one) { return is_word_char(one) || one == '.'; }) ? name : std::string_view();
}

/// The value at the begin of `mask`, without the `set` and `get` of its variable.
std::string_view value_of(std::string_view mask) {
	// The colon of a lambda is no begin of them.
	if (find_word(mask, "func") < mask.find(':')) {
		return trimmed(mask);
	}
	int depth = 0;
	const auto end = std::find_if(mask.begin(), mask.end(), [&depth](char one) {
		depth += depth_change(one);
		return depth == 0 && one == ':';
	});
	return trimmed(mask.substr(0, static_cast<std::size_t>(end - mask.begin())));
}

/// What the type of a variable comes from. `mask` and `text` begin after its name.
std::string type_of(std::string_view mask, std::string_view text) {
	int depth = 0;
	std::size_t end = 0;
	for (; end < mask.size(); ++end) {
		depth += depth_change(mask[end]);
		if (depth == 0 && (mask[end] == '=' || (mask[end] == ':' && end > 0 && trimmed(mask.substr(0, end)).size() > 1))) {
			break;
		}
	}
	const std::string_view named = trimmed(mask.substr(0, end));
	if (named == ":") {
		// `:=` takes the type of the value.
		// The mask ends before a comment that follows.
		const std::string_view value = value_of(mask.substr(end + 1));
		if (const std::string_view type = value_type(value); !type.empty()) {
			return ": " + std::string(type);
		}
		return std::string(text.substr(static_cast<std::size_t>(value.data() - mask.data()), value.size()));
	}
	return std::string(named);
}

/// Puts the first line of the class `part` into its head and the lines after it into its body, without the spaces that
/// the first of them begins with.
void split_class(ScriptPart &part) {
	const std::string_view text = part.text;
	const std::string mask = masked(text);
	const std::size_t first = mask.find('\n');
	part.head = text.substr(0, first);
	if (first == std::string::npos) {
		return;
	}
	std::string_view edge;
	for (std::size_t line = first + 1; line < mask.size();) {
		const std::size_t end = std::min(mask.find('\n', line), mask.size());
		const std::string_view masked_line = std::string_view(mask).substr(line, end - line);
		if (edge.empty() && !trimmed(masked_line).empty()) {
			edge = masked_line.substr(0, static_cast<std::size_t>(std::find_if_not(masked_line.begin(), masked_line.end(), is_space) - masked_line.begin()));
		}
		std::string_view kept = text.substr(line, end - line);
		if (!edge.empty() && masked_line.starts_with(edge)) {
			kept.remove_prefix(edge.size());
		}
		part.body += std::string(kept) + "\n";
		line = end + 1;
	}
}

/// What the statement `text` says that its class extends, or empty.
std::string base_in(std::string_view text) {
	const std::string mask = masked(text);
	const std::size_t at = find_word(mask, "extends");
	if (at == std::string_view::npos) {
		return {};
	}
	// The mask ends before a comment that follows, and a path has its characters only in the text.
	std::string_view named = trimmed(std::string_view(mask).substr(at, std::min(mask.find('\n', at), mask.size()) - at));
	if (named.ends_with(':')) {
		named = trimmed(named.substr(0, named.size() - 1));
	}
	return std::string(text.substr(at, named.size()));
}

/// What the class with the statements `parts` extends, or empty.
std::string base_of(const std::vector<ScriptPart> &parts) {
	for (const ScriptPart &part : parts) {
		if (std::string base = part.kind == ScriptPart::Kind::OTHER ? base_in(part.text) : std::string(); !base.empty()) {
			return base;
		}
	}
	return {};
}

/// What an inner class extends: its first line tells it, or a statement in it.
std::string base_of(const ScriptPart &inner) {
	std::string base = base_in(inner.head);
	return base.empty() ? base_of(script_parts(inner.body)) : base;
}

ScriptPart part_of(std::string_view text, std::string_view mask) {
	ScriptPart part;
	part.text = std::string(trimmed(text));
	part.has_lambda = has_lambda(mask);
	std::string_view rest = mask;
	skip_annotations(rest);
	std::string_view word = take_word(rest);
	part.is_static = word == "static";
	if (word == "static" || word == "abstract") {
		word = take_word(rest);
	}
	if (word == "var") {
		part.kind = ScriptPart::Kind::VARIABLE;
	} else if (word == "func") {
		part.kind = ScriptPart::Kind::FUNCTION;
	} else if (word == "class") {
		part.kind = ScriptPart::Kind::CLASS;
	} else {
		return part;
	}
	part.name = std::string(take_word(rest));
	if (part.kind == ScriptPart::Kind::CLASS) {
		split_class(part);
	}
	if (part.kind == ScriptPart::Kind::VARIABLE) {
		const std::size_t at = static_cast<std::size_t>(rest.data() - mask.data());
		part.type = type_of(mask.substr(at), text.substr(at));
	}
	return part;
}

const ScriptPart *find_part(const std::vector<ScriptPart> &parts, const ScriptPart &like) {
	const auto found = std::find_if(parts.begin(), parts.end(), [&like](const ScriptPart &part) { return part.kind == like.kind && part.name == like.name; });
	return found == parts.end() ? nullptr : &*found;
}

/// The variables with a lambda in their value, in order. The engine pairs these lambdas by their number.
std::vector<std::string> values_with_lambda(const std::vector<ScriptPart> &parts) {
	std::vector<std::string> texts;
	for (const ScriptPart &part : parts) {
		if (part.kind == ScriptPart::Kind::VARIABLE && part.has_lambda) {
			texts.push_back(part.text);
		}
	}
	return texts;
}

} // namespace

std::vector<ScriptPart> script_parts(std::string_view code) {
	const std::string mask = masked(code);
	const std::string_view view = mask;
	std::vector<ScriptPart> parts;
	std::size_t begin = std::string_view::npos;
	int depth = 0;
	bool goes_on = false;
	// An annotation on a line of its own belongs to the statement after it.
	const auto is_only_annotations = [&view](std::size_t from, std::size_t to) {
		std::string_view rest = view.substr(from, to - from);
		skip_annotations(rest);
		return rest.empty();
	};
	const auto close = [&](std::size_t end) {
		if (begin != std::string_view::npos) {
			parts.push_back(part_of(code.substr(begin, end - begin), view.substr(begin, end - begin)));
		}
	};
	for (std::size_t line = 0; line < view.size();) {
		const std::size_t end = std::min(view.find('\n', line), view.size());
		const std::string_view text = view.substr(line, end - line);
		const bool begins = depth == 0 && !goes_on && !text.empty() && !is_space(text.front());
		if (begins && (begin == std::string_view::npos || !is_only_annotations(begin, line))) {
			close(line);
			begin = line;
		}
		for (const char one : text) {
			depth += depth_change(one);
		}
		goes_on = trimmed(text).ends_with('\\');
		line = end + 1;
	}
	close(view.size());
	return parts;
}

namespace {

/// Adds to `loss` what the class with the statements `before` loses as it gets `after`. `of` comes before each name.
void add_loss(ScriptLoss &loss, std::string_view before, std::string_view after, const std::string &of) {
	const std::vector<ScriptPart> old_parts = script_parts(before);
	const std::vector<ScriptPart> new_parts = script_parts(after);
	const bool keeps_values = values_with_lambda(old_parts) == values_with_lambda(new_parts);
	for (const ScriptPart &part : old_parts) {
		const ScriptPart *now = find_part(new_parts, part);
		const bool is_variable = part.kind == ScriptPart::Kind::VARIABLE;
		if (part.kind == ScriptPart::Kind::CLASS) {
			add_loss(loss, part.body, now == nullptr ? std::string_view() : std::string_view(now->body), of + part.name + ".");
			loss.changes_base = loss.changes_base || (now != nullptr && base_of(*now) != base_of(part));
			continue;
		}
		if (part.has_lambda && (is_variable ? !keeps_values : now == nullptr || now->text != part.text)) {
			loss.lambdas.push_back(of + part.name);
		}
		if (is_variable && (now == nullptr || now->type != part.type || now->is_static != part.is_static)) {
			loss.lost_variables.push_back(of + part.name);
		}
		if (part.kind == ScriptPart::Kind::FUNCTION && now == nullptr) {
			loss.lost_functions.push_back(of + part.name);
		}
	}
	for (const ScriptPart &part : new_parts) {
		// A class that is new has no objects yet.
		if (part.kind == ScriptPart::Kind::VARIABLE && find_part(old_parts, part) == nullptr) {
			loss.new_variables.push_back(of + part.name);
		}
	}
}

void add_waiting(std::vector<std::string> &names, std::string_view code, const std::string &of) {
	for (const ScriptPart &part : script_parts(code)) {
		if (part.kind == ScriptPart::Kind::CLASS) {
			add_waiting(names, part.body, of + part.name + ".");
		} else if (!part.name.empty() && names_word(part.text, "await")) {
			names.push_back(of + part.name);
		}
	}
}

} // namespace

ScriptLoss script_loss(std::string_view before, std::string_view after) {
	ScriptLoss loss;
	add_loss(loss, before, after, {});
	loss.changes_base = loss.changes_base || base_of(script_parts(before)) != base_of(script_parts(after));
	return loss;
}

std::vector<std::string> waiting_functions(std::string_view code) {
	std::vector<std::string> names;
	add_waiting(names, code, {});
	return names;
}

bool has_static_variable(std::string_view code) {
	const std::vector<ScriptPart> parts = script_parts(code);
	return std::any_of(parts.begin(), parts.end(), [](const ScriptPart &part) {
		return part.kind == ScriptPart::Kind::CLASS ? has_static_variable(part.body) : part.kind == ScriptPart::Kind::VARIABLE && part.is_static;
	});
}

bool starts_threads(std::string_view code) {
	constexpr std::array<std::string_view, 2> WORDS{ "Thread", "WorkerThreadPool" };
	const std::string mask = masked(code);
	return std::any_of(WORDS.begin(), WORDS.end(), [&mask](std::string_view word) { return find_word(mask, word) != std::string_view::npos; });
}

bool names_word(std::string_view code, std::string_view word) {
	return find_word(masked(code), word) != std::string_view::npos;
}

} // namespace gubbins::logic
