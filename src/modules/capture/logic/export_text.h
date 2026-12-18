#pragma once

#include <cstdint>
#include <string>
#include <string_view>

namespace gubbins::capture {

/// Appends `text` as a JSON string, quoted, with `"`, `\` and every control character escaped.
void append_json_string(std::string &out, std::string_view text);
/// Appends `text` as one CSV field: as it is, or quoted (with each `"` doubled) where it holds a comma, a quote or a
/// line break.
void append_csv_field(std::string &out, std::string_view text);
/// Appends `value` with `decimals` places (no exponent): a frame's milliseconds, a time in seconds.
void append_fixed(std::string &out, double value, int decimals);
/// Appends `value` in the fewest digits that read back as it (a count, a byte figure): a whole number below 1e15 with
/// no exponent. A caller writes a value that is not finite as it chooses (an empty field, a null).
void append_shortest(std::string &out, double value);
void append_integer(std::string &out, std::int64_t value);

} // namespace gubbins::capture
