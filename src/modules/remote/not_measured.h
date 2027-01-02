#pragma once

#include <optional>
#include <span>
#include <string>

#include "core/figures/figure_need.h"

namespace gubbins::remote {

/// Says that some of the figures `ids` are not measured because of `undrawn`, as a sentence on a line of its own. Empty
/// without a reason, or where none of them needs a drawn frame.
std::string why_not_drawn(std::span<const std::string> ids, std::optional<Undrawn> undrawn);

} // namespace gubbins::remote
