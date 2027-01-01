#pragma once

namespace gubbins::remote {

/// What the person allowed an agent to do with a game beyond reading it, each with an argument of the pitwall program.
struct Rights {
	/// Pictures of the game, which can show private things.
	bool picture = false;
	/// Changes of the running game, which it gets back.
	bool change = false;
};

} // namespace gubbins::remote
