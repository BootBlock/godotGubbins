#pragma once

#include <span>
#include <string_view>

namespace gubbins::advisor {

/// Whether a class of the engine has a method of this name: `add_child`, `body_get_state`. A script says no receiver's
/// type, so the name alone decides: another script's method that shares an engine method's name is taken for it.
bool is_engine_method(std::string_view name);

/// Every such name, in order.
std::span<const char *const> engine_methods();

} // namespace gubbins::advisor
