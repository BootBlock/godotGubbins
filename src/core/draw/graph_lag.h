#pragma once

#include <algorithm>
#include <cstdint>

namespace gubbins::draw {

/// How many of its newest samples a graph holds back, so it has samples to scroll into, one a frame, until its next
/// draw. A span of `between` samples from one draw to the next needs those samples plus a quarter for a draw a little
/// late, at most `most`. The lag grows at once, and at the end of each window of `WINDOW_DRAWS` draws comes down to
/// what that window needed, so a short burst of frames does not hold the newest sample back for the rest of the run.
/// A graph that steps once a draw (reduced motion) holds nothing back.
class GraphLag {
public:
	static constexpr std::int32_t WINDOW_DRAWS = 8;

	explicit GraphLag(std::int64_t most) : most_(most) {}

	/// The lag a span of `between` samples needs.
	std::int32_t need(std::int64_t between) const {
		return static_cast<std::int32_t>(std::min(between + between / 4 + 1, most_));
	}

	/// Takes a draw `between` samples after the last (0 for the first draw since the graph was shown) and answers the
	/// lag from it on; `smooth` false when the graph steps once a draw.
	std::int32_t drawn(std::int64_t between, bool smooth) {
		if (!smooth) {
			reset();
			lag_ = 0;
			return lag_;
		}
		if (between > 0) {
			lag_ = std::max(lag_, need(between));
		}
		window_most_ = std::max(window_most_, between);
		if (++window_draws_ >= WINDOW_DRAWS) {
			if (window_most_ > 0) {
				lag_ = need(window_most_);
			}
			reset();
		}
		return lag_;
	}

	/// Starts a new window, the lag kept: after a time hidden or idle, whose samples say nothing of the draws to come.
	void reset() {
		window_most_ = 0;
		window_draws_ = 0;
	}

	std::int32_t lag() const { return lag_; }

private:
	std::int64_t most_;
	std::int32_t lag_ = 0;
	std::int64_t window_most_ = 0;
	std::int32_t window_draws_ = 0;
};

} // namespace gubbins::draw
