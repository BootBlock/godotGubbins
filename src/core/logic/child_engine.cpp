#include "core/logic/child_engine.h"

namespace gubbins::logic {

std::vector<std::string> command_line(const ChildEngine &child) {
	std::vector<std::string> line;
	if (!child.windowed) {
		line = { "--headless", "--xr-mode", "off" };
	}
	line.insert(line.end(), { "--path", child.project });
	line.insert(line.end(), child.engine_arguments.begin(), child.engine_arguments.end());
	line.insert(line.end(), { "--script", child.script, "--" });
	line.insert(line.end(), child.script_arguments.begin(), child.script_arguments.end());
	return line;
}

} // namespace gubbins::logic
