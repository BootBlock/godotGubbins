#pragma once

#include <cstdint>
#include <map>
#include <string>

#include <godot_cpp/classes/global_constants.hpp>
#include <godot_cpp/classes/input_event.hpp>
#include <godot_cpp/classes/input_event_mouse.hpp>
#include <godot_cpp/classes/input_event_with_modifiers.hpp>
#include <godot_cpp/variant/rect2.hpp>
#include <godot_cpp/variant/vector2.hpp>

namespace gubbins::remote {

/// The names of the mouse buttons that a call may give. `InputSender` takes their index.
inline constexpr const char *MOUSE_BUTTONS[] = { "left", "right", "middle" };

/// Sends events to the game as its window would, and knows what is down. The real mouse and keyboard take no part.
class InputSender {
public:
	void action(const std::string &name, bool is_down);
	void key(godot::Key code, bool is_down);
	void type(char32_t sign);
	/// Moves the mouse of the game to `point` of its window. `relative` is the way in the window.
	void move(const godot::Vector2 &point, const godot::Vector2 &relative);
	/// Moves the mouse as a person does who pushes it: the pointer stops at the edge of the window, or stands still while the game holds it.
	void push(const godot::Vector2 &way, const godot::Rect2 &window);
	const godot::Vector2 &pointer() const { return pointer_; }
	/// Whether the engine told which control is under the mouse at the last movement. It may not, while a window of the game that is a window of the system is open.
	bool is_control_known() const { return is_control_known_; }
	/// Gives the game its own setting for its windows back, as soon as no window is in the way.
	static void settle();
	void mouse_button(int button, bool is_down);

private:
	/// Counts who holds an input. Answers whether the input itself changes: two entries may share Shift.
	static bool changes(int &count, bool is_down);
	bool holds(godot::Key code) const;
	void add_modifiers(godot::InputEventWithModifiers &event) const;
	void send_key(godot::Key code, char32_t sign, bool is_down);
	void place(godot::InputEventMouse &event, const godot::Vector2 &point);

	std::map<std::string, int> actions_;
	std::map<std::int64_t, int> keys_;
	std::map<int, int> buttons_;
	/// Where the mouse of the game is, in its window. The next call goes on from there.
	static godot::Vector2 pointer_;
	static bool is_control_known_;
	/// Whether the main window still draws other windows inside, which the game did not ask for.
	static bool owes_own_windows_;
};

} // namespace gubbins::remote
