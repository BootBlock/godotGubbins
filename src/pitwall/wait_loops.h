#pragma once

#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace gubbins::pitwall {

/// The signals that a SceneTree gives in each frame.
struct FrameSignals {
	bool process = false;
	bool physics = false;

	bool any() const { return process || physics; }
	bool has_one_of(const FrameSignals &other) const { return (process && other.process) || (physics && other.physics); }
};

/// What the search for loops needs of one script. It has no view into the text.
struct ScriptFacts {
	/// An `await` of a frame.
	struct Wait {
		std::uint32_t line = 0;
		FrameSignals signal;
		/// The function that has it, or empty in a lambda.
		std::string function;
		/// The inner class that has the function, or empty.
		std::string owner;
		bool is_in_loop = false;
		bool is_in_while = false;
	};
	/// An `await` of a call, in a loop.
	struct Call {
		std::uint32_t line = 0;
		std::string function;
		/// The one word before the point, "" for a function of the script itself, "super", or `UNCLEAR` for anything longer.
		std::string receiver;
		std::string owner;
		bool is_in_while = false;
	};
	static constexpr std::string_view UNCLEAR = "?";

	std::string class_name;
	/// The class or the path that it extends, or `UNCLEAR` for an inner class of another one.
	std::string base;
	std::vector<std::string> inner_classes;
	/// All functions of the script itself, also those that never wait.
	std::set<std::string> functions;
	/// The scripts that a constant preloads, by the name of the constant.
	std::map<std::string, std::string> preloads;
	std::vector<Wait> waits;
	std::vector<Call> calls;
};

/// Reads the GDScript `source` of the script at the res:// path `path`.
ScriptFacts script_facts(const std::string &path, std::string_view source);

/// A loop that can wait for the next frame, at the line of its `await`.
struct WaitLoop {
	std::string script;
	std::uint32_t line = 0;
	/// In a `while` loop, where a wait can go on without an end.
	bool is_in_while = false;
	/// The function that it calls and that waits, or empty where the loop has the `await` of the signal itself.
	std::string calls;
	/// Another function may have this name, and the text does not tell which one the loop calls.
	bool is_name_only = false;
};

using ScriptList = std::map<std::string, const ScriptFacts *>;

/// The loops that wait for one of `signals`, and those that call a function which does, one call away. `autoloads` has the
/// script of each autoload by its name. By script and line.
std::vector<WaitLoop> wait_loops(const ScriptList &scripts, const std::map<std::string, std::string> &autoloads, const FrameSignals &signals);

/// The scripts of the autoloads in the text of a `project.godot`, by their names.
std::map<std::string, std::string> autoload_scripts(std::string_view project);

} // namespace gubbins::pitwall
