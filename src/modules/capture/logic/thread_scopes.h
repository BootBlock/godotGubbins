#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>

#include "modules/capture/logic/scope_span.h"
#include "modules/capture/logic/span_ring.h"

namespace gubbins::capture {

/// One thread's cost scopes: the stack of those open (a fixed depth) and the ring its finished spans wait in for the
/// main thread. Its thread alone begins and ends scopes on it; the main thread alone drains it. Nothing is allocated
/// after it is made.
///
/// A fault never stops the game: a scope begun past the stack's depth is counted (`too_deep`) and passed over with its
/// end, and a span the full ring refuses is counted (`dropped`). An end with no scope open of the recording is counted
/// (`unmatched_ends`) where the thread had nothing open as the recording started (`OpenBefore::NOTHING`, the main
/// thread's); on any other thread it may close a scope begun before the recording started, however many scopes of the
/// recording it has begun and ended since, so it is passed over for the whole recording.
class ThreadScopes {
public:
	static constexpr std::size_t MAX_DEPTH = 64;
	/// The spans a thread can finish between two drains (a frame) before it drops one.
	static constexpr std::size_t RING_SPANS = 16384;

	/// What its thread may have had open, unrecorded, as a recording started.
	enum class OpenBefore : std::uint8_t {
		/// Nothing: the main thread, whose recording starts as a frame ends, where none of its scopes is open.
		NOTHING,
		/// Any number of scopes.
		UNKNOWN,
	};

	explicit ThreadScopes(OpenBefore before, std::size_t ring_spans = RING_SPANS) : before_(before), ring_(ring_spans) {}

	/// Forgets every open scope and starts the recording `generation`; on its own thread.
	void restart(std::uint32_t generation);
	/// The recording it last started.
	std::uint32_t generation() const { return generation_; }

	/// Opens the scope `id` at `usec`, working for the object `subject` (its instance id; 0 for none); on its own
	/// thread.
	void begin(ScopeId id, std::int64_t usec, std::uint64_t subject = 0);
	/// Notes that the innermost open scope works on `elements` elements (the last count given stands); nothing where no
	/// scope of the recording is open, or the innermost is one past the stack's depth. On its own thread.
	void set_elements(std::uint32_t elements);
	/// Closes the innermost open scope at `usec` and queues its span; on its own thread.
	void end(std::int64_t usec) { finish(usec, 0, 0); }
	/// Closes the innermost open scope at `usec` as `end` does, its span noting the hash of the result it ended with, and
	/// the step of the frame it ended in: the main thread's only, as no other thread runs in the frame's steps.
	void end_with(std::int64_t usec, std::uint32_t result_hash, const FrameStep &step = FrameStep{});

	/// How many scopes are open, and the one open at `level` (0 the outermost); on its own thread.
	std::size_t depth() const { return depth_; }
	ScopeId open_at(std::size_t level) const { return stack_[level].id; }

	/// Gives `take` every span finished since the last drain; on the main thread.
	template <typename Take>
	std::size_t drain(Take &&take) {
		return ring_.drain(take);
	}

	/// The faults counted since it was made; read on any thread.
	std::uint32_t unmatched_ends() const { return unmatched_ends_.load(std::memory_order_relaxed); }
	std::uint32_t too_deep() const { return too_deep_.load(std::memory_order_relaxed); }
	std::uint32_t dropped() const { return dropped_.load(std::memory_order_relaxed); }

private:
	static void count(std::atomic<std::uint32_t> &counter) {
		counter.store(counter.load(std::memory_order_relaxed) + 1, std::memory_order_relaxed);
	}

	/// Closes the innermost open scope at `usec`, its span carrying `notes` (and `result_hash` where they say so); true
	/// where the span was queued.
	bool finish(std::int64_t usec, std::uint32_t result_hash, std::uint8_t notes);

	struct Open {
		std::int64_t start_usec = 0;
		std::uint64_t subject = 0;
		std::uint32_t elements = 0;
		ScopeId id = 0;
		bool has_elements = false;
	};
	std::array<Open, MAX_DEPTH> stack_{};
	std::size_t depth_ = 0;
	/// Scopes begun past the stack's depth and not yet ended.
	std::size_t beyond_ = 0;
	/// Whether an end with no scope open of the recording may close one begun before it, and so is passed over.
	OpenBefore before_;
	std::uint32_t generation_ = 0;
	/// The step of the last span queued with a result.
	FrameStep step_;
	SpanRing ring_;
	std::atomic<std::uint32_t> unmatched_ends_{ 0 };
	std::atomic<std::uint32_t> too_deep_{ 0 };
	std::atomic<std::uint32_t> dropped_{ 0 };
};

} // namespace gubbins::capture
