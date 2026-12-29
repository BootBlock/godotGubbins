#include "modules/remote/input_sender.h"

#include <algorithm>
#include <cstdint>
#include <string>

#include <godot_cpp/classes/display_server.hpp>
#include <godot_cpp/classes/input.hpp>
#include <godot_cpp/classes/input_event_action.hpp>
#include <godot_cpp/classes/input_event_key.hpp>
#include <godot_cpp/classes/input_event_mouse_button.hpp>
#include <godot_cpp/classes/input_event_mouse_motion.hpp>
#include <godot_cpp/classes/window.hpp>
#include <godot_cpp/variant/packed_int32_array.hpp>
#include <godot_cpp/variant/typed_array.hpp>

#include "core/text.h"
#include "modules/remote/input_target.h"

namespace gubbins::remote {

namespace {

/// At once, so that the next event of the same step finds what this one did.
void send(const godot::Ref<godot::InputEvent> &event) {
	godot::Input::get_singleton()->parse_input_event(event);
	godot::Input::get_singleton()->flush_buffered_events();
}

bool has_other_windows() {
	const godot::PackedInt32Array windows = godot::DisplayServer::get_singleton()->get_window_list();
	// The engine has one with a negative number for itself.
	return std::any_of(windows.ptr(), windows.ptr() + windows.size(), [](std::int32_t id) { return id > godot::DisplayServer::MAIN_WINDOW_ID; });
}

/// The next movement or press would close it too, but its window only goes at the end of the frame.
void hide_tooltips(const godot::Window &root) {
	const godot::TypedArray<godot::Node> panels = root.find_children("*", "PopupPanel", true, false);
	for (std::int64_t index = 0; index < panels.size(); ++index) {
		if (auto *panel = godot::Object::cast_to<godot::Window>(panels[index]); panel != nullptr && panel->get_theme_type_variation() == godot::StringName("TooltipPanel")) {
			panel->hide();
		}
	}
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

void InputSender::move(const godot::Vector2 &point, const godot::Vector2 &relative) {
	const bool is_same_point = point == pointer_;
	godot::Ref<godot::InputEventMouseMotion> event;
	event.instantiate();
	place(*event.ptr(), point);
	event->set_relative(relative);
	event->set_screen_relative(relative);
	settle();
	godot::Window *root = main_window();
	if (root == nullptr || root->is_embedding_subwindows()) {
		send(event);
		is_control_known_ = true;
		return;
	}
	// The game's other windows are windows of the system. Then the engine looks for a control only under the real mouse, but
	// under this one too while the main window draws the others inside. That can change only while no other one is open.
	root->notification(godot::Node::NOTIFICATION_VP_MOUSE_ENTER);
	if (has_other_windows()) {
		hide_tooltips(*root);
	}
	const bool can_draw_inside = !has_other_windows();
	if (can_draw_inside) {
		root->set_embedding_subwindows(true);
		owes_own_windows_ = true;
	}
	send(event);
	is_control_known_ = can_draw_inside || (is_control_known_ && is_same_point);
	settle();
}

void InputSender::settle() {
	godot::Window *root = owes_own_windows_ ? main_window() : nullptr;
	// A window that opened during the movement keeps the main window as it is.
	if (root != nullptr && root->get_embedded_subwindows().is_empty()) {
		root->set_embedding_subwindows(false);
		owes_own_windows_ = false;
	}
}

void InputSender::push(const godot::Vector2 &way, const godot::Rect2 &window) {
	godot::Vector2 point = pointer_;
	if (godot::Input::get_singleton()->get_mouse_mode() != godot::Input::MOUSE_MODE_CAPTURED) {
		point = (point + way).clamp(window.position, window.get_end());
	}
	move(point, way);
}

void InputSender::mouse_button(int button, bool is_down) {
	int &count = buttons_[button];
	if (!changes(count, is_down)) {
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
		mask |= count > 0 ? MASKS[button] : 0;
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
