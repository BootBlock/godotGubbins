#include "pitwall/program_options.h"

#include <charconv>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <system_error>
#include <utility>

#include "modules/remote/logic/path_text.h"

namespace gubbins::pitwall {

namespace {

constexpr std::int64_t MINUTE_S = 60;
constexpr std::int64_t MOST_MINUTES = remote::ChangeTime::HIGHEST_MOST_S / MINUTE_S;

/// The minutes that `text` gives for a change, or nothing where it is no whole number in the range.
std::optional<std::int64_t> change_minutes(const std::string &text) {
	std::int64_t minutes = 0;
	const char *const end = text.data() + text.size();
	const std::from_chars_result read = std::from_chars(text.data(), end, minutes);
	return read.ec == std::errc() && read.ptr == end && minutes >= 1 && minutes <= MOST_MINUTES ? std::optional(minutes) : std::nullopt;
}

} // namespace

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
		} else if (name == "--allow-picture") {
			options.rights.picture = true;
		} else if (name == "--allow-change") {
			options.rights.change = true;
		} else if (name == "--allow-hold") {
			options.allows_hold = true;
		} else if (name == "--version") {
			options.shows_version = true;
		} else if (name == "--project" || name == "--godot" || name == "--launcher" || name == "--change-minutes") {
			if (++index == arguments.size() || arguments[index].empty()) {
				problem = name + " needs a value.";
				return std::nullopt;
			}
			if (name == "--project") {
				options.project = arguments[index];
			} else if (name == "--godot") {
				options.engine = { arguments[index] };
			} else if (name == "--change-minutes") {
				const std::optional<std::int64_t> minutes = change_minutes(arguments[index]);
				if (!minutes.has_value()) {
					problem = name + " is a whole number from 1 to " + std::to_string(MOST_MINUTES) + ". A change always ends.";
					return std::nullopt;
				}
				options.rights.change_s = *minutes * MINUTE_S;
			} else {
				launcher = arguments[index];
			}
		} else {
			problem = "Unknown argument: " + name;
			return std::nullopt;
		}
	}
	options.rights.change = options.rights.change && !options.read_only;
	if (!launcher.empty()) {
		options.engine = split_command(launcher);
	}
	if (!options.engine.empty()) {
		// The game starts in its project's folder, and Linux would search a relative path from there.
		std::error_code error;
		const std::filesystem::path program = remote::path_of(options.engine.front());
		if (program.has_parent_path() && program.root_path().empty()) {
			options.engine.front() = remote::text_of(std::filesystem::absolute(program, error));
		}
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
