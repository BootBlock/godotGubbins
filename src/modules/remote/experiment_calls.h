#pragma once

#include <vector>

#include "modules/remote/logic/desk.h"

namespace gubbins::remote {

/// Adds the calls that change the running game for a while: `experiment_begin`, `experiment_effects`, `experiment_status` and `experiment_end`.
void add_experiment_calls(std::vector<Call> &calls);

} // namespace gubbins::remote
