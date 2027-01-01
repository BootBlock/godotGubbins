#pragma once

#include <godot_cpp/variant/variant.hpp>

#include "core/logic/change_journal.h"

namespace gubbins::remote {

/// Adds to `journal` what lets the frames come as fast as they can: no vertical sync in any window of the system, no frame
/// cap, and no mode that draws only what changed. With one of them, the graphics card waits between the frames and lowers
/// its clock, so its times are no measure.
void add_free_pace(logic::ChangeJournal<godot::Variant> &journal);

} // namespace gubbins::remote
