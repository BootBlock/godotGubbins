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
	const auto point = [&](const char *name, InputCommand::Kind kind) -> bool {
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
	text("press", InputCommand::Kind::ACTION);
	text("key", InputCommand::Kind::KEY);
	text("text", InputCommand::Kind::TEXT);
	text("click", InputCommand::Kind::CLICK);
	if (!point("click", InputCommand::Kind::CLICK) || !point("move", InputCommand::Kind::MOVE)) {
		return "`click` takes the path of a node or a point [x, y], and `move` a way [x, y].";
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
	command.plan.steps = std::clamp(wait.value_or(entry.number("steps").value_or(1)), std::int64_t{ 1 }, MOST_ENTRY_STEPS);
	command.plan.with_last = entry.flag("with").value_or(false);
	if (command.kind == InputCommand::Kind::CLICK) {
		const auto *const button = std::find(std::begin(MOUSE_BUTTONS), std::end(MOUSE_BUTTONS), entry.text("button").value_or(MOUSE_BUTTONS[0]));
		if (button == std::end(MOUSE_BUTTONS)) {
			return "`button` takes left, right and middle.";
		}
		command.button = static_cast<int>(std::distance(std::begin(MOUSE_BUTTONS), button));
		command.label = (command.button == 0 ? "" : std::string(*button) + " ") + command.label;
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
