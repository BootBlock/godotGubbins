#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <utility>

#include "modules/capture/logic/scope_span.h"
#include "modules/capture/logic/thread_scopes.h"

namespace gubbins::capture {

/// One name's calls on the main thread in a frame (or, summed, in a window of frames), and their own time: the time of
/// each less that of the scopes nested in it.
struct OwnTime {
	std::int64_t usec = 0;
	std::int64_t calls = 0;

	OwnTime &operator+=(const OwnTime &other) {
		usec += other.usec;
		calls += other.calls;
		return *this;
	}
	OwnTime &operator-=(const OwnTime &other) {
		usec -= other.usec;
		calls -= other.calls;
		return *this;
	}
};

/// Works out the own time of one thread's spans, given in the order they ended: a scope ends after every scope nested in
/// it, so by its own span the times of those directly inside it are known. It allocates nothing.
class OwnTimes {
public:
	/// The time of `span`, the thread's next to end, less that of the scopes directly inside it (whose times hold those
	/// inside them), in microseconds.
	std::int64_t of(const ScopeSpan &span) {
		const std::size_t depth = span.depth;
		const std::int64_t took = span.end_usec - span.start_usec;
		const std::int64_t inside = std::exchange(inside_[depth + 1], std::int64_t{ 0 });
		inside_[depth] += took;
		return std::max<std::int64_t>(took - inside, 0);
	}

	/// Forgets the scopes ended inside one not ended yet: for a thread that has none open, as a dropped span leaves the
	/// time of what was inside it behind.
	void clear() { inside_.fill(0); }

private:
	/// By depth, the time of the scopes ended there since the last scope around them ended.
	std::array<std::int64_t, ThreadScopes::MAX_DEPTH + 1> inside_{};
};

} // namespace gubbins::capture
