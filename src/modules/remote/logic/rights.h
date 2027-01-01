#pragma once

#include <cstdint>

#include "modules/remote/logic/change_time.h"

namespace gubbins::remote {

/// What the person allowed an agent to do with a game beyond reading it, each with an argument of the pitwall program.
struct Rights {
	/// Pictures of the game, which can show private things.
	bool picture = false;
	/// Changes of the running game, which it gets back.
	bool change = false;
	/// The longest time of one change, in seconds. The program gives it to the game with each change.
	std::int64_t change_s = ChangeTime::DEFAULT_MOST_S;
};

} // namespace gubbins::remote
