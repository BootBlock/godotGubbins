#pragma once

#include <span>
#include <string>

namespace gubbins::remote {

/// Why the render times among the figures `ids` have no value now, as a sentence on a line of its own. Empty where none of
/// them is a render time, or where the engine draws the window and so measures them.
std::string why_no_render_time(std::span<const std::string> ids);

} // namespace gubbins::remote
