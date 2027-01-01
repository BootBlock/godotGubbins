#pragma once

#include <cstddef>

namespace gubbins::logic {

/// The top of a graph's vertical axis: always a "nice" value (1, 2, 2.5, 3, 4, 5, 6 or 8 times a power of ten) with headroom over
/// the visible peak, and never below a floor (the budget line's value, so the budget line always shows).
///
/// The top grows at once when the peak with headroom passes it, and holds while the peak with headroom stays between
/// half the top and the top. Below half, it shrinks to the nice value at or above the peak with headroom twice over,
/// so a peak must rise by the headroom again before the top regrows: a peak that wavers about any boundary never
/// makes the axis flap.
class GraphScale {
public:
	/// The share of the peak the top keeps above it.
	static constexpr float HEADROOM = 1.05f;
	/// The share of the top the peak with headroom must fall below before the top shrinks.
	static constexpr float SHRINK_SHARE = 0.5f;
	/// The most grid lines `grid_lines` gives.
	static constexpr std::size_t MAX_GRID_LINES = 5;

	/// A scale whose top is never below `floor_value` (a floor that is not above 0, or not finite, counts as 1).
	explicit GraphScale(float floor_value = 1.0f);

	/// Moves the top for the current `peak` of the visible samples (a peak that is not finite or below 0 counts as 0)
	/// and returns it.
	float update(float peak);

	/// The current top.
	float top() const { return top_; }

	/// Changes the floor (as the constructor reads it); a top below the new floor grows to it at once.
	void set_floor(float floor_value);
	float floor() const { return floor_; }

	/// The smallest nice value (1, 2, 2.5, 3, 4, 5, 6 or 8 times a power of ten) at or above `value`; 0 for a value that is not
	/// above 0 or not finite, and `value` itself past the largest nice float.
	static float nice_above(float value);

	/// Writes the values of the horizontal grid lines, lowest first, into `out` (at most `capacity`) and returns how
	/// many it wrote: two to five lines a nice step apart, the top included and 0 left out.
	std::size_t grid_lines(float *out, std::size_t capacity) const;

private:
	/// A nice value and how many grid lines divide it into nice steps.
	struct Nice {
		float value;
		std::size_t lines;
	};

	static Nice nice_of(float value);
	/// Sets the top to the nice value at or above `target`, never below the floor.
	void settle(float target);

	float floor_;
	float top_ = 0.0f;
	std::size_t lines_ = 0;
};

} // namespace gubbins::logic
