#pragma once

#include <godot_cpp/classes/multiplayer_api.hpp>
#include <godot_cpp/classes/ref.hpp>

#include "modules/remote/logic/desk.h"
#include "modules/remote/logic/experiment_texts.h"

namespace gubbins::remote {

/// What an agent reads of an experiment.
Answer told_answer(const ExperimentTold &told);

/// Why a change of a game with other computers at its end is refused.
inline constexpr const char *CONNECTED_REFUSAL = "This game is connected to other computers, and a changed value may go to them. Ask the user. With their consent, give `allow_connected`.";

/// Whether `api` has other computers at its end.
bool is_connected(const godot::Ref<godot::MultiplayerAPI> &api);
/// Whether the running game has them.
bool is_game_connected();

} // namespace gubbins::remote
