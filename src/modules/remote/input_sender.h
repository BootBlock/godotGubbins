#pragma once

#include <cstdint>
#include <map>
#include <string>

#include <godot_cpp/classes/global_constants.hpp>
#include <godot_cpp/classes/input_event.hpp>
#include <godot_cpp/classes/input_event_mouse.hpp>
#include <godot_cpp/classes/input_event_with_modifiers.hpp>
#include <godot_cpp/core/object_id.hpp>
#include <godot_cpp/variant/rect2.hpp>
#include <godot_cpp/variant/vector2.hpp>

#include "modules/remote/logic/pad.h"

namespace godot {
class Viewport;
} // namespace godot

namespace gubbins::remote {

/// What a call may click with: the buttons of the mouse, then two fingers. `InputSender` takes the index.
inline constexpr const char *BUTTONS[] = { "left", "right", "middle", "touch", "touch2" };
inline constexpr int FIRST_FINGER = 3;
constexpr bool is_finger(int button) { return button >= FIRST_FINGER; }

/// Sends events to the game as its window would, and knows what is down. The real mouse and keyboard take no part.
class InputSender {
public:
	void action(const std::string &name, bool is_down);
	void key(godot::Key code, bool is_down);
	/// Pushes a part of the first gamepad by `way`, or lets it go. The engine still says that none is connected: only it can add one.
	void pad(const PadPart &part, const godot::Vector2 &way, bool is_down);
	void type(char32_t sign);
	/// Moves the mouse as a person does who pushes it: the pointer stops at the edge of the window, or stands still while the game holds it.
	void push(const godot::Vector2 &way, const godot::Rect2 &window);
	/// Whether the engine told which control is under the mouse at the last movement. It may not, while a window of the game that is a window of the system is open.
	bool is_control_known() const { return is_control_known_; }
	/// Gives the game its own setting for its windows back, as soon as no window is in the way.
	static void settle();
	/// Where the mouse is, or the finger that is `button`.
	const godot::Vector2 &place_of(int button) const { return is_finger(button) ? fingers_[button - FIRST_FINGER] : pointer_; }
	/// Moves the mouse or the finger. A finger that is up only gets its place: the game hears nothing of it.
	void move(int button, const godot::Vector2 &point);
	void press(int button, bool is_down);
	/// Lets a button go. A finger is taken away, which presses nothing, and what a control gave to a drag goes back to it.
	void cancel(int button);
	/// Whether a press with `button` now is one of the game's mouse. The engine makes a mouse only of the first finger that is down.
	bool will_be_mouse(int button) const;
	/// Whether a control gives its item to a drag with `button`, which is down.
	bool can_drag(int button) const { return button == 0 || (is_finger(button) && is_mouse(button - FIRST_FINGER)); }
	/// Keeps the view that `button` went down in. Only that one knows the end of a drag that began in it.
	void keep_view(int button, godot::ObjectID view);
	/// That view, or null where the game took it away.
	godot::Viewport *drag_view() const;

private:
	static constexpr int NO_FINGER = -1;

	/// Counts who holds an input. Answers whether the input itself changes: two entries may share Shift.
	static bool changes(int &count, bool is_down);
	bool holds(godot::Key code) const;
	void add_modifiers(godot::InputEventWithModifiers &event) const;
	void send_key(godot::Key code, char32_t sign, bool is_down);
	/// Moves the mouse of the game to `point` of its window. `relative` is the way in the window.
	void move_mouse(const godot::Vector2 &point, const godot::Vector2 &relative);
	void touch(int finger, bool is_down, bool is_cancelled);
	/// Sends what tells the engine where the mouse is, so that it knows the control there.
	static void send_place(const godot::Ref<godot::InputEvent> &event);
	/// Whether the engine makes a mouse of `finger`, which is down.
	bool is_mouse(int finger) const;
	void place(godot::InputEventMouse &event, const godot::Vector2 &point);

	std::map<std::string, int> actions_;
	std::map<std::int64_t, int> keys_;
	std::map<int, int> buttons_;
	godot::Vector2 fingers_[2];
	/// The first one that went down, until it goes up.
	int mouse_finger_ = NO_FINGER;
	godot::ObjectID drag_view_;
	/// Where the mouse of the game is, in its window. The next call goes on from there.
	static godot::Vector2 pointer_;
	static bool is_control_known_;
	/// Whether the main window still draws other windows inside, which the game did not ask for.
	static bool owes_own_windows_;
};

} // namespace gubbins::remote
