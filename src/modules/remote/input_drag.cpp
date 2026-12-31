#include "modules/remote/input_drag.h"

#include <algorithm>
#include <cstdint>
#include <optional>
#include <string>

#include <godot_cpp/classes/control.hpp>
#include <godot_cpp/classes/viewport.hpp>
#include <godot_cpp/classes/window.hpp>
#include <godot_cpp/core/object.hpp>
#include <godot_cpp/variant/string.hpp>

#include "modules/remote/input_click.h"
#include "modules/remote/input_command.h"
#include "modules/remote/input_sender.h"
#include "modules/remote/input_target.h"
#include "modules/remote/world_target.h"

namespace gubbins::remote {

namespace {

/// Finds out how a drag ended. Only the view that it began in knows that, and each other one still tells of its own last
/// drag. It began in the view of the control that was pressed, or in one around it: a control that holds a
/// SubViewportContainer gives its item first.
class DragOwner {
public:
	/// Before the button goes up in `view`.
	explicit DragOwner(godot::Viewport &view) :
			view_(view.get_instance_id()), window_(view.get_window()->get_instance_id()), words_(view.gui_get_drag_description()), mark_(words_ + godot::String::chr(ZERO_WIDTH_SPACE)) {
		// The engine clears the words of the view that a drag began in, and tells only those of the window.
		view.get_window()->gui_set_drag_description(mark_);
	}

	/// After it went up. Empty where nobody can tell.
	std::optional<bool> was_taken() const {
		auto *window = godot::Object::cast_to<godot::Window>(godot::ObjectDB::get_instance(window_));
		const auto *view = godot::Object::cast_to<godot::Viewport>(godot::ObjectDB::get_instance(view_));
		if (window == nullptr) {
			return std::nullopt;
		}
		if (window->gui_get_drag_description() != mark_) {
			return window->gui_is_drag_successful();
		}
		window->gui_set_drag_description(words_);
		if (view == nullptr || !view->is_inside_tree()) {
			return std::nullopt;
		}
		const bool is_taken = view->gui_is_drag_successful();
		// With a view between the two, either may be the one.
		for (const godot::Viewport *outer = view->get_parent()->get_viewport(); view != window && outer != window; outer = outer->get_parent()->get_viewport()) {
			if (outer->gui_is_drag_successful() != is_taken) {
				return std::nullopt;
			}
		}
		return is_taken;
	}

private:
	static constexpr std::int64_t ZERO_WIDTH_SPACE = 0x200B;

	const godot::ObjectID view_;
	const godot::ObjectID window_;
	const godot::String words_;
	const godot::String mark_;
};

} // namespace

bool InputDrag::begin(InputSender &sender, const InputCommand &command, std::string &note) {
	const godot::Window *root = main_window();
	if (root != nullptr) {
		end_ = aim_at(*command.to, *root);
		auto *control = godot::Object::cast_to<godot::Control>(target_of(end_));
		end_covered_ = control != nullptr && control->is_visible_in_tree() ? covered_text(*control, *root) : std::string();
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
	if (const godot::Window *root = main_window()) {
		find_end(command, *root);
		approach(sender, command, std::max<std::int64_t>(1, command.plan.steps + 1 - ran));
	}
}

void InputDrag::find_end(const InputCommand &command, const godot::Window &root) {
	if (end_.is_in_world && end_.spot.is_known && target_of(end_) != nullptr) {
		follow(end_, root);
	} else {
		end_ = aim_at(*command.to, root);
	}
}

void InputDrag::approach(InputSender &sender, const InputCommand &command, std::int64_t left) const {
	// Without an end for now it stands still. It sends its movement all the same: the engine forgets what is under a mouse
	// that somebody else moved.
	const godot::Vector2 way = end_.point.has_value() ? (*end_.point - sender.place_of(command.button)) / static_cast<real_t>(left) : godot::Vector2();
	sender.move(command.button, sender.place_of(command.button) + way);
}

std::string InputDrag::end(InputSender &sender, const InputCommand &command) {
	const godot::Window *root = main_window();
	WorldAim last;
	if (root != nullptr) {
		find_end(command, *root);
		// What was dragged may stand in front of it now. After the movement it would stand there because of the movement.
		if (godot::Node *node = target_of(end_); node != nullptr && end_.is_in_world && end_.point.has_value()) {
			last = aim_at_world(*node, *root, end_.point);
		}
		approach(sender, command, 1);
		root = main_window();
	}
	if (root == nullptr) {
		sender.press(command.button, false);
		return note_;
	}
	const godot::Vector2 point = in_view(sender.place_of(command.button), *root);
	const bool can_drag = sender.can_drag(command.button);
	// The engine knows what is under its mouse. It leaves out the picture of what is dragged, which a look at the controls would find.
	const bool is_looked_up = is_finger(command.button) && !can_drag;
	const UnderMouse under = is_looked_up ? under_finger(*root, point) : under_mouse(*root, point);
	const godot::Node *target = target_of(end_);
	std::string note = note_ + ". Let go " + place_text(sender.place_of(command.button), *root);
	if (!end_.point.has_value()) {
		note += ", and no further, because " + end_.problem;
	} else if (is_looked_up ? exclusive_window(*root) != nullptr : !sender.is_control_known()) {
		note += ". Another window of the game is open, so nobody knows which control is there";
	} else if (under.control != nullptr || under.window != nullptr) {
		const bool has_control = target != nullptr && !end_.is_in_world;
		const godot::Control *part = has_control ? part_under(*target, *root, point, under, is_looked_up) : nullptr;
		note += ", on " + (part != nullptr ? node_text(*part) + end_covered_ : under.text()) + (has_control && part == nullptr ? ", and not on " + command.to->path : "");
	} else {
		note += !end_.is_in_world ? ", on no control" : last.problem.empty() ? ", on " + last.note : ". But " + last.problem;
	}
	godot::Viewport *view = can_drag ? sender.drag_view() : nullptr;
	if (view == nullptr || !view->gui_is_dragging()) {
		sender.press(command.button, false);
		return note + (view == nullptr ? "" : ". No control gave anything to drag");
	}
	const DragOwner owner(*view);
	sender.press(command.button, false);
	const std::optional<bool> was_taken = owner.was_taken();
	return note + (!was_taken.has_value() ? ". Nobody knows whether what was dragged was taken" : *was_taken ? ". What was dragged was taken" : ". What was dragged was NOT taken");
}

} // namespace gubbins::remote
