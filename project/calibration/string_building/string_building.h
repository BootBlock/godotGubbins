#pragma once

#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/packed_int64_array.hpp>
#include <godot_cpp/variant/packed_string_array.hpp>
#include <godot_cpp/variant/string.hpp>

namespace calibration {

/// The string building, in C++: the text of string_building.gd, measured first and then written in place. The one
/// allocation is the result's: no entry makes a String of its own, and nothing is copied as the text grows.
class CalibrationStringBuilding : public godot::RefCounted {
	GDCLASS(CalibrationStringBuilding, godot::RefCounted)

protected:
	static void _bind_methods();

public:
	/// One "name=value;" entry for each of `names`, in order. `values` holds at least as many entries as `names`.
	godot::String run(const godot::PackedStringArray &names, const godot::PackedInt64Array &values) const;
};

} // namespace calibration
