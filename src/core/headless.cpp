#include "core/headless.h"

#include <godot_cpp/classes/display_server.hpp>

namespace gubbins {

// A running game keeps its display server. To ask for its name makes a text each time.
bool is_headless() {
	static const bool is_it = godot::DisplayServer::get_singleton()->get_name() == "headless";
	return is_it;
}

} // namespace gubbins
