#include "modules/remote/input_command.h"

#include <algorithm>
#include <cstdint>
#include <iterator>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <godot_cpp/classes/os.hpp>

#include "core/text.h"
#include "modules/remote/input_sender.h"
#include "modules/remote/input_target.h"

namespace gubbins::remote {

namespace {

constexpr std::int64_t MOST_ENTRY_STEPS = 600;
constexpr std::int64_t DRAG_STEPS = 10;
constexpr std::int64_t LEAST_DRAG_STEPS = 2;
constexpr std::int32_t MOST_CHARACTERS = 200;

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

/// Reads two numbers. Answers false where `name` is something else.
bool read_pair(const JsonObject &entry, const char *name, godot::Vector2 &pair) {
	const std::vector<double> parts = entry.reals(name);
	if (parts.size() != 2) {
		return false;
	}
	pair = godot::Vector2(static_cast<real_t>(parts[0]), static_cast<real_t>(parts[1]));
	return true;
}

/// Reads a path or a point. Answers false where `name` is something else.
bool read_place(const JsonObject &entry, const char *name, InputPlace &place) {
	if (const auto path = entry.text(name)) {
		place.path = *path;
		return true;
	}
	return read_pair(entry, name, place.point.emplace());
}

std::string place_label(const InputPlace &place) {
	return place.point.has_value() ? point_text(*place.point) : place.path;
}

} // namespace

std::string read_command(const JsonObject &entry, InputCommand &command) {
	int kinds = 0;
	const auto text = [&](const char *name, InputCommand::Kind kind) {
		if (const auto value = entry.text(name)) {
			++kinds;
			command.kind = kind;
			command.what = *value;
			command.label = std::string(name) + " " + command.what;
		}
	};
	text("press", InputCommand::Kind::ACTION);
	text("key", InputCommand::Kind::KEY);
	text("text", InputCommand::Kind::TEXT);
	const char *const place_fault = "`click` and `to` take the path of a node or a point [x, y].";
	if (entry.has("click")) {
		++kinds;
		command.kind = InputCommand::Kind::CLICK;
		if (!read_place(entry, "click", command.place)) {
			return place_fault;
		}
		command.label = "click " + place_label(command.place);
	}
	if (entry.has("move")) {
		++kinds;
		command.kind = InputCommand::Kind::MOVE;
		if (!read_pair(entry, "move", command.way)) {
			return "`move` takes a way [x, y].";
		}
		command.label = "move " + point_text(command.way);
	}
	const std::optional<std::int64_t> wait = entry.number("wait");
	if (wait.has_value()) {
		++kinds;
		command.kind = InputCommand::Kind::WAIT;
		command.label = "wait " + std::to_string(*wait);
		command.plan.is_wait = true;
	}
	if (kinds != 1) {
		return "Each entry of `do` needs one of `press`, `key`, `click`, `text`, `move` and `wait`.";
	}
	if (wait.has_value() && entry.has("steps")) {
		return "`wait` is itself the number of steps. Leave out `steps`.";
	}
	if (entry.has("to")) {
		if (command.kind != InputCommand::Kind::CLICK) {
			return "`to` is the end of a drag, and goes with `click`.";
		}
		if (!read_place(entry, "to", command.to.emplace())) {
			return place_fault;
		}
		command.label += " to " + place_label(*command.to);
	}
	command.plan.steps = std::clamp(wait.value_or(entry.number("steps").value_or(command.to.has_value() ? DRAG_STEPS : 1)), std::int64_t{ 1 }, MOST_ENTRY_STEPS);
	if (command.to.has_value()) {
		// The engine begins a drag with one movement, and looks for its end with the next. The press takes a step too.
		command.plan.steps = std::max(command.plan.steps, LEAST_DRAG_STEPS) + 1;
	}
	command.plan.with_last = entry.flag("with").value_or(false);
	if (command.kind == InputCommand::Kind::CLICK) {
		const auto *const button = std::find(std::begin(BUTTONS), std::end(BUTTONS), entry.text("button").value_or(BUTTONS[0]));
		if (button == std::end(BUTTONS)) {
			return "`button` takes left, right, middle, touch and touch2.";
		}
		command.button = static_cast<int>(std::distance(std::begin(BUTTONS), button));
		if (is_finger(command.button)) {
			command.label.replace(0, std::string("click").size(), *button);
		} else if (command.button != 0) {
			command.label = std::string(*button) + " " + command.label;
		}
		command.plan.inputs.push_back(std::string("mouse ") + *button);
	} else if (command.kind == InputCommand::Kind::KEY) {
		command.keys = keys_of(command.what);
		if (command.keys.empty()) {
			return "There is no key " + command.what + ". Use Godot's names, such as Escape, Enter, Space, Left, F1, A or 1, and Ctrl+S for keys together.";
		}
		std::transform(command.keys.begin(), command.keys.end(), std::back_inserter(command.plan.inputs), [](godot::Key key) { return "key " + std::to_string(static_cast<std::int64_t>(key)); });
	} else if (command.kind == InputCommand::Kind::TEXT) {
		const std::int64_t length = string_of(command.what).length();
		if (length == 0 || length > MOST_CHARACTERS) {
			return "`text` takes 1 to " + std::to_string(MOST_CHARACTERS) + " characters.";
		}
		// The text may be private, and the agent knows it.
		command.label = "text of " + std::to_string(length) + (length == 1 ? " character" : " characters");
	} else if (command.kind == InputCommand::Kind::ACTION) {
		command.plan.inputs.push_back("action " + command.what);
	}
	return {};
}

} // namespace gubbins::remote
