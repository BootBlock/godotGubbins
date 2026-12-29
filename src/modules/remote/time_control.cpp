#include "modules/remote/time_control.h"

#include <limits>
#include <utility>

#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/scene_tree.hpp>
#include <godot_cpp/variant/callable_method_pointer.hpp>

#include "core/running_tree.h"

namespace gubbins::remote {

PauseHold TimeControl::hold_;
std::unique_ptr<StepDriver> TimeControl::driver_;
TimeControl::StepBegins TimeControl::begins_ = nullptr;
bool TimeControl::awaits_first_ = false;
std::int64_t TimeControl::held_in_ = -1;

PausedBy TimeControl::paused_by() {
	const godot::SceneTree *tree = running_tree();
	return tree == nullptr ? PausedBy::NOBODY : hold_.paused_by(tree->is_paused());
}

void TimeControl::hold_first_step() {
	await_first_step(true);
}

void TimeControl::on_first_frame() {
	const auto frame = static_cast<std::int64_t>(godot::Engine::get_singleton()->get_process_frames());
	if (held_in_ < 0) {
		held_in_ = frame;
		hold();
	} else if (frame > held_in_) {
		await_first_step(false);
	}
}

void TimeControl::await_first_step(bool awaits) {
	godot::SceneTree *tree = running_tree();
	if (tree == nullptr || awaits == awaits_first_) {
		return;
	}
	awaits_first_ = awaits;
	held_in_ = -1;
	const godot::Callable callback = callable_mp_static(&TimeControl::on_first_frame);
	// The first frame can come without a physics step.
	for (const char *signal : { "physics_frame", "process_frame" }) {
		if (awaits) {
			tree->connect(signal, callback);
		} else {
			tree->disconnect(signal, callback);
		}
	}
}

void TimeControl::pause() {
	await_first_step(false);
	hold();
}

void TimeControl::hold() {
	end_driver(true);
	if (godot::SceneTree *tree = running_tree()) {
		hold_.take(tree->is_paused());
		tree->set_pause(true);
		watch_frames();
	}
}

bool TimeControl::resume() {
	await_first_step(false);
	end_driver(true);
	godot::SceneTree *tree = running_tree();
	if (tree == nullptr) {
		return false;
	}
	const bool was_held = hold_.give_back(tree->is_paused());
	tree->set_pause(hold_.own());
	watch_frames();
	return was_held;
}

std::shared_ptr<const PauseHold::Step> TimeControl::start_step(std::int64_t frames, PauseHold::OwnPause own_pause) {
	end_driver(true);
	godot::SceneTree *tree = running_tree();
	if (tree == nullptr) {
		return nullptr;
	}
	std::shared_ptr<const PauseHold::Step> step = hold_.begin_step(tree->is_paused(), frames, own_pause);
	tree->set_pause(true);
	watch_frames();
	return step;
}

void TimeControl::start_steps(std::unique_ptr<StepDriver> driver) {
	if (start_step(std::numeric_limits<std::int64_t>::max(), PauseHold::OwnPause::KEPT) == nullptr) {
		driver->end(true);
		return;
	}
	driver_ = std::move(driver);
}

void TimeControl::end_driver(bool was_cut) {
	// What it sends can run a script of the game, which must find no driver here.
	if (const std::unique_ptr<StepDriver> driver = std::move(driver_)) {
		driver->end(was_cut);
	}
}

void TimeControl::on_physics_frame() {
	godot::SceneTree *tree = running_tree();
	if (tree == nullptr) {
		return;
	}
	// A record alone runs in each step of a game, so it pays for nothing here.
	if (hold_.is_stepping()) {
		if (driver_ != nullptr && !driver_->goes_on()) {
			hold_.finish_step();
		}
		tree->set_pause(hold_.next_frame(tree->is_paused()));
		watch_frames();
		if (!hold_.is_stepping()) {
			end_driver(false);
		}
	}
	if (begins_ != nullptr) {
		begins_(*tree);
	}
	// After a record, which reads what the last frame left.
	if (driver_ != nullptr) {
		driver_->begin_step();
	}
}

void TimeControl::on_each_step(StepBegins begins) {
	begins_ = begins;
	watch_frames();
}

void TimeControl::watch_frames() {
	const bool watches = hold_.is_stepping() || begins_ != nullptr;
	godot::SceneTree *tree = running_tree();
	const godot::Callable callback = callable_mp_static(&TimeControl::on_physics_frame);
	if (tree == nullptr || tree->is_connected("physics_frame", callback) == watches) {
		return;
	}
	if (watches) {
		tree->connect("physics_frame", callback);
	} else {
		tree->disconnect("physics_frame", callback);
	}
}

void TimeControl::clear() {
	await_first_step(false);
	end_driver(true);
	hold_ = PauseHold();
	begins_ = nullptr;
	watch_frames();
}

} // namespace gubbins::remote
