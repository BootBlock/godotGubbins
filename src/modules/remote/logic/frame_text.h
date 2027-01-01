#pragma once

#include <string>

#include "core/logic/frame_state.h"

namespace gubbins::remote {

/// The state of the frame as an agent reads it, on a line of its own. `held_by` names what holds the game's pace, such as
/// "VSync".
std::string frame_text(const logic::FrameReading &frame, const std::string &held_by);

} // namespace gubbins::remote
