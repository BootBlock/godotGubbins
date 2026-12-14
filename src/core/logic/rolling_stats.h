#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "core/logic/fixed_ring.h"

namespace gubbins::logic {

/// The figures of a rolling window of the newest samples, for a live panel: the mean and the worst kept in amortised
/// O(1) a sample (the sum is taken afresh once a window's worth of samples, so rounding never builds up), and the
/// percentiles and the lows read from a fixed histogram, only when asked, in O(blocks + one block's bins): the bins are
/// grouped in blocks that keep their count and the sum of their samples' bin middles, so a read walks the blocks and
/// opens at most the one or two it ends in. Nothing is sorted and nothing is
/// allocated after construction.
///
/// The histogram has fine bins of 0.05 ms up to 100 ms, coarse bins of 5 ms up to 1000 ms, and one bin beyond. A
/// percentile takes the same rank rule as `RunStats` and answers the middle of the bin that holds that rank, never past
/// the window's worst sample, so it is within one bin width of the exact figure (in the bin beyond 1000 ms it answers
/// the worst).
class RollingStats {
public:
	static constexpr double FINE_WIDTH_MS = 0.05;
	static constexpr double FINE_LIMIT_MS = 100.0;
	static constexpr double COARSE_WIDTH_MS = 5.0;
	static constexpr double COARSE_LIMIT_MS = 1000.0;
	static constexpr std::size_t FINE_BINS = 2000;
	static constexpr std::size_t COARSE_BINS = 180;
	/// Every bin: the fine, the coarse and the one beyond the coarse.
	static constexpr std::size_t BIN_COUNT = FINE_BINS + COARSE_BINS + 1;

	/// A window of the newest `capacity` samples (at least one).
	explicit RollingStats(std::size_t capacity);

	/// Adds `ms` as the newest sample, in place of the oldest once the window is full. A sample that is not a number
	/// is refused (it returns false).
	bool push(float ms);

	/// Forgets every sample.
	void clear();

	std::size_t capacity() const { return window_.capacity(); }
	std::size_t count() const { return window_.count(); }

	/// The mean of the window, or 0 with none.
	double mean() const;

	/// The longest sample of the window, or 0 with none.
	float worst() const;

	/// The sample at `share` (0 to 1) of the window in order, shortest first, to within one bin width; 0 with none.
	float percentile(double share) const;

	/// The mean of the longest `share` (0 to 1) of the window (at least one sample, the count rounded up): the
	/// "1 % low" is `low(0.01)`. Each sample counts as its bin's middle, never past the worst, so it is within one bin
	/// width of the exact mean; 0 with none.
	float low(double share) const;

	/// The bin that holds `ms`.
	static std::size_t bin_of(float ms);

	/// Bins a block groups, and the blocks.
	static constexpr std::size_t BLOCK_BINS = 64;
	static constexpr std::size_t BLOCK_COUNT = (BIN_COUNT + BLOCK_BINS - 1) / BLOCK_BINS;
	/// The lower edge and the width of bin `bin`, in milliseconds (the bin beyond 1000 ms has no upper edge: its
	/// width is infinite).
	static double bin_lower(std::size_t bin);
	static double bin_width(std::size_t bin);

private:
	/// What a sample in bin `bin` counts as: its middle, never past the worst.
	float representative(std::size_t bin, float worst) const;
	void resum();
	/// Counts one sample in (`by` 1) or out (`by` -1) of bin `bin` and its block.
	void count_in_bin(std::size_t bin, int by);
	/// The middle of bin `bin` in units of `MIDDLE_UNIT_MS`, exact (every bin middle is a whole number of them); 0 for
	/// the bin beyond the coarse, which has no middle and is always read bin by bin.
	static std::uint64_t middle_units(std::size_t bin);
	static constexpr double MIDDLE_UNIT_MS = 0.025;


	FixedRing window_;
	std::array<std::uint32_t, BIN_COUNT> bins_{};
	std::array<std::uint32_t, BLOCK_COUNT> blocks_{};
	// Each block's sum of its samples' bin middles, in MIDDLE_UNIT_MS: whole numbers, so adding and taking away never
	// drifts.
	std::array<std::uint64_t, BLOCK_COUNT> block_middles_{};
	double sum_ = 0.0;
	// Pushes since the sum was last taken afresh from the window, so rounding never builds up.
	std::size_t since_resum_ = 0;

	// The worst of the window: a falling run of (sample, push number) pairs in a ring, its front the worst. Each sample
	// enters and leaves it once, so keeping it is O(1) a push over a run.
	struct Peak {
		float value;
		std::uint64_t sequence;
	};
	std::vector<Peak> peaks_;
	std::size_t peak_front_ = 0;
	std::size_t peak_count_ = 0;
	std::uint64_t sequence_ = 0;
};

} // namespace gubbins::logic
