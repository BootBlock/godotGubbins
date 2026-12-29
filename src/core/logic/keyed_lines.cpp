#include "core/logic/keyed_lines.h"

#include <algorithm>
#include <charconv>
#include <limits>
#include <system_error>
#include <utility>

namespace gubbins::logic {

namespace {

/// Calls `visit` with each whole line of `text` (one its newline ends), without the newline, until it answers true; a
/// last line a full buffer cut short is never visited.
template <typename Visit>
void for_each_whole_line(std::string_view text, Visit &&visit) {
	for (std::size_t end = text.find('\n'); end != std::string_view::npos; end = text.find('\n')) {
		if (visit(text.substr(0, end))) {
			return;
		}
		text.remove_prefix(end + 1);
	}
}

} // namespace

std::string_view without_blanks(std::string_view text) {
	while (!text.empty() && is_blank(text.front())) {
		text.remove_prefix(1);
	}
	while (!text.empty() && is_blank(text.back())) {
		text.remove_suffix(1);
	}
	return text;
}

std::optional<std::int64_t> whole_number(std::string_view text, int base) {
	std::int64_t value = 0;
	const char *end = text.data() + text.size();
	const auto [stop, error] = std::from_chars(text.data(), end, value, base);
	if (text.empty() || error != std::errc() || stop != end || value < 0) {
		return std::nullopt;
	}
	return value;
}

std::optional<std::int64_t> scaled(std::int64_t number, std::int64_t scale) {
	if (number > std::numeric_limits<std::int64_t>::max() / scale) {
		return std::nullopt;
	}
	return number * scale;
}

std::optional<std::string_view> find_keyed_text(std::string_view text, std::string_view key) {
	std::optional<std::string_view> found;
	for_each_whole_line(text, [&](std::string_view line) {
		if (line.size() > key.size() && line.starts_with(key) && line[key.size()] == ':') {
			found = without_blanks(line.substr(key.size() + 1));
			return true;
		}
		return false;
	});
	return found;
}

std::optional<KeyedNumber> find_keyed_number(std::string_view text, std::string_view key) {
	const std::optional<std::string_view> value = find_keyed_text(text, key);
	if (!value.has_value()) {
		return std::nullopt;
	}
	const std::size_t end = std::min(value->find_first_of(" \t"), value->size());
	const std::optional<std::int64_t> number = whole_number(value->substr(0, end));
	if (!number.has_value()) {
		return std::nullopt;
	}
	return KeyedNumber{ *number, without_blanks(value->substr(end)) };
}

std::optional<std::int64_t> find_kib_field(std::string_view text, std::string_view key) {
	const std::optional<KeyedNumber> value = find_keyed_number(text, key);
	if (!value.has_value() || value->unit != "kB") {
		return std::nullopt;
	}
	return scaled(value->number, KIB);
}

} // namespace gubbins::logic
