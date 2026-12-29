#include "modules/remote/input_call.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <utility>

#include <godot_cpp/classes/control.hpp>
#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/input.hpp>
#include <godot_cpp/classes/input_map.hpp>
#include <godot_cpp/classes/line_edit.hpp>
#include <godot_cpp/classes/text_edit.hpp>
#include <godot_cpp/classes/window.hpp>
#include <godot_cpp/variant/typed_array.hpp>

#include "core/text.h"
#include "modules/remote/headless_view.h"
#include "modules/remote/input_command.h"
#include "modules/remote/input_sender.h"
#include "modules/remote/input_target.h"
#include "modules/remote/logic/input_plan.h"
#include "modules/remote/logic/recorded_run.h"
#include "modules/remote/node_access.h"
#include "modules/remote/time_control.h"
#include "modules/remote/value_text.h"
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

/// Sends the inputs of one call, step by step.
class InputRun : public StepDriver {
public:
	InputRun(std::vector<InputCommand> commands, std::shared_ptr<Report> report) :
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
				release(commands_[index]);
				tell_record(commands_[index], Moment::UP);
			}
		}
		InputSender::settle();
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
		if (command.point.has_value()) {
			const godot::Vector2 point = is_move ? *command.point / static_cast<real_t>(command.plan.steps) : *command.point;
			add(point.x);
			add(point.y);
		}
		note_input(input_number(all));
	}
	static std::int64_t process_frame() { return static_cast<std::int64_t>(godot::Engine::get_singleton()->get_process_frames()); }

	/// Answers false with the reason in `note` where nothing can be pressed. Else `note` says who gets it, where that is known.
	bool press(const InputCommand &command, std::string &note) {
		switch (command.kind) {
			case InputCommand::Kind::ACTION:
				sender_.action(command.what, true);
				return true;
			case InputCommand::Kind::KEY:
				for (const godot::Key key : command.keys) {
					sender_.key(key, true);
				}
				return true;
			case InputCommand::Kind::CLICK:
				return click(command, note);
			case InputCommand::Kind::TEXT:
				return type(command, note);
			case InputCommand::Kind::MOVE:
			case InputCommand::Kind::WAIT:
				return true;
		}
		return false;
	}

	void release(const InputCommand &command) {
		if (command.kind == InputCommand::Kind::ACTION) {
			sender_.action(command.what, false);
		} else if (command.kind == InputCommand::Kind::CLICK) {
			sender_.mouse_button(command.button, false);
		} else if (command.kind == InputCommand::Kind::KEY) {
			std::for_each(command.keys.rbegin(), command.keys.rend(), [this](godot::Key key) { sender_.key(key, false); });
		}
	}

	bool click(const InputCommand &command, std::string &note) {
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
			if (target != nullptr && !sender_.is_control_known()) {
				note = "another window of the game is open, and then the engine does not look for a control under this mouse. Close that window first";
				return false;
			}
			if (hovered == nullptr || (hovered != target && !target->is_ancestor_of(hovered))) {
				note = target == nullptr ? "it left the game as the mouse came"
						: under.empty() ? "the mouse does not reach it at " + point_text(in_view)
										: "at " + point_text(in_view) + " the mouse reaches " + under;
				return false;
			}
		}
		note = !sender_.is_control_known() ? "at " + point_text(in_view) + ". Another window of the game is open, so nobody knows which control is there, and a button does not react"
				: "at " + point_text(in_view) + ", on " + (under.empty() ? std::string("no control, so the click goes on to the game's world") : under);
		sender_.mouse_button(command.button, true);
		return true;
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

	void turn_mouse(const InputCommand &command) {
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
		std::vector<int> buttons;
		for (const std::string &entry : entries_) {
			const JsonDocument document = read_json(entry);
			InputCommand command;
			std::string fault = read_command(JsonObject(yyjson_doc_get_root(document.get())), command);
			if (fault.empty() && command.kind == InputCommand::Kind::ACTION) {
				fault = fault_of_action(command.what);
			}
			if (!command.plan.with_last) {
				buttons.clear();
			}
			if (fault.empty() && command.kind == InputCommand::Kind::CLICK) {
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
