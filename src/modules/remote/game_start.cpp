#include "modules/remote/game_start.h"

#include "core/main_loop_hooks.h"
#include "modules/remote/headless_view.h"
#include "modules/remote/random_seed.h"
#include "modules/remote/time_control.h"

namespace gubbins::remote {

GameStart::Wishes GameStart::wishes_;

void GameStart::prepare(const Wishes &wishes) {
	wishes_ = wishes;
	if (wishes.seed.has_value()) {
		GubbinsRandomSeed::set(*wishes.seed);
	}
	// The library loads before the engine shows its display server to extensions, and before there is a tree.
	MainLoopHooks::set_startup(&GameStart::on_startup);
}

void GameStart::close() {
	GubbinsRandomSeed::close();
}

void GameStart::on_startup() {
	GubbinsRandomSeed::set_late();
	HeadlessView::take_project_size();
	if (wishes_.is_held) {
		TimeControl::hold_first_step();
	}
}

} // namespace gubbins::remote
