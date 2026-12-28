#pragma once

#include <cstdint>

namespace gubbins::remote {

/// Who stopped the time of the game.
enum class PausedBy : std::uint8_t {
	NOBODY,
	GAME,
	AGENT,
};

/// Stops the time of the running game for an agent, and lets it go on for a number of physics frames. It uses the
/// tree's own pause and keeps what the game had set. All of it is the main thread's.
class TimeControl {
public:
	static PausedBy paused_by();
	/// Pauses the tree. Nothing changes for an agent that paused it before.
	static void pause();
	/// Gives the tree the pause that the game had. Answers false where no agent paused it.
	static bool resume();

	/// Lets `frames` physics frames pass, and pauses again before the next one. It ends on its own, also when nobody waits
	/// for it any more. Answers false while another step is under way. The tree must be paused.
	static bool start_step(std::int64_t frames);
	static bool is_stepping() { return frames_left_ >= 0; }

	/// Forgets everything as the link closes.
	static void clear();

private:
	/// At the start of each physics frame, before any node runs.
	static void on_physics_frame();
	static void end_step();

	static bool is_held_;
	static bool game_paused_;
	/// The frames that the step under way still lets begin, or below 0 without one.
	static std::int64_t frames_left_;
};

} // namespace gubbins::remote
