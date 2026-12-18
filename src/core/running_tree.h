#pragma once

#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/scene_tree.hpp>

namespace gubbins {

/// The scene tree the game runs, or null where the main loop is not one (a tool's own loop, or none yet).
inline godot::SceneTree *running_tree() {
	return godot::Object::cast_to<godot::SceneTree>(godot::Engine::get_singleton()->get_main_loop());
}

} // namespace gubbins
