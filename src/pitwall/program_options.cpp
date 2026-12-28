#include "pitwall/program_options.h"

#include <cstddef>
#include <utility>

namespace gubbins::pitwall {

std::optional<ProgramOptions> read_options(const std::vector<std::string> &arguments, const std::string &godot, std::string &problem) {
	ProgramOptions options;
	if (!godot.empty()) {
		options.engine = { godot };
	}
	std::string launcher;
	for (std::size_t index = 0; index < arguments.size(); ++index) {
		const std::string &name = arguments[index];
		if (name == "--read-only") {
			options.read_only = true;
		} else if (name == "--version") {
			options.shows_version = true;
		} else if (name == "--project" || name == "--godot" || name == "--launcher") {
			if (++index == arguments.size() || arguments[index].empty()) {
				problem = name + " needs a value.";
				return std::nullopt;
			}
			if (name == "--project") {
				options.project = arguments[index];
			} else if (name == "--godot") {
				options.engine = { arguments[index] };
			} else {
				launcher = arguments[index];
			}
		} else {
			problem = "Unknown argument: " + name;
			return std::nullopt;
		}
	}
	if (!launcher.empty()) {
		options.engine = split_command(launcher);
	}
	return options;
}

std::vector<std::string> split_command(const std::string &text) {
	std::vector<std::string> parts;
	std::string part;
	bool in_quotes = false;
	bool has_part = false;
	for (const char character : text) {
		if (character == '"') {
			in_quotes = !in_quotes;
			has_part = true;
		} else if (character == ' ' && !in_quotes) {
			if (has_part) {
				parts.push_back(std::exchange(part, {}));
			}
			has_part = false;
		} else {
			part.push_back(character);
			has_part = true;
		}
	}
	if (has_part) {
		parts.push_back(std::move(part));
	}
	return parts;
}

} // namespace gubbins::pitwall
