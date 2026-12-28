// The program that a coding agent's client starts. It speaks the Model Context Protocol over its input and output, and
// finds, reads and controls the running games of one Godot project over their links. Its output has nothing but messages
// of the protocol: everything else goes to the error output.
#include <cstdio>
#include <iostream>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#else
#include <csignal>
#endif

#include "core/machine_names.h"
#include "modules/remote/platform/system.h"
#include "pitwall/game_finder.h"
#include "pitwall/guides.h"
#include "pitwall/mcp_server.h"
#include "pitwall/program_options.h"
#include "pitwall/tool_definitions.h"
#include "pitwall/tools.h"

using namespace gubbins;
using namespace gubbins::pitwall;

namespace {

int fail(const std::string &reason) {
	std::fprintf(stderr, "pitwall: %s\n", reason.c_str());
	return 2;
}

} // namespace

int main() {
	std::vector<std::string> arguments = remote::command_line();
	arguments.erase(arguments.begin());
	std::string problem;
	const std::optional<ProgramOptions> options = read_options(arguments, environment_value("GODOT"), problem);
	if (!options.has_value()) {
		return fail(problem + "\n" + USAGE);
	}
	if (options->shows_version) {
		std::puts("pitwall " GUBBINS_VERSION);
		return 0;
	}
	std::optional<Project> project = find_project(options->project);
	if (!project.has_value()) {
		return fail("No project.godot is in " + options->project + " or in a folder above it. Give --project <folder>.");
	}
	const std::string folder = remote::private_folder();
	if (folder.empty()) {
		return fail("Pitwall found no private folder for this user account.");
	}
#ifdef _WIN32
	// A line ends with one byte for every client.
	_setmode(_fileno(stdin), _O_BINARY);
	_setmode(_fileno(stdout), _O_BINARY);
#else
	// A client that is gone ends the input, and that ends the program.
	std::signal(SIGPIPE, SIG_IGN);
#endif
	std::ios::sync_with_stdio(false);

	Tools::Options tool_options;
	tool_options.project = std::move(*project);
	tool_options.folder = folder;
	tool_options.engine = options->engine;
	tool_options.allows_picture = options->allows_picture;
	tool_options.allows_hold = options->allows_hold;
	tool_options.read_only = options->read_only;
	Tools tools(std::move(tool_options));
	McpServer::Options server_options;
	server_options.version = GUBBINS_VERSION;
	server_options.instructions = INSTRUCTIONS;
	server_options.tools = tool_definitions(options->read_only, options->allows_picture);
	server_options.run = [&tools](const std::string &name, const remote::JsonObject &given, const Interest &interest) {
		return tools.run(name, given, interest);
	};
	server_options.with_help = [](ToolAnswer answer, std::string_view tool, const remote::JsonObject &given) {
		return with_topic(std::move(answer), tool, given.text("view").value_or(""));
	};
	server_options.write = [](const std::string &line) {
		std::fwrite(line.data(), 1, line.size(), stdout);
		std::fputc('\n', stdout);
		std::fflush(stdout);
	};
	McpServer server(std::move(server_options));
	for (std::string line; std::getline(std::cin, line);) {
		server.take(line);
	}
	return 0;
}
