#pragma once

#include <vector>

#include "modules/remote/logic/desk.h"
#include "modules/remote/logic/log_ring.h"

namespace gubbins::remote {

/// Adds the requests for live figures and for watches: `figures` reads them, or lists their names; `watch_on` and
/// `watch_off` begin and end a watch; `watch_events` tells what the watches saw, and can wait for the next event;
/// `watch_before` tells of the last 30 s without one; `watch_limits` tells and changes the limits. Each has `client`, the name that the agent gave in its `hello`, because a
/// watch belongs to one agent and ends with its last connection.
void add_figures_calls(std::vector<Call> &calls, const LogRing &ring);

} // namespace gubbins::remote
