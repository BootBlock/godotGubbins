#pragma once

#include <vector>

#include "modules/remote/logic/desk.h"
#include "modules/remote/logic/log_ring.h"

namespace gubbins::remote {

/// The requests that every link answers: `status` (what the game does now) and `logs` (its last messages), which answer
/// in each state of the game, and `pause`, `resume`, `step` and `stop`. They give values, and the pitwall program
/// writes the text for the agent. Only log entries and node paths come as text. `ring` must live as long as the desk.
std::vector<Call> base_calls(const LogRing &ring);

} // namespace gubbins::remote
