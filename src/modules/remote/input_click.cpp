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
	if (const godot::Window *other = exclusive_window(*root)) {
		note = "another window of the game is open, which takes all input: " + UnderMouse{ nullptr, other }.text() + ". Close that window first";
		return false;
	}
	if (root->is_input_disabled()) {
		note = "gui_disable_input is on in the main window, so the game gets no input";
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
	godot::Node *target = target_of(aim);
	const bool is_point = command.place.point.has_value();
	if (!is_point && target == nullptr) {
		note = "it left the game as the mouse came";
		return false;
	}
	const bool is_touch = is_finger(command.button);
	const godot::Vector2 shown = in_view(point, *root);
	const UnderMouse under = is_touch ? under_finger(*root, shown) : under_mouse(*root, shown);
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
		const godot::Control *part = part_under(*target, *root, shown, under, is_touch);
		if (part == nullptr) {
			note = name.empty() ? hand + " does not reach it " + place : place + " " + reaches + name;
			return false;
		}
		note = place + ", on " + node_text(*part) + covered_text(*godot::Object::cast_to<godot::Control>(target), *root);
	}
	if (is_touch && under.control != nullptr && !sender.will_be_mouse(command.button)) {
		note += godot::Input::get_singleton()->is_emulating_mouse_from_touch() ? ". Another finger is down, and only the first one is a mouse too" : ". The project has emulate_mouse_from_touch off";
		note += ". A Button reacts to it, but a control that knows only the mouse does not";
	}
	const godot::ObjectID view((under.control == nullptr ? root : under.control->get_viewport())->get_instance_id());
	sender.press(command.button, true);
	sender.keep_view(command.button, view);
	return true;
}

} // namespace gubbins::remote
