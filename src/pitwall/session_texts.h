#pragma once

#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "modules/remote/logic/json.h"
#include "modules/remote/logic/script_hash.h"
#include "pitwall/game_link.h"
#include "pitwall/wait_loops.h"

namespace gubbins::pitwall {

/// How fast frames come, and how long the log is silent where that can say something: the game gives no frame, or no line
/// came for a while.
std::string pace_note(const remote::JsonObject &fields);
/// What a start says of the view of a game without a window.
std::string view_note(const GameReply &state);
/// What a start says where the game does not stand still as asked.
std::string hold_note(const GameReply &state);
/// What each description of a game with fixed time says, or empty.
std::string fixed_time_note(const GameReply &state);
/// What a start says of the seed that it was given.
std::string seed_note(const GameReply &state, std::int64_t seed);
/// The lines for the open waits of a game, with `loops`, the lines for the loops that can wait. `reply` is nothing for a game whose main thread does not answer.
std::string waits_text(const std::optional<GameReply> &reply, const std::string &loops);
/// The loops of the scripts that a game has loaded, one line for each script. Those with a `while` come first: such a loop can go
/// on without an end.
std::string loop_lines(const std::vector<WaitLoop> &loops, const std::map<std::string, remote::ScriptState> &state_of);

} // namespace gubbins::pitwall
