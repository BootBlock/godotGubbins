#include "modules/remote/input_sender.h"

#include <algorithm>
#include <cstdint>
#include <string>

#include <godot_cpp/classes/canvas_item.hpp>
#include <godot_cpp/classes/control.hpp>
#include <godot_cpp/classes/display_server.hpp>
#include <godot_cpp/classes/input.hpp>
#include <godot_cpp/classes/input_event_action.hpp>
#include <godot_cpp/classes/input_event_joypad_button.hpp>
#include <godot_cpp/classes/input_event_joypad_motion.hpp>
#include <godot_cpp/classes/input_event_key.hpp>
#include <godot_cpp/classes/input_event_mouse_button.hpp>
#include <godot_cpp/classes/input_event_mouse_motion.hpp>
#include <godot_cpp/classes/input_event_screen_drag.hpp>
#include <godot_cpp/classes/input_event_screen_touch.hpp>
#include <godot_cpp/classes/scene_tree.hpp>
#include <godot_cpp/classes/sub_viewport.hpp>
#include <godot_cpp/classes/viewport.hpp>
#include <godot_cpp/classes/window.hpp>
#include <godot_cpp/core/object.hpp>
#include <godot_cpp/variant/callable_method_pointer.hpp>
#include <godot_cpp/variant/packed_int32_array.hpp>
#include <godot_cpp/variant/typed_array.hpp>

#include "core/text.h"
#include "modules/remote/headless_view.h"
#include "modules/remote/input_target.h"

namespace gubbins::remote {

namespace {

/// At once, so that the next event of the same step finds what this one did.
void send(const godot::Ref<godot::InputEvent> &event) {
	godot::Input::get_singleton()->parse_input_event(event);
	godot::Input::get_singleton()->flush_buffered_events();
}

/// Whether a window of the game is open that the main one does not draw inside.
bool has_other_windows(const godot::Window &root) {
	if (HeadlessView::size().has_value()) {
		// The engine keeps no list of the windows of a game that has none.
		const godot::TypedArray<godot::Node> nodes = root.find_children("*", "Window", true, false);
		for (std::int64_t index = 0; index < nodes.size(); ++index) {
			if (const auto *window = godot::Object::cast_to<godot::Window>(nodes[index]); window != nullptr && window->is_visible() && !window->is_embedded()) {
				return true;
			}
		}
		return false;
	}
	const godot::PackedInt32Array windows = godot::DisplayServer::get_singleton()->get_window_list();
	// The engine has one with a negative number for itself.
	return std::any_of(windows.ptr(), windows.ptr() + windows.size(), [](std::int32_t id) { return id > godot::DisplayServer::MAIN_WINDOW_ID; });
}

/// A press would close one too, but its window only goes at the end of the frame. The engine shows it again when the mouse comes back to its control.
void hide_tooltips(const godot::Window &root) {
	const godot::TypedArray<godot::Node> panels = root.find_children("*", "PopupPanel", true, false);
	for (std::int64_t index = 0; index < panels.size(); ++index) {
		if (auto *panel = godot::Object::cast_to<godot::Window>(panels[index]); panel != nullptr && panel->get_theme_type_variation() == godot::StringName("TooltipPanel")) {
			panel->hide();
		}
	}
}

/// The control that the engine asks for an item where a press is on `container`, or null: the container itself, or one around it, up
/// to the first that keeps the mouse to itself. Whether its script then gives something is not known here.
const godot::Control *giver_around(const godot::Node *container) {
	for (const auto *item = godot::Object::cast_to<godot::CanvasItem>(container); item != nullptr; item = godot::Object::cast_to<godot::CanvasItem>(item->get_parent())) {
		if (const auto *control = godot::Object::cast_to<godot::Control>(item)) {
			if (control->get_script().get_type() != godot::Variant::NIL && control->has_method("_get_drag_data")) {
				return control;
			}
			if (control->get_mouse_filter_with_override() == godot::Control::MOUSE_FILTER_STOP) {
				return nullptr;
			}
		}
		if (item->is_set_as_top_level()) {
			return nullptr;
		}
	}
	return nullptr;
}

/// The view that a drag from a control in `view` most likely began in. The engine asks the outermost view first.
godot::Viewport *giver_of(godot::Viewport *view) {
	godot::Viewport *giver = view;
	for (const godot::Viewport *inner = view; godot::Object::cast_to<godot::SubViewport>(inner) != nullptr; inner = inner->get_parent()->get_viewport()) {
		if (const godot::Control *control = giver_around(inner->get_parent())) {
			giver = control->get_viewport();
		}
	}
	return giver;
}

} // namespace

godot::Vector2 InputSender::pointer_;
bool InputSender::is_control_known_ = true;
bool InputSender::owes_own_windows_ = false;

void InputSender::action(const std::string &name, bool is_down) {
	int &count = actions_[name];
	if (!changes(count, is_down)) {
		return;
	}
	godot::Ref<godot::InputEventAction> event;
	event.instantiate();
	event->set_action(string_of(name));
	event->set_pressed(is_down);
	event->set_strength(is_down ? 1.0F : 0.0F);
	send(event);
}

void InputSender::pad(const PadPart &part, const godot::Vector2 &way, bool is_down) {
	if (part.kind == PadPart::Kind::BUTTON) {
		godot::Ref<godot::InputEventJoypadButton> event;
		event.instantiate();
		event->set_device(0);
		event->set_button_index(static_cast<godot::JoyButton>(part.number));
		event->set_pressed(is_down);
		event->set_pressure(is_down ? 1.0F : 0.0F);
		send(event);
		return;
	}
	for (int axis = 0; axis < (part.kind == PadPart::Kind::STICK ? 2 : 1); ++axis) {
		godot::Ref<godot::InputEventJoypadMotion> event;
		event.instantiate();
		event->set_device(0);
		event->set_axis(static_cast<godot::JoyAxis>(part.number + axis));
		event->set_axis_value(is_down ? static_cast<float>(way[axis]) : 0.0F);
		send(event);
	}
}

void InputSender::key(godot::Key code, bool is_down) {
	int &count = keys_[static_cast<std::int64_t>(code)];
	if (!changes(count, is_down)) {
		return;
	}
	// What the key writes, as far as every keyboard agrees. A key held with Ctrl, Alt or Meta writes nothing.
	const auto number = static_cast<std::int64_t>(code);
	const bool is_letter = number >= 'A' && number <= 'Z';
	const bool is_sign = number >= ' ' && number <= '~';
	char32_t sign = 0;
	if (is_sign && !holds(godot::KEY_CTRL) && !holds(godot::KEY_ALT) && !holds(godot::KEY_META) && (is_letter || !holds(godot::KEY_SHIFT))) {
		sign = static_cast<char32_t>(is_letter && !holds(godot::KEY_SHIFT) ? number + ('a' - 'A') : number);
	}
	send_key(code, sign, is_down);
}

void InputSender::type(char32_t sign) {
	const godot::Key code = sign == '\n' ? godot::KEY_ENTER : sign == '\t' ? godot::KEY_TAB : godot::KEY_NONE;
	for (const bool is_down : { true, false }) {
		send_key(code, code == godot::KEY_NONE ? sign : 0, is_down);
	}
}

void InputSender::move(int button, const godot::Vector2 &point) {
	const godot::Vector2 way = point - place_of(button);
	if (!is_finger(button)) {
		move_mouse(point, way);
		return;
	}
	const int finger = button - FIRST_FINGER;
	fingers_[finger] = point;
	if (buttons_[button] == 0) {
		return;
	}
	godot::Ref<godot::InputEventScreenDrag> event;
	event.instantiate();
	event->set_window_id(godot::DisplayServer::MAIN_WINDOW_ID);
	event->set_index(finger);
	event->set_position(point);
	event->set_relative(way);
	event->set_screen_relative(way);
	pointer_ = is_mouse(finger) ? point : pointer_;
	send_place(event);
}

bool InputSender::is_mouse(int finger) const {
	return godot::Input::get_singleton()->is_emulating_mouse_from_touch() && mouse_finger_ == finger;
}

bool InputSender::will_be_mouse(int button) const {
	return !is_finger(button) || is_mouse(NO_FINGER);
}

void InputSender::keep_view(int button, godot::ObjectID view) {
	if (can_drag(button)) {
		drag_view_ = view;
	}
}

godot::Viewport *InputSender::drag_view() const {
	auto *view = godot::Object::cast_to<godot::Viewport>(godot::ObjectDB::get_instance(drag_view_));
	return view != nullptr && view->is_inside_tree() ? view : nullptr;
}

void InputSender::move_mouse(const godot::Vector2 &point, const godot::Vector2 &relative) {
	godot::Ref<godot::InputEventMouseMotion> event;
	event.instantiate();
	place(*event.ptr(), point);
	event->set_relative(relative);
	event->set_screen_relative(relative);
	send_place(event);
}

void InputSender::send_place(const godot::Ref<godot::InputEvent> &event) {
	settle();
	godot::Window *root = main_window();
	if (root == nullptr || root->is_embedding_subwindows()) {
		if (root != nullptr && !godot::Input::get_singleton()->is_emulating_mouse_from_touch()) {
			// A finger is then no mouse. Without one in the view, the engine picks nothing in the game's world.
			root->notification(godot::Node::NOTIFICATION_VP_MOUSE_ENTER);
		}
		send(event);
		is_control_known_ = true;
		return;
	}
	// The game's other windows are windows of the system. Then the engine looks for a control only while the real mouse is
	// over a window of the game, but it always does while the main window draws the others inside. That can change only while
	// no other one is open.
	hide_tooltips(*root);
	const bool can_draw_inside = !has_other_windows(*root);
	root->notification(godot::Node::NOTIFICATION_VP_MOUSE_ENTER);
	if (can_draw_inside) {
		root->set_embedding_subwindows(true);
		owes_own_windows_ = true;
	} else {
		// It forgets the control of an earlier movement. So one that it knows afterwards is under this mouse.
		root->notify_mouse_exited();
		root->notification(godot::Node::NOTIFICATION_VP_MOUSE_ENTER);
	}
	send(event);
	// A script of the game may have run, and ended it.
	root = main_window();
	is_control_known_ = can_draw_inside || (root != nullptr && root->gui_get_hovered_control() != nullptr);
	settle();
}

void InputSender::settle() {
	godot::Window *root = owes_own_windows_ ? main_window() : nullptr;
	if (root == nullptr) {
		return;
	}
	godot::SceneTree *tree = root->get_tree();
	const godot::Callable later = callable_mp_static(&InputSender::settle);
	const bool is_connected = tree->is_connected("process_frame", later);
	if (root->get_embedded_subwindows().is_empty()) {
		root->set_embedding_subwindows(false);
		owes_own_windows_ = false;
		if (is_connected) {
			tree->disconnect("process_frame", later);
		}
	} else if (!is_connected) {
		// A window opened during the movement, and the engine changes nothing until it closes.
		tree->connect("process_frame", later);
	}
}

void InputSender::push(const godot::Vector2 &way, const godot::Rect2 &window) {
	godot::Vector2 point = pointer_;
	if (godot::Input::get_singleton()->get_mouse_mode() != godot::Input::MOUSE_MODE_CAPTURED) {
		point = (point + way).clamp(window.position, window.get_end());
	}
	move_mouse(point, way);
}

void InputSender::press(int button, bool is_down) {
	int &count = buttons_[button];
	if (!changes(count, is_down)) {
		return;
	}
	if (is_finger(button)) {
		touch(button - FIRST_FINGER, is_down, false);
		return;
	}
	constexpr godot::MouseButton INDICES[] = { godot::MOUSE_BUTTON_LEFT, godot::MOUSE_BUTTON_RIGHT, godot::MOUSE_BUTTON_MIDDLE };
	godot::Ref<godot::InputEventMouseButton> event;
	event.instantiate();
	place(*event.ptr(), pointer_);
	event->set_button_index(INDICES[button]);
	event->set_pressed(is_down);
	send(event);
}

void InputSender::cancel(int button) {
	// Before the release, which would drop it.
	if (godot::Viewport *view = can_drag(button) ? giver_of(drag_view()) : nullptr; view != nullptr && view->gui_is_dragging()) {
		view->gui_cancel_drag();
	}
	if (!is_finger(button)) {
		press(button, false);
	} else if (changes(buttons_[button], false)) {
		touch(button - FIRST_FINGER, false, true);
	}
}

void InputSender::touch(int finger, bool is_down, bool is_cancelled) {
	godot::Ref<godot::InputEventScreenTouch> event;
	event.instantiate();
	event->set_window_id(godot::DisplayServer::MAIN_WINDOW_ID);
	event->set_index(finger);
	event->set_position(fingers_[finger]);
	event->set_pressed(is_down);
	event->set_canceled(is_cancelled);
	if (is_mouse(is_down ? NO_FINGER : finger)) {
		pointer_ = fingers_[finger];
		mouse_finger_ = is_down ? finger : NO_FINGER;
	}
	send_place(event);
}

bool InputSender::changes(int &count, bool is_down) {
	if (is_down) {
		return ++count == 1;
	}
	return --count == 0;
}

bool InputSender::holds(godot::Key code) const {
	const auto held = keys_.find(static_cast<std::int64_t>(code));
	return held != keys_.end() && held->second > 0;
}

void InputSender::add_modifiers(godot::InputEventWithModifiers &event) const {
	event.set_ctrl_pressed(holds(godot::KEY_CTRL));
	event.set_shift_pressed(holds(godot::KEY_SHIFT));
	event.set_alt_pressed(holds(godot::KEY_ALT));
	event.set_meta_pressed(holds(godot::KEY_META));
}

void InputSender::send_key(godot::Key code, char32_t sign, bool is_down) {
	godot::Ref<godot::InputEventKey> event;
	event.instantiate();
	event->set_window_id(godot::DisplayServer::MAIN_WINDOW_ID);
	event->set_keycode(code);
	event->set_physical_keycode(code);
	event->set_key_label(code);
	event->set_unicode(sign);
	event->set_pressed(is_down);
	add_modifiers(*event.ptr());
	send(event);
}

void InputSender::place(godot::InputEventMouse &event, const godot::Vector2 &point) {
	constexpr std::int64_t MASKS[] = { godot::MOUSE_BUTTON_MASK_LEFT, godot::MOUSE_BUTTON_MASK_RIGHT, godot::MOUSE_BUTTON_MASK_MIDDLE };
	std::int64_t mask = 0;
	for (const auto &[button, count] : buttons_) {
		mask |= count > 0 && !is_finger(button) ? MASKS[button] : 0;
	}
	pointer_ = point;
	// Without it, the event goes to every window.
	event.set_window_id(godot::DisplayServer::MAIN_WINDOW_ID);
	event.set_position(point);
	event.set_global_position(point);
	event.set_button_mask(mask);
	add_modifiers(event);
}

} // namespace gubbins::remote
