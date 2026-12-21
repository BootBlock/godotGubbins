#pragma once

#include <cstdint>
#include <vector>

#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/packed_vector3_array.hpp>
#include <godot_cpp/variant/vector3.hpp>

namespace calibration {

/// The per-element motion, in C++: the steps of per_element_motion.gd, with the same operations in the same order and
/// at the same precision, so the two results agree to the last bits. The loops read and write raw memory: they make no
/// engine call and allocate nothing.
///
/// Ownership: the caller's arrays keep their values. The result is one copy of the positions. The velocities are worked
/// on in a member that keeps its room, so only a call with more elements than any before allocates for them.
class CalibrationPerElementMotion : public godot::RefCounted {
	GDCLASS(CalibrationPerElementMotion, godot::RefCounted)

protected:
	static void _bind_methods();

public:
	/// The positions after `steps` steps of `delta` seconds each: accelerate, damp, move, and bounce off the floor at
	/// y = 0. `velocities` holds at least as many entries as `positions`.
	godot::PackedVector3Array run(const godot::PackedVector3Array &positions,
			const godot::PackedVector3Array &velocities, const godot::Vector3 &acceleration, double damping, int64_t steps,
			double delta);

private:
	std::vector<godot::Vector3> speeds_;
};

} // namespace calibration
