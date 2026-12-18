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
/// A fault never stops the game: an end with no scope open is counted (`unmatched_ends`), a scope begun past the
/// stack's depth is counted (`too_deep`) and passed over with its end, and a span the full ring refuses is counted
/// (`dropped`). After a `restart` (a new recording), ends with no scope open are passed over in silence until the
/// thread's first begin: they close scopes begun before the recording.
class ThreadScopes {
public:
	static constexpr std::size_t MAX_DEPTH = 64;
	/// The spans a thread can finish between two drains (a frame) before it drops one.
	static constexpr std::size_t RING_SPANS = 16384;

	explicit ThreadScopes(std::size_t ring_spans = RING_SPANS) : ring_(ring_spans) {}

	/// Forgets every open scope and starts the recording `generation`; on its own thread.
	void restart(std::uint32_t generation);
	/// The recording it last started.
	std::uint32_t generation() const { return generation_; }

	/// Opens the scope `id` at `usec`; on its own thread.
	void begin(ScopeId id, std::int64_t usec);
	/// Closes the innermost open scope at `usec` and queues its span; on its own thread.
	void end(std::int64_t usec);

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

	struct Open {
		std::int64_t start_usec = 0;
		ScopeId id = 0;
	};
	std::array<Open, MAX_DEPTH> stack_{};
	std::size_t depth_ = 0;
	/// Scopes begun past the stack's depth and not yet ended.
	std::size_t beyond_ = 0;
	/// Whether an end with no scope open is passed over in silence: from a restart to the first begin.
	bool passing_over_ = true;
	std::uint32_t generation_ = 0;
	SpanRing ring_;
	std::atomic<std::uint32_t> unmatched_ends_{ 0 };
	std::atomic<std::uint32_t> too_deep_{ 0 };
	std::atomic<std::uint32_t> dropped_{ 0 };
};

} // namespace gubbins::capture
