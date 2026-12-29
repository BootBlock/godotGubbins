#include "modules/remote/logic/node_text.h"

#include <algorithm>
#include <charconv>
#include <system_error>
#include <utility>

namespace gubbins::remote {

namespace {

constexpr std::string_view CLASS_PREFIX = "class:";
constexpr std::string_view GROUP_PREFIX = "group:";

/// Bytes that UTF-8 never has, around a marked string, so no text of the game can hold one.
constexpr char STRING_BEGINS = '\xFF';
constexpr char CUT_STRING_BEGINS = '\xFE';
constexpr char STRING_ENDS = '\xFD';
constexpr std::string_view BEGINNINGS = "\xFF\xFE";
/// The end of a cut string that only tells the redactor how a private value goes on. What was read past the shown part
/// has at least this length.
constexpr std::size_t UNSURE_BYTES = READ_CHARACTERS - SHOWN_CHARACTERS;

char lower(char letter) {
	return letter >= 'A' && letter <= 'Z' ? static_cast<char>(letter - 'A' + 'a') : letter;
}

/// Whether a character that began before `at` goes on there.
bool is_in_character(std::string_view text, std::size_t at) {
	return at < text.size() && (static_cast<unsigned char>(text[at]) & 0xC0) == 0x80;
}

/// The place after the character at `at`, which may have several bytes.
std::size_t after_character(std::string_view text, std::size_t at) {
	++at;
	while (is_in_character(text, at)) {
		++at;
	}
	return at;
}

void add_escaped(std::string &out, std::string_view text) {
	constexpr char DIGITS[] = "0123456789abcdef";
	for (const char letter : text) {
		const auto code = static_cast<unsigned char>(letter);
		switch (letter) {
			case '\n':
				out += "\\n";
				break;
			case '\r':
				out += "\\r";
				break;
			case '\t':
				out += "\\t";
				break;
			case '"':
			case '\\':
				out += '\\';
				out += letter;
				break;
			default:
				if (code < 0x20 || code == 0x7F) {
					out += { '\\', 'x', DIGITS[code >> 4], DIGITS[code & 0xF] };
				} else {
					out += letter;
				}
		}
	}
}

} // namespace

std::optional<NodeSearch> read_search(std::string_view text) {
	NodeSearch search;
	if (text.starts_with(CLASS_PREFIX)) {
		search.by = NodeSearch::By::CLASS;
		text.remove_prefix(CLASS_PREFIX.size());
	} else if (text.starts_with(GROUP_PREFIX)) {
		search.by = NodeSearch::By::GROUP;
		text.remove_prefix(GROUP_PREFIX.size());
	}
	search.what = std::string(text);
	return text.empty() ? std::nullopt : std::optional(std::move(search));
}

bool fits_pattern(std::string_view name, std::string_view pattern) {
	std::size_t at = 0;
	std::size_t in_pattern = 0;
	// Where to go on after the last star when the rest does not fit: the star takes one character more.
	std::size_t star = std::string_view::npos;
	std::size_t taken = 0;
	while (at < name.size()) {
		if (in_pattern < pattern.size() && pattern[in_pattern] == '*') {
			star = in_pattern++;
			taken = at;
		} else if (in_pattern < pattern.size() && pattern[in_pattern] == '?') {
			at = after_character(name, at);
			++in_pattern;
		} else if (in_pattern < pattern.size() && lower(name[at]) == lower(pattern[in_pattern])) {
			++at;
			++in_pattern;
		} else if (star != std::string_view::npos) {
			taken = after_character(name, taken);
			at = taken;
			in_pattern = star + 1;
		} else {
			return false;
		}
	}
	return pattern.find_first_not_of('*', in_pattern) == std::string_view::npos;
}

std::optional<std::string_view> enum_name(std::string_view hint, std::int64_t value) {
	std::int64_t number = 0;
	while (!hint.empty()) {
		const std::size_t end = std::min(hint.find(','), hint.size());
		std::string_view name = hint.substr(0, end);
		hint.remove_prefix(std::min(end + 1, hint.size()));
		if (const std::size_t colon = name.rfind(':'); colon != std::string_view::npos) {
			const std::string_view digits = name.substr(colon + 1);
			if (std::from_chars(digits.data(), digits.data() + digits.size(), number).ec != std::errc()) {
				return std::nullopt;
			}
			name = name.substr(0, colon);
		}
		if (number == value && !name.empty()) {
			return name;
		}
		++number; // One without a number follows the one before it.
	}
	return std::nullopt;
}

std::string marked_string(std::string_view text, bool is_cut) {
	std::string marked(1, is_cut ? CUT_STRING_BEGINS : STRING_BEGINS);
	marked += text;
	return marked + STRING_ENDS;
}

std::string finish_strings(std::string_view text, const std::function<void(std::string &, std::size_t)> &clean) {
	std::string finished;
	finished.reserve(text.size());
	while (true) {
		const std::size_t begins = text.find_first_of(BEGINNINGS);
		const std::size_t ends = begins == std::string_view::npos ? begins : text.find(STRING_ENDS, begins);
		std::string between(text.substr(0, begins));
		if (!between.empty()) {
			clean(between, 0);
			finished += between;
		}
		if (ends == std::string_view::npos) {
			return finished;
		}
		std::string part(text.substr(begins + 1, ends - begins - 1));
		const bool is_cut = text[begins] == CUT_STRING_BEGINS;
		clean(part, is_cut ? UNSURE_BYTES : 0);
		std::size_t shown = 0;
		for (std::size_t characters = 0; shown < part.size() && characters < SHOWN_CHARACTERS; ++characters) {
			shown = after_character(part, shown);
		}
		finished += '"';
		add_escaped(finished, std::string_view(part).substr(0, shown));
		finished += is_cut || shown < part.size() ? "\"..." : "\"";
		text.remove_prefix(ends + 1);
	}
}

std::size_t NodeLines::kind(const std::string &text) {
	const auto [found, is_new] = numbers_.try_emplace(text, kinds_.size());
	if (is_new) {
		kinds_.push_back(&found->first);
	}
	return found->second;
}

void NodeLines::add(std::string name, std::size_t kind, std::int32_t depth, std::int32_t children) {
	lines_.push_back({ std::move(name), kind, depth, children });
}

logic::TextEntries NodeLines::entries() const {
	logic::TextEntries entries;
	std::string text;
	for (const Line &line : lines_) {
		text = entries.ends.empty() ? "" : "\n";
		text.append(static_cast<std::size_t>(line.depth) * 2, ' ');
		text += line.name;
		text += ' ';
		text += *kinds_[line.kind];
		if (line.children > 0) {
			text += ", " + std::to_string(line.children) + (line.children == 1 ? " child" : " children");
		}
		entries.add(text);
	}
	return entries;
}

} // namespace gubbins::remote
