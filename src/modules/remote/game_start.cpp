#include "modules/remote/game_start.h"

#include <gdextension_interface.h>

#include <godot_cpp/godot.hpp>

#include "modules/remote/headless_view.h"
#include "modules/remote/time_control.h"

namespace gubbins::remote {

GameStart::Wishes GameStart::wishes_;

void GameStart::prepare(const Wishes &wishes) {
	wishes_ = wishes;
	// The library loads before the engine shows its display server to extensions, and before there is a tree. godot-cpp
	// registers this only for a library that begins at the core level.
	static const GDExtensionMainLoopCallbacks callbacks{ &GameStart::on_startup, nullptr, nullptr };
	godot::gdextension_interface::register_main_loop_callbacks(godot::gdextension_interface::library, &callbacks);
}

void GameStart::on_startup() {
	HeadlessView::take_project_size();
	if (wishes_.is_held) {
		TimeControl::hold_first_step();
	}
}

} // namespace gubbins::remote
