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

/// What a span says beyond its time (`ScopeSpan::notes`), one bit each.
namespace span_notes {
/// A scope of the same name was open around it on its thread, so its time is already counted in that one's: a frame's
/// total counts its call but not its time again.
inline constexpr std::uint8_t NESTED_IN_SELF = 1U << 0U;
/// It ended with a result (`GubbinsScope.end_with`), whose hash is `ScopeSpan::result_hash`.
inline constexpr std::uint8_t HAS_RESULT = 1U << 1U;
/// It was told how many elements it worked on (`GubbinsScope.elements`), held in `ScopeSpan::elements`.
inline constexpr std::uint8_t HAS_ELEMENTS = 1U << 2U;
/// It ended with a result in another step of the frame (`FrameStep`) than the span with a result before it.
inline constexpr std::uint8_t NEW_STEP = 1U << 3U;
/// It ended with a result in a physics step.
inline constexpr std::uint8_t IN_PHYSICS = 1U << 4U;
} // namespace span_notes

/// The step of the frame a scope of the main thread ended in: a frame runs its process step and any number of physics
/// steps (none, or several to catch up), so the calls of one step are told from the next's.
struct FrameStep {
	/// The physics steps begun so far (`Engine.get_physics_frames`).
	std::uint64_t physics_steps = 0;
	bool in_physics = false;

	bool operator==(const FrameStep &other) const = default;
};

/// One finished scope on one thread: when it began and ended (microseconds, `Time.get_ticks_usec`), the object it
/// worked for, its name, how deep it was nested (0 for one with no scope open around it), the recording it belongs to,
/// and what it noted (`span_notes`): the hash of the result it ended with and the elements it worked on. 40 bytes, the
/// unit every thread's ring and every capture's storage is sized in.
struct ScopeSpan {
	std::int64_t start_usec = 0;
	std::int64_t end_usec = 0;
	/// The instance id of the object it worked for (`GubbinsScope.begin_for`), or 0 for none.
	std::uint64_t subject = 0;
	/// The recording it was made in (`ThreadScopes::restart`): a span of an earlier one is passed over.
	std::uint32_t generation = 0;
	/// The hash of the result it ended with, where `HAS_RESULT` is set.
	std::uint32_t result_hash = 0;
	/// The elements it worked on, where `HAS_ELEMENTS` is set.
	std::uint32_t elements = 0;
	ScopeId id = 0;
	std::uint8_t depth = 0;
	/// Its `span_notes` bits.
	std::uint8_t notes = 0;

	bool nested_in_self() const { return (notes & span_notes::NESTED_IN_SELF) != 0; }
	bool has_result() const { return (notes & span_notes::HAS_RESULT) != 0; }
	bool has_elements() const { return (notes & span_notes::HAS_ELEMENTS) != 0; }
	bool starts_step() const { return (notes & span_notes::NEW_STEP) != 0; }
	bool in_physics() const { return (notes & span_notes::IN_PHYSICS) != 0; }

	/// Its time, in milliseconds.
	double ms() const { return static_cast<double>(end_usec - start_usec) / 1000.0; }
};

static_assert(sizeof(ScopeSpan) == 40, "a span is 40 bytes, as the rings, the captures and docs/capture.md size it");

} // namespace gubbins::capture
