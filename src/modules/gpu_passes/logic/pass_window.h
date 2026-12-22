#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include "modules/gpu_passes/logic/pass_table.h"
#include "modules/gpu_passes/logic/ratio_histogram.h"

namespace gubbins::gpu_passes {

/// The last `capacity` frames of every pass, for figures read while the game runs. Adding a frame is O(1) a pass, with
/// nothing sorted and nothing allocated once every pass was met; the sums are whole nanoseconds, so they never drift.
///
/// Every figure is of the frames that know the pass's time, and is nothing where none does. A percentile is within 1
/// part in 128 of the exact one.
class PassWindow {
public:
	/// A window of the newest `capacity` frames (at least one).
	explicit PassWindow(std::size_t capacity);

	/// Adds the last frame `table` read, in place of the oldest once the window is full.
	void add(const PassTable &table);
	/// Forgets every frame and every pass.
	void clear();

	std::size_t frames() const { return frames_; }
	/// The passes it has met: ids below this.
	std::size_t passes() const { return columns_.size(); }
	/// The frames that know the pass's time, and those that ran it (its time known or not).
	std::size_t known(PassId pass) const { return pass < columns_.size() ? columns_[pass].known : 0; }
	std::size_t ran(PassId pass) const { return pass < columns_.size() ? columns_[pass].ran : 0; }

	std::optional<double> mean_ms(PassId pass) const;
	/// All its known times together: what it cost over the window, where its mean is of the frames it ran in alone.
	std::optional<double> total_ms(PassId pass) const;
	/// The time at `share` (0 to 1) of the known times in order, by the rank rule of `logic::RunStats`.
	std::optional<double> percentile_ms(PassId pass, double share) const;
	std::optional<double> worst_ms(PassId pass) const;
	/// The pass's part of the frames' GPU time in percent, over the frames that know both; a frame it did not run in
	/// counts as none of it. Nothing without the renderer's marks, since the marks then do not span the frame.
	std::optional<double> share_percent(PassId pass) const;

private:
	/// What a frame holds of a time that is not known: the pass did not run, or its time could not be told.
	static constexpr std::uint32_t ABSENT = 0xFFFF'FFFF;
	static constexpr std::uint32_t UNKNOWN = 0xFFFF'FFFE;
	/// The longest time kept, a little over four seconds.
	static constexpr std::uint64_t LONGEST_NSEC = 0xFFFF'FFFD;

	struct Column {
		/// Its time in each frame, by the frame's place in the ring.
		std::vector<std::uint32_t> nsec;
		RatioHistogram times;
		std::size_t known = 0;
		std::size_t ran = 0;
		std::uint64_t sum = 0;
		/// Over the frames that know both: its time and the frames'.
		std::uint64_t shared_sum = 0;
		std::uint64_t shared_frames = 0;
	};

	/// Counts the frame at place `at` in (`in` true) or out of `column`.
	void count(Column &column, std::size_t at, bool in);

	std::size_t capacity_;
	std::size_t next_ = 0;
	std::size_t frames_ = 0;
	/// Each frame's own time, by its place in the ring; `UNKNOWN` without the renderer's marks.
	std::vector<std::uint32_t> frame_nsec_;
	/// The known ones of them together.
	std::uint64_t frame_sum_ = 0;
	std::vector<Column> columns_;
};

} // namespace gubbins::gpu_passes
