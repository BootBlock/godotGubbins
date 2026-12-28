#include "modules/remote/logic/node_text.h"

#include <algorithm>
#include <utility>

namespace gubbins::remote {

namespace {

constexpr std::string_view CLASS_PREFIX = "class:";
constexpr std::string_view GROUP_PREFIX = "group:";

constexpr std::string_view SECRET_PARTS[] = { "password", "passwd", "passphrase", "secret", "token", "api_key", "apikey", "access_key",
	"private_key", "credential" };

char lower(char letter) {
	return letter >= 'A' && letter <= 'Z' ? static_cast<char>(letter - 'A' + 'a') : letter;
}

/// The place after the character at `at`, which may have several bytes.
std::size_t after_character(std::string_view text, std::size_t at) {
	++at;
	while (at < text.size() && (static_cast<unsigned char>(text[at]) & 0xC0) == 0x80) {
		++at;
	}
	return at;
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

bool is_secret_name(std::string_view name) {
	std::string small(name);
	std::transform(small.begin(), small.end(), small.begin(), lower);
	return std::any_of(std::begin(SECRET_PARTS), std::end(SECRET_PARTS),
			[&small](std::string_view part) { return small.find(part) != std::string::npos; });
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

std::string NodeLines::text() const {
	std::string text;
	for (const Line &line : lines_) {
		if (!text.empty()) {
			text += '\n';
		}
		text.append(static_cast<std::size_t>(line.depth) * 2, ' ');
		text += line.name;
		text += ' ';
		text += *kinds_[line.kind];
		if (line.children > 0) {
			text += ", " + std::to_string(line.children) + (line.children == 1 ? " child" : " children");
		}
	}
	return text;
}

} // namespace gubbins::remote
