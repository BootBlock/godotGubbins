// The command line of an engine that the suite starts. The regressions it catches: an engine with no window that starts
// OpenXR, and waits for ever in a message box where no headset is; a condition's own arguments that cannot win over the
// suite's; and arguments of the script that the engine would read as its own.
#include <string>
#include <vector>

#include <doctest/doctest.h>

#include "core/logic/child_engine.h"

using gubbins::logic::ChildEngine;
using gubbins::logic::command_line;
using Line = std::vector<std::string>;

TEST_CASE("a child engine without a window starts no OpenXR") {
	ChildEngine child;
	child.project = "game";
	child.script = "res://run.gd";
	CHECK(command_line(child) ==
			Line{ "--headless", "--xr-mode", "off", "--path", "game", "--script", "res://run.gd", "--" });
}

TEST_CASE("a caller's engine arguments come after the suite's, and its script's after the separator") {
	ChildEngine child;
	child.project = "game";
	child.script = "res://run.gd";
	child.engine_arguments = { "--xr-mode", "on" };
	child.script_arguments = { "--runs=6" };
	CHECK(command_line(child) ==
			Line{ "--headless", "--xr-mode", "off", "--path", "game", "--xr-mode", "on", "--script", "res://run.gd",
					"--", "--runs=6" });
}

TEST_CASE("a child engine with a window keeps the project's own OpenXR setting") {
	ChildEngine child;
	child.project = "game";
	child.script = "res://run.gd";
	child.windowed = true;
	CHECK(command_line(child) == Line{ "--path", "game", "--script", "res://run.gd", "--" });
}
