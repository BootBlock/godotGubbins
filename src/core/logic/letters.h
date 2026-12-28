#pragma once

#include <cstddef>
#include <string_view>

namespace gubbins::logic {

constexpr bool is_capital(char c) {
	return c >= 'A' && c <= 'Z';
}

constexpr bool is_small(char c) {
	return c >= 'a' && c <= 'z';
}

constexpr bool is_alpha(char c) {
	return is_capital(c) || is_small(c);
}

constexpr bool is_digit(char c) {
	return c >= '0' && c <= '9';
}

constexpr bool is_alnum(char c) {
	return is_alpha(c) || is_digit(c);
}

constexpr bool is_space(char c) {
	return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f' || c == '\v';
}

/// `c` as a small letter, where it is an ASCII capital.
constexpr char fold(char c) {
	return is_capital(c) ? static_cast<char>(c - 'A' + 'a') : c;
}

/// Whether `text` holds `word` at `at`, without regard to ASCII case (`word` folded).
constexpr bool folded_at(std::string_view text, std::size_t at, std::string_view word) {
	if (at + word.size() > text.size()) {
		return false;
	}
	for (std::size_t index = 0; index < word.size(); ++index) {
		if (fold(text[at + index]) != word[index]) {
			return false;
		}
	}
	return true;
}

/// Whether a character beyond ASCII is part of a word. Its signs, quotes, arrows, spaces and pictures are not.
constexpr bool is_wordy_character(char32_t c) {
	const bool latin_sign = c < 0xC0 && c != 0xAA && c != 0xB5 && c != 0xBA;
	return !(latin_sign || c == 0xD7 || c == 0xF7 || (c >= 0x2000 && c <= 0x2BFF) || (c >= 0x3000 && c <= 0x3004) ||
			(c >= 0x3008 && c <= 0x3020) || (c >= 0xFE00 && c <= 0xFE6F) || (c >= 0xFF00 && c <= 0xFF0F) ||
			(c >= 0xFF1A && c <= 0xFF20) || c == 0xFEFF || (c >= 0xFFF0 && c <= 0xFFFF) || (c >= 0x1F000 && c <= 0x1FAFF));
}

/// Whether the character that begins at `at` in UTF-8 `text` is part of a word: a letter, a digit, or the like of
/// another script. False at the end.
constexpr bool is_word_at(std::string_view text, std::size_t at) {
	if (at >= text.size()) {
		return false;
	}
	const auto first = static_cast<unsigned char>(text[at]);
	if (first < 0x80) {
		return is_alnum(text[at]);
	}
	const std::size_t more = first >= 0xF0 ? 3 : first >= 0xE0 ? 2 : 1;
	char32_t c = first & (0x3FU >> more);
	for (std::size_t index = at + 1; index <= at + more && index < text.size(); ++index) {
		c = (c << 6) | (static_cast<unsigned char>(text[index]) & 0x3FU);
	}
	return is_wordy_character(c);
}

/// Whether the character that ends before `at` is part of a word, or goes on there.
constexpr bool is_word_before(std::string_view text, std::size_t at) {
	const auto goes_on = [text](std::size_t index) { return index < text.size() && (static_cast<unsigned char>(text[index]) & 0xC0) == 0x80; };
	if (at == 0 || goes_on(at)) {
		return at > 0;
	}
	std::size_t begin = at - 1;
	while (begin > 0 && at - begin < 4 && goes_on(begin)) {
		--begin;
	}
	return is_word_at(text, begin);
}

} // namespace gubbins::logic
