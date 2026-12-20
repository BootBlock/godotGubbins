#include "engine_call_loop/engine_call_loop.h"

#include <cstdint>

#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/core/error_macros.hpp>
#include <godot_cpp/core/math_defs.hpp>
#include <godot_cpp/core/object.hpp>
#include <godot_cpp/variant/transform3d.hpp>
#include <godot_cpp/variant/variant.hpp>

namespace calibration {

void CalibrationEngineCallLoop::_bind_methods() {
	using godot::ClassDB;
	using godot::D_METHOD;
	ClassDB::bind_method(D_METHOD("run", "nodes", "spacing", "turn"), &CalibrationEngineCallLoop::run);
}

double CalibrationEngineCallLoop::run(
		const godot::TypedArray<godot::Node3D> &nodes, const godot::Vector3 &spacing, double turn) const {
	const int64_t count = nodes.size();
	double total = 0.0;
	for (int64_t index = 0; index < count; ++index) {
		godot::Object *object = nodes[index];
		godot::Node3D *node = godot::Object::cast_to<godot::Node3D>(object);
		ERR_FAIL_NULL_V_MSG(node, total, "CalibrationEngineCallLoop.run: an entry of the nodes is not a Node3D.");
		// GDScript's float is a double and a vector's component a real_t: convert where GDScript does, so the two
		// versions round alike.
		const double place = static_cast<double>(index);
		node->set_position(spacing * static_cast<godot::real_t>(place));
		node->set_rotation(godot::Vector3(0, static_cast<godot::real_t>(turn * place), 0));
		const godot::Transform3D transform = node->get_transform();
		total += static_cast<double>(transform.origin.x) + static_cast<double>(transform.basis.get_column(0).z);
	}
	return total;
}

} // namespace calibration
