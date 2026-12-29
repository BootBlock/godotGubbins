#include "modules/remote/input_drag.h"

#include <algorithm>
#include <cstdint>
#include <string>

#include <godot_cpp/classes/control.hpp>
#include <godot_cpp/classes/window.hpp>

#include "modules/remote/input_click.h"
#include "modules/remote/input_command.h"
#include "modules/remote/input_sender.h"
#include "modules/remote/input_target.h"

namespace gubbins::remote {

bool InputDrag::begin(InputSender &sender, const InputCommand &command, std::string &note) {
	const godot::Window *root = main_window();
	if (root != nullptr) {
		end_ = aim_at(*command.to, *root);
	}
	// It may still open or come into view. But a name that is not there is a mistake, and nothing should be picked up for it.
	if (!command.to->point.has_value() && target_of(end_) == nullptr) {
		note = root == nullptr ? "the game has no scene tree" : "its end cannot be found: " + end_.problem;
		return false;
	}
	const bool is_down = click(sender, command, note);
	note_ = note;
	return is_down;
}

void InputDrag::move(InputSender &sender, const InputCommand &command, std::int64_t ran) {
	approach(sender, command, std::max<std::int64_t>(1, command.plan.steps + 1 - ran));
}

void InputDrag::approach(InputSender &sender, const InputCommand &command, std::int64_t left) {
	const godot::Window *root = main_window();
	if (root == nullptr) {
		return;
	}
	if (end_.is_in_world && end_.spot.is_known && target_of(end_) != nullptr) {
		follow(end_, *root);
	} else {
		end_ = aim_at(*command.to, *root);
	}
	// Without an end for now it stands still. It sends its movement all the same: the engine forgets what is under a mouse
	// that somebody else moved.
	const godot::Vector2 way = end_.point.has_value() ? (*end_.point - sender.place_of(command.button)) / static_cast<real_t>(left) : godot::Vector2();
	sender.move(command.button, sender.place_of(command.button) + way);
}

std::string InputDrag::end(InputSender &sender, const InputCommand &command) {
	const godot::Window *root = main_window();
	// What was dragged may stand in front of it now.
	const Aim last = root == nullptr ? Aim() : aim_at(*command.to, *root);
	approach(sender, command, 1);
	root = main_window();
	if (root == nullptr) {
		sender.press(command.button, false);
		return note_;
	}
	const godot::Vector2 in_view = root->get_screen_transform().affine_inverse().xform(sender.place_of(command.button));
	const bool is_touch = is_finger(command.button);
	const UnderMouse under = is_touch ? under_finger(*root, in_view) : under_mouse(*root, in_view);
	const godot::Node *target = target_of(end_);
	const bool is_on_it = target == nullptr || end_.is_in_world || (under.control != nullptr && (under.control == target || target->is_ancestor_of(const_cast<godot::Control *>(under.control))));
	std::string note = note_ + ". Let go " + place_text(sender.place_of(command.button), *root);
	if (!end_.point.has_value()) {
		note += ", and no further, because " + end_.problem;
	} else if (!is_touch && !sender.is_control_known()) {
		note += ". Another window of the game is open, so nobody knows which control is there";
	} else if (under.control != nullptr || under.window != nullptr) {
		note += ", on " + under.text() + (is_on_it ? "" : ", and not on " + command.to->path);
	} else {
		note += !end_.is_in_world ? ", on no control" : last.problem.empty() ? ", on " + last.note : ". But " + last.problem;
	}
	// The window that holds the control knows of a drag, and the engine tells the same for each view in it.
	const bool has_item = root->gui_is_dragging();
	sender.press(command.button, false);
	root = main_window();
	if (has_item && root != nullptr) {
		note += root->gui_is_drag_successful() ? ". What was dragged was taken" : ". What was dragged was NOT taken";
	} else if (!has_item) {
		note += ". No control gave anything to drag";
	}
	return note;
}

void InputDrag::cut(InputSender &sender, const InputCommand &command) {
	if (godot::Window *root = main_window(); root != nullptr && root->gui_is_dragging()) {
		root->gui_cancel_drag();
	}
	sender.cancel(command.button);
}

} // namespace gubbins::remote
