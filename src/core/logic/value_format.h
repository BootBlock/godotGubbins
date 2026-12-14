#pragma once

#include <cstddef>
#include <cstdint>
#include <limits>
#include <string_view>

namespace gubbins::logic {

/// What a row's value measures, which picks how it is shown. The same order and meaning as `GubbinsRowSpec::Unit`
/// (the engine side asserts the match).
enum class ValueUnit : std::uint8_t {
	NONE, ///< A bare number.
	MILLISECONDS, ///< "16.67 ms".
	COUNT, ///< A whole number with thousands separators: "12,345".
	BYTES, ///< Bytes, shown in the binary scale that suits them: "834 B", "512.0 MiB".
	PERCENT, ///< A value already in percent: "42.5 %".
	FRAMES_PER_SECOND, ///< "144 fps".
};

/// The key a row last showed, kept so a new value rewrites the row's text only when its key differs.
struct Shown {
	std::int64_t key;

	friend constexpr bool operator==(Shown left, Shown right) = default;
};

/// The key of a value that is not a number or is infinite, shown as "---". No finite value has it.
constexpr std::int64_t UNAVAILABLE = std::numeric_limits<std::int64_t>::min();
/// The most decimal places a value is shown with; a precision outside 0 to this is clamped.
constexpr int MAX_PRECISION = 4;
/// The largest magnitude of a value's shown digits taken as one integer (the decimal point removed); a value beyond
/// it shows as this, so every key formats within `MAX_FORMATTED`.
constexpr std::int64_t MAX_DIGITS_VALUE = 999'999'999'999'999;
/// The buffer size a caller gives `format`: the longest text any key formats to fits it.
constexpr std::size_t MAX_FORMATTED = 40;

/// Every character `format` writes, for every unit, precision and key. A view that draws values from glyphs it looked up
/// once (with no text shaping) looks up exactly these.
constexpr std::string_view FORMAT_ALPHABET = "0123456789-., %BKMGTimsfp";

/// The key of `value` as `unit` shows it with `precision` decimal places: two values show the same text if and only if
/// they have the same key (for the same unit and precision). The value is rounded half away from zero to the shown
/// places; COUNT always to a whole number; BYTES first picks its scale (B with no decimals under 1024 once rounded,
/// then KiB, MiB, GiB and TiB a step of 1024 apart, moving up when the rounded figure would reach 1024), and the key
/// carries the scale. A negative value keeps its sign unless it rounds to 0.
std::int64_t quantise(double value, ValueUnit unit, int precision);

/// Writes the text of `key` (from `quantise` with the same unit and precision) into `out` and returns its length: no
/// terminating NUL, nothing past `capacity` (a longer text is cut short there), and nothing allocated.
std::size_t format(std::int64_t key, ValueUnit unit, int precision, char *out, std::size_t capacity);

} // namespace gubbins::logic
