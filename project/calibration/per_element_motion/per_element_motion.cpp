#include "per_element_motion/per_element_motion.h"

#include <cstddef>

#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/core/error_macros.hpp>
#include <godot_cpp/core/math_defs.hpp>

namespace calibration {

void CalibrationPerElementMotion::_bind_methods() {
	using godot::ClassDB;
	using godot::D_METHOD;
	ClassDB::bind_method(D_METHOD("run", "positions", "velocities", "acceleration", "damping", "steps", "delta"),
			&CalibrationPerElementMotion::run);
}

godot::PackedVector3Array CalibrationPerElementMotion::run(const godot::PackedVector3Array &positions,
		const godot::PackedVector3Array &velocities, const godot::Vector3 &acceleration, double damping, int64_t steps,
		double delta) {
	const int64_t count = positions.size();
	ERR_FAIL_COND_V_MSG(velocities.size() < count, godot::PackedVector3Array(),
			"CalibrationPerElementMotion.run: there are fewer velocities than positions.");
	godot::PackedVector3Array moved = positions;
	if (count == 0) {
		return moved;
	}
	const godot::Vector3 *velocity_data = velocities.ptr();
	speeds_.assign(velocity_data, velocity_data + count);

	// GDScript's float is a double and a vector's component a real_t: a vector times a float rounds the float first.
	const godot::real_t step_seconds = static_cast<godot::real_t>(delta);
	const godot::real_t kept_speed = static_cast<godot::real_t>(damping);
	const godot::Vector3 speed_gain = acceleration * step_seconds;
	// The first write access copies the shared positions, once; the pointer then stays good for the whole run.
	godot::Vector3 *moved_data = moved.ptrw();
	godot::Vector3 *speed_data = speeds_.data();
	for (int64_t step = 0; step < steps; ++step) {
		for (int64_t index = 0; index < count; ++index) {
			godot::Vector3 velocity = speed_data[index];
			velocity += speed_gain;
			velocity *= kept_speed;
			godot::Vector3 position = moved_data[index] + velocity * step_seconds;
			if (position.y < 0) {
				position.y = -position.y;
				velocity.y = -velocity.y;
			}
			moved_data[index] = position;
			speed_data[index] = velocity;
		}
	}
	return moved;
}

} // namespace calibration
