#pragma once

#include <vector>

#include "modules/remote/logic/desk.h"

namespace gubbins::remote {

/// Adds `input`, which presses keys, actions and mouse buttons in a held game and lets it run the physics steps that this
/// needs, and `input_read`, which says how far an `input` came. `input` answers as it begins, and `input_read` needs no main
/// thread, so a caller also learns what was sent to a game that then hangs or ends.
void add_input_calls(std::vector<Call> &calls);

} // namespace gubbins::remote
