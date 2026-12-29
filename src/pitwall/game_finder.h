#pragma once

#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "modules/remote/logic/session_file.h"
#include "pitwall/mcp_server.h"

namespace gubbins::pitwall {

/// The Godot project that the program serves.
struct Project {
	/// Absolute, with forward slashes and no slash at its end.
	std::string folder;
	/// `application/config/name`, by which an exported game is known.
	std::string name;
};

/// The project in `start` or in the nearest folder above it that has a `project.godot`.
std::optional<Project> find_project(const std::string &start);
/// The settings in `section` of the text of a `project.godot` whose value is a text, by their names.
std::map<std::string, std::string> project_texts(std::string_view text, std::string_view section);
/// The project's name in the text of a `project.godot`, or empty.
std::string project_name(std::string_view text);

/// The physics steps of a second that the project in `folder` sets, or the engine's default.
std::int64_t physics_steps_a_second(const std::string &folder);

/// "40 s", "3 min" or "2 h".
std::string duration_text(std::int64_t seconds);
/// Seconds since 1970.
std::int64_t now_s();

/// Finds the games of one project by their session files.
class GameFinder {
public:
	/// `folder` is the private folder of the link (`remote::private_folder`).
	/// With `read_only`, nobody is told to start a game with this program.
	GameFinder(Project project, const std::string &folder, bool read_only = false);

	const Project &project() const { return project_; }
	/// The folder of the session files.
	const std::string &sessions_folder() const { return sessions_; }

	/// The folder of the records that ended games left (`remote::kept_run`).
	const std::string &runs_folder() const { return runs_; }

	/// The project's games that run, and those that ended in the last day, the newest first. A game whose process is gone
	/// is marked as ended here.
	std::vector<remote::Session> list() const;

	/// The game `id`, or without one the only game that runs. Else nothing, with the reason in `problem`: this never
	/// guesses. With `ended_too`, `id` may name a game that ended.
	std::optional<remote::Session> pick(std::string_view id, bool ended_too, ToolAnswer &problem) const;

private:
	bool is_ours(const remote::Session &session) const;

	Project project_;
	/// How a game with a link comes to run, for whom none does.
	std::string how_to_start_;
	std::string sessions_;
	std::string sockets_;
	std::string runs_;
};

} // namespace gubbins::pitwall
