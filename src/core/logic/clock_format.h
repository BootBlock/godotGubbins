#pragma once

#include <cstddef>
#include <cstdint>

namespace gubbins::logic {

/// The buffer size a caller gives `format_clock`: the longest text it writes fits it.
constexpr std::size_t MAX_CLOCK_FORMATTED = 24;

/// Writes `usec` (microseconds of a run, such as `Time.get_ticks_usec` gives) into `out` as a clock reading to a tenth
/// of a second, rounded down so a moment never shows later than it was: "0:07.4" and "12:30.0" under an hour,
/// "1:02:03.4" from an hour. A negative `usec` (a moment that has not come) writes "---". Returns the length written:
/// no terminating NUL, nothing past `capacity`, and nothing allocated.
std::size_t format_clock(std::int64_t usec, char *out, std::size_t capacity);

} // namespace gubbins::logic
