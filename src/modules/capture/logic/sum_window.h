#pragma once

#include <cstddef>
#include <vector>

namespace gubbins::capture {

/// The last `frames` frames' counts of one thing and their sum. The counts are kept in a ring sized once. `Counts` holds
/// whole numbers alone and adds and takes away with `+=` and `-=`, so the sum is exact: taking the oldest frame off
/// never drifts.
template <typename Counts>
class SumWindow {
public:
	/// A window of `frames` frames (at least one).
	explicit SumWindow(std::size_t frames) : frames_(frames < 1 ? 1 : frames) {}

	/// Adds a frame's counts, in place of the oldest once the window is full.
	void push(const Counts &frame) {
		if (count_ == frames_.size()) {
			sum_ -= frames_[next_];
		} else {
			++count_;
		}
		frames_[next_] = frame;
		sum_ += frame;
		next_ = (next_ + 1) % frames_.size();
	}

	void clear() {
		next_ = 0;
		count_ = 0;
		sum_ = Counts{};
	}

	/// The frames it holds.
	std::size_t count() const { return count_; }
	/// Every frame's counts together.
	const Counts &sum() const { return sum_; }

private:
	std::vector<Counts> frames_;
	std::size_t next_ = 0;
	std::size_t count_ = 0;
	Counts sum_{};
};

} // namespace gubbins::capture
