#pragma once

#include <array>
#include <cstddef>
#include <mutex>
#include <utility>

namespace gubbins::gpu_passes {

/// Hands frames from the render thread to the main thread in order, by swapping: each side gets back a frame whose room
/// it can fill again, so nothing is allocated once the frames have grown. Where the reader falls `Room` frames behind,
/// the oldest is dropped (its number goes missing, which the reader counts).
template <typename Frame, std::size_t Room>
class FrameQueue {
	static_assert(Room > 0);

public:
	/// Adds `frame` as the newest; `frame` becomes one to fill again, its content old.
	void push(Frame &frame) {
		const std::scoped_lock lock(mutex_);
		if (count_ == Room) {
			first_ = (first_ + 1) % Room;
			--count_;
		}
		std::swap(frames_[(first_ + count_) % Room], frame);
		++count_;
	}

	/// Swaps the oldest frame into `frame`; false, with `frame` left as it is, where there is none.
	bool pop(Frame &frame) {
		const std::scoped_lock lock(mutex_);
		if (count_ == 0) {
			return false;
		}
		std::swap(frames_[first_], frame);
		first_ = (first_ + 1) % Room;
		--count_;
		return true;
	}

	/// Forgets every frame and lets their room go.
	void clear() {
		const std::scoped_lock lock(mutex_);
		frames_ = {};
		first_ = 0;
		count_ = 0;
	}

private:
	std::mutex mutex_;
	std::array<Frame, Room> frames_{};
	std::size_t first_ = 0;
	std::size_t count_ = 0;
};

} // namespace gubbins::gpu_passes
