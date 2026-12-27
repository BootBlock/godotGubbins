#include "core/gubbins_child_engine.h"

#include <string>

#include <godot_cpp/classes/os.hpp>
#include <godot_cpp/core/class_db.hpp>

#include "core/logic/child_engine.h"
#include "core/text.h"

namespace gubbins {

void GubbinsChildEngine::_bind_methods() {
	godot::ClassDB::bind_static_method("GubbinsChildEngine",
			godot::D_METHOD("start", "project", "script", "script_arguments", "engine_arguments", "windowed"),
			&GubbinsChildEngine::start, DEFVAL(godot::PackedStringArray()), DEFVAL(godot::PackedStringArray()),
			DEFVAL(false));
}

int32_t GubbinsChildEngine::start(const godot::String &project, const godot::String &script,
		const godot::PackedStringArray &script_arguments, const godot::PackedStringArray &engine_arguments,
		bool windowed) {
	logic::ChildEngine child;
	child.project = utf8_of(project);
	child.script = utf8_of(script);
	child.script_arguments = strings_of(script_arguments);
	child.engine_arguments = strings_of(engine_arguments);
	child.windowed = windowed;
	godot::PackedStringArray line;
	for (const std::string &argument : logic::command_line(child)) {
		line.push_back(string_of(argument));
	}
	godot::OS *os = godot::OS::get_singleton();
	return os->create_process(os->get_executable_path(), line);
}

} // namespace gubbins
