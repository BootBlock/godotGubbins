#pragma once

#include <cstdint>
#include <optional>
#include <string_view>

/// Texts of lines `<key>: <value>`, as Linux's `/proc` files have them, read without the engine or the platform. A line
/// that a full buffer cut short reads as missing.
namespace gubbins::logic {

inline constexpr std::int64_t KIB = 1024;
inline constexpr std::int64_t MIB = 1024 * 1024;

constexpr bool is_blank(char c) {
	return c == ' ' || c == '\t';
}

/// `text` without the blanks at its two ends.
std::string_view without_blanks(std::string_view text);

/// The whole number `text` is, in `base` (10 or 16), or nothing where it is anything else or past 64 bits.
std::optional<std::int64_t> whole_number(std::string_view text, int base = 10);

/// `number` times `scale`, or nothing where it would pass 64 bits.
std::optional<std::int64_t> scaled(std::int64_t number, std::int64_t scale);

/// The value of the whole line `<key>:<value>`, its blanks trimmed, or nothing where no whole line has the key.
std::optional<std::string_view> find_keyed_text(std::string_view text, std::string_view key);

/// The number of the line `<key>:<blanks><number>[ <unit>]` in a text of such lines (`/proc/<pid>/status`,
/// `smaps_rollup`, `io`, a DRM `fdinfo`), with its unit; nothing where no whole line has the key or its value is not a
/// number.
struct KeyedNumber {
	std::int64_t number = 0;
	std::string_view unit;
};
std::optional<KeyedNumber> find_keyed_number(std::string_view text, std::string_view key);

/// The bytes of the line `<key>: <number> kB` (a `status` or `smaps_rollup` field, in KiB), or nothing where the line
/// is missing, not a number, or in another unit.
std::optional<std::int64_t> find_kib_field(std::string_view text, std::string_view key);

} // namespace gubbins::logic
