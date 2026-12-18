#pragma once

#include <limits>

#include <godot_cpp/variant/variant.hpp>

namespace gubbins {

/// The number `value` holds (an integer, a float, or a boolean as 1 or 0), or NAN for any other type: how a figure
/// reads a value a script gives it.
inline double number_or_nan(const godot::Variant &value) {
	const godot::Variant::Type type = value.get_type();
	return type == godot::Variant::INT || type == godot::Variant::FLOAT || type == godot::Variant::BOOL ?
			static_cast<double>(value) :
			std::numeric_limits<double>::quiet_NaN();
}

} // namespace gubbins
