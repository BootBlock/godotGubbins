#pragma once

#include <cstddef>
#include <cstdint>

namespace gubbins::capture {

/// A cost scope's name as the recording knows it: its place in the intern table (`ScopeNames`).
using ScopeId = std::uint16_t;

/// The ids there are: every name the table holds, and the one shared id the names past its capacity count under.
inline constexpr std::size_t SCOPE_IDS = 256;
/// The id every name past the table's capacity is counted under.
inline constexpr ScopeId OVERFLOW_SCOPE = static_cast<ScopeId>(SCOPE_IDS - 1);

/// One finished scope on one thread: when it began and ended (microseconds, `Time.get_ticks_usec`), its name, how
/// deep it was nested (0 for one with no scope open around it), and the recording it belongs to.
struct ScopeSpan {
	std::int64_t start_usec = 0;
	std::int64_t end_usec = 0;
	/// The recording it was made in (`ThreadScopes::restart`): a span of an earlier one is passed over.
	std::uint32_t generation = 0;
	ScopeId id = 0;
	std::uint8_t depth = 0;
	/// Whether a scope of the same name was open around it on its thread, so its time is already counted in that
	/// one's: a frame's total counts its call but not its time again.
	bool nested_in_self = false;

	/// Its time, in milliseconds.
	double ms() const { return static_cast<double>(end_usec - start_usec) / 1000.0; }
};

} // namespace gubbins::capture
