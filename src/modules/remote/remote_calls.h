#pragma once

#include <vector>

#include "modules/remote/logic/desk.h"
#include "modules/remote/logic/log_ring.h"

namespace gubbins::remote {

/// The requests that every link answers: `status` (what the game does now) and `logs` (its last messages). Both answer
/// in each state of the game. `ring` must live as long as the desk.
std::vector<Call> base_calls(const LogRing &ring);

} // namespace gubbins::remote
