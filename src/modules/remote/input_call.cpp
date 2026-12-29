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
#include <vector>

#include <godot_cpp/classes/control.hpp>
#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/input.hpp>
#include <godot_cpp/classes/input_event_key.hpp>
#include <godot_cpp/classes/input_map.hpp>
#include <godot_cpp/classes/line_edit.hpp>
#include <godot_cpp/classes/os.hpp>
#include <godot_cpp/classes/text_edit.hpp>
#include <godot_cpp/classes/window.hpp>
#include <godot_cpp/variant/typed_array.hpp>

#include "core/text.h"
#include "modules/remote/headless_view.h"
#include "modules/remote/input_click.h"
#include "modules/remote/input_command.h"
#include "modules/remote/input_drag.h"
#include "modules/remote/input_sender.h"
#include "modules/remote/input_target.h"
#include "modules/remote/logic/input_plan.h"
#include "modules/remote/logic/recorded_run.h"
#include "modules/remote/node_access.h"
#include "modules/remote/time_control.h"
#include "modules/remote/watch_calls.h"

namespace gubbins::remote {

namespace {

constexpr std::size_t MOST_ENTRIES = 32;
/// Half a minute at 60 steps a second, so that a call ends before its client gives up.
constexpr std::int64_t MOST_STEPS = 1'800;
constexpr std::size_t MOST_NAMED_ACTIONS = 5;
/// The runs whose reports are kept: a caller reads the last one soon after its end.
constexpr std::size_t MOST_REPORTS = 4;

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

std::shared_ptr<Report> new_report(const std::vector<InputCommand> &commands) {
	auto report = std::make_shared<Report>();
	for (const InputCommand &command : commands) {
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

/// What a caller must know of a gamepad that is none, or empty where `is_told`.
std::string pad_note(bool is_told) {
	if (is_told) {
		return {};
	}
	return godot::Input::get_singleton()->get_connected_joypads().has(0) ? "and a real gamepad is connected too, so what a person does with it mixes in"
																		 : "but the game finds no connected gamepad if it asks for one";
}

/// The keys of `action`, any of which code that reads keys itself may ask for, or empty where the action has none.
std::string key_note(const std::string &action) {
	std::vector<std::string> keys;
	const godot::TypedArray<godot::InputEvent> events = godot::InputMap::get_singleton()->action_get_events(string_of(action));
	for (std::int64_t index = 0; index < events.size(); ++index) {
		const auto *key = godot::Object::cast_to<godot::InputEventKey>(static_cast<godot::Object *>(events[index]));
		if (key == nullptr) {
			continue;
		}
		const godot::Key code = key->get_keycode() != godot::KEY_NONE ? key->get_keycode_with_modifiers() : key->get_physical_keycode_with_modifiers();
		std::string name = utf8_of(godot::OS::get_singleton()->get_keycode_string(code));
		if (std::find(keys.begin(), keys.end(), name) == keys.end()) {
			keys.push_back(std::move(name));
		}
	}
	if (keys.empty()) {
		return {};
	}
	std::string text = "as an action. Code that reads the key itself gets it only from `key` " + keys.front();
	for (std::size_t index = 1; index < keys.size(); ++index) {
		text += (index + 1 == keys.size() ? " or " : ", ") + keys[index];
	}
	return text;
}

/// Sends the inputs of one call, step by step.
class InputRun : public StepDriver {
public:
	InputRun(std::vector<InputCommand> commands, std::shared_ptr<Report> report) :
			commands_(std::move(commands)), report_(std::move(report)), plan_(plan_of(commands_)) {}

	bool goes_on() override { return !plan_.is_over(process_frame()); }

	void begin_step() override {
		const InputPlan::Turn turn = plan_.begin_step(process_frame());
		std::vector<std::string> notes(commands_.size());
		for (const std::size_t index : turn.up) {
			notes[index] = release(index);
			tell_record(commands_[index], Moment::UP);
		}
		for (const std::size_t index : turn.down) {
			std::string note;
			if (press(index, note)) {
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
			if (commands_[index].to.has_value() && progress.state == InputPlan::State::DOWN && progress.ran > 1) {
				drags_[index].move(sender_, commands_[index], progress.ran);
				tell_record(commands_[index], Moment::TURNS);
			}
			if (commands_[index].kind == InputCommand::Kind::MOVE && progress.state == InputPlan::State::DOWN && progress.ran <= commands_[index].plan.steps) {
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
				if (commands_[index].kind == InputCommand::Kind::CLICK) {
					sender_.cancel(commands_[index].button);
				} else {
					release(index);
				}
				tell_record(commands_[index], Moment::UP);
			}
		}
		const std::lock_guard lock(report_->mutex);
		tell_progress();
		report_->is_over = true;
	}

private:
	static std::vector<InputPlan::Entry> plan_of(const std::vector<InputCommand> &commands) {
		std::vector<InputPlan::Entry> entries;
		std::transform(commands.begin(), commands.end(), std::back_inserter(entries), [](const InputCommand &command) { return command.plan; });
		return entries;
	}
	/// A refused click may have moved the mouse, so a record keeps it too.
	enum class Moment : std::uint8_t { DOWN, UP, REFUSED, TURNS };

	/// Tells a record what the game gets now, so that two runs with other inputs are not taken for equal ones.
	static void tell_record(const InputCommand &command, Moment moment) {
		const bool is_move = command.kind == InputCommand::Kind::MOVE;
		// Nothing goes up at the end of a text or a move, and a move is in each of its steps.
		const bool has_nothing = is_move ? moment != Moment::TURNS : command.kind == InputCommand::Kind::TEXT && moment == Moment::UP;
		if (command.kind == InputCommand::Kind::WAIT || has_nothing) {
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
		const auto add_place = [&](const InputPlace &place) {
			all += '\0' + place.path;
			if (place.point.has_value()) {
				add(place.point->x);
				add(place.point->y);
			}
		};
		if (is_move) {
			add_place({ command.way / static_cast<real_t>(command.plan.steps), {} });
		} else if (command.kind == InputCommand::Kind::CLICK) {
			add_place(command.place);
		}
		if (command.kind == InputCommand::Kind::PAD) {
			add(static_cast<int>(command.pad.kind));
			add(command.pad.number);
			add_place({ command.way, {} });
		}
		if (command.to.has_value()) {
			add_place(*command.to);
			add(command.plan.steps);
		}
		note_input(input_number(all));
	}
	static std::int64_t process_frame() { return static_cast<std::int64_t>(godot::Engine::get_singleton()->get_process_frames()); }

	/// Answers false with the reason in `note` where nothing can be pressed. Else `note` says who gets it, where that is known.
	bool press(std::size_t index, std::string &note) {
		const InputCommand &command = commands_[index];
		switch (command.kind) {
			case InputCommand::Kind::ACTION:
				sender_.action(command.what, true);
				note = is_key_told_ ? std::string() : key_note(command.what);
				is_key_told_ = is_key_told_ || !note.empty();
				return true;
			case InputCommand::Kind::KEY:
				for (const godot::Key key : command.keys) {
					sender_.key(key, true);
				}
				return true;
			case InputCommand::Kind::CLICK:
				return command.to.has_value() ? drags_[index].begin(sender_, command, note) : click(sender_, command, note);
			case InputCommand::Kind::TEXT:
				return type(command, note);
			case InputCommand::Kind::PAD:
				sender_.pad(command.pad, command.way, true);
				note = pad_note(is_pad_told_);
				is_pad_told_ = true;
				return true;
			case InputCommand::Kind::MOVE:
			case InputCommand::Kind::WAIT:
				return true;
		}
		return false;
	}

	/// Answers what more there is to say of it now, or empty.
	std::string release(std::size_t index) {
		const InputCommand &command = commands_[index];
		if (command.to.has_value()) {
			return drags_[index].end(sender_, command);
		}
		if (command.kind == InputCommand::Kind::ACTION) {
			sender_.action(command.what, false);
		} else if (command.kind == InputCommand::Kind::PAD) {
			sender_.pad(command.pad, command.way, false);
		} else if (command.kind == InputCommand::Kind::CLICK) {
			sender_.press(command.button, false);
		} else if (command.kind == InputCommand::Kind::KEY) {
			std::for_each(command.keys.rbegin(), command.keys.rend(), [this](godot::Key key) { sender_.key(key, false); });
		}
		return {};
	}

	bool type(const InputCommand &command, std::string &note) {
		godot::Window *root = main_window();
		const godot::Control *control = root == nullptr ? nullptr : control_with_focus(*root);
		if (control == nullptr) {
			note = "no control has the focus. Click on the field first";
			return false;
		}
		const auto *line = godot::Object::cast_to<godot::LineEdit>(control);
		const auto *text = godot::Object::cast_to<godot::TextEdit>(control);
		if ((line != nullptr && !line->is_editable()) || (text != nullptr && !text->is_editable())) {
			note = node_text(*control) + " has the focus and takes no text";
			return false;
		}
		if (line != nullptr && !line->is_editing()) {
			note = node_text(*control) + " has the focus and is not being edited. Click on it first";
			return false;
		}
		note = "into " + node_text(*control);
		const godot::String all = string_of(command.what);
		for (std::int64_t index = 0; index < all.length(); ++index) {
			sender_.type(all[index]);
		}
		return true;
	}

	void turn_mouse(const InputCommand &command) {
		if (const godot::Window *root = main_window()) {
			const godot::Transform2D to_window = root->get_screen_transform();
			sender_.push(to_window.basis_xform(command.way / static_cast<real_t>(command.plan.steps)), to_window.xform(root->get_visible_rect()));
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
			line.needs_captured_mouse = line.needs_captured_mouse || (is_mouse_free && commands_[index].kind == InputCommand::Kind::MOVE && line.progress.state == InputPlan::State::DOWN);
		}
	}
	void tell_progress() {
		for (std::size_t index = 0; index < commands_.size(); ++index) {
			report_->lines[index].progress = plan_.progress()[index];
		}
	}

	const std::vector<InputCommand> commands_;
	const std::shared_ptr<Report> report_;
	InputPlan plan_;
	InputSender sender_;
	/// Those of the entries that have one, by their index.
	std::map<std::size_t, InputDrag> drags_;
	bool is_pad_told_ = false;
	bool is_key_told_ = false;
};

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
		std::vector<InputCommand> commands;
		std::int64_t steps = 0;
		// Of the entries that go together, the longest one counts.
		std::int64_t together = 0;
		std::vector<std::string> parts;
		// Whether those that go together have a drag, and anything that moves the mouse.
		bool has_drag = false;
		bool has_way = false;
		for (const std::string &entry : entries_) {
			const JsonDocument document = read_json(entry);
			InputCommand command;
			std::string fault = read_command(JsonObject(yyjson_doc_get_root(document.get())), command);
			if (fault.empty() && command.kind == InputCommand::Kind::ACTION) {
				fault = fault_of_action(command.what);
			}
			if (!command.plan.with_last) {
				parts.clear();
				has_drag = has_way = false;
			}
			has_drag = has_drag || command.to.has_value();
			// The engine makes the mouse of the first finger.
			const bool moves_mouse = command.kind == InputCommand::Kind::MOVE || (command.kind == InputCommand::Kind::CLICK && command.button <= FIRST_FINGER);
			if (fault.empty() && has_drag && has_way && moves_mouse) {
				fault = "A drag moves the mouse or the finger in each step, so only `touch2` can go together with it. Leave out `with`.";
			}
			has_way = has_way || moves_mouse;
			if (fault.empty() && (command.kind == InputCommand::Kind::CLICK || command.kind == InputCommand::Kind::PAD)) {
				// The game has one of each, so the second press would go to nobody, or replace the first.
				const std::string &part = command.plan.inputs.front();
				if (std::find(parts.begin(), parts.end(), part) != parts.end()) {
					fault = command.kind == InputCommand::Kind::CLICK ? "Two clicks with one button cannot begin together. Leave out `with`." : "Two entries for one part of the gamepad cannot begin together. Leave out `with`.";
				}
				parts.push_back(part);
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
	answer.fields = { { "is_over", report->is_over }, { "inputs", static_cast<std::int64_t>(inputs) }, { "sent", static_cast<std::int64_t>(sent) }, { "waits", static_cast<std::int64_t>(report->lines.size()) - static_cast<std::int64_t>(inputs) }, { "steps", report->steps }, { "first_frame", report->first_frame },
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
