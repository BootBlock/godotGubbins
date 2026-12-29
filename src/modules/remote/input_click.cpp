#include "modules/remote/input_click.h"

#include <cstdint>
#include <optional>
#include <string>

#include <godot_cpp/classes/control.hpp>
#include <godot_cpp/classes/sub_viewport_container.hpp>
#include <godot_cpp/classes/window.hpp>

#include "modules/remote/input_command.h"
#include "modules/remote/input_sender.h"
#include "modules/remote/input_target.h"
#include "modules/remote/node_access.h"
#include "modules/remote/world_target.h"

namespace gubbins::remote {

namespace {

/// Where a click goes, before the mouse moves.
struct Aim {
	/// In the main window.
	std::optional<godot::Vector2> point;
	std::string problem;
	/// What the mouse meets in the game's world.
	std::string note;
	/// None for a click on a point.
	godot::ObjectID target;
	bool is_in_world = false;
};

Aim aim_of(const InputCommand &command, const godot::Window &root) {
	Aim aim;
	if (command.point.has_value()) {
		aim.point = root.get_screen_transform().xform(*command.point);
		return aim;
	}
	Answer refusal;
	godot::Node *node = node_at(command.what, refusal);
	if (node == nullptr) {
		// The caller ends the sentence.
		aim.problem = refusal.text.substr(0, refusal.text.size() - 1);
		return aim;
	}
	aim.target = godot::ObjectID(node->get_instance_id());
	if (const auto *control = godot::Object::cast_to<godot::Control>(node)) {
		aim.point = middle_of(*control, root, aim.problem);
		return aim;
	}
	aim.is_in_world = true;
	const WorldAim world = aim_at_world(*node, root);
	aim.point = world.point;
	aim.problem = world.problem;
	aim.note = world.note;
	return aim;
}

/// The control or the window that keeps the mouse from the world of `view`, or empty.
std::string in_front_of(const godot::Viewport &view, const UnderMouse &under) {
	if (under.control == nullptr) {
		return under.window == nullptr || under.window == &view ? std::string() : under.text();
	}
	// Over a SubViewport without a control of its own, it is the container.
	const bool is_free = under.control->get_viewport() == &view ? stops_mouse(under.control) == nullptr
																: under.control == godot::Object::cast_to<godot::SubViewportContainer>(view.get_parent());
	return is_free ? std::string() : under.text();
}

} // namespace

bool click(InputSender &sender, const InputCommand &command, std::string &note) {
	godot::Window *root = main_window();
	if (root == nullptr) {
		note = "the game has no scene tree";
		return false;
	}
	const Aim aim = aim_of(command, *root);
	if (!aim.problem.empty() || !aim.point.has_value()) {
		note = aim.problem;
		return false;
	}
	const godot::Vector2 point = *aim.point;
	const godot::Rect2 view = root->get_visible_rect();
	const godot::Vector2 in_view = root->get_screen_transform().affine_inverse().xform(point);
	const std::string place = "at " + point_text(in_view);
	if (!view.has_point(in_view)) {
		note = "the point " + point_text(in_view) + " is outside the view of " + std::to_string(static_cast<std::int64_t>(view.size.x)) + " x " + std::to_string(static_cast<std::int64_t>(view.size.y));
		return false;
	}
	sender.move(point, point - sender.pointer());
	// A script of the game may have run, and freed the node or taken it out of the tree.
	const auto *target = godot::Object::cast_to<godot::Node>(godot::ObjectDB::get_instance(aim.target));
	target = target != nullptr && target->is_inside_tree() ? target : nullptr;
	if (!command.point.has_value() && target == nullptr) {
		note = "it left the game as the mouse came";
		return false;
	}
	const UnderMouse under = under_mouse(*root, in_view);
	const std::string name = under.text();
	const std::string unknown = "nobody knows which control is ";
	if (command.point.has_value()) {
		note = !sender.is_control_known() ? place + ". Another window of the game is open, so " + unknown + "there"
				: place + ", on " + (name.empty() ? std::string("no control, so the click goes on to the game's world") : name);
	} else if (!sender.is_control_known()) {
		note = "another window of the game is open, and " + unknown + "under this mouse. Close that window first";
		return false;
	} else if (aim.is_in_world) {
		if (const std::string front = in_front_of(*target->get_viewport(), under); !front.empty()) {
			note = place + " the mouse reaches " + front;
			return false;
		}
		note = place + ", on " + aim.note;
	} else {
		godot::Control *hovered = target->get_viewport()->gui_get_hovered_control();
		if (hovered == nullptr || (hovered != target && !target->is_ancestor_of(hovered))) {
			note = name.empty() ? "the mouse does not reach it " + place : place + " the mouse reaches " + name;
			return false;
		}
		note = place + ", on " + name;
	}
	sender.mouse_button(command.button, true);
	return true;
}

} // namespace gubbins::remote
