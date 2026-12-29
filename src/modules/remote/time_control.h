#pragma once

#include <cstdint>
#include <memory>

#include "modules/remote/logic/pause_hold.h"

namespace godot {
class SceneTree;
} // namespace godot

namespace gubbins::remote {

/// Stops the time of the running game for an agent, and lets it go on for a number of physics frames. It uses the
/// tree's own pause and keeps what the game sets, by the rules of `PauseHold`. All of it is the main thread's.
class TimeControl {
public:
	static PausedBy paused_by();
	/// Pauses the tree, also in the middle of a step, which ends.
	static void pause();
	/// Gives the tree the pause that the game wants. Answers false where no agent paused it.
	static bool resume();

	/// Lets `frames` physics frames pass, and pauses again before the next one. It ends on its own, also when nobody waits
	/// for it any more. Null without a tree. No other step may be under way.
	static std::shared_ptr<const PauseHold::Step> start_step(std::int64_t frames);
	static bool is_stepping() { return hold_.is_stepping(); }

	/// What to call at the start of a physics frame.
	using StepBegins = void (*)(godot::SceneTree &tree);
	/// Calls `begins` at the start of each physics frame, once the pause of that frame is set. Null for nothing, which is
	/// connected to nothing.
	static void on_each_step(StepBegins begins);

	/// Forgets everything as the link closes.
	static void clear();

private:
	/// At the start of each physics frame while somebody needs it, before any node runs.
	static void on_physics_frame();
	/// Connects or disconnects `on_physics_frame`, so that a game that needs it not has no call.
	static void watch_frames();

	static PauseHold hold_;
	static StepBegins begins_;
};

} // namespace gubbins::remote
