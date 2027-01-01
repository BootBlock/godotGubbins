#include "core/main_environment.h"

#include <godot_cpp/classes/camera3d.hpp>
#include <godot_cpp/classes/world3d.hpp>

namespace gubbins {

godot::Ref<godot::Environment> main_environment(const godot::Window &window) {
	if (const godot::Camera3D *camera = window.get_camera_3d()) {
		if (godot::Ref<godot::Environment> own = camera->get_environment(); own.is_valid()) {
			return own;
		}
	}
	const godot::Ref<godot::World3D> world = window.find_world_3d();
	if (world.is_null()) {
		return {};
	}
	const godot::Ref<godot::Environment> environment = world->get_environment();
	return environment.is_valid() ? environment : world->get_fallback_environment();
}

} // namespace gubbins
