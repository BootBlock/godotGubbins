#include "modules/remote/logic/pause_hold.h"

namespace gubbins::remote {

PausedBy PauseHold::paused_by(bool is_paused) const {
	if (!is_paused) {
		return PausedBy::NOBODY;
	}
	return is_held_ ? PausedBy::AGENT : PausedBy::GAME;
}

void PauseHold::take(bool is_paused) {
	look(is_paused);
	end_step();
	if (!is_held_) {
		is_held_ = true;
		own_ = is_paused;
	}
	given_ = true;
}

bool PauseHold::give_back(bool is_paused) {
	look(is_paused);
	end_step();
	const bool was_held = is_held_;
	is_held_ = false;
	if (!was_held) {
		own_ = is_paused;
	}
	return was_held;
}

std::shared_ptr<const PauseHold::Step> PauseHold::begin_step(bool is_paused, std::int64_t frames) {
	take(is_paused);
	step_ = std::make_shared<Step>();
	step_->left = frames;
	return step_;
}

bool PauseHold::next_frame(bool is_paused) {
	look(is_paused);
	if (step_ == nullptr) {
		return is_paused;
	}
	if (step_->left == 0) {
		end_step();
		given_ = true;
		return given_;
	}
	if (step_->ran == 0) {
		// A step also moves on a game that paused itself before it.
		given_ = false;
	}
	--step_->left;
	++step_->ran;
	return given_;
}

void PauseHold::look(bool is_paused) {
	if (!is_held_ || is_paused == given_) {
		return;
	}
	own_ = is_paused;
	given_ = is_paused;
	// A node that goes on in a pause let the game run again.
	is_held_ = is_paused || is_stepping();
}

void PauseHold::end_step() {
	if (step_ != nullptr) {
		step_->is_over = true;
		step_.reset();
	}
}

} // namespace gubbins::remote
