#include "modules/remote/time_control.h"

#include <godot_cpp/classes/scene_tree.hpp>
#include <godot_cpp/variant/callable_method_pointer.hpp>

#include "core/running_tree.h"

namespace gubbins::remote {

bool TimeControl::is_held_ = false;
bool TimeControl::game_paused_ = false;
std::int64_t TimeControl::frames_left_ = -1;

PausedBy TimeControl::paused_by() {
	if (is_held_) {
		return PausedBy::AGENT;
	}
	const godot::SceneTree *tree = running_tree();
	return tree != nullptr && tree->is_paused() ? PausedBy::GAME : PausedBy::NOBODY;
}

void TimeControl::pause() {
	godot::SceneTree *tree = running_tree();
	if (is_held_ || tree == nullptr) {
		return;
	}
	is_held_ = true;
	game_paused_ = tree->is_paused();
	tree->set_pause(true);
}

bool TimeControl::resume() {
	if (!is_held_) {
		return false;
	}
	if (is_stepping()) {
		end_step();
	}
	is_held_ = false;
	if (godot::SceneTree *tree = running_tree()) {
		tree->set_pause(game_paused_);
	}
	return true;
}

bool TimeControl::start_step(std::int64_t frames) {
	godot::SceneTree *tree = running_tree();
	if (is_stepping() || tree == nullptr) {
		return false;
	}
	pause();
	frames_left_ = frames;
	tree->connect("physics_frame", callable_mp_static(&TimeControl::on_physics_frame));
	return true;
}

void TimeControl::on_physics_frame() {
	godot::SceneTree *tree = running_tree();
	if (tree == nullptr) {
		return;
	}
	if (frames_left_ > 0) {
		--frames_left_;
		tree->set_pause(false);
		return;
	}
	tree->set_pause(true);
	end_step();
}

void TimeControl::end_step() {
	frames_left_ = -1;
	if (godot::SceneTree *tree = running_tree()) {
		tree->disconnect("physics_frame", callable_mp_static(&TimeControl::on_physics_frame));
	}
}

void TimeControl::clear() {
	if (is_stepping()) {
		end_step();
	}
	is_held_ = false;
}

} // namespace gubbins::remote
