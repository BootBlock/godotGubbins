#pragma once

#include <string>

namespace gubbins::remote {

struct InputCommand;
class InputSender;

/// Moves the mouse to what `command` names and presses there. Answers false with the reason in `note` where that does not
/// reach it. Else `note` says where, and who gets it.
bool click(InputSender &sender, const InputCommand &command, std::string &note);

} // namespace gubbins::remote
