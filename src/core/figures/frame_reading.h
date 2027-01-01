#pragma once

#include "core/logic/frame_state.h"

namespace gubbins {

class GubbinsHost;
class GubbinsSampler;

/// The state of the frame now, from the last frames that `sampler` timed and the budget and the cap of `host`. It asks the
/// system for the screen, so a reader asks at a slow rate.
logic::FrameReading read_frame(const GubbinsSampler &sampler, const GubbinsHost &host);

} // namespace gubbins
