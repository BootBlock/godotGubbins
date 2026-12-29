#include "modules/remote/input_call.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <utility>

#include <godot_cpp/classes/base_button.hpp>
#include <godot_cpp/classes/button.hpp>
#include <godot_cpp/classes/control.hpp>
#include <godot_cpp/classes/display_server.hpp>
#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/input.hpp>
#include <godot_cpp/classes/input_event_action.hpp>
#include <godot_cpp/classes/input_event_key.hpp>
#include <godot_cpp/classes/input_event_mouse_button.hpp>
#include <godot_cpp/classes/input_event_mouse_motion.hpp>
#include <godot_cpp/classes/input_map.hpp>
#include <godot_cpp/classes/line_edit.hpp>
#include <godot_cpp/classes/os.hpp>
#include <godot_cpp/classes/scene_tree.hpp>
#include <godot_cpp/classes/sub_viewport.hpp>
#include <godot_cpp/classes/sub_viewport_container.hpp>
#include <godot_cpp/classes/text_edit.hpp>
#include <godot_cpp/classes/window.hpp>
#include <godot_cpp/variant/typed_array.hpp>

#include "core/running_tree.h"
#include "core/text.h"
#include "modules/remote/headless_view.h"
#include "modules/remote/logic/input_plan.h"
#include "modules/remote/logic/recorded_run.h"
#include "modules/remote/node_access.h"
#include "modules/remote/time_control.h"
#include "modules/remote/value_text.h"
#include "modules/remote/watch_calls.h"

namespace gubbins::remote {

namespace {

constexpr std::size_t MOST_ENTRIES = 32;
constexpr std::int64_t MOST_ENTRY_STEPS = 600;
/// Half a minute at 60 steps a second, so that a call ends before its client gives up.
constexpr std::int64_t MOST_STEPS = 1'800;
constexpr std::int32_t MOST_CHARACTERS = 200;
constexpr std::size_t MOST_NAMED_ACTIONS = 5;
/// The runs whose reports are kept: a caller reads the last one soon after its end.
constexpr std::size_t MOST_REPORTS = 4;

constexpr const char *MOUSE_BUTTONS[] = { "left", "right", "middle" };

/// One entry of the call.
struct Command {
	enum class Kind : std::uint8_t { ACTION, KEY, CLICK, TEXT, MOVE, WAIT };
	Kind kind = Kind::ACTION;
	/// What the call says of it, for the answer.
	std::string label;
	/// The action, the path of the node to click, or the text.
	std::string what;
	/// The keys of a chord, in the order in which they go down.
	std::vector<godot::Key> keys;
	/// The point to click in the view, or the whole way of the mouse. A click without one is on the node `what`.
	std::optional<godot::Vector2> point;
	/// In `MOUSE_BUTTONS`.
	int button = 0;
	InputPlan::Entry plan;
};

/// What a run tells while it goes on. Its main thread writes, and the link's worker reads.
struct Report {
	struct Line {
		std::string label;
		InputPlan::Progress progress;
		/// More about it, such as the control under the mouse. Strings of the game are marked.
		std::string note;
		bool needs_captured_mouse = false;
		bool is_wait = false;
	};
	std::int64_t number = 0;
	std::mutex mutex;
	std::vector<Line> lines;
	std::int64_t steps = 0;
	std::int64_t first_frame = 0;
	std::int64_t last_frame = 0;
	bool is_over = false;
	bool has_window = true;
};

std::mutex reports_mutex;
std::vector<std::shared_ptr<Report>> reports;
std::int64_t last_number = 0;

std::shared_ptr<Report> new_report(const std::vector<Command> &commands) {
	auto report = std::make_shared<Report>();
	for (const Command &command : commands) {
		report->lines.push_back({ command.label, {}, {}, false, command.plan.is_wait });
	}
	report->has_window = !HeadlessView::size().has_value();
	const std::lock_guard lock(reports_mutex);
	report->number = ++last_number;
	if (reports.size() == MOST_REPORTS) {
		reports.erase(reports.begin());
	}
	reports.push_back(report);
	return report;
}

std::string joined(const std::vector<std::string> &names) {
	std::string text;
	for (const std::string &name : names) {
		text += (text.empty() ? "" : ", ") + name;
	}
	return text;
}

std::string point_text(const godot::Vector2 &point) {
	return std::to_string(static_cast<std::int64_t>(point.x)) + ", " + std::to_string(static_cast<std::int64_t>(point.y));
}

/// A control for the answer, with what it cannot do now.
std::string control_text(const godot::Control &control) {
	std::string text = utf8_of(control.get_class());
	if (const auto *button = godot::Object::cast_to<godot::Button>(&control); button != nullptr && !button->get_text().is_empty()) {
		text += " " + value_text(button->get_text());
	}
	text += ", " + path_text(control);
	const auto *button = godot::Object::cast_to<godot::BaseButton>(&control);
	if (button != nullptr && button->is_disabled()) {
		text += ". It is disabled";
	}
	if (!control.can_process()) {
		text += ". It does not run now, because of a pause or its process mode, so it does not react";
	}
	return text;
}

/// Sends events to the game as its window would, and knows what is down. The real mouse and keyboard take no part.
class Sender {
public:
	void action(const std::string &name, bool is_down) {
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

	void key(godot::Key code, bool is_down) {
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

	void type(char32_t sign) {
		const godot::Key code = sign == '\n' ? godot::KEY_ENTER : sign == '\t' ? godot::KEY_TAB : godot::KEY_NONE;
		for (const bool is_down : { true, false }) {
			send_key(code, code == godot::KEY_NONE ? sign : 0, is_down);
		}
	}

	/// Moves the mouse of the game to `point` of its window. `relative` is the way in the window.
	void move(const godot::Vector2 &point, const godot::Vector2 &relative) {
		godot::Ref<godot::InputEventMouseMotion> event;
		event.instantiate();
		place(*event.ptr(), point);
		event->set_relative(relative);
		event->set_screen_relative(relative);
		send(event);
	}
	/// Moves the mouse as a person does who pushes it: the pointer stops at the edge of the window, or stands still while the game holds it.
	void push(const godot::Vector2 &way, const godot::Rect2 &window) {
		godot::Vector2 point = pointer_;
		if (godot::Input::get_singleton()->get_mouse_mode() != godot::Input::MOUSE_MODE_CAPTURED) {
			point = (point + way).clamp(window.position, window.get_end());
		}
		move(point, way);
	}
	const godot::Vector2 &pointer() const { return pointer_; }

	void mouse_button(int button, bool is_down) {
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

private:
	/// Counts who holds an input. Answers whether the input itself changes: two entries may share Shift.
	static bool changes(int &count, bool is_down) {
		if (is_down) {
			return ++count == 1;
		}
		return --count == 0;
	}
	bool holds(godot::Key code) const {
		const auto held = keys_.find(static_cast<std::int64_t>(code));
		return held != keys_.end() && held->second > 0;
	}
	void add_modifiers(godot::InputEventWithModifiers &event) const {
		event.set_ctrl_pressed(holds(godot::KEY_CTRL));
		event.set_shift_pressed(holds(godot::KEY_SHIFT));
		event.set_alt_pressed(holds(godot::KEY_ALT));
		event.set_meta_pressed(holds(godot::KEY_META));
	}
	void send_key(godot::Key code, char32_t sign, bool is_down) {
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
	void place(godot::InputEventMouse &event, const godot::Vector2 &point) {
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
	/// At once, so that the next event of the same step finds what this one did.
	static void send(const godot::Ref<godot::InputEvent> &event) {
		godot::Input::get_singleton()->parse_input_event(event);
		godot::Input::get_singleton()->flush_buffered_events();
	}

	std::map<std::string, int> actions_;
	std::map<std::int64_t, int> keys_;
	std::map<int, int> buttons_;
	/// Where the mouse of the game is, in its window. The next call goes on from there.
	static godot::Vector2 pointer_;
};

godot::Vector2 Sender::pointer_;

godot::Window *main_window() {
	const godot::SceneTree *tree = running_tree();
	return tree == nullptr ? nullptr : tree->get_root();
}

/// The control of the window, or of a window that it draws inside, that gets the keys.
godot::Control *control_with_focus(godot::Window &root) {
	godot::Window *window = &root;
	for (bool has_inner = true; has_inner;) {
		has_inner = false;
		const godot::TypedArray<godot::Window> inside = window->get_embedded_subwindows();
		for (std::int64_t index = 0; index < inside.size() && !has_inner; ++index) {
			if (auto *one = godot::Object::cast_to<godot::Window>(inside[index]); one != nullptr && one->is_visible() && one->has_focus()) {
				window = one;
				has_inner = true;
			}
		}
	}
	if (godot::Control *control = window->gui_get_focus_owner()) {
		return control;
	}
	// The window does not know the focus inside a SubViewport.
	const godot::TypedArray<godot::Node> views = window->find_children("*", "SubViewport", true, false);
	for (std::int64_t index = 0; index < views.size(); ++index) {
		const auto *view = godot::Object::cast_to<godot::SubViewport>(views[index]);
		if (view != nullptr && godot::Object::cast_to<godot::SubViewportContainer>(view->get_parent()) != nullptr && view->gui_get_focus_owner() != nullptr) {
			return view->gui_get_focus_owner();
		}
	}
	return nullptr;
}

/// What the mouse is over: a control, or else the window that the game draws inside another one.
struct UnderMouse {
	const godot::Control *control = nullptr;
	const godot::Window *window = nullptr;

	std::string text() const {
		return control != nullptr ? control_text(*control) : window != nullptr ? "the window " + value_text(window->get_title()) + ", " + path_text(*window) : std::string();
	}
};

/// What is under `point` of the view, after the mouse moved there. A window or a SubViewport knows its own controls, and the one that holds it does not.
UnderMouse under_mouse(const godot::Window &root, godot::Vector2 point) {
	UnderMouse under;
	const godot::Window *window = &root;
	for (bool has_inner = true; has_inner;) {
		has_inner = false;
		const godot::TypedArray<godot::Window> inside = window->get_embedded_subwindows();
		// The last one is in front.
		for (std::int64_t index = inside.size() - 1; index >= 0 && !has_inner; --index) {
			const auto *one = godot::Object::cast_to<godot::Window>(inside[index]);
			if (one != nullptr && one->is_visible() && !one->get_flag(godot::Window::FLAG_MOUSE_PASSTHROUGH) &&
					godot::Rect2(one->get_position_with_decorations(), one->get_size_with_decorations()).has_point(point)) {
				point = one->get_final_transform().affine_inverse().xform(point - godot::Vector2(one->get_position()));
				window = under.window = one;
				has_inner = true;
			}
		}
	}
	under.control = window->gui_get_hovered_control();
	while (const auto *container = godot::Object::cast_to<godot::SubViewportContainer>(under.control)) {
		const godot::Control *inner = nullptr;
		for (std::int32_t index = 0; index < container->get_child_count() && inner == nullptr; ++index) {
			const auto *view = godot::Object::cast_to<godot::SubViewport>(container->get_child(index));
			inner = view == nullptr ? nullptr : view->gui_get_hovered_control();
		}
		if (inner == nullptr) {
			break;
		}
		under.control = inner;
	}
	return under;
}

/// Where the middle of `control` is in the main window, or the reason in `problem` why a click cannot find it.
std::optional<godot::Vector2> middle_of(const godot::Control &control, const godot::Window &root, std::string &problem) {
	if (!control.is_visible_in_tree()) {
		problem = "it is not visible";
		return std::nullopt;
	}
	const godot::Viewport *view = control.get_viewport();
	for (const godot::Viewport *outer = view; outer != &root;) {
		if (const auto *window = godot::Object::cast_to<godot::Window>(outer)) {
			if (!window->is_embedded()) {
				problem = "it is in a window of its own. Only the main window gets input";
				return std::nullopt;
			}
		} else if (godot::Object::cast_to<godot::SubViewportContainer>(outer->get_parent()) == nullptr) {
			problem = "it is in a SubViewport without a SubViewportContainer, which gets no mouse";
			return std::nullopt;
		}
		outer = outer->get_parent()->get_viewport();
	}
	return (view->get_screen_transform() * control.get_global_transform_with_canvas()).xform(control.get_size() / 2.0F);
}

/// Sends the inputs of one call, step by step.
class InputRun : public StepDriver {
public:
	InputRun(std::vector<Command> commands, std::shared_ptr<Report> report) :
			commands_(std::move(commands)), report_(std::move(report)), plan_(plan_of(commands_)) {}

	bool goes_on() override { return !plan_.is_over(process_frame()); }

	void begin_step() override {
		const InputPlan::Turn turn = plan_.begin_step(process_frame());
		for (const std::size_t index : turn.up) {
			release(commands_[index]);
			tell_record(commands_[index], Moment::UP);
		}
		std::vector<std::string> notes(commands_.size());
		for (const std::size_t index : turn.down) {
			std::string note;
			if (press(commands_[index], note)) {
				notes[index] = note;
				tell_record(commands_[index], Moment::DOWN);
				continue;
			}
			tell_record(commands_[index], Moment::REFUSED);
			// Those that began with it go up by their own steps.
			plan_.refuse(index);
			notes[index] = note;
			break;
		}
		bool is_mouse_free = false;
		for (std::size_t index = 0; index < commands_.size(); ++index) {
			// It may stay down longer than its steps, but its way is over then.
			const InputPlan::Progress &progress = plan_.progress()[index];
			if (commands_[index].kind == Command::Kind::MOVE && progress.state == InputPlan::State::DOWN && progress.ran <= commands_[index].plan.steps) {
				turn_mouse(commands_[index]);
				tell_record(commands_[index], Moment::TURNS);
				is_mouse_free = godot::Input::get_singleton()->get_mouse_mode() != godot::Input::MOUSE_MODE_CAPTURED;
			}
		}
		tell(notes, is_mouse_free);
	}

	void end(bool was_cut) override {
		if (was_cut) {
			for (const std::size_t index : plan_.cut()) {
				release(commands_[index]);
				tell_record(commands_[index], Moment::UP);
			}
		}
		const std::lock_guard lock(report_->mutex);
		tell_progress();
		report_->is_over = true;
	}

private:
	static std::vector<InputPlan::Entry> plan_of(const std::vector<Command> &commands) {
		std::vector<InputPlan::Entry> entries;
		std::transform(commands.begin(), commands.end(), std::back_inserter(entries), [](const Command &command) { return command.plan; });
		return entries;
	}
	/// A refused click may have moved the mouse, so a record keeps it too.
	enum class Moment : std::uint8_t { DOWN, UP, REFUSED, TURNS };

	/// Tells a record what the game gets now, so that two runs with other inputs are not taken for equal ones.
	static void tell_record(const Command &command, Moment moment) {
		const bool is_move = command.kind == Command::Kind::MOVE;
		// Nothing goes up at the end of a text or a move, and a move is in each of its steps.
		const bool has_nothing = is_move ? moment != Moment::TURNS : command.kind == Command::Kind::TEXT && moment == Moment::UP;
		if (command.kind == Command::Kind::WAIT || has_nothing) {
			return;
		}
		std::string all = command.what;
		const auto add = [&all](auto value) { all += '\0' + std::to_string(value); };
		add(static_cast<int>(command.kind));
		add(static_cast<int>(moment));
		add(command.button);
		for (const godot::Key key : command.keys) {
			add(static_cast<std::int64_t>(key));
		}
		if (command.point.has_value()) {
			const godot::Vector2 point = is_move ? *command.point / static_cast<real_t>(command.plan.steps) : *command.point;
			add(point.x);
			add(point.y);
		}
		note_input(input_number(all));
	}
	static std::int64_t process_frame() { return static_cast<std::int64_t>(godot::Engine::get_singleton()->get_process_frames()); }

	/// Answers false with the reason in `note` where nothing can be pressed. Else `note` says who gets it, where that is known.
	bool press(const Command &command, std::string &note) {
		switch (command.kind) {
			case Command::Kind::ACTION:
				sender_.action(command.what, true);
				return true;
			case Command::Kind::KEY:
				for (const godot::Key key : command.keys) {
					sender_.key(key, true);
				}
				return true;
			case Command::Kind::CLICK:
				return click(command, note);
			case Command::Kind::TEXT:
				return type(command, note);
			case Command::Kind::MOVE:
			case Command::Kind::WAIT:
				return true;
		}
		return false;
	}

	void release(const Command &command) {
		if (command.kind == Command::Kind::ACTION) {
			sender_.action(command.what, false);
		} else if (command.kind == Command::Kind::CLICK) {
			sender_.mouse_button(command.button, false);
		} else if (command.kind == Command::Kind::KEY) {
			std::for_each(command.keys.rbegin(), command.keys.rend(), [this](godot::Key key) { sender_.key(key, false); });
		}
	}

	bool click(const Command &command, std::string &note) {
		godot::Window *root = main_window();
		if (root == nullptr) {
			note = "the game has no scene tree";
			return false;
		}
		const godot::Rect2 view = root->get_visible_rect();
		const godot::Transform2D to_window = root->get_screen_transform();
		godot::ObjectID wanted;
		godot::Vector2 point;
		if (command.point.has_value()) {
			point = to_window.xform(*command.point);
		} else {
			Answer refusal;
			const godot::Node *node = node_at(command.what, refusal);
			const auto *control = godot::Object::cast_to<godot::Control>(node);
			if (control == nullptr) {
				// The caller ends the sentence.
				note = node == nullptr ? refusal.text.substr(0, refusal.text.size() - 1) : "it is a " + utf8_of(node->get_class()) + " and no Control. Give a point [x, y] of the view";
				return false;
			}
			const std::optional<godot::Vector2> middle = middle_of(*control, *root, note);
			if (!middle.has_value()) {
				return false;
			}
			point = *middle;
			wanted = godot::ObjectID(control->get_instance_id());
		}
		const godot::Vector2 in_view = to_window.affine_inverse().xform(point);
		if (!view.has_point(in_view)) {
			note = "the point " + point_text(in_view) + " is outside the view of " + std::to_string(static_cast<std::int64_t>(view.size.x)) + " x " + std::to_string(static_cast<std::int64_t>(view.size.y));
			return false;
		}
		sender_.move(point, point - sender_.pointer());
		// A script of the game may have run, and freed the node or taken it out of the tree.
		const auto *target = godot::Object::cast_to<godot::Control>(godot::ObjectDB::get_instance(wanted));
		target = target != nullptr && target->is_inside_tree() ? target : nullptr;
		const std::string under = under_mouse(*root, in_view).text();
		if (!command.point.has_value()) {
			godot::Control *hovered = target == nullptr ? nullptr : target->get_viewport()->gui_get_hovered_control();
			if (hovered == nullptr || (hovered != target && !target->is_ancestor_of(hovered))) {
				note = target == nullptr ? "it left the game as the mouse came"
						: under.empty() ? "the mouse does not reach it at " + point_text(in_view)
										: "at " + point_text(in_view) + " the mouse reaches " + under;
				return false;
			}
		}
		note = "at " + point_text(in_view) + ", on " + (under.empty() ? std::string("no control, so the click goes on to the game's world") : under);
		sender_.mouse_button(command.button, true);
		return true;
	}

	bool type(const Command &command, std::string &note) {
		godot::Window *root = main_window();
		const godot::Control *control = root == nullptr ? nullptr : control_with_focus(*root);
		if (control == nullptr) {
			note = "no control has the focus. Click on the field first";
			return false;
		}
		const auto *line = godot::Object::cast_to<godot::LineEdit>(control);
		const auto *text = godot::Object::cast_to<godot::TextEdit>(control);
		if ((line != nullptr && !line->is_editable()) || (text != nullptr && !text->is_editable())) {
			note = control_text(*control) + " has the focus and takes no text";
			return false;
		}
		if (line != nullptr && !line->is_editing()) {
			note = control_text(*control) + " has the focus and is not being edited. Click on it first";
			return false;
		}
		note = "into " + control_text(*control);
		const godot::String all = string_of(command.what);
		for (std::int64_t index = 0; index < all.length(); ++index) {
			sender_.type(all[index]);
		}
		return true;
	}

	void turn_mouse(const Command &command) {
		if (const godot::Window *root = main_window()) {
			const godot::Transform2D to_window = root->get_screen_transform();
			sender_.push(to_window.basis_xform(*command.point / static_cast<real_t>(command.plan.steps)), to_window.xform(root->get_visible_rect()));
		}
	}

	void tell(const std::vector<std::string> &notes, bool is_mouse_free) {
		const auto frame = static_cast<std::int64_t>(godot::Engine::get_singleton()->get_physics_frames());
		const std::lock_guard lock(report_->mutex);
		report_->first_frame = report_->steps == 0 ? frame : report_->first_frame;
		report_->last_frame = frame;
		++report_->steps;
		tell_progress();
		for (std::size_t index = 0; index < notes.size(); ++index) {
			Report::Line &line = report_->lines[index];
			line.note = notes[index].empty() ? line.note : notes[index];
			line.needs_captured_mouse = line.needs_captured_mouse || (is_mouse_free && commands_[index].kind == Command::Kind::MOVE && line.progress.state == InputPlan::State::DOWN);
		}
	}
	void tell_progress() {
		for (std::size_t index = 0; index < commands_.size(); ++index) {
			report_->lines[index].progress = plan_.progress()[index];
		}
	}

	const std::vector<Command> commands_;
	const std::shared_ptr<Report> report_;
	InputPlan plan_;
	Sender sender_;
};

/// The keys of `text`, those that are held first.
std::vector<godot::Key> keys_of(const std::string &text) {
	const std::optional<KeyChord> chord = read_chord(text);
	const godot::Key key = chord.has_value() ? godot::OS::get_singleton()->find_keycode_from_string(string_of(chord->key)) : godot::KEY_NONE;
	std::vector<godot::Key> keys;
	if (key == godot::KEY_NONE) {
		return keys;
	}
	for (const auto &[is_held, held] : { std::pair(chord->ctrl, godot::KEY_CTRL), std::pair(chord->shift, godot::KEY_SHIFT), std::pair(chord->alt, godot::KEY_ALT),
				 std::pair(chord->meta, godot::KEY_META) }) {
		if (is_held && held != key) {
			keys.push_back(held);
		}
	}
	keys.push_back(key);
	return keys;
}

/// Reads one entry of the call. Answers the fault, or empty.
std::string read_command(const JsonObject &entry, Command &command) {
	int kinds = 0;
	const auto text = [&](const char *name, Command::Kind kind) {
		if (const auto value = entry.text(name)) {
			++kinds;
			command.kind = kind;
			command.what = *value;
			command.label = std::string(name) + " " + command.what;
		}
	};
	const auto point = [&](const char *name, Command::Kind kind) -> bool {
		if (!entry.has(name) || entry.text(name).has_value()) {
			return true;
		}
		const std::vector<double> parts = entry.reals(name);
		if (parts.size() != 2) {
			return false;
		}
		++kinds;
		command.kind = kind;
		command.point = godot::Vector2(static_cast<real_t>(parts[0]), static_cast<real_t>(parts[1]));
		command.label = std::string(name) + " " + point_text(*command.point);
		return true;
	};
	text("press", Command::Kind::ACTION);
	text("key", Command::Kind::KEY);
	text("text", Command::Kind::TEXT);
	text("click", Command::Kind::CLICK);
	if (!point("click", Command::Kind::CLICK) || !point("move", Command::Kind::MOVE)) {
		return "`click` takes the path of a node or a point [x, y], and `move` a way [x, y].";
	}
	const std::optional<std::int64_t> wait = entry.number("wait");
	if (wait.has_value()) {
		++kinds;
		command.kind = Command::Kind::WAIT;
		command.label = "wait " + std::to_string(*wait);
		command.plan.is_wait = true;
	}
	if (kinds != 1) {
		return "Each entry of `do` needs one of `press`, `key`, `click`, `text`, `move` and `wait`.";
	}
	if (wait.has_value() && entry.has("steps")) {
		return "`wait` is itself the number of steps. Leave out `steps`.";
	}
	command.plan.steps = std::clamp(wait.value_or(entry.number("steps").value_or(1)), std::int64_t{ 1 }, MOST_ENTRY_STEPS);
	command.plan.with_last = entry.flag("with").value_or(false);
	if (command.kind == Command::Kind::CLICK) {
		const auto *const button = std::find(std::begin(MOUSE_BUTTONS), std::end(MOUSE_BUTTONS), entry.text("button").value_or(MOUSE_BUTTONS[0]));
		if (button == std::end(MOUSE_BUTTONS)) {
			return "`button` takes left, right and middle.";
		}
		command.button = static_cast<int>(std::distance(std::begin(MOUSE_BUTTONS), button));
		command.label = (command.button == 0 ? "" : std::string(*button) + " ") + command.label;
		command.plan.inputs.push_back(std::string("mouse ") + *button);
	} else if (command.kind == Command::Kind::KEY) {
		command.keys = keys_of(command.what);
		if (command.keys.empty()) {
			return "There is no key " + command.what + ". Use Godot's names, such as Escape, Enter, Space, Left, F1, A or 1, and Ctrl+S for keys together.";
		}
		std::transform(command.keys.begin(), command.keys.end(), std::back_inserter(command.plan.inputs), [](godot::Key key) { return "key " + std::to_string(static_cast<std::int64_t>(key)); });
	} else if (command.kind == Command::Kind::TEXT) {
		const std::int64_t length = string_of(command.what).length();
		if (length == 0 || length > MOST_CHARACTERS) {
			return "`text` takes 1 to " + std::to_string(MOST_CHARACTERS) + " characters.";
		}
		// The text may be private, and the agent knows it.
		command.label = "text of " + std::to_string(length) + (length == 1 ? " character" : " characters");
	} else if (command.kind == Command::Kind::ACTION) {
		command.plan.inputs.push_back("action " + command.what);
	}
	return {};
}

/// The actions of the game that are nearest to `name`, or empty where it has `name` itself.
std::string fault_of_action(const std::string &name) {
	godot::InputMap *map = godot::InputMap::get_singleton();
	if (map->has_action(string_of(name))) {
		return {};
	}
	std::vector<std::string> names;
	const godot::TypedArray<godot::StringName> actions = map->get_actions();
	for (std::int64_t index = 0; index < actions.size(); ++index) {
		names.push_back(utf8_of(godot::String(actions[index])));
	}
	return "The input map has no action " + name + ". The nearest are " + joined(nearest_names(name, std::move(names), MOST_NAMED_ACTIONS)) + ".";
}

/// Begins the inputs of a call.
class InputWork : public Work {
public:
	explicit InputWork(std::vector<std::string> entries) : entries_(std::move(entries)) {}

	Progress step() override {
		std::vector<Command> commands;
		std::int64_t steps = 0;
		// Of the entries that go together, the longest one counts.
		std::int64_t together = 0;
		std::vector<int> buttons;
		for (const std::string &entry : entries_) {
			const JsonDocument document = read_json(entry);
			Command command;
			std::string fault = read_command(JsonObject(yyjson_doc_get_root(document.get())), command);
			if (fault.empty() && command.kind == Command::Kind::ACTION) {
				fault = fault_of_action(command.what);
			}
			if (!command.plan.with_last) {
				buttons.clear();
			}
			if (fault.empty() && command.kind == Command::Kind::CLICK) {
				// The game has one mouse, so the second press would go to nobody.
				fault = std::find(buttons.begin(), buttons.end(), command.button) == buttons.end() ? std::string() : "Two clicks with one button cannot begin together. Leave out `with`.";
				buttons.push_back(command.button);
			}
			if (!fault.empty()) {
				refusal_ = Answer::refusal(code::BAD_VALUE, fault + " Nothing was sent.");
				return Progress::DONE;
			}
			const std::int64_t longer = command.plan.with_last ? std::max(together, command.plan.steps) : command.plan.steps;
			steps += longer - (command.plan.with_last ? together : 0);
			together = longer;
			commands.push_back(std::move(command));
		}
		if (steps > MOST_STEPS) {
			refusal_ = Answer::refusal(code::BAD_VALUE, "One call takes at most " + std::to_string(MOST_STEPS) + " steps together, and these are " + std::to_string(steps) + ". Nothing was sent.");
		} else if (TimeControl::is_stepping()) {
			refusal_ = Answer::refusal(code::BUSY, "Another step or input is under way. Wait for its end. Nothing was sent.");
		} else if (TimeControl::paused_by() == PausedBy::NOBODY) {
			refusal_ = Answer::refusal(code::BAD_VALUE, "The game is not paused. Use `session` pause first. Nothing was sent.");
		} else {
			const std::shared_ptr<Report> report = new_report(commands);
			number_ = report->number;
			TimeControl::start_steps(std::make_unique<InputRun>(std::move(commands), report));
		}
		return Progress::DONE;
	}
	Answer answer() override {
		return refusal_.code.empty() ? Answer{ {}, {}, { { "run", number_ } }, {} } : std::move(refusal_);
	}

private:
	/// The JSON of each entry.
	const std::vector<std::string> entries_;
	std::int64_t number_ = 0;
	Answer refusal_;
};

std::string line_text(const Report::Line &line, bool is_over, bool has_window) {
	const InputPlan::Progress &progress = line.progress;
	const std::string steps = std::to_string(progress.ran) + (progress.ran == 1 ? " step" : " steps");
	std::string text = "\n" + line.label + ": ";
	if (line.is_wait) {
		switch (progress.state) {
			case InputPlan::State::WAITS:
			case InputPlan::State::REFUSED:
				return text + (is_over ? "NOT BEGUN." : "not begun yet.");
			case InputPlan::State::DOWN:
				return text + steps + " so far.";
			case InputPlan::State::UP:
				return text + "waited " + steps + ".";
			case InputPlan::State::CUT:
				return text + "CUT after " + steps + ".";
		}
	}
	switch (progress.state) {
		case InputPlan::State::WAITS:
			return text + (is_over ? "NOT SENT." : "not sent yet.");
		case InputPlan::State::REFUSED:
			return text + "NOT SENT, " + line.note + ".";
		case InputPlan::State::DOWN:
			text += "sent, down for " + steps + " so far";
			break;
		case InputPlan::State::UP:
			text += "sent, down for " + steps;
			break;
		case InputPlan::State::CUT:
			text += "sent, CUT after " + steps + " and up again";
			break;
	}
	text += (line.note.empty() ? "" : ", " + line.note) + ".";
	if (line.needs_captured_mouse) {
		text += has_window ? " The game has not captured the mouse. If it turns its camera only then, the camera did not turn."
						   : " A game without a window cannot capture the mouse. If it turns its camera only then, the camera did not turn.";
	}
	return text;
}

Answer read_report(const JsonObject &arguments) {
	std::shared_ptr<Report> report;
	{
		const std::lock_guard lock(reports_mutex);
		const auto found = std::find_if(reports.begin(), reports.end(), [&](const auto &one) { return one->number == arguments.number("run"); });
		report = found == reports.end() ? nullptr : *found;
	}
	if (report == nullptr) {
		return Answer::refusal(code::NOT_FOUND, "The game no longer has this input.");
	}
	const std::lock_guard lock(report->mutex);
	const auto sent = std::count_if(report->lines.begin(), report->lines.end(), [](const Report::Line &line) {
		return !line.is_wait && line.progress.state != InputPlan::State::WAITS && line.progress.state != InputPlan::State::REFUSED;
	});
	const auto inputs = std::count_if(report->lines.begin(), report->lines.end(), [](const Report::Line &line) { return !line.is_wait; });
	Answer answer;
	answer.fields = { { "is_over", report->is_over }, { "inputs", static_cast<std::int64_t>(inputs) }, { "sent", static_cast<std::int64_t>(sent) }, { "steps", report->steps }, { "first_frame", report->first_frame },
		{ "last_frame", report->last_frame } };
	for (const Report::Line &line : report->lines) {
		answer.long_text.add(line_text(line, report->is_over, report->has_window));
	}
	return answer;
}

} // namespace

void add_input_calls(std::vector<Call> &calls) {
	calls.push_back({ "input", nullptr, [](const JsonObject &arguments, Answer &refusal) -> std::unique_ptr<Work> {
						 // The work outlives the message, so it takes the text of each entry.
						 std::vector<std::string> entries = arguments.json_texts("do");
						 if (entries.empty() || entries.size() > MOST_ENTRIES) {
							 refusal = Answer::refusal(code::BAD_VALUE, "`do` takes 1 to " + std::to_string(MOST_ENTRIES) + " entries.");
							 return nullptr;
						 }
						 return std::make_unique<InputWork>(std::move(entries));
					 },
			true });
	calls.push_back({ "input_read", &read_report, nullptr });
}

} // namespace gubbins::remote
