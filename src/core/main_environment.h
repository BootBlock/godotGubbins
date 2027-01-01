#pragma once

#include <godot_cpp/classes/environment.hpp>
#include <godot_cpp/classes/ref.hpp>
#include <godot_cpp/classes/window.hpp>

namespace gubbins {

/// The environment the main view draws with: its camera's own, else its world's, else its world's fallback; null where
/// it has none (a 2D game), whose 3D settings then read as off.
godot::Ref<godot::Environment> main_environment(const godot::Window &window);

} // namespace gubbins
