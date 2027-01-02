#pragma once

#include <span>
#include <string>

namespace gubbins::remote {

/// Why some of the figures `ids` are not measured now, as a sentence on a line of its own. Empty where the engine draws, or
/// where none of them needs that.
std::string why_not_drawn(std::span<const std::string> ids);

} // namespace gubbins::remote
