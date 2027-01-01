#pragma once

#include <godot_cpp/classes/xr_interface.hpp>
#include <godot_cpp/classes/xr_server.hpp>

namespace gubbins::remote {

/// Whether the game runs in a headset, where its player sees nothing that is drawn on the window.
inline bool runs_in_headset() {
	const godot::Ref<godot::XRInterface> headset = godot::XRServer::get_singleton()->get_primary_interface();
	return headset.is_valid() && headset->is_initialized();
}

} // namespace gubbins::remote
