#pragma once

#include <vector>

#include "modules/remote/logic/desk.h"

namespace gubbins::remote {

/// Adds the calls that record values of nodes at each physics step: `watch_start`, `watch_read` and `watch_stop`.
void add_watch_calls(std::vector<Call> &calls);
/// Ends the record and forgets it, as the link closes.
void clear_watch();

} // namespace gubbins::remote
