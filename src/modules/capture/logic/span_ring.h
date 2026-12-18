#pragma once

#include <atomic>
#include <bit>
#include <cstddef>
#include <vector>

#include "modules/capture/logic/scope_span.h"

namespace gubbins::capture {

/// The finished spans of one thread on their way to the main thread: a ring sized once, written by its one thread and
/// read by the main thread, with no lock (one producer, one consumer). A span pushed while the ring is full is refused,
/// never waited for.
class SpanRing {
public:
	/// A ring of at least `capacity` spans (a power of two).
	explicit SpanRing(std::size_t capacity) : spans_(std::bit_ceil(capacity < 2 ? std::size_t{ 2 } : capacity)) {}

	std::size_t capacity() const { return spans_.size(); }

	/// Adds `span`, on the ring's own thread; false, with nothing added, when it is full.
	bool push(const ScopeSpan &span) {
		const std::size_t tail = tail_.load(std::memory_order_relaxed);
		if (tail - head_.load(std::memory_order_acquire) == spans_.size()) {
			return false;
		}
		spans_[tail & (spans_.size() - 1)] = span;
		tail_.store(tail + 1, std::memory_order_release);
		return true;
	}

	/// Gives `take` every span pushed since the last drain, oldest first, on the reading thread; answers how many.
	template <typename Take>
	std::size_t drain(Take &&take) {
		const std::size_t head = head_.load(std::memory_order_relaxed);
		const std::size_t tail = tail_.load(std::memory_order_acquire);
		for (std::size_t index = head; index != tail; ++index) {
			take(spans_[index & (spans_.size() - 1)]);
		}
		head_.store(tail, std::memory_order_release);
		return tail - head;
	}

private:
	std::vector<ScopeSpan> spans_;
	std::atomic<std::size_t> head_{ 0 };
	std::atomic<std::size_t> tail_{ 0 };
};

} // namespace gubbins::capture
