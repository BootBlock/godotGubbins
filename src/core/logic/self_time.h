#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>

namespace gubbins::logic {

/// A panel's own cost a frame over the last ten seconds, so the suite can show what watching costs. The time is kept
/// in ten one-second buckets (the sum, the frame count and the worst), each named by its whole second of the clock: a
/// frame costs O(1) and nothing is allocated. The window is the bucket of the current second and the nine before it,
/// so a frame stops counting when the clock reaches the tenth whole second after its own. A bucket from before the
/// window never counts, however long the clock was still in between.
class SelfTime {
public:
	/// The buckets kept, one a second.
	static constexpr std::size_t SECONDS = 10;
	static constexpr std::int64_t USEC_PER_SECOND = 1'000'000;

	/// Adds a frame at `now_usec` that cost `cost_usec` (a cost below 0, from a clock that stepped back, counts as 0).
	void add(std::int64_t now_usec, std::int64_t cost_usec);

	/// The mean cost a frame of the frames inside the window at `now_usec`, or 0 with none.
	double mean_usec(std::int64_t now_usec) const;

	/// The worst cost of a frame inside the window at `now_usec`, or 0 with none.
	std::int64_t worst_usec(std::int64_t now_usec) const;

	/// The mean and the worst cost of one window, so the worst is never below the mean. NAN with no frame in it.
	struct Costs {
		double mean_usec = std::numeric_limits<double>::quiet_NaN();
		double worst_usec = std::numeric_limits<double>::quiet_NaN();
	};
	Costs costs(std::int64_t now_usec) const;

	/// How many frames are inside the window at `now_usec`.
	std::int64_t frames(std::int64_t now_usec) const;

	/// Forgets every frame.
	void clear();

private:
	/// The second of a bucket that holds nothing.
	static constexpr std::int64_t EMPTY = std::numeric_limits<std::int64_t>::min();

	struct Bucket {
		std::int64_t second = EMPTY;
		std::int64_t sum_usec = 0;
		std::int64_t frames = 0;
		std::int64_t worst_usec = 0;
	};

	/// The whole second `usec` falls in, rounded towards minus infinity.
	static std::int64_t second_of(std::int64_t usec);
	/// Whether `bucket` is inside the window that ends with `now_second`.
	static bool live(const Bucket &bucket, std::int64_t now_second);

	std::array<Bucket, SECONDS> buckets_{};
};

} // namespace gubbins::logic
