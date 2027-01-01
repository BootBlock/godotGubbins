#pragma once

#include <optional>
#include <string>
#include <vector>

#include "modules/remote/logic/rights.h"

namespace gubbins::pitwall {

inline constexpr const char *USAGE =
		"Usage: pitwall [--project <folder>] [--godot <file>] [--launcher <command>] [--allow-picture] [--allow-hold]\n"
		"               [--allow-change] [--change-minutes <n>] [--read-only] [--version]\n"
		"  --project   The Godot project. Default: the nearest folder with a project.godot, searching upwards.\n"
		"  --godot     The Godot editor program that starts a game. Default: the environment variable GODOT.\n"
		"  --launcher  A command that starts Godot, in place of --godot. The arguments for Godot follow it.\n"
		"  --allow-change Lets the agent change values of a running game for a while. The game gets them back.\n"
		"  --change-minutes The longest time that one change can stay, from 1 to 1440. Default: 30.\n"
		"  --allow-picture Lets the agent take pictures of the game. A picture can show private things.\n"
		"  --allow-hold Lets the agent pause, step, stop and play a game that it did not start.\n"
		"  --read-only Lets the agent read games, but not start or control them.";

/// What the arguments of the program ask for.
struct ProgramOptions {
	/// A folder in the project.
	std::string project = ".";
	/// Godot, or a command that starts it, or empty.
	std::vector<std::string> engine;
	bool read_only = false;
	/// No right to change anything where it may only read.
	remote::Rights rights{};
	bool allows_hold = false;
	bool shows_version = false;
};

/// Reads `arguments`, without the program's name. `godot` is what the environment names. Nothing with the reason in
/// `problem` for an argument that is unknown or has no value.
std::optional<ProgramOptions> read_options(const std::vector<std::string> &arguments, const std::string &godot, std::string &problem);

/// The program and its first arguments in the text of a command: split at spaces, with parts in double quotes kept whole.
std::vector<std::string> split_command(const std::string &text);

} // namespace gubbins::pitwall
