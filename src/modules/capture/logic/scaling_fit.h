#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace gubbins::capture {

/// How a scope's time grows with the elements it works on (`scope.<name>.scaling`): the least-squares slope of the log
/// of each call's own time on the log of its elements, over its last `calls` calls that gave both. 1 is linear, 2 quadratic,
/// 0 a cost that does not grow. A call of no element or of no measured time (shorter than the clock's microsecond) has
/// no logarithm and is passed over. The slope is unknown (NAN) under `MIN_CALLS` calls, or where the most elements in
/// the window are fewer than `MIN_SPAN` times the fewest: too few calls, or too narrow a spread, to fit a line through.
/// The calls are kept in a ring sized once; the slope is worked out afresh only when read after a call was added.
class ScalingFit {
public:
	static constexpr std::size_t MIN_CALLS = 32;
	static constexpr double MIN_SPAN = 2.0;

	/// A fit over the last `calls` calls (at least `MIN_CALLS`).
	explicit ScalingFit(std::size_t calls);

	/// Adds a call of `elements` elements that took `ms` milliseconds, in place of the oldest once the ring is full.
	void add(std::uint32_t elements, double ms);
	void clear();

	/// The calls the fit holds.
	std::size_t count() const { return count_; }
	/// The slope, or NAN while it is unknown.
	double slope() const;

private:
	struct Call {
		std::uint32_t elements = 0;
		float ms = 0.0F;
	};

	double fit() const;

	std::vector<Call> calls_;
	std::size_t next_ = 0;
	std::size_t count_ = 0;
	/// The slope last worked out, and whether a call has been added since.
	mutable double slope_ = 0.0;
	mutable bool stale_ = true;
};

} // namespace gubbins::capture
