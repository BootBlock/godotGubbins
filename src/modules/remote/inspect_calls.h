#pragma once

#include <vector>

#include "modules/remote/logic/desk.h"

namespace gubbins::remote {

/// Adds the calls that read the scene of the game and change nothing: `tree` and `node`.
void add_inspect_calls(std::vector<Call> &calls);

} // namespace gubbins::remote
