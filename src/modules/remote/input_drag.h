#pragma once

#include <cstdint>
#include <string>

#include "modules/remote/input_aim.h"

namespace gubbins::remote {

struct InputCommand;
class InputSender;

/// Moves something with a button down, from one place to another.
class InputDrag {
public:
	/// Presses at the first place. Answers false with the reason in `note`, as `click` does.
	bool begin(InputSender &sender, const InputCommand &command, std::string &note);
	/// Moves the mouse for one step, on the straight way from where it is. The end may move: a slot opens, or the camera turns.
	void move(InputSender &sender, const InputCommand &command, std::int64_t ran);
	/// Lets go at the second place, and answers what is known of it.
	std::string end(InputSender &sender, const InputCommand &command);
	/// Lets go where the mouse is. What a control gave goes back to it, and drops nowhere.
	static void cut(InputSender &sender, const InputCommand &command);

private:
	/// Moves the mouse by one of `left` equal parts of the way to the end.
	void approach(InputSender &sender, const InputCommand &command, std::int64_t left);

	Aim end_;
	/// What the answer to the press said.
	std::string note_;
};

} // namespace gubbins::remote
