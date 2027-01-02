#pragma once

#include <cstdint>

/// The refresh rate of the screen with the main window, kept for a short time (`logic::KeptScreenRate`): one file a platform.
/// The main thread's. `now_usec` is `Time.get_ticks_usec`.
namespace gubbins::screen_rate {

/// In hertz, or none (0 or below) where the system does not tell it.
double hz(std::int64_t now_usec);
/// Whether `hz` gives a rate that was read at `usec` or later. If not, a later call knows one.
bool is_known_since(std::int64_t usec, std::int64_t now_usec);
/// Ends the reading, before the engine closes its display.
void shut_down();

} // namespace gubbins::screen_rate
