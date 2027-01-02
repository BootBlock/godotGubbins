#pragma once

#include <cstdint>
#include <memory>

#include "modules/remote/logic/pause_hold.h"

namespace godot {
class SceneTree;
} // namespace godot

namespace gubbins::remote {

/// What decides, step by step, how long a held game runs, and does something at the start of each step.
class StepDriver {
public:
	virtual ~StepDriver() = default;
	/// Whether the game needs one more physics step.
	virtual bool goes_on() = 0;
	/// At the start of a physics step, once its pause is set and before any node runs.
	virtual void begin_step() = 0;
	/// The last call. `was_cut` says that something else ended the steps: a pause, the resume, or the end of the link. The
	/// game still has the pause of the step then, so its nodes hear what this sends.
	virtual void end(bool was_cut) = 0;
};

/// Stops the time of the running game for an agent, and lets it go on for a number of physics frames. It uses the
/// tree's own pause and keeps what the game sets, by the rules of `PauseHold`. All of it is the main thread's.
class TimeControl {
public:
	static PausedBy paused_by();
	/// The same for an agent alone. It asks the tree only while one holds the game.
	static bool is_paused_by_agent() { return hold_.is_held() && paused_by() == PausedBy::AGENT; }
	/// Pauses the tree, also in the middle of a step, which ends.
	static void pause();
	/// Gives the tree the pause that the game wants. Answers false where no agent paused it.
	static bool resume();

	/// Pauses the tree at its first frame, before any node processes. A pause that the game sets or ends as it gets ready is
	/// its own state by then. `pause` and `resume` before that frame take its place.
	static void hold_first_step();
	/// Whether that frame is still to come, or not over: a node that a pause does not stop can end the hold in it.
	static bool awaits_first_step() { return awaits_first_; }

	/// Lets `frames` physics frames pass, and pauses again before the next one. It ends on its own, also when nobody waits
	/// for it any more. Null without a tree. No other step may be under way.
	static std::shared_ptr<const PauseHold::Step> start_step(std::int64_t frames, PauseHold::OwnPause own_pause = PauseHold::OwnPause::LIFTED);
	/// Lets the game run for as long as `driver` says, in the pause that it set itself. No other step may be under way. It ends on its own too, and `end` of the driver is called in each case.
	static void start_steps(std::unique_ptr<StepDriver> driver);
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

	static void end_driver(bool was_cut);

	static void on_first_frame();
	/// Connects or disconnects `on_first_frame`.
	static void await_first_step(bool awaits);
	static void hold();

	static PauseHold hold_;
	static std::unique_ptr<StepDriver> driver_;
	static StepBegins begins_;
	static bool awaits_first_;
	/// The process frame of the hold, or -1 before it.
	static std::int64_t held_in_;
};

} // namespace gubbins::remote
