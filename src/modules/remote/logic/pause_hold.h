#pragma once

#include <cstdint>
#include <memory>

namespace gubbins::remote {

/// Who stopped the time of the game.
enum class PausedBy : std::uint8_t {
	NOBODY,
	GAME,
	AGENT,
};

/// An agent's hold on the pause of a game that also sets its pause itself. Every call takes the pause that the game has
/// now: where that is not what the hold gave last, the game changed it, and that is the game's own state from then on.
class PauseHold {
public:
	/// A number of physics frames that a held game may run.
	struct Step {
		std::int64_t left = 0;
		std::int64_t ran = 0;
		bool is_over = false;
	};

	PausedBy paused_by(bool is_paused) const;
	bool is_stepping() const { return step_ != nullptr; }

	/// Holds the game, and ends a step under way. The game must be paused then.
	void take(bool is_paused);
	/// Lets go of the game. Answers false where nobody held it. The game must then have the pause `own`.
	bool give_back(bool is_paused);
	bool own() const { return own_; }

	/// Lets `frames` physics frames run. The game must be paused until `next_frame`. No step may be under way.
	std::shared_ptr<const Step> begin_step(bool is_paused, std::int64_t frames);
	/// At the start of each physics frame of a step. Answers the pause that the game must have in it.
	bool next_frame(bool is_paused);

private:
	void look(bool is_paused);
	void end_step();

	bool is_held_ = false;
	/// What the game itself wants.
	bool own_ = false;
	/// What the hold gave last.
	bool given_ = false;
	std::shared_ptr<Step> step_;
};

} // namespace gubbins::remote
