#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace gubbins::logic {

/// How long a frame of a measurement in turns takes. It reads only the last frames of each turn, because those before them
/// can hold a compilation, or a pace that the game had before the measurement.
class TurnPace {
public:
	static constexpr std::size_t TAIL_FRAMES = 10;

	void on_frame(std::int64_t now_usec) {
		times_[frames_ % times_.size()] = now_usec;
		++frames_;
	}
	void on_turn_end() {
		if (frames_ < times_.size()) {
			return;
		}
		// The next place in the ring holds the oldest time.
		sum_usec_ += times_[(frames_ - 1) % times_.size()] - times_[frames_ % times_.size()];
		++turns_;
	}
	/// The mean time of a frame in seconds, or 0 before the first turn is over.
	double frame_s() const {
		return turns_ == 0 ? 0.0 : static_cast<double>(sum_usec_) / 1'000'000.0 / static_cast<double>(turns_ * TAIL_FRAMES);
	}

private:
	std::array<std::int64_t, TAIL_FRAMES + 1> times_{};
	std::size_t frames_ = 0;
	std::int64_t sum_usec_ = 0;
	std::size_t turns_ = 0;
};

} // namespace gubbins::logic
