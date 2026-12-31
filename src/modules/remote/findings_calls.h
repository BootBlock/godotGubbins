#pragma once

#include <vector>

#include "modules/remote/logic/desk.h"

namespace gubbins::remote {

/// Adds the requests for what the rules found in the running game. `findings` lists them, and lets the diagnosis run for
/// `run_s`, or for two minutes or longer without it, or with `only_read` leaves its time as it is; `prompt` gives the text of a prompt as the block, prepared by the main thread and
/// written by the worker. Both refuse, with the reason, where the library or the project has no such module.
void add_findings_calls(std::vector<Call> &calls);

} // namespace gubbins::remote
