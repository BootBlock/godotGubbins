#pragma once

#include <cstdint>

namespace gubbins::remote {

/// Which presses of the key that marks a moment are one event: a person who presses twice means one moment.
class MarkRun {
public:
	/// A press within this time of the last one is of the same event.
	static constexpr std::int64_t SAME_USEC = 1'000'000;

	/// The event to which a press at `now_usec` belongs as well, or 0 for a new one.
	std::int64_t press(std::int64_t now_usec) {
		const bool is_same = event_ != 0 && now_usec - last_usec_ < SAME_USEC;
		last_usec_ = now_usec;
		return is_same ? event_ : 0;
	}
	/// The event of the last press, or 0 where it was not kept.
	void begin(std::int64_t event) { event_ = event; }

private:
	std::int64_t event_ = 0;
	std::int64_t last_usec_ = 0;
};

} // namespace gubbins::remote
