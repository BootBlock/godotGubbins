#pragma once

#include <string>
#include <vector>

namespace gubbins::logic {

/// A second engine that the suite starts, in a process of its own, to run one script of a project.
struct ChildEngine {
	std::string project; ///< The project's folder.
	std::string script;
	std::vector<std::string> script_arguments; ///< What the script reads (`OS.get_cmdline_user_args()`).
	std::vector<std::string> engine_arguments; ///< Further arguments of the engine, which win over the suite's.
	bool windowed = false;
};

/// The command line of `child`, without the engine's own path. An engine with no window starts no OpenXR: where a
/// project has it on and no headset is there, the engine shows a message box and waits for an answer.
[[nodiscard]] std::vector<std::string> command_line(const ChildEngine &child);

} // namespace gubbins::logic
