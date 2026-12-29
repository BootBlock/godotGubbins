#include "modules/remote/time_control.h"

#include <godot_cpp/classes/scene_tree.hpp>
#include <godot_cpp/variant/callable_method_pointer.hpp>

#include "core/running_tree.h"

namespace gubbins::remote {

PauseHold TimeControl::hold_;
TimeControl::StepBegins TimeControl::begins_ = nullptr;

PausedBy TimeControl::paused_by() {
	const godot::SceneTree *tree = running_tree();
	return tree == nullptr ? PausedBy::NOBODY : hold_.paused_by(tree->is_paused());
}

void TimeControl::pause() {
	if (godot::SceneTree *tree = running_tree()) {
		hold_.take(tree->is_paused());
		tree->set_pause(true);
		watch_frames();
	}
}

bool TimeControl::resume() {
	godot::SceneTree *tree = running_tree();
	if (tree == nullptr) {
		return false;
	}
	const bool was_held = hold_.give_back(tree->is_paused());
	tree->set_pause(hold_.own());
	watch_frames();
	return was_held;
}

std::shared_ptr<const PauseHold::Step> TimeControl::start_step(std::int64_t frames) {
	godot::SceneTree *tree = running_tree();
	if (tree == nullptr) {
		return nullptr;
	}
	std::shared_ptr<const PauseHold::Step> step = hold_.begin_step(tree->is_paused(), frames);
	tree->set_pause(true);
	watch_frames();
	return step;
}

void TimeControl::on_physics_frame() {
	godot::SceneTree *tree = running_tree();
	if (tree == nullptr) {
		return;
	}
	// A record alone runs in each step of a game, so it pays for nothing here.
	if (hold_.is_stepping()) {
		tree->set_pause(hold_.next_frame(tree->is_paused()));
		watch_frames();
	}
	if (begins_ != nullptr) {
		begins_(*tree);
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
	hold_ = PauseHold();
	begins_ = nullptr;
	watch_frames();
}

} // namespace gubbins::remote
