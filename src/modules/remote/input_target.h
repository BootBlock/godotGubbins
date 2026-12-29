#pragma once

#include <optional>
#include <string>

#include <godot_cpp/variant/vector2.hpp>

namespace godot {
class Control;
class Window;
} // namespace godot

namespace gubbins::remote {

godot::Window *main_window();

/// The whole pixels of a point, for the answer.
std::string point_text(const godot::Vector2 &point);

/// A control for the answer, with what it cannot do now.
std::string control_text(const godot::Control &control);

/// The control of the window, or of a window that it draws inside, that gets the keys.
godot::Control *control_with_focus(godot::Window &root);

/// What the mouse is over: a control, or else the window that the game draws inside another one.
struct UnderMouse {
	const godot::Control *control = nullptr;
	const godot::Window *window = nullptr;

	std::string text() const;
};

/// What is under `point` of the view, after the mouse moved there. A window or a SubViewport knows its own controls, and the one that holds it does not.
UnderMouse under_mouse(const godot::Window &root, godot::Vector2 point);

/// Where the middle of `control` is in the main window, or the reason in `problem` why a click cannot find it.
std::optional<godot::Vector2> middle_of(const godot::Control &control, const godot::Window &root, std::string &problem);

} // namespace gubbins::remote
