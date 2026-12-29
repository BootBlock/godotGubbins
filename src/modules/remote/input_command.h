#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include <godot_cpp/classes/global_constants.hpp>
#include <godot_cpp/variant/vector2.hpp>

#include "modules/remote/input_aim.h"
#include "modules/remote/logic/input_plan.h"
#include "modules/remote/logic/json.h"
#include "modules/remote/logic/pad.h"

namespace gubbins::remote {

/// One entry of the call `input`.
struct InputCommand {
	enum class Kind : std::uint8_t { ACTION, KEY, CLICK, TEXT, MOVE, WAIT, PAD };
	Kind kind = Kind::ACTION;
	/// What the call says of it, for the answer.
	std::string label;
	/// The action or the text.
	std::string what;
	/// The keys of a chord, in the order in which they go down.
	std::vector<godot::Key> keys;
	/// What to click, and where a drag ends.
	InputPlace place;
	std::optional<InputPlace> to;
	PadPart pad;
	/// The whole way of the mouse, how far a stick is pushed, or in `x` how far a trigger.
	godot::Vector2 way;
	/// In `BUTTONS`.
	int button = 0;
	InputPlan::Entry plan;
};

/// Reads one entry of the call. Answers the fault, or empty.
std::string read_command(const JsonObject &entry, InputCommand &command);

} // namespace gubbins::remote
