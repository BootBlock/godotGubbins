#include "modules/remote/input_click.h"

#include <string>

#include <godot_cpp/classes/control.hpp>
#include <godot_cpp/classes/input.hpp>
#include <godot_cpp/classes/sub_viewport_container.hpp>
#include <godot_cpp/classes/window.hpp>

#include "modules/remote/input_aim.h"
#include "modules/remote/input_command.h"
#include "modules/remote/input_sender.h"
#include "modules/remote/input_target.h"

namespace gubbins::remote {

namespace {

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
	const Aim aim = aim_at(command.place, *root);
	if (!aim.problem.empty() || !aim.point.has_value()) {
		note = aim.problem;
		return false;
	}
	const godot::Vector2 point = *aim.point;
	const std::string place = place_text(point, *root);
	sender.move(command.button, point);
	// A script of the game may have run, and freed the node or taken it out of the tree.
	const godot::Node *target = target_of(aim);
	const bool is_point = command.place.point.has_value();
	if (!is_point && target == nullptr) {
		note = "it left the game as the mouse came";
		return false;
	}
	const bool is_touch = is_finger(command.button);
	const godot::Vector2 in_view = root->get_screen_transform().affine_inverse().xform(point);
	const UnderMouse under = is_touch ? under_finger(*root, in_view) : under_mouse(*root, in_view);
	const std::string hand = is_touch ? "the finger" : "the mouse";
	const std::string reaches = hand + " reaches ";
	const bool is_known = is_touch || sender.is_control_known();
	const std::string name = under.text();
	const std::string unknown = "nobody knows which control is ";
	if (is_point) {
		note = !is_known ? place + ". Another window of the game is open, so " + unknown + "there"
				: place + ", on " + (name.empty() ? "no control, so the " + std::string(is_touch ? "touch" : "click") + " goes on to the game's world" : name);
	} else if (!is_known) {
		note = "another window of the game is open, and " + unknown + "under this mouse. Close that window first";
		return false;
	} else if (aim.is_in_world) {
		if (const std::string front = in_front_of(*target->get_viewport(), under); !front.empty()) {
			note = place + " " + reaches + front;
			return false;
		}
		note = place + ", on " + aim.note;
	} else {
		// A window or a SubViewport that holds the target may hold others in front of it, so ask its own view.
		const godot::Control *hovered = is_touch ? under.control : target->get_viewport()->gui_get_hovered_control();
		if (hovered == nullptr || (hovered != target && !target->is_ancestor_of(const_cast<godot::Control *>(hovered)))) {
			note = name.empty() ? hand + " does not reach it " + place : place + " " + reaches + name;
			return false;
		}
		note = place + ", on " + name;
	}
	if (is_touch && under.control != nullptr && !godot::Input::get_singleton()->is_emulating_mouse_from_touch()) {
		note += ". The project has emulate_mouse_from_touch off, so a Button does not react";
	}
	sender.press(command.button, true);
	return true;
}

} // namespace gubbins::remote
