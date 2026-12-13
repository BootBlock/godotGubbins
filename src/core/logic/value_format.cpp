#include "core/logic/value_format.h"

#include <array>
#include <cmath>
#include <string_view>

namespace gubbins::logic {

namespace {

/// The number of byte scales: B, KiB, MiB, GiB and TiB.
constexpr std::size_t BYTE_SCALES = 5;
/// A BYTES key is the shown digits times this plus the scale.
constexpr std::int64_t SCALE_STRIDE = 8;
static_assert(static_cast<std::int64_t>(BYTE_SCALES) <= SCALE_STRIDE);
static_assert(MAX_DIGITS_VALUE <= (std::numeric_limits<std::int64_t>::max() - SCALE_STRIDE) / SCALE_STRIDE);

constexpr std::array<double, MAX_PRECISION + 1> POWERS_OF_TEN{ 1.0, 10.0, 100.0, 1000.0, 10000.0 };

constexpr std::array<std::string_view, BYTE_SCALES> BYTE_SUFFIXES{ " B", " KiB", " MiB", " GiB", " TiB" };

/// How many decimal digits `value` (not below 0) has.
constexpr std::size_t digit_count(std::int64_t value) {
	std::size_t count = 1;
	while (value >= 10) {
		value /= 10;
		++count;
	}
	return count;
}

constexpr std::size_t MAX_DIGITS = digit_count(MAX_DIGITS_VALUE);
/// The longest suffix any unit takes (" KiB", " fps").
constexpr std::size_t LONGEST_SUFFIX = 4;
// The longest text: a sign, every digit, a separator between each group of three and a decimal point (no unit has
// both, so this is an over-estimate), and the longest suffix. "---" is shorter.
static_assert(1 + MAX_DIGITS + (MAX_DIGITS - 1) / 3 + 1 + LONGEST_SUFFIX <= MAX_FORMATTED);
static_assert(MAX_DIGITS >= static_cast<std::size_t>(MAX_PRECISION) + 1);

int clamp_precision(int precision, ValueUnit unit) {
	if (unit == ValueUnit::COUNT || precision < 0) {
		return 0;
	}
	return precision > MAX_PRECISION ? MAX_PRECISION : precision;
}

/// `magnitude` (not below 0) rounded half away from zero and held to `MAX_DIGITS_VALUE`.
std::int64_t round_digits(double magnitude) {
	const double rounded = std::round(magnitude);
	return rounded >= static_cast<double>(MAX_DIGITS_VALUE) ? MAX_DIGITS_VALUE : static_cast<std::int64_t>(rounded);
}

std::int64_t quantise_bytes(double magnitude, int precision) {
	std::int64_t digits = round_digits(magnitude);
	if (digits < 1024) {
		return digits * SCALE_STRIDE;
	}
	const double places = POWERS_OF_TEN[static_cast<std::size_t>(precision)];
	const double limit = 1024.0 * places;
	double scaled = magnitude;
	for (std::size_t scale = 1; scale < BYTE_SCALES; ++scale) {
		scaled /= 1024.0;
		digits = round_digits(scaled * places);
		if (static_cast<double>(digits) < limit || scale + 1 == BYTE_SCALES) {
			return digits * SCALE_STRIDE + static_cast<std::int64_t>(scale);
		}
	}
	return digits * SCALE_STRIDE + static_cast<std::int64_t>(BYTE_SCALES - 1);
}

/// Appends to a caller's buffer, dropping whatever passes its capacity.
class Writer {
public:
	Writer(char *out, std::size_t capacity) : out_(out), capacity_(capacity) {}

	void put(char character) {
		if (length_ < capacity_) {
			out_[length_++] = character;
		}
	}

	void put(std::string_view text) {
		for (const char character : text) {
			put(character);
		}
	}

	std::size_t length() const { return length_; }

private:
	char *out_;
	std::size_t capacity_;
	std::size_t length_ = 0;
};

std::string_view suffix_of(ValueUnit unit) {
	switch (unit) {
		case ValueUnit::MILLISECONDS:
			return " ms";
		case ValueUnit::PERCENT:
			return " %";
		case ValueUnit::FRAMES_PER_SECOND:
			return " fps";
		case ValueUnit::NONE:
		case ValueUnit::COUNT:
		case ValueUnit::BYTES:
			break;
	}
	return {};
}

} // namespace

std::int64_t quantise(double value, ValueUnit unit, int precision) {
	if (!std::isfinite(value)) {
		return UNAVAILABLE;
	}
	const int places = clamp_precision(precision, unit);
	const double magnitude = std::fabs(value);
	const std::int64_t key = unit == ValueUnit::BYTES
			? quantise_bytes(magnitude, places)
			: round_digits(magnitude * POWERS_OF_TEN[static_cast<std::size_t>(places)]);
	// A value that rounds to 0 keeps no sign, so "-0" is never shown and 0 has one key.
	return value < 0.0 ? -key : key;
}

std::size_t format(std::int64_t key, ValueUnit unit, int precision, char *out, std::size_t capacity) {
	Writer writer(out, capacity);
	if (key == UNAVAILABLE) {
		writer.put("---");
		return writer.length();
	}
	int places = clamp_precision(precision, unit);
	std::int64_t magnitude = key < 0 ? -key : key;
	std::string_view suffix = suffix_of(unit);
	if (unit == ValueUnit::BYTES) {
		std::size_t scale = static_cast<std::size_t>(magnitude % SCALE_STRIDE);
		scale = scale < BYTE_SCALES ? scale : BYTE_SCALES - 1;
		magnitude /= SCALE_STRIDE;
		suffix = BYTE_SUFFIXES[scale];
		if (scale == 0) {
			places = 0;
		}
	}
	// A key from elsewhere may pass the limit; it shows as the limit, so the text always fits `MAX_FORMATTED`.
	magnitude = magnitude > MAX_DIGITS_VALUE ? MAX_DIGITS_VALUE : magnitude;

	// The digits, lowest first, padded with zeros so there is one before the decimal point.
	std::array<char, MAX_DIGITS> digits{};
	std::size_t count = 0;
	do {
		digits[count++] = static_cast<char>('0' + static_cast<int>(magnitude % 10));
		magnitude /= 10;
	} while (magnitude > 0);
	const std::size_t fraction = static_cast<std::size_t>(places);
	while (count <= fraction) {
		digits[count++] = '0';
	}

	if (key < 0) {
		writer.put('-');
	}
	for (std::size_t index = count; index > 0; --index) {
		const std::size_t position = index - 1;
		if (position + 1 == fraction) {
			writer.put('.');
		}
		writer.put(digits[position]);
		// COUNT has no fraction, so a separator follows each whole digit with a multiple of three digits after it.
		if (unit == ValueUnit::COUNT && position > 0 && position % 3 == 0) {
			writer.put(',');
		}
	}
	writer.put(suffix);
	return writer.length();
}

} // namespace gubbins::logic
