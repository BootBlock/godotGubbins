#pragma once

#include <godot_cpp/variant/dictionary.hpp>

namespace gubbins {

/// Writes into `settings` what the main window's cost depends on, as it is now: the frame cap (`max_fps`), the vertical
/// sync (`vsync_mode`), the window's size (`window_width`, `window_height`), the 3D scale (`scaling_3d_mode`,
/// `scaling_3d_scale`) and the anti-aliasing (`msaa_3d`, `screen_space_aa`, `use_taa`).
void write_display_settings(godot::Dictionary &settings);

} // namespace gubbins
