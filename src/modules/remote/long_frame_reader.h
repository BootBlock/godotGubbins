#pragma once

#include <cstdint>

#include "modules/remote/logic/long_frames.h"

namespace gubbins::remote {

/// Takes the long frames from the hitch recorder while a watch wants them, each once for all watches. The main thread's.
class LongFrameReader {
public:
	/// Holds the recorder, where a frame of `over_ms` or longer is a long one too, or 0 for none. False, with nothing held,
	/// where the game has no recorder.
	bool hold(double over_ms);
	/// Takes back a `hold` with the same value.
	void release(double over_ms);
	/// Keeps those that came since the last call.
	void look();

	const LongFrames &frames() const { return frames_; }
	void clear() { frames_.clear(); }

private:
	LongFrames frames_;
	std::int64_t holders_ = 0;
	/// The last frame of the recorder that it looked at.
	std::int64_t seen_ = 0;
};

} // namespace gubbins::remote
