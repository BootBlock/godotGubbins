#pragma once

#include <cstddef>
#include <vector>

namespace gubbins::logic {

/// Every frame of a bounded run and what they come to: the count, total, mean, a percentile, the best and the worst.
///
/// A percentile is the frame at the rank `floor(count * share)` of the frames in order, shortest first, clamped to the
/// frames held: the 99th percentile of 200 frames is the second longest, and of 100 or fewer the longest. The frames
/// are kept as 32-bit floats and summed in 64 bits in the order they came, so every figure is the same, bit for bit,
/// as a GDScript run that stores a `PackedFloat32Array` and sums it into a `float`. One input differs on purpose: a
/// frame time that is not a number is refused, as it has no place in an order (a GDScript run would keep it and sort
/// it to an arbitrary place).
///
/// The frames are sorted once, at the first read that needs the order, and kept in order by insertion from then on,
/// so a run read every frame never sorts again.
class RunStats {
public:
	/// Sets aside room for `frames` frames, so a run of that length allocates nothing as it grows.
	void reserve(std::size_t frames);

	/// Adds one frame of `ms` milliseconds and returns true, or refuses a time that is not a number (which has no
	/// place in an order) and returns false.
	bool add(float ms);

	/// Forgets every frame; the reserved room is kept.
	void clear();

	std::size_t count() const { return times_.size(); }

	/// The total of the frames, in milliseconds.
	double total() const { return total_; }

	/// The mean frame, or 0 with none.
	double mean() const;

	/// The frame at `share` (0 to 1) of the frames in order, shortest first, or 0 with none.
	float percentile(double share) const;

	/// The longest frame, or 0 with none.
	float worst() const;

	/// The shortest frame, or 0 with none.
	float best() const;

	/// The frames in the order they came.
	const std::vector<float> &times() const { return times_; }

	/// The frames in order, shortest first.
	const std::vector<float> &ordered() const;

	/// The rank of `share` (0 to 1) of `count` frames in order (`count` above 0): `floor(count * share)`, truncated
	/// toward zero as GDScript's int() does, clamped to the frames held; a share that is not a number reads rank 0.
	static std::size_t rank_of(std::size_t count, double share);

	/// The time at `share` (0 to 1) of `ordered` (`count` times, sorted shortest first), or 0 with none: the one rank
	/// rule every percentile takes.
	static float percentile_of(const float *ordered, std::size_t count, double share);

private:
	std::vector<float> times_;
	double total_ = 0.0;
	// The frames in order, valid while `sorted_valid_`; once valid, each add inserts in order.
	mutable std::vector<float> sorted_;
	mutable bool sorted_valid_ = false;
};

} // namespace gubbins::logic
