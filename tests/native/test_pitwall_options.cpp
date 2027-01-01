// Pins the arguments of the pitwall program. The regressions each catches: an argument that is not understood and passed
// over in silence, a launcher whose path with spaces falls apart, and a server that acts although it may only read.
#include <doctest/doctest.h>

#include <filesystem>
#include <string>
#include <vector>

#include "modules/remote/logic/path_text.h"
#include "pitwall/program_options.h"

using namespace gubbins::pitwall;
using gubbins::remote::text_of;
using Parts = std::vector<std::string>;

TEST_CASE("the engine is the launcher, or the file given, or the one of the environment") {
	std::string problem;
	CHECK(read_options({}, "", problem)->engine.empty());
	CHECK(read_options({}, "/env/godot", problem)->engine == Parts{ "/env/godot" });
	CHECK(read_options({ "--godot", "/my godot" }, "/env/godot", problem)->engine == Parts{ "/my godot" });
	CHECK(read_options({ "--launcher", "pwsh -File \"/my tools/godot.ps1\" --", "--godot", "/g" }, "", problem)->engine ==
			Parts{ "pwsh", "-File", "/my tools/godot.ps1", "--" });
}

TEST_CASE("the other arguments are read, and a wrong one is named") {
	std::string problem;
	const auto options = read_options({ "--project", "/game", "--read-only" }, "", problem);
	REQUIRE(options.has_value());
	CHECK(options->project == "/game");
	CHECK(options->read_only);
	CHECK_FALSE(read_options({}, "", problem)->read_only);
	CHECK_FALSE(options->rights.picture);
	CHECK_FALSE(options->rights.change);
	CHECK(read_options({ "--allow-picture" }, "", problem)->rights.picture);
	CHECK(read_options({ "--allow-change" }, "", problem)->rights.change);
	// A server that may only read changes nothing, in whatever order the person wrote the two.
	CHECK_FALSE(read_options({ "--allow-change", "--read-only" }, "", problem)->rights.change);
	CHECK_FALSE(read_options({ "--read-only", "--allow-change" }, "", problem)->rights.change);
	// Without a value a change ends after half an hour, and no value means that it never ends.
	CHECK(read_options({ "--allow-change" }, "", problem)->rights.change_s == 1800);
	CHECK(read_options({ "--allow-change", "--change-minutes", "90" }, "", problem)->rights.change_s == 5400);
	for (const std::string wrong : { "0", "-1", "1441", "5m", "1.5" }) {
		CHECK_FALSE(read_options({ "--change-minutes", wrong }, "", problem).has_value());
		CHECK(problem.find("from 1 to 1440") != std::string::npos);
	}
	CHECK_FALSE(options->allows_hold);
	CHECK(read_options({ "--allow-hold" }, "", problem)->allows_hold);
	CHECK(read_options({}, "", problem)->project == ".");
	CHECK_FALSE(read_options({ "--readonly" }, "", problem).has_value());
	CHECK(problem == "Unknown argument: --readonly");
	CHECK_FALSE(read_options({ "--project" }, "", problem).has_value());
	CHECK(problem == "--project needs a value.");
}

TEST_CASE("a relative program is searched from the folder of this program, and a name by the system") {
	std::string problem;
	const std::string expected = text_of(std::filesystem::absolute("tools/godot"));
	CHECK(read_options({ "--godot", "tools/godot" }, "", problem)->engine == Parts{ expected });
	CHECK(read_options({}, "tools/godot", problem)->engine == Parts{ expected });
	CHECK(read_options({ "--launcher", "tools/godot --verbose tools/a" }, "", problem)->engine == Parts{ expected, "--verbose", "tools/a" });
	CHECK(read_options({ "--godot", "godot" }, "", problem)->engine == Parts{ "godot" });
}

TEST_CASE("a command is split at spaces outside quotes") {
	CHECK(split_command("  a   b ") == Parts{ "a", "b" });
	CHECK(split_command("\"tools\\a b\\c.exe\" \"\" x\"y z\"") == Parts{ "tools\\a b\\c.exe", "", "xy z" });
	CHECK(split_command("").empty());
}
