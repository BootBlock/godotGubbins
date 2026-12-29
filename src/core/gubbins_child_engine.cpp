#include "core/gubbins_child_engine.h"

#include <string>
#include <vector>

#include <godot_cpp/classes/os.hpp>
#include <godot_cpp/core/class_db.hpp>

#include "core/logic/child_engine.h"
#include "core/platform/unseen_process.h"
#include "core/text.h"

namespace gubbins {

void GubbinsChildEngine::_bind_methods() {
	godot::ClassDB::bind_static_method("GubbinsChildEngine",
			godot::D_METHOD("start", "project", "script", "script_arguments", "engine_arguments", "windowed", "shown"),
			&GubbinsChildEngine::start, DEFVAL(godot::PackedStringArray()), DEFVAL(godot::PackedStringArray()),
			DEFVAL(false), DEFVAL(false));
	godot::ClassDB::bind_static_method("GubbinsChildEngine", godot::D_METHOD("is_running", "id"), &GubbinsChildEngine::is_running);
	godot::ClassDB::bind_static_method(
			"GubbinsChildEngine", godot::D_METHOD("get_exit_code", "id"), &GubbinsChildEngine::get_exit_code);
	godot::ClassDB::bind_static_method("GubbinsChildEngine", godot::D_METHOD("stop", "id"), &GubbinsChildEngine::stop);
}

int32_t GubbinsChildEngine::start(const godot::String &project, const godot::String &script,
		const godot::PackedStringArray &script_arguments, const godot::PackedStringArray &engine_arguments,
		bool windowed, bool shown) {
	logic::ChildEngine child;
	child.project = utf8_of(project);
	child.script = utf8_of(script);
	child.script_arguments = strings_of(script_arguments);
	child.engine_arguments = strings_of(engine_arguments);
	child.windowed = windowed;
	const std::vector<std::string> arguments = logic::command_line(child);
	godot::OS *os = godot::OS::get_singleton();
	if (windowed && !shown && unseen_process::is_supported()) {
		const int32_t id = unseen_process::start(utf8_of(os->get_executable_path()), arguments);
		// Never a window that the person did not ask for in its place.
		ERR_FAIL_COND_V_MSG(id <= 0, -1, "GubbinsChildEngine: the system gave no desktop for a window that nobody sees.");
		return id;
	}
	godot::PackedStringArray line;
	for (const std::string &argument : arguments) {
		line.push_back(string_of(argument));
	}
	return os->create_process(os->get_executable_path(), line);
}

bool GubbinsChildEngine::is_running(int32_t id) {
	return unseen_process::is_known(id) ? !unseen_process::exit_code(id).has_value() :
										  godot::OS::get_singleton()->is_process_running(id);
}

int32_t GubbinsChildEngine::get_exit_code(int32_t id) {
	return unseen_process::is_known(id) ? unseen_process::exit_code(id).value_or(-1) :
										  godot::OS::get_singleton()->get_process_exit_code(id);
}

void GubbinsChildEngine::stop(int32_t id) {
	if (unseen_process::is_known(id)) {
		unseen_process::stop(id);
	} else {
		godot::OS::get_singleton()->kill(id);
	}
}

} // namespace gubbins
