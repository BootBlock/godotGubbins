#pragma once

#include <optional>
#include <string>

#include <godot_cpp/variant/vector2.hpp>

namespace godot {
class Control;
class Node;
class Viewport;
class Window;
} // namespace godot

namespace gubbins::remote {

godot::Window *main_window();

/// The whole pixels of a point, for the answer.
std::string point_text(const godot::Vector2 &point, const char *between = ", ");

/// A node for the answer, with what it cannot do now.
std::string node_text(const godot::Node &node);

/// The control of the window, or of a window that it draws inside, that gets the keys.
godot::Control *control_with_focus(godot::Window &root);

/// What the mouse is over: a control, or else the window that the game draws inside another one.
struct UnderMouse {
	const godot::Control *control = nullptr;
	const godot::Window *window = nullptr;

	std::string text() const;
};

/// What is under `point` of the view, after the mouse moved there. A window or a SubViewport knows its own controls, and the one that holds it does not.
UnderMouse under_mouse(const godot::Window &root, const godot::Vector2 &point);

/// The same for a finger, which is nowhere before it goes down: this looks by itself. See `ControlMap`.
UnderMouse under_finger(const godot::Window &root, const godot::Vector2 &point);

/// What of `target` is at `point` of the view: itself, a control in it, or null. `under` is what is there for the whole window, and `is_looked_up` says that it is from `under_finger`.
const godot::Control *part_under(const godot::Node &target, const godot::Window &root, const godot::Vector2 &point, const UnderMouse &under, bool is_looked_up);

/// Which other control lies over a part of `target`, for the end of a sentence, or empty. A click goes to the middle alone, and a player
/// may try any part of it.
std::string covered_text(godot::Control &target, const godot::Window &root);

/// The open window that is one of the system and keeps all input from `root`, or null.
const godot::Window *exclusive_window(const godot::Window &root);

/// The control that stops a click on `control`: itself or one that holds it, as each one may pass the click on. Null where it goes on to the game's world.
const godot::Control *stops_mouse(const godot::Control *control);

/// Whether the mouse of `root` reaches what is in `view`, or the reason in `problem` why not.
bool gets_mouse(const godot::Viewport &view, const godot::Window &root, std::string &problem);

/// Where the middle of `control` is in the main window, or the reason in `problem` why a click cannot find it.
std::optional<godot::Vector2> middle_of(const godot::Control &control, const godot::Window &root, std::string &problem);

} // namespace gubbins::remote
