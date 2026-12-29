#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "modules/remote/logic/desk.h"

namespace gubbins::remote {

/// Adds the calls that record values of nodes at each physics step: `watch_start`,
/// `watch_read`, `watch_numbers` and `watch_stop`.
void add_watch_calls(std::vector<Call> &calls);
/// Tells a record that goes on that the game gets an input. Two equal inputs have the same `what`.
void note_input(std::uint64_t what);
/// Keeps each finished record of this game, whose link has the name `id`, as a file in `folder`. Empty for no files.
void keep_records(std::string folder, std::string id);
/// Ends the record, keeps it and forgets it, as the link closes.
void clear_watch();

} // namespace gubbins::remote
