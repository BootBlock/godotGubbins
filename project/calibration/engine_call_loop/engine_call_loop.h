#pragma once

#include <godot_cpp/classes/node3d.hpp>
#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/typed_array.hpp>
#include <godot_cpp/variant/vector3.hpp>

namespace calibration {

/// The engine call loop, in C++: the three engine calls a node of engine_call_loop.gd (place, turn, read the transform
/// back) in the same order. The calls cost the same from C++ as from GDScript, so this pair measures how little a port
/// gains on engine-bound work.
///
/// Ownership: the nodes belong to the caller. The loop borrows each for the call and keeps no pointer to any of them.
class CalibrationEngineCallLoop : public godot::RefCounted {
	GDCLASS(CalibrationEngineCallLoop, godot::RefCounted)

protected:
	static void _bind_methods();

public:
	/// Places node i at `spacing` * i, turns it `turn` * i radians about the vertical axis, and returns the sum, over
	/// the nodes, of the transform's origin x plus its basis x axis's z.
	double run(const godot::TypedArray<godot::Node3D> &nodes, const godot::Vector3 &spacing, double turn) const;
};

} // namespace calibration
