#pragma once

#include <cstdint>

#include <godot_cpp/classes/object.hpp>
#include <godot_cpp/variant/packed_string_array.hpp>
#include <godot_cpp/variant/string.hpp>

namespace gubbins {

/// The one place that starts a second engine. Its command line is `logic::command_line`, so no caller can leave out an
/// argument that each such engine needs.
class GubbinsChildEngine : public godot::Object {
	GDCLASS(GubbinsChildEngine, godot::Object)

protected:
	static void _bind_methods();

public:
	/// Starts this engine again on the project in the folder `project`, to run `script` with `script_arguments`.
	/// `engine_arguments` are further arguments of the engine. With no window unless `windowed`: that window is on a
	/// desktop that no screen shows, where the system has one, unless `shown`. Answers the process id, or -1 where it did
	/// not start.
	static int32_t start(const godot::String &project, const godot::String &script,
			const godot::PackedStringArray &script_arguments = godot::PackedStringArray(),
			const godot::PackedStringArray &engine_arguments = godot::PackedStringArray(), bool windowed = false,
			bool shown = false);
	/// Whether the engine `id` that `start` started still runs, the code that it ended with (-1 while it runs), and its end
	/// by force. The engine's own `OS` does not know each of them.
	static bool is_running(int32_t id);
	static int32_t get_exit_code(int32_t id);
	static void stop(int32_t id);
};

} // namespace gubbins
