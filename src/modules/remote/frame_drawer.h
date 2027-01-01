#pragma once

#include <cstdint>

namespace gubbins::remote {

/// Draws the frames that the engine leaves out: those of a minimised window, and those of a game that draws only what
/// changed. For one that needs a picture or a time of each frame. Call it once in each frame, in its
/// process step or at the end of its turn.
class FrameDrawer {
public:
	/// From now on.
	void begin();
	/// Draws one frame now where the engine left one out since the last call. Answers the number of the last drawn frame.
	std::int64_t draw_if_nobody_did();

private:
	std::int32_t last_drawn_ = 0;
	std::int64_t last_frame_ = 0;
};

} // namespace gubbins::remote
