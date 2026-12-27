#pragma once

#include <string_view>

namespace gubbins::advisor {

/// Whether `name` is a built-in value type other than a number: `String`, `Vector3`, `Array`, `PackedByteArray`.
bool is_value_type(std::string_view name);

/// Whether a method of this name is one of a built-in value (a vector, a string, a container, a signal) rather than of
/// an engine object: `length`, `append`, `emit`. A script may have one of that name too, so the name alone does not say
/// what a call runs.
bool is_value_method(std::string_view name);

/// Whether `name` is a global maths function: `sqrt`, `lerpf`, `clampi`.
bool is_maths_function(std::string_view name);

/// Whether `name` is any other global function: `str`, `print`, `range`, `randf`. `load` is not one: it reads a file.
bool is_general_function(std::string_view name);

} // namespace gubbins::advisor
