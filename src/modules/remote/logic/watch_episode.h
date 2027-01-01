#pragma once

#include <cstdint>

#include "modules/remote/logic/watch_events.h"

namespace gubbins::remote {

/// One condition that is true for a time, as an event of its watch. Where the watch is on hold as it begins, the event comes
/// once the hold is over and the condition is still true.
class WatchEpisode {
public:
	/// Gives the number of the new event, or 0 while the watch is on hold.
	std::int64_t begin(WatchEvents &events, std::uint32_t watch, std::int64_t now_usec, double value, const std::optional<BrokenBudget> &broken = {}) {
		open_ = events.begin(watch, now_usec, value, {}, false, 1, broken);
		held_since_usec_ = open_ == 0 ? now_usec : 0;
		return open_;
	}
	/// Gives the number of the event where it comes only now, or 0.
	std::int64_t go_on(WatchEvents &events, std::uint32_t watch, std::int64_t now_usec, double value, const std::optional<BrokenBudget> &broken = {}) {
		if (held_since_usec_ != 0) {
			open_ = events.begin_held(watch, now_usec, held_since_usec_, value, broken);
			held_since_usec_ = open_ == 0 ? held_since_usec_ : 0;
			return open_;
		}
		if (open_ != 0) {
			events.go_on(open_, value);
		}
		return 0;
	}
	void end(WatchEvents &events, std::int64_t now_usec) {
		events.end(open_, now_usec);
		*this = {};
	}
	/// Nobody knows any more whether the condition is true.
	void lose(WatchEvents &events, std::int64_t now_usec) {
		events.lose(open_, now_usec);
		*this = {};
	}

private:
	/// The event that is open, or 0.
	std::int64_t open_ = 0;
	/// Since when it is true while the watch is on hold, or 0.
	std::int64_t held_since_usec_ = 0;
};

} // namespace gubbins::remote
