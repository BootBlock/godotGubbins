#include "core/logic/clock_format.h"

#include <array>

namespace gubbins::logic {

namespace {

constexpr std::int64_t USEC_PER_TENTH = 100'000;
constexpr std::int64_t TENTHS_PER_SECOND = 10;
constexpr std::int64_t SECONDS_PER_MINUTE = 60;
constexpr std::int64_t MINUTES_PER_HOUR = 60;

/// Appends `value`'s digits to `text` at `length`, padded with zeros to `width` digits.
void append_number(std::int64_t value, int width, std::array<char, MAX_CLOCK_FORMATTED> &text, std::size_t &length) {
	std::array<char, MAX_CLOCK_FORMATTED> digits{};
	std::size_t count = 0;
	do {
		digits[count++] = static_cast<char>('0' + value % 10);
		value /= 10;
	} while (value > 0 && count < digits.size());
	while (count < static_cast<std::size_t>(width) && count < digits.size()) {
		digits[count++] = '0';
	}
	while (count > 0 && length < text.size()) {
		text[length++] = digits[--count];
	}
}

} // namespace

std::size_t format_clock(std::int64_t usec, char *out, std::size_t capacity) {
	std::array<char, MAX_CLOCK_FORMATTED> text{};
	std::size_t length = 0;
	if (usec < 0) {
		for (const char dash : { '-', '-', '-' }) {
			text[length++] = dash;
		}
	} else {
		const std::int64_t tenths = usec / USEC_PER_TENTH;
		const std::int64_t seconds = tenths / TENTHS_PER_SECOND;
		const std::int64_t minutes = seconds / SECONDS_PER_MINUTE;
		const std::int64_t hours = minutes / MINUTES_PER_HOUR;
		if (hours > 0) {
			append_number(hours, 1, text, length);
			text[length++] = ':';
			append_number(minutes % MINUTES_PER_HOUR, 2, text, length);
		} else {
			append_number(minutes, 1, text, length);
		}
		text[length++] = ':';
		append_number(seconds % SECONDS_PER_MINUTE, 2, text, length);
		text[length++] = '.';
		append_number(tenths % TENTHS_PER_SECOND, 1, text, length);
	}
	const std::size_t written = length < capacity ? length : capacity;
	for (std::size_t index = 0; index < written; ++index) {
		out[index] = text[index];
	}
	return written;
}

} // namespace gubbins::logic
