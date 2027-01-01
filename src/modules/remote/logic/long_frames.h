#pragma once

#include <cstddef>
#include <cstdint>
#include <deque>
#include <optional>
#include <string>
#include <vector>

namespace gubbins::remote {

/// A frame that took far longer than those before it, or longer than a watch asked.
struct LongFrame {
	/// From 1, in the order in which they came.
	std::int64_t number = 0;
	/// Its begin, on the clock of the watches.
	std::int64_t at_usec = 0;
	double peak_ms = 0.0;
	/// It is long against the frames before it, and not only longer than what a watch asked.
	bool is_long_here = false;
	/// Its largest part and its top scope.
	std::string text;

	/// Whether it is a long frame for a watch with this `over_ms`. 0 is for what the project calls a hitch.
	bool counts(double over_ms) const { return over_ms > 0.0 ? peak_ms >= over_ms : is_long_here; }
};

/// The long frames of a span of time.
struct LongFrameSpan {
	/// In the order in which they came.
	std::vector<LongFrame> frames;
	/// How many shorter ones there are too.
	std::int64_t left_out = 0;
	/// Older ones of the span are gone, because there was no more room.
	bool has_lost = false;
};

/// The last long frames that the watches saw, so an agent can read them after the recorder let go of them. The main
/// thread's.
class LongFrames {
public:
	static constexpr std::size_t MOST_KEPT = 256;

	/// Keeps a frame, with the next number.
	void add(LongFrame frame);
	/// The oldest first.
	const std::deque<LongFrame> &kept() const { return frames_; }
	std::int64_t last_number() const { return last_number_; }
	/// Those that began from `from_usec` to `to_usec` and count for a watch with `over_ms`, at most `most` of them: the
	/// longest. `open` is the one that is still recorded, where there is one.
	LongFrameSpan between(std::int64_t from_usec, std::int64_t to_usec, double over_ms, std::size_t most, std::optional<LongFrame> open = {}) const;
	void clear();

private:
	std::deque<LongFrame> frames_;
	std::int64_t last_number_ = 0;
	/// The begin of the newest frame that went, where `has_let_go_`.
	std::int64_t let_go_usec_ = 0;
	bool has_let_go_ = false;
};

} // namespace gubbins::remote
