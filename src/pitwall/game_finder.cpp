#include "pitwall/game_finder.h"

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <system_error>
#include <utility>

#include "modules/remote/logic/path_text.h"
#include "modules/remote/platform/system.h"
#include "pitwall/reply.h"

namespace gubbins::pitwall {

namespace {

using remote::path_of;
using remote::Session;
using remote::text_of;

constexpr std::size_t MOST_PROJECT_BYTES = std::size_t{ 4 } << 20;
/// The games that an error names.
constexpr std::size_t MOST_NAMED = 8;

/// "harbour-4f2a (res://harbour.tscn, started 40 s ago)" for each game that runs or, else, each that ended.
std::string named(const std::vector<Session> &sessions, bool running) {
	std::string text;
	std::size_t count = 0;
	for (const Session &session : sessions) {
		if ((session.ended == 0) != running || ++count > MOST_NAMED) {
			continue;
		}
		text += (text.empty() ? "" : ", ") + session.id + " (" + (session.scene.empty() ? std::string("no scene") : session.scene) +
				(running ? ", started " + duration_text(now_s() - session.opened) : ", ended " + duration_text(now_s() - session.ended)) + " ago)";
	}
	return count > MOST_NAMED ? text + " and " + std::to_string(count - MOST_NAMED) + " more" : text;
}

} // namespace

std::int64_t now_s() {
	return std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count();
}

std::string duration_text(std::int64_t seconds) {
	seconds = std::max<std::int64_t>(seconds, 0);
	if (seconds < 120) {
		return std::to_string(seconds) + " s";
	}
	return seconds < 7'200 ? std::to_string(seconds / 60) + " min" : std::to_string(seconds / 3'600) + " h";
}

std::map<std::string, std::string> project_texts(std::string_view text, std::string_view section) {
	constexpr std::string_view BEGINS = "=\"";
	std::map<std::string, std::string> texts;
	bool is_in_section = false;
	while (!text.empty()) {
		std::string_view line = text.substr(0, text.find('\n'));
		text.remove_prefix(std::min(text.size(), line.size() + 1));
		if (line.starts_with('[')) {
			is_in_section = line.substr(1).starts_with(section) && line.substr(1 + section.size()).starts_with(']');
			continue;
		}
		const std::size_t begins = line.find(BEGINS);
		if (!is_in_section || begins == std::string_view::npos) {
			continue;
		}
		std::string &value = texts[std::string(line.substr(0, begins))];
		line.remove_prefix(begins + BEGINS.size());
		for (std::size_t at = 0; at < line.size() && line[at] != '"'; ++at) {
			at += line[at] == '\\' && at + 1 < line.size() ? 1 : 0;
			value.push_back(line[at]);
		}
	}
	return texts;
}

std::string project_name(std::string_view text) {
	return project_texts(text, "application")["config/name"];
}

std::optional<Project> find_project(const std::string &start) {
	std::error_code error;
	std::filesystem::path folder = std::filesystem::absolute(path_of(start), error).lexically_normal();
	if (error) {
		return std::nullopt;
	}
	if (!folder.has_filename()) {
		folder = folder.parent_path();
	}
	for (;;) {
		const std::filesystem::path file = folder / "project.godot";
		if (std::filesystem::is_regular_file(file, error)) {
			return Project{ text_of(folder), project_name(remote::read_file(text_of(file), MOST_PROJECT_BYTES).value_or("")) };
		}
		if (folder == folder.parent_path()) {
			return std::nullopt;
		}
		folder = folder.parent_path();
	}
}

GameFinder::GameFinder(Project project, const std::string &folder, bool read_only) :
		project_(std::move(project)),
		how_to_start_(read_only ? "The user can start one with GUBBINS_PITWALL=1 in its environment." : "Start one with session start."),
		sessions_(remote::private_subfolder(folder, "sessions")),
		sockets_(remote::private_subfolder(folder, "links")),
		runs_(remote::private_subfolder(folder, "runs")) {}

bool GameFinder::is_ours(const Session &session) const {
	if (session.project.empty()) {
		return !project_.name.empty() && session.name == project_.name;
	}
	// The system decides, so another case, a link or a slash at the end makes no other project.
	std::error_code error;
	return std::filesystem::equivalent(path_of(session.project), path_of(project_.folder), error) && !error;
}

std::vector<Session> GameFinder::list() const {
	std::vector<Session> sessions = remote::tidy_sessions(sessions_, sockets_, now_s());
	std::erase_if(sessions, [this](const Session &session) { return !is_ours(session); });
	return sessions;
}

std::optional<Session> GameFinder::pick(std::string_view id, bool ended_too, ToolAnswer &problem) const {
	std::vector<Session> sessions = list();
	const std::string running = named(sessions, true);
	if (!id.empty()) {
		const auto found = std::find_if(sessions.begin(), sessions.end(), [id](const Session &session) { return session.id == id; });
		if (found == sessions.end()) {
			problem = refusal(code::NO_GAME, "No game of this project has the id " + std::string(id) + ". " +
							(running.empty() ? "None runs. " + how_to_start_ : "Running: " + running + "."));
			return std::nullopt;
		}
		if (found->ended != 0 && !ended_too) {
			problem = refusal(code::GAME_ENDED, found->id + " ended " + duration_text(now_s() - found->ended) + " ago. Read its logs. " + how_to_start_);
			return std::nullopt;
		}
		return std::move(*found);
	}
	const auto runs = [](const Session &session) { return session.ended == 0; };
	const std::ptrdiff_t count = std::count_if(sessions.begin(), sessions.end(), runs);
	if (count == 1) {
		return std::move(*std::find_if(sessions.begin(), sessions.end(), runs));
	}
	if (count > 1) {
		problem = refusal(code::SEVERAL_GAMES, "Several games are running. Give `game`: " + running + ".");
		return std::nullopt;
	}
	const std::string ended = ended_too ? named(sessions, false) : std::string();
	problem = refusal(code::NO_GAME, "No game of this project is running with a Pitwall link. " + how_to_start_ +
					(ended.empty() ? "" : " Give `game` to read the logs of one that ended: " + ended + "."));
	return std::nullopt;
}

} // namespace gubbins::pitwall
