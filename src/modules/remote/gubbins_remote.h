#pragma once

#include <godot_cpp/classes/object.hpp>
#include <godot_cpp/variant/string.hpp>

namespace gubbins {

/// The link to this running game for a coding agent on the same machine. A script can ask for its state, and can not
/// open it: only who starts the game can.
class GubbinsRemote : public godot::Object {
	GDCLASS(GubbinsRemote, godot::Object)

protected:
	static void _bind_methods();

public:
	/// The module's name.
	static constexpr const char *MODULE = "remote";

	static bool is_open();
	/// The name of this game for the agent ("harbour-4f2a"), or empty while no link is open.
	static godot::String get_session_id();
	/// Whether the engine has the suite's log listener: a link adds it, and so does a figure of the log.
	static bool has_log_listener();
};

} // namespace gubbins
