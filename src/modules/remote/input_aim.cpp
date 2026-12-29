#include "modules/remote/input_aim.h"

#include <optional>
#include <string>

#include <godot_cpp/classes/control.hpp>
#include <godot_cpp/classes/window.hpp>
#include <godot_cpp/core/object.hpp>

#include "modules/remote/input_target.h"
#include "modules/remote/node_access.h"

namespace gubbins::remote {

godot::Vector2 in_view(const godot::Vector2 &point, const godot::Window &root) {
	return root.get_screen_transform().affine_inverse().xform(point);
}

namespace {

/// Takes away a point that the view does not show.
void keep_inside(Aim &aim, const godot::Window &root) {
	const godot::Rect2 view = root.get_visible_rect();
	if (!aim.point.has_value() || view.has_point(in_view(*aim.point, root))) {
		return;
	}
	aim.problem = "the point " + point_text(in_view(*aim.point, root)) + " is outside the view of " + point_text(view.size, " x ");
	aim.point.reset();
}

} // namespace

Aim aim_at(const InputPlace &place, const godot::Window &root) {
	Aim aim;
	if (place.point.has_value()) {
		aim.point = root.get_screen_transform().xform(*place.point);
		keep_inside(aim, root);
		return aim;
	}
	Answer refusal;
	godot::Node *node = node_at(place.path, refusal);
	if (node == nullptr) {
		// The caller ends the sentence.
		aim.problem = refusal.text.substr(0, refusal.text.size() - 1);
		return aim;
	}
	aim.target = godot::ObjectID(node->get_instance_id());
	if (const auto *control = godot::Object::cast_to<godot::Control>(node)) {
		aim.point = middle_of(*control, root, aim.problem);
	} else {
		aim.is_in_world = true;
		const WorldAim world = aim_at_world(*node, root);
		aim.point = world.point;
		aim.problem = world.problem;
		aim.note = world.note;
		aim.spot = world.spot;
	}
	keep_inside(aim, root);
	return aim;
}

void follow(Aim &aim, const godot::Window &root) {
	godot::Node *node = target_of(aim);
	aim.problem = node == nullptr ? "it left the game" : "";
	aim.point.reset();
	if (node != nullptr) {
		aim.point = point_of_spot(*node, aim.spot, root, aim.problem);
	}
	keep_inside(aim, root);
}

godot::Node *target_of(const Aim &aim) {
	auto *node = godot::Object::cast_to<godot::Node>(godot::ObjectDB::get_instance(aim.target));
	return node != nullptr && node->is_inside_tree() ? node : nullptr;
}

std::string place_text(const godot::Vector2 &point, const godot::Window &root) {
	return "at " + point_text(in_view(point, root));
}

} // namespace gubbins::remote
