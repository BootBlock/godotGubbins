#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include <godot_cpp/classes/global_constants.hpp>
#include <godot_cpp/variant/vector2.hpp>

#include "modules/remote/logic/input_plan.h"
#include "modules/remote/logic/json.h"

namespace gubbins::remote {

/// One entry of the call `input`.
struct InputCommand {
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

/// Reads one entry of the call. Answers the fault, or empty.
std::string read_command(const JsonObject &entry, InputCommand &command);

} // namespace gubbins::remote
