#include "core/display_settings.h"

#include <cstdint>

#include <godot_cpp/classes/display_server.hpp>
#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/scene_tree.hpp>
#include <godot_cpp/classes/window.hpp>

#include "core/running_tree.h"

namespace gubbins {

void write_display_settings(godot::Dictionary &settings) {
	settings["max_fps"] = godot::Engine::get_singleton()->get_max_fps();
	settings["vsync_mode"] = static_cast<int64_t>(godot::DisplayServer::get_singleton()->window_get_vsync_mode());
	if (const godot::SceneTree *tree = running_tree()) {
		const godot::Window *root = tree->get_root();
		settings["window_width"] = root->get_size().x;
		settings["window_height"] = root->get_size().y;
		settings["scaling_3d_mode"] = static_cast<int64_t>(root->get_scaling_3d_mode());
		settings["scaling_3d_scale"] = root->get_scaling_3d_scale();
		settings["msaa_3d"] = static_cast<int64_t>(root->get_msaa_3d());
		settings["screen_space_aa"] = static_cast<int64_t>(root->get_screen_space_aa());
		settings["use_taa"] = root->is_using_taa();
	}
}

} // namespace gubbins
